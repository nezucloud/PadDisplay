// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "session/screen_delay.h"

#include <array>
#include <cmath>
#include <cstdio>
#include <initializer_list>

using namespace pd;

namespace
{

    int failures = 0;

    void Expect(const char *test, bool passed)
    {
        if (passed)
            return;
        std::printf("FAILED %s\n", test);
        ++failures;
    }

    bool Near(double a, double b) { return std::abs(a - b) < 0.001; }

    FrameShownReport Report(uint64_t pts, uint32_t agoUs) { return {pts, agoUs, 7000, 9000, true}; }

    void TheReportsWayBackIsTakenOff()
    {
        ScreenDelay delay;
        delay.Sent(500, 1000000, 0);
        delay.Shown(Report(500, 2000), 1036000, 8000); // 36 ms later, 2 ms of them on the tablet after showing, 4 ms on the way back
        const auto s = delay.Summarize();
        Expect("one sample", s.samples == 1);
        Expect("30 ms", Near(s.medianMs, 30));
        Expect("parts", Near(s.decodeMs, 7) && Near(s.displayMs, 9));
        Expect("on screen", s.onScreen);
    }

    void AFrameWithNothingNewIsNotMeasured()
    {
        ScreenDelay delay;
        delay.Sent(500, 0, 0);
        delay.Shown(Report(500, 0), 1036000, 0);
        Expect("no sample", delay.Summarize().samples == 0);
    }

    void AnUnknownFrameIsIgnored()
    {
        ScreenDelay delay;
        delay.Sent(500, 1000000, 0);
        delay.Shown(Report(501, 0), 1036000, 0);
        Expect("no sample", delay.Summarize().samples == 0);
    }

    void NonsenseFromTheTabletIsIgnored()
    {
        ScreenDelay delay;
        delay.Sent(500, 1000000, 0);
        delay.Shown(Report(500, 0xFFFFFFFF), 1036000, 0); // shown before it was drawn
        delay.Shown(Report(500, 0), 900000000, 0);        // minutes later
        Expect("no sample", delay.Summarize().samples == 0);
    }

    void OldSamplesMakeRoom()
    {
        ScreenDelay delay;
        for (uint64_t i = 0; i < 250; ++i)
        {
            const uint64_t drawn = 1000000 + i * 10000;
            delay.Sent(i, drawn, 0);
            delay.Shown(Report(i, 0), drawn + (i < 150 ? 90000 : 20000), 0);
        }
        const auto s = delay.Summarize();
        Expect("a bounded number", s.samples == 100);
        Expect("only the newest", Near(s.p95Ms, 20));
    }

    void OneSlowFrameShowsInThePercentileOnly()
    {
        ScreenDelay delay;
        for (uint64_t i = 0; i < 20; ++i)
        {
            delay.Sent(i, 1000000, 0);
            delay.Shown(Report(i, 0), 1000000 + (i == 3 ? 80000 : 20000), 0);
        }
        const auto s = delay.Summarize();
        Expect("median", Near(s.medianMs, 20));
        Expect("95th percentile", Near(s.p95Ms, 80));
    }

    void OneGuessMakesTheSummaryAGuess()
    {
        ScreenDelay delay;
        delay.Sent(1, 1000000, 0);
        delay.Shown({1, 0, 0, 0, false}, 1020000, 0);
        Expect("not on screen", !delay.Summarize().onScreen);
    }

    // Frames 10 ms apart that take 4 ms on the PC, 6 on the link, 5 to decode and 3 to show; every tenth takes longer in one step.
    ScreenDelay::Summary WithSlowFrames(DelayPart slow, uint32_t longerUs)
    {
        ScreenDelay delay;
        for (uint64_t i = 0; i < 60; ++i)
        {
            const uint64_t drawn = 1000000 + i * 10000;
            std::array<uint32_t, 4> us{4000, 6000, 5000, 3000};
            if (i % 10 == 5)
                us[size_t(slow)] += longerUs;
            const uint64_t sent = drawn + us[0], arrived = sent + us[1];
            delay.Sent(i, drawn, sent);
            delay.Arrived(i, arrived);
            delay.Shown({i, 0, us[2], us[3], true}, arrived + us[2] + us[3], 0);
        }
        return delay.Summarize();
    }

    void TheSlowestFramesNameTheirStep()
    {
        for (const DelayPart part : {DelayPart::Pc, DelayPart::Link, DelayPart::Decode, DelayPart::Display})
        {
            const auto s = WithSlowFrames(part, 15000);
            Expect("which", s.slowPart == part);
            Expect("how much", Near(s.slowPartMs, 15));
            Expect("the others are not affected", Near(s.medianMs, 18));
        }
    }

    void WithoutAcksNoStepIsBlamed()
    {
        ScreenDelay delay;
        for (uint64_t i = 0; i < 60; ++i)
        {
            delay.Sent(i, 1000000 + i * 10000, 1004000 + i * 10000);
            delay.Shown(Report(i, 0), 1036000 + i * 10000, 0);
        }
        Expect("unknown", delay.Summarize().slowPart == DelayPart::Count);
    }

} // namespace

int main()
{
    TheReportsWayBackIsTakenOff();
    AFrameWithNothingNewIsNotMeasured();
    AnUnknownFrameIsIgnored();
    NonsenseFromTheTabletIsIgnored();
    OldSamplesMakeRoom();
    OneSlowFrameShowsInThePercentileOnly();
    OneGuessMakesTheSummaryAGuess();
    TheSlowestFramesNameTheirStep();
    WithoutAcksNoStepIsBlamed();
    if (failures == 0)
        std::puts("screen_delay: all tests passed");
    return failures == 0 ? 0 : 1;
}
