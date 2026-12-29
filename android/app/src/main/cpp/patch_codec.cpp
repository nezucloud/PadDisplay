// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "patch_codec.h"

#include <cstring>

namespace pad
{
    namespace
    {

        struct Pixel
        {
            uint8_t r = 0, g = 0, b = 0, a = 255;
        };

        size_t Slot(Pixel p) { return size_t(p.r * 3 + p.g * 5 + p.b * 7) % 64; }

        void Write(uint8_t *to, Pixel p) { memcpy(to, &p, 4); }

    } // namespace

    bool UnpackPatch(const uint8_t *data, size_t size, int width, int height, uint8_t *rgba)
    {
        const size_t pixels = size_t(width) * size_t(height), rowBytes = size_t(width) * 4;
        const uint8_t *const end = data + size;
        Pixel seen[64];
        Pixel now;
        for (size_t at = 0; at < pixels;)
        {
            if (data == end)
                return false;
            const uint8_t op = *data++;
            if (op == 0xFF) // as the row above
            {
                if (data == end)
                    return false;
                const size_t count = size_t(*data++) + 1;
                if (at < size_t(width) || count > pixels - at)
                    return false;
                uint8_t *to = rgba + at * 4;
                for (size_t i = 0; i < count; ++i, to += 4)
                    memcpy(to, to - rowBytes, 4);
                memcpy(&now, to - 4, 4);
                at += count;
                continue;
            }
            if (op >= 0xC0 && op != 0xFE) // the pixel before again
            {
                const size_t count = size_t(op & 63) + 1;
                if (count > pixels - at)
                    return false;
                for (size_t i = 0; i < count; ++i)
                    Write(rgba + (at + i) * 4, now);
                at += count;
                continue;
            }
            if (op < 0x40)
                now = seen[op];
            else
            {
                if (op < 0x80)
                {
                    now.r = uint8_t(now.r + (op >> 4 & 3) - 2);
                    now.g = uint8_t(now.g + (op >> 2 & 3) - 2);
                    now.b = uint8_t(now.b + (op & 3) - 2);
                }
                else if (op < 0xC0)
                {
                    if (data == end)
                        return false;
                    const int green = (op & 63) - 32, rest = *data++;
                    now.r = uint8_t(now.r + green + (rest >> 4) - 8);
                    now.g = uint8_t(now.g + green);
                    now.b = uint8_t(now.b + green + (rest & 15) - 8);
                }
                else
                {
                    if (end - data < 3)
                        return false;
                    now.r = data[0];
                    now.g = data[1];
                    now.b = data[2];
                    data += 3;
                }
                seen[Slot(now)] = now;
            }
            Write(rgba + at * 4, now);
            ++at;
        }
        return data == end;
    }

} // namespace pad
