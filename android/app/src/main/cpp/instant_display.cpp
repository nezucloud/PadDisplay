// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "instant_display.h"
#include "log.h"

#include <pthread.h>
#include <sys/resource.h>
#include <time.h>
#include <unistd.h>
#include <algorithm>
#include <chrono>
#include <iterator>
#include <utility>

namespace pad
{
    namespace
    {

        using namespace std::chrono_literals;

        constexpr int kUrgentDisplay = -8;                                              // android.os.Process.THREAD_PRIORITY_URGENT_DISPLAY
        constexpr int kImages = 4;                                                      // one drawn, one kept, and room for the decoder to go on
        constexpr size_t kMovePatchCount = 20;                                          // where a Move's payload says how many patches follow
        constexpr int kUpscalerReach = 2;                                               // pixels
        constexpr auto kKeepAwake = 3s;                                                 // the layer stays "changing" this long after the last frame (FrontBuffer::Refresh)
        constexpr auto kFrameTrip = 15ms;                                               // the GPU is kept awake this long for a picture: past it, none is coming
        constexpr EGLint kContextPriorityLevel = 0x3100, kContextPriorityHigh = 0x3101; // EGL_IMG_context_priority

        int64_t NowNs()
        {
            timespec t{};
            clock_gettime(CLOCK_MONOTONIC, &t); // System.nanoTime()'s clock
            return int64_t(t.tv_sec) * 1000000000 + t.tv_nsec;
        }

    } // namespace

    InstantDisplay::InstantDisplay(Setup setup, Listener listener) : setup_(std::move(setup)), listener_(std::move(listener))
    {
        ANativeWindow_acquire(setup_.window);
    }

    InstantDisplay::~InstantDisplay()
    {
        {
            std::lock_guard lock(mutex_);
            stop_ = true;
        }
        wake_.notify_one();
        if (thread_.joinable())
            thread_.join();
        if (reader_)
            AImageReader_delete(reader_);
        ANativeWindow_release(setup_.window);
    }

    bool InstantDisplay::Start()
    {
        // The size is a formality: the decoder brings its own.
        if (AImageReader_newWithUsage(1920, 1080, AIMAGE_FORMAT_PRIVATE, AHARDWAREBUFFER_USAGE_GPU_SAMPLED_IMAGE, kImages, &reader_) != AMEDIA_OK ||
            AImageReader_getWindow(reader_, &decoderWindow_) != AMEDIA_OK)
            return false;
        AImageReader_ImageListener listener{this, OnImage};
        AImageReader_setImageListener(reader_, &listener);
        AImageReader_BufferRemovedListener removed{this, OnBufferRemoved};
        AImageReader_setBufferRemovedListener(reader_, &removed);
        std::promise<bool> ready;
        std::future<bool> started = ready.get_future();
        thread_ = std::thread([this, &ready]
                              { Run(ready); });
        return started.get();
    }

    void InstantDisplay::OnImage(void *self, AImageReader *)
    {
        auto *display = static_cast<InstantDisplay *>(self);
        {
            std::lock_guard lock(display->mutex_);
            display->frameReady_ = true;
        }
        display->wake_.notify_one();
    }

    void InstantDisplay::OnBufferRemoved(void *self, AImageReader *, AHardwareBuffer *buffer) { static_cast<InstantDisplay *>(self)->frameImages_.Retire(buffer); }

    void InstantDisplay::ExpectFrame()
    {
        {
            std::lock_guard lock(mutex_);
            frameExpected_ = true;
        }
        wake_.notify_one();
    }

    void InstantDisplay::AddPatch(std::vector<uint8_t> payload, bool isMove)
    {
        // A move says how many patches complete it. Drawn before they are here, the page would be seen torn.
        if (isMove)
        {
            incomplete_.clear();
            stillToCome_ = payload.size() > kMovePatchCount ? payload[kMovePatchCount] : 0;
        }
        else if (stillToCome_ > 0)
            --stillToCome_;
        incomplete_.push_back({std::move(payload), NowNs(), isMove});
        if (stillToCome_ > 0)
            return;
        {
            std::lock_guard lock(mutex_);
            std::move(incomplete_.begin(), incomplete_.end(), std::back_inserter(arrived_));
        }
        incomplete_.clear();
        wake_.notify_one();
    }

    void InstantDisplay::Restart()
    {
        incomplete_.clear();
        stillToCome_ = 0;
        std::lock_guard lock(mutex_);
        arrived_.clear();
        restarted_ = true; // the next thing to draw is soon enough
    }

    void InstantDisplay::SetView(int width, int height, int rotation)
    {
        {
            std::lock_guard lock(mutex_);
            if (width == setup_.width && height == setup_.height && rotation == setup_.rotation)
                return;
            setup_.width = width;
            setup_.height = height;
            setup_.rotation = rotation;
            viewChanged_ = true;
        }
        wake_.notify_one();
    }

    void InstantDisplay::Run(std::promise<bool> &ready)
    {
        pthread_setname_np(pthread_self(), "pd-instant");
        setpriority(PRIO_PROCESS, 0, kUrgentDisplay);
        const bool works = SetUpGl() && SetUpTarget();
        ready.set_value(works); // Start returns now: ready is gone after this
        const auto refresh = std::chrono::microseconds(1000000 / std::max(1, setup_.refreshHz));
        auto awakeUntil = std::chrono::steady_clock::now(), gpuAwakeUntil = awakeUntil;
        std::unique_lock lock(mutex_);
        while (works && !stop_)
        {
            const auto somethingToDo = [this]
            { return stop_ || frameReady_ || frameExpected_ || viewChanged_ || !arrived_.empty(); };
            const auto now = std::chrono::steady_clock::now();
            const bool keepGpuAwake = now < gpuAwakeUntil; // the wait is for the GPU then, in WakeGpu
            if (now >= awakeUntil && !keepGpuAwake)
                wake_.wait(lock, somethingToDo); // a still picture costs nothing
            else if (!keepGpuAwake)
                wake_.wait_for(lock, refresh, somethingToDo);
            if (stop_)
                break;
            const bool draw = std::exchange(frameReady_, false), expected = std::exchange(frameExpected_, false);
            const bool viewChanged = std::exchange(viewChanged_, false), restarted = std::exchange(restarted_, false);
            taken_.swap(arrived_);
            if (viewChanged)
            {
                TearDownTarget();
                if (!SetUpTarget())
                    PAD_LOGW("no buffer for the new size: the picture stays away until the next change");
            }
            lock.unlock();
            if (restarted)
                patches_.Restart();
            const bool patched = !taken_.empty();
            if (patched)
                TakePatches();
            if (draw || viewChanged)
                DrawNewest();
            if (draw || viewChanged || patched)
            {
                awakeUntil = std::chrono::steady_clock::now() + kKeepAwake;
            }
            if (draw)
                gpuAwakeUntil = {};
            // Also when the picture before it was drawn just now: this one is still in the decoder.
            if (expected && setup_.stayReady)
                gpuAwakeUntil = std::chrono::steady_clock::now() + kFrameTrip;
            if (!draw && !viewChanged && !patched && (expected || keepGpuAwake))
                WakeGpu();
            else if (front_)
                front_->Refresh();
            lock.lock();
        }
        lock.unlock();
        TearDownTarget();
        TearDownGl();
    }

    // A GPU left alone for a few milliseconds falls asleep, and the first job after that waits about 3 ms, however small it is. Small
    // jobs from the frame's arrival until the decoder is done keep it awake. Waiting for each of them (stayReady) leaves no gaps:
    // 3.9 instead of 6.6 ms from decoded to drawn (Mali-G615, measured in a live session). The colour has to change, or the driver leaves
    // the job out.
    void InstantDisplay::WakeGpu()
    {
        wakeShade_ = wakeShade_ < 1 ? wakeShade_ + 1.f / 255 : 0;
        glBindFramebuffer(GL_FRAMEBUFFER, 0); // the 1 x 1 surface
        glClearColor(wakeShade_, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        if (setup_.stayReady)
            Finish();
        else
            glFlush();
    }

    bool InstantDisplay::SetUpGl()
    {
        display_ = eglGetDisplay(EGL_DEFAULT_DISPLAY);
        if (!eglInitialize(display_, nullptr, nullptr) || !Egl().Complete())
            return false;
        const EGLint want[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_NONE};
        EGLConfig config = nullptr;
        EGLint count = 0;
        if (!eglChooseConfig(display_, want, &config, 1, &count) || count == 0)
            return false;
        // High priority: this must not queue behind the rest of the tablet's drawing. Not every driver has it.
        const EGLint first[] = {EGL_CONTEXT_CLIENT_VERSION, 3, kContextPriorityLevel, kContextPriorityHigh, EGL_NONE};
        const EGLint plain[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
        context_ = eglCreateContext(display_, config, EGL_NO_CONTEXT, first);
        if (context_ == EGL_NO_CONTEXT)
            context_ = eglCreateContext(display_, config, EGL_NO_CONTEXT, plain);
        const EGLint tiny[] = {EGL_WIDTH, 1, EGL_HEIGHT, 1, EGL_NONE};
        surface_ = eglCreatePbufferSurface(display_, config, tiny);
        if (context_ == EGL_NO_CONTEXT || surface_ == EGL_NO_SURFACE || !eglMakeCurrent(display_, surface_, surface_, context_))
            return false;
        if (!video_.Link(kVideoFragment) || !stretch_.Link(kPictureFragment))
            return false;
        if (!setup_.upscaleShader.empty())
        {
            if (!upscale_.Link(setup_.upscaleShader.c_str()))
                setup_.upscaleShader.clear(); // a plain stretch then
            upscaleViewport_ = upscale_.Uniform("ViewportInfo");
        }
        frameTexture_ = NewTexture(GL_TEXTURE_EXTERNAL_OES);
        PAD_LOGI("drawing on %s", reinterpret_cast<const char *>(glGetString(GL_RENDERER)));
        return true;
    }

    bool InstantDisplay::SetUpTarget()
    {
        turn_ = Turn::ForDisplay(setup_.rotation);
        front_ = std::make_unique<FrontBuffer>();
        if (!front_->Create(setup_.window, setup_.width, setup_.height, turn_))
        {
            front_.reset();
            return false;
        }
        frontImage_ = Egl().createImage(display_, EGL_NO_CONTEXT, EGL_NATIVE_BUFFER_ANDROID, Egl().clientBuffer(front_->Buffer()), nullptr);
        frontTexture_ = NewTexture(GL_TEXTURE_2D);
        Egl().targetTexture(GL_TEXTURE_2D, frontImage_);
        frontTarget_ = NewTarget(frontTexture_);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        {
            PAD_LOGW("the GPU cannot draw into the shown buffer");
            return false;
        }
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        Finish();
        front_->Refresh();
        PAD_LOGI("instant display %dx%d, turn %d", setup_.width, setup_.height, turn_.transform);
        return true;
    }

    void InstantDisplay::DrawNewest()
    {
        AImage *image = nullptr;
        int fence = -1;
        if (AImageReader_acquireLatestImageAsync(reader_, &image, &fence) == AMEDIA_OK)
        {
            if (shown_)
                AImage_delete(shown_);
            shown_ = image;
        }
        if (!shown_ || !front_)
            return;
        WaitFor(fence);
        AHardwareBuffer *buffer = nullptr;
        AImageCropRect crop{};
        int64_t timestampNs = 0;
        AImage_getHardwareBuffer(shown_, &buffer);
        AImage_getCropRect(shown_, &crop);
        AImage_getTimestamp(shown_, &timestampNs);
        picture_ = {crop.right - crop.left, crop.bottom - crop.top};
        patches_.DropShownBy(timestampNs / 1000);
        AHardwareBuffer_Desc frame{};
        AHardwareBuffer_describe(buffer, &frame);
        const EGLImageKHR eglImage = frameImages_.Get(display_, buffer);
        if (eglImage == EGL_NO_IMAGE_KHR)
            return;
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_EXTERNAL_OES, frameTexture_);
        Egl().targetTexture(GL_TEXTURE_EXTERNAL_OES, eglImage);
        DrawVideo(frame, crop);
        Finish();
        if (image)
            listener_.frameDrawn(timestampNs / 1000, NowNs());
    }

    void InstantDisplay::TakePatches()
    {
        const bool hadScene = Upscales() || scrolls_;
        for (const ArrivedPatch &patch : taken_)
        {
            const bool good = patch.isMove ? patches_.AddMove(patch.payload, picture_) : patches_.Add(patch.payload, picture_);
            scrolls_ |= good && patch.isMove;
        }
        if (patches_.AnyNew() && front_ && shown_)
        {
            if (scrolls_ && !hadScene)
                DrawNewest(); // makes the scene
            else if (!patches_.DrawNewOnCpu(*front_, turn_, picture_))
            {
                if (hadScene)
                    patches_.ApplyTo(scene_, stretch_, false);
                // The rest of the picture stays, so nothing is invalidated here.
                glBindFramebuffer(GL_FRAMEBUFFER, frontTarget_);
                glViewport(0, 0, front_->BufferWidth(), front_->BufferHeight());
                if (hadScene)
                    for (const Area &place : patches_.NewPlaces(picture_))
                        DrawScene(place);
                else
                    patches_.DrawNew(stretch_, turn_, picture_);
                Finish();
            }
            patches_.AreOnScreen();
            listener_.patchDrawn(patches_.NewestPtsUs(), taken_.back().arrivedNs, NowNs());
        }
        taken_.clear();
    }

    void InstantDisplay::DrawVideo(const AHardwareBuffer_Desc &frame, const AImageCropRect &crop)
    {
        const float w = float(frame.width), h = float(frame.height); // rounded up to the codec's blocks; the crop is the picture
        const float picture[4] = {float(crop.left) / w, float(crop.top) / h, float(picture_.width) / w, float(picture_.height) / h};
        // The patches go into the same pass, so they are never seen missing.
        if (!Upscales() && !scrolls_)
        {
            BindWholeTarget(frontTarget_, front_->BufferWidth(), front_->BufferHeight());
            video_.Use();
            video_.Draw(turn_, kWhole, picture);
            patches_.DrawAll(stretch_, turn_, picture_);
            patches_.AreOnScreen();
            return;
        }
        scene_.Begin(picture_);
        video_.Use();
        video_.Draw({}, kWhole, picture);
        patches_.ApplyTo(scene_, stretch_, true);
        patches_.AreOnScreen();
        BindWholeTarget(frontTarget_, front_->BufferWidth(), front_->BufferHeight());
        DrawScene({0, 0, picture_.width, picture_.height});
    }

    // Into the bound target. The upscaler looks at the neighbours, so what is next to the area changes a little too.
    void InstantDisplay::DrawScene(const Area &area) const
    {
        const float width = float(picture_.width), height = float(picture_.height);
        const int left = std::max(0, area.left - kUpscalerReach), top = std::max(0, area.top - kUpscalerReach);
        const int right = std::min(picture_.width, area.right + kUpscalerReach), bottom = std::min(picture_.height, area.bottom + kUpscalerReach);
        const float place[4] = {float(left) / width, float(top) / height, float(right - left) / width, float(bottom - top) / height};
        const QuadProgram &program = Upscales() ? upscale_ : stretch_;
        program.Use();
        if (Upscales())
            glUniform4f(upscaleViewport_, 1.f / width, 1.f / height, width, height);
        glBindTexture(GL_TEXTURE_2D, scene_.Texture());
        program.Draw(turn_, place, place);
    }

    // The decoder may hand a frame over before it is written; the GPU then waits, not this thread. Takes the fence.
    void InstantDisplay::WaitFor(int fenceFd) const
    {
        if (fenceFd < 0)
            return;
        const EGLint attributes[] = {EGL_SYNC_NATIVE_FENCE_FD_ANDROID, fenceFd, EGL_NONE};
        const EGLSyncKHR sync = Egl().createSync(display_, EGL_SYNC_NATIVE_FENCE_ANDROID, attributes);
        if (sync == EGL_NO_SYNC_KHR)
        {
            close(fenceFd);
            return;
        }
        Egl().waitSync(display_, sync, 0);
        Egl().destroySync(display_, sync);
    }

    void InstantDisplay::Finish() const
    {
        const EGLSyncKHR sync = Egl().createSync(display_, EGL_SYNC_FENCE_KHR, nullptr);
        Egl().clientWaitSync(display_, sync, EGL_SYNC_FLUSH_COMMANDS_BIT_KHR, EGL_FOREVER_KHR);
        Egl().destroySync(display_, sync);
    }

    void InstantDisplay::TearDownTarget()
    {
        glDeleteFramebuffers(1, &frontTarget_);
        glDeleteTextures(1, &frontTexture_);
        frontTarget_ = frontTexture_ = 0;
        if (frontImage_ != EGL_NO_IMAGE_KHR)
            Egl().destroyImage(display_, frontImage_);
        frontImage_ = EGL_NO_IMAGE_KHR;
        front_.reset();
    }

    void InstantDisplay::TearDownGl()
    {
        if (shown_)
            AImage_delete(shown_);
        shown_ = nullptr;
        if (context_ != EGL_NO_CONTEXT)
        {
            video_.Delete();
            upscale_.Delete();
            stretch_.Delete();
            patches_.Delete();
            scene_.Delete();
            frameImages_.Clear(display_);
            glDeleteTextures(1, &frameTexture_);
            eglMakeCurrent(display_, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
            eglDestroyContext(display_, context_);
        }
        if (surface_ != EGL_NO_SURFACE)
            eglDestroySurface(display_, surface_);
        // No eglTerminate: the default display is shared with the rest of the app (the UI's own renderer).
        eglReleaseThread();
    }

} // namespace pad
