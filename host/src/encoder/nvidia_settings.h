// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
// The NVIDIA driver's own settings, as the NVIDIA app and Control Panel change them. Reading them needs no administrator rights,
// saving does.
#pragma once
#include <windows.h>

#include <nvapi.h>
#include <NvApiDriverSettings.h>

#include <string>

namespace pd
{

    // A session with the settings loaded. ok = false without an NVIDIA driver.
    struct NvidiaSettings
    {
        NvDRSSessionHandle h = nullptr;
        bool ok = false;
        NvidiaSettings();
        ~NvidiaSettings();
        NvidiaSettings(const NvidiaSettings &) = delete;
        NvidiaSettings &operator=(const NvidiaSettings &) = delete;
    };

    NvAPI_Status WriteNvidiaSetting(const NvidiaSettings &session, NvDRSProfileHandle profile, NvU32 id, NvU32 value);
    std::wstring NvidiaStatusText(NvAPI_Status status);

} // namespace pd
