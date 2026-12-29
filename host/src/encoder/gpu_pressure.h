// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
// When the encoder needs the highest GPU priority Windows has. Numbers only: no GPU, no clock.
#pragma once
#include <cstdint>

namespace pd
{

    struct EncodeSecond
    {
        uint32_t frames = 0;
        uint64_t averageUs = 0;     // handing a frame to the encoder -> its bytes are there
        int freeMemoryPercent = -1; // of the GPU's own memory; -1 = not known, or this GPU has no trouble with it
    };

    // A game that fills the GPU makes every frame wait for it, not the encoder: 12-17 ms instead of 3 at the usual priority, 5-7 at
    // "realtime" (RTX 4050, 2032x912, measured). Realtime is not used from the start, because NVIDIA's encoder is reported to stop
    // for good with it when the GPU's memory runs out.
    class GpuPressure
    {
    public:
        GpuPressure() = default;
        // startRealtime: the tablet's gaming mode asks for it, so memory is not looked at.
        GpuPressure(int width, int height, bool startRealtime);

        bool WantsRealtime() const { return realtime_; }
        // These return whether that changed.
        bool OnSecond(const EncodeSecond &second);
        bool OnFrozen(); // a frame did not come back: never again in this session

    private:
        bool IsSlow(uint64_t averageUs) const;
        bool SetRealtime(bool on);

        uint64_t expectedUs_ = 0; // slower than this is not the encoder itself, even when nothing faster was seen yet
        uint64_t bestUs_ = UINT64_MAX;
        int slowSeconds_ = 0;
        bool realtime_ = false;
        bool asked_ = false;
        bool gaveUp_ = false;
    };

} // namespace pd
