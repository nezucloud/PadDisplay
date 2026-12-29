// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "patch_draw.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace pad
{
    namespace
    {

        constexpr int kFraction = 16; // positions are fixed-point numbers with this many bits behind the point
        constexpr float kOne = float(1 << kFraction);

        uint32_t Load(const PatchPixels &patch, int x, int y)
        {
            x = std::clamp(x, 0, patch.width - 1);
            y = std::clamp(y, 0, patch.height - 1);
            uint32_t pixel;
            memcpy(&pixel, patch.rgba + (size_t(y) * size_t(patch.width) + size_t(x)) * 4, 4);
            return pixel;
        }

        // Two channels at a time, weight 0..256.
        uint32_t Blend(uint32_t a, uint32_t b, uint32_t weight)
        {
            constexpr uint32_t kEven = 0x00FF00FF;
            const uint32_t even = ((a & kEven) * (256 - weight) + (b & kEven) * weight) >> 8 & kEven;
            const uint32_t odd = ((a >> 8 & kEven) * (256 - weight) + (b >> 8 & kEven) * weight) & ~kEven;
            return even | odd;
        }

        uint32_t Sample(const PatchPixels &patch, int32_t x, int32_t y)
        {
            const int left = x >> kFraction, top = y >> kFraction;
            const uint32_t across = uint32_t(x) >> (kFraction - 8) & 255, down = uint32_t(y) >> (kFraction - 8) & 255;
            const uint32_t above = across ? Blend(Load(patch, left, top), Load(patch, left + 1, top), across) : Load(patch, left, top);
            if (!down)
                return above;
            const uint32_t below = across ? Blend(Load(patch, left, top + 1), Load(patch, left + 1, top + 1), across) : Load(patch, left, top + 1);
            return Blend(above, below, down);
        }

        int FirstPixelFrom(float edge) { return int(std::ceil(edge - 0.5f)); } // a pixel belongs to the area if its centre does

    } // namespace

    Area CanvasArea(const Canvas &canvas, const Area &area, const PictureSize &picture, const Placement &place)
    {
        const float *m = place.matrix, *o = place.offset;
        const auto toCanvas = [&](int x, int y, float &cx, float &cy)
        {
            const float u = float(x) / float(picture.width), v = float(y) / float(picture.height);
            cx = (m[0] * u + m[2] * v + o[0]) * float(canvas.width);
            cy = (m[1] * u + m[3] * v + o[1]) * float(canvas.height);
        };
        float x1, y1, x2, y2;
        toCanvas(area.left, area.top, x1, y1);
        toCanvas(area.right, area.bottom, x2, y2);
        return {std::max(0, FirstPixelFrom(std::min(x1, x2))), std::max(0, FirstPixelFrom(std::min(y1, y2))),
                std::min(canvas.width, FirstPixelFrom(std::max(x1, x2))), std::min(canvas.height, FirstPixelFrom(std::max(y1, y2)))};
    }

    void DrawPatch(const Canvas &canvas, const PatchPixels &patch, const Area &drawn, const PictureSize &picture, const Placement &place)
    {
        const Area to = CanvasArea(canvas, drawn, picture, place);
        const float *m = place.matrix, *o = place.offset;
        const float pictureWidth = float(picture.width), pictureHeight = float(picture.height);
        // Quarter turns: the way back is the matrix with rows and columns exchanged.
        const auto stepX = int32_t(std::lround(m[0] / float(canvas.width) * pictureWidth * kOne));
        const auto stepY = int32_t(std::lround(m[2] / float(canvas.width) * pictureHeight * kOne));
        for (int cy = to.top; cy < to.bottom; ++cy)
        {
            const float u = (float(to.left) + 0.5f) / float(canvas.width) - o[0], v = (float(cy) + 0.5f) / float(canvas.height) - o[1];
            auto x = int32_t(std::lround(((m[0] * u + m[1] * v) * pictureWidth - 0.5f - float(patch.x)) * kOne));
            auto y = int32_t(std::lround(((m[2] * u + m[3] * v) * pictureHeight - 0.5f - float(patch.y)) * kOne));
            uint8_t *pixel = canvas.rgba + (size_t(cy) * size_t(canvas.rowPixels) + size_t(to.left)) * 4;
            for (int cx = to.left; cx < to.right; ++cx, x += stepX, y += stepY, pixel += 4)
            {
                const uint32_t color = Sample(patch, x, y);
                memcpy(pixel, &color, 4);
            }
        }
    }

} // namespace pad
