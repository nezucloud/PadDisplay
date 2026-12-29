// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#pragma once
#include "egl.h"

#include <android/hardware_buffer.h>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace pad
{

    // The decoder's buffers as the GPU sees them. The decoder fills the same few buffers in turn, so what the driver has to set up
    // for one is done once and kept, not for every frame.
    class FrameImages
    {
    public:
        // Drawing thread. EGL_NO_IMAGE_KHR if the driver refuses.
        EGLImageKHR Get(EGLDisplay display, AHardwareBuffer *buffer);
        // Any thread: no more frames come in this buffer.
        void Retire(AHardwareBuffer *buffer);
        // Drawing thread.
        void Clear(EGLDisplay display);

    private:
        void DropRetired(EGLDisplay display);

        // Holds a reference to each buffer, so its address cannot come back as another buffer's while it is in here.
        std::unordered_map<AHardwareBuffer *, EGLImageKHR> images_;
        std::mutex mutex_;
        std::vector<AHardwareBuffer *> retired_;
    };

} // namespace pad
