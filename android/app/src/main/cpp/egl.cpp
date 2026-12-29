// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "egl.h"

namespace pad
{
    namespace
    {

        template <class Function>
        void Find(Function &function, const char *name) { function = reinterpret_cast<Function>(eglGetProcAddress(name)); }

        EglExtensions FindAll()
        {
            EglExtensions egl{};
            Find(egl.createImage, "eglCreateImageKHR");
            Find(egl.destroyImage, "eglDestroyImageKHR");
            Find(egl.clientBuffer, "eglGetNativeClientBufferANDROID");
            Find(egl.targetTexture, "glEGLImageTargetTexture2DOES");
            Find(egl.createSync, "eglCreateSyncKHR");
            Find(egl.waitSync, "eglWaitSyncKHR");
            Find(egl.clientWaitSync, "eglClientWaitSyncKHR");
            Find(egl.destroySync, "eglDestroySyncKHR");
            return egl;
        }

    } // namespace

    bool EglExtensions::Complete() const
    {
        return createImage && destroyImage && clientBuffer && targetTexture && createSync && waitSync && clientWaitSync && destroySync;
    }

    const EglExtensions &Egl()
    {
        static const EglExtensions extensions = FindAll();
        return extensions;
    }

} // namespace pad
