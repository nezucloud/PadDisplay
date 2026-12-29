// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "pointer_shape.h"

#include <algorithm>

namespace pd
{
    namespace
    {

        constexpr uint32_t kBlack = 0xFF000000u;
        constexpr uint32_t kWhite = 0xFFFFFFFFu;

        bool Inverts(const CursorImage &image, int x, int y)
        {
            return x >= 0 && y >= 0 && x < image.width && y < image.height && image.invert[size_t(y) * image.width + x] != 0;
        }

        bool TouchesInverting(const CursorImage &image, int x, int y)
        {
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx)
                    if (Inverts(image, x + dx, y + dy))
                        return true;
            return false;
        }

    } // namespace

    std::vector<uint32_t> FlattenPointer(const CursorImage &image)
    {
        std::vector<uint32_t> pixels = image.color;
        if (!image.hasInvert)
            return pixels;
        for (int y = 0; y < image.height; ++y)
        {
            for (int x = 0; x < image.width; ++x)
            {
                uint32_t &pixel = pixels[size_t(y) * image.width + x];
                if (Inverts(image, x, y))
                    pixel = kBlack;
                else if ((pixel >> 24) == 0 && TouchesInverting(image, x, y))
                    pixel = kWhite;
            }
        }
        return pixels;
    }

    SentShapes::Slot SentShapes::SlotFor(const PointerShape &shape)
    {
        const auto held = std::find(slots_.begin(), slots_.end(), shape);
        if (held != slots_.end())
            return {uint8_t(held - slots_.begin()), false};
        const size_t index = next_;
        next_ = (next_ + 1) % slots_.size();
        slots_[index] = shape;
        return {uint8_t(index), true};
    }

} // namespace pd
