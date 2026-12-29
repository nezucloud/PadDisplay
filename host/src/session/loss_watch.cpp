// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "loss_watch.h"

namespace pd
{
    namespace
    {

        constexpr int kSecondsWithLoss = 3;
        constexpr uint64_t kLossPerMille = 3;   // of the bytes: one frame in ten then waits for a packet to be sent again
        constexpr uint64_t kLeastBytes = 10000; // TCP also sends a packet again to be safe, which weighs much when little is sent
        constexpr uint32_t kTimeouts = 2;       // each holds the picture for 0.3 s

    } // namespace

    bool LossWatch::OnSecond(const ResentData &total)
    {
        seconds_[next_] = {total.bytes - before_.bytes, total.ofBytes - before_.ofBytes, total.timeouts - before_.timeouts};
        next_ = (next_ + 1) % seconds_.size();
        before_ = total;
        ResentData sum;
        int withLoss = 0;
        for (const ResentData &second : seconds_)
        {
            sum.bytes += second.bytes;
            sum.ofBytes += second.ofBytes;
            sum.timeouts += second.timeouts;
            withLoss += second.bytes > 0;
        }
        const bool steady = withLoss >= kSecondsWithLoss && sum.bytes >= kLeastBytes && sum.bytes * 1000 >= sum.ofBytes * kLossPerMille;
        return steady || sum.timeouts >= kTimeouts;
    }

} // namespace pd
