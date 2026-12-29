// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
// This process's place in the GPU's queue: high next to desktop programs, realtime while a game fills the GPU (gpu_pressure.h).
#pragma once
#include "encode_watch.h"
#include "gpu_pressure.h"

#include <windows.h>
#include <condition_variable>
#include <mutex>
#include <thread>

namespace pd
{

    struct GpuPriorityOptions
    {
        UINT vendorId = 0; // of the GPU that encodes
        int width = 0, height = 0;
        bool gamingMode = false; // realtime from the start
        bool automatic = true;   // and otherwise when frames have to wait
    };

    // Asking the driver for its free memory or for another priority takes up to 3 ms, so it happens on a thread of its own, which
    // also is there to help when the encoder does not come back.
    class GpuPriority
    {
    public:
        explicit GpuPriority(const GpuPriorityOptions &options);
        ~GpuPriority(); // back to high

        // Stream thread. None of these waits for the driver.
        void EncodeBegins(uint64_t nowUs);
        void EncodeEnds() { watch_.Ends(); }
        void OnSecond(uint32_t frames, uint64_t averageUs);

    private:
        void Run();
        void Apply(const char *why);

        const GpuPriorityOptions options_;
        EncodeWatch watch_;
        std::mutex mutex_;
        std::condition_variable wake_;
        EncodeSecond second_;
        bool newSecond_ = false, stop_ = false;
        GpuPressure pressure_; // the thread's, once it runs
        std::thread thread_;
    };

} // namespace pd
