// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
// Intel's video library (oneVPL), as the graphics driver of an 11th generation Core or newer brings it. Nothing is shipped.
#pragma once
#include <windows.h>

#include <vpl/mfx.h>

namespace pd
{

    // The library's functions. It stays loaded for the life of the process: it belongs to the driver, like the D3D11 one.
    struct IntelRuntime
    {
        decltype(&MFXInitialize) initialize = nullptr;
        decltype(&MFXClose) close = nullptr;
        decltype(&MFXVideoCORE_SetHandle) setHandle = nullptr;
        decltype(&MFXVideoCORE_SetFrameAllocator) setFrameAllocator = nullptr;
        decltype(&MFXVideoCORE_SyncOperation) syncOperation = nullptr;
        decltype(&MFXVideoENCODE_Query) query = nullptr;
        decltype(&MFXVideoENCODE_Init) init = nullptr;
        decltype(&MFXVideoENCODE_Reset) reset = nullptr;
        decltype(&MFXVideoENCODE_Close) closeEncoder = nullptr;
        decltype(&MFXVideoENCODE_GetVideoParam) getVideoParam = nullptr;
        decltype(&MFXVideoENCODE_EncodeFrameAsync) encodeFrameAsync = nullptr;

        // false = this adapter's driver has no such library (an older chip).
        bool Load(LUID adapter);
    };

} // namespace pd
