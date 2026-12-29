// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "scroll_finder.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace pd
{
    namespace
    {

        // Compared in columns, because a scroll bar changes in the same rows as the page beside it.
        constexpr int kColumnWidth = 64;
        constexpr int kVotingColumns = 4;
        constexpr int kFewestRows = 32;
        constexpr int kMostPlaces = 6;

        constexpr uint64_t kNoFourthByte = 0x00FFFFFF00FFFFFF; // it means nothing

        uint64_t Mix(uint64_t hash, uint64_t pixels)
        {
            hash = (hash ^ (pixels & kNoFourthByte)) * 0xD6E8FEB86659FD93;
            return hash ^ hash >> 32;
        }

        // Four hashes side by side: each multiplication has to wait for the one before it, but not for its neighbours.
        uint64_t HashPixels(const uint8_t *bgra, int width)
        {
            uint64_t lanes[4] = {1, 2, 3, 4};
            int x = 0;
            for (; x + 8 <= width; x += 8)
            {
                uint64_t pixels[4];
                memcpy(pixels, bgra + size_t(x) * 4, sizeof(pixels));
                for (int i = 0; i < 4; ++i)
                    lanes[i] = Mix(lanes[i], pixels[i]);
            }
            for (; x < width; ++x)
            {
                uint32_t pixel;
                memcpy(&pixel, bgra + size_t(x) * 4, sizeof(pixel));
                lanes[0] = Mix(lanes[0], pixel);
            }
            return Mix(Mix(Mix(lanes[0], lanes[1]), lanes[2]), lanes[3]);
        }

        int Percent(int part, int whole) { return whole > 0 ? part * 100 / whole : 0; }

    } // namespace

    void ScrollFinder::HashColumns(const PictureRows &picture, const RECT &area, std::vector<uint64_t> &hashes) const
    {
        const int rows = area.bottom - area.top, columns = (area.right - area.left + kColumnWidth - 1) / kColumnWidth;
        hashes.resize(size_t(rows) * size_t(columns));
        for (int y = 0; y < rows; ++y)
        {
            const uint8_t *row = picture.bgra + size_t(area.top + y) * picture.pitch;
            for (int c = 0; c < columns; ++c)
            {
                const int left = area.left + c * kColumnWidth;
                hashes[size_t(c) * size_t(rows) + size_t(y)] = HashPixels(row + size_t(left) * 4, std::min<int>(kColumnWidth, area.right - left));
            }
        }
    }

    // Rows that changed say how far they may have moved: one vote for every place they were at before. The right one gets a vote from
    // each row, the others are spread out. Rows that were in many places, as empty ones, say nothing.
    int ScrollFinder::MostVotes(int rows, int columns)
    {
        votes_.assign(size_t(rows) * 2, 0);
        for (int i = 0; i < std::min(columns, kVotingColumns); ++i)
        {
            const size_t start = size_t(columns * (2 * i + 1) / (2 * std::min(columns, kVotingColumns))) * size_t(rows);
            known_.clear();
            for (int y = 0; y < rows; ++y)
                known_.push_back({before_[start + size_t(y)], y});
            std::sort(known_.begin(), known_.end(), [](const Row &a, const Row &b)
                      { return a.hash < b.hash; });
            for (int y = 0; y < rows; ++y)
            {
                const uint64_t hash = now_[start + size_t(y)];
                if (hash == before_[start + size_t(y)])
                    continue;
                const auto from = std::lower_bound(known_.begin(), known_.end(), hash, [](const Row &row, uint64_t h)
                                                   { return row.hash < h; });
                auto to = from;
                while (to != known_.end() && to->hash == hash && to - from <= kMostPlaces)
                    ++to;
                if (to - from > kMostPlaces)
                    continue;
                for (auto place = from; place != to; ++place)
                    ++votes_[size_t(y - place->y + rows)];
            }
        }
        return int(std::max_element(votes_.begin(), votes_.end()) - votes_.begin());
    }

    Scroll ScrollFinder::Find(const PictureRows &before, const PictureRows &now, const RECT &area)
    {
        const int rows = area.bottom - area.top, columns = (area.right - area.left + kColumnWidth - 1) / kColumnWidth;
        if (rows < kFewestRows || columns < 1)
            return {};
        HashColumns(before, area, before_);
        HashColumns(now, area, now_);
        const int best = MostVotes(rows, columns), dy = best - rows;
        if (votes_[size_t(best)] < 4 || dy == 0)
            return {};

        const auto moved = [&](int c, int y)
        {
            const int from = y - dy;
            return from >= 0 && from < rows && now_[size_t(c * rows + y)] == before_[size_t(c * rows + from)];
        };
        const auto columnMoved = [&](int c)
        {
            int count = 0;
            for (int y = 0; y < rows; ++y)
                count += moved(c, y);
            return Percent(count, rows - std::abs(dy)) >= 80;
        };
        // The widest run of columns that moved, and in it the tallest run of rows.
        int firstColumn = 0, endColumn = 0;
        for (int c = 0, start = 0; c < columns; ++c)
        {
            if (!columnMoved(c))
                start = c + 1;
            else if (c + 1 - start > endColumn - firstColumn)
            {
                firstColumn = start;
                endColumn = c + 1;
            }
        }
        struct Block
        {
            int firstColumn = 0, endColumn = 0, firstRow = 0, endRow = 0;
            int Size() const { return (endColumn - firstColumn) * (endRow - firstRow); }
        };
        const auto tallest = [&](int from, int to)
        {
            Block block{from, to, 0, 0};
            for (int y = 0, start = 0; y < rows && to > from; ++y)
            {
                bool all = true;
                for (int c = from; c < to && all; ++c)
                    all = moved(c, y);
                if (!all)
                    start = y + 1;
                else if (y + 1 - start > block.endRow - block.firstRow)
                {
                    block.firstRow = start;
                    block.endRow = y + 1;
                }
            }
            return block;
        };
        // A scroll bar at the edge moves differently, but in most of its rows it looks as if it had moved along.
        Block block = tallest(firstColumn, endColumn);
        for (const Block &narrower : {tallest(firstColumn, endColumn - 1), tallest(firstColumn + 1, endColumn)})
            if (narrower.Size() > block.Size())
                block = narrower;
        if (Percent(block.Size(), columns * rows) < 40)
            return {};
        firstColumn = block.firstColumn;
        endColumn = block.endColumn;
        const int firstRow = block.firstRow, endRow = block.endRow;

        Scroll scroll;
        scroll.dy = dy;
        const LONG left = area.left + firstColumn * kColumnWidth, right = std::min<LONG>(area.right, area.left + endColumn * kColumnWidth);
        scroll.to = {left, area.top + firstRow, right, area.top + endRow};
        // What is left: above, below and beside it, each only as tall as something changed there.
        const auto addChanged = [&](int fromColumn, int toColumn, int fromRow, int toRow)
        {
            const auto changed = [&](int y)
            {
                for (int c = fromColumn; c < toColumn; ++c)
                    if (now_[size_t(c * rows + y)] != before_[size_t(c * rows + y)])
                        return true;
                return false;
            };
            while (fromRow < toRow && !changed(fromRow))
                ++fromRow;
            while (toRow > fromRow && !changed(toRow - 1))
                --toRow;
            if (toRow > fromRow && toColumn > fromColumn)
                scroll.rest.push_back({area.left + fromColumn * kColumnWidth, area.top + fromRow,
                                       std::min<LONG>(area.right, area.left + toColumn * kColumnWidth), area.top + toRow});
        };
        addChanged(firstColumn, endColumn, 0, firstRow);
        addChanged(firstColumn, endColumn, endRow, rows);
        addChanged(0, firstColumn, 0, rows);
        addChanged(endColumn, columns, 0, rows);
        return scroll;
    }

} // namespace pd
