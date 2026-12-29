// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "capture/scroll_finder.h"

#include <chrono>
#include <cstdio>
#include <cstring>
#include <functional>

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

    constexpr int kWidth = 1200, kHeight = 700;
    constexpr RECT kPage{100, 50, 1100, 650};

    struct Screen
    {
        std::vector<uint32_t> pixels = std::vector<uint32_t>(size_t(kWidth) * kHeight, 0x336699);

        uint32_t &At(int x, int y) { return pixels[size_t(y) * kWidth + size_t(x)]; }
        PictureRows Rows() const { return {reinterpret_cast<const uint8_t *>(pixels.data()), size_t(kWidth) * 4}; }
        void Fill(const RECT &r, const std::function<uint32_t(int, int)> &colorAt)
        {
            for (int y = r.top; y < r.bottom; ++y)
                for (int x = r.left; x < r.right; ++x)
                    At(x, y) = colorAt(x, y);
        }
    };

    // Lines of text with empty space between them, scrolled down by `scrolled`.
    std::function<uint32_t(int, int)> Page(int scrolled)
    {
        return [=](int x, int y)
        {
            const int line = (y + scrolled) / 24, row = (y + scrolled) % 24;
            const uint32_t noise = uint32_t(line * 7919 + row * 104729 + (x / 3) * 1299709) * 2654435761u;
            return row > 5 && row < 20 && (noise >> 28) < 5 ? 0x222222u : 0xFFFFFFu;
        };
    }

    // Every pixel of the page is right after moving and then drawing what is left.
    bool Rebuilds(const Screen &before, const Screen &now, const Scroll &scroll)
    {
        Screen made = before;
        for (int y = scroll.to.top; y < scroll.to.bottom; ++y)
            for (int x = scroll.to.left; x < scroll.to.right; ++x)
                made.At(x, y) = before.pixels[size_t(y - scroll.dy) * kWidth + size_t(x)];
        for (const RECT &r : scroll.rest)
            made.Fill(r, [&](int x, int y)
                      { return now.pixels[size_t(y) * kWidth + size_t(x)]; });
        return made.pixels == now.pixels;
    }

    void AScrolledPageIsFound()
    {
        for (const int by : {40, -40, 3, 200})
        {
            Screen before, now;
            before.Fill(kPage, Page(1000));
            now.Fill(kPage, Page(1000 + by));
            const Scroll scroll = ScrollFinder().Find(before.Rows(), now.Rows(), kPage);
            char name[64];
            std::snprintf(name, sizeof(name), "scrolled by %d (found %d)", by, -scroll.dy);
            Expect(name, scroll.dy == -by && Rebuilds(before, now, scroll));
        }
    }

    // A list of the same few words: hardly a row in it is there only once.
    void RepeatedLinesDoNotConfuseIt()
    {
        const auto list = [](int scrolled)
        { return [=](int x, int y)
          { return Page(0)(x, ((y + scrolled) / 24 * 7 % 9) * 24 + (y + scrolled) % 24); }; };
        Screen before, now;
        before.Fill(kPage, list(1000));
        now.Fill(kPage, list(1006));
        const Scroll scroll = ScrollFinder().Find(before.Rows(), now.Rows(), kPage);
        Expect("a list of repeated words", scroll.dy == -6 && Rebuilds(before, now, scroll));
    }

    void AScrollBarBesideItIsLeftOver()
    {
        Screen before, now;
        const auto bar = [](int thumb)
        { return [=](int, int y)
          { return y >= thumb && y < thumb + 80 ? 0x888888u : 0xEEEEEEu; }; };
        before.Fill(kPage, Page(1000));
        now.Fill(kPage, Page(1048));
        before.Fill({1084, 50, 1100, 650}, bar(100));
        now.Fill({1084, 50, 1100, 650}, bar(106));
        const Scroll scroll = ScrollFinder().Find(before.Rows(), now.Rows(), kPage);
        Expect("the page moved, the bar did not", scroll.dy == -48 && scroll.to.right <= 1084 && Rebuilds(before, now, scroll));
    }

    void OtherChangesAreNoScroll()
    {
        Screen before, now;
        before.Fill(kPage, Page(1000));
        now.Fill(kPage, Page(90000));
        Expect("another page", ScrollFinder().Find(before.Rows(), now.Rows(), kPage).dy == 0);
        now = before;
        now.Fill({300, 200, 500, 300}, [](int, int)
                 { return 0xFF0000u; });
        Expect("a new box", ScrollFinder().Find(before.Rows(), now.Rows(), kPage).dy == 0);
        Expect("nothing at all", ScrollFinder().Find(before.Rows(), before.Rows(), kPage).dy == 0);
        Expect("too low to tell", ScrollFinder().Find(before.Rows(), now.Rows(), {0, 0, 1200, 8}).dy == 0);
    }

    void ItIsQuick()
    {
        Screen before, now;
        before.Fill(kPage, Page(1000));
        now.Fill(kPage, Page(1040));
        ScrollFinder finder;
        const auto start = std::chrono::steady_clock::now();
        for (int i = 0; i < 20; ++i)
            finder.Find(before.Rows(), now.Rows(), kPage);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() / 20;
        std::printf("scroll_finder: %.2f ms for 1000 x 600\n", ms);
    }

} // namespace

int main()
{
    AScrolledPageIsFound();
    RepeatedLinesDoNotConfuseIt();
    AScrollBarBesideItIsLeftOver();
    OtherChangesAreNoScroll();
    ItIsQuick();
    if (failures == 0)
        std::puts("scroll_finder: all tests passed");
    return failures == 0 ? 0 : 1;
}
