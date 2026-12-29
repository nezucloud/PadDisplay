// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "frame_pieces.h"
#include "protocol.h"

#include <algorithm>
#include <cstring>

namespace pd
{
    namespace
    {

        constexpr size_t kReportHeaderBytes = 6, kMissingBytes = 6;

    } // namespace

    void FramePieces::NewEpoch()
    {
        ++epoch_;
        next_ = arrived_ = 0;
    }

    uint32_t FramePieces::Add(const uint8_t *frame, size_t len, uint64_t ptsUs, uint64_t sentUs)
    {
        Frame &kept = frames_[next_ % kFrames];
        kept.bytes.assign(frame, frame + len);
        kept.againUs.assign((len + kPieceBytes - 1) / kPieceBytes, 0);
        kept.ptsUs = ptsUs;
        kept.sentUs = sentUs;
        return next_++;
    }

    uint16_t FramePieces::PiecesOf(uint32_t frame) const
    {
        return uint16_t((frames_[frame % kFrames].bytes.size() + kPieceBytes - 1) / kPieceBytes);
    }

    size_t FramePieces::Write(const PieceId &id, uint8_t *out) const
    {
        if (!Kept(id.frame) || id.piece >= PiecesOf(id.frame))
            return 0;
        const std::vector<uint8_t> &bytes = frames_[id.frame % kFrames].bytes;
        const size_t from = size_t(id.piece) * kPieceBytes, len = std::min(kPieceBytes, bytes.size() - from);
        wr16(out, epoch_);
        wr32(out + 2, id.frame);
        wr16(out + 6, id.piece);
        wr16(out + 8, PiecesOf(id.frame));
        memcpy(out + kPieceHeaderBytes, bytes.data() + from, len);
        return kPieceHeaderBytes + len;
    }

    bool FramePieces::MaySendAgain(const PieceId &id, uint64_t nowUs, uint64_t patienceUs)
    {
        uint64_t &againUs = frames_[id.frame % kFrames].againUs[id.piece];
        if (againUs != 0 && nowUs - againUs < patienceUs)
            return false;
        againUs = nowUs;
        return true;
    }

    size_t FramePieces::WriteQuestion(uint8_t *out) const
    {
        memset(out, 0, kPieceHeaderBytes); // of 0 pieces
        wr16(out, epoch_);
        return kPieceHeaderBytes;
    }

    bool FramePieces::OnReport(const uint8_t *report, size_t len, Arrived &arrived, std::vector<PieceId> &missing)
    {
        missing.clear();
        if (len < kReportHeaderBytes || rd16(report) != epoch_)
            return false;
        const uint32_t have = rd32(report + 2);
        if (have > next_ || have < arrived_)
            return false;
        const bool more = have > arrived_;
        arrived_ = have;
        if (more)
            arrived = {frames_[(have - 1) % kFrames].ptsUs, frames_[(have - 1) % kFrames].sentUs};
        for (size_t at = kReportHeaderBytes; at + kMissingBytes <= len; at += kMissingBytes)
        {
            const PieceId id{rd32(report + at), rd16(report + at + 4)};
            if (!Kept(id.frame))
                continue;
            if (id.piece == kAllPieces)
                for (uint16_t piece = 0; piece < PiecesOf(id.frame); ++piece)
                    missing.push_back({id.frame, piece});
            else if (id.piece < PiecesOf(id.frame))
                missing.push_back(id);
        }
        return more;
    }

} // namespace pd
