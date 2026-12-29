// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
// The desktop's BGRA image to the NV12 (BT.709, limited range) that hardware encoders read, on the GPU's video processor.
#pragma once
#include <d3d11.h>
#include <wrl/client.h>

#include <vector>

namespace pd
{

    struct Nv12Request
    {
        int width = 0, height = 0, fps = 60;
        int surfaceWidth = 0, surfaceHeight = 0; // the NV12 textures: at least the picture, larger where an encoder wants whole blocks
        int surfaces = 1;                        // more than one when the encoder may still read the previous picture
        UINT bindFlags = D3D11_BIND_RENDER_TARGET;
    };

    class Nv12Converter
    {
    public:
        // false = failed says which step.
        bool Init(ID3D11Device *device, const Nv12Request &request, const char *&failed);

        ID3D11Texture2D *Source() const { return bgra_.Get(); }
        // Converts Source() into the next surface; null when the driver refused.
        ID3D11Texture2D *Convert();
        const std::vector<Microsoft::WRL::ComPtr<ID3D11Texture2D>> &Surfaces() const { return nv12_; }

    private:
        bool CreateProcessor(const Nv12Request &request);
        bool CreateSource(ID3D11Device *device, const Nv12Request &request);
        bool CreateSurface(ID3D11Device *device, const Nv12Request &request);

        Microsoft::WRL::ComPtr<ID3D11VideoDevice> videoDevice_;
        Microsoft::WRL::ComPtr<ID3D11VideoContext> videoContext_;
        Microsoft::WRL::ComPtr<ID3D11VideoProcessorEnumerator> enumerator_;
        Microsoft::WRL::ComPtr<ID3D11VideoProcessor> processor_;
        Microsoft::WRL::ComPtr<ID3D11Texture2D> bgra_;
        Microsoft::WRL::ComPtr<ID3D11VideoProcessorInputView> input_;
        std::vector<Microsoft::WRL::ComPtr<ID3D11Texture2D>> nv12_;
        std::vector<Microsoft::WRL::ComPtr<ID3D11VideoProcessorOutputView>> outputs_;
        size_t current_ = 0;
    };

} // namespace pd
