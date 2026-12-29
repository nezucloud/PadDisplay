// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "nvidia_settings.h"
#include "text.h"

namespace pd
{

    NvidiaSettings::NvidiaSettings()
    {
        if (NvAPI_Initialize() != NVAPI_OK)
            return;
        ok = NvAPI_DRS_CreateSession(&h) == NVAPI_OK && NvAPI_DRS_LoadSettings(h) == NVAPI_OK;
    }

    NvidiaSettings::~NvidiaSettings()
    {
        if (h)
            NvAPI_DRS_DestroySession(h);
    }

    NvAPI_Status WriteNvidiaSetting(const NvidiaSettings &session, NvDRSProfileHandle profile, NvU32 id, NvU32 value)
    {
        NVDRS_SETTING setting{};
        setting.version = NVDRS_SETTING_VER;
        setting.settingId = id;
        setting.settingType = NVDRS_DWORD_TYPE;
        setting.u32CurrentValue = value;
        return NvAPI_DRS_SetSetting(session.h, profile, &setting);
    }

    std::wstring NvidiaStatusText(NvAPI_Status status)
    {
        NvAPI_ShortString text{};
        NvAPI_GetErrorMessage(status, text);
        return Widen(text) + L" (" + std::to_wstring(int(status)) + L")";
    }

} // namespace pd
