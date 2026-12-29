// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#pragma once
#include "aes_gcm.h"
#include "frame_pieces.h"
#include "stopevent.h"

#include <winsock2.h>
#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace pd
{

    // The video's own way to the tablet, for a link that loses packets. TCP holds back everything behind a lost packet until it was
    // sent again, and becomes slower besides: at 1 % loss every twentieth frame was 90 ms late. Here the tablet asks at once for
    // just the piece it misses. Keyframes and all else stay on the TLS connection, which also carries the keys. The PC sends first,
    // so its firewall needs no opening and nobody else is listened to.
    class VideoUdp
    {
    public:
        // The tablet has this frame and all before it. Called on this object's own thread.
        using ArrivedFn = std::function<void(uint64_t ptsUs)>;

        VideoUdp(SOCKET tcp, ArrivedFn arrived) : tcp_(tcp), arrived_(std::move(arrived)) {}
        ~VideoUdp();
        VideoUdp(const VideoUdp &) = delete;
        VideoUdp &operator=(const VideoUdp &) = delete;

        // Session thread, once: the payload of Msg::VideoKey for the tablet. Empty = not possible here.
        std::vector<uint8_t> Offer();
        bool Offered() const { return offered_; }
        // Receive thread: the tablet's answer. Checks the way and then is Ready.
        void Connect(uint16_t tabletPort);
        // The way works, and frames may take it.
        bool Ready() const { return ready_ && !givenUp_; }

        // Session thread. SendFrame never waits: what the socket will not take, the tablet asks for again.
        void SendFrame(const uint8_t *frame, size_t len, uint64_t ptsUs);
        void OnKeyframeOverTcp();
        // Nothing arrived any more for this long although frames were sent. 0 = all is well.
        uint64_t SilentForUs(uint64_t nowUs) const;
        void GiveUp() { givenUp_ = true; }

        struct Counts
        {
            uint32_t sent = 0, again = 0; // datagrams
        };
        Counts TakeCounts() { return {sent_.exchange(0), again_.exchange(0)}; }

    private:
        void Run();
        void ReadReports(uint64_t now);
        void Ask(uint64_t now);
        DWORD WaitMs(uint64_t now) const;
        uint64_t PatienceUs() const;
        void Send(const uint8_t *datagrams, size_t len);
        size_t Seal(const PieceId &id, uint8_t *out); // mutex_ held. 0 = nothing to send

        const SOCKET tcp_;
        const ArrivedFn arrived_;
        SOCKET s_ = INVALID_SOCKET;
        bool offered_ = false;
        bool bursts_ = false; // Windows cuts one large send into datagrams (10 2004+): one call per frame instead of forty
        std::atomic<bool> ready_{false}, givenUp_{false};
        std::unique_ptr<DatagramCipher> toTablet_, toPc_;

        mutable std::mutex mutex_; // held while a frame is sealed and handed to the socket, which does not wait
        FramePieces pieces_;
        uint64_t number_ = 0;         // of the last datagram sent
        uint64_t waitingSinceUs_ = 0; // the oldest news still expected from the tablet; 0 = none
        uint64_t lastSentUs_ = 0;     // frame, question or repeat
        int questions_ = 0;           // asked before the first answer
        int silentAsks_ = 0;          // since the tablet last had news
        uint32_t answerUs_ = 10000;   // how long the tablet takes to answer, about
        std::vector<uint8_t> burst_;  // reused

        uint64_t lastNumber_ = 0; // own thread only, as all below: what came before it is a repeat of somebody's
        std::vector<PieceId> missing_;
        StopEvent stop_;
        HANDLE readable_ = nullptr, frameSent_ = nullptr;
        std::thread thread_;

        std::atomic<uint32_t> sent_{0}, again_{0};
    };

} // namespace pd
