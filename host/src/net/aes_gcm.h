// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#pragma once
#include <windows.h>
#include <bcrypt.h>

#include <array>
#include <cstddef>
#include <cstdint>

namespace pd
{

    using AesKey = std::array<uint8_t, 16>;
    bool MakeRandomKey(AesKey &key);

    // AES-128-GCM for one direction of the video's datagrams. A number must never be sealed twice with the same key: the caller counts.
    class DatagramCipher
    {
    public:
        static constexpr size_t kTagBytes = 16;

        explicit DatagramCipher(const AesKey &key);
        ~DatagramCipher();
        DatagramCipher(const DatagramCipher &) = delete;
        DatagramCipher &operator=(const DatagramCipher &) = delete;

        bool Works() const { return key_ != nullptr; }
        // out: len bytes and the tag behind them. Not for two threads at once.
        bool Seal(uint64_t number, const uint8_t *plain, size_t len, uint8_t *out);
        // len: with the tag. false = not from who has the key, or damaged.
        bool Open(uint64_t number, const uint8_t *sealed, size_t len, uint8_t *plain);

    private:
        BCRYPT_ALG_HANDLE algorithm_ = nullptr;
        BCRYPT_KEY_HANDLE key_ = nullptr;
    };

} // namespace pd
