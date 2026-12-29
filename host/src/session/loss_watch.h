// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
// Whether the link loses packets often enough that video over TCP suffers. Numbers only: no socket, no clock.
#pragma once
#include "net/net.h"

#include <array>

namespace pd
{

    // Session thread only.
    class LossWatch
    {
    public:
        // Once a second, with what TCP counted since the connection was made. true = lossy over the last ten seconds. A single bad
        // moment is not: Wi-Fi has those everywhere.
        bool OnSecond(const ResentData &total);

    private:
        std::array<ResentData, 10> seconds_{};
        size_t next_ = 0;
        ResentData before_;
    };

} // namespace pd
