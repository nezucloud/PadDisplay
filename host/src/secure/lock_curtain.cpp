// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "secure/lock_curtain.h"

namespace pd
{

    namespace
    {
        constexpr unsigned kLookMs = 50;
        constexpr unsigned kClickAgainMs = 1000; // a click during the clock's own animation can get lost
        constexpr unsigned kNoCurtainMs = 1000;  // the clock appears a moment after Windows reports the lock
        constexpr unsigned kGiveUpMs = 3000;
        constexpr unsigned kFieldReadyMs = 500; // the desktop switches before the password field has the focus
    } // namespace

    bool LiftLockCurtain(const LockCurtain &curtain)
    {
        if (curtain.signInScreenUp())
            return true;
        bool clicked = false;
        unsigned nextClickMs = 0;
        for (unsigned waitedMs = 0; waitedMs < (clicked ? kGiveUpMs : kNoCurtainMs); waitedMs += kLookMs)
        {
            if (waitedMs >= nextClickMs && curtain.click())
            {
                clicked = true;
                nextClickMs = waitedMs + kClickAgainMs;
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
