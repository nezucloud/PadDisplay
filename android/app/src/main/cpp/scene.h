// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#pragma once
#include "gl_program.h"
#include "patch_draw.h"

namespace pad
{

    GLuint NewTexture(GLenum target);
    GLuint NewTarget(GLuint texture); // a framebuffer that draws into it
    // Binds it for drawing all of it anew.
    void BindWholeTarget(GLuint target, int width, int height);

    // The picture in the PC's pixels, as a texture that can be changed: scrolled, patched, and then scaled onto the panel. A frame of
    // the decoder is none of that, and the upscaler cannot read it either (textureGather does not work on external textures).
    // Drawing thread only, with its GL context current.
    class Scene
    {
    public:
        // Binds it, to be filled whole.
        void Begin(const PictureSize &size);
        void BindForChanges() const;
        // `to` then shows what was dx, dy before it.
        void Move(const Area &to, int dx, int dy);
        GLuint Texture() const { return texture_; }
        const PictureSize &Size() const { return size_; }
        void Delete();

    private:
        PictureSize size_;
        GLuint texture_ = 0, target_ = 0;
        GLuint spare_ = 0, spareTarget_ = 0; // a texture cannot be copied onto itself; made with the first move
    };

} // namespace pad
