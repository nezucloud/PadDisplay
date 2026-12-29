// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
// The mouse pointer as the tablet draws it itself: one image on top of the picture, and which images the tablet holds already.
#pragma once
#include "cursor_overlay.h"

#include <array>
#include <cstdint>
#include <vector>

namespace pd
{

    struct PointerShape
    {
        int width = 0, height = 0;
        int hotX = 0, hotY = 0;       // the pixel that points
        std::vector<uint32_t> pixels; // B8G8R8A8, straight alpha, tightly packed
        bool operator==(const PointerShape &) const = default;
    };

    // The tablet cannot invert what is under its pointer, so inverting pixels (the text cursor) become black with a white edge:
    // readable on light and on dark.
    std::vector<uint32_t> FlattenPointer(const CursorImage &image);

    // The images the tablet holds, so one it has seen costs a few bytes instead of 9 KB: a busy circle is a new image 30 times a second.
    class SentShapes
    {
    public:
        struct Slot
        {
            uint8_t index;
            bool isNew; // its pixels have to be sent
        };
        Slot SlotFor(const PointerShape &shape);

    private:
        std::array<PointerShape, 32> slots_; // as many as PointerOverlay.kt keeps
        size_t next_ = 0;
    };

} // namespace pd
