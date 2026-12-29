// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
// How much the stream may send. On a bad link the picture gets simpler, never late: first fewer bits per frame, and below the point
// where a frame would be mush, fewer frames.
#pragma once
#include "flow_control.h"

#include <cstdint>

namespace pd
{

    struct StreamLimits
    {
        int floorKbps = 0; // the encoder never gets less: what is missing below it is saved by sending fewer frames
        int maxKbps = 0;
    };

    // Session thread only.
    class StreamRate
    {
    public:
        StreamRate() = default;
        StreamRate(int startKbps, const StreamLimits &limits);

        int EncoderKbps() const;
        // The encoder keeps believing in the full rate, so its frames keep their size and some are simply not made.
        int Fps(int fullFps) const;
        int SentKbps() const { return budgetKbps_; }

        // These return whether anything changed.
        bool OnOverload(int linkKbps, uint64_t nowUs); // as soon as LinkSpeed measured it
        // Once a second. carriesKbps: what one frame alone gets on the link (LinkSpeed), 0 = not known.
        bool OnSecond(LinkState link, int carriesKbps, uint64_t nowUs);
        bool UndoOverload(); // the last ones were no fault of the bitrate
        void OnUncertainTime() { clearSeconds_ = 0; }

    private:
        bool SetBudget(int kbps);

        StreamLimits limits_;
        int budgetKbps_ = 0;
        int clearSeconds_ = 0;
        int beforeOverloadKbps_ = 0; // 0 = nothing to undo
        int ceilingKbps_ = 0;        // what the link carried when it was last too slow: not tried again before ceilingUntilUs_
        uint64_t ceilingUntilUs_ = 0;
        uint64_t lastOverloadUs_ = 0;
    };

} // namespace pd
