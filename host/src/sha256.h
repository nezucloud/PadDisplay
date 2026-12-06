// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
// SHA-256 of a file as lower-case hex: how a shipped or downloaded file is told from a replaced one before it is trusted or run.
#pragma once
#include <windows.h>
#include <string>

namespace pd
{

    bool Sha256Hex(const std::wstring &path, std::string &hex);
    // A file that is already open, read from its start. The caller keeps the handle, so a file opened without FILE_SHARE_WRITE
    // stays exactly what was checked until it is used.
    bool Sha256Hex(HANDLE file, std::string &hex);

} // namespace pd
