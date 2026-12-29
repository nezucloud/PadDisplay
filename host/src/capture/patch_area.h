// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#pragma once
#include <windows.h>
#include <vector>

namespace pd
{

    // The tablet's sharp upscaling looks at a pixel's neighbours, so each area carries this many unchanged ones around it.
    constexpr LONG kPatchMargin = 2;

    // Which areas to send as patches for these changed rectangles, in a picture of width x height; empty = the change is too large,
    // and the video is the better way. Many small rectangles become one around them all.
    std::vector<RECT> PatchAreas(const std::vector<RECT> &changed, int width, int height);

    // The area with its margin, inside the picture.
    RECT WithPatchMargin(RECT area, int width, int height);

} // namespace pd
