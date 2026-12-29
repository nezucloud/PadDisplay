// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "net/aes_gcm.h"
#include "net/frame_pieces.h"
#include "protocol.h"
#include "session/loss_watch.h"

#include <cstdio>
#include <vector>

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

    std::vector<uint8_t> FrameOf(size_t bytes)
    {
        std::vector<uint8_t> frame(bytes);
        for (size_t i = 0; i < bytes; ++i)
            frame[i] = uint8_t(i * 7 + i / 251);
        return frame;
    }

    std::vector<uint8_t> Report(uint16_t epoch, uint32_t have, const std::vector<PieceId> &missing = {})
    {
        std::vector<uint8_t> report(6 + missing.size() * 6);
        wr16(report.data(), epoch);
        wr32(report.data() + 2, have);
        for (size_t i = 0; i < missing.size(); ++i)
        {
            wr32(report.data() + 6 + i * 6, missing[i].frame);
            wr16(report.data() + 10 + i * 6, missing[i].piece);
        }
        return report;
    }

    struct Answer
    {
        bool more = false;
        FramePieces::Arrived arrived;
        std::vector<PieceId> missing;
    };

    Answer Tell(FramePieces &pieces, const std::vector<uint8_t> &report)
    {
        Answer answer;
        answer.more = pieces.OnReport(report.data(), report.size(), answer.arrived, answer.missing);
        return answer;
    }

    void PiecesHoldTheWholeFrame()
    {
        FramePieces pieces;
        const std::vector<uint8_t> frame = FrameOf(kPieceBytes * 2 + 5);
        const uint32_t number = pieces.Add(frame.data(), frame.size(), 77, 0);
        std::vector<uint8_t> together;
        uint8_t piece[kPieceHeaderBytes + kPieceBytes];
        for (uint16_t i = 0; i < pieces.PiecesOf(number); ++i)
        {
            const size_t len = pieces.Write({number, i}, piece);
            Expect("a piece says which it is", rd32(piece + 2) == number && rd16(piece + 6) == i && rd16(piece + 8) == 3);
            together.insert(together.end(), piece + kPieceHeaderBytes, piece + len);
        }
        Expect("the pieces hold the whole frame", together == frame);
        Expect("there is no piece behind the last", pieces.Write({number, 3}, piece) == 0);
    }

    void ReportsTellWhatArrived()
    {
        FramePieces pieces;
        const std::vector<uint8_t> frame = FrameOf(3000);
        for (uint64_t pts = 100; pts < 104; ++pts)
            pieces.Add(frame.data(), frame.size(), pts, pts * 10);
        const Answer two = Tell(pieces, Report(0, 2));
        Expect("the newest frame that arrived", two.more && two.arrived.ptsUs == 101 && two.arrived.sentUs == 1010);
        Expect("the same report again tells nothing", !Tell(pieces, Report(0, 2)).more);
        Expect("an older one neither", !Tell(pieces, Report(0, 1)).more);
        Expect("some are still on their way", !pieces.AllArrived() && pieces.Last() == PieceId{3, 2});
        Expect("frames never sent cannot have arrived", !Tell(pieces, Report(0, 5)).more);
        Expect("then all are there", Tell(pieces, Report(0, 4)).more && pieces.AllArrived());
    }

    void MissingPiecesAreSentAgain()
    {
        FramePieces pieces;
        const std::vector<uint8_t> frame = FrameOf(3000);
        for (int i = 0; i < 3; ++i)
            pieces.Add(frame.data(), frame.size(), 0, 0);
        const Answer answer = Tell(pieces, Report(0, 1, {{0, 1}, {1, 2}, {1, 9}, {2, kAllPieces}, {7, 0}}));
        const std::vector<PieceId> expected{{1, 2}, {2, 0}, {2, 1}, {2, 2}};
        Expect("only pieces that exist and are still needed", answer.missing == expected);
        Expect("a lost piece goes again at once", pieces.MaySendAgain({1, 2}, 5000, 3000));
        Expect("not while that is still on its way", !pieces.MaySendAgain({1, 2}, 7000, 3000));
        Expect("but then once more", pieces.MaySendAgain({1, 2}, 8000, 3000));
    }

    void AKeyframeStartsAnew()
    {
        FramePieces pieces;
        const std::vector<uint8_t> frame = FrameOf(100);
        pieces.Add(frame.data(), frame.size(), 1, 0);
        pieces.NewEpoch();
        Expect("nothing is waited for after a keyframe", pieces.AllArrived());
        pieces.Add(frame.data(), frame.size(), 2, 0);
        Expect("a report from before it says nothing", !Tell(pieces, Report(0, 1)).more);
        Expect("one from after it does", Tell(pieces, Report(1, 1)).arrived.ptsUs == 2);
    }

    void OldFramesAreNotKept()
    {
        FramePieces pieces;
        const std::vector<uint8_t> frame = FrameOf(100);
        for (uint32_t i = 0; i <= FramePieces::kFrames; ++i)
            pieces.Add(frame.data(), frame.size(), i, 0);
        uint8_t piece[kPieceHeaderBytes + kPieceBytes];
        Expect("a frame that made room for another", pieces.Write({0, 0}, piece) == 0 && pieces.Write({1, 0}, piece) != 0);
    }

    // Test case 2 of the GCM specification: key, nonce and one block all zero. The tablet uses the cipher of Android.
    void SealsAsTheStandardSays()
    {
        const AesKey zero{};
        DatagramCipher cipher(zero);
        const uint8_t plain[16] = {};
        const uint8_t expected[32] = {0x03, 0x88, 0xda, 0xce, 0x60, 0xb6, 0xa3, 0x92, 0xf3, 0x28, 0xc2, 0xb9, 0x71, 0xb2, 0xfe, 0x78,
                                      0xab, 0x6e, 0x47, 0xd4, 0x2c, 0xec, 0x13, 0xbd, 0xf5, 0x3a, 0x67, 0xb2, 0x12, 0x57, 0xbd, 0xdf};
        uint8_t sealed[32] = {}, opened[16] = {1};
        Expect("sealed as in the standard's example", cipher.Seal(0, plain, sizeof(plain), sealed) && memcmp(sealed, expected, sizeof(sealed)) == 0);
        Expect("opened again", cipher.Open(0, sealed, sizeof(sealed), opened) && memcmp(opened, plain, sizeof(plain)) == 0);
        Expect("not under another number", !cipher.Open(1, sealed, sizeof(sealed), opened));
        sealed[3] ^= 1;
        Expect("not when changed on the way", !cipher.Open(0, sealed, sizeof(sealed), opened));
    }

    void LossHasToKeepComing()
    {
        LossWatch once;
        Expect("a clean second", !once.OnSecond({0, 1000000, 0}));
        Expect("one bad second is none", !once.OnSecond({90000, 2000000, 0}));
        LossWatch steady;
        steady.OnSecond({5000, 1000000, 0});
        steady.OnSecond({10000, 2000000, 0});
        Expect("three in ten are", steady.OnSecond({15000, 3000000, 0}));
        LossWatch quiet;
        quiet.OnSecond({1400, 100000, 0});
        quiet.OnSecond({2800, 200000, 0});
        Expect("a few packets while little is sent are not", !quiet.OnSecond({4200, 300000, 0}));
        LossWatch little;
        bool lossy = false;
        for (uint64_t i = 1; i < 20; ++i)
            lossy |= little.OnSecond({i * 1000, i * 2000000, 0});
        Expect("a packet in two thousand is no loss worth it", !lossy);
        LossWatch timeouts;
        Expect("two long waits are", timeouts.OnSecond({3000, 1000000, 2}));
        for (int i = 0; i < 10; ++i)
            lossy = timeouts.OnSecond({3000, 1000000, 2});
        Expect("not for ever", !lossy);
    }

} // namespace

int main()
{
    PiecesHoldTheWholeFrame();
    ReportsTellWhatArrived();
    MissingPiecesAreSentAgain();
    AKeyframeStartsAnew();
    OldFramesAreNotKept();
    SealsAsTheStandardSays();
    LossHasToKeepComing();
    if (failures == 0)
        std::printf("frame pieces: all tests passed\n");
    return failures ? 1 : 0;
}
