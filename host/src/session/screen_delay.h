// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
// How long a change on the PC takes to reach the tablet's screen, from the tablet's FrameShown reports.
#pragma once
#include <array>
#include <cstdint>
#include <mutex>
#include <vector>

namespace pd
{

    // What a FrameShown message says. The times are the tablet's own durations, so its clock need not match the PC's.
    struct FrameShownReport
    {
        uint64_t ptsUs = 0;
        uint32_t agoUs = 0;     // shown (or, not onScreen, handed to the display) this long before the message was sent
        uint32_t decodeUs = 0;  // read from the network -> decoded
        uint32_t displayUs = 0; // decoded -> shown
        bool onScreen = false;  // false = this tablet cannot tell when a frame is on the screen
    };

    // The steps a frame goes through, in this order.
    enum class DelayPart
    {
        Pc,      // Windows drew it -> sent
        Link,    // sent -> acknowledged
        Decode,  // read from the network -> decoded
        Display, // decoded -> shown
        Count
    };
    const wchar_t *DelayPartName(DelayPart part);

    class ScreenDelay
    {
    public:
        struct Summary
        {
            int samples = 0;
            double medianMs = 0, p95Ms = 0; // Windows drew it -> the tablet shows it
            double decodeMs = 0, displayMs = 0;
            bool onScreen = false;
            // The slowest tenth of them: which step takes the most longer than it usually does, and how much.
            DelayPart slowPart = DelayPart::Count; // Count = the steps are not known
            double slowPartMs = 0;
        };

        // changedUs: when Windows drew what is in this frame (0 = nothing new in it, not measured).
        void Sent(uint64_t ptsUs, uint64_t changedUs, uint64_t sentUs);
        void Arrived(uint64_t ptsUs, uint64_t ackUs);
        // nowUs: when the report arrived. Half the round trip is taken as its way back.
        void Shown(const FrameShownReport &report, uint64_t nowUs, uint32_t rttUs);
        // Over the newest samples, about ten seconds' worth.
        Summary Summarize() const;

    private:
        struct SentFrame
        {
            uint64_t ptsUs = 0, changedUs = 0, sentUs = 0, ackUs = 0;
        };
        struct Sample
        {
            uint32_t totalUs = 0;
            std::array<uint32_t, size_t(DelayPart::Count)> partUs{};
            bool onScreen = false;
            bool partsKnown = false;
        };
        static void FindSlowPart(const std::vector<Sample> &samples, Summary &s);

        mutable std::mutex mutex_;         // held for a few instructions: the capture thread takes it once per frame
        std::array<SentFrame, 64> sent_{}; // far more than can be on their way at once
        size_t nextSent_ = 0;
        std::array<Sample, 100> samples_{};
        size_t nextSample_ = 0, sampleCount_ = 0;
    };

} // namespace pd
