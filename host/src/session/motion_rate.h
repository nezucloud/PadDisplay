// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
// How large a frame may be while everything moves. Numbers only: no socket, no clock.
#pragma once
#include <cstdint>

namespace pd
{

    // In a game every frame is as large as the bitrate allows, and all of it has to cross the link before the tablet can start on it.
    // A picture that moves is not looked at closely, so it may be softer and arrive sooner. Once it stands still, the bitrate is back
    // and the frames that sharpen a still picture (StreamLoop's refines) make up for it.
    // Stream thread only.
    class MotionRate
    {
    public:
        void Restart(int width, int height); // with every new encoder

        // For every sent frame.
        void OnFrame(uint32_t bytes, int kbps, int fps, uint64_t nowUs);

        // linkKbps: what a frame alone gets on the link, 0 = not known. The most the encoder should get now; 0 = no limit: the picture does not move as a whole, or the link is not known.
        int LimitKbps(int linkKbps, int fps, uint64_t nowUs) const;

    private:
        uint32_t smallestBytes_ = 0; // below this a picture of this size is mush
        int movingFrames_ = 0;
        uint64_t lastFrameUs_ = 0;
    };

} // namespace pd
