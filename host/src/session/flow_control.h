// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
// How many frames may be on their way to the tablet at once, and whether the link keeps up. Numbers only: no socket, no clock.
#pragma once
#include <atomic>
#include <cstdint>

namespace pd
{

    enum class LinkState
    {
        Unsure, // too little traffic, or in between: leave the bitrate alone
        Clear,
        Congested
    };

    // One second of acknowledged frames.
    struct LinkSecond
    {
        uint32_t acks = 0;
        uint64_t averageUs = 0; // sent -> acknowledged
        uint64_t blockedUs = 0; // spent waiting for acks with the limit reached
    };

    class FlowControl
    {
    public:
        // Receive thread, for every answered ping.
        void OnRtt(uint32_t rttUs, uint64_t nowUs);

        // As many frames as the link itself holds, plus one so it never runs dry. More would only queue up behind each other and
        // arrive old; fewer caps the frame rate on a link with a long way to go (3 frames at 60 ms: at most 50 fps).
        int FramesInFlight(int fps) const;
        // The way to the tablet and back without a queue. 0 = no ping answered yet.
        uint32_t ShortestRttUs() const { return shortestRttUs_; }

        // Session thread, once a second.
        LinkState Judge(const LinkSecond &second, int fps);
        // What a frame takes on this link when nothing queues, as far as known. 0 = not known yet.
        uint64_t BaseUs() const { return baseUs_; }

    private:
        // The lowest ping of the last 30-60 s: the way itself, without the queue our own frames build.
        std::atomic<uint32_t> shortestRttUs_{0}; // 0 = none yet
        uint32_t windowRttUs_ = 0;               // receive thread only
        uint32_t lastWindowRttUs_ = 0;
        uint64_t windowStartUs_ = 0;

        // Session thread only: the best second of the last ten with traffic, so it follows the link.
        uint64_t bestUs_ = UINT64_MAX, windowBestUs_ = UINT64_MAX;
        int windowSeconds_ = 0;
        uint64_t baseUs_ = 0;
    };

} // namespace pd
