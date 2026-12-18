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
#include <chrono>
#include "GPU3D_WideGpu.h"

#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <thread>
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

namespace melonDS
{
void* (*WideGpuGLGetProc)(const char* name) = nullptr;
bool WideGpuGLThreaded = false;
void (*WideGpuGLRelease)() = nullptr;
#ifdef __ANDROID__
bool (*WideGpuGLCreateShared)(std::string& info) = nullptr;
std::atomic<bool> WideZcWantPixels { false };

namespace
{
// SSR_WIDE_ZEROCOPY (GPU3D_WideGpu.h): each slot's picture and where it is, shared by the
// worker's thread and the frontend's (under ZcMutex).
struct ZcSlot
{
    GLuint Offered = 0;          // the frontend's texture for the slot's next pictures
    int OfferedW = 0, OfferedH = 0;
    GLsync ReadFence = nullptr;  // after the frontend's last draws from the slot's texture
    u32* Pixels = nullptr;       // the slot's memory (Target)
    int W = 0, H = 0;
    GLuint Drawn = 0;            // the texture the slot's picture is in (0: only in the memory)
    GLuint Drawing = 0;          // the texture the worker is drawing into now
    bool HasPixels = true;       // the memory holds the picture too
};
std::mutex ZcMutex;
ZcSlot Zc[3];
bool ZcOn = false; // a worker draws into the frontend's textures
GLuint ZcHeld = 0; // the frontend's last world picture, kept across renderer restarts

void ZcRelease(bool inContext)
{
    std::lock_guard<std::mutex> lock(ZcMutex);
    for (ZcSlot& z : Zc)
    {
        if (z.ReadFence && inContext) glDeleteSync(z.ReadFence);
        z = ZcSlot();
    }
    ZcOn = false;
}
}
#endif

namespace
{
typedef void (*ClipControlFn)(GLenum origin, GLenum depth);
typedef void (*InvalidateFn)(GLenum target, GLsizei count, const GLenum* attachments);
#ifdef __ANDROID__
typedef void (*MemoryBarrierFn)(GLbitfield barriers);
constexpr GLbitfield BufferUpdateBarrierBit = 0x00000200u; // GL_BUFFER_UPDATE_BARRIER_BIT
#endif
// (SSR_WIDE_PROF: the graphics chip's own clock, GL_TIMESTAMP_EXT. Not core in OpenGL ES 3.2.)
typedef void (*GenQueriesFn)(GLsizei n, GLuint* ids);
typedef void (*DeleteQueriesFn)(GLsizei n, const GLuint* ids);
typedef void (*QueryCounterFn)(GLuint id, GLenum target);
typedef void (*GetQueryObjectui64vFn)(GLuint id, GLenum pname, unsigned long long* params);
typedef void (*GetQueryObjectuivFn)(GLuint id, GLenum pname, GLuint* params);
constexpr GLenum LowerLeft = 0x8CA1, ZeroToOne = 0x935F; // GL_LOWER_LEFT, GL_ZERO_TO_ONE
constexpr GLenum TimestampExt = 0x8E28, GpuDisjointExt = 0x8FBB, QueryResult = 0x8866; // GL_TIMESTAMP_EXT, GL_GPU_DISJOINT_EXT, GL_QUERY_RESULT
constexpr GLenum QueryAvailable = 0x8867; // GL_QUERY_RESULT_AVAILABLE

// (SSR_WIDE_PROF=1: where a picture's time goes. See WideGpuGL::Report.)
bool WideProf()
{
    static const bool on = getenv("SSR_WIDE_PROF") != nullptr;
    return on;
}

// (Milliseconds on the processor's clock, for the same report. Not the graphics chip's.)
double WideNowMs()
{
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// (SSR_WIDE_PROF=1: the steps of recording one picture, and of fetching it, on the processor's
// clock. A step is charged the time from its own Mark to the next one's, so a call that waits for
// the graphics chip lands in the step that makes it, whatever it is called. Max as well as mean: a
// wait that happens once in ten pictures is invisible in a mean. Without the switch every Mark is
// one bool test, and nothing is timed.)
enum WideStep
{
    StMakeTargets, StQueries, StClip, StFrameUniform, StVertices, StPolygons, StTexMemory,
    StSsbo, StAtlas, StTexBinds, StPassSetup, StClear, StMainState, StDraws, StDsInvalidate,
    StFinalState, StZcBegin, StFinalSetup, StFinalDraw, StEdgeRead, StFence, StFlush, StError,
    StReadBack, StCount
};
const char* const WideStepNames[StCount] = {
    "make targets", "queries", "clip control", "frame uniform", "vertex upload",
    "polygon upload", "texture memory", "ssbo bases", "atlas", "texture binds", "pass setup",
    "clears", "main state", "draws", "depth invalidate", "final state", "zc begin+attach",
    "final setup", "final draw", "edge reads", "fence", "flush", "check error", "picture read"
};
// (The fetch: waiting for the fence, reading the edge pixels, and reading the graphics chip's
// timestamps. The last slot is the whole of Fetch, so the parts can be seen to add up to it.)
enum WideFetchStep { WfFence, WfEdges, WfRead, WfQueries, WfTotal, WfCount };
const char* const WideFetchNames[WfCount] = { "fence wait", "edge read", "picture read", "query read", "total" };

class WideSteps
{
public:
    WideSteps(const char* const* names, int count) : Names(names), Count(count) {}
    void Start(bool on)
    {
        On = on;
        Open = -1;
        if (on) At = WideNowMs();
    }
    // (Closes the open step and opens `next`.)
    void Mark(int next)
    {
        if (!On) return;
        const double t = WideNowMs();
        Note(Open, t - At);
        Open = next;
        At = t;
    }
    void Add(int step, double ms) { if (On) Note(step, ms); }
    void Stop()
    {
        if (!On) return;
        Note(Open, WideNowMs() - At);
        Open = -1;
    }
    void Print(const char* what, int w, int h, unsigned n)
    {
        if (!On) return;
        fprintf(stderr, "[wide] %dx%d %s, over %u (mean/max ms):", w, h, what, n);
        for (int i = 0; i < Count; i++)
            if (Mean[i] > 0 || Max[i] > 0) fprintf(stderr, " %s %.2f/%.2f", Names[i], Mean[i] / (double)n, Max[i]);
        fprintf(stderr, "\n");
        for (int i = 0; i < Count; i++) Mean[i] = Max[i] = 0;
    }

private:
    void Note(int step, double ms)
    {
        if (step < 0 || step >= Count) return;
        Mean[step] += ms;
        if (ms > Max[step]) Max[step] = ms;
    }
    const char* const* Names;
    int Count;
    bool On = false;
    int Open = -1;
    double At = 0;
    double Mean[32] {}, Max[32] {};
};

// The shaders are written for deko3D's compiler (GLSL 4.60); OpenGL 4.3 takes them as 4.30,
// OpenGL ES 3.2 as 3.20 es with its precisions named and WIDE_ES defined (wide_vsh.glsl).
std::string Source(const unsigned char* text, size_t size, bool isES, bool esPaths)
{
    std::string s(reinterpret_cast<const char*>(text), size);
    const size_t at = s.find("#version 460");
    if (at != std::string::npos)
        s.replace(at, 12, isES ? "#version 320 es\n#define WIDE_ES 1\nprecision highp float;\nprecision highp int;\n"
                                 "precision highp sampler2D;\nprecision highp usampler2D;\nprecision highp usamplerBuffer;"
                               : esPaths ? "#version 430 core\n#define WIDE_ES 1" : "#version 430 core");
    return s;
}

// The same with a #define after the #version line (a variant: see wide_fsh.glsl).
std::string Variant(std::string s, const char* define)
{
    const size_t eol = s.find('\n');
    s.insert(eol + 1, std::string("#define ") + define + " 1\n");
    return s;
}

// The same with one line of it rewritten (a variant the shader files hold no #ifdef for). The
// line has to be in the text exactly once: a shader that has moved fails Init rather than
// compiling something else.
std::string Rewrite(std::string s, const char* from, const char* to, bool& ok)
{
    const size_t at = s.find(from);
    if (at == std::string::npos || s.find(from, at + 1) != std::string::npos)
    {
        ok = false;
        return s;
    }
    s.replace(at, strlen(from), to);
    return s;
}

// wide_fsh.glsl with the second target's output made a local: the compiler then has no reader
// for the depth conversion and the packing that fill it and leaves them out (one output fewer a
// pixel; that target is not attached on these pictures, so no byte was written to it anyway).
// For the pictures whose fog cannot read that target only: Submit's fogTarget, which is the same
// expression as final_fsh.glsl's guard, and there the target is not attached either (NoFogFBO).
std::string WithoutAttrOutput(std::string s, bool& ok)
{
    s = Rewrite(s, "layout (location = 1) out uvec4 oAttr;", "uvec4 oAttr; // (no target: WithoutAttrOutput)", ok);
    return Rewrite(s, "layout (location = 1) out uvec2 oAttr;", "uvec2 oAttr; // (no target: WithoutAttrOutput)", ok);
}

// final_fsh.glsl with the attribute target's fetch made a constant, for the same pictures: with
// the fog's guard false the texel is read by nothing, and a constant there folds the guard's
// body away as well.
std::string WithoutAttrFetch(std::string s, bool& ok)
{
    s = Rewrite(s, "uvec4 packedAttr = texelFetch(uAttr, p, 0);", "uvec4 packedAttr = uvec4(0u); // (fog off: WithoutAttrFetch)", ok);
    return Rewrite(s, "uvec2 attr = texelFetch(uAttr, p, 0).xy;", "uvec2 attr = uvec2(0u); // (fog off: WithoutAttrFetch)", ok);
}

class WideGpuGL : public WideGpuBackend
{
public:
    const char* Name() const override { return "OpenGL"; }

    bool Init(std::string& info)
    {
        // (SSR_WIDEGPU_SHADER=texbuf: the Switch's variant, the texture memory read as buffer
        // textures, to check its pictures here.)
        const char* glVersion = (const char*)glGetString(GL_VERSION);
        IsES = glVersion && strstr(glVersion, "OpenGL ES");
        EsPaths = IsES || getenv("SSR_WIDEGPU_ES") != nullptr;
        // (Qualcomm's Adreno: the 4-byte edge check below is for its driver, where reading the
        // picture's two edge columns back stalls; on other chips the readback is as fast or faster.)
        const char* glRenderer = (const char*)glGetString(GL_RENDERER);
        Adreno = glRenderer && strstr(glRenderer, "Adreno");
        fprintf(stderr, "[widegpu] graphics chip: %s%s\n", glRenderer ? glRenderer : "(unknown)", Adreno ? " (Adreno)" : "");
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
        // OpenGL ES (a phone): the buffer-texture shader and its decoded textures by default,
        // 9.2 -> 8.4 ms a 720-line picture on an Adreno, the same pixels (SSR_WIDEGPU_SHADER=ssbo:
        // the storage-buffer one).
        TexBuf = variant ? !strcmp(variant, "texbuf") : IsES;
        std::string vsh = Source(wide_vsh_text, sizeof(wide_vsh_text), IsES, EsPaths);
        std::string fsh = Source(wide_fsh_text, sizeof(wide_fsh_text), IsES, EsPaths);
        if (TexBuf)
        {
            fsh = Variant(fsh, "WIDE_TEXBUF");
            fprintf(stderr, "[widegpu] OpenGL: the buffer-texture fragment shader\n");
        }
        // (SSR_WIDEGPU_ATTR8=1: the depth and fog flag in an RGB10_A2UI target, 4 bytes a pixel,
        // instead of RG32UI, 8: less tile memory a pixel on a tiled graphics chip, and half the
        // bytes written out and read back by the final pass. The same values: wide_fsh.glsl.)
        // On by default with OpenGL ES (a phone); SSR_WIDEGPU_ATTR8=0 or 1 chooses.
        static const char* attr8Env = getenv("SSR_WIDEGPU_ATTR8");
        AttrPacked = attr8Env ? attr8Env[0] == '1' : IsES;
        if (AttrPacked)
        {
            fsh = Variant(fsh, "WIDE_ATTR_PACKED");
            fprintf(stderr, "[widegpu] OpenGL: depth and fog in RGB10_A2UI (SSR_WIDEGPU_ATTR8)\n");
        }
#ifdef __ANDROID__
        if (ZeroCopy && WideGpuGLGetProc)
        {
            const char* edgeEnv = getenv("SSR_WIDEGPU_EDGE_SSBO");
            const bool edgeSsboWanted = edgeEnv ? strcmp(edgeEnv, "0") != 0 : Adreno;
            if (edgeSsboWanted) MemoryBarrier = (MemoryBarrierFn)WideGpuGLGetProc("glMemoryBarrier");
            EdgeSsbo = MemoryBarrier != nullptr;
            if (EdgeSsbo) fprintf(stderr, "[widegpu] zero copy: 4-byte SSBO edge check (replaces 1xH edge readbacks)\n");
        }
#endif
        std::string finalVsh = Source(final_vsh_text, sizeof(final_vsh_text), IsES, EsPaths);
        std::string finalFsh = Source(final_fsh_text, sizeof(final_fsh_text), IsES, EsPaths);
        if (EsPaths) finalFsh = Variant(finalFsh, "WIDE_SWAP_RB");
        if (AttrPacked) finalFsh = Variant(finalFsh, "WIDE_ATTR_PACKED");
#ifdef __ANDROID__
        if (EdgeSsbo) finalFsh = Variant(finalFsh, "WIDE_EDGE_FLAG");
#endif
        // (The same two shaders for a picture whose fog cannot read the second target: that
        // target's output, the depth conversion that feeds it and the fetch the final pass makes
        // of it are left out, and nothing else differs. See WithoutAttrOutput and Submit's
        // fogTarget.)
        bool noAttrText = true;
        const std::string fshNoAttr = WithoutAttrOutput(fsh, noAttrText);
        const std::string finalFshNoAttr = WithoutAttrFetch(finalFsh, noAttrText);
        if (!OpenGL::CompileVertexFragmentProgram(MainProgram, vsh,
                fsh, "WideMain", {}, {}) ||
            !OpenGL::CompileVertexFragmentProgram(EarlyProgram, vsh,
                Variant(fsh, "WIDE_EARLY"), "WideEarly", {}, {}) ||
            !OpenGL::CompileVertexFragmentProgram(FinalProgram, finalVsh,
                finalFsh, "WideFinal", {}, {}) ||
            !noAttrText ||
            !OpenGL::CompileVertexFragmentProgram(MainNoAttrProgram, vsh,
                fshNoAttr, "WideMainNoAttr", {}, {}) ||
            !OpenGL::CompileVertexFragmentProgram(EarlyNoAttrProgram, vsh,
                Variant(fshNoAttr, "WIDE_EARLY"), "WideEarlyNoAttr", {}, {}) ||
            !OpenGL::CompileVertexFragmentProgram(FinalNoAttrProgram, finalVsh,
                finalFshNoAttr, "WideFinalNoAttr", {}, {}))
        {
            info = noAttrText ? "the shaders did not compile (see the log)"
                              : "a shader no longer has the line this build leaves out of it";
            return false;
        }
        // (What each draw is told, as a plain uniform on OpenGL ES (and SSR_WIDEGPU_ES): see
        // wide_vsh.glsl. A program's uniform places are its own: the variants are asked separately.
        // Elsewhere -1, and the values go through DrawUBO.)
        DrawLoc[0] = glGetUniformLocation(MainProgram, "uDraw");
        DrawLoc[1] = glGetUniformLocation(EarlyProgram, "uDraw");
        DrawLocNoAttr[0] = glGetUniformLocation(MainNoAttrProgram, "uDraw");
        DrawLocNoAttr[1] = glGetUniformLocation(EarlyNoAttrProgram, "uDraw");
        glGenBuffers(1, &FrameUBO);
        glGenBuffers(1, &DrawUBO);
        glGenBuffers(4, SSBO);
        glGenTextures(1, &PolyTex);
        glGenBuffers(1, &ReadPBO);
#ifdef __ANDROID__
        if (ZeroCopy)
        {
            glGenFramebuffers(3, ZcFBO);
            if (EdgeSsbo)
            {
                const GLuint zero = 0u;
                glGenBuffers(1, &EdgeSSBO);
                glBindBuffer(GL_SHADER_STORAGE_BUFFER, EdgeSSBO);
                glBufferData(GL_SHADER_STORAGE_BUFFER, sizeof(zero), &zero, GL_STREAM_READ);
                glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
            }
            else
                glGenBuffers(1, &EdgePBO);
        }
#endif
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
        // (OpenGL ES 3.0 and OpenGL 4.3; glad loads it for neither on OpenGL ES.)
        if (WideGpuGLGetProc) Invalidate = (InvalidateFn)WideGpuGLGetProc("glInvalidateFramebuffer");
        // (SSR_WIDE_PROF: four timestamps a picture on the graphics chip's clock, so that the
        // report in Fetch can say how long the chip made the picture wait before it began on it
        // and how long each pass took. Two sets of four: a set is read one picture after it was
        // recorded, and only when GL_QUERY_RESULT_AVAILABLE says the result is there, because
        // reading a result that is not ready waits for the graphics chip (a stall in the middle
        // of the next picture, hidden in this clock). The deko3D backend reports the same split
        // (GPU3D_WideGpu_Deko.cpp); on OpenGL ES the clock is GL_EXT_disjoint_timer_query, which
        // is not core, and without it the report keeps the processor's side only.)
        if (IsES)
        {
            // (Only where the extension is really there: a name alone may be answered with a stub.
            // Kept inside IsES because glGetString(GL_EXTENSIONS) raises GL_INVALID_ENUM on desktop
            // OpenGL core profiles.)
            const char* ext = (const char*)glGetString(GL_EXTENSIONS);
            if (!ext || !strstr(ext, "GL_EXT_clip_control")) ClipControl = nullptr;
            fprintf(stderr, "[widegpu] depth from 0 to 1 (glClipControl): %s\n", ClipControl ? "yes" : "no");
            if (WideGpuGLGetProc && ext && strstr(ext, "GL_EXT_disjoint_timer_query"))
            {
                QueryCounter = (QueryCounterFn)WideGpuGLGetProc("glQueryCounterEXT");
                GetQueryObject64 = (GetQueryObjectui64vFn)WideGpuGLGetProc("glGetQueryObjectui64vEXT");
                GetQueryObjectAvailable = (GetQueryObjectuivFn)WideGpuGLGetProc("glGetQueryObjectuivEXT");
                GenQueriesFn gen = (GenQueriesFn)WideGpuGLGetProc("glGenQueries");
                DeleteQueries = (DeleteQueriesFn)WideGpuGLGetProc("glDeleteQueries");
                if (QueryCounter && GetQueryObject64 && GetQueryObjectAvailable && gen && DeleteQueries)
                {
                    gen(8, &TimeQuery[0][0]);
                    TimeQueries = true;
                    fprintf(stderr, "[widegpu] its pictures' time on the graphics chip is counted (GL_EXT_disjoint_timer_query), two sets of four, read a picture later when available\n");
                }
                else
                {
                    QueryCounter = nullptr;
                    GetQueryObject64 = nullptr;
                    GetQueryObjectAvailable = nullptr;
                    DeleteQueries = nullptr;
                }
            }
        }
        return glGetError() == GL_NO_ERROR;
    }

    ~WideGpuGL() override
    {
        glDeleteProgram(MainProgram);
        glDeleteProgram(EarlyProgram);
        glDeleteProgram(FinalProgram);
        glDeleteProgram(MainNoAttrProgram);
        glDeleteProgram(EarlyNoAttrProgram);
        glDeleteProgram(FinalNoAttrProgram);
        glDeleteBuffers(1, &FrameUBO);
        glDeleteBuffers(1, &DrawUBO);
        glDeleteTextures(4, BufTex);
        glDeleteTextures(1, &PolyTex);
        glDeleteBuffers(1, &AtlasBuf);
        glDeleteBuffers(4, SSBO);
        glDeleteBuffers(1, &ReadPBO);
#ifdef __ANDROID__
        if (ZcFBO[0]) glDeleteFramebuffers(3, ZcFBO);
        if (EdgePBO) glDeleteBuffers(1, &EdgePBO);
        if (EdgeSSBO) glDeleteBuffers(1, &EdgeSSBO);
        if (WriteFence) glDeleteSync(WriteFence);
#endif
        glDeleteVertexArrays(1, &EmptyVAO);
        if (VertexVAO) glDeleteVertexArrays(1, &VertexVAO);
        if (TimeQueries) DeleteQueries(8, &TimeQuery[0][0]);
        FreeTargets();
    }

    // (Drawn at once, so always finished; SSR_WIDE_GL_LATE=1 says it is not, to test what
    // GPU3D_Wide.cpp does with a picture the graphics chip is late with.)
    bool TakesAtlas() const override
    {
        static const bool off = getenv("SSR_WIDEGPU_ATLAS") && !strcmp(getenv("SSR_WIDEGPU_ATLAS"), "0");
        return TexBuf && !off;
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
#ifdef __ANDROID__
        if (ZeroCopy)
        {
            std::lock_guard<std::mutex> lock(ZcMutex);
            Zc[slot].Pixels = v.data();
            Zc[slot].W = w;
            Zc[slot].H = h;
        }
#endif
        return v.data();
    }

    bool Submit(WideGpuFrame& f, int slot) override
    {
        // (SSR_WIDE_PROF: each step of recording the picture, on the processor's clock: see
        // Report. Every Mark closes the step before it, so the step that waits for the graphics
        // chip is the one the waiting call is in.)
        Recording.Start(WideProf());
        Recording.Mark(StMakeTargets);
        if (f.W != W || f.H != H) MakeTargets(f.W, f.H);
        // (SSR_WIDE_PROF: the graphics chip's clock here and at three more points of the picture
        // (before the polygons, before the final pass, after it). A set of four is recorded now
        // and read by Report one picture later, and only when its result is available: reading a
        // result that is not ready waits for the graphics chip. Two sets, so that the one being
        // read is never the one being recorded.)
        const int set = TimeSet;
        TimeSet ^= 1;
        const bool timed = TimeQueries && WideProf() && !SetUsed[set];
        RecSet = timed ? set : -1;
        Recording.Mark(StQueries);
        if (timed)
        {
            SetUsed[set] = true;
            QueryCounter(TimeQuery[set][0], TimestampExt);
        }
        // Rows from the bottom of the view are the first in memory (see wide_vsh.glsl).
        Recording.Mark(StClip);
        f.Constants.Scale[2] = -1.0f;
        // Depth from 0 to 1 where glClipControl is there (OpenGL 4.5), otherwise -1 to 1 (which
        // loses W-buffering's 1/W: its values are tiny).
        f.Constants.Scale[3] = ClipControl ? 0.0f : 1.0f;
        if (ClipControl) ClipControl(LowerLeft, ZeroToOne);
        // (SSR_WIDEGPU_NOTEX=1: no textures, only to measure what they cost.)
        static const bool noTex = getenv("SSR_WIDEGPU_NOTEX") != nullptr;
        if (noTex) f.Constants.Fog[3] |= 4;

        Recording.Mark(StFrameUniform);
        glBindBuffer(GL_UNIFORM_BUFFER, FrameUBO);
        glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(f.Constants), &f.Constants);
        glBindBufferBase(GL_UNIFORM_BUFFER, 0, FrameUBO);
        if (!EsPaths) glBindBufferBase(GL_UNIFORM_BUFFER, 1, DrawUBO);
        // (Written into the storage the picture before used while they fit in it: that picture has
        // been drawn and copied out by then (WideGpuGLWorker, one picture at a time), so nothing
        // reads the old contents, and only a picture with more of them than any before gives the
        // buffers new storage.)
        const size_t vsize = f.Vertices.size() * sizeof(WideGpuVertex);
        const GLsizeiptr vbytes = (GLsizeiptr)(vsize ? vsize : 16);
        Recording.Mark(StVertices);
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, SSBO[0]);
        if (vbytes > VertexBytes)
        {
            glBufferData(GL_SHADER_STORAGE_BUFFER, vbytes, vsize ? f.Vertices.data() : nullptr, GL_STREAM_DRAW);
            VertexBytes = vbytes;
        }
        else if (vsize) glBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, (GLsizeiptr)vsize, f.Vertices.data());
        const size_t psize = f.Polygons.size() * sizeof(WideGpuPolygon);
        const GLsizeiptr pbytes = (GLsizeiptr)(psize ? psize : 16);
        bool polyNew = false;
        Recording.Mark(StPolygons);
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, SSBO[1]);
        if (pbytes > PolyBytes)
        {
            glBufferData(GL_SHADER_STORAGE_BUFFER, pbytes, psize ? f.Polygons.data() : nullptr, GL_STREAM_DRAW);
            PolyBytes = pbytes;
            polyNew = true;
        }
        else if (psize) glBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, (GLsizeiptr)psize, f.Polygons.data());
        if (EsPaths && polyNew)
        {
            // The polygons for wide_vsh.glsl's buffer texture, pointed at the buffer again when it
            // was given new storage (the texture refers to the buffer object, not to its storage).
            glActiveTexture(GL_TEXTURE4);
            glBindTexture(GL_TEXTURE_BUFFER, PolyTex);
            glTexBuffer(GL_TEXTURE_BUFFER, GL_RGBA32UI, SSBO[1]);
        }
        Recording.Mark(StTexMemory);
        if (f.NeedsRawTex && (!f.TexVersion || f.TexVersion != TexVersion))
        {
            glBindBuffer(GL_SHADER_STORAGE_BUFFER, SSBO[2]);
            glBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, 512 * 1024, f.TexMem);
            glBindBuffer(GL_SHADER_STORAGE_BUFFER, SSBO[3]);
            glBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, 128 * 1024, f.PalMem);
            TexVersion = f.TexVersion;
        }
        Recording.Mark(StSsbo);
        for (int i = 0; i < 4; i++) glBindBufferBase(GL_SHADER_STORAGE_BUFFER, i, SSBO[i]);
        Recording.Mark(StAtlas);
        if (f.AtlasOn)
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
        Recording.Mark(StTexBinds);
        if (TexBuf)
            for (int i = 0; i < 4; i++)
            {
                glActiveTexture(GL_TEXTURE0 + i);
                glBindTexture(GL_TEXTURE_BUFFER, BufTex[i]);
            }
        glActiveTexture(GL_TEXTURE0);

        // (The second target holds the depth and the fog flag, and the final pass reads it only where
        // the fog is on and its colours are: with the fog off (uFog.w & 3 != 3, see final_fsh.glsl)
        // nothing reads it, so the pass is given a framebuffer without it: the same pixels with a
        // target fewer written, instead of storing a second 4 bytes a pixel for no reader.)
        const bool fogTarget = (f.Constants.Fog[3] & 3) == 3;
        // (SSR_WIDE_PROF: how many of a report's pictures left the second target out, which are
        // the ones drawn by the programs without it.)
        if (!fogTarget) P.NoTarget++;
        Recording.Mark(StPassSetup);
        glBindFramebuffer(GL_FRAMEBUFFER, fogTarget ? MainFBO : NoFogFBO);
        const GLenum bufs[2] = { GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1 };
        glDrawBuffers(fogTarget ? 2 : 1, bufs);
        glViewport(0, 0, W, H);
        glDisable(GL_SCISSOR_TEST);
        glDisable(GL_CULL_FACE);
        glDisablei(GL_BLEND, 0);
        glColorMaski(0, GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glColorMaski(1, GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glDepthMask(GL_TRUE);
        glStencilMask(0xFF);
        Recording.Mark(StClear);
        glClearBufferfv(GL_COLOR, 0, f.ClearColor);
        const GLuint attr[4] = { AttrPacked ? (f.ClearDepth & 0x3FF) : f.ClearDepth,
                                 AttrPacked ? ((f.ClearDepth >> 10) & 0x3FF) : f.ClearFog,
                                 AttrPacked ? ((f.ClearDepth >> 20) & 0x3FF) : 0u,
                                 AttrPacked ? f.ClearFog : 0u };
        if (fogTarget) glClearBufferuiv(GL_COLOR, 1, attr);
        glClearBufferfi(GL_DEPTH_STENCIL, 0, f.ClearDepthValue, f.ClearStencil);

        Recording.Mark(StMainState);
        // (This picture's wide programs: the ones with the second target's output, or the ones
        // without it when the fog cannot read that target (see Init, fogTarget). A program's
        // uniform places are its own, so the two pairs are asked separately.)
        const GLuint mainProgram = fogTarget ? MainProgram : MainNoAttrProgram;
        const GLuint earlyProgram = fogTarget ? EarlyProgram : EarlyNoAttrProgram;
        const GLint* const drawLoc = fogTarget ? DrawLoc : DrawLocNoAttr;
        GLuint boundProgram = mainProgram;
        glUseProgram(boundProgram);
        glBindVertexArray(EsPaths ? VertexVAO : EmptyVAO);
        glEnable(GL_DEPTH_TEST);
        glEnable(GL_STENCIL_TEST);
        glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE);
        glBlendEquationSeparate(GL_FUNC_ADD, GL_MAX);
        static const bool noDraw = getenv("SSR_WIDEGPU_NODRAW") != nullptr; // (test: the cost without the polygons)
        // (State a draw needs set only where it differs from the draw before it: a picture's draws
        // are runs of the same state (WideGpuBuild), and setting a state to the value it already
        // has is the same pixels with a driver call fewer. -1: not set since the pass began, so the
        // first draw always sets it.)
        int lastDepthFunc = -1, lastDepthMask = -1, lastStencil = -1, lastBlend = -1, lastColorMask = -1;
        glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE); // (the same for every draw; its mask is 0xFF, set above)
        Recording.Mark(StDraws);
        if (timed) QueryCounter(TimeQuery[set][1], TimestampExt);
        for (const WideGpuDraw& d : f.Draws)
        {
            if (noDraw) break;
            const GLuint program = d.Early ? earlyProgram : mainProgram;
            if (program != boundProgram)
            {
                glUseProgram(program);
                boundProgram = program;
            }
            const u32 params[4] = { d.First, d.Pixels, (u32)d.DepthBias, f.WDepth ? 1u : 0u };
            if (EsPaths) glUniform4ui(drawLoc[d.Early ? 1 : 0], params[0], params[1], params[2], params[3]);
            else
            {
                glBindBuffer(GL_UNIFORM_BUFFER, DrawUBO);
                glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(params), params);
            }
            const int depthFunc = (f.WDepth ? 2 : 0) | (d.DepthLequal ? 1 : 0);
            if (depthFunc != lastDepthFunc)
            {
                glDepthFunc(f.WDepth ? (d.DepthLequal ? GL_GEQUAL : GL_GREATER) : (d.DepthLequal ? GL_LEQUAL : GL_LESS));
                lastDepthFunc = depthFunc;
            }
            if ((int)d.DepthWrite != lastDepthMask)
            {
                glDepthMask(d.DepthWrite ? GL_TRUE : GL_FALSE);
                lastDepthMask = (int)d.DepthWrite;
            }
            const GLenum func = d.StencilTest == WideGpuStencil::Always ? GL_ALWAYS :
                d.StencilTest == WideGpuStencil::Equal ? GL_EQUAL : GL_NOTEQUAL;
            const int stencil = ((int)func * 256 + d.StencilRef) * 256 + d.StencilMask;
            if (stencil != lastStencil)
            {
                glStencilFunc(func, d.StencilRef, d.StencilMask);
                lastStencil = stencil;
            }
            if ((int)d.Blend != lastBlend)
            {
                if (d.Blend) glEnablei(GL_BLEND, 0);
                else glDisablei(GL_BLEND, 0);
                lastBlend = (int)d.Blend;
            }
            if (fogTarget)
            {
                const int colorMask = (d.WriteDepthAttr ? 1 : 0) | (d.WriteFogAttr ? 2 : 0) | (AttrPacked ? 4 : 0);
                if (colorMask != lastColorMask)
                {
                    if (AttrPacked) glColorMaski(1, d.WriteDepthAttr, d.WriteDepthAttr, d.WriteDepthAttr, d.WriteFogAttr);
                    else glColorMaski(1, d.WriteDepthAttr, d.WriteFogAttr, GL_FALSE, GL_FALSE);
                    lastColorMask = colorMask;
                }
            }
            glDrawArrays(GL_TRIANGLES, EsPaths ? (GLint)d.First : 0, d.Count);
        }

        // Depth and stencil are not read after this pass: a tiled GPU (Adreno, Mali) then does
        // not write them out from tile memory (W x H x 8 bytes for DEPTH32F_STENCIL8).
        Recording.Mark(StDsInvalidate);
        if (Invalidate)
        {
            const GLenum ds = GL_DEPTH_STENCIL_ATTACHMENT;
            Invalidate(GL_FRAMEBUFFER, 1, &ds);
        }

        // The final pass, and the picture read back.
        Recording.Mark(StFinalState);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_STENCIL_TEST);
        glDisablei(GL_BLEND, 0);
        if (timed) QueryCounter(TimeQuery[set][2], TimestampExt);
        if (ClipControl) ClipControl(LowerLeft, 0x935E); // GL_NEGATIVE_ONE_TO_ONE again
#ifdef __ANDROID__
        Recording.Mark(StZcBegin);
        // (SSR_WIDE_ZEROCOPY: into the frontend's texture for this slot, when it has one of this
        // size and wants no pixels.)
        ZcSlotIndex = slot;
        ZcTex = ZeroCopy ? ZcBegin(slot) : 0;
        if (ZcTex)
        {
            glBindFramebuffer(GL_FRAMEBUFFER, ZcFBO[slot]);
            if (ZcFboTex[slot] != ZcTex || ZcFboW[slot] != W || ZcFboH[slot] != H)
            {
                glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, ZcTex, 0);
                ZcFboTex[slot] = ZcTex;
                ZcFboW[slot] = W;
                ZcFboH[slot] = H;
            }
        }
        else
#endif
        glBindFramebuffer(GL_FRAMEBUFFER, FinalFBO);
        // (Every pixel is drawn again by the triangle below: last frame's need not be loaded
        // into tile memory first.)
        Recording.Mark(StFinalSetup);
        if (Invalidate) Invalidate(GL_FRAMEBUFFER, 1, bufs);
        glDrawBuffers(1, bufs);
        glColorMaski(0, GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glUseProgram(fogTarget ? FinalProgram : FinalNoAttrProgram);
        glBindVertexArray(EmptyVAO);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, ColorTex);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, AttrTex);
#ifdef __ANDROID__
        if (EdgeSsbo)
        {
            glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, EdgeSSBO);
            if (ZcTex)
            {
                const GLuint zero = 0u;
                glBindBuffer(GL_SHADER_STORAGE_BUFFER, EdgeSSBO);
                glBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, sizeof(zero), &zero);
            }
        }
#endif
        static const bool noFinal = getenv("SSR_WIDEGPU_NOFINAL") != nullptr, noRead = getenv("SSR_WIDEGPU_NOREAD") != nullptr; // (tests)
        Recording.Mark(StFinalDraw);
        if (!noFinal) glDrawArrays(GL_TRIANGLES, 0, 3);
        if (timed) QueryCounter(TimeQuery[set][3], TimestampExt);
#ifdef __ANDROID__
        if (ZcTex)
        {
            ZcEnd();
            Recording.Stop();
            return true;
        }
#endif
        Recording.Mark(StReadBack);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, FinalFBO);
        glReadBuffer(GL_COLOR_ATTACHMENT0);
        glBindBuffer(GL_PIXEL_PACK_BUFFER, ReadPBO);
        glPixelStorei(GL_PACK_ALIGNMENT, 4);
        // (OpenGL ES reads back RGBA only: there the final pass has swapped red and blue.)
        glReadPixels(0, 0, noRead ? 1 : W, noRead ? 1 : H, EsPaths ? GL_RGBA : GL_BGRA, GL_UNSIGNED_BYTE, nullptr);
        glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
        Recording.Mark(StFlush);
        glFlush();
        if (WideProf())
        {
            Recording.Mark(StError);
            const GLenum err = glGetError();
            if (err != GL_NO_ERROR)
            {
                static int reported = 0;
                if (reported++ < 5) fprintf(stderr, "[widegpu] OpenGL error 0x%x\n", err);
            }
        }
        Recording.Stop();
        return true;
    }

    void Fetch(int slot) override
    {
        // (SSR_WIDE_PROF: the fetch's parts on the processor's clock, and the whole of it.)
        const bool prof = WideProf();
        if (prof) FetchStart = WideNowMs();
        Fetching.Start(prof);
        Fetching.Mark(WfFence);
#ifdef __ANDROID__
        // (SSR_WIDE_ZEROCOPY: the picture stays in the texture unless a row has nothing at an end.)
        if (ZcTex && !ZcFetch())
        {
            NoteFetchTimes();
            Report();
            return;
        }
#endif
        u32* out = Slots[slot].data();
        // (SSR_WIDE_PROF=1: how long mapping the picture takes, which waits for the graphics chip
        // to finish it, and how long copying it out takes.)
        const auto t0 = prof ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point();
        glBindBuffer(GL_PIXEL_PACK_BUFFER, ReadPBO);
        const void* p = glMapBufferRange(GL_PIXEL_PACK_BUFFER, 0, (GLsizeiptr)W * H * 4, GL_MAP_READ_BIT);
        const auto t1 = prof ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point();
        if (p) memcpy(out, p, (size_t)W * H * 4);
        else memset(out, 0, (size_t)W * H * 4);
        glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
        glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
        if (prof)
        {
            WaitNow = std::chrono::duration<double, std::milli>(t1 - t0).count();
            EdgesNow = 0;
            const auto t2 = std::chrono::steady_clock::now();
            static double map = 0, copy = 0;
            static u64 n = 0;
            map += WaitNow;
            copy += std::chrono::duration<double, std::milli>(t2 - t1).count();
            if (++n % 200 == 0) fprintf(stderr, "[wide] %dx%d picture: %.2f ms to map (waiting for the graphics chip), %.2f ms to copy out\n", W, H, map / n, copy / n);
        }
        Fetching.Mark(WfQueries);
        NoteFetchTimes();
        Report();
    }

    // (SSR_WIDE_PROF: the fetch's own times, against the set of timestamps the picture recorded,
    // so that the report can subtract the picture's time on the chip from the time the processor
    // spent waiting for it.)
    void NoteFetchTimes()
    {
        if (RecSet >= 0)
        {
            SetWait[RecSet] = WaitNow;
            SetEdges[RecSet] = EdgesNow;
        }
    }

    // (SSR_WIDE_PROF: where one picture's time went, the same report the deko3D backend keeps
    // (GPU3D_WideGpu_Deko.cpp). The processor's side: how long the worker took to be told, to
    // make and send the commands, and to have the picture finished; then the graphics chip's
    // own clock: how long it made the picture wait before it began on it, and the passes; then
    // each step of the recording and of the fetch, mean and max. Printed every 240 pictures,
    // once the fence has been waited for, so reading the timestamps costs nothing.)
    void Report()
    {
        if (!WideProf()) return;
        if (TimeQueries)
        {
            // (The set the picture before this one recorded: Submit has just flipped TimeSet, so
            // the other set is one picture old and its commands have long finished. A result that
            // is still not available is left for the next picture instead of waited for: reading
            // GL_QUERY_RESULT when it is not ready waits for the graphics chip.)
            const int prev = TimeSet;
            if (SetUsed[prev] && TimeQueryReady(prev))
            {
                unsigned long long t[4] {};
                GLint disjoint = 0;
                glGetIntegerv(GpuDisjointExt, &disjoint);
                for (int i = 0; i < 4 && !disjoint; i++) GetQueryObject64(TimeQuery[prev][i], QueryResult, &t[i]);
                // (Nanoseconds. A disjoint event (the chip's clock changed) makes them unusable.)
                if (!disjoint && t[3] > t[0])
                {
                    P.Clear += (double)(t[1] - t[0]) / 1e6;
                    P.Polygons += (double)(t[2] - t[1]) / 1e6;
                    P.Final += (double)(t[3] - t[2]) / 1e6;
                    const double span = (double)(t[3] - t[0]) / 1e6;
                    P.Span += span;
                    // (The rest of the wait from the commands being sent to the fence: time the chip
                    // spent on other work first, such as the frontend's drawing of the last picture.)
                    const double before = SetCommands[prev] + SetWait[prev] - span - SetEdges[prev];
                    P.Before += before > 0 ? before : 0;
                    P.Timed++;
                }
                SetUsed[prev] = false;
            }
            else if (SetUsed[prev]) P.NotReady++;
        }
        // (The whole of the fetch, after the query read above: the steps add up to it, so a part
        // the table does not have shows up here. Taken before the print, so the picture that
        // prints is not charged for printing.)
        Fetching.Add(WfTotal, WideNowMs() - FetchStart);
        Fetching.Stop();
        P.Awake += AwakeNow;
        P.Commands += CommandsNow;
        P.Wait += WaitNow;
        P.Edges += EdgesNow;
        AwakeNow = CommandsNow = WaitNow = EdgesNow = 0;
        if (++P.Pictures % 240) return;
        const double n = (double)P.Pictures;
        if (P.Timed)
            fprintf(stderr, "[wide] %dx%d picture, over %u: %.2f ms to be told, %.2f ms to make and send the commands, "
                "%.2f ms until it was finished (%.2f of them reading the edges); on the graphics chip %.2f ms before it "
                "began on it and %.2f ms drawing: clearing %.2f, polygons %.2f, final pass %.2f%s\n", W, H, P.Pictures,
                P.Awake / n, P.Commands / n, P.Wait / n, P.Edges / n, P.Before / (double)P.Timed, P.Span / (double)P.Timed,
                P.Clear / (double)P.Timed, P.Polygons / (double)P.Timed, P.Final / (double)P.Timed,
                P.NotReady ? " (some results were not ready yet and were left one more picture)" : "");
        else
            fprintf(stderr, "[wide] %dx%d picture, over %u: %.2f ms to be told, %.2f ms to make and send the commands, "
                "%.2f ms until it was finished (%.2f of them reading the edges); no clock on the graphics chip to split it\n",
                W, H, P.Pictures, P.Awake / n, P.Commands / n, P.Wait / n, P.Edges / n);
        // (Which call in the recording needs a timer parked around it: the steps, mean and max.)
        Recording.Print("picture recording", W, H, P.Pictures);
        Fetching.Print("picture fetch", W, H, P.Pictures);
        // (How many of those pictures left the second target out (the fog off): those are the
        // ones this build drew with the programs that do not write or read it, see Init.)
        fprintf(stderr, "[wide] %dx%d picture: no second target on %u of %u\n", W, H, P.NoTarget, P.Pictures);
        P = Prof();
    }

    // (SSR_WIDE_PROF: from the worker thread, before Fetch: how long the worker took to wake and
    // to make and send the picture's commands, against the set of timestamps it recorded.)
    void NoteWorkerTimes(double awakeMs, double commandsMs)
    {
        AwakeNow = awakeMs;
        CommandsNow = commandsMs;
        if (RecSet >= 0) SetCommands[RecSet] = commandsMs;
    }

    // (All four results of a set are there, asked without waiting for them.)
    bool TimeQueryReady(int set)
    {
        if (!GetQueryObjectAvailable) return false;
        for (int i = 0; i < 4; i++)
        {
            GLuint ready = 0;
            GetQueryObjectAvailable(TimeQuery[set][i], QueryAvailable, &ready);
            if (!ready) return false;
        }
        return true;
    }

#ifdef __ANDROID__
    bool ZeroCopy = false; // (set before Init)

    // After Fetch: where the slot's picture is now.
    void ZcPublish(int slot)
    {
        std::lock_guard<std::mutex> lock(ZcMutex);
        ZcSlot& z = Zc[slot];
        z.Drawn = ZcTex;
        z.Drawing = 0;
        z.HasPixels = !ZcTex || ZcPixels;
    }

private:
    // The frontend's texture for the slot (0: none of this size, or pixels wanted: read back as
    // without SSR_WIDE_ZEROCOPY). The graphics chip waits for the frontend's last draws from it
    // (the fence put after the frame that showed it was presented); this thread does not.
    GLuint ZcBegin(int slot)
    {
        GLsync wait = nullptr;
        GLuint tex = 0;
        {
            std::lock_guard<std::mutex> lock(ZcMutex);
            ZcSlot& z = Zc[slot];
            z.Drawn = 0;
            z.HasPixels = false;
            // (If the frontend still holds this texture, draw into FinalFBO and read back as
            // usual. On the next published world the frontend can release the old texture.)
            if (!WideZcWantPixels.load() && z.Offered && z.Offered != ZcHeld && z.OfferedW == W && z.OfferedH == H)
            {
                tex = z.Drawing = z.Offered;
                wait = z.ReadFence;
                z.ReadFence = nullptr;
            }
        }
        if (wait)
        {
            glWaitSync(wait, 0, GL_TIMEOUT_IGNORED);
            glDeleteSync(wait);
        }
        return tex;
    }

    // After the final pass into the texture: its two outermost columns read back (2 x H
    // pixels), which tell whether MergedFillWideHoles has anything to fill; the fence that
    // Fetch waits for.
    void ZcEnd()
    {
        // (SSR_WIDE_PROF: edge visibility check, then the fence and the flush, each with a timer
        // of its own.)
        Recording.Mark(StEdgeRead);
        if (EdgeSsbo)
        {
            MemoryBarrier(BufferUpdateBarrierBit);
        }
        else
        {
            if (EdgeH != H)
            {
                glBindBuffer(GL_PIXEL_PACK_BUFFER, EdgePBO);
                glBufferData(GL_PIXEL_PACK_BUFFER, (GLsizeiptr)H * 8, nullptr, GL_STREAM_READ);
                EdgeH = H;
            }
            glBindFramebuffer(GL_READ_FRAMEBUFFER, ZcFBO[ZcSlotIndex]);
            glReadBuffer(GL_COLOR_ATTACHMENT0);
            glBindBuffer(GL_PIXEL_PACK_BUFFER, EdgePBO);
            glPixelStorei(GL_PACK_ALIGNMENT, 4);
            glReadPixels(0, 0, 1, H, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
            glReadPixels(W - 1, 0, 1, H, GL_RGBA, GL_UNSIGNED_BYTE, (void*)((size_t)H * 4));
            glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
        }
        Recording.Mark(StFence);
        WriteFence = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
        Recording.Mark(StFlush);
        glFlush();
        if (WideProf())
        {
            Recording.Mark(StError);
            const GLenum err = glGetError();
            if (err != GL_NO_ERROR)
            {
                static int reported = 0;
                if (reported++ < 5) fprintf(stderr, "[widegpu] zero copy: OpenGL error 0x%x\n", err);
            }
        }
    }

    // Waits for the picture in the texture. True when the whole picture is wanted in the slot's
    // memory too (a row has nothing drawn at its left or right end): its read-back is then
    // started, for Fetch to copy out as usual.
    bool ZcFetch()
    {
        const bool prof = WideProf();
        if (WriteFence)
        {
            const double f0 = prof ? WideNowMs() : 0.0;
            GLenum r;
            do r = glClientWaitSync(WriteFence, GL_SYNC_FLUSH_COMMANDS_BIT, 50000000);
            while (r == GL_TIMEOUT_EXPIRED);
            glDeleteSync(WriteFence);
            WriteFence = nullptr;
            if (prof) WaitNow = WideNowMs() - f0;
        }
        Fetching.Mark(WfEdges);
        const double e0 = prof ? WideNowMs() : 0.0;
        bool covered = false;
        if (EdgeSsbo)
        {
            glBindBuffer(GL_SHADER_STORAGE_BUFFER, EdgeSSBO);
            if (const GLuint* flag = (const GLuint*)glMapBufferRange(GL_SHADER_STORAGE_BUFFER, 0, sizeof(GLuint), GL_MAP_READ_BIT))
            {
                covered = (*flag == 0u);
                glUnmapBuffer(GL_SHADER_STORAGE_BUFFER);
            }
            glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
        }
        else
        {
            glBindBuffer(GL_PIXEL_PACK_BUFFER, EdgePBO);
            if (const u8* e = (const u8*)glMapBufferRange(GL_PIXEL_PACK_BUFFER, 0, (GLsizeiptr)H * 8, GL_MAP_READ_BIT))
            {
                covered = true;
                for (int i = 0; i < 2 * H && covered; i++) covered = e[i * 4 + 3] != 0;
                glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
            }
            glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
        }
        if (prof) EdgesNow = WideNowMs() - e0;
        ZcPixels = !covered;
        // (SSR_WIDE_PROF=1: how many pictures stayed in the texture alone.)
        static u64 kept = 0, read = 0;
        if (prof && (covered ? ++kept : ++read) && (kept + read) % 300 == 0)
            fprintf(stderr, "[wide] zero copy: %llu pictures in the texture alone, %llu also read back (a row empty at an end)\n",
                (unsigned long long)kept, (unsigned long long)read);
        if (covered)
        {
            Fetching.Mark(WfQueries);
            return false;
        }
        Fetching.Mark(WfRead);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, ZcFBO[ZcSlotIndex]);
        glReadBuffer(GL_COLOR_ATTACHMENT0);
        glBindBuffer(GL_PIXEL_PACK_BUFFER, ReadPBO);
        glPixelStorei(GL_PACK_ALIGNMENT, 4);
        glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
        Fetching.Mark(WfQueries);
        return true;
    }

    GLuint ZcFBO[3] {}, ZcFboTex[3] {}, EdgePBO = 0, EdgeSSBO = 0, ZcTex = 0;
    int ZcFboW[3] {}, ZcFboH[3] {}, ZcSlotIndex = 0;
    int EdgeH = 0;
    GLsync WriteFence = nullptr;
    MemoryBarrierFn MemoryBarrier = nullptr;
    bool EdgeSsbo = false;
    bool ZcPixels = false;
#endif

private:
    void FreeTargets()
    {
        if (MainFBO) glDeleteFramebuffers(1, &MainFBO);
        if (NoFogFBO) glDeleteFramebuffers(1, &NoFogFBO);
        if (FinalFBO) glDeleteFramebuffers(1, &FinalFBO);
        const GLuint tex[3] = { ColorTex, AttrTex, FinalTex };
        glDeleteTextures(3, tex);
        if (DepthRB) glDeleteRenderbuffers(1, &DepthRB);
        MainFBO = NoFogFBO = FinalFBO = ColorTex = AttrTex = FinalTex = DepthRB = 0;
    }

    static GLuint Texture(GLenum format, int w, int h)
    {
        GLuint t;
        glGenTextures(1, &t);
        glBindTexture(GL_TEXTURE_2D, t);
        // (glTexImage2D: glTexStorage2D is OpenGL 4.2, which the loader does not fetch for OpenGL ES.)
        if (format == GL_RG32UI) glTexImage2D(GL_TEXTURE_2D, 0, GL_RG32UI, w, h, 0, GL_RG_INTEGER, GL_UNSIGNED_INT, nullptr);
        else if (format == GL_RGB10_A2UI) glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB10_A2UI, w, h, 0, GL_RGBA_INTEGER, GL_UNSIGNED_INT_2_10_10_10_REV, nullptr);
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
        AttrTex = Texture(AttrPacked ? GL_RGB10_A2UI : GL_RG32UI, w, h);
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
        // (The same without the depth-and-fog target, for the pictures whose fog the final pass
        // cannot apply: see Submit.)
        glGenFramebuffers(1, &NoFogFBO);
        glBindFramebuffer(GL_FRAMEBUFFER, NoFogFBO);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, ColorTex, 0);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, DepthRB);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) fprintf(stderr, "[widegpu] no-fog framebuffer incomplete\n");
        glGenFramebuffers(1, &FinalFBO);
        glBindFramebuffer(GL_FRAMEBUFFER, FinalFBO);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, FinalTex, 0);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) fprintf(stderr, "[widegpu] final framebuffer incomplete\n");
        glBindBuffer(GL_PIXEL_PACK_BUFFER, ReadPBO);
        glBufferData(GL_PIXEL_PACK_BUFFER, (size_t)w * h * 4, nullptr, GL_STREAM_READ);
        glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    }

    GLuint MainProgram = 0, EarlyProgram = 0, FinalProgram = 0;
    // (The same three without the second target's output and fetch, for the pictures whose fog
    // cannot read it: see Init and Submit's fogTarget.)
    GLuint MainNoAttrProgram = 0, EarlyNoAttrProgram = 0, FinalNoAttrProgram = 0;
    GLint DrawLoc[2] { -1, -1 }, DrawLocNoAttr[2] { -1, -1 };
    GLuint FrameUBO = 0, DrawUBO = 0, SSBO[4] {}, ReadPBO = 0, EmptyVAO = 0, VertexVAO = 0;
    GLuint PolyTex = 0;    // the polygons as a buffer texture (OpenGL ES: wide_vsh.glsl)
    GLuint BufTex[4] {};   // the texture memory as bytes and 16-bit texels, the palette memory, the atlas (WIDE_TEXBUF)
    GLuint AtlasBuf = 0;
    bool IsES = false, EsPaths = false;
    bool Adreno = false; // the graphics chip is a Qualcomm Adreno (GL_RENDERER; see Init)
    bool TexBuf = false, AtlasSynced = false;
    bool AttrPacked = false; // SSR_WIDEGPU_ATTR8: the second target RGB10_A2UI (see Init)
    GLuint MainFBO = 0, NoFogFBO = 0, FinalFBO = 0, ColorTex = 0, AttrTex = 0, FinalTex = 0, DepthRB = 0;
    int W = 0, H = 0;
    GLsizeiptr VertexBytes = 0, PolyBytes = 0; // (the storage the vertex and polygon buffers have: see Submit)
    ClipControlFn ClipControl = nullptr;
    InvalidateFn Invalidate = nullptr;
    // (SSR_WIDE_PROF: the graphics chip's clock, and where a picture's time went: see Report.)
    QueryCounterFn QueryCounter = nullptr;
    GetQueryObjectui64vFn GetQueryObject64 = nullptr;
    GetQueryObjectuivFn GetQueryObjectAvailable = nullptr;
    DeleteQueriesFn DeleteQueries = nullptr;
    // (Two sets of four timestamps: Submit records one and Report reads the other, one picture
    // later, and only when its results are there. SetUsed: the set holds a result no one has read.)
    GLuint TimeQuery[2][4] {};
    int TimeSet = 0;   // (the set Submit records into this picture)
    int RecSet = -1;   // (the set the picture being recorded or fetched used: -1, not timed)
    bool SetUsed[2] {};
    double SetCommands[2] {}, SetWait[2] {}, SetEdges[2] {};
    bool TimeQueries = false;
    struct Prof
    {
        u32 Pictures = 0, Timed = 0, NotReady = 0, NoTarget = 0;
        double Awake = 0, Commands = 0, Wait = 0, Edges = 0;
        double Before = 0, Span = 0, Clear = 0, Polygons = 0, Final = 0;
    };
    Prof P;
    double AwakeNow = 0, CommandsNow = 0, WaitNow = 0, EdgesNow = 0; // (the picture being fetched)
    double FetchStart = 0; // (when Fetch began: see NoteFetchTimes)
    WideSteps Recording { WideStepNames, StCount }, Fetching { WideFetchNames, WfCount };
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
    bool TakesAtlas() const override { return Inner && Inner->TakesAtlas(); }
#ifdef __ANDROID__
    bool ZeroCopy = false; // (set before Start: see WideGpuMakeGL)
#endif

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
        Frame.NeedsRawTex = f.NeedsRawTex;
        if (f.NeedsRawTex && (!f.TexVersion || f.TexVersion != CopiedTexVersion))
        {
            memcpy(Tex.data(), f.TexMem, Tex.size());
            memcpy(Pal.data(), f.PalMem, Pal.size());
            CopiedTexVersion = f.TexVersion;
        }
        Frame.TexMem = Tex.data();
        Frame.PalMem = Pal.data();
        // The decoded textures (WideGpuAtlas): this thread decodes into f.Atlas while the worker
        // uploads, so the worker has its own copy, brought up to date with what changed.
        Frame.AtlasOn = f.AtlasOn;
        if (f.AtlasOn)
        {
            const WideGpuAtlas& a = f.Atlas;
            WideGpuAtlas& b = Frame.Atlas;
            if (b.Texels.empty()) b.Texels.resize(WideGpuAtlas::Capacity);
            b.Used = a.Used;
            if (!AtlasCopied)
            {
                memcpy(b.Texels.data(), a.Texels.data(), (size_t)a.Used * 4);
                AtlasCopied = true;
            }
            else
                for (const auto& [first, n] : a.Uploads)
                    memcpy(b.Texels.data() + first, a.Texels.data() + first, (size_t)n * 4);
            b.Uploads = a.Uploads;
        }
        {
            std::lock_guard<std::mutex> lock(Mutex);
            WorkSlot = slot;
            if (WideProf()) NotifiedAt = WideNowMs();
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
        bool ok = false;
#ifdef __ANDROID__
        if (ZeroCopy)
        {
            // (A context that shares SDL's textures; without one, the picture is read back.)
            ok = WideGpuGLCreateShared && WideGpuGLCreateShared(info);
            fprintf(stderr, "[widegpu] zero copy (SSR_WIDE_ZEROCOPY): %s%s\n", ok ? "on, " : "off, no context shared with SDL's: ",
                info.c_str());
            if (!ok)
            {
                ZcRelease(false);
                ZeroCopy = false;
            }
        }
        if (!ok)
#endif
        ok = GLThreadRenderer::CreateContext && GLThreadRenderer::CreateContext(info);
        if (ok)
        {
            Inner.reset(new WideGpuGL());
#ifdef __ANDROID__
            Inner->ZeroCopy = ZeroCopy;
#endif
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
            double awakeMs = 0;
            {
                std::unique_lock<std::mutex> lock(Mutex);
                Changed.wait(lock, [this] { return Quit || (Work && !Finished); });
                if (Quit) break;
                slot = WorkSlot;
                // (SSR_WIDE_PROF: from the emulation telling this thread to the thread running.)
                if (WideProf()) awakeMs = WideNowMs() - NotifiedAt;
            }
            const double t0 = WideProf() ? WideNowMs() : 0.0;
            Inner->Submit(Frame, slot);
            if (WideProf()) Inner->NoteWorkerTimes(awakeMs, WideNowMs() - t0);
            Inner->Fetch(slot);
#ifdef __ANDROID__
            if (ZeroCopy) Inner->ZcPublish(slot);
#endif
            {
                std::lock_guard<std::mutex> lock(Mutex);
                Finished = true;
            }
            Changed.notify_all();
        }
        // (Its OpenGL objects belong to this thread's context, which is then let go of, so that
        // another thread can make a new one.)
#ifdef __ANDROID__
        if (ZeroCopy) ZcRelease(Inner != nullptr);
#endif
        Inner.reset();
        if (WideGpuGLRelease) WideGpuGLRelease();
    }

    std::thread Thread;
    std::mutex Mutex;
    std::condition_variable Changed;
    bool Ready = false, Failed = false, Quit = false, Work = false, Finished = false;
    int WorkSlot = 0, PendingSlot = 0;
    double NotifiedAt = 0; // (SSR_WIDE_PROF: when the emulation handed the picture over)
    std::string Info;
    std::unique_ptr<WideGpuGL> Inner;
    WideGpuFrame Frame;
    std::vector<u8> Tex = std::vector<u8>(512 * 1024), Pal = std::vector<u8>(128 * 1024);
    u64 CopiedTexVersion = 0;
    bool AtlasCopied = false;
};
}

std::unique_ptr<WideGpuBackend> WideGpuMakeGL(std::string& info)
{
    if (!GLThreadRenderer::CreateContext)
    {
        info = "no OpenGL context in this build";
        return nullptr;
    }
    if (WideGpuGLThreaded)
    {
        std::unique_ptr<WideGpuGLWorker> w(new WideGpuGLWorker());
#ifdef __ANDROID__
        // (SSR_WIDE_ZEROCOPY: the first worker made once SDL's context can be shared, the
        // widescreen one: the DS-resolution renderer's worker is made after it.)
        if (WideZcWanted() && WideGpuGLCreateShared)
        {
            std::lock_guard<std::mutex> lock(ZcMutex);
            if (!ZcOn) w->ZeroCopy = ZcOn = true;
        }
#endif
        if (!w->Start(info)) return nullptr;
        return w;
    }
    // One context for every renderer (it stays current on this thread).
    static bool haveContext = false;
    if (!haveContext && !GLThreadRenderer::CreateContext(info)) return nullptr;
    haveContext = true;
    std::unique_ptr<WideGpuGL> r(new WideGpuGL());
    if (!r->Init(info)) return nullptr;
    return r;
}

#ifdef __ANDROID__
// SSR_WIDE_ZEROCOPY (GPU3D_WideGpu.h): what the frontend's thread calls.
bool WideZcWanted()
{
    // (On by default: emulate 10.5 -> 8.7 ms and compose 2.5 -> 0.8 ms a 720-line frame on an
    // Adreno 610. SSR_WIDE_ZEROCOPY=0: the readback.)
    static const bool on = !getenv("SSR_WIDE_ZEROCOPY") || getenv("SSR_WIDE_ZEROCOPY")[0] != '0';
    return on;
}

bool WideZcActive()
{
    std::lock_guard<std::mutex> lock(ZcMutex);
    return ZcOn;
}

void WideZcOffer(int slot, unsigned tex, int w, int h)
{
    std::lock_guard<std::mutex> lock(ZcMutex);
    if (!ZcOn || slot < 0 || slot > 2) return;
    Zc[slot].Offered = tex;
    Zc[slot].OfferedW = w;
    Zc[slot].OfferedH = h;
}

bool WideZcLookup(const u32* pixels, WideZcPicture& out)
{
    std::lock_guard<std::mutex> lock(ZcMutex);
    if (!ZcOn || !pixels) return false;
    for (int s = 0; s < 3; s++)
        if (Zc[s].Pixels == pixels)
        {
            out.Slot = s;
            out.Tex = Zc[s].Drawn;
            out.Pixels = Zc[s].HasPixels;
            return true;
        }
    return false;
}

void WideZcMarkPixels(int slot)
{
    std::lock_guard<std::mutex> lock(ZcMutex);
    if (slot >= 0 && slot < 3) Zc[slot].HasPixels = true;
}

unsigned WideZcHold(const u32* pixels)
{
    std::lock_guard<std::mutex> lock(ZcMutex);
    if (!pixels) return ZcHeld = 0;
    for (const ZcSlot& z : Zc)
        if (z.Pixels == pixels && z.Drawn) return ZcHeld = z.Drawn;
    return 0;
}

bool WideZcInUse(unsigned tex)
{
    std::lock_guard<std::mutex> lock(ZcMutex);
    if (ZcHeld == tex) return true;
    for (const ZcSlot& z : Zc)
        if (z.Drawn == tex || z.Drawing == tex) return true;
    return false;
}

unsigned WideZcBoundTexture()
{
    GLint name = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &name);
    return (unsigned)name;
}

void WideZcPresented(int slot)
{
    if (slot < 0 || slot > 2) return;
    // (Flushed at once: the worker's glWaitSync on a fence never sent to the graphics chip could
    // wait for ever. After the present, so nothing of the frame is cut short by it.)
    GLsync f = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    glFlush();
    GLsync old = nullptr;
    {
        std::lock_guard<std::mutex> lock(ZcMutex);
        if (ZcOn)
        {
            old = Zc[slot].ReadFence;
            Zc[slot].ReadFence = f;
            f = nullptr;
        }
    }
    // (A newer fence covers an older one: this context's commands finish in order.)
    if (old) glDeleteSync(old);
    if (f) glDeleteSync(f);
}

// The same for the software renderer's 3D thread (GPU3D_Soft.cpp). While fast forwarding it draws
// one picture in several frames, mostly waits, and was put on a small core: 12 ms a picture
// instead of 4, with the emulation waiting for it.
void SsrKeepThreadOffSmallCores() { KeepOffSmallCores(); }
#endif
}
#endif
