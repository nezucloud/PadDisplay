// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
// What a changed picture can tell the tablet ahead of its video frame: a small change as pixels (Msg::Patch), a scrolled page as a
// move of what the tablet has already plus the pixels that are new (Msg::Move). Nothing for all else, which is the video's.
#pragma once
#include "patch_maker.h"
#include "protocol.h"
#include "scroll_finder.h"

#include <vector>

namespace pd
{

    struct EarlyChange
    {
        Msg type;
        std::vector<uint8_t> payload;
    };

    // Session thread only.
    class EarlyChanges
    {
    public:
        // findScrolls: only if the mouse pointer is not in the picture. It would be scrolled along, and stay behind.
        explicit EarlyChanges(bool findScrolls) : findScrolls_(findScrolls) {}

        // The caller sends a frame with this picture, or a newer one, later in any case.
        // changed: what is new in the picture since the last call. mostBytes: more than that would hold up the video frame behind it.
        const std::vector<EarlyChange> &For(ID3D11Texture2D *picture, const std::vector<RECT> &changed, uint64_t ptsUs, size_t mostBytes);
        // Whether these are few enough pixels to be sent as they are.
        static bool IsSmall(ID3D11Texture2D *picture, const std::vector<RECT> &changed);
        // The picture changed and nobody knows where, or nothing is to be sent.
        void Skip() { rememberedAll_ = false; }

    private:
        void Patch(ID3D11Texture2D *picture, const std::vector<RECT> &areas, uint64_t ptsUs, size_t mostBytes);
        void Scrolled(ID3D11Texture2D *picture, const RECT &area, uint64_t ptsUs, size_t mostBytes);
        bool AddPatches(const std::vector<RECT> &areas, uint64_t ptsUs, size_t mostBytes); // false = too much: none is added
        void Remember(const RECT &area);

        const bool findScrolls_;
        PatchMaker pixels_;
        ScrollFinder finder_;
        std::vector<EarlyChange> changes_;
        std::vector<uint8_t> remembered_; // the picture as it was, for finding scrolls: rows of width * 4 bytes
        bool rememberedAll_ = false;
        uint64_t videoOnlyUs_ = 0; // the newest picture of which nothing was sent ahead
        int width_ = 0, height_ = 0;
        int missesInRow_ = 0, pause_ = 0, nextPause_ = 0; // in pictures; nextPause_: 0 = the first one is not over yet
    };

} // namespace pd
