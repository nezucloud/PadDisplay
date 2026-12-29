// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
// Video frames cut into pieces that fit a datagram each, kept until the tablet has them. Numbers and bytes only: no socket, no clock.
// The tablet's half is FrameAssembler.kt, the format is in docs/PROTOCOL.md (Video over UDP).
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace pd
{

    constexpr size_t kDatagramBytes = 1350; // fits a tunnel's smaller packets too, and is never split on the way
    constexpr size_t kDatagramNumberBytes = 8, kDatagramTagBytes = 16;
    constexpr size_t kPieceHeaderBytes = 10; // u16 epoch, u32 frame, u16 piece, u16 pieces
    constexpr size_t kPieceBytes = kDatagramBytes - kDatagramNumberBytes - kDatagramTagBytes - kPieceHeaderBytes;
    constexpr uint16_t kAllPieces = 0xFFFF;

    struct PieceId
    {
        uint32_t frame = 0;
        uint16_t piece = 0;
        bool operator==(const PieceId &) const = default;
    };

    // Not for two threads at once.
    class FramePieces
    {
    public:
        // More than flow control lets wait at once (FlowControl::FramesInFlight).
        static constexpr uint32_t kFrames = 16;

        struct Arrived
        {
            uint64_t ptsUs = 0; // the newest frame the tablet has, with all before it
            uint64_t sentUs = 0;
        };

        // A keyframe went over TCP: the tablet forgets what it still misses, and counting starts again.
        void NewEpoch();
        // The number of the frame. Its pieces are 0 .. PiecesOf(it) - 1.
        uint32_t Add(const uint8_t *frame, size_t len, uint64_t ptsUs, uint64_t sentUs);
        uint16_t PiecesOf(uint32_t frame) const;
        // Header and bytes, at most kPieceHeaderBytes + kPieceBytes. 0 = not kept (any more).
        size_t Write(const PieceId &id, uint8_t *out) const;
        // false = it went again less than patienceUs ago. Else it counts as sent again now.
        bool MaySendAgain(const PieceId &id, uint64_t nowUs, uint64_t patienceUs);
        // Asks the tablet what it has.
        size_t WriteQuestion(uint8_t *out) const;

        bool AllArrived() const { return arrived_ == next_; }
        PieceId Last() const { return {next_ - 1, uint16_t(PiecesOf(next_ - 1) - 1)}; } // only if not AllArrived

        // What the tablet answers. missing: what to send again. true = more frames than before are there.
        bool OnReport(const uint8_t *report, size_t len, Arrived &arrived, std::vector<PieceId> &missing);

    private:
        struct Frame
        {
            std::vector<uint8_t> bytes;    // reused
            std::vector<uint64_t> againUs; // reused; when each piece last went again, 0 = it did not
            uint64_t ptsUs = 0, sentUs = 0;
        };
        bool Kept(uint32_t frame) const { return next_ - frame - 1 < kFrames && frame >= arrived_ && frame < next_; }

        std::array<Frame, kFrames> frames_;
        uint16_t epoch_ = 0;
        uint32_t next_ = 0;    // the number the next frame gets
        uint32_t arrived_ = 0; // all below are there
    };

} // namespace pd
