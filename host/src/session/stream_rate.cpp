// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "stream_rate.h"

#include <algorithm>
#include <utility>

namespace pd
{
    namespace
    {

        constexpr int kFewestFramesShare = 3; // 60 -> 20 fps: slower than that and moving things cannot be followed
        constexpr int kLinkSharePercent = 70; // the encoder overshoots by up to a fifth (measured), and the pointer and sound need room too
        constexpr uint64_t kCeilingUs = 10000000;
        constexpr uint64_t kAnsweredUs = 1500000; // the second that is judged still holds the late frames from before the cut
        constexpr int kClearSecondsToRise = 2;
        constexpr int kRisePercent = 130, kRiseKbps = 500; // bold, because a step too far is taken back within a few frames
        constexpr int kSafeShare = 2;                      // of what a frame alone gets: in small steps, a game stayed blurred for half a minute

    } // namespace

    StreamRate::StreamRate(int startKbps, const StreamLimits &limits) : limits_(limits), budgetKbps_(startKbps) {}

    int StreamRate::EncoderKbps() const { return std::max(limits_.floorKbps, budgetKbps_); }

    int StreamRate::Fps(int fullFps) const
    {
        if (budgetKbps_ >= limits_.floorKbps)
            return fullFps;
        return std::max({int(int64_t(fullFps) * budgetKbps_ / limits_.floorKbps), fullFps / kFewestFramesShare, 1});
    }

    bool StreamRate::SetBudget(int kbps)
    {
        const int before = budgetKbps_;
        budgetKbps_ = std::clamp(kbps, std::min(limits_.floorKbps / kFewestFramesShare, limits_.maxKbps), limits_.maxKbps);
        return budgetKbps_ != before;
    }

    bool StreamRate::OnOverload(int linkKbps, uint64_t nowUs)
    {
        const bool sameTrouble = beforeOverloadKbps_ != 0 && nowUs - lastOverloadUs_ < kAnsweredUs;
        if (!sameTrouble)
            beforeOverloadKbps_ = budgetKbps_;
        const int target = int(int64_t(linkKbps) * kLinkSharePercent / 100);
        clearSeconds_ = 0;
        ceilingKbps_ = target;
        ceilingUntilUs_ = nowUs + kCeilingUs;
        lastOverloadUs_ = nowUs;
        return target < budgetKbps_ && SetBudget(target);
    }

    bool StreamRate::UndoOverload()
    {
        const int before = std::exchange(beforeOverloadKbps_, 0);
        ceilingUntilUs_ = 0;
        return before > budgetKbps_ && SetBudget(before);
    }

    bool StreamRate::OnSecond(LinkState link, int carriesKbps, uint64_t nowUs)
    {
        if (link == LinkState::Congested)
        {
            clearSeconds_ = 0;
            const bool alreadyAnswered = lastOverloadUs_ != 0 && nowUs - lastOverloadUs_ < kAnsweredUs;
            return !alreadyAnswered && SetBudget(budgetKbps_ * 3 / 4);
        }
        if (link != LinkState::Clear)
        {
            clearSeconds_ = 0;
            return false;
        }
        if (++clearSeconds_ < kClearSecondsToRise)
            return false;
        clearSeconds_ = 0;
        const int higher = std::max(budgetKbps_ * kRisePercent / 100 + kRiseKbps, carriesKbps / kSafeShare);
        const bool held = nowUs < ceilingUntilUs_;
        return SetBudget(held ? std::max(budgetKbps_, std::min(higher, ceilingKbps_)) : higher);
    }

} // namespace pd
