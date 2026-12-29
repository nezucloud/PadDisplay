// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "session/flow_control.h"

#include <cstdio>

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

    constexpr uint64_t kSecond = 1000000;

    void TheLimitFollowsTheWayToTheTablet()
    {
        FlowControl flow;
        Expect("before the first ping", flow.FramesInFlight(120) == 3);
        flow.OnRtt(3000, kSecond);
        Expect("near: one on its way, one behind it", flow.FramesInFlight(120) == 2);
        FlowControl far;
        far.OnRtt(50000, kSecond);
        Expect("far: enough for every frame at 120 fps", far.FramesInFlight(120) == 8);
        Expect("far: fewer at 60 fps", far.FramesInFlight(60) == 5);
        FlowControl moon;
        moon.OnRtt(2000000, kSecond);
        Expect("never without end", moon.FramesInFlight(120) == 12);
    }

    void AQueueWeBuildDoesNotRaiseTheLimit()
    {
        FlowControl flow;
        flow.OnRtt(3000, 1 * kSecond);
        for (uint64_t s = 2; s < 50; ++s)
            flow.OnRtt(90000, s * kSecond);
        Expect("the shortest ping counts", flow.FramesInFlight(120) == 2);
    }

    void AChangedLinkIsNoticedWithinAMinute()
    {
        FlowControl flow;
        flow.OnRtt(3000, 1 * kSecond);
        for (uint64_t s = 2; s < 70; ++s)
            flow.OnRtt(50000, s * kSecond);
        Expect("the old ping is forgotten", flow.FramesInFlight(120) == 8);
    }

    void WaitingOnALongWayIsNoCongestion()
    {
        FlowControl flow;
        flow.OnRtt(50000, kSecond);
        Expect("acks are far, not late", flow.Judge({45, 55000, 400000}, 120) != LinkState::Congested);
    }

    void ALinkTooSlowFromTheStartIsCongested()
    {
        FlowControl flow;
        flow.OnRtt(48000, kSecond);
        Expect("the ping shows it", flow.Judge({45, 74000, 400000}, 120) == LinkState::Congested);
    }

    void ADelayThatGrowsIsCongestion()
    {
        FlowControl flow;
        flow.OnRtt(4000, kSecond);
        Expect("a good second", flow.Judge({118, 5000, 0}, 120) == LinkState::Clear);
        Expect("late frames", flow.Judge({60, 45000, 0}, 120) == LinkState::Congested);
        Expect("queueing at the limit", flow.Judge({60, 16000, 300000}, 120) == LinkState::Congested);
        Expect("a little worse is neither", flow.Judge({110, 16000, 20000}, 120) == LinkState::Unsure);
    }

    void AnIdleDesktopSaysNothing()
    {
        FlowControl flow;
        flow.OnRtt(4000, kSecond);
        Expect("no verdict", flow.Judge({3, 2000, 0}, 120) == LinkState::Unsure);
        Expect("and no baseline", flow.BaseUs() == 0);
    }

    void TheBaselineFollowsALinkThatGotSlower()
    {
        FlowControl flow;
        flow.Judge({100, 5000, 0}, 120);
        for (int i = 0; i < 20; ++i)
            flow.Judge({100, 20000, 0}, 120);
        Expect("the old best second is forgotten", flow.BaseUs() == 20000);
    }

} // namespace

int main()
{
    TheLimitFollowsTheWayToTheTablet();
    AQueueWeBuildDoesNotRaiseTheLimit();
    AChangedLinkIsNoticedWithinAMinute();
    WaitingOnALongWayIsNoCongestion();
    ALinkTooSlowFromTheStartIsCongested();
    ADelayThatGrowsIsCongestion();
    AnIdleDesktopSaysNothing();
    TheBaselineFollowsALinkThatGotSlower();
    if (failures == 0)
        std::puts("flow_control: all tests passed");
    return failures == 0 ? 0 : 1;
}
