// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "session/flow_control.h"
#include "session/link_speed.h"
#include "session/stream_rate.h"

#include <algorithm>
#include <cstdio>
#include <deque>
#include <functional>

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

    constexpr uint64_t kSecond = 1000000, kMs = 1000;
    constexpr StreamLimits kLimits{4000, 25000};
    constexpr uint32_t kRttUs = 4000;

    // A desktop that never stops moving, streamed at 60 fps over a link that carries one frame after the other.
    class SimulatedStream
    {
    public:
        // kbps(t): what the link carries at that time. stall: nothing at all gets through then.
        std::function<int(uint64_t)> kbps = [](uint64_t)
        { return 100000; };
        uint64_t stallFromUs = 0, stallToUs = 0;
        // Every frame takes this long then, however small it is: the PC or the tablet is busy with something else.
        uint64_t busyFromUs = 0, busyToUs = 0, busyFrameUs = 0;
        StreamRate rate{25000, kLimits};

        void RunUntil(uint64_t endUs)
        {
            for (; now_ < endUs; now_ += 100)
            {
                Carry();
                const StreamLoad load{rate.EncoderKbps(), 60, kRttUs};
                if (speed_.SizeWasNotTheCause(load, now_))
                    rate.UndoOverload();
                else if (const int link = speed_.OverloadedKbps(load, now_))
                    rate.OnOverload(link, now_);
                if (now_ - lastSecondUs_ >= kSecond)
                    EndSecond();
                Send();
            }
        }
        // The longest any frame took that arrived from `fromUs` on.
        uint64_t WorstUs(uint64_t fromUs) const
        {
            uint64_t worst = 0;
            for (const auto &[ackUs, latencyUs] : arrived_)
                if (ackUs >= fromUs)
                    worst = std::max(worst, latencyUs);
            return worst;
        }

    private:
        struct Frame
        {
            uint32_t bytes;
            uint64_t sentUs;
            double leftBits;
            uint64_t startedUs = 0;
        };

        void Carry()
        {
            const bool stalled = now_ >= stallFromUs && now_ < stallToUs;
            double bits = stalled ? 0 : kbps(now_) * 0.1; // per 100 us
            while (!onTheWay_.empty() && bits > 0)
            {
                Frame &f = onTheWay_.front();
                if (f.startedUs == 0)
                    f.startedUs = now_;
                if (now_ >= busyFromUs && now_ < busyToUs && now_ - f.startedUs < busyFrameUs)
                    break;
                const double carried = std::min(bits, f.leftBits);
                f.leftBits -= carried;
                bits -= carried;
                if (f.leftBits > 0)
                    break;
                const uint64_t ackUs = now_ + kRttUs;
                speed_.OnAck(f.bytes, f.sentUs, ackUs, kRttUs);
                arrived_.emplace_back(ackUs, ackUs - f.sentUs);
                latencySumUs_ += ackUs - f.sentUs;
                ++acks_;
                onTheWay_.pop_front();
            }
        }
        void Send()
        {
            if (now_ < nextFrameUs_)
                return;
            if (int(onTheWay_.size()) >= flow_.FramesInFlight(60))
            {
                blockedUs_ += 100;
                return;
            }
            const uint32_t bytes = uint32_t(rate.EncoderKbps()) * 125 / 60;
            onTheWay_.push_back({bytes, now_, bytes * 8.0});
            nextFrameUs_ = now_ + kSecond / uint64_t(rate.Fps(60));
        }
        void EndSecond()
        {
            flow_.OnRtt(kRttUs, now_);
            rate.OnSecond(flow_.Judge({acks_, acks_ ? latencySumUs_ / acks_ : 0, blockedUs_}, rate.Fps(60)), speed_.CarriesKbps(), now_);
            acks_ = 0;
            latencySumUs_ = blockedUs_ = 0;
            lastSecondUs_ = now_;
        }

        uint64_t now_ = kMs, nextFrameUs_ = 0, lastSecondUs_ = 0;
        std::deque<Frame> onTheWay_;
        std::deque<std::pair<uint64_t, uint64_t>> arrived_;
        LinkSpeed speed_;
        FlowControl flow_;
        uint32_t acks_ = 0;
        uint64_t latencySumUs_ = 0, blockedUs_ = 0;
    };

    void AGoodLinkKeepsItsBitrate()
    {
        SimulatedStream s;
        s.RunUntil(10 * kSecond);
        Expect("a good link: nothing is cut", s.rate.EncoderKbps() == 25000 && s.rate.Fps(60) == 60);
    }

    void ASlowerLinkIsFollowedWithinHalfASecond()
    {
        SimulatedStream s;
        s.kbps = [](uint64_t t)
        { return t < 5 * kSecond ? 100000 : 5000; };
        s.RunUntil(5 * kSecond + 500 * kMs);
        Expect("5 Mbps: the bitrate fits after half a second", s.rate.SentKbps() <= 5000);
        s.RunUntil(9 * kSecond);
        Expect("5 Mbps: no frame is late from then on", s.WorstUs(5 * kSecond + 600 * kMs) < 40 * kMs);
    }

    void BelowTheFloorFewerFramesAreSent()
    {
        SimulatedStream s;
        s.kbps = [](uint64_t t)
        { return t < 5 * kSecond ? 100000 : 2500; };
        s.RunUntil(8 * kSecond);
        Expect("2.5 Mbps: frames keep their quality", s.rate.EncoderKbps() == 4000);
        Expect("2.5 Mbps: but there are fewer", s.rate.Fps(60) < 60);
        s.RunUntil(12 * kSecond);
        Expect("2.5 Mbps: none is late", s.WorstUs(9 * kSecond) < 60 * kMs);
    }

    void OneSilenceIsNoReasonToBlurThePicture()
    {
        SimulatedStream s;
        s.stallFromUs = 5 * kSecond;
        s.stallToUs = s.stallFromUs + 300 * kMs;
        s.RunUntil(5 * kSecond + 400 * kMs);
        Expect("a stall of 300 ms cuts nothing at once", s.rate.EncoderKbps() == 25000);
    }

    void ABusyPcDoesNotBlurThePicture()
    {
        SimulatedStream s;
        s.busyFromUs = 5 * kSecond;
        s.busyToUs = s.busyFromUs + 400 * kMs;
        s.busyFrameUs = 25 * kMs;
        s.RunUntil(5 * kSecond + 500 * kMs);
        Expect("smaller frames were no faster: the cut is taken back", s.rate.EncoderKbps() == 25000);
    }

    void ACutThatHelpedStays()
    {
        SimulatedStream s;
        s.kbps = [](uint64_t t)
        { return t < 5 * kSecond ? 100000 : 15000; };
        s.RunUntil(5 * kSecond + 500 * kMs);
        for (uint64_t t = 6; t < 15; ++t)
        {
            s.RunUntil(t * kSecond);
            Expect("15 Mbps: never above it again", s.rate.EncoderKbps() < 15000);
        }
        Expect("15 Mbps: and no frame is late", s.WorstUs(6 * kSecond) < 40 * kMs);
    }

    void ASlowLinkIsNotFloodedLater()
    {
        SimulatedStream s;
        s.kbps = [](uint64_t t)
        { return t < 5 * kSecond ? 100000 : 5000; };
        s.RunUntil(60 * kSecond);
        Expect("5 Mbps: its speed before that is forgotten", s.WorstUs(6 * kSecond) < 60 * kMs);
    }

    void AFastLinkIsUsedAgainAtOnce()
    {
        StreamRate rate(4000, {4000, 80000});
        rate.OnSecond(LinkState::Clear, 100000, kSecond);
        rate.OnSecond(LinkState::Clear, 100000, 2 * kSecond);
        Expect("half of what a frame alone gets", rate.EncoderKbps() == 50000);
    }

    void ALinkThatRecoversGetsItsQualityBack()
    {
        SimulatedStream s;
        s.kbps = [](uint64_t t)
        { return t < 5 * kSecond || t > 10 * kSecond ? 100000 : 2500; };
        s.RunUntil(60 * kSecond);
        Expect("back to full quality", s.rate.EncoderKbps() == 25000 && s.rate.Fps(60) == 60);
    }

    void AKnownLimitIsNotTriedAgainAtOnce()
    {
        StreamRate rate(25000, kLimits);
        Expect("cut at once to what fits", rate.OnOverload(10000, kSecond) && rate.EncoderKbps() == 7000);
        for (uint64_t s = 2; s < 10; ++s)
            rate.OnSecond(LinkState::Clear, 0, s * kSecond);
        Expect("held below the limit", rate.EncoderKbps() == 7000);
        for (uint64_t s = 11; s < 14; ++s)
            rate.OnSecond(LinkState::Clear, 0, s * kSecond);
        Expect("tried again later", rate.EncoderKbps() > 7000);
    }

    void OneSlowdownIsAnsweredOnce()
    {
        StreamRate rate(25000, kLimits);
        rate.OnOverload(10000, kSecond);
        Expect("the second with the late frames in it cuts nothing more", !rate.OnSecond(LinkState::Congested, 0, kSecond + 300 * kMs));
        Expect("a later one does", rate.OnSecond(LinkState::Congested, 0, 3 * kSecond) && rate.EncoderKbps() == 5250);
    }

    void AlmostEnoughCostsOnlyAFewFrames()
    {
        StreamRate rate(25000, kLimits);
        rate.OnOverload(5150, kSecond);
        Expect("3.6 of 4 Mbps: 54 of 60 frames", rate.Fps(60) == 54);
    }

    void SmallLateFramesAreNotTheBitratesFault()
    {
        LinkSpeed speed;
        for (uint64_t i = 1; i <= 6; ++i)
            speed.OnAck(300, i * 10 * kMs, i * 10 * kMs + 60 * kMs, kRttUs);
        Expect("tiny frames say nothing", speed.OverloadedKbps({25000, 60, kRttUs}, 130 * kMs) == 0);
    }

} // namespace

int main()
{
    AGoodLinkKeepsItsBitrate();
    ASlowerLinkIsFollowedWithinHalfASecond();
    BelowTheFloorFewerFramesAreSent();
    OneSilenceIsNoReasonToBlurThePicture();
    ABusyPcDoesNotBlurThePicture();
    ACutThatHelpedStays();
    ASlowLinkIsNotFloodedLater();
    AFastLinkIsUsedAgainAtOnce();
    ALinkThatRecoversGetsItsQualityBack();
    AKnownLimitIsNotTriedAgainAtOnce();
    OneSlowdownIsAnsweredOnce();
    AlmostEnoughCostsOnlyAFewFrames();
    SmallLateFramesAreNotTheBitratesFault();
    if (failures == 0)
        std::puts("stream_rate: all tests passed");
    return failures == 0 ? 0 : 1;
}
