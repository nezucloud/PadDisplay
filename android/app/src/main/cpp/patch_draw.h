// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
// Draws a patch with the CPU, turned and scaled as the picture is. A GPU that was idle needs 3 to 4 ms to draw a few letters
// (measured on a Mali-G615), as it has to wake up first; the CPU is awake already, as it has just received them.
#pragma once
#include <cstdint>

namespace pad
{

    struct PictureSize
    {
        int width = 0, height = 0;
    };

    struct Canvas
    {
        uint8_t *rgba = nullptr;
        int rowPixels = 0; // from one row to the next
        int width = 0, height = 0;
    };

    struct PatchPixels
    {
        const uint8_t *rgba = nullptr;
        int x = 0, y = 0, width = 0, height = 0; // where in the picture they belong
    };

    // In pixels of the picture; the ends are not included.
    struct Area
    {
        int left = 0, top = 0, right = 0, bottom = 0;
    };

    // Picture position (0..1) -> canvas position (0..1): matrix by columns, made of quarter turns only.
    struct Placement
    {
        float matrix[4];
        float offset[2];
    };

    // The canvas pixels that show this area of the picture.
    Area CanvasArea(const Canvas &canvas, const Area &area, const PictureSize &picture, const Placement &place);
    // drawn: the part of the patch to draw; what is around it is only looked at, to blend.
    void DrawPatch(const Canvas &canvas, const PatchPixels &patch, const Area &drawn, const PictureSize &picture, const Placement &place);

} // namespace pad
