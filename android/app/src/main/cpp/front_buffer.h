// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#pragma once
#include "patch_draw.h"

#include <android/hardware_buffer.h>
#include <android/native_window.h>
#include <android/surface_control.h>
#include <cstdint>

namespace pad
{

    // How the picture lies in the buffer. A tablet's panel is often built upright while the picture is wide; drawn already turned,
    // the display hardware can show the buffer as it is. Otherwise Android's compositor turns it with the GPU, and the delay is back.
    struct Turn
    {
        int32_t transform = 0; // what the compositor is told, an ANATIVEWINDOW_TRANSFORM value
        bool swapsSides = false;
        Placement place{{1, 0, 0, 1}, {0, 0}}; // of the picture in the buffer, both from the top left

        // rotation: android.view.Display.getRotation()
        static Turn ForDisplay(int rotation);
    };

    // The one buffer the panel shows. What is written into it is seen at the panel's next pass over that spot: nothing is handed to
    // the compositor, which on a 60 Hz phone took 25 ms (measured).
    class FrontBuffer
    {
    public:
        ~FrontBuffer();
        // parent: the SurfaceView's window. false = this device cannot do it.
        bool Create(ANativeWindow *parent, int width, int height, const Turn &turn);
        // Tells the compositor the buffer has changed. Needed while the picture changes: after about 0.7 s without it, Android treats
        // the layer as still, copies it with the GPU and shows the copy.
        void Refresh();
        // For the CPU to write into. Not while the GPU draws into it. rgba is null if it cannot be had.
        Canvas Lock();
        void Unlock();
        AHardwareBuffer *Buffer() const { return buffer_; }
        int BufferWidth() const { return int(desc_.width); }
        int BufferHeight() const { return int(desc_.height); }

    private:
        AHardwareBuffer *buffer_ = nullptr;
        AHardwareBuffer_Desc desc_{};
        ASurfaceControl *layer_ = nullptr;
        ASurfaceTransaction *transaction_ = nullptr;
    };

} // namespace pad
