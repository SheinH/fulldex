// ssrecomp: the widescreen view's polygons drawn by OpenGL (GPU3D_WideGpu.h): on a PC, to test
// the graphics chip's version of the picture against GPU3D_Wide.cpp's own rasteriser, and for
// WORLD ON GPU in the PC all-games program (high WORLD DETAIL, 4K, without the processor's cost).
// Its context is made by the frontend's hook (GLThreadRenderer::CreateContext). In the headless
// tests it is made on the thread that draws and stays current there (everything runs on one
// thread). In play (WideGpuGLThreaded) it lives on a thread of its own (WideGpuGLWorker), which
// draws each picture and copies it out while the emulation goes on: the frames are drawn by the
// 3D render thread and waited for on the main one, where SDL may draw with OpenGL too, and a
// context can be current on one thread at a time.
#ifdef OGLRENDERER_ENABLED
#include "GPU3D_WideGpu.h"

#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>
#include "OpenGLSupport.h"
#ifdef __ANDROID__
#include <sched.h>
#include <unistd.h>
#endif
#include "GPU3D_GLThread.h"

#include "wide_gpu/wide_vsh_text.h"
#include "wide_gpu/wide_fsh_text.h"
#include "wide_gpu/final_vsh_text.h"
#include "wide_gpu/final_fsh_text.h"
#include "wide_gpu/scalefx_vsh_text.h"
#include "wide_gpu/scalefx_p0_text.h"
#include "wide_gpu/scalefx_p1_text.h"
#include "wide_gpu/scalefx_p2_text.h"
#include "wide_gpu/scalefx_p3_text.h"
#include "wide_gpu/scalefx_p4_text.h"

namespace melonDS
{
void* (*WideGpuGLGetProc)(const char* name) = nullptr;
bool WideGpuGLThreaded = false;
void (*WideGpuGLRelease)() = nullptr;
std::atomic<int> WideGpuScaleFX { 0 };

namespace
{
typedef void (*ClipControlFn)(GLenum origin, GLenum depth);
constexpr GLenum LowerLeft = 0x8CA1, ZeroToOne = 0x935F; // GL_LOWER_LEFT, GL_ZERO_TO_ONE

// OpenGL ES (a phone: Android), where a few things are spelled differently: see Source, Texture,
// Fetch and the final pass. Set by Init from the context's version.
bool IsES = false;
// What OpenGL ES needs done differently and desktop OpenGL can do too (vertices as attributes,
// no noperspective, red and blue swapped for the read-back): on with OpenGL ES, and on a PC with
// SSR_WIDEGPU_ES=1, so that the headless tests can compare those paths' pictures with the others.
bool EsPaths = false;

// The shaders are written for deko3D's compiler (GLSL 4.60); OpenGL 4.3 takes them as 4.30,
// OpenGL ES 3.2 as 3.20 es with its precisions named and WIDE_ES defined (wide_vsh.glsl).
std::string Source(const unsigned char* text, size_t size)
{
    std::string s(reinterpret_cast<const char*>(text), size);
    const size_t at = s.find("#version 460");
    if (at != std::string::npos)
        s.replace(at, 12, IsES ? "#version 320 es\n#define WIDE_ES 1\nprecision highp float;\nprecision highp int;\n"
                                 "precision highp sampler2D;\nprecision highp usampler2D;\nprecision highp usamplerBuffer;"
                               : EsPaths ? "#version 430 core\n#define WIDE_ES 1" : "#version 430 core");
    return s;
}

// The same with a #define after the #version line (a variant: see wide_fsh.glsl).
std::string Variant(std::string s, const char* define)
{
    const size_t eol = s.find('\n');
    s.insert(eol + 1, std::string("#define ") + define + " 1\n");
    return s;
}

class WideGpuGL : public WideGpuBackend
{
public:
    const char* Name() const override { return "OpenGL"; }

    // small: the DS-resolution picture, which has no upscaled textures (it is 256 x 192; the
    // widescreen world is where they show).
    explicit WideGpuGL(bool small = false) : Small(small) {}

    bool Init(std::string& info)
    {
        // (SSR_WIDEGPU_SHADER=texbuf: the Switch's variant, the texture memory read as buffer
        // textures, to check its pictures here.)
        const char* glVersion = (const char*)glGetString(GL_VERSION);
        IsES = glVersion && strstr(glVersion, "OpenGL ES");
        EsPaths = IsES || getenv("SSR_WIDEGPU_ES") != nullptr;
        if (EsPaths && !IsES) fprintf(stderr, "[widegpu] OpenGL: the OpenGL ES paths (SSR_WIDEGPU_ES)\n");
        if (IsES)
        {
            // (What the shaders need of it: storage buffers in both stages.)
            GLint vs = 0, fs = 0;
            glGetIntegerv(0x90D6 /* GL_MAX_VERTEX_SHADER_STORAGE_BLOCKS */, &vs);
            glGetIntegerv(0x90DA /* GL_MAX_FRAGMENT_SHADER_STORAGE_BLOCKS */, &fs);
            fprintf(stderr, "[widegpu] %s: storage buffers a vertex shader %d, a fragment shader %d\n", glVersion, (int)vs, (int)fs);
            // (The vertex shader takes its vertices as attributes there: phones' graphics chips
            // give it none, Mali 0.)
            if (fs < 3)
            {
                info = "this graphics chip gives the shaders too few storage buffers";
                return false;
            }
        }
        const char* variant = getenv("SSR_WIDEGPU_SHADER");
        TexBuf = variant && !strcmp(variant, "texbuf");
        if (const char* e = getenv("SSR_SCALEFX")) WideGpuScaleFX = atoi(e);
        ScaleOn = !EsPaths && !Small && !TexBuf;
        std::string fsh = Source(wide_fsh_text, sizeof(wide_fsh_text));
        if (ScaleOn) fsh = Variant(fsh, "WIDE_SCALED");
        if (TexBuf)
        {
            fsh = Variant(fsh, "WIDE_TEXBUF");
            fprintf(stderr, "[widegpu] OpenGL: the buffer-texture fragment shader\n");
        }
        std::string finalFs = Source(final_fsh_text, sizeof(final_fsh_text));
        if (EsPaths) finalFs = Variant(finalFs, "WIDE_SWAP_RB");
        if (ScaleOn) finalFs = Variant(finalFs, "WIDE_SCALED");
        if (!OpenGL::CompileVertexFragmentProgram(MainProgram, Source(wide_vsh_text, sizeof(wide_vsh_text)),
                fsh, "WideMain", {}, {}) ||
            !OpenGL::CompileVertexFragmentProgram(EarlyProgram, Source(wide_vsh_text, sizeof(wide_vsh_text)),
                Variant(fsh, "WIDE_EARLY"), "WideEarly", {}, {}) ||
            !OpenGL::CompileVertexFragmentProgram(FinalProgram, Source(final_vsh_text, sizeof(final_vsh_text)),
                finalFs,
                "WideFinal", {}, {}))
        {
            info = "the shaders did not compile (see the log)";
            return false;
        }
        if (ScaleOn) WorldAALoc = glGetUniformLocation(FinalProgram, "uWorldAA");
        if (EsPaths)
        {
            // (What each draw is told, as a plain uniform there: see wide_vsh.glsl.)
            DrawLoc[0] = glGetUniformLocation(MainProgram, "uDraw");
            DrawLoc[1] = glGetUniformLocation(EarlyProgram, "uDraw");
        }
        glGenBuffers(1, &FrameUBO);
        glGenBuffers(1, &DrawUBO);
        glGenBuffers(4, SSBO);
        glGenBuffers(1, &ReadPBO);
        glGenVertexArrays(1, &EmptyVAO);
        if (EsPaths)
        {
            // The vertices as attributes, from the buffer the desktop's shader reads as storage.
            glGenVertexArrays(1, &VertexVAO);
            glBindVertexArray(VertexVAO);
            glBindBuffer(GL_ARRAY_BUFFER, SSBO[0]);
            const GLsizei stride = (GLsizei)sizeof(WideGpuVertex);
            for (GLuint i = 0; i < 4; i++) glEnableVertexAttribArray(i);
            glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, stride, (const void*)0);
            glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, stride, (const void*)16);
            glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, stride, (const void*)32);
            glVertexAttribIPointer(3, 1, GL_UNSIGNED_INT, stride, (const void*)36);
            glBindVertexArray(0);
            glBindBuffer(GL_ARRAY_BUFFER, 0);
        }
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, SSBO[2]);
        glBufferData(GL_SHADER_STORAGE_BUFFER, 512 * 1024, nullptr, GL_DYNAMIC_DRAW);
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, SSBO[3]);
        glBufferData(GL_SHADER_STORAGE_BUFFER, 128 * 1024, nullptr, GL_DYNAMIC_DRAW);
        glGenTextures(4, BufTex);
        glGenBuffers(1, &AtlasBuf);
        glBindBuffer(GL_TEXTURE_BUFFER, AtlasBuf);
        glBufferData(GL_TEXTURE_BUFFER, WideGpuAtlas::Capacity * 4, nullptr, GL_DYNAMIC_DRAW);
        const GLenum formats[4] = { GL_R8UI, GL_R16UI, GL_R16UI, GL_R32UI };
        for (int i = 0; i < 4 && (TexBuf || !IsES); i++)
        {
            glBindTexture(GL_TEXTURE_BUFFER, BufTex[i]);
            glTexBuffer(GL_TEXTURE_BUFFER, formats[i], i == 3 ? AtlasBuf : SSBO[i < 2 ? 2 : 3]);
        }
        glBindTexture(GL_TEXTURE_BUFFER, 0);
        glBindBuffer(GL_UNIFORM_BUFFER, FrameUBO);
        glBufferData(GL_UNIFORM_BUFFER, sizeof(WideGpuFrameConstants), nullptr, GL_DYNAMIC_DRAW);
        glBindBuffer(GL_UNIFORM_BUFFER, DrawUBO);
        glBufferData(GL_UNIFORM_BUFFER, 16, nullptr, GL_DYNAMIC_DRAW);
        if (WideGpuGLGetProc) ClipControl = (ClipControlFn)WideGpuGLGetProc(IsES ? "glClipControlEXT" : "glClipControl");
        if (IsES)
        {
            // (Only where the extension is really there: a name alone may be answered with a stub.)
            const char* ext = (const char*)glGetString(GL_EXTENSIONS);
            if (!ext || !strstr(ext, "GL_EXT_clip_control")) ClipControl = nullptr;
            fprintf(stderr, "[widegpu] depth from 0 to 1 (glClipControl): %s\n", ClipControl ? "yes" : "no");
        }
        if (glGetError() != GL_NO_ERROR) return false;
        return true;
    }

    ~WideGpuGL() override
    {
        glDeleteProgram(MainProgram);
        glDeleteProgram(EarlyProgram);
        glDeleteProgram(FinalProgram);
        FreeScale();
        glDeleteBuffers(1, &FrameUBO);
        glDeleteBuffers(1, &DrawUBO);
        glDeleteTextures(4, BufTex);
        glDeleteBuffers(1, &AtlasBuf);
        glDeleteBuffers(4, SSBO);
        glDeleteBuffers(1, &ReadPBO);
        glDeleteVertexArrays(1, &EmptyVAO);
        if (VertexVAO) glDeleteVertexArrays(1, &VertexVAO);
        FreeTargets();
    }

    // (Drawn at once, so always finished; SSR_WIDE_GL_LATE=1 says it is not, to test what
    // GPU3D_Wide.cpp does with a picture the graphics chip is late with.)
    bool TakesAtlas() const override
    {
        static const bool off = getenv("SSR_WIDEGPU_ATLAS") && !strcmp(getenv("SSR_WIDEGPU_ATLAS"), "0");
        return (TexBuf && !off) || (ScaleOn && WideGpuScaleFX.load() >= 3);
    }

    bool Done(int /*slot*/) override
    {
        static const bool late = getenv("SSR_WIDE_GL_LATE") != nullptr;
        return !late;
    }

    u32* Target(int slot, int w, int h) override
    {
        std::vector<u32>& v = Slots[slot];
        const size_t n = (size_t)w * h;
        // (Memory given up when the picture grows is kept for a few more pictures before it is freed: a picture can still
        // be on its way to the screen a frame or three behind (frontend/main.cpp's DrawJobs), and on the Switch freed
        // memory is gone at once, which crashed there when fast forward or LOWER RES WHEN BUSY changed the size, #129.
        // A smaller picture uses the memory it has.)
        TargetCalls++;
        for (size_t i = 0; i < RetiredBufs.size();)
            if (TargetCalls - RetiredBufs[i].second > 12) RetiredBufs.erase(RetiredBufs.begin() + (std::ptrdiff_t)i);
            else i++;
        if (v.capacity() < n && !v.empty())
        {
            RetiredBufs.emplace_back(std::move(v), TargetCalls);
            v = std::vector<u32>();
        }
        v.resize(n);
        return v.data();
    }

    bool Submit(WideGpuFrame& f, int slot) override
    {
        if (f.W != W || f.H != H) MakeTargets(f.W, f.H);
        // Wait for an opted-in frame before compiling the passes and allocating the 64 MiB cache.
        if (f.AtlasOn && !TexBuf)
        {
            if (ScaleOn && !ScaledBuf && !InitScale())
            {
                fprintf(stderr, "[widegpu] ScaleFX unavailable, using original textures\n");
                FreeScale();
                ScaleOn = false;
            }
            if (ScaleOn) PrepareScaled(f);
            else
            {
                // The producer can have queued atlas frames before initialization failed.
                for (size_t i = 0; i < f.Polygons.size() && i < f.AtlasRefs.size(); i++)
                    if (f.Polygons[i].Flags & 4)
                    {
                        f.Polygons[i].TexPalette = f.AtlasRefs[i].Palette;
                        f.Polygons[i].Flags &= ~4u;
                    }
            }
        }
        // Rows from the bottom of the view are the first in memory (see wide_vsh.glsl).
        f.Constants.Scale[2] = -1.0f;
        // Depth from 0 to 1 where glClipControl is there (OpenGL 4.5), otherwise -1 to 1 (which
        // loses W-buffering's 1/W: its values are tiny).
        f.Constants.Scale[3] = ClipControl ? 0.0f : 1.0f;
        if (ClipControl) ClipControl(LowerLeft, ZeroToOne);

        glBindBuffer(GL_UNIFORM_BUFFER, FrameUBO);
        glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(f.Constants), &f.Constants);
        glBindBufferBase(GL_UNIFORM_BUFFER, 0, FrameUBO);
        glBindBufferBase(GL_UNIFORM_BUFFER, 1, DrawUBO);
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, SSBO[0]);
        glBufferData(GL_SHADER_STORAGE_BUFFER, std::max<size_t>(16, f.Vertices.size() * sizeof(WideGpuVertex)), f.Vertices.data(), GL_STREAM_DRAW);
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, SSBO[1]);
        glBufferData(GL_SHADER_STORAGE_BUFFER, std::max<size_t>(16, f.Polygons.size() * sizeof(WideGpuPolygon)), f.Polygons.data(), GL_STREAM_DRAW);
        if (!f.TexVersion || f.TexVersion != TexVersion)
        {
            glBindBuffer(GL_SHADER_STORAGE_BUFFER, SSBO[2]);
            glBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, 512 * 1024, f.TexMem);
            glBindBuffer(GL_SHADER_STORAGE_BUFFER, SSBO[3]);
            glBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, 128 * 1024, f.PalMem);
            TexVersion = f.TexVersion;
        }
        for (int i = 0; i < 4; i++) glBindBufferBase(GL_SHADER_STORAGE_BUFFER, i, SSBO[i]);
        if (ScaleOn) glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 4, ScaledBuf);
        if (f.AtlasOn && TexBuf)
        {
            const WideGpuAtlas& a = f.Atlas;
            glBindBuffer(GL_TEXTURE_BUFFER, AtlasBuf);
            if (!AtlasSynced)
            {
                glBufferSubData(GL_TEXTURE_BUFFER, 0, (GLsizeiptr)a.Used * 4, a.Texels.data());
                AtlasSynced = true;
            }
            else
                for (const auto& [first, n] : a.Uploads)
                    glBufferSubData(GL_TEXTURE_BUFFER, (GLintptr)first * 4, (GLsizeiptr)n * 4, a.Texels.data() + first);
        }
        if (TexBuf)
            for (int i = 0; i < 4; i++)
            {
                glActiveTexture(GL_TEXTURE0 + i);
                glBindTexture(GL_TEXTURE_BUFFER, BufTex[i]);
            }
        glActiveTexture(GL_TEXTURE0);

        glBindFramebuffer(GL_FRAMEBUFFER, MainFBO);
        const GLenum bufs[2] = { GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1 };
        glDrawBuffers(2, bufs);
        glViewport(0, 0, W, H);
        glDisable(GL_SCISSOR_TEST);
        glDisable(GL_CULL_FACE);
        glDisablei(GL_BLEND, 0);
        glColorMaski(0, GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glColorMaski(1, GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glDepthMask(GL_TRUE);
        glStencilMask(0xFF);
        glClearBufferfv(GL_COLOR, 0, f.ClearColor);
        const GLuint attr[4] = { f.ClearDepth, f.ClearFog, 0, 0 };
        glClearBufferuiv(GL_COLOR, 1, attr);
        glClearBufferfi(GL_DEPTH_STENCIL, 0, f.ClearDepthValue, f.ClearStencil);

        glUseProgram(MainProgram);
        glBindVertexArray(EsPaths ? VertexVAO : EmptyVAO);
        glEnable(GL_DEPTH_TEST);
        glEnable(GL_STENCIL_TEST);
        glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE);
        glBlendEquationSeparate(GL_FUNC_ADD, GL_MAX);
        bool earlyBound = false;
        for (const WideGpuDraw& d : f.Draws)
        {
            if (d.Early != earlyBound)
            {
                glUseProgram(d.Early ? EarlyProgram : MainProgram);
                earlyBound = d.Early;
            }
            const u32 params[4] = { d.First, d.Pixels, (u32)d.DepthBias, f.WDepth ? 1u : 0u };
            if (EsPaths) glUniform4ui(DrawLoc[earlyBound ? 1 : 0], params[0], params[1], params[2], params[3]);
            else
            {
                glBindBuffer(GL_UNIFORM_BUFFER, DrawUBO);
                glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(params), params);
            }
            glDepthFunc(f.WDepth ? (d.DepthLequal ? GL_GEQUAL : GL_GREATER) : (d.DepthLequal ? GL_LEQUAL : GL_LESS));
            glDepthMask(d.DepthWrite ? GL_TRUE : GL_FALSE);
            const GLenum func = d.StencilTest == WideGpuStencil::Always ? GL_ALWAYS :
                d.StencilTest == WideGpuStencil::Equal ? GL_EQUAL : GL_NOTEQUAL;
            glStencilFunc(func, d.StencilRef, d.StencilMask);
            glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
            glStencilMask(0xFF);
            if (d.Blend) glEnablei(GL_BLEND, 0);
            else glDisablei(GL_BLEND, 0);
            glColorMaski(1, d.WriteDepthAttr, d.WriteFogAttr, GL_FALSE, GL_FALSE);
            glDrawArrays(GL_TRIANGLES, EsPaths ? (GLint)d.First : 0, d.Count);
        }

        // The final pass, and the picture read back.
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_STENCIL_TEST);
        glDisablei(GL_BLEND, 0);
        if (ClipControl) ClipControl(LowerLeft, 0x935E); // GL_NEGATIVE_ONE_TO_ONE again
        glBindFramebuffer(GL_FRAMEBUFFER, FinalFBO);
        glDrawBuffers(1, bufs);
        glColorMaski(0, GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glUseProgram(FinalProgram);
        if (WorldAALoc >= 0)
            glUniform1i(WorldAALoc, ScaleOn && f.AtlasOn && WideGpuScaleFX.load() >= 3);
        glBindVertexArray(EmptyVAO);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, ColorTex);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, AttrTex);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, FinalFBO);
        glReadBuffer(GL_COLOR_ATTACHMENT0);
        glBindBuffer(GL_PIXEL_PACK_BUFFER, ReadPBO);
        glPixelStorei(GL_PACK_ALIGNMENT, 4);
        // (OpenGL ES reads back RGBA only: there the final pass has swapped red and blue.)
        glReadPixels(0, 0, W, H, EsPaths ? GL_RGBA : GL_BGRA, GL_UNSIGNED_BYTE, nullptr);
        glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
        glFlush();
        const GLenum err = glGetError();
        if (err != GL_NO_ERROR)
        {
            static int reported = 0;
            if (reported++ < 5) fprintf(stderr, "[widegpu] OpenGL error 0x%x\n", err);
        }
        return true;
    }

    void Fetch(int slot) override
    {
        u32* out = Slots[slot].data();
        glBindBuffer(GL_PIXEL_PACK_BUFFER, ReadPBO);
        const void* p = glMapBufferRange(GL_PIXEL_PACK_BUFFER, 0, (GLsizeiptr)W * H * 4, GL_MAP_READ_BIT);
        if (p) memcpy(out, p, (size_t)W * H * 4);
        else memset(out, 0, (size_t)W * H * 4);
        glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
        glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    }

private:
    // ---- Upscaled textures (ScaleFX) ----
    // A texture with see-through parts (a sprite: Pokemon, trainers, effects) goes through the
    // five ScaleFX passes once, when it first shows, and the result stays in ScaledBuf for the
    // fragment shader (WIDE_SCALED in wide_fsh.glsl). ScaleFX only picks among the colours the
    // texture has, so they come out as they went in. Opaque textures (ground, walls, water) are
    // left as the DS has them.
    static constexpr u32 ScaledCapacity = 16 * 1024 * 1024; // texels (64 MB)
    static constexpr u32 ScaleMaxTexels = 4 * 1024 * 1024;  // of one upscaled texture
    static constexpr int ScaleNineMax = 128;                // longest side that gets 9x

    struct ScaledTex
    {
        u32 Offset = ~0u; // in ScaledBuf; ~0 = left as it is
        u16 W = 0, H = 0;
        u8 Factor = 0;
        bool SeeThrough = false; // a sprite, smoothed with Spline36
        bool Stale = false; // decoded again since: upscale it again, into the same place
    };

    struct ScaleWork // the passes' textures for one size
    {
        GLuint Src = 0, Out3 = 0, Work[4] {}, Work9[4] {}, Out9 = 0;
    };

    static GLuint ScaleTexture(GLenum format, int w, int h)
    {
        GLuint t;
        glGenTextures(1, &t);
        glBindTexture(GL_TEXTURE_2D, t);
        glTexStorage2D(GL_TEXTURE_2D, 1, format, w, h);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        // (The passes read neighbours past the edge: they must find the edge texel there.)
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        return t;
    }

    bool InitScale()
    {
        const unsigned char* fs[5] = { scalefx_p0_text, scalefx_p1_text, scalefx_p2_text, scalefx_p3_text, scalefx_p4_text };
        const size_t sizes[5] = { sizeof(scalefx_p0_text), sizeof(scalefx_p1_text), sizeof(scalefx_p2_text),
            sizeof(scalefx_p3_text), sizeof(scalefx_p4_text) };
        // Pass 2 reads the metrics of pass 0 as well, pass 4 the picture as it was before.
        const char* second[5] = { nullptr, nullptr, "Metric", nullptr, "Original" };
        for (int i = 0; i < 5; i++)
        {
            const std::string name = "ScaleFX" + std::to_string(i);
            if (!OpenGL::CompileVertexFragmentProgram(ScaleProg[i], Source(scalefx_vsh_text, sizeof(scalefx_vsh_text)),
                    Source(fs[i], sizes[i]), name.c_str(), {}, {}))
                return false;
            glUseProgram(ScaleProg[i]);
            glUniform1i(glGetUniformLocation(ScaleProg[i], "Source"), 0);
            if (second[i]) glUniform1i(glGetUniformLocation(ScaleProg[i], second[i]), 1);
        }
        glGenFramebuffers(1, &ScaleFBO);
        glGenBuffers(1, &ScaledBuf);
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, ScaledBuf);
        glBufferData(GL_SHADER_STORAGE_BUFFER, (GLsizeiptr)ScaledCapacity * 4, nullptr, GL_DYNAMIC_COPY);
        return glGetError() == GL_NO_ERROR;
    }

    void FreeScale()
    {
        for (auto& [k, w] : ScaleWorks) FreeWork(w);
        ScaleWorks.clear();
        for (GLuint& p : ScaleProg)
            if (p) { glDeleteProgram(p); p = 0; }
        if (ScaleFBO) glDeleteFramebuffers(1, &ScaleFBO);
        if (ScaledBuf) glDeleteBuffers(1, &ScaledBuf);
        ScaleFBO = ScaledBuf = 0;
    }

    static void FreeWork(ScaleWork& w)
    {
        const GLuint all[11] = { w.Src, w.Out3, w.Work[0], w.Work[1], w.Work[2], w.Work[3],
            w.Work9[0], w.Work9[1], w.Work9[2], w.Work9[3], w.Out9 };
        for (GLuint t : all)
            if (t) glDeleteTextures(1, &t);
        w = ScaleWork();
    }

    ScaleWork& WorkFor(int w, int h, bool nine)
    {
        const u32 key = (u32)w << 16 | (u32)h;
        auto it = ScaleWorks.find(key);
        if (it == ScaleWorks.end())
        {
            if (ScaleWorks.size() >= 24)
            {
                for (auto& [k, v] : ScaleWorks) FreeWork(v);
                ScaleWorks.clear();
            }
            it = ScaleWorks.emplace(key, ScaleWork()).first;
        }
        ScaleWork& k = it->second;
        if (!k.Src)
        {
            k.Src = ScaleTexture(GL_RGBA8, w, h);
            // (Metrics and strengths are floats; the packed choices fit 8 bits.)
            k.Work[0] = ScaleTexture(GL_RGBA16F, w, h);
            k.Work[1] = ScaleTexture(GL_RGBA16F, w, h);
            k.Work[2] = ScaleTexture(GL_RGBA8, w, h);
            k.Work[3] = ScaleTexture(GL_RGBA8, w, h);
            k.Out3 = ScaleTexture(GL_RGBA8, w * 3, h * 3);
        }
        if (nine && !k.Out9)
        {
            k.Work9[0] = ScaleTexture(GL_RGBA16F, w * 3, h * 3);
            k.Work9[1] = ScaleTexture(GL_RGBA16F, w * 3, h * 3);
            k.Work9[2] = ScaleTexture(GL_RGBA8, w * 3, h * 3);
            k.Work9[3] = ScaleTexture(GL_RGBA8, w * 3, h * 3);
            k.Out9 = ScaleTexture(GL_RGBA8, w * 9, h * 9);
        }
        return k;
    }

    void ScalePass(int pass, GLuint out, int w, int h, GLuint src0, GLuint src1)
    {
        glBindFramebuffer(GL_FRAMEBUFFER, ScaleFBO);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, out, 0);
        const GLenum buf = GL_COLOR_ATTACHMENT0;
        glDrawBuffers(1, &buf);
        glViewport(0, 0, w, h);
        glUseProgram(ScaleProg[pass]);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, src0);
        if (src1)
        {
            glActiveTexture(GL_TEXTURE1);
            glBindTexture(GL_TEXTURE_2D, src1);
        }
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }

    // One run of the five passes: src (w x h) to out (3w x 3h).
    void ScaleRun(GLuint src, GLuint out, int w, int h, const GLuint (&work)[4])
    {
        ScalePass(0, work[0], w, h, src, 0);
        ScalePass(1, work[1], w, h, work[0], 0);
        ScalePass(2, work[2], w, h, work[1], work[0]);
        ScalePass(3, work[3], w, h, work[2], 0);
        ScalePass(4, out, w * 3, h * 3, work[3], src);
    }

    // Upscales a texture (texels as in the atlas); Offset is ~0 if it is left as it is.
    // reuse: the place of this texture's last upscaling, if it has one of the same size (an
    // animated texture is made again every few frames and must not use up the memory).
    ScaledTex Upscale(const u32* texels, int w, int h, u32 reuse = ~0u)
    {
        ScaledTex r;
        r.W = (u16)w;
        r.H = (u16)h;
        bool seeThrough = false;
        for (size_t i = 0, n = (size_t)w * h; i < n && !seeThrough; i++)
            seeThrough = (texels[i] >> 16) != 31;
        r.SeeThrough = seeThrough;
        if (SpriteMode < 3) return r;
        const bool nine = seeThrough && SpriteMode >= 9 && std::max(w, h) <= ScaleNineMax;
        const int factor = nine ? 9 : 3;
        const u32 size = (u32)w * h * factor * factor;
        if (size > ScaleMaxTexels) return r;
        if (reuse == ~0u && ScaledUsed + size > ScaledCapacity)
        {
            ScaledFull = true; // (everything goes at the next picture: this one's are in use)
            return r;
        }
        std::vector<u32> rgba((size_t)w * h);
        for (size_t i = 0; i < rgba.size(); i++)
        {
            const u32 t = texels[i];
            const u32 r5 = t & 31, g5 = (t >> 5) & 31, b5 = (t >> 10) & 31, a5 = (t >> 16) & 31;
            // (5 bits widened to 8; the shader takes the top 5 again.)
            rgba[i] = ((r5 << 3) | (r5 >> 2)) | (((g5 << 3) | (g5 >> 2)) << 8) |
                (((b5 << 3) | (b5 >> 2)) << 16) | (((a5 << 3) | (a5 >> 2)) << 24);
        }
        ScaleWork& k = WorkFor(w, h, nine);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, k.Src);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_STENCIL_TEST);
        glDisable(GL_BLEND);
        glDisable(GL_SCISSOR_TEST);
        glDisable(GL_CULL_FACE);
        glColorMaski(0, GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glDepthMask(GL_FALSE);
        glBindVertexArray(EmptyVAO);
        ScaleRun(k.Src, k.Out3, w, h, k.Work);
        GLuint result = k.Out3;
        if (nine)
        {
            ScaleRun(k.Out3, k.Out9, w * 3, h * 3, k.Work9);
            result = k.Out9;
        }
        // Into the buffer the shader reads, without coming to the processor.
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, result);
        glBindBuffer(GL_PIXEL_PACK_BUFFER, ScaledBuf);
        glPixelStorei(GL_PACK_ALIGNMENT, 4);
        glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, (void*)(uintptr_t)((size_t)(reuse != ~0u ? reuse : ScaledUsed) * 4));
        glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
        r.Factor = (u8)factor;
        if (reuse != ~0u)
        {
            r.Offset = reuse;
            return r;
        }
        r.Offset = ScaledUsed;
        ScaledUsed += size;
        return r;
    }

    // Before a picture: gives each polygon with an atlas texture its upscaled one, or its own
    // palette back, so the shader decodes it from the texture memory as it does without the atlas.
    void PrepareScaled(WideGpuFrame& f)
    {
        const WideGpuAtlas& a = f.Atlas;
        const int sprites = WideGpuScaleFX.load();
        if (sprites != SpriteMode)
        {
            // (Changed in the menu: what was upscaled, or left alone, is decided again.)
            SpriteMode = sprites;
            ScaledFull = true;
        }
        if (a.Resets != SeenResets || ScaledFull)
        {
            ScaledMap.clear();
            ScaledUsed = 0;
            ScaledFull = false;
            SeenResets = a.Resets;
        }
        for (const auto& [first, n] : a.Uploads)
        {
            auto old = ScaledMap.find(first);
            if (old != ScaledMap.end()) old->second.Stale = true;
        }
        static const bool stats = getenv("SSR_WIDE_GPU_STATS") != nullptr;
        int made = 0;
        for (size_t i = 0; i < f.Polygons.size() && i < f.AtlasRefs.size(); i++)
        {
            WideGpuPolygon& p = f.Polygons[i];
            if (!(p.Flags & 4)) continue;
            const WideGpuFrame::AtlasRef& ref = f.AtlasRefs[i];
            const int w = 8 << ((p.TexParam >> 20) & 7), h = 8 << ((p.TexParam >> 23) & 7);
            auto it = ScaledMap.find(ref.Offset);
            if (it == ScaledMap.end() || it->second.Stale || it->second.W != w || it->second.H != h)
            {
                const u32 reuse = it != ScaledMap.end() && it->second.Stale && it->second.W == w && it->second.H == h ? it->second.Offset : ~0u;
                ScaledTex s = Upscale(a.Texels.data() + ref.Offset, w, h, reuse);
                if (s.Offset != ~0u) made++;
                it = ScaledMap.insert_or_assign(ref.Offset, s).first;
            }
            if (it->second.Offset != ~0u)
            {
                p.TexPalette = it->second.Offset;
                p.Flags = (p.Flags & ~4u) | 8u | ((u32)it->second.Factor << 8);
                if (it->second.SeeThrough) p.Flags |= 4096u;
            }
            else
            {
                p.TexPalette = ref.Palette;
                p.Flags &= ~4u;
            }
        }
        if (stats && made)
            fprintf(stderr, "[widegpu] ScaleFX: %d textures upscaled, %u of %u texels used\n", made, ScaledUsed, ScaledCapacity);
        glActiveTexture(GL_TEXTURE0);
    }

    void FreeTargets()
    {
        if (MainFBO) glDeleteFramebuffers(1, &MainFBO);
        if (FinalFBO) glDeleteFramebuffers(1, &FinalFBO);
        const GLuint tex[3] = { ColorTex, AttrTex, FinalTex };
        glDeleteTextures(3, tex);
        if (DepthRB) glDeleteRenderbuffers(1, &DepthRB);
        MainFBO = FinalFBO = ColorTex = AttrTex = FinalTex = DepthRB = 0;
    }

    static GLuint Texture(GLenum format, int w, int h)
    {
        GLuint t;
        glGenTextures(1, &t);
        glBindTexture(GL_TEXTURE_2D, t);
        // (glTexImage2D: glTexStorage2D is OpenGL 4.2, which the loader does not fetch for OpenGL ES.)
        if (format == GL_RG32UI) glTexImage2D(GL_TEXTURE_2D, 0, GL_RG32UI, w, h, 0, GL_RG_INTEGER, GL_UNSIGNED_INT, nullptr);
        else glTexImage2D(GL_TEXTURE_2D, 0, format, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        return t;
    }

    void MakeTargets(int w, int h)
    {
        FreeTargets();
        W = w;
        H = h;
        ColorTex = Texture(GL_RGBA8, w, h);
        AttrTex = Texture(GL_RG32UI, w, h);
        FinalTex = Texture(GL_RGBA8, w, h);
        glGenRenderbuffers(1, &DepthRB);
        glBindRenderbuffer(GL_RENDERBUFFER, DepthRB);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH32F_STENCIL8, w, h);
        glGenFramebuffers(1, &MainFBO);
        glBindFramebuffer(GL_FRAMEBUFFER, MainFBO);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, ColorTex, 0);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D, AttrTex, 0);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, DepthRB);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) fprintf(stderr, "[widegpu] main framebuffer incomplete\n");
        glGenFramebuffers(1, &FinalFBO);
        glBindFramebuffer(GL_FRAMEBUFFER, FinalFBO);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, FinalTex, 0);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) fprintf(stderr, "[widegpu] final framebuffer incomplete\n");
        glBindBuffer(GL_PIXEL_PACK_BUFFER, ReadPBO);
        glBufferData(GL_PIXEL_PACK_BUFFER, (size_t)w * h * 4, nullptr, GL_STREAM_READ);
        glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    }

    GLint WorldAALoc = -1;
    GLuint MainProgram = 0, EarlyProgram = 0, FinalProgram = 0;
    GLint DrawLoc[2] { -1, -1 };
    GLuint FrameUBO = 0, DrawUBO = 0, SSBO[4] {}, ReadPBO = 0, EmptyVAO = 0, VertexVAO = 0;
    GLuint BufTex[4] {};   // the texture memory as bytes and 16-bit texels, the palette memory, the atlas (WIDE_TEXBUF)
    GLuint AtlasBuf = 0;
    bool TexBuf = false, AtlasSynced = false;
    bool Small = false, ScaledFull = false;
    std::atomic<bool> ScaleOn { false };
    int SpriteMode = -1; // the settings the upscaled textures were made with
    GLuint ScaleProg[5] {}, ScaleFBO = 0, ScaledBuf = 0;
    u32 ScaledUsed = 0, SeenResets = 0;
    std::unordered_map<u32, ScaledTex> ScaledMap;  // by the texture's place in the atlas
    std::unordered_map<u32, ScaleWork> ScaleWorks; // by size
    GLuint MainFBO = 0, FinalFBO = 0, ColorTex = 0, AttrTex = 0, FinalTex = 0, DepthRB = 0;
    int W = 0, H = 0;
    ClipControlFn ClipControl = nullptr;
    std::vector<u32> Slots[3];
    std::vector<std::pair<std::vector<u32>, u64>> RetiredBufs; // (given up at a size change, and when: see Target)
    u64 TargetCalls = 0;
    u64 TexVersion = 0;
};
}

namespace
{
#ifdef __ANDROID__
// A phone's processor has small cores beside its fast ones, and the system likes to put a thread
// that mostly waits on a small one at a low clock. This thread's work is short but the emulation
// waits for it (the picture's draw calls and its copy out of the graphics chip: now and then 6 to
// 11 ms instead of 2, a frame shown late). So it is kept off the smallest cores: those whose top
// clock is the lowest of all, when the cores differ. SSR_WIDEGPU_ANYCORE=1 leaves it alone.
void KeepOffSmallCores()
{
    if (getenv("SSR_WIDEGPU_ANYCORE")) return;
    long top[64] {}, lowest = 0, highest = 0;
    int n = 0;
    for (; n < 64; n++)
    {
        char path[96];
        snprintf(path, sizeof(path), "/sys/devices/system/cpu/cpu%d/cpufreq/cpuinfo_max_freq", n);
        FILE* f = fopen(path, "r");
        if (!f) break;
        if (fscanf(f, "%ld", &top[n]) != 1) top[n] = 0;
        fclose(f);
        if (!n || top[n] < lowest) lowest = top[n];
        if (top[n] > highest) highest = top[n];
    }
    if (n < 2 || lowest == highest || lowest <= 0) return;
    cpu_set_t set;
    CPU_ZERO(&set);
    int kept = 0;
    for (int i = 0; i < n; i++)
        if (top[i] > lowest)
        {
            CPU_SET(i, &set);
            kept++;
        }
    if (kept && sched_setaffinity(0, sizeof(set), &set) == 0)
        fprintf(stderr, "[widegpu] its thread keeps to the %d faster cores of %d\n", kept, n);
}
#endif

// WideGpuGL on a thread of its own, its context current there for as long as it runs. Submit
// copies the frame (and the texture memory it is drawn from) and hands it over; the thread draws
// it and copies the picture into Target's memory; Fetch waits for that.
class WideGpuGLWorker : public WideGpuBackend
{
public:
    const char* Name() const override { return "OpenGL"; }

    explicit WideGpuGLWorker(bool small) : Small(small) {}

    bool TakesAtlas() const override { return Ready && Inner && Inner->TakesAtlas(); }

    bool Start(std::string& info)
    {
        Thread = std::thread([this] { Run(); });
        std::unique_lock<std::mutex> lock(Mutex);
        Changed.wait(lock, [this] { return Ready || Failed; });
        info = Info;
        return Ready;
    }

    ~WideGpuGLWorker() override
    {
        {
            std::lock_guard<std::mutex> lock(Mutex);
            Quit = true;
        }
        Changed.notify_all();
        if (Thread.joinable()) Thread.join();
    }

    u32* Target(int slot, int w, int h) override
    {
        // (No OpenGL here: the memory is the processor's. The slot asked for is never the one
        // the thread is writing, which Fetch has waited for before a new one is prepared.)
        return Inner ? Inner->Target(slot, w, h) : nullptr;
    }

    bool Submit(WideGpuFrame& f, int slot) override
    {
        Fetch(PendingSlot); // (one picture at a time)
        Frame.W = f.W;
        Frame.H = f.H;
        Frame.Constants = f.Constants;
        Frame.Vertices = f.Vertices;
        Frame.Polygons = f.Polygons;
        Frame.Draws = f.Draws;
        memcpy(Frame.ClearColor, f.ClearColor, sizeof(Frame.ClearColor));
        Frame.ClearDepth = f.ClearDepth;
        Frame.WDepth = f.WDepth;
        Frame.ClearDepthValue = f.ClearDepthValue;
        Frame.ClearFog = f.ClearFog;
        Frame.ClearStencil = f.ClearStencil;
        Frame.TexVersion = f.TexVersion;
        if (!f.TexVersion || f.TexVersion != CopiedTexVersion)
        {
            memcpy(Tex.data(), f.TexMem, Tex.size());
            memcpy(Pal.data(), f.PalMem, Pal.size());
            CopiedTexVersion = f.TexVersion;
        }
        Frame.TexMem = Tex.data();
        Frame.PalMem = Pal.data();
        // The atlas, for the upscaled textures (WideGpuGL takes it for nothing else): what was
        // decoded for this picture is copied, the rest is here from the pictures before.
        Frame.AtlasOn = f.AtlasOn && TakesAtlas();
        if (Frame.AtlasOn)
        {
            WideGpuAtlas& d = Frame.Atlas;
            const WideGpuAtlas& a = f.Atlas;
            if (d.Texels.empty()) d.Texels.resize(WideGpuAtlas::Capacity);
            if (!AtlasCopied)
            {
                memcpy(d.Texels.data(), a.Texels.data(), (size_t)a.Used * 4);
                AtlasCopied = true;
            }
            else
                for (const auto& [first, n] : a.Uploads)
                    memcpy(d.Texels.data() + first, a.Texels.data() + first, (size_t)n * 4);
            d.Used = a.Used;
            d.Resets = a.Resets;
            d.Uploads = a.Uploads;
            Frame.AtlasRefs = f.AtlasRefs;
        }
        {
            std::lock_guard<std::mutex> lock(Mutex);
            WorkSlot = slot;
            Work = true;
            Finished = false;
        }
        PendingSlot = slot;
        Changed.notify_all();
        // The direction of y the backend draws in, as WideGpuGL's Submit sets it.
        f.Constants.Scale[2] = -1.0f;
        return true;
    }

    void Fetch(int /*slot*/) override
    {
        std::unique_lock<std::mutex> lock(Mutex);
        Changed.wait(lock, [this] { return !Work || Finished || Failed; });
    }

    bool Done(int /*slot*/) override
    {
        std::lock_guard<std::mutex> lock(Mutex);
        return !Work || Finished;
    }

private:
    void Run()
    {
#ifdef __ANDROID__
        KeepOffSmallCores();
#endif
        std::string info;
        bool ok = GLThreadRenderer::CreateContext && GLThreadRenderer::CreateContext(info);
        if (ok)
        {
            Inner.reset(new WideGpuGL(Small));
            ok = Inner->Init(info);
            if (!ok) Inner.reset();
        }
        else if (!GLThreadRenderer::CreateContext)
            info = "no OpenGL context in this build";
        {
            std::lock_guard<std::mutex> lock(Mutex);
            Info = info;
            Ready = ok;
            Failed = !ok;
        }
        Changed.notify_all();
        while (ok)
        {
            int slot;
            {
                std::unique_lock<std::mutex> lock(Mutex);
                Changed.wait(lock, [this] { return Quit || (Work && !Finished); });
                if (Quit) break;
                slot = WorkSlot;
            }
            Inner->Submit(Frame, slot);
            Inner->Fetch(slot);
            {
                std::lock_guard<std::mutex> lock(Mutex);
                Finished = true;
            }
            Changed.notify_all();
        }
        // (Its OpenGL objects belong to this thread's context, which is then let go of, so that
        // another thread can make a new one.)
        Inner.reset();
        if (WideGpuGLRelease) WideGpuGLRelease();
    }

    std::thread Thread;
    std::mutex Mutex;
    std::condition_variable Changed;
    bool Ready = false, Failed = false, Quit = false, Work = false, Finished = false;
    int WorkSlot = 0, PendingSlot = 0;
    std::string Info;
    std::unique_ptr<WideGpuGL> Inner;
    WideGpuFrame Frame;
    std::vector<u8> Tex = std::vector<u8>(512 * 1024), Pal = std::vector<u8>(128 * 1024);
    u64 CopiedTexVersion = 0;
    bool Small, AtlasCopied = false;
};
}

// ScaleFX for the 2D pieces: the same five passes as the textures', on a context of the frontend's
// own (see UiScaler), for one picture at a time.
namespace
{
class UiScalerGL : public UiScaler
{
public:
    ~UiScalerGL() override
    {
        if (!WideGpuUiContextEnter) return;
        WideGpuUiContextEnter();
        for (auto& [k, w] : Works) Free(w);
        for (auto& [k, tex] : SplineOuts) glDeleteTextures(1, &tex);
        if (WorldSrc) glDeleteTextures(1, &WorldSrc);
        if (SplineProg) glDeleteProgram(SplineProg);
        for (GLuint p : Prog)
            if (p) glDeleteProgram(p);
        if (FBO) glDeleteFramebuffers(1, &FBO);
        if (VAO) glDeleteVertexArrays(1, &VAO);
        WideGpuUiContextLeave();
    }

    bool Init(std::string& info)
    {
        if (!WideGpuUiContextCreate || !WideGpuUiContextEnter || !WideGpuUiContextLeave)
        {
            info = "no second OpenGL context in this build";
            return false;
        }
        if (!WideGpuUiContextCreate(info)) return false;
        WideGpuUiContextEnter();
        const bool ok = Compile(info);
        WideGpuUiContextLeave();
        return ok;
    }

    bool Scale(const u32* argb, int w, int h, int factor, int dstW, int dstH, std::vector<u32>& out) override
    {
        WideGpuUiContextEnter();
        const bool nine = factor >= 9;
        // Factor 1 is the already rendered world. Allocate only its input,
        // never the much larger ScaleFX intermediate textures.
        Work* work = factor == 1 ? nullptr : &WorkFor(w, h, nine);
        if (!work && (w != WorldW || h != WorldH))
        {
            if (WorldSrc) glDeleteTextures(1, &WorldSrc);
            WorldSrc = Tex(GL_RGBA8, w, h);
            WorldW = w;
            WorldH = h;
        }
        GLuint result = work ? work->Src : WorldSrc;
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glPixelStorei(GL_PACK_ALIGNMENT, 4);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, result);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, argb);
        glBindVertexArray(VAO);
        if (work)
        {
            Run(result, work->Out3, w, h, work->Work);
            result = work->Out3;
            if (nine)
            {
                Run(result, work->Out9, w * 3, h * 3, work->Work9);
                result = work->Out9;
            }
        }
        int outW = w * factor, outH = h * factor;
        if (dstW > 0 && dstH > 0 && SplineProg)
        {
            // Resampled to the size it is drawn at: 6 x 6 taps of Spline36, weighted by alpha so
            // that the colour of see-through pixels does not leak in.
            const u32 key = (u32)dstW << 16 | (u32)dstH;
            GLuint& dst = SplineOuts[key];
            if (!dst)
            {
                if (SplineOuts.size() > 12)
                {
                    for (auto& [kk, t] : SplineOuts)
                        if (kk != key && t) glDeleteTextures(1, &t);
                    for (auto it = SplineOuts.begin(); it != SplineOuts.end();)
                        it = it->first == key ? std::next(it) : SplineOuts.erase(it);
                }
                dst = Tex(GL_RGBA8, dstW, dstH);
            }
            glBindFramebuffer(GL_FRAMEBUFFER, FBO);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, dst, 0);
            const GLenum buf = GL_COLOR_ATTACHMENT0;
            glDrawBuffers(1, &buf);
            glViewport(0, 0, dstW, dstH);
            glUseProgram(SplineProg);
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, result);
            glUniform1i(SplineWorld, factor == 1);
            glUniform2f(SplineScale, (float)(w * factor) / (float)dstW, (float)(h * factor) / (float)dstH);
            glDrawArrays(GL_TRIANGLES, 0, 3);
            result = dst;
            outW = dstW;
            outH = dstH;
        }
        out.resize((size_t)outW * outH);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glBindTexture(GL_TEXTURE_2D, result);
        glGetTexImage(GL_TEXTURE_2D, 0, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, out.data());
        const bool ok = glGetError() == GL_NO_ERROR;
        WideGpuUiContextLeave();
        return ok;
    }

private:
    struct Work
    {
        GLuint Src = 0, Out3 = 0, Work[4] {}, Work9[4] {}, Out9 = 0;
    };

    static GLuint Tex(GLenum format, int w, int h)
    {
        GLuint t;
        glGenTextures(1, &t);
        glBindTexture(GL_TEXTURE_2D, t);
        glTexStorage2D(GL_TEXTURE_2D, 1, format, w, h);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        return t;
    }

    static void Free(Work& w)
    {
        const GLuint all[11] = { w.Src, w.Out3, w.Work[0], w.Work[1], w.Work[2], w.Work[3],
            w.Work9[0], w.Work9[1], w.Work9[2], w.Work9[3], w.Out9 };
        for (GLuint t : all)
            if (t) glDeleteTextures(1, &t);
        w = Work();
    }

    bool Compile(std::string& info)
    {
        const unsigned char* fs[5] = { scalefx_p0_text, scalefx_p1_text, scalefx_p2_text, scalefx_p3_text, scalefx_p4_text };
        const size_t sizes[5] = { sizeof(scalefx_p0_text), sizeof(scalefx_p1_text), sizeof(scalefx_p2_text),
            sizeof(scalefx_p3_text), sizeof(scalefx_p4_text) };
        const char* second[5] = { nullptr, nullptr, "Metric", nullptr, "Original" };
        for (int i = 0; i < 5; i++)
        {
            const std::string name = "UiScaleFX" + std::to_string(i);
            if (!OpenGL::CompileVertexFragmentProgram(Prog[i], Source(scalefx_vsh_text, sizeof(scalefx_vsh_text)),
                    Source(fs[i], sizes[i]), name.c_str(), {}, {}))
            {
                info = "the ScaleFX shaders did not compile";
                return false;
            }
            glUseProgram(Prog[i]);
            glUniform1i(glGetUniformLocation(Prog[i], "Source"), 0);
            if (second[i]) glUniform1i(glGetUniformLocation(Prog[i], second[i]), 1);
        }
        {
            static const char* splineFs = R"GLSL(#version 140
uniform sampler2D Source;
uniform bool uWorld;
uniform vec2 uScale; // source size / destination size
out vec4 oColor;

float W(float x)
{
    if (x < 1.0) return ((13.0 / 11.0 * x - 453.0 / 209.0) * x - 3.0 / 209.0) * x + 1.0;
    if (x < 2.0)
    {
        x -= 1.0;
        return ((-6.0 / 11.0 * x + 270.0 / 209.0) * x - 156.0 / 209.0) * x;
    }
    if (x < 3.0)
    {
        x -= 2.0;
        return ((1.0 / 11.0 * x - 45.0 / 209.0) * x + 26.0 / 209.0) * x;
    }
    return 0.0;
}

void main()
{
    vec2 pos = gl_FragCoord.xy * uScale - 0.5;
    vec2 ip = floor(pos), fr = pos - ip;
    ivec2 hi = textureSize(Source, 0) - 1;
    // Widen the footprint when reducing the world to the window size.
    vec2 footprint = uWorld ? max(vec2(1.0), uScale) : vec2(1.0);
    float wx[6], wy[6];
    for (int k = 0; k < 6; k++)
    {
        wx[k] = W(abs(float(k - 2) - fr.x) / footprint.x);
        wy[k] = W(abs(float(k - 2) - fr.y) / footprint.y);
    }
    vec3 acc = vec3(0.0);
    float sa = 0.0, sw = 0.0;
    for (int j = 0; j < 6; j++)
        for (int i = 0; i < 6; i++)
        {
            float w = wx[i] * wy[j];
            vec4 t = texelFetch(Source, clamp(ivec2(ip) + ivec2(i - 2, j - 2), ivec2(0), hi), 0);
            acc += t.rgb * (t.a * w);
            sa += t.a * w;
            sw += w;
        }
    vec3 c = sa > 1e-4 ? acc / sa : texelFetch(Source, clamp(ivec2(ip), ivec2(0), hi), 0).rgb;
    oColor = vec4(clamp(c, 0.0, 1.0), clamp(sa / sw, 0.0, 1.0));
}
)GLSL";
            if (!OpenGL::CompileVertexFragmentProgram(SplineProg, Source(scalefx_vsh_text, sizeof(scalefx_vsh_text)),
                    std::string(splineFs), "UiSpline36", {}, {}))
            {
                info = "the Spline36 shader did not compile";
                return false;
            }
            glUseProgram(SplineProg);
            glUniform1i(glGetUniformLocation(SplineProg, "Source"), 0);
            SplineWorld = glGetUniformLocation(SplineProg, "uWorld");
            SplineScale = glGetUniformLocation(SplineProg, "uScale");
        }
        glGenFramebuffers(1, &FBO);
        glGenVertexArrays(1, &VAO);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_BLEND);
        glDisable(GL_CULL_FACE);
        glDisable(GL_SCISSOR_TEST);
        return glGetError() == GL_NO_ERROR;
    }

    Work& WorkFor(int w, int h, bool nine)
    {
        const u32 key = (u32)w << 16 | (u32)h;
        auto it = Works.find(key);
        if (it == Works.end())
        {
            if (Works.size() >= 8)
            {
                for (auto& [k, v] : Works) Free(v);
                Works.clear();
            }
            it = Works.emplace(key, Work()).first;
        }
        Work& k = it->second;
        if (!k.Src)
        {
            k.Src = Tex(GL_RGBA8, w, h);
            k.Work[0] = Tex(GL_RGBA16F, w, h);
            k.Work[1] = Tex(GL_RGBA16F, w, h);
            k.Work[2] = Tex(GL_RGBA8, w, h);
            k.Work[3] = Tex(GL_RGBA8, w, h);
            k.Out3 = Tex(GL_RGBA8, w * 3, h * 3);
        }
        if (nine && !k.Out9)
        {
            k.Work9[0] = Tex(GL_RGBA16F, w * 3, h * 3);
            k.Work9[1] = Tex(GL_RGBA16F, w * 3, h * 3);
            k.Work9[2] = Tex(GL_RGBA8, w * 3, h * 3);
            k.Work9[3] = Tex(GL_RGBA8, w * 3, h * 3);
            k.Out9 = Tex(GL_RGBA8, w * 9, h * 9);
        }
        return k;
    }

    void Pass(int pass, GLuint out, int w, int h, GLuint src0, GLuint src1)
    {
        glBindFramebuffer(GL_FRAMEBUFFER, FBO);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, out, 0);
        const GLenum buf = GL_COLOR_ATTACHMENT0;
        glDrawBuffers(1, &buf);
        glViewport(0, 0, w, h);
        glUseProgram(Prog[pass]);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, src0);
        if (src1)
        {
            glActiveTexture(GL_TEXTURE1);
            glBindTexture(GL_TEXTURE_2D, src1);
            glActiveTexture(GL_TEXTURE0);
        }
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }

    void Run(GLuint src, GLuint out, int w, int h, const GLuint (&work)[4])
    {
        Pass(0, work[0], w, h, src, 0);
        Pass(1, work[1], w, h, work[0], 0);
        Pass(2, work[2], w, h, work[1], work[0]);
        Pass(3, work[3], w, h, work[2], 0);
        Pass(4, out, w * 3, h * 3, work[3], src);
    }

    GLuint Prog[5] {}, FBO = 0, VAO = 0, SplineProg = 0;
    GLuint WorldSrc = 0;
    int WorldW = 0, WorldH = 0;
    GLint SplineScale = -1, SplineWorld = -1;
    std::unordered_map<u32, Work> Works;
    std::unordered_map<u32, GLuint> SplineOuts; // by size
};
}

bool (*WideGpuUiContextCreate)(std::string& info) = nullptr;
void (*WideGpuUiContextEnter)() = nullptr;
void (*WideGpuUiContextLeave)() = nullptr;

std::unique_ptr<UiScaler> WideGpuMakeUiScaler(std::string& info)
{
    std::unique_ptr<UiScalerGL> s(new UiScalerGL());
    if (!s->Init(info)) return nullptr;
    return s;
}

std::unique_ptr<WideGpuBackend> WideGpuMakeGL(std::string& info, bool small)
{
    if (!GLThreadRenderer::CreateContext)
    {
        info = "no OpenGL context in this build";
        return nullptr;
    }
    if (WideGpuGLThreaded)
    {
        std::unique_ptr<WideGpuGLWorker> w(new WideGpuGLWorker(small));
        if (!w->Start(info)) return nullptr;
        return w;
    }
    // One context for every renderer (it stays current on this thread).
    static bool haveContext = false;
    if (!haveContext && !GLThreadRenderer::CreateContext(info)) return nullptr;
    haveContext = true;
    std::unique_ptr<WideGpuGL> r(new WideGpuGL(small));
    if (!r->Init(info)) return nullptr;
    return r;
}

#ifdef __ANDROID__
// The same for the software renderer's 3D thread (GPU3D_Soft.cpp). While fast forwarding it draws
// one picture in several frames, mostly waits, and was put on a small core: 12 ms a picture
// instead of 4, with the emulation waiting for it.
void SsrKeepThreadOffSmallCores() { KeepOffSmallCores(); }
#endif
}
#endif
