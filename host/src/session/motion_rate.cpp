// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "motion_rate.h"

#include <algorithm>

namespace pd
{
    namespace
    {

        constexpr uint64_t kSendUs = 3000; // what a frame may take on the link
        constexpr double kFewestBitsPerPixel = 0.12;
        constexpr int kFramesUntilMotion = 10, kMostMovingFrames = 14; // so four small frames in a row end it
        constexpr uint64_t kPauseUs = 55000;                           // the first frame that sharpens a still picture comes 60 ms after the last one

    } // namespace

    void MotionRate::Restart(int width, int height)
    {
        smallestBytes_ = uint32_t(double(width) * height * kFewestBitsPerPixel / 8);
        movingFrames_ = 0;
    }

    void MotionRate::OnFrame(uint32_t bytes, int kbps, int fps, uint64_t nowUs)
    {
        const bool paused = nowUs - lastFrameUs_ > kPauseUs;
        lastFrameUs_ = nowUs;
        const uint64_t fullBytes = uint64_t(kbps) * 125 / uint64_t(fps);
        if (paused)
            movingFrames_ = 0;
        movingFrames_ = std::clamp(movingFrames_ + (bytes >= fullBytes / 2 ? 1 : -1), 0, kMostMovingFrames);
    }

    int MotionRate::LimitKbps(int linkKbps, int fps, uint64_t nowUs) const
    {
        if (linkKbps == 0 || movingFrames_ < kFramesUntilMotion || nowUs - lastFrameUs_ > kPauseUs)
            return 0;
        const uint64_t bytes = std::max<uint64_t>(uint64_t(linkKbps) * kSendUs / 8000, smallestBytes_);
        return int(std::min<uint64_t>(bytes * uint64_t(fps) / 125, 1000000));
    }

} // namespace pd
