// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "capture/wgc_failures.h"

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

    void FailTimes(WgcFailures &wgc, int times)
    {
        for (int i = 0; i < times; ++i)
            wgc.Failed();
    }

    void OnlyLastingFailureNeedsTheOtherGpu()
    {
        WgcFailures wgc;
        FailTimes(wgc, 14);
        Expect("it may still start by itself", !wgc.NeedsOtherGpu());
        FailTimes(wgc, 1);
        Expect("it does not", wgc.NeedsOtherGpu());
    }

    void AStartInBetweenBeginsTheCountAgain()
    {
        WgcFailures wgc;
        FailTimes(wgc, 14);
        wgc.Worked();
        FailTimes(wgc, 14);
        Expect("never 15 in a row", !wgc.NeedsOtherGpu());
    }

    void ALockedPcNeverNeedsTheOtherGpu()
    {
        WgcFailures wgc;
        for (int i = 0; i < 1000; ++i)
            wgc.FailedWhileLocked(uint64_t(i) * kSecond);
        Expect("locked all night", !wgc.NeedsOtherGpu());
    }

    void ALockedPcIsTriedLessOften()
    {
        WgcFailures wgc;
        Expect("the first try is at once", !wgc.TooEarlyWhileLocked(kSecond));
        wgc.FailedWhileLocked(kSecond);
        Expect("not again right away", wgc.TooEarlyWhileLocked(kSecond + kSecond / 5));
        Expect("until 2 s later", wgc.TooEarlyWhileLocked(3 * kSecond - 1) && !wgc.TooEarlyWhileLocked(3 * kSecond));
    }

} // namespace

int main()
{
    OnlyLastingFailureNeedsTheOtherGpu();
    AStartInBetweenBeginsTheCountAgain();
    ALockedPcNeverNeedsTheOtherGpu();
    ALockedPcIsTriedLessOften();
    if (failures == 0)
        std::puts("wgc_failures: all tests passed");
    return failures;
}
