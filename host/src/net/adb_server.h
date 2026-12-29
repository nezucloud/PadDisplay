// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#pragma once
#include <windows.h>

namespace pd
{

    // Over USB every picture passes through adb's own server process, which runs like any background program. When a game fills the
    // processor it waits its turn there, and the picture with it.
    class AdbServer
    {
    public:
        AdbServer() = default;
        ~AdbServer() { Forget(); }
        AdbServer(const AdbServer &) = delete;
        AdbServer &operator=(const AdbServer &) = delete;

        // Gives the running server priority over a game. Costs next to nothing while it is still the same process.
        void Hurry();

    private:
        void Forget();
        HANDLE process_ = nullptr;
    };

} // namespace pd
