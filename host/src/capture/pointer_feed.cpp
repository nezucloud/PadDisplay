// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "pointer_feed.h"
#include "log.h"
#include "realtime.h"

#include <algorithm>
#include <utility>

namespace pd
{
    namespace
    {

        thread_local bool cursorMoved = false; // the hook's callback carries no context of ours, but runs on the thread that set it

        void CALLBACK OnLocationChange(HWINEVENTHOOK, DWORD, HWND, LONG object, LONG, DWORD, DWORD)
        {
            if (object == OBJID_CURSOR) // it also reports every window that moves
                cursorMoved = true;
        }

        void DispatchEvents()
        {
            MSG message;
            while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
                DispatchMessageW(&message);
        }

        uint16_t Coordinate(int value) { return uint16_t(int16_t(std::clamp(value, -32768, 32767))); }

    } // namespace

    // Twice as often as the tablet refreshes: it always has a fresh position to show, and a 1000 Hz mouse does not flood the link.
    PointerFeed::PointerFeed(int fps, SendFn send)
        : minIntervalUs_(500000 / uint64_t(std::max(fps, 1))), send_(std::move(send)), wake_(CreateEventW(nullptr, FALSE, FALSE, nullptr))
    {
        thread_ = std::thread([this]
                              { Run(); });
    }

    PointerFeed::~PointerFeed()
    {
        stop_ = true;
        SetEvent(wake_);
        thread_.join();
        CloseHandle(wake_);
    }

    void PointerFeed::ShowOn(const RECT &monitor)
    {
        {
            std::lock_guard lock(mutex_);
            wanted_.shown = true;
            wanted_.monitor = monitor;
        }
        SetEvent(wake_);
    }

    void PointerFeed::Hide()
    {
        {
            std::lock_guard lock(mutex_);
            wanted_.shown = false;
        }
        SetEvent(wake_);
    }

    void PointerFeed::SetShape(PointerShape shape)
    {
        {
            std::lock_guard lock(mutex_);
            wanted_.newShape = std::move(shape);
        }
        SetEvent(wake_);
    }

    void PointerFeed::Check() { SetEvent(wake_); }

    void PointerFeed::Run()
    {
        MakeRealtimeThread(L"Games"); // the hand feels this delay most
        // An event from Windows, raised as the pointer moves, instead of polling. Desktop Duplication also reports moves, but only to
        // a capture thread that is not busy with a frame.
        HWINEVENTHOOK hook = SetWinEventHook(EVENT_OBJECT_LOCATIONCHANGE, EVENT_OBJECT_LOCATIONCHANGE, nullptr, OnLocationChange, 0, 0, WINEVENT_OUTOFCONTEXT);
        if (!hook)
            LOGI("pointer: no cursor events (%lu), following the captured frames instead", GetLastError());
        uint64_t lastUs = 0;
        while (WaitForChange())
        {
            const uint64_t sinceLast = NowUs() - lastUs;
            if (sinceLast < minIntervalUs_)
                SleepUs(minIntervalUs_ - sinceLast);
            SendNewest();
            lastUs = NowUs();
        }
        if (hook)
            UnhookWinEvent(hook);
    }

    // false = the session is over.
    bool PointerFeed::WaitForChange()
    {
        for (;;)
        {
            const DWORD woken = MsgWaitForMultipleObjectsEx(1, &wake_, INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
            if (stop_ || woken == WAIT_FAILED)
                return false;
            DispatchEvents();
            if (std::exchange(cursorMoved, false) || woken == WAIT_OBJECT_0)
                return true;
        }
    }

    void PointerFeed::SendNewest()
    {
        Wanted wanted;
        {
            std::lock_guard lock(mutex_);
            wanted.shown = wanted_.shown;
            wanted.monitor = wanted_.monitor;
            wanted.newShape = std::exchange(wanted_.newShape, std::nullopt);
        }
        if (wanted.newShape)
            SendShape(*wanted.newShape);
        const Place place = wanted.shown && haveShape_ ? PlaceOn(wanted.monitor) : Place{};
        if (place == sent_)
            return;
        sent_ = place;
        std::vector<uint8_t> payload(5);
        payload[0] = place.visible ? CursorVisible : 0;
        wr16(&payload[1], Coordinate(place.x));
        wr16(&payload[3], Coordinate(place.y));
        send_(Msg::CursorMove, payload);
    }

    void PointerFeed::SendShape(const PointerShape &shape)
    {
        constexpr size_t kFields = 9;
        const SentShapes::Slot slot = sentShapes_.SlotFor(shape);
        std::vector<uint8_t> payload(kFields + (slot.isNew ? shape.pixels.size() * 4 : 0));
        payload[0] = slot.index;
        wr16(&payload[1], uint16_t(shape.width));
        wr16(&payload[3], uint16_t(shape.height));
        wr16(&payload[5], Coordinate(shape.hotX));
        wr16(&payload[7], Coordinate(shape.hotY));
        if (slot.isNew)
            memcpy(payload.data() + kFields, shape.pixels.data(), shape.pixels.size() * 4);
        send_(Msg::CursorShape, payload);
        haveShape_ = true;
    }

    PointerFeed::Place PointerFeed::PlaceOn(const RECT &monitor) const
    {
        CURSORINFO info{sizeof(info)};
        // Windows hides the pointer while the screen is touched, and a game may hide it: then so does the tablet.
        if (!GetCursorInfo(&info) || info.flags != CURSOR_SHOWING || !PtInRect(&monitor, info.ptScreenPos))
            return {};
        return {true, int(info.ptScreenPos.x - monitor.left), int(info.ptScreenPos.y - monitor.top)};
    }

} // namespace pd
