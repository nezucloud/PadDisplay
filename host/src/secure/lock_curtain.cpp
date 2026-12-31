// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "secure/lock_curtain.h"

namespace pd
{

    namespace
    {
        constexpr unsigned kLookMs = 50;
        constexpr unsigned kClickAgainMs = 1000; // a click during the clock's own animation can get lost
        constexpr unsigned kWakeAgainMs = 1000;
        constexpr unsigned kNoCurtainMs = 3000; // a PC that wakes from standby needs about one second to show the clock
        constexpr unsigned kGiveUpMs = 5000;
        constexpr unsigned kFieldReadyMs = 500; // the desktop switches before the password field has the focus
    } // namespace

    bool LiftLockCurtain(const LockCurtain &curtain)
    {
        if (curtain.signInScreenUp())
            return true;
        bool clicked = false;
        unsigned nextClickMs = 0, nextWakeMs = 0;
        for (unsigned waitedMs = 0; waitedMs < (clicked ? kGiveUpMs : kNoCurtainMs); waitedMs += kLookMs)
        {
            if (waitedMs >= nextClickMs && curtain.click())
            {
                clicked = true;
                nextClickMs = waitedMs + kClickAgainMs;
            }
            else if (!clicked && waitedMs >= nextWakeMs)
            {
                curtain.wake();
                nextWakeMs = waitedMs + kWakeAgainMs;
            }
            curtain.sleepMs(kLookMs);
            if (curtain.signInScreenUp())
            {
                curtain.sleepMs(kFieldReadyMs);
                return curtain.signInScreenUp();
            }
        }
        return false;
    }

} // namespace pd
