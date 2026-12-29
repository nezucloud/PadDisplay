// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "patches.h"
#include "patch_codec.h"

#include <algorithm>
#include <utility>

namespace pad
{
    namespace
    {

        constexpr size_t kHeaderSize = 16;
        constexpr size_t kMoveSize = 29;
        constexpr size_t kMoveNeeds = 21;            // where a Move says which frame it builds on
        constexpr size_t kMost = 64;                 // more than ever wait for their frame
        constexpr int kMargin = 2;                   // unchanged pixels around the change, for the upscaler to look at (patch_area.h on the PC)
        constexpr long long kMostCpuPixels = 150000; // about a millisecond; above it the GPU is quicker, even from its sleep

        int Read16(const uint8_t *p) { return p[0] | p[1] << 8; }

        int64_t Read64(const uint8_t *p)
        {
            uint64_t value = 0;
            for (int i = 7; i >= 0; --i)
                value = value << 8 | p[i];
            return int64_t(value);
        }

    } // namespace

    bool Patches::ReadPlace(const std::vector<uint8_t> &payload, const PictureSize &picture, Patch &patch) const
    {
        if (payload.size() < kHeaderSize || order_.IsLate(Read64(payload.data())))
            return false;
        patch.x = Read16(&payload[8]);
        patch.y = Read16(&payload[10]);
        patch.width = Read16(&payload[12]);
        patch.height = Read16(&payload[14]);
        return patch.width > 0 && patch.height > 0 && patch.x + patch.width <= picture.width && patch.y + patch.height <= picture.height;
    }

    bool Patches::AddMove(const std::vector<uint8_t> &payload, const PictureSize &picture)
    {
        Patch move;
        if (!ReadPlace(payload, picture, move) || payload.size() < kMoveSize)
            return false;
        move.isMove = true;
        move.dx = int16_t(Read16(&payload[16]));
        move.dy = int16_t(Read16(&payload[18]));
        const int fromX = move.x - move.dx, fromY = move.y - move.dy;
        if (fromX < 0 || fromY < 0 || fromX + move.width > picture.width || fromY + move.height > picture.height)
            return false;
        Keep(std::move(move), Read64(payload.data()), Read64(&payload[kMoveNeeds]));
        return true;
    }

    bool Patches::Add(const std::vector<uint8_t> &payload, const PictureSize &picture)
    {
        Patch patch;
        if (!ReadPlace(payload, picture, patch))
            return false;
        patch.rgba.resize(size_t(patch.width) * size_t(patch.height) * 4);
        if (!UnpackPatch(payload.data() + kHeaderSize, payload.size() - kHeaderSize, patch.width, patch.height, patch.rgba.data()))
            return false;
        Keep(std::move(patch), Read64(payload.data()), PatchOrder::kNeedsNothing);
        return true;
    }

    void Patches::Keep(Patch patch, int64_t ptsUs, int64_t needsUs)
    {
        if (patches_.size() == kMost)
        {
            order_.DropFirst(1);
            Forget(1);
        }
        patches_.push_back(std::move(patch));
        order_.Add(ptsUs, needsUs);
    }

    void Patches::Patch::MakeTexture()
    {
        texture = NewTexture(GL_TEXTURE_2D);
        glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, width, height);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
    }

    Area Patches::Patch::Drawn(const PictureSize &picture) const
    {
        if (isMove)
            return {x, y, x + width, y + height};
        return {x > 0 ? x + kMargin : 0, y > 0 ? y + kMargin : 0,
                x + width < picture.width ? x + width - kMargin : picture.width, y + height < picture.height ? y + height - kMargin : picture.height};
    }

    void Patches::DropShownBy(int64_t framePtsUs) { Forget(order_.FrameShown(framePtsUs)); }

    void Patches::Restart()
    {
        order_.Restart();
        Forget(patches_.size());
    }

    void Patches::ApplyTo(Scene &scene, const QuadProgram &copy, bool newFrame)
    {
        if (newFrame)
            inScene_ = 0;
        for (const size_t ready = order_.Ready(); inScene_ < ready; ++inScene_)
        {
            const Patch &patch = patches_[inScene_];
            if (patch.isMove)
            {
                scene.Move(patch.Drawn(scene.Size()), patch.dx, patch.dy);
                continue;
            }
            scene.BindForChanges();
            DrawOne(patches_[inScene_], copy, {}, scene.Size());
        }
    }

    void Patches::DrawAll(const QuadProgram &stretch, const Turn &turn, const PictureSize &picture) { DrawFrom(0, stretch, turn, picture); }

    void Patches::DrawNew(const QuadProgram &stretch, const Turn &turn, const PictureSize &picture) { DrawFrom(onScreen_, stretch, turn, picture); }

    void Patches::DrawFrom(size_t first, const QuadProgram &stretch, const Turn &turn, const PictureSize &picture)
    {
        for (size_t i = first; i < order_.Ready(); ++i)
            if (!patches_[i].isMove)
                DrawOne(patches_[i], stretch, turn, picture);
    }

    void Patches::DrawOne(Patch &patch, const QuadProgram &program, const Turn &turn, const PictureSize &picture)
    {
        const Area drawn = patch.Drawn(picture);
        if (drawn.left >= drawn.right || drawn.top >= drawn.bottom)
            return;
        if (!patch.texture)
            patch.MakeTexture();
        const float width = float(patch.width), height = float(patch.height), pictureWidth = float(picture.width), pictureHeight = float(picture.height);
        const float drawnWidth = float(drawn.right - drawn.left), drawnHeight = float(drawn.bottom - drawn.top);
        const float to[4] = {float(drawn.left) / pictureWidth, float(drawn.top) / pictureHeight, drawnWidth / pictureWidth, drawnHeight / pictureHeight};
        const float from[4] = {float(drawn.left - patch.x) / width, float(drawn.top - patch.y) / height, drawnWidth / width, drawnHeight / height};
        program.Use();
        glBindTexture(GL_TEXTURE_2D, patch.texture);
        program.Draw(turn, to, from);
    }

    std::vector<Area> Patches::NewPlaces(const PictureSize &picture) const
    {
        std::vector<Area> places;
        for (size_t i = onScreen_; i < order_.Ready(); ++i)
            places.push_back(patches_[i].Drawn(picture));
        return places;
    }

    bool Patches::DrawNewOnCpu(FrontBuffer &front, const Turn &turn, const PictureSize &picture) const
    {
        const auto first = patches_.begin() + ptrdiff_t(onScreen_), end = patches_.begin() + ptrdiff_t(order_.Ready());
        const Canvas size{nullptr, 0, front.BufferWidth(), front.BufferHeight()};
        long long pixels = 0;
        for (auto patch = first; patch != end; ++patch)
        {
            const Area on = CanvasArea(size, patch->Drawn(picture), picture, turn.place);
            if (patch->isMove)
                return false;
            pixels += (long long)(on.right - on.left) * (on.bottom - on.top);
        }
        if (pixels > kMostCpuPixels)
            return false;
        const Canvas canvas = front.Lock();
        if (!canvas.rgba)
            return false;
        for (auto patch = first; patch != end; ++patch)
            DrawPatch(canvas, {patch->rgba.data(), patch->x, patch->y, patch->width, patch->height}, patch->Drawn(picture), picture, turn.place);
        front.Unlock();
        return true;
    }

    void Patches::Forget(size_t count)
    {
        for (size_t i = 0; i < count; ++i)
            glDeleteTextures(1, &patches_[i].texture); // 0 is ignored
        patches_.erase(patches_.begin(), patches_.begin() + ptrdiff_t(count));
        inScene_ -= std::min(inScene_, count);
        onScreen_ -= std::min(onScreen_, count);
    }

    void Patches::Delete() { Restart(); }

} // namespace pad
