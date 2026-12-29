// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "gl_program.h"
#include "log.h"

namespace pad
{
    namespace
    {

        // A quad from gl_VertexID alone: no vertex buffer to set up or bind per frame.
        constexpr const char *kQuadVertex = R"(#version 310 es
uniform highp mat2 turn;
uniform highp vec2 turnOffset;
uniform highp vec4 to;
uniform highp vec4 from;
layout(location = 0) out highp vec4 in_TEXCOORD0;
void main() {
    vec2 corner = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1));
    in_TEXCOORD0 = vec4(from.xy + corner * from.zw, 0.0, 0.0);
    gl_Position = vec4((turn * (to.xy + corner * to.zw) + turnOffset) * 2.0 - 1.0, 0.0, 1.0);
}
)";

        GLuint Compile(GLenum type, const char *source)
        {
            const GLuint shader = glCreateShader(type);
            glShaderSource(shader, 1, &source, nullptr);
            glCompileShader(shader);
            GLint compiled = 0;
            glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
            if (compiled)
                return shader;
            char reason[512] = "";
            glGetShaderInfoLog(shader, sizeof(reason), nullptr, reason);
            PAD_LOGW("shader: %s", reason);
            glDeleteShader(shader);
            return 0;
        }

    } // namespace

    const char *const kVideoFragment = R"(#version 310 es
#extension GL_OES_EGL_image_external_essl3 : require
precision mediump float;
uniform samplerExternalOES frame;
layout(location = 0) in highp vec4 in_TEXCOORD0;
layout(location = 0) out vec4 color;
void main() { color = vec4(texture(frame, in_TEXCOORD0.xy).rgb, 1.0); }
)";

    const char *const kPictureFragment = R"(#version 310 es
precision mediump float;
uniform sampler2D picture;
layout(location = 0) in highp vec4 in_TEXCOORD0;
layout(location = 0) out vec4 color;
void main() { color = vec4(texture(picture, in_TEXCOORD0.xy).rgb, 1.0); }
)";

    bool QuadProgram::Link(const char *fragmentSource)
    {
        const GLuint vertex = Compile(GL_VERTEX_SHADER, kQuadVertex), fragment = Compile(GL_FRAGMENT_SHADER, fragmentSource);
        GLint linked = 0;
        if (vertex && fragment)
        {
            program_ = glCreateProgram();
            glAttachShader(program_, vertex);
            glAttachShader(program_, fragment);
            glLinkProgram(program_);
            glGetProgramiv(program_, GL_LINK_STATUS, &linked);
        }
        glDeleteShader(vertex);
        glDeleteShader(fragment);
        matrix_ = Uniform("turn");
        offset_ = Uniform("turnOffset");
        to_ = Uniform("to");
        from_ = Uniform("from");
        return linked != 0;
    }

    void QuadProgram::Draw(const Turn &turn, const float (&to)[4], const float (&from)[4]) const
    {
        glUniformMatrix2fv(matrix_, 1, GL_FALSE, turn.place.matrix);
        glUniform2fv(offset_, 1, turn.place.offset);
        glUniform4fv(to_, 1, to);
        glUniform4fv(from_, 1, from);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }

    void QuadProgram::Delete()
    {
        if (program_)
            glDeleteProgram(program_);
        program_ = 0;
    }

} // namespace pad
