// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
// Packs a small piece of the picture without loss, for Msg::Patch. A video codec needs some milliseconds at each end however little
// changed; this needs a fraction of one. The tablet's half is android/app/src/main/cpp/patch_codec.*, the format is in PROTOCOL.md.
// The way it works is that of the QOI image format (qoiformat.org, public domain), with rows that repeat the one above added.
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

namespace pd
{

    struct PixelBlock
    {
        const uint8_t *bgra = nullptr;
        size_t pitch = 0;
        int width = 0, height = 0;
    };

    // Appends to out. false = it takes more than mostBytes (a photo, noise): out is then back to what it was.
    bool PackPatch(const PixelBlock &block, size_t mostBytes, std::vector<uint8_t> &out);

} // namespace pd
