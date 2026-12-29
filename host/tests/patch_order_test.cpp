// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "../../android/app/src/main/cpp/patch_order.h"

#include <cstdio>

using namespace pad;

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

    constexpr auto kAnyFrame = PatchOrder::kNeedsNothing;

    void NothingIsDrawnBeforeTheFirstFrame()
    {
        Expect("no frame, no patch", PatchOrder().IsLate(100));
    }

    void AFrameTakesOverItsPatches()
    {
        PatchOrder order;
        order.FrameShown(100);
        order.Add(110, kAnyFrame);
        order.Add(120, kAnyFrame);
        Expect("a newer patch is drawn", order.Ready() == 2 && order.NewestReadyUs() == 120);
        Expect("the frame holds one", order.FrameShown(110) == 1);
        Expect("the other stays", order.Ready() == 1);
    }

    void APatchOvertakenByItsFrameIsLate()
    {
        PatchOrder order;
        order.FrameShown(200);
        Expect("older than the frame", order.IsLate(190));
        Expect("as old as the frame", order.IsLate(200));
        Expect("newer than the frame", !order.IsLate(201));
    }

    void AMoveWaitsForItsPicture()
    {
        PatchOrder order;
        order.FrameShown(100);
        order.Add(105, kAnyFrame);
        order.Add(120, 110); // 110 came as video only
        order.Add(120, kAnyFrame);
        Expect("the move and its patches wait", order.Ready() == 1 && order.NewestReadyUs() == 105);
        order.FrameShown(107);
        Expect("an older frame is not enough", order.Ready() == 0);
        order.FrameShown(111);
        Expect("then all of it is drawn", order.Ready() == 2);
    }

    void AnotherConnectionBeginsAtZero()
    {
        PatchOrder order;
        order.FrameShown(3600000000);
        order.Add(3600000010, kAnyFrame);
        order.Restart();
        Expect("nothing of the last one stays", order.Ready() == 0 && order.FrameShown(50) == 0);
        Expect("the new times count", !order.IsLate(60) && order.IsLate(40));
    }

    void TheOldestCanBeDropped()
    {
        PatchOrder order;
        order.FrameShown(100);
        order.Add(110, 105);
        order.Add(120, kAnyFrame);
        order.DropFirst(1);
        Expect("the one behind it is free", order.Ready() == 1);
    }

} // namespace

int main()
{
    NothingIsDrawnBeforeTheFirstFrame();
    AFrameTakesOverItsPatches();
    APatchOvertakenByItsFrameIsLate();
    AMoveWaitsForItsPicture();
    AnotherConnectionBeginsAtZero();
    TheOldestCanBeDropped();
    if (failures == 0)
        std::puts("patch_order: all tests passed");
    return failures;
}
