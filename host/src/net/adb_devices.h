// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#pragma once
#include <set>
#include <string>

namespace pd
{

    struct AdbDevices
    {
        std::set<std::string> ready; // serials
        std::set<std::string> unauthorized;
    };

    // What `adb devices` printed, without the devices adb reaches over the network. A tablet with wireless debugging on is listed once
    // for its cable and again for its Wi-Fi, but keeps one list of tunnels for both: a tunnel set up over Wi-Fi replaces the cable's,
    // and "USB" then runs over Wi-Fi.
    AdbDevices CabledDevices(const std::string &adbOutput);

} // namespace pd
