// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#pragma once
#include "stopevent.h"

#include <memory>

namespace pd
{

    // While it exists, Windows is asked to keep the PC's Wi-Fi on the stream: no looking around for other networks, which leaves the
    // channel for up to some hundred milliseconds, and the driver's media streaming mode. Windows takes both back when this ends,
    // even if the program crashes. Some drivers ignore it. It costs nothing on a PC without Wi-Fi.
    class QuietWifi
    {
    public:
        QuietWifi();
        ~QuietWifi() { ended_->Request(); }
        QuietWifi(const QuietWifi &) = delete;
        QuietWifi &operator=(const QuietWifi &) = delete;

    private:
        std::shared_ptr<StopEvent> ended_; // shared with the worker, which may outlive this object
    };

} // namespace pd
