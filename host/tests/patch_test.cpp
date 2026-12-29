// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
// Packs with the PC's code and unpacks with the tablet's.
#include "../../android/app/src/main/cpp/patch_codec.h"
#include "../../android/app/src/main/cpp/patch_draw.h"
#include "capture/patch_area.h"
#include "encoder/patch_codec.h"

#include <cstdio>
#include <functional>
#include <random>

using namespace pd;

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

    constexpr size_t kPlenty = 1 << 20;

    struct Picture
    {
        int width, height;
        std::vector<uint8_t> bgra;

        Picture(int w, int h, const std::function<uint32_t(int, int)> &rgbAt) : width(w), height(h), bgra(size_t(w) * size_t(h) * 4)
        {
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x)
                {
                    const uint32_t rgb = rgbAt(x, y);
                    uint8_t *p = &bgra[(size_t(y) * size_t(w) + size_t(x)) * 4];
                    p[0] = uint8_t(rgb);
                    p[1] = uint8_t(rgb >> 8);
                    p[2] = uint8_t(rgb >> 16);
                    p[3] = uint8_t(x * 7); // Windows leaves anything in here
                }
        }
        PixelBlock Block() const { return {bgra.data(), size_t(width) * 4, width, height}; }
    };

    bool ComesBack(const Picture &picture, size_t *packedBytes = nullptr)
    {
        std::vector<uint8_t> packed;
        if (!PackPatch(picture.Block(), kPlenty, packed))
            return false;
        if (packedBytes)
            *packedBytes = packed.size();
        std::vector<uint8_t> rgba(picture.bgra.size());
        if (!pad::UnpackPatch(packed.data(), packed.size(), picture.width, picture.height, rgba.data()))
            return false;
        for (size_t i = 0; i < rgba.size(); i += 4)
            if (rgba[i] != picture.bgra[i + 2] || rgba[i + 1] != picture.bgra[i + 1] || rgba[i + 2] != picture.bgra[i] || rgba[i + 3] != 255)
                return false;
        return true;
    }

    uint32_t Letters(int x, int y) { return (x * 13 + y * 7) % 11 < 3 && y % 20 > 4 ? 0x202428 + uint32_t(x % 3) * 0x303030 : 0xFFFFFF; }

    void EveryPictureComesBackExactly()
    {
        std::mt19937 random(7);
        size_t bytes = 0;
        Expect("one colour", ComesBack({300, 40, [](int, int)
                                        { return 0xFFFFFFu; }},
                                       &bytes) &&
                                 bytes < 300);
        Expect("text", ComesBack({300, 40, Letters}, &bytes) && bytes < 300 * 40);
        Expect("a gradient", ComesBack({257, 33, [](int x, int y)
                                        { return uint32_t(x & 255) << 16 | uint32_t((x + y) & 255) << 8 | uint32_t(y * 3); }}));
        Expect("noise", ComesBack({64, 64, [&](int, int)
                                   { return random() & 0xFFFFFFu; }}));
        Expect("small steps", ComesBack({200, 20, [&](int x, int)
                                         { return uint32_t(0x808080 + x * 0x010101 + (random() % 3) * 0x000101); }}));
        Expect("one pixel", ComesBack({1, 1, [](int, int)
                                       { return 0x123456u; }}));
        Expect("one column", ComesBack({1, 90, Letters}));
    }

    void WhatDoesNotPackIsRefused()
    {
        std::mt19937 random(7);
        const Picture noise(64, 64, [&](int, int)
                            { return random() & 0xFFFFFFu; });
        std::vector<uint8_t> out{1, 2, 3};
        Expect("noise is too large", !PackPatch(noise.Block(), 4096, out));
        Expect("and leaves nothing behind", out.size() == 3);
    }

    void DamagedDataIsSurvived()
    {
        std::vector<uint8_t> packed;
        const Picture text(120, 30, Letters);
        PackPatch(text.Block(), kPlenty, packed);
        std::vector<uint8_t> rgba(text.bgra.size() + 64, 0xAB);
        Expect("cut short", !pad::UnpackPatch(packed.data(), packed.size() - 1, 120, 30, rgba.data()));
        std::mt19937 random(3);
        for (int i = 0; i < 20000; ++i)
        {
            std::vector<uint8_t> bad = packed;
            for (int k = 0; k < 4; ++k)
                bad[random() % bad.size()] = uint8_t(random());
            pad::UnpackPatch(bad.data(), bad.size(), 120, 30, rgba.data());
        }
        bool untouched = true;
        for (size_t i = text.bgra.size(); i < rgba.size(); ++i)
            untouched &= rgba[i] == 0xAB;
        Expect("nothing is written behind the picture", untouched);
    }

    // A picture of 8 x 4 on a canvas, upright or turned as Turn::ForDisplay does it; a patch in it, each pixel with its own colour.
    void ThePatchLandsWhereThePictureHasIt()
    {
        constexpr int kWidth = 8, kHeight = 4;
        const auto color = [](int x, int y)
        { return uint8_t(10 + y * kWidth + x); };
        struct Case
        {
            const char *name;
            bool swaps;
            pad::Placement place;
            std::function<std::pair<int, int>(int, int)> pictureAt; // canvas pixel -> picture pixel
        };
        const Case cases[] = {
            {"upright", false, {{1, 0, 0, 1}, {0, 0}}, [](int x, int y)
             { return std::pair(x, y); }},
            {"turned right", true, {{0, 1, -1, 0}, {1, 0}}, [](int x, int y)
             { return std::pair(y, kHeight - 1 - x); }},
            {"upside down", false, {{-1, 0, 0, -1}, {1, 1}}, [](int x, int y)
             { return std::pair(kWidth - 1 - x, kHeight - 1 - y); }},
            {"turned left", true, {{0, -1, 1, 0}, {0, 1}}, [](int x, int y)
             { return std::pair(kWidth - 1 - y, x); }},
        };
        const pad::Area drawn{3, 1, 6, 3};
        std::vector<uint8_t> patch;
        for (int y = 0; y < 4; ++y)
            for (int x = 2; x < 7; ++x)
                patch.insert(patch.end(), {color(x, y), 0, 0, 255});
        for (const Case &c : cases)
        {
            const int width = c.swaps ? kHeight : kWidth, height = c.swaps ? kWidth : kHeight;
            std::vector<uint8_t> canvas(size_t(width) * size_t(height) * 4);
            pad::DrawPatch({canvas.data(), width, width, height}, {patch.data(), 2, 0, 5, 4}, drawn, {kWidth, kHeight}, c.place);
            bool right = true;
            for (int y = 0; y < height; ++y)
                for (int x = 0; x < width; ++x)
                {
                    const auto [px, py] = c.pictureAt(x, y);
                    const bool inside = px >= drawn.left && px < drawn.right && py >= drawn.top && py < drawn.bottom;
                    right &= canvas[(size_t(y) * size_t(width) + size_t(x)) * 4] == (inside ? color(px, py) : 0);
                }
            Expect(c.name, right);
        }
    }

    void AScaledPatchIsBlended()
    {
        const std::vector<uint8_t> patch{0, 0, 0, 255, 200, 200, 200, 255}; // black, then grey
        std::vector<uint8_t> canvas(4 * 2 * 4);
        pad::DrawPatch({canvas.data(), 4, 4, 2}, {patch.data(), 0, 0, 2, 1}, {0, 0, 2, 1}, {2, 1}, {{1, 0, 0, 1}, {0, 0}});
        Expect("twice as large, with steps in between", canvas[0] == 0 && canvas[4] == 50 && canvas[8] == 150 && canvas[12] == 200 && canvas[15] == 255);
        Expect("every row", canvas[16] == 0 && canvas[28] == 200);
    }

    void SmallChangesBecomePatches()
    {
        const auto one = PatchAreas({{100, 100, 120, 130}}, 2000, 900);
        Expect("a letter, with its margin", one.size() == 1 && one[0].left == 98 && one[0].bottom == 132);
        const auto corner = PatchAreas({{0, 0, 10, 10}}, 2000, 900);
        Expect("never outside the picture", corner.size() == 1 && corner[0].left == 0 && corner[0].top == 0 && corner[0].right == 12);
        Expect("two places stay two", PatchAreas({{0, 0, 10, 10}, {1900, 800, 1910, 810}}, 2000, 900).size() == 2);
        std::vector<RECT> many;
        for (LONG i = 0; i < 9; ++i)
            many.push_back({100 + i * 20, 100, 110 + i * 20, 130});
        const auto merged = PatchAreas(many, 2000, 900);
        Expect("many become one", merged.size() == 1 && merged[0].left == 98 && merged[0].right == 272);
        Expect("a large change goes as video", PatchAreas({{0, 0, 1000, 450}}, 2000, 900).empty());
        Expect("no change, no patch", PatchAreas({}, 2000, 900).empty());
    }

} // namespace

int main()
{
    EveryPictureComesBackExactly();
    WhatDoesNotPackIsRefused();
    DamagedDataIsSurvived();
    ThePatchLandsWhereThePictureHasIt();
    AScaledPatchIsBlended();
    SmallChangesBecomePatches();
    if (failures == 0)
        std::puts("patch: all tests passed");
    return failures == 0 ? 0 : 1;
}
