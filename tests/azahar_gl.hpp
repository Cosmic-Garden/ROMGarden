// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>
#include <vector>

// Azahar owns GL state. Keep the visible SDL renderer independent so window
// changes, the controls overlay and touch mapping work with both backends.
struct PreviewGL {
    SDL_Window* surface{};
    SDL_GLContext context{};
    GLuint target{}, color{};
    PFNGLBINDFRAMEBUFFERPROC bind{};
    PFNGLBINDBUFFERPROC bindBuffer{};
    std::vector<Uint32> pixels;

    void close() {
        if (context) SDL_GL_DestroyContext(context);
        if (surface) SDL_DestroyWindow(surface);
        context = nullptr;
        surface = nullptr;
        target = 0;
    }
    bool open() {
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION,4);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION,3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,SDL_GL_CONTEXT_PROFILE_CORE);
        surface = SDL_CreateWindow("3DS graphics",400,480,SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
        if (!surface || !(context = SDL_GL_CreateContext(surface))) return false;
        bind = reinterpret_cast<PFNGLBINDFRAMEBUFFERPROC>(SDL_GL_GetProcAddress("glBindFramebuffer"));
        bindBuffer = reinterpret_cast<PFNGLBINDBUFFERPROC>(SDL_GL_GetProcAddress("glBindBuffer"));
        auto gen = reinterpret_cast<PFNGLGENFRAMEBUFFERSPROC>(SDL_GL_GetProcAddress("glGenFramebuffers"));
        auto attach = reinterpret_cast<PFNGLFRAMEBUFFERTEXTURE2DPROC>(SDL_GL_GetProcAddress("glFramebufferTexture2D"));
        auto status = reinterpret_cast<PFNGLCHECKFRAMEBUFFERSTATUSPROC>(SDL_GL_GetProcAddress("glCheckFramebufferStatus"));
        if (!bind || !bindBuffer || !gen || !attach || !status) return false;
        SDL_GL_SetSwapInterval(0);
        gen(1,&target);
        bind(GL_FRAMEBUFFER,target);
        glGenTextures(1,&color);
        glBindTexture(GL_TEXTURE_2D,color);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,400,480,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
        attach(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,color,0);
        const bool complete = status(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
        glBindTexture(GL_TEXTURE_2D,0);
        bind(GL_FRAMEBUFFER,0);
        pixels.resize(400*480);
        return complete;
    }
    const void* read() {
        GLint old{}, buffer{}, stride{};
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&old);
        glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING,&buffer);
        glGetIntegerv(GL_PACK_ROW_LENGTH,&stride);
        bind(GL_READ_FRAMEBUFFER,target);
        bindBuffer(GL_PIXEL_PACK_BUFFER,0);
        glPixelStorei(GL_PACK_ROW_LENGTH,0);
        glReadPixels(0,0,400,480,GL_BGRA,GL_UNSIGNED_BYTE,pixels.data());
        glPixelStorei(GL_PACK_ROW_LENGTH,stride);
        bindBuffer(GL_PIXEL_PACK_BUFFER,buffer);
        bind(GL_READ_FRAMEBUFFER,old);
        return pixels.data();
    }
};
