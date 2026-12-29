// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#pragma once
#include "patch_order.h"
#include "scene.h"

#include <cstdint>
#include <vector>

namespace pad
{

    // Changes that came ahead of the video: small ones as pixels (Msg::Patch), scrolling as a move (Msg::Move). A frame that was made before a patch does not hold it, so
    // a patch is drawn over every older frame, until one arrives that is newer. Drawing thread only, with its GL context current.
    class Patches
    {
    public:
        // One payload. false = damaged, not inside the picture, or too late: ignored, the video brings it.
        bool AddMove(const std::vector<uint8_t> &payload, const PictureSize &picture);
        bool Add(const std::vector<uint8_t> &payload, const PictureSize &picture);
        void DropShownBy(int64_t framePtsUs); // the frame holds these already
        void Restart();                       // another connection: nothing of the last one may stay
        int64_t NewestPtsUs() const { return order_.NewestReadyUs(); }

        // A move can have to wait for its frame, and all after it with it. The rest of this class is about the others.
        bool AnyNew() const { return onScreen_ < order_.Ready(); } // not on the screen yet
        void AreOnScreen() { onScreen_ = order_.Ready(); }
        // Those that are not yet in the scene, or all of them if it has just been filled with a new frame.
        void ApplyTo(Scene &scene, const QuadProgram &copy, bool newFrame);
        // Without a scene: straight into the bound target. No moves.
        void DrawAll(const QuadProgram &stretch, const Turn &turn, const PictureSize &picture);
        void DrawNew(const QuadProgram &stretch, const Turn &turn, const PictureSize &picture);
        // Where the new ones are to be seen.
        std::vector<Area> NewPlaces(const PictureSize &picture) const;
        // The new ones with the CPU. false = they are too large for that, or the buffer cannot be had: nothing is drawn then.
        bool DrawNewOnCpu(FrontBuffer &front, const Turn &turn, const PictureSize &picture) const;
        void Delete();

    private:
        struct Patch
        {
            int x = 0, y = 0, width = 0, height = 0;
            bool isMove = false;
            int dx = 0, dy = 0; // of a move
            std::vector<uint8_t> rgba;
            GLuint texture = 0; // made when the GPU first needs it

            // Without the margin, except where the picture itself ends.
            Area Drawn(const PictureSize &picture) const;
            void MakeTexture();
        };
        // False also for one that is too late.
        bool ReadPlace(const std::vector<uint8_t> &payload, const PictureSize &picture, Patch &patch) const;
        void Keep(Patch patch, int64_t ptsUs, int64_t needsUs);
        void DrawFrom(size_t first, const QuadProgram &stretch, const Turn &turn, const PictureSize &picture);
        static void DrawOne(Patch &patch, const QuadProgram &program, const Turn &turn, const PictureSize &picture);
        void Forget(size_t count); // the oldest, which order_ has dropped

        std::vector<Patch> patches_; // oldest first
        PatchOrder order_;           // one entry for each
        size_t inScene_ = 0;         // so many of them
        size_t onScreen_ = 0;
    };

} // namespace pad
