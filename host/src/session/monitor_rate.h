// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
// How fast the virtual monitor refreshes, which can be faster than the tablet.
#pragma once
#include "encoder/gpu_select.h"

#include <cstdint>
#include <string>

namespace pd
{

    // A program that draws in step with its monitor takes one refresh to draw and another to reach the desktop. At twice the tablet's
    // rate both take half as long, and the stream still carries the tablet's rate. The price is GPU work: programs and Windows draw
    // twice as often.
    // setting: settings.ini "fastMonitor". "1" = always, up to 240 Hz; "0" = never; "auto" = for tablets up to 90 Hz, where there is
    // the most to gain, and not while a game needs the GPU or the laptop is on battery.
    int MonitorRate(int tabletHz, const std::wstring &setting, const GpuSituation &now);

    // The shortest time from one sent frame to the next: a little under a refresh of the tablet, so a frame that comes a little
    // early is not missed. On a monitor twice as fast this still sends one frame per tablet refresh, as the monitor's next frame
    // after it is the one on time; exactly a refresh missed every frame that came early (57 instead of 60 fps, measured).
    uint64_t FrameSpacingUs(int streamHz);

    // How long to wait for a newer frame before sending one that Windows drew ageUs ago; 0 = send it now. When the spacing above ends
    // on a faster monitor, the frame waiting there is one the stream skipped, up to a whole refresh old. Past half a refresh the next
    // one is closer than this one is old, so it is worth the wait; if nothing more is drawn, a lone change is held that little longer.
    uint64_t WaitForNewerUs(uint64_t ageUs, int monitorHz);

} // namespace pd
