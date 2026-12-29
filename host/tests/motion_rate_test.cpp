// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "session/motion_rate.h"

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

    constexpr int kFps = 60, kKbps = 30000;
    constexpr uint32_t kFull = kKbps * 125 / kFps; // 62500 bytes

    // A stream at 60 fps over a link that carries so many Mbps.
    struct Stream
    {
        MotionRate rate;
        uint64_t now = 1000000;
        int kbps = kKbps, linkKbps = 0;

        Stream() { rate.Restart(2032, 912); }
        void Frames(int count, uint32_t bytes, int linkMbps)
        {
            linkKbps = linkMbps * 1000;
            for (int i = 0; i < count; ++i)
            {
                now += 1000000 / kFps;
                rate.OnFrame(bytes, kbps, kFps, now);
            }
        }
        int Limit() const { return rate.LimitKbps(linkKbps, kFps, now); }
    };

    void AMovingPictureGetsFramesThatTakeThreeMilliseconds()
    {
        Stream s;
        s.Frames(20, kFull, 100);
        const int bytes = s.Limit() * 125 / kFps;
        Expect("3 ms at 100 Mbps", bytes > 37000 && bytes < 38000);
    }

    void AFastLinkIsNoLimit()
    {
        Stream s;
        s.Frames(20, kFull, 600);
        Expect("more than the bitrate", s.Limit() > kKbps);
    }

    void AFrameIsNeverMush()
    {
        Stream s;
        s.Frames(20, kFull, 20);
        const int bytes = s.Limit() * 125 / kFps;
        Expect("smallest size", bytes > 27000 && bytes < 28500);
    }

    void SmallChangesAreNoMotion()
    {
        Stream s;
        s.Frames(40, kFull / 5, 100);
        Expect("typing", s.Limit() == 0);
        s.Frames(8, kFull, 100);
        Expect("a window opens", s.Limit() == 0);
    }

    void ItEndsWithTheMotion()
    {
        Stream s;
        s.Frames(30, kFull, 100);
        Expect("moving", s.Limit() > 0);
        s.Frames(2, kFull / 10, 100);
        Expect("two small frames in a game", s.Limit() > 0);
        s.Frames(4, kFull / 10, 100);
        Expect("small frames", s.Limit() == 0);

        Stream paused;
        paused.Frames(30, kFull, 100);
        paused.now += 60000;
        Expect("before the first sharper frame", paused.Limit() == 0);
        paused.Frames(1, kFull, 100);
        Expect("a lone frame does not start it again", paused.Limit() == 0);
    }

    void AnUnknownLinkIsLeftAlone()
    {
        MotionRate rate;
        rate.Restart(2032, 912);
        uint64_t now = 1000000;
        for (int i = 0; i < 30; ++i)
        {
            rate.OnFrame(kFull, kKbps, kFps, now += 16000);
        }
        Expect("no speed known", rate.LimitKbps(0, kFps, now) == 0);
    }

} // namespace

int main()
{
    AMovingPictureGetsFramesThatTakeThreeMilliseconds();
    AFastLinkIsNoLimit();
    AFrameIsNeverMush();
    SmallChangesAreNoMotion();
    ItEndsWithTheMotion();
    AnUnknownLinkIsLeftAlone();
    if (failures == 0)
        std::printf("all tests passed\n");
    return failures;
}
