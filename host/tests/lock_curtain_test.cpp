// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "secure/lock_curtain.h"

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

    constexpr unsigned kNever = 1000000;

    // A locked PC: the clock appears at some time, and the click that counts brings up the sign-in screen 300 ms later.
    struct LockedPc
    {
        unsigned clockAtMs = 0;
        bool dark = false; // its screen is off: no clock until something wakes it
        int clickThatCounts = 1;

        unsigned nowMs = 0, signInAtMs = kNever;
        int clicks = 0, wakes = 0;

        bool SignInUp() const { return nowMs >= signInAtMs; }

        bool Lift()
        {
            return LiftLockCurtain({[this]
                                    { return SignInUp(); },
                                    [this]
                                    { return Click(); },
                                    [this]
                                    { Wake(); },
                                    [this](unsigned ms)
                                    { nowMs += ms; }});
        }

        void Wake()
        {
            ++wakes;
            if (std::exchange(dark, false))
                clockAtMs = nowMs + 800; // measured: 789 ms
        }

        bool Click()
        {
            if (dark || nowMs < clockAtMs || SignInUp())
                return false;
            if (++clicks == clickThatCounts)
                signInAtMs = nowMs + 300;
            return true;
        }
    };

    void ASignInScreenThatIsUpIsUsedAtOnce()
    {
        LockedPc pc;
        pc.signInAtMs = 0;
        Expect("a sign-in screen that is up is ready", pc.Lift());
        Expect("a sign-in screen that is up is not clicked", pc.clicks == 0);
        Expect("a sign-in screen that is up costs no wait", pc.nowMs == 0);
    }

    void OneClickLiftsTheClock()
    {
        LockedPc pc;
        Expect("the clock is lifted", pc.Lift());
        Expect("one click is enough", pc.clicks == 1);
        Expect("the field gets time to take the focus", pc.nowMs >= pc.signInAtMs + 300);
    }

    void ADarkScreenIsWokenForItsClock()
    {
        LockedPc pc;
        pc.dark = true;
        Expect("a dark screen is woken and its clock lifted", pc.Lift());
        Expect("the clock of a woken screen is clicked once", pc.clicks == 1);
        Expect("the tablet still waits by then", pc.nowMs <= 3000);
    }

    void AClockThatIsThereNeedsNoWaking()
    {
        LockedPc pc;
        pc.Lift();
        Expect("a clock that is there needs no waking", pc.wakes == 0);
    }

    void AClockThatIsStillComingIsWaitedFor()
    {
        LockedPc pc;
        pc.clockAtMs = 600;
        Expect("a late clock is lifted", pc.Lift());
    }

    void ALostClickIsRepeated()
    {
        LockedPc pc;
        pc.clickThatCounts = 2;
        Expect("a second click lifts the clock", pc.Lift());
        Expect("clicks are not a burst", pc.clicks == 2);
    }

    void AnUnlockedPcIsLeftAloneSoon()
    {
        LockedPc pc;
        pc.clockAtMs = kNever;
        Expect("without a clock nothing is ready", !pc.Lift());
        Expect("without a clock nothing is clicked", pc.clicks == 0);
        Expect("without a clock the wait is short", pc.nowMs <= 3000);
    }

    void AClockThatStaysIsGivenUp()
    {
        LockedPc pc;
        pc.clickThatCounts = 1000;
        Expect("a clock that stays is no sign-in screen", !pc.Lift());
        Expect("a clock that stays is given up", pc.nowMs <= 5000);
    }

} // namespace

int main()
{
    ASignInScreenThatIsUpIsUsedAtOnce();
    OneClickLiftsTheClock();
    ADarkScreenIsWokenForItsClock();
    AClockThatIsThereNeedsNoWaking();
    AClockThatIsStillComingIsWaitedFor();
    ALostClickIsRepeated();
    AnUnlockedPcIsLeftAloneSoon();
    AClockThatStaysIsGivenUp();
    if (failures == 0)
        std::printf("all tests passed\n");
    return failures;
}
