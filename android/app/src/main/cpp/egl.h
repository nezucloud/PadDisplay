// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#pragma once
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl31.h>
#include <GLES2/gl2ext.h>

namespace pad
{

    struct EglExtensions
    {
        PFNEGLCREATEIMAGEKHRPROC createImage;
        PFNEGLDESTROYIMAGEKHRPROC destroyImage;
        PFNEGLGETNATIVECLIENTBUFFERANDROIDPROC clientBuffer;
        PFNGLEGLIMAGETARGETTEXTURE2DOESPROC targetTexture;
        PFNEGLCREATESYNCKHRPROC createSync;
        PFNEGLWAITSYNCKHRPROC waitSync;
        PFNEGLCLIENTWAITSYNCKHRPROC clientWaitSync;
        PFNEGLDESTROYSYNCKHRPROC destroySync;

        bool Complete() const;
    };

    // Looked up on first use, never while the library loads: Android may be loading the same driver then, and both wait forever.
    const EglExtensions &Egl();

} // namespace pad
