// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
// Which of the changes that came ahead of the video may be on the screen now. Numbers only: no GL, no Android.
#pragma once
#include <cstddef>
#include <cstdint>
#include <deque>

namespace pad
{

    // The changes travel by TCP and frames may travel by UDP, so either can overtake the other. All times are the PC's (pts).
    class PatchOrder
    {
    public:
        static constexpr int64_t kNeedsNothing = INT64_MIN;

        // The shown frame holds it already, or there is none yet to draw it on.
        bool IsLate(int64_t ptsUs) const { return !anyShown_ || ptsUs <= shownUs_; }
        // needsUs: it builds on a picture that came as video only, so a frame at least this new must be there first.
        void Add(int64_t ptsUs, int64_t needsUs) { changes_.push_back({ptsUs, needsUs}); }
        // Another frame is shown. Returns how many of the oldest changes it holds; they are forgotten.
        size_t FrameShown(int64_t ptsUs);
        void DropFirst(size_t count);
        // Another connection: the PC's clock starts again.
        void Restart();

        // So many, from the oldest, may be drawn. The others wait for their frame.
        size_t Ready() const;
        int64_t NewestReadyUs() const; // 0 = none

    private:
        struct Change
        {
            int64_t ptsUs, needsUs;
        };
        std::deque<Change> changes_; // oldest first
        int64_t shownUs_ = 0;
        bool anyShown_ = false;
    };

} // namespace pad
