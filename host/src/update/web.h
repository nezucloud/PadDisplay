// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
// Blocking HTTPS GET with WinHTTP, for the update check: Windows' proxy settings, redirects followed (GitHub sends release
// downloads to another host) but never from https to http. Plain http only to this PC itself, for tests.
// It waits on the network for seconds: call it from a worker thread, never from the tray's UI thread or a hot thread.
#pragma once
#include <windows.h>
#include <cstdint>
#include <string>

namespace pd
{

    // The body of a 200 answer from GitHub's API, at most maxBytes. false = error says why.
    bool FetchApiText(const std::wstring &url, uint64_t maxBytes, std::string &body, std::wstring &error);

    // The body of a 200 answer written to file (open for writing), at most maxBytes. false = error says why; the file then
    // holds a part of it.
    bool DownloadToFile(const std::wstring &url, uint64_t maxBytes, HANDLE file, std::wstring &error);

} // namespace pd
