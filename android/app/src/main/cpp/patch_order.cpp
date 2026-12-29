// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "patch_order.h"

#include <algorithm>

namespace pad
{

    size_t PatchOrder::FrameShown(int64_t ptsUs)
    {
        anyShown_ = true;
        shownUs_ = ptsUs;
        const auto newer = std::find_if(changes_.begin(), changes_.end(), [&](const Change &change)
                                        { return change.ptsUs > ptsUs; });
        const size_t held = size_t(newer - changes_.begin());
        DropFirst(held);
        return held;
    }

    void PatchOrder::DropFirst(size_t count) { changes_.erase(changes_.begin(), changes_.begin() + ptrdiff_t(count)); }

    void PatchOrder::Restart()
    {
        changes_.clear();
        anyShown_ = false;
    }

    size_t PatchOrder::Ready() const
    {
        const auto waits = std::find_if(changes_.begin(), changes_.end(), [&](const Change &change)
                                        { return change.needsUs > shownUs_; });
        return size_t(waits - changes_.begin());
    }

    int64_t PatchOrder::NewestReadyUs() const
    {
        const size_t ready = Ready();
        return ready == 0 ? 0 : changes_[ready - 1].ptsUs;
    }

} // namespace pad
