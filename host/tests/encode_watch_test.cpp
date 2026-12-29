// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "encoder/encode_failures.h"
#include "encoder/encode_watch.h"

#include <cstdio>
#include <thread>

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

    constexpr uint64_t kSecond = 1000000, kFrame = 16667, kEncode = 5000;

    // A game: one frame after the other, each encoded for 5 ms.
    uint64_t Play(EncodeWatch &watch, uint64_t from, int frames)
    {
        for (int i = 0; i < frames; ++i)
        {
            watch.Begins(from + uint64_t(i) * kFrame);
            watch.Ends();
        }
        return from + uint64_t(frames - 1) * kFrame + kEncode;
    }

    void TheWatcherStaysAwakeBetweenTwoFrames()
    {
        EncodeWatch watch;
        const uint64_t now = Play(watch, kSecond, 60);
        Expect("no sleep in the pause between frames", !watch.FallAsleep(now));
        watch.Begins(now + kFrame);
        Expect("a frame of that game freezes", watch.IsFrozen(now + kFrame + 2 * kSecond));
        Expect("not at once", !watch.IsFrozen(now + kFrame + kSecond / 2));
    }

    void AStillPictureLetsItSleep()
    {
        EncodeWatch watch;
        const uint64_t now = Play(watch, kSecond, 60) + 2 * kSecond;
        Expect("asleep", watch.FallAsleep(now) && watch.IsAsleep());
        Expect("nothing is frozen", !watch.IsFrozen(now + 10 * kSecond));
        Expect("the next frame wakes it", watch.Begins(now + kSecond) && !watch.IsAsleep());
        Expect("the one after that does not", !watch.Begins(now + kSecond + kFrame));
    }

    void AFrozenEncoderIsWatchedOn()
    {
        EncodeWatch watch;
        watch.Begins(kSecond);
        Expect("no sleep while it encodes", !watch.FallAsleep(60 * kSecond));
    }

    // Whichever comes first, the frame wakes the watcher or keeps it awake.
    void NoFrameIsMissed()
    {
        constexpr int kRounds = 200000;
        EncodeWatch watch;
        std::atomic<int> streamRound{0}, watcherRound{0};
        std::atomic<bool> woke{false};
        std::thread stream([&]
                           {
            for (int round = 1; round <= kRounds; ++round)
            {
                while (watcherRound < round)
                    ;
                woke = watch.Begins(0); // long ago for the watcher, which could sleep
                streamRound = round;
            } });
        int missed = 0;
        for (int round = 1; round <= kRounds; ++round)
        {
            watch.Ends();
            watcherRound = round;
            const bool slept = watch.FallAsleep(100 * kSecond);
            while (streamRound < round)
                ;
            missed += slept && !woke;
        }
        stream.join();
        Expect("a frame that begins just then", missed == 0);
    }

    void OneHiccupChangesNothing()
    {
        EncodeFailures encoder;
        for (int i = 0; i < 20; ++i)
        {
            encoder.Failed();
            encoder.Failed();
            encoder.Worked();
        }
        Expect("it works again, so it stays", !encoder.OnlyMediaFoundation());
    }

    void AnEncoderThatNeverWorksIsReplaced()
    {
        EncodeFailures encoder;
        for (int i = 0; i < 3; ++i)
            encoder.Failed();
        Expect("Media Foundation instead", encoder.OnlyMediaFoundation());
        Expect("which is tried", !encoder.NothingWorks());
        encoder.Worked();
        Expect("and kept", encoder.OnlyMediaFoundation());
    }

    void WhenNothingWorksItEnds()
    {
        EncodeFailures encoder;
        int tries = 0;
        while (!encoder.NothingWorks() && tries < 1000)
        {
            encoder.Failed();
            ++tries;
        }
        Expect("after a few tries of each", tries == 13);
    }

} // namespace

int main()
{
    TheWatcherStaysAwakeBetweenTwoFrames();
    AStillPictureLetsItSleep();
    AFrozenEncoderIsWatchedOn();
    NoFrameIsMissed();
    OneHiccupChangesNothing();
    AnEncoderThatNeverWorksIsReplaced();
    WhenNothingWorksItEnds();
    if (failures == 0)
        std::puts("encode_watch: all tests passed");
    return failures;
}
