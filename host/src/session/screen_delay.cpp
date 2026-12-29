// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "screen_delay.h"

#include <algorithm>
#include <iterator>

namespace pd
{
    namespace
    {

        constexpr uint64_t kPlausibleUs = 5000000; // anything longer was a paused tablet or a wrapped number, not a delay
        constexpr size_t kSamplesForSlowest = 40;

        uint32_t Percentile(std::vector<uint32_t> values, double part)
        {
            const auto at = values.begin() + ptrdiff_t(std::min(values.size() - 1, size_t(part * double(values.size()))));
            std::nth_element(values.begin(), at, values.end());
            return *at;
        }

        template <class Samples, class Value>
        std::vector<uint32_t> Values(const Samples &samples, Value value)
        {
            std::vector<uint32_t> values;
            values.reserve(samples.size());
            for (const auto &sample : samples)
                values.push_back(value(sample));
            return values;
        }

    } // namespace

    const wchar_t *DelayPartName(DelayPart part)
    {
        switch (part)
        {
        case DelayPart::Pc:
            return L"PC";
        case DelayPart::Link:
            return L"link";
        case DelayPart::Decode:
            return L"decode";
        case DelayPart::Display:
            return L"display";
        default:
            return L"?";
        }
    }

    void ScreenDelay::Sent(uint64_t ptsUs, uint64_t changedUs, uint64_t sentUs)
    {
        std::lock_guard lock(mutex_);
        sent_[nextSent_] = {ptsUs, changedUs, sentUs, 0};
        nextSent_ = (nextSent_ + 1) % sent_.size();
    }

    void ScreenDelay::Arrived(uint64_t ptsUs, uint64_t ackUs)
    {
        std::lock_guard lock(mutex_);
        const auto frame = std::find_if(sent_.begin(), sent_.end(), [&](const SentFrame &f)
                                        { return f.ptsUs == ptsUs; });
        if (frame != sent_.end())
            frame->ackUs = ackUs;
    }

    void ScreenDelay::Shown(const FrameShownReport &report, uint64_t nowUs, uint32_t rttUs)
    {
        std::lock_guard lock(mutex_);
        const auto frame = std::find_if(sent_.begin(), sent_.end(), [&](const SentFrame &f)
                                        { return f.changedUs != 0 && f.ptsUs == report.ptsUs; });
        if (frame == sent_.end())
            return;
        const uint64_t after = frame->changedUs + report.agoUs + rttUs / 2;
        if (nowUs <= after || nowUs - after > kPlausibleUs)
            return;
        const bool partsKnown = frame->sentUs >= frame->changedUs && frame->ackUs >= frame->sentUs;
        Sample sample{uint32_t(nowUs - after), {}, report.onScreen, partsKnown};
        if (partsKnown)
            sample.partUs = {uint32_t(frame->sentUs - frame->changedUs), uint32_t(frame->ackUs - frame->sentUs)};
        sample.partUs[size_t(DelayPart::Decode)] = report.decodeUs;
        sample.partUs[size_t(DelayPart::Display)] = report.displayUs;
        samples_[nextSample_] = sample;
        nextSample_ = (nextSample_ + 1) % samples_.size();
        sampleCount_ = std::min(sampleCount_ + 1, samples_.size());
    }

    ScreenDelay::Summary ScreenDelay::Summarize() const
    {
        std::vector<Sample> samples;
        {
            std::lock_guard lock(mutex_);
            samples.assign(samples_.begin(), samples_.begin() + ptrdiff_t(sampleCount_));
        }
        Summary s;
        if (samples.empty())
            return s;
        s.samples = int(samples.size());
        const std::vector<uint32_t> totals = Values(samples, [](const Sample &sample)
                                                    { return sample.totalUs; });
        const auto usualMs = [&](DelayPart part)
        { return Percentile(Values(samples, [part](const Sample &sample)
                                   { return sample.partUs[size_t(part)]; }),
                            0.5) /
                 1000.0; };
        s.medianMs = Percentile(totals, 0.5) / 1000.0;
        s.p95Ms = Percentile(totals, 0.95) / 1000.0;
        s.decodeMs = usualMs(DelayPart::Decode);
        s.displayMs = usualMs(DelayPart::Display);
        s.onScreen = std::all_of(samples.begin(), samples.end(), [](const Sample &sample)
                                 { return sample.onScreen; });
        FindSlowPart(samples, s);
        return s;
    }

    void ScreenDelay::FindSlowPart(const std::vector<Sample> &samples, Summary &s)
    {
        const auto known = [](const Sample &sample)
        { return sample.partsKnown; };
        if (samples.size() < kSamplesForSlowest || !std::all_of(samples.begin(), samples.end(), known))
            return;
        const uint32_t slowFromUs = Percentile(Values(samples, [](const Sample &sample)
                                                      { return sample.totalUs; }),
                                               0.9);
        std::vector<Sample> slowest;
        std::copy_if(samples.begin(), samples.end(), std::back_inserter(slowest), [&](const Sample &sample)
                     { return sample.totalUs >= slowFromUs; });
        for (size_t part = 0; part < size_t(DelayPart::Count); ++part)
        {
            const auto value = [part](const Sample &sample)
            { return sample.partUs[part]; };
            const double longerMs = (double(Percentile(Values(slowest, value), 0.5)) - double(Percentile(Values(samples, value), 0.5))) / 1000.0;
            if (s.slowPart != DelayPart::Count && longerMs <= s.slowPartMs)
                continue;
            s.slowPart = DelayPart(part);
            s.slowPartMs = longerMs;
        }
    }

} // namespace pd
