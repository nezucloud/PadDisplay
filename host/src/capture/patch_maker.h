// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#pragma once
#include "scroll_finder.h"

#include <d3d11.h>
#include <wrl/client.h>
#include <cstdint>
#include <vector>

namespace pd
{

    using Microsoft::WRL::ComPtr;

    // Turns areas of the picture into Msg::Patch payloads. Session thread only.
    class PatchMaker
    {
    public:
        // Copies the areas out of the picture on the GPU, all at once: waiting for the GPU is what takes the time here (well under a
        // millisecond), not the copying.
        bool Read(ID3D11Texture2D *picture, const std::vector<RECT> &areas);
        // The payload for one of these areas. false = it does not pack into mostBytes.
        bool Pack(const RECT &area, uint64_t ptsUs, size_t mostBytes, std::vector<uint8_t> &payload) const;
        PictureRows Rows() const { return {static_cast<const uint8_t *>(mapped_.pData), mapped_.RowPitch}; } // only the areas are filled in
        void Done();                                                                                         // after the last use of the pixels

    private:
        ComPtr<ID3D11Device> device_;
        ComPtr<ID3D11DeviceContext> ctx_;
        ComPtr<ID3D11Texture2D> readable_;
        UINT width_ = 0, height_ = 0;
        D3D11_MAPPED_SUBRESOURCE mapped_{};
    };

} // namespace pd
