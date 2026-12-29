// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "intel_runtime.h"

#include <winternl.h>
#include <d3dkmthk.h>
#include <string>

namespace pd
{
    namespace
    {

        // The folder this adapter's driver runs from, in the driver store. Only administrators can write there, unlike the search
        // path, and with two Intel adapters it is the right one of the two.
        std::wstring DriverFolder(LUID adapter)
        {
            D3DKMT_OPENADAPTERFROMLUID open{adapter, 0};
            if (D3DKMTOpenAdapterFromLuid(&open) != 0)
                return {};
            D3DKMT_UMDFILENAMEINFO driver{};
            driver.Version = KMTUMDVERSION_DX11;
            D3DKMT_QUERYADAPTERINFO query{};
            query.hAdapter = open.hAdapter;
            query.Type = KMTQAITYPE_UMDRIVERNAME;
            query.pPrivateDriverData = &driver;
            query.PrivateDriverDataSize = sizeof(driver);
            const bool found = D3DKMTQueryAdapterInfo(&query) == 0;
            const D3DKMT_CLOSEADAPTER close{open.hAdapter};
            D3DKMTCloseAdapter(&close);
            const std::wstring path = found ? driver.UmdFileName : L"";
            const size_t slash = path.find_last_of(L'\\');
            return slash == std::wstring::npos ? std::wstring() : path.substr(0, slash);
        }

        template <typename Function>
        bool Find(HMODULE library, const char *name, Function &function)
        {
            function = reinterpret_cast<Function>(GetProcAddress(library, name));
            return function != nullptr;
        }

    } // namespace

    bool IntelRuntime::Load(LUID adapter)
    {
        const std::wstring folder = DriverFolder(adapter);
        if (folder.empty())
            return false;
        const HMODULE library = LoadLibraryExW((folder + L"\\libmfx64-gen.dll").c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
        return library && Find(library, "MFXInitialize", initialize) && Find(library, "MFXClose", close) &&
               Find(library, "MFXVideoCORE_SetHandle", setHandle) && Find(library, "MFXVideoCORE_SetFrameAllocator", setFrameAllocator) &&
               Find(library, "MFXVideoCORE_SyncOperation", syncOperation) && Find(library, "MFXVideoENCODE_Query", query) &&
               Find(library, "MFXVideoENCODE_Init", init) && Find(library, "MFXVideoENCODE_Reset", reset) &&
               Find(library, "MFXVideoENCODE_Close", closeEncoder) && Find(library, "MFXVideoENCODE_GetVideoParam", getVideoParam) &&
               Find(library, "MFXVideoENCODE_EncodeFrameAsync", encodeFrameAsync);
    }

} // namespace pd
