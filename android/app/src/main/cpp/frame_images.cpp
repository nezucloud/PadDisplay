// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "frame_images.h"

#include <utility>

namespace pad
{
    namespace
    {

        // More than a decoder has (16 pictures to refer back to, and a few on their way). Past it the buffers are not coming back.
        constexpr size_t kMostImages = 32;

    } // namespace

    EGLImageKHR FrameImages::Get(EGLDisplay display, AHardwareBuffer *buffer)
    {
        DropRetired(display);
        if (const auto known = images_.find(buffer); known != images_.end())
            return known->second;
        if (images_.size() >= kMostImages)
            Clear(display);
        const EGLImageKHR image = Egl().createImage(display, EGL_NO_CONTEXT, EGL_NATIVE_BUFFER_ANDROID, Egl().clientBuffer(buffer), nullptr);
        if (image == EGL_NO_IMAGE_KHR)
            return image;
        AHardwareBuffer_acquire(buffer);
        images_.emplace(buffer, image);
        return image;
    }

    void FrameImages::Retire(AHardwareBuffer *buffer)
    {
        std::lock_guard lock(mutex_);
        retired_.push_back(buffer);
    }

    void FrameImages::DropRetired(EGLDisplay display)
    {
        std::vector<AHardwareBuffer *> retired;
        {
            std::lock_guard lock(mutex_);
            retired.swap(retired_);
        }
        for (AHardwareBuffer *buffer : retired)
        {
            const auto known = images_.find(buffer);
            if (known == images_.end())
                continue;
            Egl().destroyImage(display, known->second);
            images_.erase(known);
            AHardwareBuffer_release(buffer);
        }
    }

    void FrameImages::Clear(EGLDisplay display)
    {
        for (const auto &[buffer, image] : std::exchange(images_, {}))
        {
            Egl().destroyImage(display, image);
            AHardwareBuffer_release(buffer);
        }
    }

} // namespace pad
