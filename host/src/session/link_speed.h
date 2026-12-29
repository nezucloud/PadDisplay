// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
// What the link really carries, measured from the acks of our own frames. Numbers only: no socket, no clock.
#pragma once
#include <array>
#include <cstdint>
#include <mutex>

namespace pd
{

    // What the stream sends at the moment, to compare the link with.
    struct StreamLoad
    {
        int kbps = 0;
        int fps = 60;
        uint32_t rttUs = 0; // the way itself, without a queue; 0 = not known yet
    };

    // A frame that was sent while the one before it was still on its way arrives as soon as the link has carried it, so the gap
    // between their acks is the time that frame alone took. A few of those tell within a few frames that the link got slower, where
    // the delay averaged over a second takes seconds.
    class LinkSpeed
    {
    public:
        // Receive thread, for every acknowledged frame, in order.
        // rttUs: the way itself, without a frame on it; 0 = not known yet.
        void OnAck(uint32_t bytes, uint64_t sentUs, uint64_t ackUs, uint32_t rttUs);

        // What a frame alone on the link gets, the middle one of the last few: one frame held up by a neighbour's Wi-Fi must not count.
        // 0 = not known yet.
        int CarriesKbps() const;

        // Session thread. What the link carries, if that is less than the stream sends and frames arrive late because of it; 0 = it
        // keeps up, or there is not enough to tell. One long silence (Wi-Fi looks for other networks, a neighbour sends) is not enough:
        // the frames behind it arrive at full speed.
        int OverloadedKbps(const StreamLoad &load, uint64_t nowUs);

        // Session thread. True once, when the frames sent since the last overload are smaller and take as long as before: something
        // else held them up (a busy PC, a game that loads), and the picture was blurred for nothing.
        bool SizeWasNotTheCause(const StreamLoad &load, uint64_t nowUs);

    private:
        struct Sample
        {
            uint32_t bytes = 0;
            uint64_t sentUs = 0;
            uint64_t gapUs = 0;
            uint64_t latencyUs = 0;
            uint64_t ackUs = 0;
        };

        // The late frames that told of an overload.
        struct Overload
        {
            uint64_t atUs = 0; // 0 = none to check
            uint64_t bytes = 0;
            uint64_t kbps = 0;
        };

        static constexpr size_t kSamples = 3, kSpeeds = 15;
        mutable std::mutex mutex_; // held for a few instructions only
        std::array<uint32_t, kSpeeds> speedsKbps_{};
        size_t speeds_ = 0;
        std::array<Sample, kSamples> samples_{};
        size_t next_ = 0;
        uint64_t lastAckUs_ = 0; // receive thread only

        // session thread only
        Overload overload_;
        uint64_t trustedUntilUs_ = 0;
    };

} // namespace pd
