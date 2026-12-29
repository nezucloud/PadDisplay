// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
// How many frames a game may prepare ahead of the graphics chip: the NVIDIA setting "Low Latency Mode" for all programs.
// A game that keeps the chip full has up to three frames waiting in line, and your input waits behind them: with one frame
// allowed, a full RTX 4050 finished a frame 15-17 ms after the game began it instead of 46-52 ms (measured with a test program
// that kept its own queue). The price is some frames per second, so the user switches it on. DirectX 12 and Vulkan games keep
// their own queue and ignore it. A game reads it when it starts.
#pragma once
#include <string>

namespace pd
{

    enum class GameQueue
    {
        NoNvidia,
        Normal,
        Short
    };

    GameQueue QueryGameQueue(); // no administrator rights needed

    // Both need administrator rights. before: what the driver had, for RestoreGameQueue; empty = the driver's default.
    bool ShortenGameQueue(std::wstring &before, std::wstring &message);
    bool RestoreGameQueue(const std::wstring &before, std::wstring &message);

} // namespace pd
