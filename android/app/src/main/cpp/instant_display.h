// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
// Shows the decoder's frames by drawing them straight into the buffer the panel is showing. The usual way, a queue of buffers through
// Android's compositor, costs 17 to 46 ms on a 60 Hz phone (25 at the median, measured); this costs the drawing, about 3 to 6 ms.
// The price is tearing: a frame can change while the panel is half way through it.
#pragma once
#include "frame_images.h"
#include "front_buffer.h"
#include "gl_program.h"
#include "patches.h"

#include <media/NdkImageReader.h>
#include <condition_variable>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace pad
{

    class InstantDisplay
    {
    public:
        struct Setup
        {
            ANativeWindow *window = nullptr; // the SurfaceView's; kept until the end
            int width = 0, height = 0;       // of the view
            int rotation = 0;                // Display.getRotation()
            int refreshHz = 60;
            std::string upscaleShader; // empty = stretch the picture
            bool stayReady = false;    // spend power to draw sooner: the GPU stays awake from a frame's arrival until its picture
        };
        // Called on the drawing thread once a frame or a patch is in the panel's buffer.
        struct Listener
        {
            std::function<void(int64_t ptsUs, int64_t drawnNs)> frameDrawn;
            std::function<void(int64_t ptsUs, int64_t arrivedNs, int64_t drawnNs)> patchDrawn;
        };

        InstantDisplay(Setup setup, Listener listener);
        ~InstantDisplay();
        bool Start(); // false = this device cannot do it: show the picture the usual way
        ANativeWindow *DecoderWindow() const { return decoderWindow_; }
        void SetView(int width, int height, int rotation);
        // A frame has arrived from the network and is being decoded: wakes the GPU, which needs some milliseconds after a pause.
        void ExpectFrame();
        // The payload of a Patch or Move message, to be drawn over the picture at once.
        void AddPatch(std::vector<uint8_t> payload, bool isMove);
        // A stream begins, perhaps another connection's, whose times start again. Same thread as AddPatch.
        void Restart();

    private:
        void Run(std::promise<bool> &ready);
        bool SetUpGl();
        bool SetUpTarget();
        void TearDownTarget();
        void TearDownGl();
        void WakeGpu();
        void DrawNewest();
        void TakePatches();
        void DrawScene(const Area &area) const;
        bool Upscales() const { return !setup_.upscaleShader.empty() && picture_.width < setup_.width; }
        void DrawVideo(const AHardwareBuffer_Desc &frame, const AImageCropRect &crop);
        void WaitFor(int fenceFd) const;
        void Finish() const;
        static void OnImage(void *self, AImageReader *);
        static void OnBufferRemoved(void *self, AImageReader *, AHardwareBuffer *buffer);

        Setup setup_;
        Listener listener_;
        FrameImages frameImages_;
        AImageReader *reader_ = nullptr;
        ANativeWindow *decoderWindow_ = nullptr; // the reader's
        std::thread thread_;

        std::mutex mutex_;
        std::condition_variable wake_;
        struct ArrivedPatch
        {
            std::vector<uint8_t> payload;
            int64_t arrivedNs;
            bool isMove;
        };
        std::vector<ArrivedPatch> arrived_;
        std::vector<ArrivedPatch> incomplete_; // network thread only: a move whose patches are still to come
        size_t stillToCome_ = 0;               // so many
        bool stop_ = false, frameReady_ = false, frameExpected_ = false, viewChanged_ = false, restarted_ = false;

        // Drawing thread only.
        EGLDisplay display_ = EGL_NO_DISPLAY;
        EGLContext context_ = EGL_NO_CONTEXT;
        EGLSurface surface_ = EGL_NO_SURFACE;
        Turn turn_;
        std::unique_ptr<FrontBuffer> front_;
        EGLImageKHR frontImage_ = EGL_NO_IMAGE_KHR;
        GLuint frontTexture_ = 0, frontTarget_ = 0;
        QuadProgram video_, upscale_, stretch_;
        Patches patches_;
        std::vector<ArrivedPatch> taken_; // reused
        PictureSize picture_;             // of the newest frame; patches are placed in it
        GLint upscaleViewport_ = -1;
        GLuint frameTexture_ = 0;
        Scene scene_;
        bool scrolls_ = false;    // the PC sends moves, which need the scene also where nothing is upscaled
        AImage *shown_ = nullptr; // kept to draw it again when the view changes
        float wakeShade_ = 0;
    };

} // namespace pad
