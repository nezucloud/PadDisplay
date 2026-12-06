// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "sha256.h"

#include <bcrypt.h>
#include <vector>

namespace pd
{

    bool Sha256Hex(const std::wstring &path, std::string &hex)
    {
        HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (f == INVALID_HANDLE_VALUE)
            return false;
        const bool ok = Sha256Hex(f, hex);
        CloseHandle(f);
        return ok;
    }

    bool Sha256Hex(HANDLE file, std::string &hex)
    {
        LARGE_INTEGER start{};
        if (!SetFilePointerEx(file, start, nullptr, FILE_BEGIN))
            return false;
        BCRYPT_ALG_HANDLE alg = nullptr;
        BCRYPT_HASH_HANDLE h = nullptr;
        bool ok = BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) == 0 && BCryptCreateHash(alg, &h, nullptr, 0, nullptr, 0, 0) == 0;
        std::vector<BYTE> buf(1 << 20);
        DWORD got = 0;
        while (ok && ::ReadFile(file, buf.data(), DWORD(buf.size()), &got, nullptr) && got > 0)
            ok = BCryptHashData(h, buf.data(), got, 0) == 0;
        BYTE digest[32] = {};
        ok = ok && BCryptFinishHash(h, digest, sizeof(digest), 0) == 0;
        if (h)
            BCryptDestroyHash(h);
        if (alg)
            BCryptCloseAlgorithmProvider(alg, 0);
        if (!ok)
            return false;
        static const char kDigits[] = "0123456789abcdef";
        hex.clear();
        for (BYTE b : digest)
        {
            hex += kDigits[b >> 4];
            hex += kDigits[b & 15];
        }
        return true;
    }

} // namespace pd
