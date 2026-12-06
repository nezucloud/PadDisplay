// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "windowsbuild.h"

#include <windows.h>

namespace pd
{

    unsigned long WindowsBuild()
    {
        using RtlGetVersionFn = LONG(WINAPI *)(OSVERSIONINFOW *);
        auto fn = reinterpret_cast<RtlGetVersionFn>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion"));
        OSVERSIONINFOW v{sizeof(v)};
        return fn && fn(&v) == 0 ? v.dwBuildNumber : 0;
    }

} // namespace pd
