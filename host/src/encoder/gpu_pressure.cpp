// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "gpu_pressure.h"

#include <algorithm>

namespace pd
{
    namespace
    {

        constexpr uint32_t kFramesThatTell = 20; // a few lone frames are slow because the GPU was asleep
        constexpr int kSlowSeconds = 2;          // a window that opens or a level that loads is over by then
        constexpr uint64_t kSlowerByUs = 3000;
        // NVENC takes 1.5 ms per million pixels, Quick Sync 2.8 (measured): beyond this the GPU is busy with something else.
        constexpr uint64_t kExpectedUs = 2000, kExpectedUsPerMegapixel = 2500;
        constexpr int kEnoughMemoryPercent = 10, kTooLittleMemoryPercent = 5;

    } // namespace

    GpuPressure::GpuPressure(int width, int height, bool startRealtime)
        : expectedUs_(kExpectedUs + uint64_t(width) * uint64_t(height) * kExpectedUsPerMegapixel / 1000000), realtime_(startRealtime),
          asked_(startRealtime)
    {
    }

    bool GpuPressure::IsSlow(uint64_t averageUs) const
    {
        const bool slowerThanBefore = bestUs_ != UINT64_MAX && averageUs > std::max(2 * bestUs_, bestUs_ + kSlowerByUs);
        return slowerThanBefore || averageUs > expectedUs_;
    }

    bool GpuPressure::OnSecond(const EncodeSecond &second)
    {
        if (gaveUp_ || asked_)
            return false;
        const bool memoryKnown = second.freeMemoryPercent >= 0;
        if (realtime_)
            return memoryKnown && second.freeMemoryPercent < kTooLittleMemoryPercent && SetRealtime(false);
        if (second.frames < kFramesThatTell)
            return false;
        slowSeconds_ = IsSlow(second.averageUs) ? slowSeconds_ + 1 : 0;
        bestUs_ = std::min(bestUs_, second.averageUs);
        const bool roomLeft = !memoryKnown || second.freeMemoryPercent >= kEnoughMemoryPercent;
        return slowSeconds_ >= kSlowSeconds && roomLeft && SetRealtime(true);
    }

    bool GpuPressure::OnFrozen()
    {
        gaveUp_ = true;
        return SetRealtime(false);
    }

    bool GpuPressure::SetRealtime(bool on)
    {
        slowSeconds_ = 0;
        const bool changed = realtime_ != on;
        realtime_ = on;
        return changed;
    }

} // namespace pd
