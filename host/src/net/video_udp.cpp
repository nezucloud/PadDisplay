// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "video_udp.h"
#include "log.h"
#include "net.h"
#include "realtime.h"

#include <mswsock.h>
#include <ws2tcpip.h>
#include <algorithm>
#include <cstring>
#include <utility>

namespace pd
{
    namespace
    {

        constexpr DWORD kUdpSendMsgSize = 2;          // UDP_SEND_MSG_SIZE, which the headers hide below Windows 10 2004
        constexpr size_t kMostPerBurst = 40;          // datagrams; Windows takes at most 64 KB at once
        constexpr int kSendBufferBytes = 1024 * 1024; // a frame or two, so a send never has to wait
        constexpr uint64_t kAskEveryUs = 100000;      // while nothing has come back yet
        constexpr int kMostQuestions = 30;            // then something on the way does not let these through
        constexpr uint64_t kAnswerSlackUs = 8000;     // a report may be this much later than usual before the last piece goes again
        constexpr uint32_t kSlowestAnswerUs = 1000000;
        constexpr int kMostDoublings = 4;

        void SetPort(sockaddr_storage &address, uint16_t port)
        {
            if (address.ss_family == AF_INET6)
                reinterpret_cast<sockaddr_in6 &>(address).sin6_port = htons(port);
            else
                reinterpret_cast<sockaddr_in &>(address).sin_port = htons(port);
        }

        uint16_t PortOf(const sockaddr_storage &address)
        {
            return ntohs(address.ss_family == AF_INET6 ? reinterpret_cast<const sockaddr_in6 &>(address).sin6_port
                                                       : reinterpret_cast<const sockaddr_in &>(address).sin_port);
        }

        // On the address the tablet reached, on a port of Windows' choice.
        SOCKET OpenBeside(SOCKET tcp, uint16_t &port)
        {
            sockaddr_storage local{};
            int len = sizeof(local);
            if (getsockname(tcp, reinterpret_cast<sockaddr *>(&local), &len) != 0)
                return INVALID_SOCKET;
            const SOCKET s = socket(local.ss_family, SOCK_DGRAM, IPPROTO_UDP);
            if (s == INVALID_SOCKET)
                return s;
            NoInherit(s);
            DWORD off = 0;
            if (local.ss_family == AF_INET6)
                setsockopt(s, IPPROTO_IPV6, IPV6_V6ONLY, reinterpret_cast<const char *>(&off), sizeof(off));
            setsockopt(s, SOL_SOCKET, SO_SNDBUF, reinterpret_cast<const char *>(&kSendBufferBytes), sizeof(kSendBufferBytes));
            // Else one "nobody listens there" from the tablet's side would end every later receive with an error.
            BOOL reset = FALSE;
            DWORD got = 0;
            WSAIoctl(s, SIO_UDP_CONNRESET, &reset, sizeof(reset), nullptr, 0, &got, nullptr, nullptr);
            SetPort(local, 0);
            if (bind(s, reinterpret_cast<sockaddr *>(&local), len) != 0 || getsockname(s, reinterpret_cast<sockaddr *>(&local), &len) != 0)
            {
                closesocket(s);
                return INVALID_SOCKET;
            }
            port = PortOf(local);
            return s;
        }

    } // namespace

    VideoUdp::~VideoUdp()
    {
        stop_.Request();
        if (thread_.joinable())
            thread_.join();
        if (s_ != INVALID_SOCKET)
            closesocket(s_);
        if (readable_)
            WSACloseEvent(readable_);
        if (frameSent_)
            CloseHandle(frameSent_);
    }

    std::vector<uint8_t> VideoUdp::Offer()
    {
        offered_ = true;
        AesKey toTablet{}, toPc{};
        uint16_t port = 0;
        if (!MakeRandomKey(toTablet) || !MakeRandomKey(toPc) || (s_ = OpenBeside(tcp_, port)) == INVALID_SOCKET)
        {
            LOGI("udp: not available (%d)", WSAGetLastError());
            return {};
        }
        toTablet_ = std::make_unique<DatagramCipher>(toTablet);
        toPc_ = std::make_unique<DatagramCipher>(toPc);
        if (!toTablet_->Works() || !toPc_->Works())
            return {};
        const DWORD size = kDatagramBytes;
        bursts_ = setsockopt(s_, IPPROTO_UDP, kUdpSendMsgSize, reinterpret_cast<const char *>(&size), sizeof(size)) == 0;
        std::vector<uint8_t> offer(2);
        wr16(offer.data(), port);
        offer.insert(offer.end(), toTablet.begin(), toTablet.end());
        offer.insert(offer.end(), toPc.begin(), toPc.end());
        SecureZeroMemory(toTablet.data(), toTablet.size());
        SecureZeroMemory(toPc.data(), toPc.size());
        return offer;
    }

    void VideoUdp::Connect(uint16_t tabletPort)
    {
        if (s_ == INVALID_SOCKET || thread_.joinable())
            return;
        sockaddr_storage tablet{};
        int len = sizeof(tablet);
        if (getpeername(tcp_, reinterpret_cast<sockaddr *>(&tablet), &len) != 0)
            return;
        SetPort(tablet, tabletPort);
        readable_ = WSACreateEvent();
        frameSent_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        // Connected: Windows drops what anyone else sends to this port.
        if (connect(s_, reinterpret_cast<sockaddr *>(&tablet), len) != 0 || WSAEventSelect(s_, readable_, FD_READ) != 0)
        {
            LOGI("udp: no way to the tablet (%d)", WSAGetLastError());
            return;
        }
        thread_ = std::thread([this]
                              { Run(); });
    }

    size_t VideoUdp::Seal(const PieceId &id, uint8_t *out)
    {
        uint8_t plain[kPieceHeaderBytes + kPieceBytes];
        const size_t len = id.piece == kAllPieces ? pieces_.WriteQuestion(plain) : pieces_.Write(id, plain);
        if (len == 0)
            return 0;
        wr64(out, ++number_);
        return toTablet_->Seal(number_, plain, len, out + kDatagramNumberBytes) ? kDatagramNumberBytes + len + kDatagramTagBytes : 0;
    }

    void VideoUdp::Send(const uint8_t *datagrams, size_t len)
    {
        const size_t most = bursts_ ? len : kDatagramBytes;
        for (size_t at = 0; at < len; at += most)
            send(s_, reinterpret_cast<const char *>(datagrams + at), int(std::min(most, len - at)), 0);
    }

    void VideoUdp::SendFrame(const uint8_t *frame, size_t len, uint64_t ptsUs)
    {
        const uint64_t now = NowUs();
        std::lock_guard lock(mutex_);
        const uint32_t number = pieces_.Add(frame, len, ptsUs, now);
        const uint16_t pieces = pieces_.PiecesOf(number);
        burst_.resize(kMostPerBurst * kDatagramBytes);
        size_t filled = 0;
        for (uint16_t piece = 0; piece < pieces; ++piece)
        {
            filled += Seal({number, piece}, burst_.data() + filled); // all but the last fill their datagram
            if (filled == burst_.size() || piece + 1 == pieces)
                Send(burst_.data(), std::exchange(filled, 0));
        }
        sent_ += pieces;
        lastSentUs_ = now;
        if (waitingSinceUs_ == 0)
        {
            waitingSinceUs_ = now;
            SetEvent(frameSent_);
        }
    }

    void VideoUdp::OnKeyframeOverTcp()
    {
        std::lock_guard lock(mutex_);
        pieces_.NewEpoch();
        waitingSinceUs_ = 0;
    }

    uint64_t VideoUdp::SilentForUs(uint64_t nowUs) const
    {
        std::lock_guard lock(mutex_);
        return waitingSinceUs_ != 0 && nowUs > waitingSinceUs_ ? nowUs - waitingSinceUs_ : 0;
    }

    void VideoUdp::Run()
    {
        MakeRealtimeThread(L"Games"); // the encoder may be waiting for these reports
        const HANDLE events[] = {stop_.Handle(), readable_, frameSent_};
        while (true)
        {
            Ask(NowUs());
            const DWORD woke = WaitForMultipleObjects(DWORD(std::size(events)), events, FALSE, WaitMs(NowUs()));
            if (woke == WAIT_OBJECT_0)
                return;
            if (woke == WAIT_OBJECT_0 + 1)
            {
                WSAResetEvent(readable_); // before reading: what arrives meanwhile sets it again
                ReadReports(NowUs());
            }
        }
    }

    // When the last pieces of a frame are lost, nothing after them tells the tablet. So if no report comes, the last piece goes again.
    void VideoUdp::Ask(uint64_t now)
    {
        uint8_t datagram[kDatagramBytes];
        std::lock_guard lock(mutex_);
        const bool waiting = !ready_ || waitingSinceUs_ != 0;
        if (givenUp_ || !waiting || now - lastSentUs_ < PatienceUs())
            return;
        if (!ready_ && ++questions_ > kMostQuestions)
        {
            LOGI("udp: the tablet does not hear us, the video stays on TCP");
            givenUp_ = true;
            return;
        }
        lastSentUs_ = now;
        ++silentAsks_;
        const size_t len = Seal(pieces_.AllArrived() ? PieceId{0, kAllPieces} : pieces_.Last(), datagram);
        Send(datagram, len);
        ++again_;
    }

    // mutex_ held. Twice as long each time: a link that is only slow must not get the same again and again.
    uint64_t VideoUdp::PatienceUs() const
    {
        return ready_ ? (answerUs_ + kAnswerSlackUs) << std::min(silentAsks_, kMostDoublings) : kAskEveryUs;
    }

    DWORD VideoUdp::WaitMs(uint64_t now) const
    {
        std::lock_guard lock(mutex_);
        if (givenUp_ || (ready_ && waitingSinceUs_ == 0))
            return INFINITE;
        const uint64_t patienceUs = PatienceUs(), waited = now - lastSentUs_;
        return waited >= patienceUs ? 0 : DWORD((patienceUs - waited + 999) / 1000);
    }

    void VideoUdp::ReadReports(uint64_t now)
    {
        uint8_t sealed[kDatagramBytes], report[kDatagramBytes], datagram[kDatagramBytes];
        for (int got; (got = recv(s_, reinterpret_cast<char *>(sealed), sizeof(sealed), 0)) != SOCKET_ERROR;)
        {
            const size_t len = size_t(got);
            if (len < kDatagramNumberBytes + kDatagramTagBytes)
                continue;
            const uint64_t number = rd64(sealed);
            if (number <= lastNumber_ || !toPc_->Open(number, sealed + kDatagramNumberBytes, len - kDatagramNumberBytes, report))
                continue; // old, sent again by somebody else, or not the tablet's. Every report says all, so a late one is no loss
            lastNumber_ = number;
            if (!ready_.exchange(true))
                LOGI("udp: the tablet answers");
            FramePieces::Arrived arrived;
            bool more = false;
            {
                std::lock_guard lock(mutex_);
                more = pieces_.OnReport(report, len - kDatagramNumberBytes - kDatagramTagBytes, arrived, missing_);
                if (more)
                {
                    const uint32_t took = uint32_t(std::min<uint64_t>(now - arrived.sentUs, kSlowestAnswerUs));
                    answerUs_ = uint32_t((uint64_t(answerUs_) * 7 + took) / 8);
                    silentAsks_ = 0;
                    waitingSinceUs_ = pieces_.AllArrived() ? 0 : now;
                }
                // Asked for again before what was sent again can have arrived: it is on its way.
                std::erase_if(missing_, [&](const PieceId &id)
                              { return !pieces_.MaySendAgain(id, now, answerUs_ * 3 / 4); });
                for (const PieceId &id : missing_)
                    Send(datagram, Seal(id, datagram));
                if (!missing_.empty())
                    lastSentUs_ = now;
            }
            again_ += uint32_t(missing_.size());
            if (more)
                arrived_(arrived.ptsUs);
        }
    }

} // namespace pd
