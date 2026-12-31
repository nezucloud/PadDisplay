// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
// What to do when Windows.Graphics.Capture does not start.
#pragma once
#include <cstdint>

namespace pd
{

    // It often starts by itself after a moment. Where it keeps failing, only another GPU helps, but never because of a locked PC:
    // there it can fail all night, so it is only tried less often. Session thread only.
    class WgcFailures
    {
    public:
        void Worked() { *this = {}; }
        void Failed() { ++inRow_; }
        void FailedWhileLocked(uint64_t nowUs) { nextTryWhileLockedUs_ = nowUs + kRetryWhileLockedUs; }
        bool TooEarlyWhileLocked(uint64_t nowUs) const { return nowUs < nextTryWhileLockedUs_; }
        bool NeedsOtherGpu() const { return inRow_ >= kBeforeOtherGpu; }

    private:
        static constexpr int kBeforeOtherGpu = 15; // about 3 s: where capture came by itself soon, it took 0.2 to 1.1 s
        static constexpr uint64_t kRetryWhileLockedUs = 2000000;

        int inRow_ = 0;
        uint64_t nextTryWhileLockedUs_ = 0;
    };

} // namespace pd
