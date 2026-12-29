// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
// Finds out that a changed area only moved up or down, as when a page is scrolled. The tablet has those pixels already, so a few bytes
// tell it what to do with them. Windows reports moves itself only for programs that scroll the old way; browsers do not.
#pragma once
#include <windows.h>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace pd
{

    struct PictureRows
    {
        const uint8_t *bgra = nullptr;
        size_t pitch = 0;
    };

    struct Scroll
    {
        RECT to{};              // now holds what was dy rows further up (dy < 0: further down)
        int dy = 0;             // 0 = nothing moved
        std::vector<RECT> rest; // what else changed in the area
    };

    class ScrollFinder
    {
    public:
        // Both pictures whole, area = where they may differ.
        Scroll Find(const PictureRows &before, const PictureRows &now, const RECT &area);

    private:
        struct Row
        {
            uint64_t hash;
            int y;
        };
        void HashColumns(const PictureRows &picture, const RECT &area, std::vector<uint64_t> &hashes) const;
        int MostVotes(int rows, int columns);

        std::vector<uint64_t> before_, now_; // one hash per row of each column: all rows of the first column, then of the next
        std::vector<Row> known_;
        std::vector<int> votes_;
    };

} // namespace pd
