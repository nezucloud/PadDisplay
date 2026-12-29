// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#pragma once
#include "front_buffer.h"

#include <GLES3/gl31.h>

namespace pad
{

    // A shader that fills a rectangle of the target. in_TEXCOORD0 (location 0) runs over the source rectangle.
    class QuadProgram
    {
    public:
        bool Link(const char *fragmentSource);
        void Use() const { glUseProgram(program_); }
        // to: where in the picture (0..1), turned as the target is. from: which part of the source texture (0..1). Both x, y, width, height.
        void Draw(const Turn &turn, const float (&to)[4], const float (&from)[4]) const;
        GLint Uniform(const char *name) const { return glGetUniformLocation(program_, name); }
        void Delete();

    private:
        GLuint program_ = 0;
        GLint matrix_ = -1, offset_ = -1, to_ = -1, from_ = -1;
    };

    extern const char *const kVideoFragment;   // the decoder's frame, an external texture
    extern const char *const kPictureFragment; // an ordinary texture
    constexpr float kWhole[4] = {0, 0, 1, 1};

} // namespace pad
