// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
// AMD's encoder called directly (AMF), in its ultra low latency mode, which Media Foundation cannot ask for.
// NOT TESTED: no AMD graphics were at hand. It is used only with encoder=amd in settings.ini, and Media Foundation takes over when it
// does not start.
#include "encoder.h"
#include "log.h"

#include <AMF/components/VideoEncoderHEVC.h>
#include <AMF/components/VideoEncoderVCE.h>
#include <AMF/core/Factory.h>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

namespace pd
{
    namespace
    {

        constexpr amf_int64 kGiveUpAfterMs = 1000;
        constexpr amf_int64 kSharpEnoughQp = 14; // see encoder_nvenc.cpp

        // The two codecs' names for the same settings.
        struct Names
        {
            const wchar_t *component, *usage, *preset, *lowLatency, *rateControl, *target, *peak, *buffer, *frameRate, *hrd, *filler, *timeout,
                *colour, *forceType, *outputType;
            amf_int64 ultraLow, low, fastest, constantRate, idr, idrOut;
        };

        const Names kHevc{AMFVideoEncoder_HEVC, AMF_VIDEO_ENCODER_HEVC_USAGE, AMF_VIDEO_ENCODER_HEVC_QUALITY_PRESET, AMF_VIDEO_ENCODER_HEVC_LOWLATENCY_MODE,
                          AMF_VIDEO_ENCODER_HEVC_RATE_CONTROL_METHOD, AMF_VIDEO_ENCODER_HEVC_TARGET_BITRATE, AMF_VIDEO_ENCODER_HEVC_PEAK_BITRATE,
                          AMF_VIDEO_ENCODER_HEVC_VBV_BUFFER_SIZE, AMF_VIDEO_ENCODER_HEVC_FRAMERATE, AMF_VIDEO_ENCODER_HEVC_ENFORCE_HRD,
                          AMF_VIDEO_ENCODER_HEVC_FILLER_DATA_ENABLE, AMF_VIDEO_ENCODER_HEVC_QUERY_TIMEOUT, AMF_VIDEO_ENCODER_HEVC_OUTPUT_COLOR_PROFILE,
                          AMF_VIDEO_ENCODER_HEVC_FORCE_PICTURE_TYPE, AMF_VIDEO_ENCODER_HEVC_OUTPUT_DATA_TYPE, AMF_VIDEO_ENCODER_HEVC_USAGE_ULTRA_LOW_LATENCY,
                          AMF_VIDEO_ENCODER_HEVC_USAGE_LOW_LATENCY, AMF_VIDEO_ENCODER_HEVC_QUALITY_PRESET_SPEED, AMF_VIDEO_ENCODER_HEVC_RATE_CONTROL_METHOD_CBR,
                          AMF_VIDEO_ENCODER_HEVC_PICTURE_TYPE_IDR, AMF_VIDEO_ENCODER_HEVC_OUTPUT_DATA_TYPE_IDR};

        const Names kH264{AMFVideoEncoderVCE_AVC, AMF_VIDEO_ENCODER_USAGE, AMF_VIDEO_ENCODER_QUALITY_PRESET, AMF_VIDEO_ENCODER_LOWLATENCY_MODE,
                          AMF_VIDEO_ENCODER_RATE_CONTROL_METHOD, AMF_VIDEO_ENCODER_TARGET_BITRATE, AMF_VIDEO_ENCODER_PEAK_BITRATE,
                          AMF_VIDEO_ENCODER_VBV_BUFFER_SIZE, AMF_VIDEO_ENCODER_FRAMERATE, AMF_VIDEO_ENCODER_ENFORCE_HRD,
                          AMF_VIDEO_ENCODER_FILLER_DATA_ENABLE, AMF_VIDEO_ENCODER_QUERY_TIMEOUT, AMF_VIDEO_ENCODER_OUTPUT_COLOR_PROFILE,
                          AMF_VIDEO_ENCODER_FORCE_PICTURE_TYPE, AMF_VIDEO_ENCODER_OUTPUT_DATA_TYPE, AMF_VIDEO_ENCODER_USAGE_ULTRA_LOW_LATENCY,
                          AMF_VIDEO_ENCODER_USAGE_LOW_LATENCY, AMF_VIDEO_ENCODER_QUALITY_PRESET_SPEED, AMF_VIDEO_ENCODER_RATE_CONTROL_METHOD_CBR,
                          AMF_VIDEO_ENCODER_PICTURE_TYPE_IDR, AMF_VIDEO_ENCODER_OUTPUT_DATA_TYPE_IDR};

        // The library belongs to the driver and stays loaded, like the D3D11 one. Null without an AMD driver.
        amf::AMFFactory *Factory()
        {
            const HMODULE library = LoadLibraryExW(AMF_DLL_NAME, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
            const auto open = library ? reinterpret_cast<AMFInit_Fn>(GetProcAddress(library, AMF_INIT_FUNCTION_NAME)) : nullptr;
            amf::AMFFactory *factory = nullptr;
            return open && open(AMF_FULL_VERSION, &factory) == AMF_OK ? factory : nullptr;
        }

        class AmdEncoder final : public Encoder
        {
        public:
            ~AmdEncoder() override
            {
                if (encoder_)
                    encoder_->Terminate();
                encoder_ = nullptr;
                if (context_)
                    context_->Terminate();
            }

            bool Init(ID3D11Device *device, const EncoderConfig &config) override
            {
                config_ = config;
                names_ = config.codec == CodecHEVC ? &kHevc : &kH264;
                amf::AMFFactory *factory = Factory();
                if (!factory)
                    return Fail("no AMF library");
                if (Failed(factory->CreateContext(&context_), "CreateContext") || Failed(context_->InitDX11(device), "InitDX11"))
                    return false;
                // Some cards before RDNA refuse the ultra low mode.
                if (!Start(factory, names_->ultraLow) && !Start(factory, names_->low))
                    return false;
                const D3D11_TEXTURE2D_DESC desc{UINT(config.width), UINT(config.height), 1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, {1, 0}, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE, 0, 0};
                if (FAILED(device->CreateTexture2D(&desc, nullptr, &picture_)))
                    return Fail("BGRA texture");
                LOGI("amd: %s %dx%d@%d %d kbps", config.codec == CodecHEVC ? "HEVC" : "H.264", config.width, config.height, config.fps, config.bitrateKbps);
                return true;
            }

            ID3D11Texture2D *InputTexture() override { return picture_.Get(); }

            bool Encode(bool forceIdr, uint64_t ptsUs, std::vector<uint8_t> &out, bool &keyframe) override
            {
                amf::AMFSurfacePtr surface;
                if (Failed(context_->CreateSurfaceFromDX11Native(picture_.Get(), &surface, nullptr), "CreateSurface"))
                    return false;
                surface->SetPts(amf_pts(ptsUs) * 10); // 100 ns
                if (forceIdr)
                {
                    surface->SetProperty(names_->forceType, names_->idr);
                    AskForHeaders(surface);
                }
                if (Failed(encoder_->SubmitInput(surface), "SubmitInput"))
                    return false;
                amf::AMFDataPtr data; // waits for the picture: the timeout set in Start
                if (Failed(encoder_->QueryOutput(&data), "QueryOutput"))
                    return false;
                const amf::AMFBufferPtr buffer(data);
                if (!buffer)
                    return Fail("no picture came back");
                const auto *bytes = static_cast<const uint8_t *>(buffer->GetNative());
                out.assign(bytes, bytes + buffer->GetSize());
                amf_int64 type = 0;
                data->GetProperty(names_->outputType, &type);
                keyframe = type == names_->idrOut;
                return !out.empty();
            }

            std::vector<uint8_t> ParameterSets() override { return {}; } // in-band with each IDR

            bool SetBitrate(int kbps) override
            {
                const amf_int64 bits = amf_int64(kbps) * 1000;
                encoder_->SetProperty(names_->buffer, bits / config_.fps); // one frame, as with NVENC: no frame waits on the network for long
                return encoder_->SetProperty(names_->target, bits) == AMF_OK && encoder_->SetProperty(names_->peak, bits) == AMF_OK;
            }

            const char *Name() const override { return "AMD"; }

        private:
            bool Start(amf::AMFFactory *factory, amf_int64 usage)
            {
                encoder_ = nullptr;
                if (Failed(factory->CreateComponent(context_, names_->component, &encoder_), "CreateComponent") ||
                    Failed(encoder_->SetProperty(names_->usage, usage), "usage")) // first: it resets everything else
                    return false;
                // Older chips lack some of these, and work without them.
                encoder_->SetProperty(names_->lowLatency, true);
                encoder_->SetProperty(names_->preset, names_->fastest);
                encoder_->SetProperty(names_->rateControl, names_->constantRate);
                encoder_->SetProperty(names_->frameRate, AMFConstructRate(amf_uint32(config_.fps), 1));
                encoder_->SetProperty(names_->hrd, true);
                encoder_->SetProperty(names_->filler, false);
                encoder_->SetProperty(names_->colour, amf_int64(AMF_VIDEO_CONVERTER_COLOR_PROFILE_709));
                encoder_->SetProperty(names_->timeout, kGiveUpAfterMs);
                SetKeyframesOnRequestOnly();
                SetBitrate(config_.bitrateKbps);
                return !Failed(encoder_->Init(amf::AMF_SURFACE_BGRA, config_.width, config_.height), "Init");
            }

            void SetKeyframesOnRequestOnly()
            {
                if (config_.codec == CodecHEVC)
                {
                    encoder_->SetProperty(AMF_VIDEO_ENCODER_HEVC_GOP_SIZE, amf_int64(0));
                    encoder_->SetProperty(AMF_VIDEO_ENCODER_HEVC_NUM_GOPS_PER_IDR, amf_int64(0));
                    encoder_->SetProperty(AMF_VIDEO_ENCODER_HEVC_MIN_QP_I, kSharpEnoughQp);
                    encoder_->SetProperty(AMF_VIDEO_ENCODER_HEVC_MIN_QP_P, kSharpEnoughQp);
                }
                else
                {
                    encoder_->SetProperty(AMF_VIDEO_ENCODER_IDR_PERIOD, amf_int64(0));
                    encoder_->SetProperty(AMF_VIDEO_ENCODER_B_PIC_PATTERN, amf_int64(0));
                    encoder_->SetProperty(AMF_VIDEO_ENCODER_MIN_QP, kSharpEnoughQp);
                }
            }

            void AskForHeaders(amf::AMFSurface *surface)
            {
                if (config_.codec == CodecHEVC)
                {
                    surface->SetProperty(AMF_VIDEO_ENCODER_HEVC_INSERT_HEADER, true);
                }
                else
                {
                    surface->SetProperty(AMF_VIDEO_ENCODER_INSERT_SPS, true);
                    surface->SetProperty(AMF_VIDEO_ENCODER_INSERT_PPS, true);
                }
            }

            bool Fail(const char *what)
            {
                LOGI("amd: %s", what);
                return false;
            }

            // Logs a call that went wrong. true = it did.
            bool Failed(AMF_RESULT result, const char *what)
            {
                if (result == AMF_OK)
                    return false;
                LOGI("amd: %s failed (%d)", what, int(result));
                return true;
            }

            EncoderConfig config_;
            const Names *names_ = nullptr;
            amf::AMFContextPtr context_;
            amf::AMFComponentPtr encoder_;
            ComPtr<ID3D11Texture2D> picture_;
        };

    } // namespace

    std::unique_ptr<Encoder> CreateAmdEncoder() { return std::make_unique<AmdEncoder>(); }

} // namespace pd
