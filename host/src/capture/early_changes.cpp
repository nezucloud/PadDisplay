// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "early_changes.h"
#include "patch_area.h"

#include <algorithm>
#include <cstring>

namespace pd
{
    namespace
    {

        constexpr size_t kMostPatchBytes = 24 * 1024;  // on a quick link about a millisecond
        constexpr size_t kMostScrollBytes = 64 * 1024; // still far quicker than the video of a whole page
        // A film or a game changes everything all the time and never scrolls: looking at each of its frames would cost it a millisecond.
        // The longer it goes on, the less often: each look waits for the GPU, which a game keeps busy.
        constexpr int kMissesBeforePause = 3, kPauseFrames = 30, kLongestPauseFrames = 120;

        std::vector<uint8_t> MovePayload(const Scroll &scroll, uint64_t ptsUs, size_t patches, uint64_t needsUs)
        {
            std::vector<uint8_t> p(29);
            wr64(p.data(), ptsUs);
            wr16(p.data() + 8, uint16_t(scroll.to.left));
            wr16(p.data() + 10, uint16_t(scroll.to.top));
            wr16(p.data() + 12, uint16_t(scroll.to.right - scroll.to.left));
            wr16(p.data() + 14, uint16_t(scroll.to.bottom - scroll.to.top));
            wr16(p.data() + 16, 0);
            wr16(p.data() + 18, uint16_t(int16_t(scroll.dy)));
            p[20] = uint8_t(patches);
            wr64(p.data() + 21, needsUs);
            return p;
        }

    } // namespace

    const std::vector<EarlyChange> &EarlyChanges::For(ID3D11Texture2D *picture, const std::vector<RECT> &changed, uint64_t ptsUs, size_t mostBytes)
    {
        changes_.clear();
        D3D11_TEXTURE2D_DESC desc{};
        picture->GetDesc(&desc);
        if (int(desc.Width) != width_ || int(desc.Height) != height_)
        {
            width_ = int(desc.Width);
            height_ = int(desc.Height);
            rememberedAll_ = false;
        }
        const RECT all{0, 0, width_, height_};
        RECT around{};
        for (const RECT &r : changed)
            UnionRect(&around, &around, &r);
        if (!IntersectRect(&around, &around, &all))
            return changes_;
        const std::vector<RECT> areas = PatchAreas(changed, width_, height_);
        if (!areas.empty())
            Patch(picture, areas, ptsUs, std::min(mostBytes, kMostPatchBytes));
        else if (findScrolls_)
            Scrolled(picture, around, ptsUs, std::min(mostBytes, kMostScrollBytes));
        // The next move starts from this picture, which the tablet then gets from the video alone.
        if (changes_.empty())
            videoOnlyUs_ = ptsUs;
        return changes_;
    }

    bool EarlyChanges::IsSmall(ID3D11Texture2D *picture, const std::vector<RECT> &changed)
    {
        D3D11_TEXTURE2D_DESC desc{};
        picture->GetDesc(&desc);
        return !PatchAreas(changed, int(desc.Width), int(desc.Height)).empty();
    }

    void EarlyChanges::Patch(ID3D11Texture2D *picture, const std::vector<RECT> &areas, uint64_t ptsUs, size_t mostBytes)
    {
        nextPause_ = 0; // someone is typing or pointing again: that is no game
        if (!pixels_.Read(picture, areas))
            return Skip();
        AddPatches(areas, ptsUs, mostBytes);
        if (rememberedAll_)
            for (const RECT &area : areas)
                Remember(area);
        pixels_.Done();
    }

    void EarlyChanges::Scrolled(ID3D11Texture2D *picture, const RECT &area, uint64_t ptsUs, size_t mostBytes)
    {
        if (pause_ > 0)
        {
            --pause_;
            return Skip();
        }
        const bool canCompare = rememberedAll_;
        const RECT read = canCompare ? area : RECT{0, 0, width_, height_};
        if (!pixels_.Read(picture, {read}))
            return Skip();
        Scroll scroll;
        if (canCompare)
            scroll = finder_.Find({remembered_.data(), size_t(width_) * 4}, pixels_.Rows(), area);
        else
            remembered_.resize(size_t(width_) * size_t(height_) * 4);
        if (scroll.dy != 0)
        {
            std::vector<RECT> rest = scroll.rest;
            for (RECT &r : rest)
                r = WithPatchMargin(r, width_, height_);
            changes_.push_back({Msg::Move, MovePayload(scroll, ptsUs, rest.size(), videoOnlyUs_)});
            if (!AddPatches(rest, ptsUs, mostBytes))
                changes_.clear(); // a page half moved looks broken: rather nothing until the video is there
        }
        Remember(read);
        rememberedAll_ = true;
        pixels_.Done();
        if (!canCompare)
            return;
        if (!changes_.empty())
            missesInRow_ = nextPause_ = 0;
        else if (++missesInRow_ >= kMissesBeforePause || nextPause_ > 0)
        {
            missesInRow_ = 0;
            pause_ = std::max(nextPause_, kPauseFrames);
            nextPause_ = std::min(2 * pause_, kLongestPauseFrames);
        }
    }

    bool EarlyChanges::AddPatches(const std::vector<RECT> &areas, uint64_t ptsUs, size_t mostBytes)
    {
        const size_t before = changes_.size();
        size_t left = mostBytes;
        for (const RECT &area : areas)
        {
            std::vector<uint8_t> payload;
            if (!pixels_.Pack(area, ptsUs, left, payload))
            {
                changes_.resize(before);
                return false;
            }
            left -= payload.size() - kPatchHeaderSize;
            changes_.push_back({Msg::Patch, std::move(payload)});
        }
        return true;
    }

    void EarlyChanges::Remember(const RECT &area)
    {
        const PictureRows now = pixels_.Rows();
        const size_t offset = size_t(area.left) * 4, bytes = size_t(area.right - area.left) * 4, pitch = size_t(width_) * 4;
        for (LONG y = area.top; y < area.bottom; ++y)
            memcpy(remembered_.data() + size_t(y) * pitch + offset, now.bgra + size_t(y) * now.pitch + offset, bytes);
    }

} // namespace pd
