// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "session/link_speed.h"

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

    constexpr uint32_t kRttUs = 3000, kBytes = 62500;

    void Frames(LinkSpeed &speed, int count, uint32_t bytes, uint64_t onLinkUs, uint32_t rttUs = kRttUs)
    {
        static uint64_t now = 1000000;
        for (int i = 0; i < count; ++i, now += 100000)
            speed.OnAck(bytes, now, now + rttUs + onLinkUs, rttUs);
    }

    void AFrameAloneTellsTheSpeed()
    {
        LinkSpeed speed;
        Frames(speed, 14, kBytes, 5000);
        Expect("not enough frames yet", speed.CarriesKbps() == 0);
        Frames(speed, 1, kBytes, 5000);
        Expect("62500 bytes in 5 ms", speed.CarriesKbps() == 100000);
    }

    void AFewHeldUpFramesChangeNothing()
    {
        LinkSpeed speed;
        Frames(speed, 15, kBytes, 5000);
        Frames(speed, 3, kBytes, 45000);
        Expect("the middle counts", speed.CarriesKbps() == 100000);
    }

    void SmallFramesSayNothing()
    {
        LinkSpeed speed;
        Frames(speed, 15, kBytes, 5000);
        Frames(speed, 20, 9000, 20000);
        Expect("their time is the way itself", speed.CarriesKbps() == 100000);
    }

    void WithoutAPingNothingIsKnown()
    {
        LinkSpeed speed;
        Frames(speed, 20, kBytes, 5000, 0);
        Expect("no round trip known", speed.CarriesKbps() == 0);
    }

} // namespace

int main()
{
    AFrameAloneTellsTheSpeed();
    AFewHeldUpFramesChangeNothing();
    SmallFramesSayNothing();
    WithoutAPingNothingIsKnown();
    if (failures == 0)
        std::printf("link_speed: all tests passed\n");
    return failures;
}
