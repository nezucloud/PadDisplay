// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "front_buffer.h"
#include "log.h"

#include <initializer_list>

namespace pad
{
    namespace
    {

        // AHARDWAREBUFFER_USAGE_FRONT_BUFFER, which the NDK only names from API 33 on. Drivers before it may not know the flag.
        constexpr uint64_t kUsageFrontBuffer = 1ULL << 32;
        constexpr uint64_t kUsage = AHARDWAREBUFFER_USAGE_CPU_WRITE_OFTEN | AHARDWAREBUFFER_USAGE_COMPOSER_OVERLAY |
                                    AHARDWAREBUFFER_USAGE_GPU_SAMPLED_IMAGE | AHARDWAREBUFFER_USAGE_GPU_FRAMEBUFFER;

        AHardwareBuffer *Allocate(uint32_t width, uint32_t height)
        {
            for (const uint64_t extra : {kUsageFrontBuffer, uint64_t(0)})
            {
                const AHardwareBuffer_Desc desc{width, height, 1, AHARDWAREBUFFER_FORMAT_R8G8B8A8_UNORM, kUsage | extra, 0, 0, 0};
                AHardwareBuffer *buffer = nullptr;
                if (AHardwareBuffer_allocate(&desc, &buffer) == 0)
                    return buffer;
            }
            return nullptr;
        }

    } // namespace

    Turn Turn::ForDisplay(int rotation)
    {
        switch (rotation)
        {
        case 1:
            return {ANATIVEWINDOW_TRANSFORM_ROTATE_270, true, {{0, 1, -1, 0}, {1, 0}}};
        case 2:
            return {ANATIVEWINDOW_TRANSFORM_ROTATE_180, false, {{-1, 0, 0, -1}, {1, 1}}};
        case 3:
            return {ANATIVEWINDOW_TRANSFORM_ROTATE_90, true, {{0, -1, 1, 0}, {0, 1}}};
        default:
            return {};
        }
    }

    bool FrontBuffer::Create(ANativeWindow *parent, int width, int height, const Turn &turn)
    {
        buffer_ = turn.swapsSides ? Allocate(uint32_t(height), uint32_t(width)) : Allocate(uint32_t(width), uint32_t(height));
        if (!buffer_)
            return false;
        AHardwareBuffer_describe(buffer_, &desc_);
        layer_ = ASurfaceControl_createFromWindow(parent, "pd-instant");
        if (!layer_)
            return false;
        transaction_ = ASurfaceTransaction_create();
        const ARect all{0, 0, BufferWidth(), BufferHeight()}, place{0, 0, width, height};
        ASurfaceTransaction_setGeometry(transaction_, layer_, all, place, turn.transform);
        ASurfaceTransaction_setZOrder(transaction_, layer_, 0); // the mouse pointer's layer goes on top
        ASurfaceTransaction_setBufferTransparency(transaction_, layer_, ASURFACE_TRANSACTION_TRANSPARENCY_OPAQUE);
        ASurfaceTransaction_setVisibility(transaction_, layer_, ASURFACE_TRANSACTION_VISIBILITY_SHOW);
        return true;
    }

    void FrontBuffer::Refresh()
    {
        ASurfaceTransaction_setBuffer(transaction_, layer_, buffer_, -1);
        ASurfaceTransaction_apply(transaction_);
    }

    Canvas FrontBuffer::Lock()
    {
        void *pixels = nullptr;
        if (AHardwareBuffer_lock(buffer_, AHARDWAREBUFFER_USAGE_CPU_WRITE_OFTEN, -1, nullptr, &pixels) != 0)
            return {};
        return {static_cast<uint8_t *>(pixels), int(desc_.stride), BufferWidth(), BufferHeight()};
    }

    void FrontBuffer::Unlock() { AHardwareBuffer_unlock(buffer_, nullptr); }

    FrontBuffer::~FrontBuffer()
    {
        if (layer_)
        {
            ASurfaceTransaction *remove = ASurfaceTransaction_create();
            ASurfaceTransaction_reparent(remove, layer_, nullptr);
            ASurfaceTransaction_apply(remove);
            ASurfaceTransaction_delete(remove);
            ASurfaceControl_release(layer_);
        }
        if (transaction_)
            ASurfaceTransaction_delete(transaction_);
        if (buffer_)
            AHardwareBuffer_release(buffer_);
    }

} // namespace pad
