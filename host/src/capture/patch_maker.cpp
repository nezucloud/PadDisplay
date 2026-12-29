// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "patch_maker.h"
#include "encoder/patch_codec.h"
#include "protocol.h"

namespace pd
{

    bool PatchMaker::Read(ID3D11Texture2D *picture, const std::vector<RECT> &areas)
    {
        D3D11_TEXTURE2D_DESC desc{};
        picture->GetDesc(&desc);
        ComPtr<ID3D11Device> device;
        picture->GetDevice(&device);
        if (device != device_ || desc.Width != width_ || desc.Height != height_)
        {
            desc.Usage = D3D11_USAGE_STAGING;
            desc.BindFlags = desc.MiscFlags = 0;
            desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
            readable_.Reset();
            if (FAILED(device->CreateTexture2D(&desc, nullptr, &readable_)))
                return false;
            device_ = device;
            device_->GetImmediateContext(&ctx_);
            width_ = desc.Width;
            height_ = desc.Height;
        }
        if (!readable_)
            return false;
        for (const RECT &r : areas)
        {
            const D3D11_BOX box{UINT(r.left), UINT(r.top), 0, UINT(r.right), UINT(r.bottom), 1};
            ctx_->CopySubresourceRegion(readable_.Get(), 0, box.left, box.top, 0, picture, 0, &box);
        }
        return SUCCEEDED(ctx_->Map(readable_.Get(), 0, D3D11_MAP_READ, 0, &mapped_));
    }

    bool PatchMaker::Pack(const RECT &area, uint64_t ptsUs, size_t mostBytes, std::vector<uint8_t> &payload) const
    {
        const int width = area.right - area.left, height = area.bottom - area.top;
        payload.resize(kPatchHeaderSize);
        wr64(payload.data(), ptsUs);
        wr16(payload.data() + 8, uint16_t(area.left));
        wr16(payload.data() + 10, uint16_t(area.top));
        wr16(payload.data() + 12, uint16_t(width));
        wr16(payload.data() + 14, uint16_t(height));
        const uint8_t *pixels = static_cast<const uint8_t *>(mapped_.pData) + size_t(area.top) * mapped_.RowPitch + size_t(area.left) * 4;
        return PackPatch({pixels, mapped_.RowPitch, width, height}, mostBytes, payload);
    }

    void PatchMaker::Done() { ctx_->Unmap(readable_.Get(), 0); }

} // namespace pd
