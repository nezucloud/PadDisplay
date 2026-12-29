// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "game_queue.h"
#include "nvidia_settings.h"

#include <cwchar>
#include <optional>

namespace pd
{
    namespace
    {

        constexpr NvU32 kOneFrame = 1;

        // The value someone chose for all programs; nothing when the driver decides.
        std::optional<NvU32> ChosenQueue(const NvidiaSettings &session, NvDRSProfileHandle global)
        {
            NVDRS_SETTING setting{};
            setting.version = NVDRS_SETTING_VER;
            if (NvAPI_DRS_GetSetting(session.h, global, PRERENDERLIMIT_ID, &setting) != NVAPI_OK || setting.isCurrentPredefined)
                return std::nullopt;
            return setting.u32CurrentValue;
        }

        bool Report(NvAPI_Status status, const wchar_t *done, std::wstring &message)
        {
            message = status == NVAPI_OK ? done : L"NVIDIA settings not saved: " + NvidiaStatusText(status);
            return status == NVAPI_OK;
        }

    } // namespace

    GameQueue QueryGameQueue()
    {
        const NvidiaSettings session;
        NvDRSProfileHandle global = nullptr;
        if (!session.ok || NvAPI_DRS_GetCurrentGlobalProfile(session.h, &global) != NVAPI_OK)
            return GameQueue::NoNvidia;
        return ChosenQueue(session, global) == kOneFrame ? GameQueue::Short : GameQueue::Normal;
    }

    bool ShortenGameQueue(std::wstring &before, std::wstring &message)
    {
        const NvidiaSettings session;
        NvDRSProfileHandle global = nullptr;
        NvAPI_Status status = session.ok ? NvAPI_DRS_GetCurrentGlobalProfile(session.h, &global) : NVAPI_NVIDIA_DEVICE_NOT_FOUND;
        if (status == NVAPI_OK)
        {
            const std::optional<NvU32> chosen = ChosenQueue(session, global);
            before = chosen ? std::to_wstring(*chosen) : L"";
            status = WriteNvidiaSetting(session, global, PRERENDERLIMIT_ID, kOneFrame);
        }
        if (status == NVAPI_OK)
            status = NvAPI_DRS_SaveSettings(session.h);
        return Report(status, L"games queue one frame", message);
    }

    bool RestoreGameQueue(const std::wstring &before, std::wstring &message)
    {
        const NvidiaSettings session;
        NvDRSProfileHandle global = nullptr;
        NvAPI_Status status = session.ok ? NvAPI_DRS_GetCurrentGlobalProfile(session.h, &global) : NVAPI_NVIDIA_DEVICE_NOT_FOUND;
        if (status == NVAPI_OK)
            status = before.empty() ? NvAPI_DRS_RestoreProfileDefaultSetting(session.h, global, PRERENDERLIMIT_ID)
                                    : WriteNvidiaSetting(session, global, PRERENDERLIMIT_ID, NvU32(std::wcstoul(before.c_str(), nullptr, 10)));
        if (status == NVAPI_OK)
            status = NvAPI_DRS_SaveSettings(session.h);
        return Report(status, L"games queue as before", message);
    }

} // namespace pd
