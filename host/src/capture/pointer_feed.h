// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
// Tells the tablet where the mouse pointer is and what it looks like, so the tablet can draw it on top of the picture. A move then
// skips capture, encoding and decoding: it takes the network and the tablet's next refresh, and costs a few bytes instead of a frame.
#pragma once
#include "pointer_shape.h"
#include "protocol.h"

#include <windows.h>
#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

namespace pd
{

    // Its own thread, so a frame being captured, encoded or paced never holds the pointer back. It sleeps until Windows says the
    // pointer moved. The other methods are for the capture thread and never wait: the newest state is what gets sent.
    class PointerFeed
    {
    public:
        using SendFn = std::function<void(Msg type, const std::vector<uint8_t> &payload)>;

        PointerFeed(int fps, SendFn send);
        ~PointerFeed();
        PointerFeed(const PointerFeed &) = delete;
        PointerFeed &operator=(const PointerFeed &) = delete;

        void ShowOn(const RECT &monitor); // the picture is this monitor, without a pointer in it
        void Hide();                      // the picture has the pointer in it, or is no desktop
        void SetShape(PointerShape shape);
        void Check(); // something about the pointer changed: covers what the cursor event does not tell, such as a game hiding it

    private:
        struct Wanted
        {
            bool shown = false;
            RECT monitor{};
            std::optional<PointerShape> newShape;
        };
        struct Place
        {
            bool visible = false;
            int x = 0, y = 0;
            bool operator==(const Place &) const = default;
        };

        void Run();
        bool WaitForChange();
        void SendNewest();
        void SendShape(const PointerShape &shape);
        Place PlaceOn(const RECT &monitor) const;

        const uint64_t minIntervalUs_;
        const SendFn send_;
        const HANDLE wake_;
        std::atomic<bool> stop_{false};
        std::mutex mutex_; // held for moments: wanted_ only
        Wanted wanted_;

        // The feed's thread only.
        SentShapes sentShapes_;
        bool haveShape_ = false;
        Place sent_;
        std::thread thread_;
    };

} // namespace pd
