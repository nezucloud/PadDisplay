// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
// Intel's encoder called directly (oneVPL). Media Foundation drives the same chip, but it waits on the system timer between its steps
// and does not pass on the "remote gaming" scenario: 7.1 ms a frame there, 4.0 ms here (UHD Graphics, 2032x912, both in one session).
#include "encoder.h"
#include "intel_runtime.h"
#include "log.h"
#include "nv12_converter.h"

#include <dxgi.h>
#include <wrl/client.h>
#include <algorithm>
#include <cstring>

using Microsoft::WRL::ComPtr;

namespace pd
{
    namespace
    {

        constexpr mfxU32 kGiveUpAfterMs = 1000;
        constexpr mfxU16 kRateUnit = 4; // the library's rates are 16 bit numbers, in this many kbps
        constexpr int kHighestKbps = 200000;
        constexpr mfxU8 kSharpEnoughQp = 14; // see encoder_nvenc.cpp
        constexpr mfxU16 kBt709 = 1;         // for primaries, transfer and matrix alike

        // The library asks for the texture behind a surface; it has no other use for an allocator here.
        mfxStatus TextureOf(mfxHDL, mfxMemId id, mfxHDL *handle)
        {
            *reinterpret_cast<mfxHDLPair *>(handle) = *static_cast<mfxHDLPair *>(id);
            return MFX_ERR_NONE;
        }
        mfxStatus NoAlloc(mfxHDL, mfxFrameAllocRequest *, mfxFrameAllocResponse *) { return MFX_ERR_UNSUPPORTED; }
        mfxStatus NoLock(mfxHDL, mfxMemId, mfxFrameData *) { return MFX_ERR_UNSUPPORTED; }
        mfxStatus NoFree(mfxHDL, mfxFrameAllocResponse *) { return MFX_ERR_NONE; }

        // The encoder's settings with the extension blocks they point to.
        class Parameters
        {
        public:
            explicit Parameters(const EncoderConfig &config)
            {
                video_.AsyncDepth = 1;
                video_.IOPattern = MFX_IOPATTERN_IN_VIDEO_MEMORY;
                SetStream(config);
                SetRate(config.bitrateKbps);
                SetExtensions();
            }
            Parameters(const Parameters &) = delete;
            Parameters &operator=(const Parameters &) = delete;

            void SetRate(int kbps)
            {
                video_.mfx.TargetKbps = mfxU16(std::max(1, kbps / kRateUnit));
                // A window switch or a keyframe came out at three to six frames' worth of data, which then waited on the network.
                // Capped, the next frames carry the rest: 159 -> 75 KB for a new picture, 332 -> 79 KB for the first one.
                option2_.MaxFrameSize = mfxU32(kbps) * 125 / video_.mfx.FrameInfo.FrameRateExtN * 3 / 2;
            }

            // For Reset only (the H.264 encoder refuses to start with it): a new rate must not begin the stream again with a keyframe.
            void KeepSequence() { video_.NumExtParam = mfxU16(std::size(extensions_)); }

            mfxVideoParam *Get() { return &video_; }
            const mfxFrameInfo &Picture() const { return video_.mfx.FrameInfo; }

        private:
            void SetStream(const EncoderConfig &config)
            {
                auto &mfx = video_.mfx;
                mfx.CodecId = config.codec == CodecHEVC ? MFX_CODEC_HEVC : MFX_CODEC_AVC;
                mfx.LowPower = MFX_CODINGOPTION_ON; // the fixed-function encoder; the other one needs the 3D units and twice the time
                mfx.TargetUsage = MFX_TARGETUSAGE_BEST_SPEED;
                mfx.GopPicSize = 0xFFFF;
                mfx.GopRefDist = 1; // no B-frames
                mfx.NumRefFrame = 1;
                mfx.NumSlice = 1;
                mfx.RateControlMethod = MFX_RATECONTROL_VBR;
                mfx.BRCParamMultiplier = kRateUnit;
                mfx.MaxKbps = kHighestKbps / kRateUnit; // it cannot be raised while the encoder runs, so it starts at the top
                auto &picture = mfx.FrameInfo;
                picture.FourCC = MFX_FOURCC_NV12;
                picture.ChromaFormat = MFX_CHROMAFORMAT_YUV420;
                picture.PicStruct = MFX_PICSTRUCT_PROGRESSIVE;
                picture.CropW = mfxU16(config.width);
                picture.CropH = mfxU16(config.height);
                picture.Width = mfxU16((config.width + 15) & ~15);
                picture.Height = mfxU16((config.height + 15) & ~15);
                picture.FrameRateExtN = mfxU32(config.fps);
                picture.FrameRateExtD = 1;
            }

            void SetExtensions()
            {
                option_.Header = {MFX_EXTBUFF_CODING_OPTION, sizeof(option_)};
                option_.AUDelimiter = option_.PicTimingSEI = MFX_CODINGOPTION_OFF;
                option_.MaxDecFrameBuffering = 1; // the decoder may show each picture at once
                // With the rate written into the stream's headers, every new rate would need new headers, so a keyframe.
                option_.NalHrdConformance = option_.VuiNalHrdParameters = option_.VuiVclHrdParameters = MFX_CODINGOPTION_OFF;
                option2_.Header = {MFX_EXTBUFF_CODING_OPTION2, sizeof(option2_)};
                option2_.RepeatPPS = MFX_CODINGOPTION_OFF;
                option2_.MinQPI = option2_.MinQPP = kSharpEnoughQp;
                option3_.Header = {MFX_EXTBUFF_CODING_OPTION3, sizeof(option3_)};
                option3_.ScenarioInfo = MFX_SCENARIO_REMOTE_GAMING; // 6.1 -> 4.0 ms a frame
                colour_.Header = {MFX_EXTBUFF_VIDEO_SIGNAL_INFO, sizeof(colour_)};
                colour_.VideoFormat = 5; // not specified
                colour_.ColourDescriptionPresent = 1;
                colour_.ColourPrimaries = colour_.TransferCharacteristics = colour_.MatrixCoefficients = kBt709;
                reset_.Header = {MFX_EXTBUFF_ENCODER_RESET_OPTION, sizeof(reset_)};
                reset_.StartNewSequence = MFX_CODINGOPTION_OFF;
                video_.ExtParam = extensions_;
                video_.NumExtParam = mfxU16(std::size(extensions_) - 1); // reset_ is the last
            }

            mfxVideoParam video_{};
            mfxExtCodingOption option_{};
            mfxExtCodingOption2 option2_{};
            mfxExtCodingOption3 option3_{};
            mfxExtVideoSignalInfo colour_{};
            mfxExtEncoderResetOption reset_{};
            mfxExtBuffer *extensions_[5] = {&option_.Header, &option2_.Header, &option3_.Header, &colour_.Header, &reset_.Header};
        };

        class IntelEncoder final : public Encoder
        {
        public:
            ~IntelEncoder() override
            {
                if (started_)
                    runtime_.closeEncoder(session_);
                if (session_)
                    runtime_.close(session_);
            }

            bool Init(ID3D11Device *device, const EncoderConfig &config) override
            {
                device_ = device;
                parameters_ = std::make_unique<Parameters>(config);
                if (!OpenSession() || !StartEncoder())
                    return false;
                const mfxFrameInfo &picture = parameters_->Picture();
                const char *failed = nullptr;
                const Nv12Request request{config.width, config.height, config.fps, picture.Width, picture.Height, 1,
                                          D3D11_BIND_RENDER_TARGET | D3D11_BIND_VIDEO_ENCODER};
                if (!converter_.Init(device, request, failed))
                    return Fail(failed);
                LOGI("intel: %s %dx%d@%d %d kbps", config.codec == CodecHEVC ? "HEVC" : "H.264", config.width, config.height, config.fps,
                     config.bitrateKbps);
                return true;
            }

            ID3D11Texture2D *InputTexture() override { return converter_.Source(); }

            bool Encode(bool forceIdr, uint64_t, std::vector<uint8_t> &out, bool &keyframe) override
            {
                ID3D11Texture2D *picture = converter_.Convert();
                if (!picture)
                    return Fail("VideoProcessorBlt");
                texture_ = {picture, nullptr};
                mfxFrameSurface1 surface{};
                surface.Info = parameters_->Picture();
                surface.Data.MemId = &texture_;
                mfxEncodeCtrl control{};
                control.FrameType = MFX_FRAMETYPE_IDR | MFX_FRAMETYPE_I | MFX_FRAMETYPE_REF;
                mfxBitstream stream{};
                stream.Data = buffer_.data();
                stream.MaxLength = mfxU32(buffer_.size());
                mfxSyncPoint done = nullptr;
                // Every frame is waited for before the next one, so the chip is never "busy" with an older one of ours.
                if (Failed(runtime_.encodeFrameAsync(session_, forceIdr ? &control : nullptr, &surface, &stream, &done), "EncodeFrameAsync") || !done)
                    return false;
                if (Failed(runtime_.syncOperation(session_, done, kGiveUpAfterMs), "SyncOperation"))
                    return false;
                const mfxU8 *data = stream.Data + stream.DataOffset;
                out.assign(data, data + stream.DataLength);
                keyframe = (stream.FrameType & MFX_FRAMETYPE_IDR) != 0;
                return !out.empty();
            }

            std::vector<uint8_t> ParameterSets() override { return {}; } // in-band with each IDR

            bool SetBitrate(int kbps) override
            {
                parameters_->SetRate(kbps);
                parameters_->KeepSequence();
                return !Failed(runtime_.reset(session_, parameters_->Get()), "Reset");
            }

            const char *Name() const override { return "Intel"; }

        private:
            bool OpenSession()
            {
                ComPtr<IDXGIDevice> dxgi;
                ComPtr<IDXGIAdapter> adapter;
                DXGI_ADAPTER_DESC desc{};
                if (FAILED(device_.As(&dxgi)) || FAILED(dxgi->GetAdapter(&adapter)) || FAILED(adapter->GetDesc(&desc)))
                    return Fail("adapter");
                if (!runtime_.Load(desc.AdapterLuid))
                    return Fail("the driver has no oneVPL library");
                mfxInitializationParam how{};
                how.AccelerationMode = MFX_ACCEL_MODE_VIA_D3D11;
                if (Failed(runtime_.initialize(how, &session_), "Initialize"))
                    return false;
                mfxFrameAllocator allocator{};
                allocator.Alloc = NoAlloc;
                allocator.Lock = allocator.Unlock = NoLock;
                allocator.GetHDL = TextureOf;
                allocator.Free = NoFree;
                return !Failed(runtime_.setHandle(session_, MFX_HANDLE_D3D11_DEVICE, device_.Get()), "SetHandle") &&
                       !Failed(runtime_.setFrameAllocator(session_, &allocator), "SetFrameAllocator");
            }

            bool StartEncoder()
            {
                // Query replaces what this chip cannot do by the nearest thing it can.
                if (Failed(runtime_.query(session_, parameters_->Get(), parameters_->Get()), "Query") ||
                    Failed(runtime_.init(session_, parameters_->Get()), "Init"))
                    return false;
                started_ = true;
                mfxVideoParam actual{};
                if (Failed(runtime_.getVideoParam(session_, &actual), "GetVideoParam"))
                    return false;
                // The size the library insists on, far more than a frame needs. Allocated once.
                buffer_.resize(size_t(actual.mfx.BufferSizeInKB) * std::max<mfxU16>(1, actual.mfx.BRCParamMultiplier) * 1000);
                return true;
            }

            bool Fail(const char *what)
            {
                LOGI("intel: %s", what);
                return false;
            }

            // Logs a call that went wrong. Positive values are warnings. true = it failed.
            bool Failed(mfxStatus status, const char *what)
            {
                if (status >= MFX_ERR_NONE)
                    return false;
                LOGI("intel: %s failed (%d)", what, int(status));
                return true;
            }

            ComPtr<ID3D11Device> device_;
            IntelRuntime runtime_;
            mfxSession session_ = nullptr;
            bool started_ = false;
            std::unique_ptr<Parameters> parameters_;
            Nv12Converter converter_;
            mfxHDLPair texture_{};
            std::vector<mfxU8> buffer_;
        };

    } // namespace

    std::unique_ptr<Encoder> CreateIntelEncoder() { return std::make_unique<IntelEncoder>(); }

} // namespace pd
