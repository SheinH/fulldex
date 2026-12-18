/*
 * fdx_sdl/SDL.h -- minimal OpenGL-backed SDL2 renderer shim for frontend/gpucompose.h
 * in the native Android view (which shares libsim's GL context and has no SDL_Renderer).
 */
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

extern "C" void* fdx_gl_proc(const char* name);

namespace fdxgl {
typedef unsigned int GLenum, GLuint, GLbitfield;
typedef int GLint, GLsizei;
typedef unsigned char GLboolean;
typedef float GLfloat;
typedef char GLchar;

enum : GLenum {
    TEXTURE_2D = 0x0DE1, TEXTURE0 = 0x84C0, RGBA = 0x1908, RGBA8 = 0x8058, UNSIGNED_BYTE = 0x1401,
    TEXTURE_MIN_FILTER = 0x2801, TEXTURE_MAG_FILTER = 0x2800, NEAREST = 0x2600, LINEAR = 0x2601,
    TEXTURE_WRAP_S = 0x2802, TEXTURE_WRAP_T = 0x2803, CLAMP_TO_EDGE = 0x812F,
    BLEND = 0x0BE2, ONE = 1, ZERO = 0, SRC_ALPHA = 0x0302, ONE_MINUS_SRC_ALPHA = 0x0303, FUNC_ADD = 0x8006,
    FRAMEBUFFER = 0x8D40, DRAW_FRAMEBUFFER = 0x8CA9, READ_FRAMEBUFFER = 0x8CA8, COLOR_ATTACHMENT0 = 0x8CE0,
    TRIANGLE_STRIP = 0x0005, TRIANGLES = 0x0004, VERTEX_SHADER = 0x8B31, FRAGMENT_SHADER = 0x8B30,
    COMPILE_STATUS = 0x8B81, LINK_STATUS = 0x8B82, PACK_ALIGNMENT = 0x0D05, UNPACK_ALIGNMENT = 0x0CF5, UNPACK_ROW_LENGTH = 0x0CF2,
    COLOR_BUFFER_BIT = 0x4000, CURRENT_PROGRAM = 0x8B8D, VERTEX_ARRAY_BINDING = 0x85B5, COLOR_WRITEMASK = 0x0C23,
    ARRAY_BUFFER_BINDING = 0x8894, ARRAY_BUFFER = 0x8892, ACTIVE_TEXTURE = 0x84E0, TEXTURE_BINDING_2D = 0x8069,
    DRAW_FRAMEBUFFER_BINDING = 0x8CA6, READ_FRAMEBUFFER_BINDING = 0x8CAA, VIEWPORT = 0x0BA2, DEPTH_TEST = 0x0B71,
    CULL_FACE = 0x0B44, SCISSOR_TEST = 0x0C11, STENCIL_TEST = 0x0B90, VERSION = 0x1F02, BLEND_SRC_RGB = 0x80C9,
    BLEND_DST_RGB = 0x80C8, BLEND_SRC_ALPHA = 0x80CB, BLEND_DST_ALPHA = 0x80CA, BLEND_EQUATION_RGB = 0x8009,
    BLEND_EQUATION_ALPHA = 0x883D, SAMPLER_BINDING = 0x8919,
};

struct Api {
#define FDXGL_FN(ret, name, args) ret (*name) args = nullptr;
#include "fdx_gl_list.h"
#undef FDXGL_FN
    bool loaded = false, ok = false;
    bool Load()
    {
        if (loaded) return ok;
        loaded = ok = true;
#define FDXGL_FN(ret, name, args) \
    if (!(name = (ret (*) args)fdx_gl_proc("gl" #name))) { fprintf(stderr, "[fdx-view] no gl%s\n", #name); ok = false; }
#include "fdx_gl_list.h"
#undef FDXGL_FN
        return ok;
    }
};
inline Api& gl() { static Api a; return a; }
} // namespace fdxgl

typedef uint32_t Uint32;
typedef uint8_t Uint8;
struct SDL_Rect { int x, y, w, h; };
struct SDL_FRect { float x, y, w, h; };
struct SDL_Point { int x, y; };
typedef int SDL_BlendMode, SDL_BlendFactor, SDL_BlendOperation, SDL_ScaleMode, SDL_RendererFlip;
enum : int { SDL_BLENDMODE_NONE = 0, SDL_BLENDMODE_BLEND = 1, SDL_BLENDMODE_ADD = 2, SDL_BLENDMODE_MOD = 4, SDL_BLENDMODE_INVALID = 0x7FFFFFFF };
enum : int { SDL_BLENDFACTOR_ZERO = 1, SDL_BLENDFACTOR_ONE = 2, SDL_BLENDFACTOR_SRC_COLOR = 3,
             SDL_BLENDFACTOR_ONE_MINUS_SRC_COLOR = 4, SDL_BLENDFACTOR_SRC_ALPHA = 5,
             SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA = 6 };
enum : int { SDL_BLENDOPERATION_ADD = 1 };
enum : int { SDL_ScaleModeNearest = 0, SDL_ScaleModeLinear = 1, SDL_ScaleModeBest = 2 };
enum : int { SDL_FLIP_NONE = 0, SDL_FLIP_HORIZONTAL = 1, SDL_FLIP_VERTICAL = 2 };
enum : Uint32 { SDL_PIXELFORMAT_ARGB8888 = 0x16362004u };
enum : int { SDL_TEXTUREACCESS_STATIC = 0, SDL_TEXTUREACCESS_STREAMING = 1, SDL_TEXTUREACCESS_TARGET = 2 };

struct SDL_Texture
{
    fdxgl::GLuint tex = 0, fbo = 0;
    int w = 0, h = 0, filter = -1;
    bool own = true, swizzle = true, flipV = false, premul = false, isTarget = false;
    SDL_ScaleMode scale = SDL_ScaleModeLinear;
    SDL_BlendMode blend = SDL_BLENDMODE_NONE;
    Uint8 mod[3] = { 255, 255, 255 };
};

struct SDL_Renderer
{
    int outW = 0, outH = 0;
    fdxgl::GLuint windowFbo = 0, prog = 0, vao = 0, fillProg = 0;
    SDL_Texture* target = nullptr;
    Uint8 color[4] = { 0, 0, 0, 255 };
    SDL_BlendMode drawBlend = SDL_BLENDMODE_NONE;
    fdxgl::GLint uRect = -1, uUV = -1, uMode = -1, uColor = -1, uMod = -1, uTex = -1, uFillRects = -1, uFillColor = -1;
    bool failed = false, clipOn = false;
    SDL_Rect clip = {};
    bool glFboValid = false, glVpValid = false, glProgValid = false, glVaoValid = false;
    bool glBlendValid = false, glSamplerZero = false, glBlendPremul = false;
    fdxgl::GLuint glFbo = 0, glProg = 0, glVao = 0;
    int glVpW = 0, glVpH = 0, glMode = -1;
    uint64_t glFboEpoch = 0;
    SDL_BlendMode glBlend = SDL_BLENDMODE_NONE;
    void ResetGlCache();
};

namespace fdxsdl {
enum { FILL_BATCH = 128 };

inline fdxgl::GLuint& BoundTex0() { static fdxgl::GLuint t = 0; return t; }
inline bool& BoundTex0Valid() { static bool v = false; return v; }
inline fdxgl::GLuint& ActiveTex() { static fdxgl::GLuint t = 0; return t; }
inline bool& ActiveTexValid() { static bool v = false; return v; }
inline uint64_t& FboEpoch() { static uint64_t e = 0; return e; }

inline void BindTex0(fdxgl::GLuint tex)
{
    auto& g = fdxgl::gl();
    if (!ActiveTexValid() || ActiveTex() != fdxgl::TEXTURE0)
    {
        g.ActiveTexture(fdxgl::TEXTURE0);
        ActiveTex() = fdxgl::TEXTURE0;
        ActiveTexValid() = true;
    }
    if (!BoundTex0Valid() || BoundTex0() != tex)
    {
        g.BindTexture(fdxgl::TEXTURE_2D, tex);
        BoundTex0() = tex;
        BoundTex0Valid() = true;
    }
}

inline void UseProgram(SDL_Renderer* r, fdxgl::GLuint prog)
{
    if (!r->glProgValid || r->glProg != prog)
    {
        fdxgl::gl().UseProgram(prog);
        r->glProg = prog;
        r->glProgValid = true;
        r->glMode = -1;
    }
}

inline void BindVao(SDL_Renderer* r, fdxgl::GLuint vao)
{
    if (!r->glVaoValid || r->glVao != vao)
    {
        fdxgl::gl().BindVertexArray(vao);
        r->glVao = vao;
        r->glVaoValid = true;
    }
}

inline fdxgl::GLuint Link(const char* vs, const char* fs)
{
    auto& g = fdxgl::gl();
    auto compile = [&](fdxgl::GLenum type, const char* src) {
        const fdxgl::GLuint s = g.CreateShader(type);
        g.ShaderSource(s, 1, &src, nullptr);
        g.CompileShader(s);
        return s;
    };
    const fdxgl::GLuint v = compile(fdxgl::VERTEX_SHADER, vs);
    const fdxgl::GLuint f = compile(fdxgl::FRAGMENT_SHADER, fs);
    const fdxgl::GLuint p = g.CreateProgram();
    g.AttachShader(p, v);
    g.AttachShader(p, f);
    g.LinkProgram(p);
    g.DeleteShader(v);
    g.DeleteShader(f);
    fdxgl::GLint ok = 0;
    g.GetProgramiv(p, fdxgl::LINK_STATUS, &ok);
    if (!ok) { g.DeleteProgram(p); return 0; }
    return p;
}

inline bool Setup(SDL_Renderer* r)
{
    if (r->prog || r->failed) return !r->failed;
    auto& g = fdxgl::gl();
    if (!g.Load()) { r->failed = true; return false; }
    const char* ver = (const char*)g.GetString(fdxgl::VERSION);
    const std::string head = ver && strstr(ver, "OpenGL ES") ? "#version 300 es\nprecision highp float;\n" : "#version 330 core\n";
    r->prog = Link(
        (head + "uniform vec4 uRect, uUV; out vec2 vUV;\n"
         "void main() { vec2 c = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1));\n"
         "  vUV = uUV.xy + c * uUV.zw; gl_Position = vec4(uRect.xy + c * uRect.zw, 0.0, 1.0); }\n").c_str(),
        (head + "uniform int uMode; uniform vec4 uColor; uniform vec3 uMod; uniform sampler2D uTex; in vec2 vUV; out vec4 o;\n"
         "void main() { if (uMode == 0) { o = uColor; return; }\n"
         "  vec4 t = texture(uTex, vUV); if (uMode == 1) t = t.bgra; o = vec4(t.rgb * uMod, t.a); }\n").c_str());
    if (!r->prog) { r->failed = true; return false; }
    r->uRect = g.GetUniformLocation(r->prog, "uRect");
    r->uUV = g.GetUniformLocation(r->prog, "uUV");
    r->uMode = g.GetUniformLocation(r->prog, "uMode");
    r->uColor = g.GetUniformLocation(r->prog, "uColor");
    r->uMod = g.GetUniformLocation(r->prog, "uMod");
    r->uTex = g.GetUniformLocation(r->prog, "uTex");
    UseProgram(r, r->prog);
    g.Uniform1i(r->uTex, 0);
    g.GenVertexArrays(1, &r->vao);
    r->fillProg = Link(
        (head + "uniform vec4 uRects[" + std::to_string(FILL_BATCH) + "];\n"
         "void main() { int k = gl_VertexID % 6; vec4 q = uRects[gl_VertexID / 6];\n"
         "  vec2 c = vec2((k == 1 || k >= 4) ? 1.0 : 0.0, (k >= 2 && k != 4) ? 1.0 : 0.0);\n"
         "  gl_Position = vec4(q.xy + c * q.zw, 0.0, 1.0); }\n").c_str(),
        (head + "uniform vec4 uColor; out vec4 o; void main() { o = uColor; }\n").c_str());
    if (r->fillProg)
    {
        r->uFillRects = g.GetUniformLocation(r->fillProg, "uRects");
        r->uFillColor = g.GetUniformLocation(r->fillProg, "uColor");
    }
    return true;
}

inline fdxgl::GLenum Factor(int f)
{
    static const fdxgl::GLenum map[] = {
        fdxgl::ONE, fdxgl::ZERO, fdxgl::ONE, 0x0300, 0x0301, fdxgl::SRC_ALPHA, fdxgl::ONE_MINUS_SRC_ALPHA
    };
    return (f >= 1 && f <= 6) ? map[f] : fdxgl::ONE;
}

inline void Blend(SDL_Renderer* r, SDL_BlendMode m, bool premul)
{
    if (r->glBlendValid && r->glBlend == m && (m != SDL_BLENDMODE_BLEND || r->glBlendPremul == premul)) return;
    r->glBlendValid = true;
    r->glBlend = m;
    r->glBlendPremul = premul;
    auto& g = fdxgl::gl();
    if (m == SDL_BLENDMODE_NONE) { g.Disable(fdxgl::BLEND); return; }
    g.Enable(fdxgl::BLEND);
    g.BlendEquation(fdxgl::FUNC_ADD);
    if (m == SDL_BLENDMODE_BLEND)
        g.BlendFuncSeparate(premul ? fdxgl::ONE : fdxgl::SRC_ALPHA, fdxgl::ONE_MINUS_SRC_ALPHA, fdxgl::ONE, fdxgl::ONE_MINUS_SRC_ALPHA);
    else if (m == SDL_BLENDMODE_ADD)
        g.BlendFuncSeparate(fdxgl::SRC_ALPHA, fdxgl::ONE, fdxgl::ZERO, fdxgl::ONE);
    else if (m == SDL_BLENDMODE_MOD)
        g.BlendFuncSeparate(fdxgl::ZERO, 0x0300, fdxgl::ZERO, fdxgl::ONE);
    else
        g.BlendFuncSeparate(Factor(m & 15), Factor((m >> 4) & 15), Factor((m >> 16) & 15), Factor((m >> 20) & 15));
}

inline void Target(SDL_Renderer* r, int& w, int& h)
{
    auto& g = fdxgl::gl();
    const fdxgl::GLuint fbo = r->target ? r->target->fbo : r->windowFbo;
    w = r->target ? r->target->w : r->outW;
    h = r->target ? r->target->h : r->outH;
    if (!r->glFboValid || r->glFboEpoch != FboEpoch() || r->glFbo != fbo)
    {
        g.BindFramebuffer(fdxgl::FRAMEBUFFER, fbo);
        r->glFbo = fbo;
        r->glFboValid = true;
        r->glFboEpoch = FboEpoch();
    }
    if (!r->glVpValid || r->glVpW != w || r->glVpH != h)
    {
        g.Viewport(0, 0, w, h);
        r->glVpW = w;
        r->glVpH = h;
        r->glVpValid = true;
    }
}

inline void Rect(SDL_Renderer* r, float x, float y, float rw, float rh, int w, int h)
{
    fdxgl::gl().Uniform4f(r->uRect, 2 * x / w - 1, r->target ? 2 * y / h - 1 : 1 - 2 * y / h,
                          2 * rw / w, r->target ? 2 * rh / h : -2 * rh / h);
}

inline bool Clip(SDL_Renderer* r, SDL_Texture* t, bool hasSrc, SDL_Rect& src, bool hasDst, SDL_FRect& dst)
{
    if (!hasSrc) src = { 0, 0, t->w, t->h };
    if (!hasDst) dst = { 0, 0, (float)(r->target ? r->target->w : r->outW), (float)(r->target ? r->target->h : r->outH) };
    const float x0 = std::max(dst.x, (float)r->clip.x), y0 = std::max(dst.y, (float)r->clip.y);
    const float x1 = std::min(dst.x + dst.w, (float)(r->clip.x + r->clip.w)), y1 = std::min(dst.y + dst.h, (float)(r->clip.y + r->clip.h));
    if (x1 <= x0 || y1 <= y0 || dst.w <= 0 || dst.h <= 0) return false;
    const float kx = src.w / dst.w, ky = src.h / dst.h;
    src = { (int)std::lround(src.x + (x0 - dst.x) * kx), (int)std::lround(src.y + (y0 - dst.y) * ky),
            std::max(1, (int)std::lround((x1 - x0) * kx)), std::max(1, (int)std::lround((y1 - y0) * ky)) };
    dst = { x0, y0, x1 - x0, y1 - y0 };
    return true;
}
} // namespace fdxsdl

inline void SDL_Renderer::ResetGlCache()
{
    glFboValid = glVpValid = glProgValid = glVaoValid = glBlendValid = glSamplerZero = false;
    glMode = -1;
    fdxsdl::BoundTex0Valid() = false;
    fdxsdl::ActiveTexValid() = false;
}

inline SDL_BlendMode SDL_ComposeCustomBlendMode(SDL_BlendFactor sc, SDL_BlendFactor dc, SDL_BlendOperation co,
    SDL_BlendFactor sa, SDL_BlendFactor da, SDL_BlendOperation ao)
{
    return sc | dc << 4 | co << 8 | sa << 16 | da << 20 | ao << 24;
}

inline SDL_Texture* SDL_CreateTexture(SDL_Renderer* r, Uint32, int access, int w, int h)
{
    if (w <= 0 || h <= 0 || !fdxsdl::Setup(r)) return nullptr;
    SDL_Texture* t = new SDL_Texture();
    t->w = w; t->h = h; t->filter = 1;
    t->isTarget = access == SDL_TEXTUREACCESS_TARGET;
    t->swizzle = !t->isTarget;
    auto& g = fdxgl::gl();
    g.GenTextures(1, &t->tex);
    fdxsdl::BindTex0(t->tex);
    g.TexImage2D(fdxgl::TEXTURE_2D, 0, fdxgl::RGBA8, w, h, 0, fdxgl::RGBA, fdxgl::UNSIGNED_BYTE, nullptr);
    g.TexParameteri(fdxgl::TEXTURE_2D, fdxgl::TEXTURE_WRAP_S, fdxgl::CLAMP_TO_EDGE);
    g.TexParameteri(fdxgl::TEXTURE_2D, fdxgl::TEXTURE_WRAP_T, fdxgl::CLAMP_TO_EDGE);
    g.TexParameteri(fdxgl::TEXTURE_2D, fdxgl::TEXTURE_MIN_FILTER, fdxgl::LINEAR);
    g.TexParameteri(fdxgl::TEXTURE_2D, fdxgl::TEXTURE_MAG_FILTER, fdxgl::LINEAR);
    if (t->isTarget)
    {
        g.GenFramebuffers(1, &t->fbo);
        g.BindFramebuffer(fdxgl::FRAMEBUFFER, t->fbo);
        g.FramebufferTexture2D(fdxgl::FRAMEBUFFER, fdxgl::COLOR_ATTACHMENT0, fdxgl::TEXTURE_2D, t->tex, 0);
        r->glFbo = t->fbo;
        r->glFboValid = true;
        r->glFboEpoch = fdxsdl::FboEpoch();
    }
    return t;
}

inline SDL_Texture* FdxSdl_WrapTexture(SDL_Texture* reuse, unsigned glTexture, int w, int h)
{
    SDL_Texture* t = reuse ? reuse : new SDL_Texture();
    if (t->tex != glTexture || t->w != w || t->h != h) t->filter = -1;
    t->tex = glTexture; t->w = w; t->h = h;
    t->own = t->swizzle = false;
    t->flipV = t->premul = true;
    return t;
}

inline void SDL_DestroyTexture(SDL_Texture* t)
{
    if (!t) return;
    auto& g = fdxgl::gl();
    if (t->own)
    {
        if (t->fbo) { g.DeleteFramebuffers(1, &t->fbo); ++fdxsdl::FboEpoch(); }
        if (t->tex) { if (fdxsdl::BoundTex0Valid() && fdxsdl::BoundTex0() == t->tex) fdxsdl::BoundTex0Valid() = false; g.DeleteTextures(1, &t->tex); }
    }
    delete t;
}

inline int SDL_UpdateTexture(SDL_Texture* t, const SDL_Rect* rect, const void* pixels, int pitch)
{
    if (!t || !pixels || !t->own || !t->tex) return -1;
    auto& g = fdxgl::gl();
    fdxsdl::BindTex0(t->tex);
    g.PixelStorei(fdxgl::UNPACK_ALIGNMENT, 4);
    g.PixelStorei(fdxgl::UNPACK_ROW_LENGTH, pitch / 4);
    g.TexSubImage2D(fdxgl::TEXTURE_2D, 0, rect ? rect->x : 0, rect ? rect->y : 0,
                    rect ? rect->w : t->w, rect ? rect->h : t->h, fdxgl::RGBA, fdxgl::UNSIGNED_BYTE, pixels);
    g.PixelStorei(fdxgl::UNPACK_ROW_LENGTH, 0);
    return 0;
}

inline int SDL_SetTextureBlendMode(SDL_Texture* t, SDL_BlendMode m) { if (!t) return -1; t->blend = m; return 0; }
inline int SDL_GetTextureBlendMode(SDL_Texture* t, SDL_BlendMode* m) { if (!t) return -1; *m = t->blend; return 0; }
inline int SDL_SetTextureScaleMode(SDL_Texture* t, SDL_ScaleMode m) { if (!t) return -1; t->scale = m; return 0; }
inline int SDL_SetTextureColorMod(SDL_Texture* t, Uint8 r, Uint8 g, Uint8 b) { if (!t) return -1; t->mod[0] = r; t->mod[1] = g; t->mod[2] = b; return 0; }
inline int SDL_QueryTexture(SDL_Texture* t, Uint32* fmt, int* access, int* w, int* h)
{
    if (!t) return -1;
    if (fmt) *fmt = SDL_PIXELFORMAT_ARGB8888;
    if (access) *access = t->isTarget ? SDL_TEXTUREACCESS_TARGET : SDL_TEXTUREACCESS_STREAMING;
    if (w) *w = t->w;
    if (h) *h = t->h;
    return 0;
}

inline bool SDL_RenderTargetSupported(SDL_Renderer*) { return true; }
inline SDL_Texture* SDL_GetRenderTarget(SDL_Renderer* r) { return r->target; }
inline int SDL_SetRenderTarget(SDL_Renderer* r, SDL_Texture* t) { if (t && !t->isTarget) return -1; r->target = t; return 0; }
inline int SDL_SetRenderDrawColor(SDL_Renderer* r, Uint8 cr, Uint8 cg, Uint8 cb, Uint8 ca) { r->color[0] = cr; r->color[1] = cg; r->color[2] = cb; r->color[3] = ca; return 0; }
inline int SDL_SetRenderDrawBlendMode(SDL_Renderer* r, SDL_BlendMode m) { r->drawBlend = m; return 0; }
inline int SDL_RenderSetClipRect(SDL_Renderer* r, const SDL_Rect* rect) { r->clipOn = rect != nullptr; if (rect) r->clip = *rect; return 0; }
inline int SDL_GL_BindTexture(SDL_Texture*, float*, float*) { return 0; }
inline int SDL_GL_UnbindTexture(SDL_Texture*) { return 0; }

inline int SDL_RenderClear(SDL_Renderer* r)
{
    if (!fdxsdl::Setup(r)) return -1;
    int w, h;
    fdxsdl::Target(r, w, h);
    auto& g = fdxgl::gl();
    g.ClearColor(r->color[0] / 255.0f, r->color[1] / 255.0f, r->color[2] / 255.0f, r->color[3] / 255.0f);
    g.Clear(fdxgl::COLOR_BUFFER_BIT);
    return 0;
}

inline int SDL_RenderFillRects(SDL_Renderer* r, const SDL_Rect* rects, int n)
{
    if (n <= 0 || !rects) return 0;
    if (!fdxsdl::Setup(r)) return -1;
    auto& g = fdxgl::gl();
    int w, h;
    fdxsdl::Target(r, w, h);
    fdxsdl::Blend(r, r->drawBlend, false);
    auto clipRect = [&](const SDL_Rect& a, SDL_Rect& out) {
        const int x0 = r->clipOn ? std::max(a.x, r->clip.x) : a.x;
        const int y0 = r->clipOn ? std::max(a.y, r->clip.y) : a.y;
        const int x1 = r->clipOn ? std::min(a.x + a.w, r->clip.x + r->clip.w) : (a.x + a.w);
        const int y1 = r->clipOn ? std::min(a.y + a.h, r->clip.y + r->clip.h) : (a.y + a.h);
        if (x1 <= x0 || y1 <= y0) return false;
        out = { x0, y0, x1 - x0, y1 - y0 };
        return true;
    };
    if (n > 1 && r->fillProg)
    {
        fdxsdl::UseProgram(r, r->fillProg);
        fdxsdl::BindVao(r, r->vao);
        g.Uniform4f(r->uFillColor, r->color[0] / 255.0f, r->color[1] / 255.0f, r->color[2] / 255.0f, r->color[3] / 255.0f);
        float q[fdxsdl::FILL_BATCH * 4];
        int count = 0;
        auto flush = [&]() {
            if (!count) return;
            g.Uniform4fv(r->uFillRects, count, q);
            g.DrawArrays(fdxgl::TRIANGLES, 0, count * 6);
            count = 0;
        };
        for (int i = 0; i < n; i++)
        {
            SDL_Rect a;
            if (!clipRect(rects[i], a)) continue;
            q[count * 4] = 2.0f * a.x / w - 1;
            q[count * 4 + 2] = 2.0f * a.w / w;
            q[count * 4 + 1] = r->target ? 2.0f * a.y / h - 1 : 1 - 2.0f * a.y / h;
            q[count * 4 + 3] = r->target ? 2.0f * a.h / h : -2.0f * a.h / h;
            if (++count == fdxsdl::FILL_BATCH) flush();
        }
        flush();
        return 0;
    }
    fdxsdl::UseProgram(r, r->prog);
    fdxsdl::BindVao(r, r->vao);
    if (r->glMode != 0) { g.Uniform1i(r->uMode, 0); r->glMode = 0; }
    g.Uniform4f(r->uColor, r->color[0] / 255.0f, r->color[1] / 255.0f, r->color[2] / 255.0f, r->color[3] / 255.0f);
    for (int i = 0; i < n; i++)
    {
        SDL_Rect a;
        if (!clipRect(rects[i], a)) continue;
        fdxsdl::Rect(r, (float)a.x, (float)a.y, (float)a.w, (float)a.h, w, h);
        g.DrawArrays(fdxgl::TRIANGLE_STRIP, 0, 4);
    }
    return 0;
}

inline int SDL_RenderFillRect(SDL_Renderer* r, const SDL_Rect* rect)
{
    if (rect) return SDL_RenderFillRects(r, rect, 1);
    const SDL_Rect all = { 0, 0, r->target ? r->target->w : r->outW, r->target ? r->target->h : r->outH };
    return SDL_RenderFillRects(r, &all, 1);
}

inline int SDL_RenderCopyExF(SDL_Renderer* r, SDL_Texture* t, const SDL_Rect* src, const SDL_FRect* dst, double,
    const SDL_Point*, SDL_RendererFlip flip)
{
    if (!t || !t->tex || !fdxsdl::Setup(r)) return -1;
    SDL_Rect sr = src ? *src : SDL_Rect{};
    SDL_FRect dr = dst ? *dst : SDL_FRect{};
    bool hasSrc = src != nullptr, hasDst = dst != nullptr;
    if (r->clipOn) { if (!fdxsdl::Clip(r, t, hasSrc, sr, hasDst, dr)) return 0; hasSrc = hasDst = true; }
    auto& g = fdxgl::gl();
    int w, h;
    fdxsdl::Target(r, w, h);
    fdxsdl::UseProgram(r, r->prog);
    fdxsdl::BindVao(r, r->vao);
    fdxsdl::BindTex0(t->tex);
    if (!r->glSamplerZero) { g.BindSampler(0, 0); r->glSamplerZero = true; }
    const int want = t->scale == SDL_ScaleModeNearest ? 0 : 1;
    if (t->filter != want)
    {
        const fdxgl::GLint f = want ? fdxgl::LINEAR : fdxgl::NEAREST;
        g.TexParameteri(fdxgl::TEXTURE_2D, fdxgl::TEXTURE_MIN_FILTER, f);
        g.TexParameteri(fdxgl::TEXTURE_2D, fdxgl::TEXTURE_MAG_FILTER, f);
        t->filter = want;
    }
    const int mode = t->swizzle ? 1 : 2;
    if (r->glMode != mode) { g.Uniform1i(r->uMode, mode); r->glMode = mode; }
    g.Uniform3f(r->uMod, t->mod[0] / 255.0f, t->mod[1] / 255.0f, t->mod[2] / 255.0f);
    float u0 = 0, v0 = 0, u1 = 1, v1 = 1;
    if (hasSrc) { u0 = (float)sr.x / t->w; u1 = (float)(sr.x + sr.w) / t->w; v0 = (float)sr.y / t->h; v1 = (float)(sr.y + sr.h) / t->h; }
    if (t->flipV) std::swap(v0, v1);
    if (flip & SDL_FLIP_HORIZONTAL) std::swap(u0, u1);
    if (flip & SDL_FLIP_VERTICAL) std::swap(v0, v1);
    g.Uniform4f(r->uUV, u0, v0, u1 - u0, v1 - v0);
    fdxsdl::Blend(r, t->blend, t->premul);
    fdxsdl::Rect(r, hasDst ? dr.x : 0, hasDst ? dr.y : 0, hasDst ? dr.w : (float)w, hasDst ? dr.h : (float)h, w, h);
    g.DrawArrays(fdxgl::TRIANGLE_STRIP, 0, 4);
    return 0;
}

inline int SDL_RenderCopyF(SDL_Renderer* r, SDL_Texture* t, const SDL_Rect* s, const SDL_FRect* d) { return SDL_RenderCopyExF(r, t, s, d, 0, nullptr, SDL_FLIP_NONE); }
inline int SDL_RenderCopyEx(SDL_Renderer* r, SDL_Texture* t, const SDL_Rect* s, const SDL_Rect* d, double a, const SDL_Point* c, SDL_RendererFlip f)
{
    if (!d) return SDL_RenderCopyExF(r, t, s, nullptr, a, c, f);
    const SDL_FRect fd = { (float)d->x, (float)d->y, (float)d->w, (float)d->h };
    return SDL_RenderCopyExF(r, t, s, &fd, a, c, f);
}
inline int SDL_RenderCopy(SDL_Renderer* r, SDL_Texture* t, const SDL_Rect* s, const SDL_Rect* d) { return SDL_RenderCopyEx(r, t, s, d, 0, nullptr, SDL_FLIP_NONE); }

struct FdxGlState
{
    fdxgl::GLint prog, vao, abuf, tex, atex, dfb, rfb, vp[4], sampler, bsrc, bdst, bsrca, bdsta, beq, beqa;
    fdxgl::GLint packAlign, unpackAlign, unpackRowLen;
    fdxgl::GLboolean caps[5], colorMask[4];
    static constexpr fdxgl::GLenum kCaps[5] = { fdxgl::BLEND, fdxgl::DEPTH_TEST, fdxgl::CULL_FACE, fdxgl::SCISSOR_TEST, fdxgl::STENCIL_TEST };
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
        g.GetIntegerv(fdxgl::PACK_ALIGNMENT, &packAlign);
        g.GetIntegerv(fdxgl::UNPACK_ALIGNMENT, &unpackAlign);
        g.GetIntegerv(fdxgl::UNPACK_ROW_LENGTH, &unpackRowLen);
        g.GetBooleanv(fdxgl::COLOR_WRITEMASK, colorMask);
        for (int i = 0; i < 5; i++) caps[i] = g.IsEnabled(kCaps[i]);
    }
    void Load()
    {
        auto& g = fdxgl::gl();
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
        g.PixelStorei(fdxgl::PACK_ALIGNMENT, packAlign);
        g.PixelStorei(fdxgl::UNPACK_ALIGNMENT, unpackAlign);
        g.PixelStorei(fdxgl::UNPACK_ROW_LENGTH, unpackRowLen);
        g.ColorMask(colorMask[0], colorMask[1], colorMask[2], colorMask[3]);
        for (int i = 0; i < 5; i++) { if (caps[i]) g.Enable(kCaps[i]); else g.Disable(kCaps[i]); }
        fdxsdl::BoundTex0Valid() = false;
        fdxsdl::ActiveTexValid() = false;
    }
};
