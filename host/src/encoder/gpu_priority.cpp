// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "gpu_priority.h"
#include "log.h"
#include "realtime.h"

#include <nvapi.h>
#include <chrono>
#include <utility>

namespace pd
{
    namespace
    {

        constexpr UINT kVendorNvidia = 0x10DE;
        constexpr auto kFrozenCheck = std::chrono::milliseconds(500);

        // D3DKMTSetProcessSchedulingPriorityClass (gdi32): lets our copy/encode work preempt normal GPU work. It also works for a
        // process without administrator rights, and for work that is already queued.
        void SetGpuPriority(bool realtime)
        {
            using Fn = LONG(APIENTRY *)(HANDLE, int);
            const int kHigh = 4, kRealtime = 5; // D3DKMT_SCHEDULINGPRIORITYCLASS_HIGH / _REALTIME
            const auto set = reinterpret_cast<Fn>(GetProcAddress(GetModuleHandleW(L"gdi32.dll"), "D3DKMTSetProcessSchedulingPriorityClass"));
            if (!set)
                return;
            LONG status = set(GetCurrentProcess(), realtime ? kRealtime : kHigh);
            LOGI("gpu scheduling priority %s -> 0x%08lx", realtime ? "REALTIME" : "HIGH", status);
            if (status != 0 && realtime) // not allowed on this system
                LOGI("gpu scheduling priority HIGH -> 0x%08lx", set(GetCurrentProcess(), kHigh));
        }

        // DXGI's budget stays the same however full the memory is (measured), so the driver is asked. -1 = it does not say.
        int FreeNvidiaMemoryPercent()
        {
            static const bool ready = NvAPI_Initialize() == NVAPI_OK;
            NvPhysicalGpuHandle gpus[NVAPI_MAX_PHYSICAL_GPUS]{};
            NvU32 count = 0;
            if (!ready || NvAPI_EnumPhysicalGPUs(gpus, &count) != NVAPI_OK || count == 0)
                return -1;
            NV_GPU_MEMORY_INFO_EX memory{};
            memory.version = NV_GPU_MEMORY_INFO_EX_VER;
            if (NvAPI_GPU_GetMemoryInfoEx(gpus[0], &memory) != NVAPI_OK || memory.dedicatedVideoMemory == 0)
                return -1;
            return int(memory.curAvailableDedicatedVideoMemory * 100 / memory.dedicatedVideoMemory);
        }

    } // namespace

    GpuPriority::GpuPriority(const GpuPriorityOptions &options)
        : options_(options), pressure_(options.width, options.height, options.gamingMode)
    {
        SetGpuPriority(pressure_.WantsRealtime());
        if (options_.automatic || options_.gamingMode)
            thread_ = std::thread([this]
                                  { Run(); });
    }

    GpuPriority::~GpuPriority()
    {
        {
            std::lock_guard lock(mutex_);
            stop_ = true;
        }
        wake_.notify_one();
        if (thread_.joinable())
            thread_.join();
        if (pressure_.WantsRealtime())
            SetGpuPriority(false);
    }

    void GpuPriority::EncodeBegins(uint64_t nowUs)
    {
        if (!watch_.Begins(nowUs))
            return;
        {
            std::lock_guard lock(mutex_); // the thread is asleep, or about to be: without this it could miss the call
        }
        wake_.notify_one();
    }

    void GpuPriority::OnSecond(uint32_t frames, uint64_t averageUs)
    {
        if (frames == 0)
            return; // a still desktop wakes nobody
        {
            std::lock_guard lock(mutex_);
            second_ = {frames, averageUs};
            newSecond_ = true;
        }
        wake_.notify_one();
    }

    void GpuPriority::Run()
    {
        std::unique_lock lock(mutex_);
        const auto somethingToDo = [this]
        { return stop_ || newSecond_; };
        while (true)
        {
            // Only at realtime can the encoder freeze, and only while it is given frames.
            if (!pressure_.WantsRealtime())
                wake_.wait(lock, somethingToDo);
            else if (watch_.FallAsleep(NowUs()))
                wake_.wait(lock, [&]
                           { return somethingToDo() || !watch_.IsAsleep(); });
            else
                wake_.wait_for(lock, kFrozenCheck, somethingToDo);
            if (stop_)
                return;
            const bool news = std::exchange(newSecond_, false);
            EncodeSecond second = second_;
            lock.unlock();
            if (watch_.IsFrozen(NowUs()))
            {
                if (pressure_.OnFrozen())
                    Apply("the encoder does not come back");
            }
            else if (news)
            {
                if (options_.vendorId == kVendorNvidia)
                    second.freeMemoryPercent = FreeNvidiaMemoryPercent();
                if (options_.automatic && pressure_.OnSecond(second))
                    Apply(pressure_.WantsRealtime() ? "frames wait for a busy GPU" : "the GPU's memory is nearly full");
            }
            lock.lock();
        }
    }

    void GpuPriority::Apply(const char *why)
    {
        LOGI("gpu: %s (encode %.1f ms)", why, double(second_.averageUs) / 1000.0);
        SetGpuPriority(pressure_.WantsRealtime());
    }

} // namespace pd
