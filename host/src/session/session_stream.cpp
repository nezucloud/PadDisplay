// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "session.h"
#include "display/securedesktop.h"
#include "encoder/gpu_select.h"
#include "log.h"
#include "monitor_rate.h"
#include "parameter_sets.h"
#include "realtime.h"
#include "text.h"

#include <algorithm>
#include <chrono>
#include <cwchar>
#include <utility>

namespace pd
{
    namespace
    {

        constexpr UINT kVendorNvidia = 0x10DE, kVendorIntel = 0x8086, kVendorAmd = 0x1002;
        constexpr int kWeakLinkSeconds = 5;
        constexpr uint64_t kUdpSilenceUs = 500000, kTcpAliveUs = 200000; // the tablet says something at least every 20 ms
        constexpr int kMostUdpSilences = 3;
        constexpr int kMotionStepPercent = 15;
        constexpr uint64_t kMotionStepUs = 250000;
        constexpr uint64_t kAdaptHoldAfterRestartUs = 2000000; // the tablet restarts its decoder and acks late: that is not congestion

        // The encoder, ready to use; null when this PC's driver or chip refused.
        std::unique_ptr<Encoder> Started(std::unique_ptr<Encoder> encoder, ID3D11Device *device, const EncoderConfig &config)
        {
            if (!encoder->Init(device, config))
                encoder.reset();
            return encoder;
        }

    } // namespace
    // A GPU reset (TDR) or driver update removes the device: everything made on it is dead and has to be made again.
    bool Session::DeviceLost() const
    {
        if (!device_)
            return false;
        const HRESULT reason = device_->GetDeviceRemovedReason();
        if (reason == S_OK)
            return false;
        LOGI("session: the GPU device was removed (0x%08lx), starting capture and encoding again", reason);
        return true;
    }

    // 1 ready, 0 retry later, -1 fatal.
    int Session::SetupPipeline()
    {
        duplicationGpu_.clear(); // until ChooseCaptureAdapter knows it for the monitor as it is now
        CaptureTarget t;
        if (!FindOutput(gdiName_, t))
            return 0; // display still settling
        const bool wgc = ChooseCaptureAdapter(t);
        if (!EnsureDevice(t, wgc))
            return -1;
        target_ = t;

        const HRESULT hr = wgc ? StartWgc() : capture_.Init(device_.Get(), t.output.Get(), settings_.drawCursor, pointer_.get());
        if (pointer_)
        {
            if (SUCCEEDED(hr) && !wgc)
                pointer_->ShowOn(t.desktopRect);
            else
                pointer_->Hide(); // Windows.Graphics.Capture draws it into the frames; a secure desktop's is not ours to show
        }
        NoteCaptureStart(hr, wgc);
        if (FAILED(hr))
        {
            if (hr == DXGI_ERROR_UNSUPPORTED && !wgc)
                wgcOnly_ = true; // the next try builds it the other way
            return 0;
        }
        if (input_)
            input_->SetTarget(t.desktopRect);
        if (settings_.profile && !probe_)
        {
            D3D11_QUERY_DESC qd{D3D11_QUERY_EVENT, 0};
            device_->CreateQuery(&qd, &probe_);
        }
        if (encoder_ && capture_.Width() == width_ && capture_.Height() == height_)
            return 1;
        return StartEncoder(t.vendorId) ? 1 : -1;
    }

    void Session::NoteCaptureStart(HRESULT hr, bool wgc)
    {
        // Windows.Graphics.Capture never says why it failed.
        secureDesktop_ = hr == E_ACCESSDENIED || (wgc && FAILED(hr) && (SessionIsLocked() || SecureDesktopIsUp()));
        if (SUCCEEDED(hr))
            wgcFailures_.Worked();
        else if (wgc && !secureDesktop_)
            wgcFailures_.Failed();
        const bool alreadyLogged = std::exchange(captureError_, hr) == hr; // a locked PC can fail the same way all night
        if (SUCCEEDED(hr) || alreadyLogged)
            return;
        LOGI("session: %s failed 0x%08lx%s", wgc ? "Windows.Graphics.Capture" : "DuplicateOutput", hr,
             hr == DXGI_ERROR_UNSUPPORTED ? " (Desktop Duplication cannot see the monitor from this GPU: using Windows.Graphics.Capture)" : hr == E_ACCESSDENIED ? " (secure desktop / UAC prompt active)"
                                                                                                                                                                 : "");
    }

    // Desktop Duplication needs the adapter this process finds the monitor under to be the one that renders it. DXGI lists the monitor
    // under whichever adapter Windows' GPU preference for this program picks (always so in only-screen mode), which is not always the
    // GPU the virtual monitor was put on: every AcquireNextFrame then fails. Windows.Graphics.Capture does not care, so it takes over.
    // true = capture with it; t is then on the GPU that renders the monitor, where that is known.
    bool Session::ChooseCaptureAdapter(CaptureTarget &t)
    {
        CaptureTarget render = t;
        bool renderKnown = FindRenderAdapter(gdiName_, render);
        // Windows could not say which GPU renders the monitor: it is the one it was asked to put it on.
        if (!renderKnown && wgcOnly_ && !chosenGpu_.empty())
            renderKnown = FindAdapterByName(chosenGpu_, render);
        const bool otherGpu = renderKnown && render.adapterName != t.adapterName;
        const bool wgc = wgcOnly_ || otherGpu;
        if (otherGpu && settings_.displayOverride.empty()) // a display the user named stays on its GPU
            duplicationGpu_ = t.adapterName;
        if (wgc && renderKnown)
        {
            t.adapter = render.adapter;
            t.vendorId = render.vendorId;
            t.adapterName = render.adapterName;
        }
        return wgc;
    }

    HRESULT Session::StartWgc()
    {
        if (signInScreenUp_)
        {
            capture_ = DesktopCapture(); // it would show nothing; the lock-screen capture draws into the encoder's texture meanwhile
            return E_ACCESSDENIED;
        }
        if (SessionIsLocked() && wgcFailures_.TooEarlyWhileLocked(NowUs()))
            return captureError_;
        std::optional<WaitingPing> waiting; // measured on a PC in standby: it took 8 s
        if (conn_.s != INVALID_SOCKET)
            waiting.emplace(conn_, sendMutex_);
        const HRESULT hr = capture_.InitWgc(device_.Get(), gdiName_, settings_.drawCursor, unsigned(std::max(1, 500 / fps_)));
        if (FAILED(hr) && SessionIsLocked())
            wgcFailures_.FailedWhileLocked(NowUs());
        return hr;
    }

    bool Session::EnsureDevice(const CaptureTarget &t, bool wgc)
    {
        DXGI_ADAPTER_DESC1 newDesc{}, oldDesc{};
        t.adapter->GetDesc1(&newDesc);
        if (target_.adapter)
            target_.adapter->GetDesc1(&oldDesc);
        bool sameAdapter = target_.adapter && memcmp(&newDesc.AdapterLuid, &oldDesc.AdapterLuid, sizeof(LUID)) == 0;
        if (device_ && sameAdapter && !DeviceLost())
            return true;
        encoder_.reset();
        capture_ = DesktopCapture();
        EndLockCapture(); // it shares a texture made on the old device
        probe_.Reset();
        device_.Reset();
        ctx_.Reset();
        if (!CreateDevice(t.adapter.Get(), device_, ctx_))
            return false;
        LOGI("session: capturing on %ls%s", t.adapterName.c_str(),
             wgc ? " with Windows.Graphics.Capture (Desktop Duplication cannot see this monitor from this process)" : "");
        return true;
    }

    bool Session::StartEncoder(UINT vendorId)
    {
        width_ = capture_.Width();
        height_ = capture_.Height();
        encoder_.reset();
        std::vector<Codec> codecs{codec_};
        Codec other = codec_ == CodecHEVC ? CodecH264 : CodecHEVC;
        if (hello_.codecMask & (other == CodecHEVC ? MaskHEVC : MaskH264))
            codecs.push_back(other);
        for (Codec c : codecs)
        {
            EncoderConfig cfg{width_, height_, fps_, c, bitrateKbps_, settings_.nvencPreset};
            // The maker's own interface where there is one, Media Foundation for everything else and when that one does not work.
            const bool own = settings_.encoder != L"mf" && !encodeFailures_.OnlyMediaFoundation();
            if (own && vendorId == kVendorNvidia)
                encoder_ = Started(CreateNvencEncoder(), device_.Get(), cfg);
            if (own && vendorId == kVendorIntel)
                encoder_ = Started(CreateIntelEncoder(), device_.Get(), cfg);
            if (own && settings_.encoder == L"amd" && vendorId == kVendorAmd) // only when asked for: never tried on a real chip
                encoder_ = Started(CreateAmdEncoder(), device_.Get(), cfg);
            if (!encoder_)
                encoder_ = Started(CreateMfEncoder(), device_.Get(), cfg);
            if (encoder_)
            {
                codec_ = c;
                break;
            }
        }
        if (!encoder_)
            return false;
        LOGI("session: encoding with %s", encoder_->Name());

        gpuPriority_.reset(); // before the next one sets its own
        gpuPriority_ = std::make_unique<GpuPriority>(GpuPriorityOptions{vendorId, width_, height_, GamingMode(), settings_.autoGpuPriority});

        uint8_t hi[12];
        wr16(hi, kProtocolVersion);
        hi[2] = codec_;
        wr16(hi + 3, uint16_t(width_));
        wr16(hi + 5, uint16_t(height_));
        hi[7] = uint8_t(fps_);
        wr32(hi + 8, uint32_t(bitrateKbps_));
        if (!Send(Msg::HostHello, hi, sizeof(hi)))
            return false;
        adaptHoldUntilUs_ = NowUs() + kAdaptHoldAfterRestartUs;
        motionRate_.Restart(width_, height_);
        configSent_ = false;
        keyframeRequested_ = true;
        return true;
    }

    // Encodes encoder_->InputTexture() and sends it, Config first if the decoder has not been configured.
    Session::Emit Session::EmitFrame(bool &pendingIdr, uint64_t changedUs)
    {
        uint64_t t0 = NowUs();
        bool key = false;
        FollowMotion(t0);
        gpuPriority_->EncodeBegins(t0);
        const bool encoded = encoder_->Encode(pendingIdr, t0 - startUs_, au_, key);
        gpuPriority_->EncodeEnds();
        capture_.RestoreCursorArea(encoder_->InputTexture()); // the input must hold the clean desktop for the next frame
        if (!encoded)
        {
            if (!DeviceLost()) // that is not the encoder's fault
                encodeFailures_.Failed();
            return Emit::EncoderFailed;
        }
        encodeFailures_.Worked();
        encodeUsThisSecond_ += NowUs() - t0;
        if (key)
            pendingIdr = false;
        if (!configSent_)
        {
            auto ps = encoder_->ParameterSets();
            if (ps.empty())
                ps = ExtractParameterSets(au_, codec_);
            if (ps.empty())
            { // cannot start the decoder without them
                pendingIdr = true;
                return Emit::NeedIdr;
            }
            if (!Send(Msg::Config, ps.data(), uint32_t(ps.size())))
                return Emit::SendFailed;
            configSent_ = true;
        }
        msg_.resize(9 + au_.size());
        wr64(msg_.data(), t0 - startUs_);
        msg_[8] = key ? 1 : 0;
        memcpy(msg_.data() + 9, au_.data(), au_.size());
        // The locked screen changes too rarely for UDP's own repairs, and there is no hurry.
        bool overUdp = !key && videoUdp_ && videoUdp_->Ready() && !lockCap_.Active();
        if (flowControl_)
        {
            std::lock_guard lock(inflightMutex_);
            overUdp = overUdp && !TcpFrameOnItsWay();
            inflight_.push_back({t0 - startUs_, NowUs(), uint32_t(msg_.size()), !overUdp});
        }
        screenDelay_.Sent(t0 - startUs_, changedUs, NowUs());
        ++framesSent_;
        if (!SendFrame(key, overUdp, t0 - startUs_))
            return Emit::SendFailed;
        ++framesThisSecond_;
        bytesThisSecond_ += au_.size();
        motionRate_.OnFrame(uint32_t(msg_.size()), bitrateKbps_, StreamFps(), t0);
        return Emit::Sent;
    }

    // Keyframes always go over TCP: nothing before them matters any more, so they are where the video can change its way.
    bool Session::SendFrame(bool key, bool overUdp, uint64_t ptsUs)
    {
        if (overUdp)
        {
            videoUdp_->SendFrame(msg_.data(), msg_.size(), ptsUs);
            return true;
        }
        if (key && videoUdp_ && videoUdp_->Offered())
            videoUdp_->OnKeyframeOverTcp();
        return Send(Msg::Frame, msg_.data(), uint32_t(msg_.size()));
    }

    // A mode change loses the capture once and the next try works. Losing it again at once, for seconds, means Windows cannot capture
    // this monitor on this GPU at all: give up with a message instead of a blank tablet and a busy loop. true = build it again.
    bool Session::OnCaptureLost(uint64_t now)
    {
        if (captureLostNoFrame_++ == 0)
            captureLostSinceUs_ = now;
        if (captureLostInRow_++ == 0 || captureLostInRow_ % 200 == 0)
            LOGI("session: duplication lost (mode change / secure desktop), restarting capture (%d since the last frame)", captureLostNoFrame_);
        if (!capture_.UsesWgc() && !wgcOnly_ && captureLostNoFrame_ >= 3 && now - captureLostSinceUs_ > 300000)
        {
            LOGI("session: Desktop Duplication cannot capture this monitor from here: switching to Windows.Graphics.Capture");
            wgcOnly_ = true;
            captureLostNoFrame_ = captureLostInRow_ = 0;
            return true; // SetupPipeline builds the capture the other way (and the encoder, if the GPU changes with it)
        }
        if (captureLostNoFrame_ >= 5 && now - captureLostSinceUs_ > 8000000)
        {
            LOGI("session: capture on %ls keeps failing: giving up", target_.adapterName.c_str());
            SendError(ErrNoDisplay, "Windows cannot capture the virtual monitor on this GPU. In the PC's tray menu, open 'Encode on' and choose another GPU (or Auto), then connect again.");
            return false;
        }
        if (captureLostInRow_ > 3)
            SleepUs(50000); // not a tight loop: each try builds the capture again
        return true;
    }

    // Takes the newest picture into tex. On a monitor faster than the stream that may first be a frame the stream skipped: then it waits
    // for the newer one that is about to come.
    DesktopCapture::Result Session::NextPicture(UINT timeoutMs, ID3D11Texture2D *tex, bool force, bool &fresh, uint64_t &changedUs)
    {
        auto result = capture_.Next(timeoutMs, tex, force, fresh);
        changedUs = capture_.ChangedUs();
        if (result != DesktopCapture::Frame || !fresh || changedUs == 0 || monitorHz_ <= StreamFps())
            return result;
        const uint64_t taken = NowUs();
        const uint64_t until = taken + WaitForNewerUs(taken > changedUs ? taken - changedUs : 0, monitorHz_);
        for (uint64_t now = taken; now < until && result == DesktopCapture::Frame; now = NowUs())
        {
            bool newer = false;
            capture_.RestoreCursorArea(tex); // the next picture is laid over the clean desktop
            result = capture_.Next(UINT((until - now + 999) / 1000), tex, true, newer);
            if (!newer)
                continue; // only the pointer moved, or nothing more was drawn: tex holds the picture taken first
            changedUs = capture_.ChangedUs();
            break;
        }
        return result;
    }

    void Session::NoteChangedAreas()
    {
        untoldEverything_ |= !capture_.TakeChangedAreas(changedAreas_);
        untold_.insert(untold_.end(), changedAreas_.begin(), changedAreas_.end());
    }

    // The next frame may only go forUs from now, but a letter typed in the meantime need not wait for that. Only while the picture is
    // quiet: with everything moving, Windows had better collect the changes until the frame is due. false = the connection is gone.
    bool Session::SendBetweenFrames(uint64_t forUs, uint64_t &owedChangedUs)
    {
        if (!early_ || !quietPicture_ || pendingIdr_ || forUs < 1000)
        {
            SleepUs(forUs);
            return true;
        }
        ID3D11Texture2D *picture = encoder_->InputTexture();
        bool fresh = false;
        const auto result = capture_.Next(UINT(forUs / 1000), picture, false, fresh);
        bool connected = true;
        if (result == DesktopCapture::Frame && fresh)
        {
            NoteChangedAreas();
            if (owedChangedUs == 0)
                owedChangedUs = capture_.ChangedUs();
            quietPicture_ = !untoldEverything_ && EarlyChanges::IsSmall(picture, untold_);
            if (quietPicture_)
                connected = SendEarlyChanges(picture, capture_.ChangedUs());
            capture_.RestoreCursorArea(picture);
        }
        else if (result != DesktopCapture::Timeout)
            quietPicture_ = false; // the loop finds out what is wrong with it
        return connected;
    }

    // Small changes and scrolling go to the tablet by themselves first, packed instead of encoded. The video frame made next holds them
    // too, so nothing depends on them, and a slow link does without.
    bool Session::SendEarlyChanges(ID3D11Texture2D *picture, uint64_t changedUs)
    {
        NoteChangedAreas();
        const std::vector<RECT> changed = std::exchange(untold_, {});
        if (std::exchange(untoldEverything_, false) || !configSent_ || pendingIdr_ || StreamFps() < fps_)
        {
            quietPicture_ = false;
            early_->Skip();
            return true;
        }
        const uint64_t start = NowUs(), pts = start - startUs_;
        if (!changed.empty())
            quietPicture_ = EarlyChanges::IsSmall(picture, changed);
        const auto &changes = early_->For(picture, changed, pts, size_t(bitrateKbps_) * 125 / size_t(fps_));
        if (changes.empty())
            return true;
        const bool moved = changes.front().type == Msg::Move;
        (moved ? moveDelay_ : patchDelay_).Sent(pts, changedUs, start);
        ++(moved ? earlyThisSecond_.moved : earlyThisSecond_.patched);
        for (const EarlyChange &change : changes)
        {
            if (!Send(change.type, change.payload.data(), uint32_t(change.payload.size())))
                return false;
            earlyThisSecond_.bytes += change.payload.size();
        }
        earlyThisSecond_.us += NowUs() - start;
        return true;
    }

    bool Session::StreamLoop()
    {
        int refines = 0;
        uint64_t lastEncodeUs = 0;
        uint64_t owedChangedUs = 0; // Windows drew something then that no frame holds yet
        while (!stop_)
        {
            uint64_t now = NowUs();
            if (deadlineUs_ && now >= deadlineUs_)
                return false;
            if (layoutChanged_.exchange(false))
            {
                LOGI("session: real screens were put back, refreshing the capture target");
                return true;
            }
            if (!Heartbeat(now))
                return false;
            // Windows.Graphics.Capture just stops when the sign-in screen comes up: go and show that the other way.
            if (signInScreenUp_ && capture_.UsesWgc())
                return true;
            if (now - lastSecondUs_ >= 1000000)
            {
                AdaptBitrate(now);
                ReportStatus(now);
                MentionWeakLink();
                ConsiderUdp();
                // Once a second, not per frame: after a GPU reset Windows.Graphics.Capture just stops delivering frames,
                // which looks like an idle desktop. SetupPipeline builds a new device.
                if (DeviceLost())
                    return true;
            }

            FollowSlowLink(now);

            // Pace to the display rate: the cursor alone can update far faster than 60 Hz. Waiting lets
            // duplication coalesce updates, so the next acquire returns the newest state.
            const uint64_t minIntervalUs = FrameSpacingUs(StreamFps());
            if (lastEncodeUs && now - lastEncodeUs < minIntervalUs)
            {
                if (!SendBetweenFrames(minIntervalUs - (now - lastEncodeUs), owedChangedUs))
                    return false;
                continue;
            }

            // Flow control: never queue more than a few frames in the network. Skipped updates are not
            // lost - duplication coalesces them and the next acquire returns the newest desktop.
            LeaveSilentUdp(now);
            if (WaitForTcpFrames(now))
                continue;
            if (WaitForAcks(now))
                continue;

            pendingIdr_ |= keyframeRequested_.exchange(false);
            // After the picture stops changing, re-encode it a couple of times so CBR can sharpen it.
            bool refine = refines > 0 && now - lastEncodeUs >= 60000;
            bool force = pendingIdr_ || refine || owedChangedUs != 0;
            bool fresh = false;
            ID3D11Texture2D *tex = encoder_->InputTexture();
            // Short wait: a keyframe request must not sit behind an idle desktop.
            uint64_t changedUs = 0;
            auto r = NextPicture(force ? 0 : 20, tex, force, fresh, changedUs);
            uint64_t tCaptured = NowUs();
            if (r == DesktopCapture::Lost)
                return OnCaptureLost(tCaptured);
            if (r == DesktopCapture::Failed)
            {
                Sleep(100);
                return true;
            }
            captureLostInRow_ = 0;
            if (r == DesktopCapture::Timeout)
                continue;            // nothing changed: says nothing about whether capture works
            captureLostNoFrame_ = 0; // a real frame
            if (fresh || owedChangedUs != 0)
                refines = 2;
            else if (refine)
                --refines;

            if (probe_)
            { // diagnostics: wait for the copy + cursor draw so it is timed separately
                ctx_->End(probe_.Get());
                ctx_->Flush();
                while (ctx_->GetData(probe_.Get(), nullptr, 0, 0) == S_FALSE)
                    YieldProcessor();
                composeUsThisSecond_ += NowUs() - tCaptured;
                copiedThisSecond_ += capture_.LastCopiedFraction();
            }
            if (early_ && (fresh || owedChangedUs != 0) && !SendEarlyChanges(tex, changedUs))
                return false;
            switch (EmitFrame(pendingIdr_, owedChangedUs ? owedChangedUs : changedUs))
            {
            case Emit::EncoderFailed:
                encoder_.reset();
                return true; // SetupPipeline builds a new one
            case Emit::SendFailed:
                return false;
            case Emit::NeedIdr:
                continue;
            case Emit::Sent:
                // On a faster monitor, count from the moment the frame arrived: a tablet refresh later Windows has just drawn the next.
                owedChangedUs = 0;
                lastEncodeUs = monitorHz_ > StreamFps() ? tCaptured : now;
                break;
            }
        }
        return false;
    }
    uint64_t Session::MostFramesInFlight() const
    {
        return uint64_t(settings_.autoFramesInFlight ? flow_.FramesInFlight(StreamFps()) : settings_.maxFramesInFlight);
    }

    bool Session::WaitForAcks(uint64_t now)
    {
        const uint64_t most = MostFramesInFlight();
        if (!flowControl_ || framesSent_ - framesAcked_ < most)
            return false;
        {
            // Woken by the next ack; the timeout keeps the caller's pings and checks running.
            std::unique_lock lock(inflightMutex_);
            ackCv_.wait_for(lock, std::chrono::milliseconds(5), [&]
                            { return stop_ || framesSent_ - framesAcked_ < most; });
        }
        blockedUsThisSecond_ += NowUs() - now;
        return true;
    }

    // inflightMutex_ held.
    bool Session::TcpFrameOnItsWay() const
    {
        return std::any_of(inflight_.begin(), inflight_.end(), [](const SentFrame &frame)
                           { return frame.overTcp; });
    }

    // Only after a TCP frame has arrived may the next one take the other way: it could overtake it there. That pause of one round
    // trip comes when the video changes over, and after a keyframe.
    bool Session::WaitForTcpFrames(uint64_t now)
    {
        if (!videoUdp_ || !videoUdp_->Ready() || pendingIdr_ || keyframeRequested_)
            return false;
        std::unique_lock lock(inflightMutex_);
        if (!TcpFrameOnItsWay())
            return false;
        ackCv_.wait_for(lock, std::chrono::milliseconds(5), [&]
                        { return stop_ || !TcpFrameOnItsWay(); });
        blockedUsThisSecond_ += NowUs() - now;
        return true;
    }

    void Session::ConsiderUdp()
    {
        if (!videoUdp_ || videoUdp_->Offered())
            return;
        const ResentData resent = ResentOn(conn_.s);
        if (!lossWatch_.OnSecond(resent) && settings_.udpVideo != L"1")
            return;
        LOGI("session: TCP resent %llu of %llu KB so far, %u timeouts: offering the tablet video over UDP", resent.bytes / 1000, resent.ofBytes / 1000, resent.timeouts);
        const std::vector<uint8_t> offer = videoUdp_->Offer();
        if (!offer.empty())
            Send(Msg::VideoKey, offer.data(), uint32_t(offer.size()));
    }

    // Something on the way may stop to let datagrams through while TCP still works. What was sent that way is lost then.
    void Session::LeaveSilentUdp(uint64_t now)
    {
        if (!videoUdp_ || !videoUdp_->Ready() || pendingIdr_ || videoUdp_->SilentForUs(now) < kUdpSilenceUs)
            return;
        const uint64_t heard = lastRecvUs_;
        if (now > heard && now - heard > kTcpAliveUs)
            return; // the whole link is gone for the moment
        if (++udpSilences_ >= kMostUdpSilences)
            videoUdp_->GiveUp();
        LOGI("session: no video arrives over UDP, a keyframe goes over TCP%s", videoUdp_->Ready() ? "" : ", and from now on all video");
        {
            std::lock_guard lock(inflightMutex_);
            framesAcked_ += inflight_.size();
            inflight_.clear();
        }
        pendingIdr_ = true;
    }

    void Session::AdaptBitrate(uint64_t now)
    {
        uint32_t rttCount = rttCount_.exchange(0);
        uint64_t rttSum = rttSumUs_.exchange(0);
        uint32_t latCount = latencyCount_.exchange(0);
        uint64_t latSum = latencySumUs_.exchange(0);
        uint64_t blockedUs = blockedUsThisSecond_;
        lastBlockedMs_ = uint32_t(blockedUs / 1000);
        blockedUsThisSecond_ = 0;
        if (!settings_.adaptive || !encoder_)
            return;
        if (now < adaptHoldUntilUs_)
        {
            rate_.OnUncertainTime();
            return;
        }

        LinkState link = LinkState::Unsure;
        uint64_t avg = 0;
        if (flowControl_)
        {
            avg = latCount ? latSum / latCount : 0;
            link = flow_.Judge({latCount, avg, blockedUs}, StreamFps());
        }
        else
        {
            if (rttCount == 0)
                return;
            avg = rttSum / rttCount;
            minRttUs_ = std::min(minRttUs_, avg);
            if (avg > minRttUs_ + 40000)
                link = LinkState::Congested;
            else if (avg < minRttUs_ + 15000)
                link = LinkState::Clear;
        }
        if (rate_.OnSecond(link, linkSpeed_.CarriesKbps(), now))
            ApplyRate(flowControl_ ? "frame latency" : "rtt", avg, blockedUs);
    }

    void Session::FollowSlowLink(uint64_t now)
    {
        if (!settings_.adaptive || !encoder_)
            return;
        const StreamLoad load{bitrateKbps_, StreamFps(), flow_.ShortestRttUs()};
        if (linkSpeed_.SizeWasNotTheCause(load, now))
        {
            if (rate_.UndoOverload())
                ApplyRate("smaller frames were no faster, frame latency", lastLatencyUs_, blockedUsThisSecond_);
            return;
        }
        const int linkKbps = linkSpeed_.OverloadedKbps(load, now);
        if (linkKbps && rate_.OnOverload(linkKbps, now))
            ApplyRate("the link got slower, frame latency", lastLatencyUs_, blockedUsThisSecond_);
    }

    void Session::ApplyRate(const char *why, uint64_t measuredUs, uint64_t blockedUs)
    {
        const int next = WantedKbps(NowUs());
        LOGI("session: bitrate %d -> %d kbps at %d fps (%s %llu us, base %llu us, waited %llu ms)", bitrateKbps_, next, StreamFps(), why, measuredUs,
             flowControl_ ? flow_.BaseUs() : minRttUs_, blockedUs / 1000);
        SetEncoderRate(next);
    }

    bool Session::SetEncoderRate(int kbps)
    {
        if (kbps == bitrateKbps_ || !encoder_->SetBitrate(kbps))
            return false;
        bitrateKbps_ = kbps;
        return true;
    }

    // Smaller frames while everything moves (motion_rate.h). In steps, as what the link carries wobbles; back up at once when it stops.
    void Session::FollowMotion(uint64_t now)
    {
        if (!settings_.fastMotion || !encoder_)
            return;
        const int wanted = WantedKbps(now);
        const bool farEnough = std::abs(wanted - bitrateKbps_) * 100 > bitrateKbps_ * kMotionStepPercent && now - motionRateSetUs_ > kMotionStepUs;
        if ((farEnough || wanted == rate_.EncoderKbps()) && SetEncoderRate(wanted))
            motionRateSetUs_ = now;
    }

    int Session::WantedKbps(uint64_t now) const
    {
        const int full = rate_.EncoderKbps(), limit = settings_.fastMotion ? motionRate_.LimitKbps(linkSpeed_.CarriesKbps(), StreamFps(), now) : 0;
        return limit ? std::min(limit, full) : full;
    }

    // Once a session: the user can do something about it, and a message that keeps coming back only covers the picture.
    void Session::MentionWeakLink()
    {
        weakLinkSeconds_ = StreamFps() < fps_ ? weakLinkSeconds_ + 1 : 0;
        if (weakLinkMentioned_ || usb_ || weakLinkSeconds_ < kWeakLinkSeconds)
            return;
        weakLinkMentioned_ = true;
        const char text[] = "Weak connection: the picture is simpler so that it stays quick. A USB cable, 5 GHz Wi-Fi or moving closer to the router helps.";
        Send(Msg::Notice, text, sizeof(text) - 1);
    }

    void Session::ReportStatus(uint64_t now)
    {
        double secs = double(now - lastSecondUs_) / 1e6;
        double mbps = bytesThisSecond_ * 8 / 1e6 / secs;
        double encMs = framesThisSecond_ ? encodeUsThisSecond_ / 1000.0 / framesThisSecond_ : 0;
        double gpuMs = framesThisSecond_ ? composeUsThisSecond_ / 1000.0 / framesThisSecond_ : 0;
        double copiedPct = framesThisSecond_ ? copiedThisSecond_ * 100.0 / framesThisSecond_ : 0;
        const ScreenDelay::Summary shown = screenDelay_.Summarize();
        wchar_t toScreen[128] = L"";
        if (shown.samples > 0)
            swprintf(toScreen, 128, L"to %ls %.1f ms (p95 %.1f; decode %.1f, display %.1f) · ", shown.onScreen ? L"screen" : L"tablet's display", shown.medianMs,
                     shown.p95Ms, shown.decodeMs, shown.displayMs);
        const uint32_t earlyCount = earlyThisSecond_.patched + earlyThisSecond_.moved;
        wchar_t early[160] = L"";
        if (earlyCount > 0)
        {
            const ScreenDelay::Summary shownEarly = (earlyThisSecond_.moved > earlyThisSecond_.patched ? moveDelay_ : patchDelay_).Summarize();
            swprintf(early, 160, L"ahead of it %u patches, %u moves (%.1f KB, %.2f ms each; to display %.1f ms, p95 %.1f, drawing %.1f) · ", earlyThisSecond_.patched,
                     earlyThisSecond_.moved, double(earlyThisSecond_.bytes) / 1e3 / earlyCount, double(earlyThisSecond_.us) / 1e3 / earlyCount, shownEarly.medianMs,
                     shownEarly.p95Ms, shownEarly.displayMs);
        }
        wchar_t s[512];
        swprintf(s, 512, L"%hs · %dx%d %ls · %.0f fps · %.1f/%d Mbps · RTT %.1f ms · frame %.1f ms · %ls%ls%lsenc %.1f ms · waited %u ms · %ls",
                 hello_.name, width_, height_, codec_ == CodecHEVC ? L"HEVC" : L"H.264", framesThisSecond_ / secs, mbps,
                 bitrateKbps_ / 1000, lastRttUs_ / 1000.0, lastLatencyUs_ / 1000.0,
                 toScreen, early,
                 probe_ ? (L"gpu " + std::to_wstring(int(gpuMs * 10) / 10.0).substr(0, 4) + L" ms (copied " +
                           std::to_wstring(int(copiedPct)) + L"%) · ")
                              .c_str()
                        : L"",
                 encMs, lastBlockedMs_,
                 conn_.s == INVALID_SOCKET ? L"test" : usb_ ? L"USB"
                                                            : L"Wi-Fi");
        if (status_)
            status_(s);
        if (++statusCount_ % 10 == 0 || !status_)
        {
            const ResentData resent = conn_.s == INVALID_SOCKET ? ResentData{} : ResentOn(conn_.s);
            LOGI("stats: %s · TCP resent %llu of %llu KB, %u timeouts", Narrow(s).c_str(), resent.bytes / 1000, resent.ofBytes / 1000, resent.timeouts);
            if (shown.slowPart != DelayPart::Count)
                LOGI("the slowest tenth: %ls takes %.1f ms longer than usual", DelayPartName(shown.slowPart), shown.slowPartMs);
            if (videoUdp_ && videoUdp_->Offered())
            {
                const VideoUdp::Counts counts = videoUdp_->TakeCounts();
                LOGI("udp: %u datagrams, %u sent again", counts.sent, counts.again);
            }
        }
        if (gpuPriority_ && framesThisSecond_ > 0)
            gpuPriority_->OnSecond(framesThisSecond_, encodeUsThisSecond_ / framesThisSecond_);
        earlyThisSecond_ = {};
        framesThisSecond_ = 0;
        bytesThisSecond_ = 0;
        encodeUsThisSecond_ = 0;
        composeUsThisSecond_ = 0;
        copiedThisSecond_ = 0;
        lastSecondUs_ = now;
    }

} // namespace pd
