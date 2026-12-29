// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "link_speed.h"

#include <algorithm>

namespace pd
{
    namespace
    {

        constexpr uint64_t kStaleUs = 1000000;
        constexpr uint64_t kSlowPairUs = 150000;   // two frames that took this long together are enough: a third would only cost time
        constexpr uint32_t kBytesThatTell = 10000; // a small frame's time is the way itself, whatever the link carries
        constexpr uint64_t kShortestUs = 200;
        constexpr uint64_t kTrustUs = 1000000; // the same trouble must not blur the picture again at once

        // One and a half frames: more than waiting for the one before it.
        uint64_t LateUs(const StreamLoad &load) { return load.rttUs + 1500000 / uint64_t(load.fps); }

    } // namespace

    void LinkSpeed::OnAck(uint32_t bytes, uint64_t sentUs, uint64_t ackUs, uint32_t rttUs)
    {
        const uint64_t previousAckUs = lastAckUs_, latencyUs = ackUs - sentUs;
        lastAckUs_ = ackUs;
        std::lock_guard lock(mutex_);
        if (bytes >= kBytesThatTell && rttUs != 0)
        {
            const uint64_t onLinkUs = latencyUs > rttUs ? std::max(latencyUs - rttUs, kShortestUs) : kShortestUs;
            speedsKbps_[speeds_++ % kSpeeds] = uint32_t(uint64_t(bytes) * 8000 / onLinkUs);
        }
        if (previousAckUs == 0 || sentUs >= previousAckUs)
            return; // the link was idle in between: the gap says when we sent, not how fast it is
        samples_[next_] = {bytes, sentUs, std::max<uint64_t>(ackUs - previousAckUs, 1), latencyUs, ackUs};
        next_ = (next_ + 1) % kSamples;
    }

    int LinkSpeed::CarriesKbps() const
    {
        std::array<uint32_t, kSpeeds> sorted;
        {
            std::lock_guard lock(mutex_);
            if (speeds_ < kSpeeds)
                return 0;
            sorted = speedsKbps_;
        }
        std::nth_element(sorted.begin(), sorted.begin() + kSpeeds / 2, sorted.end());
        return int(std::min<uint32_t>(sorted[kSpeeds / 2], INT32_MAX));
    }

    int LinkSpeed::OverloadedKbps(const StreamLoad &load, uint64_t nowUs)
    {
        if (nowUs < trustedUntilUs_)
            return 0;
        const uint64_t lateUs = LateUs(load);
        const uint64_t fullFrameBytes = uint64_t(load.kbps) * 125 / uint64_t(load.fps);
        size_t used = 0;
        uint64_t fastestKbps = 0, spentUs = 0, bytes = 0;
        std::lock_guard lock(mutex_);
        for (const Sample &s : samples_)
        {
            // Small frames are late for other reasons, and smaller ones would be just as late.
            const bool tells = s.ackUs != 0 && nowUs - s.ackUs < kStaleUs && s.bytes >= fullFrameBytes / 4;
            if (!tells)
                continue;
            if (s.latencyUs < lateUs)
                return 0;
            ++used;
            spentUs += s.gapUs;
            bytes += s.bytes;
            fastestKbps = std::max(fastestKbps, uint64_t(s.bytes) * 8000 / s.gapUs);
        }
        const bool enough = used == kSamples || (used == kSamples - 1 && spentUs >= kSlowPairUs);
        if (!enough || fastestKbps >= uint64_t(load.kbps))
            return 0;
        speeds_ = 0; // measured before the link got slower
        overload_ = {nowUs, bytes / used, bytes * 8000 / spentUs};
        return int(std::max<uint64_t>(fastestKbps, 1));
    }

    bool LinkSpeed::SizeWasNotTheCause(const StreamLoad &load, uint64_t nowUs)
    {
        if (overload_.atUs == 0)
            return false;
        if (nowUs - overload_.atUs > kStaleUs)
        {
            overload_ = {};
            return false;
        }
        uint64_t bytes = 0, spentUs = 0;
        {
            std::lock_guard lock(mutex_);
            for (const Sample &s : samples_)
            {
                if (s.sentUs < overload_.atUs || s.latencyUs < LateUs(load))
                    return false; // not enough frames of the new size yet, or they are on time: the cut helped
                bytes += s.bytes;
                spentUs += s.gapUs;
            }
        }
        // A slow link carries the same per second whatever the size of the frames. Something else takes the same time for each of them,
        // so what gets through shrinks with the size. Closer to the second than to the first, as measured times wobble.
        const uint64_t sizePercent = bytes * 100 / kSamples / overload_.bytes, carriedPercent = bytes * 8000 / spentUs * 100 / std::max<uint64_t>(overload_.kbps, 1);
        if (sizePercent > 80 || carriedPercent > (100 + 3 * sizePercent) / 4)
            return false;
        overload_ = {};
        trustedUntilUs_ = nowUs + kTrustUs;
        return true;
    }

} // namespace pd
