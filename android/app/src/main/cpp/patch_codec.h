// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
// Unpacks the pixels of a Patch message. The PC's half is host/src/encoder/patch_codec.*, whose tests run this one too.
#pragma once
#include <cstddef>
#include <cstdint>

namespace pad
{

    // rgba: width * height * 4 bytes. false = the data is damaged (it never writes outside rgba, whatever comes in).
    bool UnpackPatch(const uint8_t *data, size_t size, int width, int height, uint8_t *rgba);

} // namespace pad
