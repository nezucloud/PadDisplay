// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#pragma once

namespace pd
{

    // Windows 11 starts at this build number; everything below it that PadDisplay runs on is Windows 10.
    constexpr unsigned long kFirstWindows11Build = 22000;

    // The real build number (RtlGetVersion: GetVersionEx lies to programs without a compatibility manifest). 0 = unknown.
    unsigned long WindowsBuild();

} // namespace pd
