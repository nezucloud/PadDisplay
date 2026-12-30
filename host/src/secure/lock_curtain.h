// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
// Getting past the clock that covers the password field of a locked PC. No Windows calls: the caller supplies them.
#pragma once
#include <functional>

namespace pd
{

    // A locked Windows first shows its clock (LockApp) on the normal desktop. Only a click or a key on it brings up the sign-in
    // screen, and only then is there a field to type into.
    struct LockCurtain
    {
        std::function<bool()> signInScreenUp;
        std::function<bool()> click; // clicks the clock; false: it is not there
        std::function<void()> wake;  // switches a dark screen on: Windows shows the clock only then
        std::function<void(unsigned)> sleepMs;
    };

    // True once the sign-in screen takes keys. False if no clock appears, or it does not go away.
    bool LiftLockCurtain(const LockCurtain &curtain);

} // namespace pd
