// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "encoder/gpu_pressure.h"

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

    constexpr EncodeSecond kFree{60, 2800, 60}, kBusy{60, 13000, 60};

    GpuPressure Auto() { return GpuPressure(2032, 912, false); }

    void AGameThatFillsTheGpuGetsUsToTheFront()
    {
        GpuPressure p = Auto();
        Expect("calm", !p.OnSecond(kFree) && !p.WantsRealtime());
        Expect("one slow second says nothing", !p.OnSecond(kBusy));
        Expect("two do", p.OnSecond(kBusy) && p.WantsRealtime());
        Expect("told once", !p.OnSecond(kFree) && p.WantsRealtime());
    }

    void AGameThatRanBeforeTheTabletConnectedIsNoticedToo()
    {
        GpuPressure p = Auto();
        p.OnSecond(kBusy);
        Expect("never saw a fast second", p.OnSecond(kBusy) && p.WantsRealtime());
    }

    void SlowSecondsMustFollowEachOther()
    {
        GpuPressure p = Auto();
        p.OnSecond(kBusy);
        p.OnSecond(kFree);
        Expect("not in a row", !p.OnSecond(kBusy) && !p.WantsRealtime());
    }

    void AFastEncoderNeedNotReachTheLimitOfASlowOne()
    {
        GpuPressure p = Auto();
        p.OnSecond({60, 2000, 60});
        p.OnSecond({60, 5500, 60});
        Expect("much slower than it was", p.OnSecond({60, 5500, 60}));
        GpuPressure q = Auto();
        q.OnSecond({60, 4000, 60});
        q.OnSecond({60, 5500, 60});
        Expect("a little slower", !q.OnSecond({60, 5500, 60}));
        GpuPressure small = Auto();
        small.OnSecond({60, 1000, 60});
        small.OnSecond({60, 2500, 60});
        Expect("many times slower, yet only 1.5 ms", !small.OnSecond({60, 2500, 60}));
    }

    void AQuietDesktopTellsNothing()
    {
        GpuPressure p = Auto();
        for (int i = 0; i < 5; ++i)
            Expect("lone frames", !p.OnSecond({5, 14000, 60}));
    }

    void FullMemoryKeepsItAway()
    {
        GpuPressure p = Auto();
        p.OnSecond({60, 13000, 7});
        Expect("not enough room", !p.OnSecond({60, 13000, 7}));
        Expect("room again", p.OnSecond({60, 13000, 12}));
        Expect("a little less is no reason to go back", !p.OnSecond({60, 6000, 7}) && p.WantsRealtime());
        Expect("nearly full", p.OnSecond({60, 6000, 4}) && !p.WantsRealtime());
    }

    void UnknownMemoryIsNoReasonAgainstIt()
    {
        GpuPressure p = Auto();
        p.OnSecond({60, 13000, -1});
        Expect("unknown", p.OnSecond({60, 13000, -1}));
        Expect("stays", !p.OnSecond({60, 6000, -1}) && p.WantsRealtime());
    }

    void AFrozenEncoderEndsItForGood()
    {
        for (const bool asked : {false, true})
        {
            GpuPressure p(2032, 912, asked);
            p.OnSecond(kBusy);
            p.OnSecond(kBusy);
            Expect("frozen", p.OnFrozen() && !p.WantsRealtime());
            for (int i = 0; i < 5; ++i)
                Expect("never again", !p.OnSecond(kBusy) && !p.WantsRealtime());
        }
    }

    void GamingModeKeepsWhatTheUserAskedFor()
    {
        GpuPressure p(2032, 912, true);
        Expect("from the start", p.WantsRealtime());
        Expect("whatever the memory", !p.OnSecond({60, 6000, 1}) && p.WantsRealtime());
    }

} // namespace

int main()
{
    AGameThatFillsTheGpuGetsUsToTheFront();
    AGameThatRanBeforeTheTabletConnectedIsNoticedToo();
    SlowSecondsMustFollowEachOther();
    AFastEncoderNeedNotReachTheLimitOfASlowOne();
    AQuietDesktopTellsNothing();
    FullMemoryKeepsItAway();
    UnknownMemoryIsNoReasonAgainstIt();
    AFrozenEncoderEndsItForGood();
    GamingModeKeepsWhatTheUserAskedFor();
    if (failures == 0)
        std::printf("all tests passed\n");
    return failures;
}
