// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "monitor_rate.h"

namespace pd
{
    namespace
    {

        constexpr int kFastestMonitorHz = 240;
        constexpr int kAutoUpToHz = 90;
        constexpr uint64_t kWobbleUs = 500; // frames arrive this much off their beat

    } // namespace

    int MonitorRate(int tabletHz, const std::wstring &setting, const GpuSituation &now)
    {
        const bool automatic = setting != L"0" && setting != L"1";
        if (setting == L"0" || tabletHz * 2 > kFastestMonitorHz)
            return tabletHz;
        if (automatic && (tabletHz > kAutoUpToHz || now.gaming || now.onBattery))
            return tabletHz;
        return tabletHz * 2;
    }

    uint64_t FrameSpacingUs(int streamHz)
    {
        return 900000 / uint64_t(streamHz);
    }

    uint64_t WaitForNewerUs(uint64_t ageUs, int monitorHz)
    {
        const uint64_t refreshUs = 1000000 / uint64_t(monitorHz);
        const uint64_t nextExpectedUs = refreshUs + kWobbleUs;
        return ageUs > refreshUs / 2 && ageUs < nextExpectedUs ? nextExpectedUs - ageUs : 0;
    }

} // namespace pd
