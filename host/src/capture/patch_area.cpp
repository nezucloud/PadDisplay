// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "patch_area.h"

namespace pd
{
    namespace
    {

        constexpr size_t kMostAreas = 4;
        constexpr long long kMostPercent = 6; // of the picture: about two lines of text across the whole screen

        long long Pixels(const RECT &r) { return (long long)(r.right - r.left) * (r.bottom - r.top); }

    } // namespace

    RECT WithPatchMargin(RECT area, int width, int height)
    {
        const RECT picture{0, 0, width, height};
        InflateRect(&area, kPatchMargin, kPatchMargin);
        IntersectRect(&area, &area, &picture); // empty if there is nothing left
        return area;
    }

    std::vector<RECT> PatchAreas(const std::vector<RECT> &changed, int width, int height)
    {
        const RECT picture{0, 0, width, height};
        std::vector<RECT> areas;
        RECT around{};
        for (RECT r : changed)
        {
            if (r.right <= r.left || r.bottom <= r.top)
                continue;
            r = WithPatchMargin(r, width, height);
            if (IsRectEmpty(&r))
                continue;
            areas.push_back(r);
            UnionRect(&around, &around, &r);
        }
        if (areas.size() > kMostAreas)
            areas.assign(1, around);
        long long pixels = 0;
        for (const RECT &r : areas)
            pixels += Pixels(r);
        if (pixels * 100 > Pixels(picture) * kMostPercent)
            areas.clear();
        return areas;
    }

} // namespace pd
