// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "patch_codec.h"

#include <algorithm>
#include <array>
#include <cstring>

namespace pd
{
    namespace
    {

        constexpr uint8_t kOpIndex = 0x00, kOpSmallStep = 0x40, kOpStep = 0x80, kOpRepeat = 0xC0, kOpColor = 0xFE, kOpAbove = 0xFF;
        constexpr int kMostRepeat = 62, kMostAbove = 256;
        constexpr int kLongestOp = 4;

        using Pixel = uint32_t; // 0x00RRGGBB

        Pixel At(const uint8_t *row, int x)
        {
            Pixel p;
            memcpy(&p, row + size_t(x) * 4, 4);
            return p & 0xFFFFFF;
        }

        int Red(Pixel p) { return int(p >> 16); }
        int Green(Pixel p) { return int(p >> 8 & 255); }
        int Blue(Pixel p) { return int(p & 255); }

        size_t Slot(Pixel p) { return size_t(Red(p) * 3 + Green(p) * 5 + Blue(p) * 7) % 64; }

        bool Fits(int value, int from, int to) { return value >= from && value <= to; }

        // One pixel that is neither the one before nor the one above it.
        void PackColor(Pixel p, Pixel before, std::array<Pixel, 64> &seen, std::vector<uint8_t> &out)
        {
            const size_t slot = Slot(p);
            if (seen[slot] == p)
            {
                out.push_back(uint8_t(kOpIndex | slot));
                return;
            }
            seen[slot] = p;
            const int r = int8_t(Red(p) - Red(before)), g = int8_t(Green(p) - Green(before)), b = int8_t(Blue(p) - Blue(before));
            if (Fits(r, -2, 1) && Fits(g, -2, 1) && Fits(b, -2, 1))
            {
                out.push_back(uint8_t(kOpSmallStep | (r + 2) << 4 | (g + 2) << 2 | (b + 2)));
                return;
            }
            if (Fits(g, -32, 31) && Fits(r - g, -8, 7) && Fits(b - g, -8, 7))
            {
                out.push_back(uint8_t(kOpStep | (g + 32)));
                out.push_back(uint8_t((r - g + 8) << 4 | (b - g + 8)));
                return;
            }
            out.insert(out.end(), {kOpColor, uint8_t(Red(p)), uint8_t(Green(p)), uint8_t(Blue(p))});
        }

    } // namespace

    bool PackPatch(const PixelBlock &block, size_t mostBytes, std::vector<uint8_t> &out)
    {
        const size_t start = out.size();
        std::array<Pixel, 64> seen{};
        Pixel before = 0;
        for (int y = 0; y < block.height; ++y)
        {
            const uint8_t *row = block.bgra + size_t(y) * block.pitch;
            const uint8_t *above = y > 0 ? row - block.pitch : nullptr;
            for (int x = 0; x < block.width;)
            {
                if (out.size() - start + kLongestOp > mostBytes)
                {
                    out.resize(start);
                    return false;
                }
                const int left = block.width - x;
                int repeated = 0, asAbove = 0;
                while (repeated < std::min(left, kMostRepeat) && At(row, x + repeated) == before)
                    ++repeated;
                while (above && asAbove < std::min(left, kMostAbove) && At(row, x + asAbove) == At(above, x + asAbove))
                    ++asAbove;
                if (asAbove > repeated && asAbove > 1)
                {
                    out.push_back(kOpAbove);
                    out.push_back(uint8_t(asAbove - 1));
                    x += asAbove;
                }
                else if (repeated > 0)
                {
                    out.push_back(uint8_t(kOpRepeat | (repeated - 1)));
                    x += repeated;
                }
                else
                {
                    PackColor(At(row, x), before, seen, out);
                    ++x;
                }
                before = At(row, x - 1);
            }
        }
        return true;
    }

} // namespace pd
