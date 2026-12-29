// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "adb_devices.h"

#include <sstream>

namespace pd
{
    namespace
    {

        // Found by itself: "adb-XXXX (2)._adb-tls-connect._tcp". Added with `adb connect`: "192.168.1.6:5555".
        bool IsOnNetwork(const std::string &serial)
        {
            return serial.find("._tcp") != std::string::npos || serial.find(':') != std::string::npos;
        }

    } // namespace

    AdbDevices CabledDevices(const std::string &adbOutput)
    {
        AdbDevices devices;
        std::istringstream lines(adbOutput);
        std::string line;
        while (std::getline(lines, line))
        {
            const auto tab = line.find('\t');
            if (tab == std::string::npos)
                continue;
            const std::string serial = line.substr(0, tab);
            std::string state = line.substr(tab + 1);
            while (!state.empty() && (state.back() == '\r' || state.back() == ' '))
                state.pop_back();
            // The serial comes from the device, and goes on a command line in quotes.
            if (IsOnNetwork(serial) || serial.find('"') != std::string::npos)
                continue;
            if (state == "device")
                devices.ready.insert(serial);
            else if (state == "unauthorized")
                devices.unauthorized.insert(serial);
        }
        return devices;
    }

} // namespace pd
