// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "nv12_converter.h"

namespace pd
{

    bool Nv12Converter::Init(ID3D11Device *device, const Nv12Request &request, const char *&failed)
    {
        Microsoft::WRL::ComPtr<ID3D11DeviceContext> context;
        device->GetImmediateContext(&context);
        failed = "no D3D11 video device";
        if (FAILED(device->QueryInterface(IID_PPV_ARGS(&videoDevice_))) || FAILED(context.As(&videoContext_)))
            return false;
        failed = "video processor";
        if (!CreateProcessor(request))
            return false;
        failed = "BGRA texture";
        if (!CreateSource(device, request))
            return false;
        failed = "NV12 texture";
        for (int i = 0; i < request.surfaces; ++i)
            if (!CreateSurface(device, request))
                return false;
        return true;
    }

    ID3D11Texture2D *Nv12Converter::Convert()
    {
        current_ = (current_ + 1) % nv12_.size();
        D3D11_VIDEO_PROCESSOR_STREAM stream{};
        stream.Enable = TRUE;
        stream.pInputSurface = input_.Get();
        if (FAILED(videoContext_->VideoProcessorBlt(processor_.Get(), outputs_[current_].Get(), 0, 1, &stream)))
            return nullptr;
        return nv12_[current_].Get();
    }

    bool Nv12Converter::CreateProcessor(const Nv12Request &request)
    {
        D3D11_VIDEO_PROCESSOR_CONTENT_DESC content{};
        content.InputFrameFormat = D3D11_VIDEO_FRAME_FORMAT_PROGRESSIVE;
        content.InputFrameRate = content.OutputFrameRate = {UINT(request.fps), 1};
        content.InputWidth = content.OutputWidth = UINT(request.width);
        content.InputHeight = content.OutputHeight = UINT(request.height);
        content.Usage = D3D11_VIDEO_USAGE_OPTIMAL_SPEED;
        if (FAILED(videoDevice_->CreateVideoProcessorEnumerator(&content, &enumerator_)) ||
            FAILED(videoDevice_->CreateVideoProcessor(enumerator_.Get(), 0, &processor_)))
            return false;
        D3D11_VIDEO_PROCESSOR_COLOR_SPACE in{}, out{};
        in.Nominal_Range = D3D11_VIDEO_PROCESSOR_NOMINAL_RANGE_0_255;
        out.YCbCr_Matrix = 1; // BT.709
        out.Nominal_Range = D3D11_VIDEO_PROCESSOR_NOMINAL_RANGE_16_235;
        videoContext_->VideoProcessorSetStreamColorSpace(processor_.Get(), 0, &in);
        videoContext_->VideoProcessorSetOutputColorSpace(processor_.Get(), &out);
        videoContext_->VideoProcessorSetStreamAutoProcessingMode(processor_.Get(), 0, FALSE);
        // Pixel for pixel, also into a larger surface: without the rectangles it would be stretched to fill it.
        const RECT picture{0, 0, request.width, request.height};
        videoContext_->VideoProcessorSetOutputTargetRect(processor_.Get(), TRUE, &picture);
        videoContext_->VideoProcessorSetStreamDestRect(processor_.Get(), 0, TRUE, &picture);
        return true;
    }

    bool Nv12Converter::CreateSource(ID3D11Device *device, const Nv12Request &request)
    {
        const D3D11_TEXTURE2D_DESC desc{UINT(request.width), UINT(request.height), 1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, {1, 0}, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE, 0, 0};
        D3D11_VIDEO_PROCESSOR_INPUT_VIEW_DESC view{};
        view.ViewDimension = D3D11_VPIV_DIMENSION_TEXTURE2D;
        return SUCCEEDED(device->CreateTexture2D(&desc, nullptr, &bgra_)) &&
               SUCCEEDED(videoDevice_->CreateVideoProcessorInputView(bgra_.Get(), enumerator_.Get(), &view, &input_));
    }

    bool Nv12Converter::CreateSurface(ID3D11Device *device, const Nv12Request &request)
    {
        const D3D11_TEXTURE2D_DESC desc{UINT(request.surfaceWidth), UINT(request.surfaceHeight), 1, 1, DXGI_FORMAT_NV12, {1, 0}, D3D11_USAGE_DEFAULT, request.bindFlags, 0, 0};
        D3D11_VIDEO_PROCESSOR_OUTPUT_VIEW_DESC view{};
        view.ViewDimension = D3D11_VPOV_DIMENSION_TEXTURE2D;
        Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
        Microsoft::WRL::ComPtr<ID3D11VideoProcessorOutputView> output;
        if (FAILED(device->CreateTexture2D(&desc, nullptr, &texture)) ||
            FAILED(videoDevice_->CreateVideoProcessorOutputView(texture.Get(), enumerator_.Get(), &view, &output)))
            return false;
        nv12_.push_back(texture);
        outputs_.push_back(output);
        return true;
    }

} // namespace pd
