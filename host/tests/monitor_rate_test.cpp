// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "session/monitor_rate.h"

#include <algorithm>
#include <cstdio>
#include <utility>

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

    constexpr GpuSituation kPluggedIn{};

    void AutoDoublesSlowTablets()
    {
        Expect("60", MonitorRate(60, L"auto", kPluggedIn) == 120);
        Expect("90", MonitorRate(90, L"auto", kPluggedIn) == 180);
        Expect("120 is fast already", MonitorRate(120, L"auto", kPluggedIn) == 120);
    }

    void AutoSparesTheBatteryAndTheGame()
    {
        Expect("battery", MonitorRate(60, L"auto", {.gaming = false, .onBattery = true}) == 60);
        Expect("game", MonitorRate(60, L"auto", {.gaming = true, .onBattery = false}) == 60);
    }

    void TheUsersChoiceWins()
    {
        Expect("never", MonitorRate(60, L"0", kPluggedIn) == 60);
        Expect("always", MonitorRate(120, L"1", {.gaming = true, .onBattery = true}) == 240);
        Expect("not past 240 Hz", MonitorRate(144, L"1", kPluggedIn) == 144);
        Expect("a typo is auto", MonitorRate(60, L"yes", kPluggedIn) == 120);
    }

    // Frames sent in one second when every third frame of the monitor comes wobbleUs early, as some do.
    int FramesSentInASecond(int streamHz, int monitorHz, uint64_t wobbleUs)
    {
        const uint64_t refreshUs = 1000000 / uint64_t(monitorHz);
        uint64_t lastSent = 0;
        int sent = 1;
        for (uint64_t i = 1; i < uint64_t(monitorHz); ++i)
        {
            const uint64_t frameUs = i * refreshUs - (i % 3 == 0 ? wobbleUs : 0);
            if (frameUs - lastSent >= FrameSpacingUs(streamHz))
            {
                lastSent = frameUs;
                ++sent;
            }
        }
        return sent;
    }

    void EveryTabletRefreshGetsAFrame()
    {
        Expect("same rate", FramesSentInASecond(60, 60, 300) == 60);
        Expect("monitor twice as fast", FramesSentInASecond(60, 120, 300) == 60);
        Expect("90 on 180", FramesSentInASecond(90, 180, 300) == 90);
        Expect("120 on 240", FramesSentInASecond(120, 240, 300) == 120);
    }

    void AFasterMonitorDoesNotSendMoreFrames()
    {
        Expect("60 on 120, steady", FramesSentInASecond(60, 120, 0) == 60);
        Expect("120 on 240, steady", FramesSentInASecond(120, 240, 0) == 120);
    }

    struct Pictures
    {
        int sent = 0;
        uint64_t oldestUs = 0;
    };

    // One second of a program that draws on every refresh, through the stream loop's steps: sleep the spacing, take the newest frame,
    // wait for a newer one if that pays. Encoding and sending takes busyUs.
    Pictures StreamASecond(int streamHz, int monitorHz, uint64_t busyUs)
    {
        const uint64_t refreshUs = 1000000 / uint64_t(monitorHz);
        Pictures result;
        for (uint64_t now = 0; now < 1000000;)
        {
            uint64_t age = now % refreshUs;
            if (const uint64_t wait = WaitForNewerUs(age, monitorHz); wait > 0 && age + wait >= refreshUs)
            {
                now += refreshUs - age;
                age = 0;
            }
            // The first few frames find the beat.
            if (++result.sent > 3)
                result.oldestUs = std::max(result.oldestUs, age);
            now += std::max(FrameSpacingUs(streamHz), busyUs);
        }
        return result;
    }

    void AFasterMonitorSendsFreshFrames()
    {
        for (const auto &[streamHz, monitorHz] : {std::pair{60, 120}, {90, 180}, {120, 240}})
        {
            const Pictures pictures = StreamASecond(streamHz, monitorHz, 3000);
            Expect("no old frame", pictures.oldestUs == 0);
            Expect("still the tablet's rate", pictures.sent >= streamHz && pictures.sent <= streamHz + 2);
        }
    }

    void AFrameThatIsNewGoesAtOnce()
    {
        Expect("just drawn", WaitForNewerUs(0, 120) == 0);
        Expect("fresher than the next is near", WaitForNewerUs(4000, 120) == 0);
    }

    void ALoneChangeIsHeldForHalfARefreshAtMost()
    {
        Expect("the longest wait", WaitForNewerUs(4200, 120) <= 8333 / 2 + 500);
        Expect("nothing newer came", WaitForNewerUs(9000, 120) == 0);
    }

} // namespace

int main()
{
    AutoDoublesSlowTablets();
    AutoSparesTheBatteryAndTheGame();
    TheUsersChoiceWins();
    EveryTabletRefreshGetsAFrame();
    AFasterMonitorDoesNotSendMoreFrames();
    AFasterMonitorSendsFreshFrames();
    AFrameThatIsNewGoesAtOnce();
    ALoneChangeIsHeldForHalfARefreshAtMost();
    if (failures == 0)
        std::puts("monitor_rate: all tests passed");
    return failures == 0 ? 0 : 1;
}
