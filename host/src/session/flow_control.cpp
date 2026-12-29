// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "flow_control.h"

#include <algorithm>

namespace pd
{
    namespace
    {

        constexpr int kFewestFrames = 2, kMostFrames = 12, kFramesBeforeFirstPing = 3;
        constexpr uint64_t kRttWindowUs = 30000000;
        constexpr uint32_t kTrafficAcks = 10; // an idle desktop says nothing about the link, least of all that it is clear
        constexpr int kBestSeconds = 10;
        constexpr uint64_t kBlockedUs = 100000, kNotBlockedUs = 10000;
        constexpr uint64_t kLateUs = 30000;

        uint32_t Shorter(uint32_t a, uint32_t b) { return a == 0 ? b : b == 0 ? a
                                                                              : std::min(a, b); }

    } // namespace

    void FlowControl::OnRtt(uint32_t rttUs, uint64_t nowUs)
    {
        if (nowUs - windowStartUs_ >= kRttWindowUs)
        {
            lastWindowRttUs_ = windowRttUs_;
            windowRttUs_ = 0;
            windowStartUs_ = nowUs;
        }
        windowRttUs_ = Shorter(windowRttUs_, std::max(rttUs, 1u));
        shortestRttUs_ = Shorter(lastWindowRttUs_, windowRttUs_);
    }

    int FlowControl::FramesInFlight(int fps) const
    {
        const uint32_t rtt = shortestRttUs_;
        if (rtt == 0)
            return kFramesBeforeFirstPing;
        const uint64_t frameUs = 1000000 / uint64_t(fps);
        return std::clamp(int(rtt / frameUs) + 2, kFewestFrames, kMostFrames);
    }

    LinkState FlowControl::Judge(const LinkSecond &second, int fps)
    {
        if (second.acks < kTrafficAcks)
            return LinkState::Unsure;
        const uint64_t frameUs = 1000000 / uint64_t(fps);
        windowBestUs_ = std::min(windowBestUs_, second.averageUs);
        bestUs_ = std::min(bestUs_, second.averageUs);
        if (++windowSeconds_ >= kBestSeconds)
        {
            bestUs_ = windowBestUs_;
            windowBestUs_ = UINT64_MAX;
            windowSeconds_ = 0;
        }
        // A link that is too slow from its first second on has no good second to compare with: the ping tells then.
        const uint32_t rtt = shortestRttUs_;
        baseUs_ = rtt ? std::min(bestUs_, rtt + frameUs) : bestUs_;

        const uint64_t average = second.averageUs;
        const bool late = average > baseUs_ + std::max(kLateUs, 2 * frameUs);
        // Waiting for acks alone is no congestion: on a long way the acks are simply far.
        const bool queueing = second.blockedUs > kBlockedUs && average > baseUs_ + frameUs;
        if (late || queueing)
            return LinkState::Congested;
        return second.blockedUs < kNotBlockedUs && average < baseUs_ + frameUs ? LinkState::Clear : LinkState::Unsure;
    }

} // namespace pd
