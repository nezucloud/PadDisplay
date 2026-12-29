// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "scene.h"

namespace pad
{

    GLuint NewTexture(GLenum target)
    {
        GLuint texture = 0;
        glGenTextures(1, &texture);
        glBindTexture(target, texture);
        glTexParameteri(target, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(target, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(target, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(target, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        return texture;
    }

    GLuint NewTarget(GLuint texture)
    {
        GLuint target = 0;
        glGenFramebuffers(1, &target);
        glBindFramebuffer(GL_FRAMEBUFFER, target);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
        return target;
    }

    void BindWholeTarget(GLuint target, int width, int height)
    {
        glBindFramebuffer(GL_FRAMEBUFFER, target);
        // Tiled GPUs (Adreno, Mali) would otherwise load the old contents before overwriting all of them.
        const GLenum color = GL_COLOR_ATTACHMENT0;
        glInvalidateFramebuffer(GL_FRAMEBUFFER, 1, &color);
        glViewport(0, 0, width, height);
    }

    void Scene::Begin(const PictureSize &size)
    {
        if (size.width != size_.width || size.height != size_.height)
        {
            Delete();
            size_ = size;
            texture_ = NewTexture(GL_TEXTURE_2D);
            glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, size.width, size.height);
            target_ = NewTarget(texture_);
        }
        BindWholeTarget(target_, size.width, size.height);
    }

    void Scene::BindForChanges() const
    {
        glBindFramebuffer(GL_FRAMEBUFFER, target_);
        glViewport(0, 0, size_.width, size_.height);
    }

    void Scene::Move(const Area &to, int dx, int dy)
    {
        if (!spare_)
        {
            spare_ = NewTexture(GL_TEXTURE_2D);
            glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, size_.width, size_.height);
            spareTarget_ = NewTarget(spare_);
        }
        glBindFramebuffer(GL_READ_FRAMEBUFFER, target_);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, spareTarget_);
        glBlitFramebuffer(to.left - dx, to.top - dy, to.right - dx, to.bottom - dy, to.left, to.top, to.right, to.bottom, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, spareTarget_);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, target_);
        glBlitFramebuffer(to.left, to.top, to.right, to.bottom, to.left, to.top, to.right, to.bottom, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        glBindFramebuffer(GL_FRAMEBUFFER, target_);
    }

    void Scene::Delete()
    {
        glDeleteFramebuffers(1, &target_);
        glDeleteFramebuffers(1, &spareTarget_);
        glDeleteTextures(1, &texture_);
        glDeleteTextures(1, &spare_);
        *this = {};
    }

} // namespace pad
