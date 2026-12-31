// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#pragma once
#include "audio/audio.h"
#include "camera/camsink.h"
#include "capture/adapters.h"
#include "capture/capture.h"
#include "capture/lockcapture.h"
#include "capture/early_changes.h"
#include "capture/wgc_failures.h"
#include "display/display.h"
#include "encoder/encode_failures.h"
#include "encoder/encoder.h"
#include "encoder/gpu_priority.h"
#include "input/gamepad.h"
#include "input/input.h"
#include "mic/micsink.h"
#include "net/net.h"
#include "net/quiet_wifi.h"
#include "net/video_udp.h"
#include "protocol.h"
#include "flow_control.h"
#include "link_speed.h"
#include "loss_watch.h"
#include "motion_rate.h"
#include "screen_delay.h"
#include "stream_rate.h"
#include "settings.h"
#include "secure/uacrelay.h"

#include <atomic>
#include <condition_variable>
#include <cstdio>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace pd
{

    using StatusFn = std::function<void(const std::wstring &)>;

    // The payload of a Msg::Error.
    std::vector<uint8_t> ErrorPayload(ErrorCode code, const char *text);
    void SendErrorMessage(Conn &conn, ErrorCode code, const char *text);

    // Pings the tablet twice a second, from its own thread, while a session thread is busy with slow blocking work that sends
    // nothing: ending the previous session, switching the virtual monitor on. The tablet gives up after 10 s of silence, and
    // together those steps can take that long (a tablet that reconnects right after leaving). It lives for those seconds only.
    class WaitingPing
    {
    public:
        WaitingPing(Conn &conn, std::mutex &sendMutex);
        ~WaitingPing();

    private:
        std::mutex mutex_;
        std::condition_variable done_;
        bool stop_ = false;
        std::thread thread_;
    };

    // Why a session ended. It decides whether the tablet is told (so it does not reconnect) and whether the virtual monitor stays on.
    enum class SessionEnd
    {
        None,
        TabletLeft,
        Lost,
        Replaced,
        HostExit,
        HostRestart,
        Failed
    };
    const char *SessionEndName(SessionEnd why);

    // One connected tablet: captures the virtual display, encodes, streams, and injects its input.
    // With conn.s == INVALID_SOCKET and a dump file it runs the capture/encode pipeline only (test mode).
    class Session
    {
    public:
        Session(Conn conn, const ClientHello &hello, bool usb, const Settings &settings, StatusFn status);
        ~Session();
        void Run(FILE *dump = nullptr, int dumpSeconds = 0);
        void Stop(SessionEnd why);
        // After Run: the tablet lost its link and reconnects by itself, so the virtual monitor was left on for it.
        bool KeepsMonitorForReconnect() const { return keepMonitor_; }
        const std::wstring &MonitorName() const { return gdiName_; }

    private:
        enum class Told
        {
            None,
            Locked,
            Uac
        }; // what the tablet has been told about a frozen picture

        bool PrepareDisplay(); // false = the session cannot go on; the tablet has been told
        void ChooseStreamFormat();
        bool ArrangeScreens();
        bool BringUpMonitor(VirtualDisplay &vd, bool &switchedOn);
        bool AddTabletModeToDriver(const DisplayMode &want, VirtualDisplay &vd);
        bool AttachMonitor(const DisplayMode &want, DisplayMode &active);
        void StartSecureDesktopHelp();
        void WatchLayoutWhileStarting();
        void KeepRealScreensOff();
        void KeepRealScreensOffLoop();
        bool WatchRealScreensOff();
        void EndLayoutThread();
        void PrepareWifi();
        void TagStreamForWifi();
        bool NeedsOtherGpu() const;
        bool MoveToOtherGpu();
        void TakeMonitorOff();
        void ForgetCaptureTroubles();
        void Serve(); // streams and injects input until the session ends
        void StartInputThreads();
        void StartPointerFeed();
        bool WaitOutSecureDesktop(Told &told);
        bool StreamLockScreen(Told reason, bool &streamed);
        void Teardown();          // always last: the threads end, the PC's screens and the virtual monitor are put back
        bool OwnsMonitor() const; // the virtual monitor is ours to switch off, and its place ours to remember
        void SaveMonitorPlacement();
        void EndOnlyScreenMode(bool monitorStaysOn);
        void EndAs(SessionEnd why); // the first reason given is kept
        void SendGoodbye(SessionEnd why);
        bool GamingMode() const; // the tablet app decides; an app from before v3 cannot, so settings.ini does
        void ChooseMonitorGpu(); // before the virtual monitor is switched on: which GPU renders it, and so encodes it
        int SetupPipeline();     // 1 ready, 0 retry later, -1 fatal
        bool ChooseCaptureAdapter(CaptureTarget &t);
        HRESULT StartWgc();
        void NoteCaptureStart(HRESULT hr, bool wgc);
        bool EnsureDevice(const CaptureTarget &t, bool wgc);
        bool StartEncoder(UINT vendorId);
        bool DeviceLost() const; // the GPU was reset or its driver replaced: the device and all made on it are gone
        bool StreamLoop();       // true = rebuild the pipeline, false = session over
        DesktopCapture::Result NextPicture(UINT timeoutMs, ID3D11Texture2D *tex, bool force, bool &fresh, uint64_t &changedUs);
        bool OnCaptureLost(uint64_t now);
        bool SendBetweenFrames(uint64_t forUs, uint64_t &owedChangedUs);
        void NoteChangedAreas();
        bool SendEarlyChanges(ID3D11Texture2D *picture, uint64_t changedUs); // false = the connection is gone
        enum class Emit
        {
            Sent,
            EncoderFailed,
            SendFailed,
            NeedIdr
        };
        Emit EmitFrame(bool &pendingIdr, uint64_t changedUs = 0); // changedUs: when Windows drew what is new in it
        bool Heartbeat(uint64_t now);                             // pings the tablet; false = it stopped answering or the connection is gone
        void RecvLoop();
        void OnFrameAck(const std::vector<uint8_t> &message, uint64_t now);
        void OnArrived(uint64_t ptsUs, uint64_t now); // the tablet has this frame and those before it
        void OnPong(const std::vector<uint8_t> &message, uint64_t now);
        void OnFrameShown(const std::vector<uint8_t> &message, uint64_t now);
        void OnSecureText(std::vector<uint8_t> &message);
        void InputLoop();
        bool Send(Msg type, const void *payload, uint32_t len);
        void SendError(ErrorCode code, const char *text);
        void SendNotice(const char *text); // shown on the tablet and as a tray warning; the session goes on
        bool NeedsPassword() const;        // Windows waits for its password, and what the tablet's password box sends reaches it
        void EndLockCapture();
        void LockLoop(); // tells the tablet what a locked PC shows
        void EndLockThread();
        LockScreen ShownLockScreen();
        void ShareMonitorName();
        bool TabletIsMainScreen();
        void SendLockState(LockScreen shown); // only a change, and only to a tablet with a password box
        uint64_t MostFramesInFlight() const;
        bool WaitForAcks(uint64_t now);    // false = there is room for another frame at once
        void AdaptBitrate(uint64_t now);   // once a second
        void FollowSlowLink(uint64_t now); // before every frame
        void FollowMotion(uint64_t now);   // before every frame
        int WantedKbps(uint64_t now) const;
        void ApplyRate(const char *why, uint64_t measuredUs, uint64_t blockedUs);
        bool SetEncoderRate(int kbps);
        int StreamFps() const { return rate_.Fps(fps_); } // fps_, or less while the link cannot carry that
        void ReportStatus(uint64_t now);
        void MentionWeakLink();
        void ConsiderUdp();                // once a second
        void LeaveSilentUdp(uint64_t now); // before every frame
        bool TcpFrameOnItsWay() const;
        bool WaitForTcpFrames(uint64_t now); // true = some are still on their way: no frame may take the other way yet
        bool SendFrame(bool key, bool overUdp, uint64_t ptsUs);

        Conn conn_;
        ClientHello hello_;
        bool usb_;
        Settings settings_;
        StatusFn status_;
        FILE *dump_ = nullptr;
        std::mutex sendMutex_; // frames, rumble and notices are sent from different threads

        std::atomic<bool> stop_{false};
        std::atomic<SessionEnd> end_{SessionEnd::None};
        bool monitorUsed_ = false; // session thread only: the virtual monitor was found or switched on for this session
        bool keepMonitor_ = false; // set by Teardown, see KeepsMonitorForReconnect
        std::atomic<bool> keyframeRequested_{true};
        std::atomic<uint32_t> lastRttUs_{0};
        std::atomic<uint64_t> rttSumUs_{0};
        std::atomic<uint32_t> rttCount_{0};
        std::atomic<uint64_t> lastRecvUs_{0};

        // Flow control (protocol v2): frames in flight = sent - acked.
        bool flowControl_ = false;
        uint64_t framesSent_ = 0;
        std::atomic<uint64_t> framesAcked_{0};
        std::mutex inflightMutex_;
        struct SentFrame
        {
            uint64_t ptsUs, sentUs;
            uint32_t bytes;
            bool overTcp;
        };
        std::deque<SentFrame> inflight_;
        std::condition_variable ackCv_; // with inflightMutex_: an ack arrived
        std::atomic<uint64_t> latencySumUs_{0};
        std::atomic<uint32_t> latencyCount_{0};
        std::atomic<uint32_t> lastLatencyUs_{0};
        ScreenDelay screenDelay_;             // Windows draws it -> the tablet shows it, as the tablet reports it
        std::unique_ptr<EarlyChanges> early_; // null: the tablet cannot draw them
        ScreenDelay patchDelay_, moveDelay_;  // the same for what goes ahead of the video
        struct EarlyCount
        {
            uint32_t patched = 0, moved = 0; // pictures
            uint64_t bytes = 0, us = 0;
        } earlyThisSecond_;
        std::vector<RECT> changedAreas_; // reused
        std::vector<RECT> untold_;       // changed areas the tablet has not been told about ahead of a frame
        bool untoldEverything_ = false;  // or nobody knows which
        bool quietPicture_ = false;      // only small things changed last: more of them may go out between two frames
        FlowControl flow_;
        LinkSpeed linkSpeed_;
        MotionRate motionRate_;
        uint64_t motionRateSetUs_ = 0;
        LossWatch lossWatch_;
        std::unique_ptr<VideoUdp> videoUdp_; // null: not with this tablet, or not wanted
        int udpSilences_ = 0;
        uint64_t blockedUsThisSecond_ = 0;
        uint32_t lastBlockedMs_ = 0;
        HANDLE qos_ = nullptr;
        uint32_t qosFlow_ = 0;
        std::unique_ptr<QuietWifi> quietWifi_;
        std::thread recvThread_;

        // Input is injected on its own thread so a slow injection cannot delay the acks.
        std::thread inputThread_;
        std::mutex inputMutex_;
        std::condition_variable inputCv_;
        std::deque<std::pair<Msg, std::vector<uint8_t>>> inputQueue_;
        std::unique_ptr<GamepadBridge> gamepads_; // made by the input thread when a controller first reports

        std::thread layoutThread_; // puts the real screens back while the stream starts; in only-screen mode, keeps them off
        std::mutex layoutMutex_;   // held only to hand the only-screen watch a deadline, never across a display change
        std::condition_variable layoutCv_;
        std::atomic<uint64_t> keepOffUntilUs_{0}; // written under layoutMutex_: the only-screen watch runs until then
        bool layoutEnding_ = false;               // layoutMutex_: the session is over, the only-screen watch ends
        bool onlyScreen_ = false;                 // the tablet asked to be the PC's only screen: the real ones are off
        bool onlyScreenPending_ = false;          // session thread only: a secure desktop kept or may have undone that; redo it when it is gone
        VirtualPlacement placement_;              // where the virtual monitor was attached, before only-screen mode moved it to (0,0)
        bool havePlacement_ = false;
        std::atomic<bool> layoutChanged_{false}; // it moved one: the capture target must be re-read

        std::wstring gdiName_;
        std::wstring chosenGpu_;      // session thread only: the GPU the virtual monitor was asked to be rendered on (empty: not chosen)
        std::wstring fallbackGpu_;    // session thread only: another GPU to try if the monitor does not come up on the chosen one
        std::wstring duplicationGpu_; // session thread only: Desktop Duplication would work if the monitor were on this GPU (empty: no other)
        std::wstring movedToGpu_;     // session thread only: that GPU, once the monitor was moved there because capture kept failing
        WgcFailures wgcFailures_;
        HRESULT captureError_ = S_OK;     // session thread only: how capture failed to start last, already in the log
        bool wgcOnly_ = false;            // session thread only: Desktop Duplication did not work here, capture with Windows.Graphics.Capture
        int captureLostInRow_ = 0;        // session thread only: captures lost one right after the other (throttles the retries)
        int captureLostNoFrame_ = 0;      // session thread only: captures lost since the last frame that arrived
        uint64_t captureLostSinceUs_ = 0; // session thread only: when the first of those was lost
        CaptureTarget target_;
        ComPtr<ID3D11Device> device_;
        ComPtr<ID3D11DeviceContext> ctx_;
        std::unique_ptr<PointerFeed> pointer_; // null: the tablet cannot draw the pointer, so it is in the picture
        DesktopCapture capture_;               // after pointer_, which it uses
        std::unique_ptr<Encoder> encoder_;
        EncodeFailures encodeFailures_;
        std::unique_ptr<GpuPriority> gpuPriority_; // there whenever encoder_ is
        std::unique_ptr<InputInjector> input_;
        bool uacClickable_ = false;                // only-screen + elevated + opted in: the tablet may click UAC prompts
        std::atomic<bool> lockControl_{false};     // elevated + opted in: the tablet may see and type into the locked sign-in screen
        std::unique_ptr<UacClickClient> uacClick_; // the client side of the System-level secure-desktop helper (uacrelay.*)
        LockCaptureReceiver lockCap_;              // shared texture the helper writes the locked sign-in screen into (piece 3)
        std::vector<uint8_t> au_, msg_;            // reused encode/send buffers
        bool pendingIdr_ = false;                  // session thread only: outlives StreamLoop, so a pipeline rebuild cannot lose a keyframe request
        Codec codec_ = CodecHEVC;
        int width_ = 0, height_ = 0, fps_ = 60;
        int monitorHz_ = 60; // what the virtual monitor runs at: fps_, or faster (monitor_rate.h)
        StreamRate rate_;
        int weakLinkSeconds_ = 0;
        bool weakLinkMentioned_ = false;
        int bitrateKbps_ = 0, maxBitrateKbps_ = 0; // what the encoder is set to, and the most it may get
        bool configSent_ = false;

        uint64_t startUs_ = 0;
        uint64_t deadlineUs_ = 0;
        uint64_t minRttUs_ = UINT64_MAX;
        uint64_t adaptHoldUntilUs_ = 0; // no bitrate adaptation while the tablet restarts its decoder
        uint32_t framesThisSecond_ = 0;
        uint64_t bytesThisSecond_ = 0;
        uint64_t encodeUsThisSecond_ = 0;
        uint64_t composeUsThisSecond_ = 0;
        ComPtr<ID3D11Query> probe_;
        double copiedThisSecond_ = 0;
        uint64_t lastSecondUs_ = 0;
        uint64_t lastPingUs_ = 0;    // session thread only
        bool secureDesktop_ = false; // Windows is showing the lock screen or a UAC prompt, which cannot be captured
        std::thread lockThread_;
        std::atomic<bool> signInScreenUp_{false};  // written by the lock thread: a locked PC shows its password field
        std::optional<LockScreen> lockScreenSent_; // lock thread only
        std::mutex shownMonitorMutex_;
        std::wstring shownMonitor_; // gdiName_ for the lock thread
        uint32_t statusCount_ = 0;
    };

} // namespace pd
