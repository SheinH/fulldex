/*
 * host/fdx_sdl/SDL.h -- the part of SDL2's renderer that FullDex's GPU
 * compositor (FullDex frontend/gpucompose.h) draws with, made with OpenGL,
 * for the native build, which has an OpenGL context and no SDL renderer.
 * host/fdx_view.cpp includes gpucompose.h with this folder first on the
 * include path, so its #include <SDL.h> finds this.
 *
 * Textures hold ARGB8888 words (SDL's layout: bytes B G R A in memory),
 * uploaded as they are and swizzled in the shader; a texture made around
 * another renderer's texture (FdxSdl_WrapTexture: the native build's world)
 * is RGBA, premultiplied, and upside down (an OpenGL framebuffer's).  A
 * render target is a texture with a framebuffer, drawn into the right way
 * up for its texture, so it samples like an uploaded one.  Everything is
 * drawn as quads with one small program.
 *
 * The OpenGL functions come from fdx_gl_proc (host/fdx_view.cpp: SDL's or
 * EGL's loader).  The caller saves and restores the context's state around
 * a frame's drawing (FdxSdl_Begin / FdxSdl_End).
 */
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

extern "C" void* fdx_gl_proc(const char* name);

/* ------------------------------------------------------------------ */
/* The OpenGL used here                                                */
/* ------------------------------------------------------------------ */

namespace fdxgl {
typedef unsigned int GLenum;
typedef unsigned int GLuint;
typedef int GLint;
typedef int GLsizei;
typedef unsigned char GLboolean;
typedef float GLfloat;
typedef char GLchar;
typedef unsigned int GLbitfield;

enum : GLenum {
    TEXTURE_2D = 0x0DE1, TEXTURE0 = 0x84C0, RGBA = 0x1908, RGBA8 = 0x8058, UNSIGNED_BYTE = 0x1401,
    TEXTURE_MIN_FILTER = 0x2801, TEXTURE_MAG_FILTER = 0x2800, NEAREST = 0x2600, LINEAR = 0x2601,
    TEXTURE_WRAP_S = 0x2802, TEXTURE_WRAP_T = 0x2803, CLAMP_TO_EDGE = 0x812F,
    BLEND = 0x0BE2, ONE = 1, ZERO = 0, SRC_ALPHA = 0x0302, ONE_MINUS_SRC_ALPHA = 0x0303, FUNC_ADD = 0x8006,
    FRAMEBUFFER = 0x8D40, DRAW_FRAMEBUFFER = 0x8CA9, READ_FRAMEBUFFER = 0x8CA8, COLOR_ATTACHMENT0 = 0x8CE0,
    TRIANGLE_STRIP = 0x0005, TRIANGLES = 0x0004, VERTEX_SHADER = 0x8B31, FRAGMENT_SHADER = 0x8B30, COMPILE_STATUS = 0x8B81,
    LINK_STATUS = 0x8B82, UNPACK_ALIGNMENT = 0x0CF5, UNPACK_ROW_LENGTH = 0x0CF2, COLOR_BUFFER_BIT = 0x4000,
    CURRENT_PROGRAM = 0x8B8D, VERTEX_ARRAY_BINDING = 0x85B5, ARRAY_BUFFER_BINDING = 0x8894, ARRAY_BUFFER = 0x8892,
    ACTIVE_TEXTURE = 0x84E0, TEXTURE_BINDING_2D = 0x8069, DRAW_FRAMEBUFFER_BINDING = 0x8CA6,
    READ_FRAMEBUFFER_BINDING = 0x8CAA, VIEWPORT = 0x0BA2, DEPTH_TEST = 0x0B71, CULL_FACE = 0x0B44,
    SCISSOR_TEST = 0x0C11, STENCIL_TEST = 0x0B90, VERSION = 0x1F02, BLEND_SRC_RGB = 0x80C9,
    BLEND_DST_RGB = 0x80C8, BLEND_SRC_ALPHA = 0x80CB, BLEND_DST_ALPHA = 0x80CA, BLEND_EQUATION_RGB = 0x8009,
    BLEND_EQUATION_ALPHA = 0x883D, COLOR_WRITEMASK = 0x0C23, UNPACK_BUFFER_BINDING = 0x88EF,
    PIXEL_UNPACK_BUFFER = 0x88EC, SAMPLER_BINDING = 0x8919,
};

struct Api {
#define FDXGL_FN(ret, name, args) ret (*name) args = nullptr;
#include "fdx_gl_list.h"
#undef FDXGL_FN
    bool loaded = false, ok = false;
    bool Load()
    {
        if (loaded) return ok;
        loaded = true;
        ok = true;
#define FDXGL_FN(ret, name, args) \
    if (!(name = (ret (*) args)fdx_gl_proc("gl" #name))) { fprintf(stderr, "[fdx-view] no gl%s\n", #name); ok = false; }
#include "fdx_gl_list.h"
#undef FDXGL_FN
        return ok;
    }
};
inline Api& gl()
{
    static Api a;
    return a;
}
} // namespace fdxgl

/* ------------------------------------------------------------------ */
/* SDL's types                                                         */
/* ------------------------------------------------------------------ */

typedef uint32_t Uint32;
typedef uint8_t Uint8;
struct SDL_Rect { int x, y, w, h; };
struct SDL_FRect { float x, y, w, h; };
struct SDL_Point { int x, y; };
typedef int SDL_BlendMode;
enum : int { SDL_BLENDMODE_NONE = 0, SDL_BLENDMODE_BLEND = 1, SDL_BLENDMODE_ADD = 2, SDL_BLENDMODE_MOD = 4,
             SDL_BLENDMODE_INVALID = 0x7FFFFFFF };
typedef int SDL_BlendFactor;
enum : int { SDL_BLENDFACTOR_ZERO = 1, SDL_BLENDFACTOR_ONE = 2, SDL_BLENDFACTOR_SRC_COLOR = 3,
             SDL_BLENDFACTOR_ONE_MINUS_SRC_COLOR = 4, SDL_BLENDFACTOR_SRC_ALPHA = 5,
             SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA = 6 };
typedef int SDL_BlendOperation;
enum : int { SDL_BLENDOPERATION_ADD = 1 };
typedef int SDL_ScaleMode;
enum : int { SDL_ScaleModeNearest = 0, SDL_ScaleModeLinear = 1, SDL_ScaleModeBest = 2 };
typedef int SDL_RendererFlip;
enum : int { SDL_FLIP_NONE = 0, SDL_FLIP_HORIZONTAL = 1, SDL_FLIP_VERTICAL = 2 };
enum : Uint32 { SDL_PIXELFORMAT_ARGB8888 = 0x16362004u };
enum : int { SDL_TEXTUREACCESS_STATIC = 0, SDL_TEXTUREACCESS_STREAMING = 1, SDL_TEXTUREACCESS_TARGET = 2 };

struct SDL_Texture
{
    fdxgl::GLuint tex = 0, fbo = 0;
    int w = 0, h = 0;
    bool own = true;          // made here (else wrapped: not deleted)
    bool swizzle = true;      // ARGB words (else RGBA bytes)
    bool flipV = false;       // stored upside down
    bool premul = false;      // colours premultiplied (wrapped)
    bool isTarget = false;    // a render target (its framebuffer made with it)
    int filter = -1;          // the filter last set on the texture object
    SDL_ScaleMode scale = SDL_ScaleModeLinear;
    SDL_BlendMode blend = SDL_BLENDMODE_NONE;
    Uint8 mod[3] = { 255, 255, 255 };
};

struct SDL_Renderer
{
    int outW = 0, outH = 0;            // the window (the default framebuffer)
    fdxgl::GLuint windowFbo = 0;
    SDL_Texture* target = nullptr;
    Uint8 color[4] = { 0, 0, 0, 255 };
    SDL_BlendMode drawBlend = SDL_BLENDMODE_NONE;
    fdxgl::GLuint prog = 0, vao = 0;
    fdxgl::GLint uRect = -1, uUV = -1, uMode = -1, uColor = -1, uMod = -1, uTex = -1;
    fdxgl::GLuint fillProg = 0; // (many filled rectangles in one draw: DoFill)
    fdxgl::GLint uFillRects = -1, uFillColor = -1;
    bool failed = false;
    bool clipOn = false;           // SDL_RenderSetClipRect
    SDL_Rect clip = { 0, 0, 0, 0 };
};

/* ------------------------------------------------------------------ */
/* The program                                                         */
/* ------------------------------------------------------------------ */

namespace fdxsdl {
inline fdxgl::GLuint Compile(fdxgl::GLenum type, const char* src)
{
    auto& g = fdxgl::gl();
    const fdxgl::GLuint s = g.CreateShader(type);
    g.ShaderSource(s, 1, &src, nullptr);
    g.CompileShader(s);
    fdxgl::GLint ok = 0;
    g.GetShaderiv(s, fdxgl::COMPILE_STATUS, &ok);
    if (!ok)
    {
        char log[1024] = {};
        g.GetShaderInfoLog(s, sizeof log, nullptr, log);
        fprintf(stderr, "[fdx-view] shader: %s\n", log);
    }
    return s;
}

enum { FILL_BATCH = 128 };
inline bool Setup(SDL_Renderer* r)
{
    if (r->prog || r->failed) return !r->failed;
    auto& g = fdxgl::gl();
    if (!g.Load()) { r->failed = true; return false; }
    const char* ver = (const char*)g.GetString(fdxgl::VERSION);
    const bool es = ver && strstr(ver, "OpenGL ES");
    const char* head = es ? "#version 300 es\nprecision highp float;\n" : "#version 330 core\n";
    std::string vs = std::string(head) +
        "uniform vec4 uRect; uniform vec4 uUV; out vec2 vUV;\n"
        "void main() { vec2 c = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1));\n"
        "  vUV = uUV.xy + c * uUV.zw;\n"
        "  gl_Position = vec4(uRect.xy + c * uRect.zw, 0.0, 1.0); }\n";
    // uMode 0: a colour; 1: an ARGB texture; 2: an RGBA texture.
    std::string fs = std::string(head) +
        "uniform int uMode; uniform vec4 uColor; uniform vec3 uMod; uniform sampler2D uTex; in vec2 vUV; out vec4 o;\n"
        "void main() { if (uMode == 0) { o = uColor; return; }\n"
        "  vec4 t = texture(uTex, vUV); if (uMode == 1) t = t.bgra;\n"
        "  o = vec4(t.rgb * uMod, t.a); }\n";
    r->prog = g.CreateProgram();
    g.AttachShader(r->prog, Compile(fdxgl::VERTEX_SHADER, vs.c_str()));
    g.AttachShader(r->prog, Compile(fdxgl::FRAGMENT_SHADER, fs.c_str()));
    g.LinkProgram(r->prog);
    fdxgl::GLint ok = 0;
    g.GetProgramiv(r->prog, fdxgl::LINK_STATUS, &ok);
    if (!ok) { fprintf(stderr, "[fdx-view] the compositor's program did not link\n"); r->failed = true; return false; }
    r->uRect = g.GetUniformLocation(r->prog, "uRect");
    r->uUV = g.GetUniformLocation(r->prog, "uUV");
    r->uMode = g.GetUniformLocation(r->prog, "uMode");
    r->uColor = g.GetUniformLocation(r->prog, "uColor");
    r->uMod = g.GetUniformLocation(r->prog, "uMod");
    r->uTex = g.GetUniformLocation(r->prog, "uTex");
    g.GenVertexArrays(1, &r->vao);
    // Filled rectangles, FILL_BATCH to a draw: six vertices each, its rectangle read from an array by the vertex's
    // number. (A rounded outline is a rectangle for each of its rows: a battle's command panel has 1,600 of them a
    // frame, and a draw call for each cost the Air X's graphics chip most of that frame.)
    std::string bvs = std::string(head) +
        "uniform vec4 uRects[" + std::to_string(FILL_BATCH) + "];\n"
        "void main() { int k = gl_VertexID % 6; vec4 q = uRects[gl_VertexID / 6];\n"
        "  vec2 c = vec2((k == 1 || k >= 4) ? 1.0 : 0.0, (k >= 2 && k != 4) ? 1.0 : 0.0);\n"
        "  gl_Position = vec4(q.xy + c * q.zw, 0.0, 1.0); }\n";
    std::string bfs = std::string(head) + "uniform vec4 uColor; out vec4 o;\nvoid main() { o = uColor; }\n";
    r->fillProg = g.CreateProgram();
    g.AttachShader(r->fillProg, Compile(fdxgl::VERTEX_SHADER, bvs.c_str()));
    g.AttachShader(r->fillProg, Compile(fdxgl::FRAGMENT_SHADER, bfs.c_str()));
    g.LinkProgram(r->fillProg);
    g.GetProgramiv(r->fillProg, fdxgl::LINK_STATUS, &ok);
    if (ok)
    {
        r->uFillRects = g.GetUniformLocation(r->fillProg, "uRects");
        r->uFillColor = g.GetUniformLocation(r->fillProg, "uColor");
    }
    else
    {
        fprintf(stderr, "[fdx-view] the rectangles' program did not link: one draw for each\n");
        r->fillProg = 0;
    }
    return true;
}

// The blend modes: NONE, BLEND, ADD, MOD, or a custom one (SDL_ComposeCustomBlendMode: the factors
// packed as SDL2 does, src colour bits 0-3, dst colour 4-7, colour op 8-11, src alpha 16-19, dst
// alpha 20-23, alpha op 24-27).
inline fdxgl::GLenum Factor(int f)
{
    switch (f)
    {
    case SDL_BLENDFACTOR_ZERO: return fdxgl::ZERO;
    case SDL_BLENDFACTOR_ONE: return fdxgl::ONE;
    case SDL_BLENDFACTOR_SRC_ALPHA: return fdxgl::SRC_ALPHA;
    case SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA: return fdxgl::ONE_MINUS_SRC_ALPHA;
    case SDL_BLENDFACTOR_SRC_COLOR: return 0x0300;
    case SDL_BLENDFACTOR_ONE_MINUS_SRC_COLOR: return 0x0301;
    }
    return fdxgl::ONE;
}

inline void Blend(SDL_BlendMode m, bool premulSource)
{
    auto& g = fdxgl::gl();
    if (m == SDL_BLENDMODE_NONE) { g.Disable(fdxgl::BLEND); return; }
    g.Enable(fdxgl::BLEND);
    g.BlendEquation(fdxgl::FUNC_ADD);
    if (m == SDL_BLENDMODE_BLEND)
        g.BlendFuncSeparate(premulSource ? fdxgl::ONE : fdxgl::SRC_ALPHA, fdxgl::ONE_MINUS_SRC_ALPHA, fdxgl::ONE,
            fdxgl::ONE_MINUS_SRC_ALPHA);
    else if (m == SDL_BLENDMODE_ADD)
        g.BlendFuncSeparate(fdxgl::SRC_ALPHA, fdxgl::ONE, fdxgl::ZERO, fdxgl::ONE);
    else if (m == SDL_BLENDMODE_MOD)
        g.BlendFuncSeparate(fdxgl::ZERO, 0x0300, fdxgl::ZERO, fdxgl::ONE);
    else
        g.BlendFuncSeparate(Factor(m & 15), Factor((m >> 4) & 15), Factor((m >> 16) & 15), Factor((m >> 20) & 15));
}

// Binds what is drawn into and returns its size (tgt: the render target as it was when the
// call was made, or nullptr: the window).
inline void Target(SDL_Renderer* r, SDL_Texture* tgt, int& w, int& h)
{
    auto& g = fdxgl::gl();
    if (tgt)
    {
        g.BindFramebuffer(fdxgl::FRAMEBUFFER, tgt->fbo);
        w = tgt->w;
        h = tgt->h;
    }
    else
    {
        g.BindFramebuffer(fdxgl::FRAMEBUFFER, r->windowFbo);
        w = r->outW;
        h = r->outH;
    }
    g.Viewport(0, 0, w, h);
}

// The rectangle in clip space: top-down in the window; in a target, the right way up for sampling
// (its first row at the texture's v = 0).
inline void Rect(SDL_Renderer* r, bool target, float x, float y, float rw, float rh, int w, int h)
{
    auto& g = fdxgl::gl();
    const float x0 = 2 * x / w - 1, sx = 2 * rw / w;
    if (target)
        g.Uniform4f(r->uRect, x0, 2 * y / h - 1, sx, 2 * rh / h);
    else
        g.Uniform4f(r->uRect, x0, 1 - 2 * y / h, sx, -2 * rh / h);
}

// RECORDING (host/fdx_view.cpp's view thread): while a thread has a Rec set, the functions below
// do not draw: they note what to do, with the state as it is then, and the thread whose OpenGL
// context it is does it later (Replay), in order. A texture's own settings (blend, scale, colour)
// are taken when it is drawn; its OpenGL objects are made and filled at the replay.
struct Cmd { bool once; std::function<void()> fn; };
struct Rec { std::vector<Cmd> cmds; };
inline thread_local Rec* g_rec = nullptr;
inline void Push(bool once, std::function<void()> fn) { g_rec->cmds.push_back({ once, std::move(fn) }); }
// again: a list drawn once more (no newer one ready): only its drawing, not its uploads.
inline void Replay(const Rec& rec, bool again)
{
    for (const Cmd& c : rec.cmds)
        if (!again || !c.once) c.fn();
}

// A texture as it is when a draw is asked for.
struct TexSnap
{
    SDL_Texture* t;
    fdxgl::GLuint tex; // (a wrapped texture's: its own may not be made yet)
    int w, h;
    bool own, swizzle, flipV, premul;
    SDL_ScaleMode scale;
    SDL_BlendMode blend;
    Uint8 mod[3];
};
inline TexSnap Snap(SDL_Texture* t)
{
    TexSnap s;
    s.t = t; s.tex = t->tex; s.w = t->w; s.h = t->h; s.own = t->own; s.swizzle = t->swizzle; s.flipV = t->flipV;
    s.premul = t->premul; s.scale = t->scale; s.blend = t->blend;
    s.mod[0] = t->mod[0]; s.mod[1] = t->mod[1]; s.mod[2] = t->mod[2];
    return s;
}

inline void DoCreate(SDL_Renderer* r, SDL_Texture* t)
{
    if (!Setup(r) || t->tex) return;
    auto& g = fdxgl::gl();
    g.GenTextures(1, &t->tex);
    g.ActiveTexture(fdxgl::TEXTURE0);
    g.BindTexture(fdxgl::TEXTURE_2D, t->tex);
    g.TexImage2D(fdxgl::TEXTURE_2D, 0, fdxgl::RGBA8, t->w, t->h, 0, fdxgl::RGBA, fdxgl::UNSIGNED_BYTE, nullptr);
    g.TexParameteri(fdxgl::TEXTURE_2D, fdxgl::TEXTURE_WRAP_S, fdxgl::CLAMP_TO_EDGE);
    g.TexParameteri(fdxgl::TEXTURE_2D, fdxgl::TEXTURE_WRAP_T, fdxgl::CLAMP_TO_EDGE);
    g.TexParameteri(fdxgl::TEXTURE_2D, fdxgl::TEXTURE_MIN_FILTER, fdxgl::LINEAR);
    g.TexParameteri(fdxgl::TEXTURE_2D, fdxgl::TEXTURE_MAG_FILTER, fdxgl::LINEAR);
    t->filter = 1;
    if (t->isTarget)
    {
        g.GenFramebuffers(1, &t->fbo);
        g.BindFramebuffer(fdxgl::FRAMEBUFFER, t->fbo);
        g.FramebufferTexture2D(fdxgl::FRAMEBUFFER, fdxgl::COLOR_ATTACHMENT0, fdxgl::TEXTURE_2D, t->tex, 0);
    }
}

inline void DoDestroy(SDL_Texture* t)
{
    auto& g = fdxgl::gl();
    if (t->own)
    {
        if (t->fbo) g.DeleteFramebuffers(1, &t->fbo);
        if (t->tex) g.DeleteTextures(1, &t->tex);
    }
    delete t;
}

inline void DoUpdate(SDL_Texture* t, int x, int y, int w, int h, const void* pixels, int pitch)
{
    if (!t->tex) return;
    auto& g = fdxgl::gl();
    g.ActiveTexture(fdxgl::TEXTURE0);
    g.BindTexture(fdxgl::TEXTURE_2D, t->tex);
    g.PixelStorei(fdxgl::UNPACK_ALIGNMENT, 4);
    g.PixelStorei(fdxgl::UNPACK_ROW_LENGTH, pitch / 4);
    g.TexSubImage2D(fdxgl::TEXTURE_2D, 0, x, y, w, h, fdxgl::RGBA, fdxgl::UNSIGNED_BYTE, pixels);
    g.PixelStorei(fdxgl::UNPACK_ROW_LENGTH, 0);
}

inline void DoClear(SDL_Renderer* r, SDL_Texture* tgt, const Uint8 c[4])
{
    if (!Setup(r)) return;
    auto& g = fdxgl::gl();
    int w, h;
    Target(r, tgt, w, h);
    g.ClearColor(c[0] / 255.0f, c[1] / 255.0f, c[2] / 255.0f, c[3] / 255.0f);
    g.Clear(fdxgl::COLOR_BUFFER_BIT);
}

inline void DoFill(SDL_Renderer* r, SDL_Texture* tgt, const Uint8 c[4], SDL_BlendMode m, const SDL_FRect* rects, int n)
{
    if (!Setup(r)) return;
    auto& g = fdxgl::gl();
    int w, h;
    Target(r, tgt, w, h);
    if (n > 1 && r->fillProg)
    {
        g.UseProgram(r->fillProg);
        g.BindVertexArray(r->vao);
        g.Uniform4f(r->uFillColor, c[0] / 255.0f, c[1] / 255.0f, c[2] / 255.0f, c[3] / 255.0f);
        Blend(m, false);
        float q[FILL_BATCH * 4];
        for (int i = 0; i < n;)
        {
            const int k = std::min(n - i, (int)FILL_BATCH);
            for (int j = 0; j < k; j++, i++)
            {
                // (Rect's clip-space rectangle: top-down in the window, the right way up in a target.)
                const SDL_FRect& a = rects[i];
                q[j * 4] = 2 * a.x / w - 1;
                q[j * 4 + 2] = 2 * a.w / w;
                q[j * 4 + 1] = tgt ? 2 * a.y / h - 1 : 1 - 2 * a.y / h;
                q[j * 4 + 3] = tgt ? 2 * a.h / h : -2 * a.h / h;
            }
            g.Uniform4fv(r->uFillRects, k, q);
            g.DrawArrays(fdxgl::TRIANGLES, 0, k * 6);
        }
        return;
    }
    g.UseProgram(r->prog);
    g.BindVertexArray(r->vao);
    g.Uniform1i(r->uMode, 0);
    g.Uniform4f(r->uColor, c[0] / 255.0f, c[1] / 255.0f, c[2] / 255.0f, c[3] / 255.0f);
    Blend(m, false);
    for (int i = 0; i < n; i++)
    {
        Rect(r, tgt != nullptr, rects[i].x, rects[i].y, rects[i].w, rects[i].h, w, h);
        g.DrawArrays(fdxgl::TRIANGLE_STRIP, 0, 4);
    }
}

inline void DoCopy(SDL_Renderer* r, SDL_Texture* tgt, const TexSnap& s, bool hasSrc, SDL_Rect src, bool hasDst,
    SDL_FRect dst, SDL_RendererFlip flip)
{
    if (!Setup(r)) return;
    const fdxgl::GLuint tex = s.own ? s.t->tex : s.tex;
    if (!tex) return;
    auto& g = fdxgl::gl();
    int w, h;
    Target(r, tgt, w, h);
    g.UseProgram(r->prog);
    g.BindVertexArray(r->vao);
    g.ActiveTexture(fdxgl::TEXTURE0);
    g.BindTexture(fdxgl::TEXTURE_2D, tex);
    g.BindSampler(0, 0);
    const int want = s.scale == SDL_ScaleModeNearest ? 0 : 1;
    if (!s.own || s.t->filter != want)
    {
        const fdxgl::GLint f = want ? fdxgl::LINEAR : fdxgl::NEAREST;
        g.TexParameteri(fdxgl::TEXTURE_2D, fdxgl::TEXTURE_MIN_FILTER, f);
        g.TexParameteri(fdxgl::TEXTURE_2D, fdxgl::TEXTURE_MAG_FILTER, f);
        if (s.own) s.t->filter = want;
    }
    g.Uniform1i(r->uTex, 0);
    g.Uniform1i(r->uMode, s.swizzle ? 1 : 2);
    g.Uniform3f(r->uMod, s.mod[0] / 255.0f, s.mod[1] / 255.0f, s.mod[2] / 255.0f);
    float u0 = 0, v0 = 0, u1 = 1, v1 = 1;
    if (hasSrc)
    {
        u0 = (float)src.x / s.w; u1 = (float)(src.x + src.w) / s.w;
        v0 = (float)src.y / s.h; v1 = (float)(src.y + src.h) / s.h;
    }
    if (s.flipV) { v0 = 1 - v0; v1 = 1 - v1; }
    if (flip & SDL_FLIP_HORIZONTAL) std::swap(u0, u1);
    if (flip & SDL_FLIP_VERTICAL) std::swap(v0, v1);
    g.Uniform4f(r->uUV, u0, v0, u1 - u0, v1 - v0);
    Blend(s.blend, s.premul);
    float x, y, rw, rh;
    if (hasDst) { x = dst.x; y = dst.y; rw = dst.w; rh = dst.h; }
    else { x = 0; y = 0; rw = (float)w; rh = (float)h; }
    Rect(r, tgt != nullptr, x, y, rw, rh, w, h);
    g.DrawArrays(fdxgl::TRIANGLE_STRIP, 0, 4);
}
} // namespace fdxsdl

/* ------------------------------------------------------------------ */
/* The functions                                                       */
/* ------------------------------------------------------------------ */

inline SDL_BlendMode SDL_ComposeCustomBlendMode(SDL_BlendFactor srcColor, SDL_BlendFactor dstColor,
    SDL_BlendOperation colorOp, SDL_BlendFactor srcAlpha, SDL_BlendFactor dstAlpha, SDL_BlendOperation alphaOp)
{
    return (SDL_BlendMode)(srcColor | dstColor << 4 | colorOp << 8 | srcAlpha << 16 | dstAlpha << 20 | alphaOp << 24);
}

inline SDL_Texture* SDL_CreateTexture(SDL_Renderer* r, Uint32, int access, int w, int h)
{
    if (w <= 0 || h <= 0) return nullptr;
    if (fdxsdl::g_rec ? r->failed : !fdxsdl::Setup(r)) return nullptr;
    SDL_Texture* t = new SDL_Texture();
    t->w = w;
    t->h = h;
    t->filter = 1;
    if (access == SDL_TEXTUREACCESS_TARGET)
    {
        t->isTarget = true;
        t->swizzle = false; // (drawn into by the program, which writes RGBA)
    }
    if (fdxsdl::g_rec) fdxsdl::Push(true, [r, t] { fdxsdl::DoCreate(r, t); });
    else fdxsdl::DoCreate(r, t);
    return t;
}

// A texture of another renderer's, RGBA, premultiplied, upside down (the native build's world).
inline SDL_Texture* FdxSdl_WrapTexture(SDL_Texture* reuse, unsigned glTexture, int w, int h)
{
    SDL_Texture* t = reuse ? reuse : new SDL_Texture();
    t->tex = glTexture;
    t->w = w;
    t->h = h;
    t->own = false;
    t->swizzle = false;
    t->flipV = true;
    t->premul = true;
    t->filter = -1;
    return t;
}

inline void SDL_DestroyTexture(SDL_Texture* t)
{
    if (!t) return;
    if (fdxsdl::g_rec) fdxsdl::Push(true, [t] { fdxsdl::DoDestroy(t); });
    else fdxsdl::DoDestroy(t);
}

inline int SDL_UpdateTexture(SDL_Texture* t, const SDL_Rect* rect, const void* pixels, int pitch)
{
    if (!t || !pixels || !t->own) return -1;
    const int x = rect ? rect->x : 0, y = rect ? rect->y : 0, w = rect ? rect->w : t->w, h = rect ? rect->h : t->h;
    if (fdxsdl::g_rec)
    {
        // (The pixels copied: the caller's buffer is used again straight away.)
        auto px = std::make_shared<std::vector<uint32_t>>((size_t)w * h);
        for (int row = 0; row < h; row++)
            memcpy(px->data() + (size_t)row * w, (const uint8_t*)pixels + (size_t)row * pitch, (size_t)w * 4);
        fdxsdl::Push(true, [t, x, y, w, h, px] { fdxsdl::DoUpdate(t, x, y, w, h, px->data(), w * 4); });
        return 0;
    }
    fdxsdl::DoUpdate(t, x, y, w, h, pixels, pitch);
    return 0;
}

inline int SDL_SetTextureBlendMode(SDL_Texture* t, SDL_BlendMode m) { if (!t) return -1; t->blend = m; return 0; }
inline int SDL_GetTextureBlendMode(SDL_Texture* t, SDL_BlendMode* m) { if (!t) return -1; *m = t->blend; return 0; }
inline int SDL_SetTextureScaleMode(SDL_Texture* t, SDL_ScaleMode m) { if (!t) return -1; t->scale = m; return 0; }
inline int SDL_SetTextureColorMod(SDL_Texture* t, Uint8 r, Uint8 g, Uint8 b)
{
    if (!t) return -1;
    t->mod[0] = r; t->mod[1] = g; t->mod[2] = b;
    return 0;
}
inline int SDL_QueryTexture(SDL_Texture* t, Uint32* format, int* access, int* w, int* h)
{
    if (!t) return -1;
    if (format) *format = SDL_PIXELFORMAT_ARGB8888;
    if (access) *access = t->isTarget ? SDL_TEXTUREACCESS_TARGET : SDL_TEXTUREACCESS_STREAMING;
    if (w) *w = t->w;
    if (h) *h = t->h;
    return 0;
}

inline bool SDL_RenderTargetSupported(SDL_Renderer*) { return true; }
inline SDL_Texture* SDL_GetRenderTarget(SDL_Renderer* r) { return r->target; }
inline int SDL_SetRenderTarget(SDL_Renderer* r, SDL_Texture* t)
{
    if (t && !t->isTarget) return -1;
    r->target = t;
    return 0;
}

inline int SDL_SetRenderDrawColor(SDL_Renderer* r, Uint8 cr, Uint8 cg, Uint8 cb, Uint8 ca)
{
    r->color[0] = cr; r->color[1] = cg; r->color[2] = cb; r->color[3] = ca;
    return 0;
}
inline int SDL_SetRenderDrawBlendMode(SDL_Renderer* r, SDL_BlendMode m) { r->drawBlend = m; return 0; }

inline int SDL_RenderClear(SDL_Renderer* r)
{
    if (r->failed) return -1;
    if (fdxsdl::g_rec)
    {
        SDL_Texture* tgt = r->target;
        const std::array<Uint8, 4> c = { r->color[0], r->color[1], r->color[2], r->color[3] };
        fdxsdl::Push(false, [r, tgt, c] { fdxsdl::DoClear(r, tgt, c.data()); });
        return 0;
    }
    fdxsdl::DoClear(r, r->target, r->color);
    return r->failed ? -1 : 0;
}

inline int SDL_RenderFillRectsF(SDL_Renderer* r, const SDL_FRect* rects, int n)
{
    if (r->failed) return -1;
    if (fdxsdl::g_rec)
    {
        SDL_Texture* tgt = r->target;
        const std::array<Uint8, 4> c = { r->color[0], r->color[1], r->color[2], r->color[3] };
        const SDL_BlendMode m = r->drawBlend;
        auto v = std::make_shared<std::vector<SDL_FRect>>(rects, rects + n);
        fdxsdl::Push(false, [r, tgt, c, m, v] { fdxsdl::DoFill(r, tgt, c.data(), m, v->data(), (int)v->size()); });
        return 0;
    }
    fdxsdl::DoFill(r, r->target, r->color, r->drawBlend, rects, n);
    return r->failed ? -1 : 0;
}
inline int SDL_RenderFillRects(SDL_Renderer* r, const SDL_Rect* rects, int n)
{
    std::vector<SDL_FRect> f((size_t)n);
    for (int i = 0; i < n; i++) f[i] = { (float)rects[i].x, (float)rects[i].y, (float)rects[i].w, (float)rects[i].h };
    return SDL_RenderFillRectsF(r, f.data(), n);
}
inline int SDL_RenderFillRect(SDL_Renderer* r, const SDL_Rect* rect)
{
    int w, h;
    if (rect) return SDL_RenderFillRects(r, rect, 1);
    if (r->target) { w = r->target->w; h = r->target->h; } else { w = r->outW; h = r->outH; }
    const SDL_Rect all = { 0, 0, w, h };
    return SDL_RenderFillRects(r, &all, 1);
}

namespace fdxsdl {
// A copy cut to the renderer's clip rectangle: its source cut in step. False when nothing is left.
inline bool Clip(SDL_Renderer* r, SDL_Texture* t, bool hasSrc, SDL_Rect& src, bool hasDst, SDL_FRect& dst)
{
    if (!hasSrc) src = { 0, 0, t->w, t->h };
    if (!hasDst)
    {
        const int w = r->target ? r->target->w : r->outW, h = r->target ? r->target->h : r->outH;
        dst = { 0, 0, (float)w, (float)h };
    }
    const float cx0 = (float)r->clip.x, cy0 = (float)r->clip.y, cx1 = cx0 + r->clip.w, cy1 = cy0 + r->clip.h;
    const float x0 = std::max(dst.x, cx0), y0 = std::max(dst.y, cy0);
    const float x1 = std::min(dst.x + dst.w, cx1), y1 = std::min(dst.y + dst.h, cy1);
    if (x1 <= x0 || y1 <= y0 || dst.w <= 0 || dst.h <= 0) return false;
    const float kx = src.w / dst.w, ky = src.h / dst.h;
    SDL_Rect s2 = { (int)std::lround(src.x + (x0 - dst.x) * kx), (int)std::lround(src.y + (y0 - dst.y) * ky), 0, 0 };
    s2.w = std::max(1, (int)std::lround((x1 - x0) * kx));
    s2.h = std::max(1, (int)std::lround((y1 - y0) * ky));
    src = s2;
    dst = { x0, y0, x1 - x0, y1 - y0 };
    return true;
}
}
inline int SDL_RenderSetClipRect(SDL_Renderer* r, const SDL_Rect* rect)
{
    r->clipOn = rect != nullptr;
    if (rect) r->clip = *rect;
    return 0;
}
// (gpucompose.h binds a texture another context drew into, so that the draw sees it; nothing to do here.)
inline int SDL_GL_BindTexture(SDL_Texture*, float*, float*) { return 0; }
inline int SDL_GL_UnbindTexture(SDL_Texture*) { return 0; }

inline int SDL_RenderCopyExF(SDL_Renderer* r, SDL_Texture* t, const SDL_Rect* src, const SDL_FRect* dst, double,
    const SDL_Point*, SDL_RendererFlip flip)
{
    if (!t || r->failed) return -1;
    const fdxsdl::TexSnap s = fdxsdl::Snap(t);
    const SDL_Rect sr = src ? *src : SDL_Rect { 0, 0, 0, 0 };
    const SDL_FRect dr = dst ? *dst : SDL_FRect { 0, 0, 0, 0 };
    bool hasSrc = src != nullptr, hasDst = dst != nullptr;
    SDL_Rect sr2 = sr; SDL_FRect dr2 = dr;
    if (r->clipOn && !fdxsdl::Clip(r, t, hasSrc, sr2, hasDst, dr2)) return 0;
    if (r->clipOn) { hasSrc = hasDst = true; }
    SDL_Texture* tgt = r->target;
    if (fdxsdl::g_rec)
    {
        fdxsdl::Push(false, [r, tgt, s, hasSrc, sr2, hasDst, dr2, flip] { fdxsdl::DoCopy(r, tgt, s, hasSrc, sr2, hasDst, dr2, flip); });
        return 0;
    }
    fdxsdl::DoCopy(r, tgt, s, hasSrc, sr2, hasDst, dr2, flip);
    return r->failed ? -1 : 0;
}
inline int SDL_RenderCopyF(SDL_Renderer* r, SDL_Texture* t, const SDL_Rect* src, const SDL_FRect* dst)
{
    return SDL_RenderCopyExF(r, t, src, dst, 0.0, nullptr, SDL_FLIP_NONE);
}
inline int SDL_RenderCopyEx(SDL_Renderer* r, SDL_Texture* t, const SDL_Rect* src, const SDL_Rect* dst, double a,
    const SDL_Point* c, SDL_RendererFlip flip)
{
    if (!dst) return SDL_RenderCopyExF(r, t, src, nullptr, a, c, flip);
    const SDL_FRect f = { (float)dst->x, (float)dst->y, (float)dst->w, (float)dst->h };
    return SDL_RenderCopyExF(r, t, src, &f, a, c, flip);
}
inline int SDL_RenderCopy(SDL_Renderer* r, SDL_Texture* t, const SDL_Rect* src, const SDL_Rect* dst)
{
    return SDL_RenderCopyEx(r, t, src, dst, 0.0, nullptr, SDL_FLIP_NONE);
}

// The OpenGL state eidos keeps, saved before drawing over its frame and put back after.
struct FdxGlState
{
    fdxgl::GLint prog, vao, abuf, tex, atex, dfb, rfb, vp[4], sampler;
    fdxgl::GLint bsrc, bdst, bsrca, bdsta, beq, beqa;
    fdxgl::GLboolean blend, depth, cull, scis, sten;
    void Save()
    {
        auto& g = fdxgl::gl();
        g.GetIntegerv(fdxgl::CURRENT_PROGRAM, &prog);
        g.GetIntegerv(fdxgl::VERTEX_ARRAY_BINDING, &vao);
        g.GetIntegerv(fdxgl::ARRAY_BUFFER_BINDING, &abuf);
        g.GetIntegerv(fdxgl::ACTIVE_TEXTURE, &atex);
        g.ActiveTexture(fdxgl::TEXTURE0);
        g.GetIntegerv(fdxgl::TEXTURE_BINDING_2D, &tex);
        g.GetIntegerv(fdxgl::SAMPLER_BINDING, &sampler);
        g.GetIntegerv(fdxgl::DRAW_FRAMEBUFFER_BINDING, &dfb);
        g.GetIntegerv(fdxgl::READ_FRAMEBUFFER_BINDING, &rfb);
        g.GetIntegerv(fdxgl::VIEWPORT, vp);
        g.GetIntegerv(fdxgl::BLEND_SRC_RGB, &bsrc);
        g.GetIntegerv(fdxgl::BLEND_DST_RGB, &bdst);
        g.GetIntegerv(fdxgl::BLEND_SRC_ALPHA, &bsrca);
        g.GetIntegerv(fdxgl::BLEND_DST_ALPHA, &bdsta);
        g.GetIntegerv(fdxgl::BLEND_EQUATION_RGB, &beq);
        g.GetIntegerv(fdxgl::BLEND_EQUATION_ALPHA, &beqa);
        blend = g.IsEnabled(fdxgl::BLEND);
        depth = g.IsEnabled(fdxgl::DEPTH_TEST);
        cull = g.IsEnabled(fdxgl::CULL_FACE);
        scis = g.IsEnabled(fdxgl::SCISSOR_TEST);
        sten = g.IsEnabled(fdxgl::STENCIL_TEST);
    }
    void Load()
    {
        auto& g = fdxgl::gl();
        auto set = [&](fdxgl::GLenum cap, fdxgl::GLboolean on) { if (on) g.Enable(cap); else g.Disable(cap); };
        g.UseProgram((fdxgl::GLuint)prog);
        g.BindVertexArray((fdxgl::GLuint)vao);
        g.BindBuffer(fdxgl::ARRAY_BUFFER, (fdxgl::GLuint)abuf);
        g.ActiveTexture(fdxgl::TEXTURE0);
        g.BindTexture(fdxgl::TEXTURE_2D, (fdxgl::GLuint)tex);
        g.BindSampler(0, (fdxgl::GLuint)sampler);
        g.ActiveTexture((fdxgl::GLenum)atex);
        g.BindFramebuffer(fdxgl::DRAW_FRAMEBUFFER, (fdxgl::GLuint)dfb);
        g.BindFramebuffer(fdxgl::READ_FRAMEBUFFER, (fdxgl::GLuint)rfb);
        g.Viewport(vp[0], vp[1], vp[2], vp[3]);
        g.BlendFuncSeparate((fdxgl::GLenum)bsrc, (fdxgl::GLenum)bdst, (fdxgl::GLenum)bsrca, (fdxgl::GLenum)bdsta);
        g.BlendEquationSeparate((fdxgl::GLenum)beq, (fdxgl::GLenum)beqa);
        set(fdxgl::BLEND, blend);
        set(fdxgl::DEPTH_TEST, depth);
        set(fdxgl::CULL_FACE, cull);
        set(fdxgl::SCISSOR_TEST, scis);
        set(fdxgl::STENCIL_TEST, sten);
    }
};
