// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "session.h"
#include "display/securedesktop.h"
#include "log.h"
#include "realtime.h"

namespace pd
{
    namespace
    {

        // Windows tells nobody without its rights that the sign-in screen came up. Only while the PC is locked, and a person waits for it.
        constexpr unsigned kLookForSignInMs = 250;
        // While Windows locks, that desktop has the input for a moment too, before the clock comes (measured: 0.3 to 0.5 s).
        constexpr uint64_t kLockSettlesUs = 1000000;

        const char *LockScreenName(LockScreen shown)
        {
            switch (shown)
            {
            case LockScreen::Unlocked:
                return "unlocked";
            case LockScreen::SignIn:
                return "the sign-in screen is up";
            case LockScreen::Clock:
                return "locked, the clock is on the tablet";
            case LockScreen::ClockElsewhere:
                return "locked, the clock is on another screen";
            }
            return "?";
        }

    } // namespace

    bool Session::NeedsPassword() const
    {
        return lockControl_ && uacClick_ && (SessionIsLocked() || settings_.atSignInScreen);
    }

    // A thread of its own: capture can hang for seconds just when the PC gets locked, and then nothing told the tablet to ask for the
    // password. It sleeps until Windows reports a lock.
    void Session::LockLoop()
    {
        uint64_t lockedSinceUs = 0;
        while (!stop_)
        {
            const bool locked = SessionIsLocked();
            if (!locked)
                lockedSinceUs = 0;
            else if (lockedSinceUs == 0)
                lockedSinceUs = NowUs();
            signInScreenUp_ = locked && NowUs() - lockedSinceUs >= kLockSettlesUs && SecureDesktopIsUp();
            SendLockState(ShownLockScreen());
            WaitForLockChange(locked, locked ? kLookForSignInMs : 0, stop_);
        }
    }

    // A locked Windows covers its password field with a clock, on the main screen only.
    LockScreen Session::ShownLockScreen()
    {
        if (!NeedsPassword())
            return LockScreen::Unlocked;
        if (signInScreenUp_ || settings_.atSignInScreen)
            return LockScreen::SignIn;
        return TabletIsMainScreen() ? LockScreen::Clock : LockScreen::ClockElsewhere;
    }

    void Session::ShareMonitorName()
    {
        std::lock_guard lock(shownMonitorMutex_);
        shownMonitor_ = gdiName_;
    }

    // Asked every time: Windows can make one of the PC's own screens the main one while the PC is locked, and capture goes on.
    bool Session::TabletIsMainScreen()
    {
        std::lock_guard lock(shownMonitorMutex_);
        return IsMainDisplay(shownMonitor_);
    }

    void Session::SendLockState(LockScreen shown)
    {
        if (hello_.version < 5 || shown == lockScreenSent_)
            return; // older tablets have no password box to offer
        if (shown != LockScreen::Unlocked || lockScreenSent_)
            LOGI("lock: telling the tablet: %s", LockScreenName(shown));
        lockScreenSent_ = shown;
        const uint8_t b = uint8_t(shown);
        Send(Msg::LockState, &b, 1);
    }

    void Session::EndLockThread()
    {
        WakeLockWaiters(); // stop_ is set
        if (lockThread_.joinable())
            lockThread_.join();
    }

} // namespace pd
