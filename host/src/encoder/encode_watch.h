// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
// Notices an encoder that does not come back. Numbers only: no thread, no clock.
#pragma once
#include <atomic>
#include <cstdint>

namespace pd
{

    // The stream thread says when it encodes. Another thread watches, as the stream thread is the one that would be stuck. It may
    // sleep while the picture stands still, and has to be woken by the first frame after that: an encoder that never returns from
    // it leaves nobody else to do so.
    class EncodeWatch
    {
    public:
        // Stream thread. True = wake the watcher, which sleeps.
        bool Begins(uint64_t nowUs)
        {
            begunUs_ = nowUs;
            encoding_ = true;
            return asleep_.exchange(false);
        }
        void Ends() { encoding_ = false; }

        // The watcher.
        bool IsFrozen(uint64_t nowUs) const { return encoding_ && SinceBegun(nowUs) > kFrozenUs; }
        // True = nothing was encoded for a while, and the next Begins says that it must be woken. Not only "nothing is being encoded
        // right now": between two frames of a game that is true most of the time.
        bool FallAsleep(uint64_t nowUs)
        {
            if (SinceBegun(nowUs) < kStillUs)
                return false;
            asleep_ = true;
            if (!encoding_)
                return true;
            asleep_ = false; // a frame has begun, and may not have seen that somebody sleeps
            return false;
        }
        bool IsAsleep() const { return asleep_; }

        static constexpr uint64_t kFrozenUs = 1000000;
        static constexpr uint64_t kStillUs = 1000000;

    private:
        uint64_t SinceBegun(uint64_t nowUs) const
        {
            const uint64_t begun = begunUs_;
            return nowUs > begun ? nowUs - begun : 0;
        }

        // In sequence: Begins writes encoding_ and then reads asleep_, FallAsleep the other way round, so one of them sees the other.
        std::atomic<uint64_t> begunUs_{0};
        std::atomic<bool> encoding_{false}, asleep_{false};
    };

} // namespace pd
