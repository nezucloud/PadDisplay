// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "aes_gcm.h"

#include <cstring>

namespace pd
{
    namespace
    {

        // The number is all that changes, so it is the nonce. Each direction has its own key.
        struct Nonce
        {
            uint8_t bytes[12] = {};
            explicit Nonce(uint64_t number) { memcpy(bytes + 4, &number, sizeof(number)); }
        };

        BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO ModeInfo(Nonce &nonce, uint8_t *tag)
        {
            BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO info;
            BCRYPT_INIT_AUTH_MODE_INFO(info);
            info.pbNonce = nonce.bytes;
            info.cbNonce = sizeof(nonce.bytes);
            info.pbTag = tag;
            info.cbTag = DatagramCipher::kTagBytes;
            return info;
        }

    } // namespace

    bool MakeRandomKey(AesKey &key)
    {
        return BCryptGenRandom(nullptr, key.data(), ULONG(key.size()), BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0;
    }

    DatagramCipher::DatagramCipher(const AesKey &key)
    {
        if (BCryptOpenAlgorithmProvider(&algorithm_, BCRYPT_AES_ALGORITHM, nullptr, 0) != 0)
            return;
        wchar_t gcm[] = BCRYPT_CHAIN_MODE_GCM;
        if (BCryptSetProperty(algorithm_, BCRYPT_CHAINING_MODE, reinterpret_cast<PUCHAR>(gcm), sizeof(gcm), 0) != 0 ||
            BCryptGenerateSymmetricKey(algorithm_, &key_, nullptr, 0, const_cast<PUCHAR>(key.data()), ULONG(key.size()), 0) != 0)
            key_ = nullptr;
    }

    DatagramCipher::~DatagramCipher()
    {
        if (key_)
            BCryptDestroyKey(key_);
        if (algorithm_)
            BCryptCloseAlgorithmProvider(algorithm_, 0);
    }

    bool DatagramCipher::Seal(uint64_t number, const uint8_t *plain, size_t len, uint8_t *out)
    {
        Nonce nonce(number);
        BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO info = ModeInfo(nonce, out + len);
        ULONG done = 0;
        return key_ && BCryptEncrypt(key_, const_cast<PUCHAR>(plain), ULONG(len), &info, nullptr, 0, out, ULONG(len), &done, 0) == 0;
    }

    bool DatagramCipher::Open(uint64_t number, const uint8_t *sealed, size_t len, uint8_t *plain)
    {
        if (!key_ || len < kTagBytes)
            return false;
        const size_t bytes = len - kTagBytes;
        Nonce nonce(number);
        BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO info = ModeInfo(nonce, const_cast<uint8_t *>(sealed) + bytes);
        ULONG done = 0;
        return BCryptDecrypt(key_, const_cast<PUCHAR>(sealed), ULONG(bytes), &info, nullptr, 0, plain, ULONG(bytes), &done, 0) == 0;
    }

} // namespace pd
