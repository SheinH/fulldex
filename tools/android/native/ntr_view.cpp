/*
 * ntr_view.cpp -- FullDex's single-screen view for native Gen 4 games on Android (libfdview.a).
 * Reuses upstream NtrView (tools/native/ntr_view.h), GpuCompositor (frontend/gpucompose.h), and
 * BattleWide (frontend/battlewide.h) over libsim's layer buffers and widened 3D framebuffer.
 */
#define FULLDEX_NO_MELONDS
#include "SDL.h"
#include "ntr_view.h"
#include "gpucompose.h"
#include "battlewide.h"
#include "fd_view.h"

#if defined(__ANDROID__)
#include <android/log.h>
#endif

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

extern "C" {
void* SDL_GL_GetProcAddress(const char* proc);

void* fdx_gl_proc(const char* name) { return SDL_GL_GetProcAddress(name); }
__attribute__((weak)) int g_fdBattleTick, g_fdBattleSubTick, g_fdBattleInputTick, g_fdStartMenuOpen;
}
std::atomic<float> g_fdWideScale{1.0f};
std::atomic<unsigned> g_fdPlaybackEvents{0};

namespace {

uint8_t g_playbackBit[NtrWatch::kMax];

void Log(const char* fmt, ...)
{
    va_list ap, ap2;
    va_start(ap, fmt);
    va_copy(ap2, ap);
    fputs("[fdview] ", stderr);
    vfprintf(stderr, fmt, ap);
    fputc('\n', stderr);
#if defined(__ANDROID__)
    __android_log_vprint(ANDROID_LOG_INFO, "fdview", fmt, ap2);
#endif
    va_end(ap2);
    va_end(ap);
}

// ---- melonDS 6-bit colour math (GPU2D_Soft.h) ----

uint8_t g_c6[256], g_w6[256], g_x8[256];
void ColourTables()
{
    for (int v = 0; v < 256; v++)
    {
        g_c6[v] = (uint8_t)(((v * 31 + 127) / 255) << 1);
        g_w6[v] = (uint8_t)((v * 63 + 127) / 255);
        g_x8[v] = (uint8_t)((g_c6[v] << 2) | (g_c6[v] >> 4));
    }
}
inline uint32_t C6(const uint8_t* p) { return g_c6[p[0]] | (uint32_t)g_c6[p[1]] << 8 | (uint32_t)g_c6[p[2]] << 16; }
inline uint32_t X8(const uint8_t* p) { return (uint32_t)g_x8[p[0]] << 16 | (uint32_t)g_x8[p[1]] << 8 | g_x8[p[2]]; }
inline uint32_t Bgr555(uint16_t c) { return ((c & 31) << 1) | (((c >> 5) & 31) << 9) | (((c >> 10) & 31) << 17); }

inline uint32_t BlendScaled(uint32_t v1, uint32_t v2, uint32_t eva, uint32_t evb, int shift)
{
    const uint32_t half = 1u << (shift - 1);
    uint32_t r = (((v1 & 0x00003F) * eva) + ((v2 & 0x00003F) * evb) + half) >> shift;
    uint32_t g = ((((v1 & 0x003F00) * eva) + ((v2 & 0x003F00) * evb) + (half << 8)) >> shift) & 0x007F00;
    uint32_t b = ((((v1 & 0x3F0000) * eva) + ((v2 & 0x3F0000) * evb) + (half << 16)) >> shift) & 0x7F0000;
    return std::min(r, 0x00003Fu) | std::min(g, 0x003F00u) | std::min(b, 0x3F0000u);
}
inline uint32_t BrightStep(uint32_t v, uint32_t factor, uint32_t bias, bool up)
{
    uint32_t rb = v & 0x3F003F, g = v & 0x003F00;
    if (up)
    {
        rb += ((((0x3F003F - rb) * factor) + (bias * 0x010001)) >> 4) & 0x3F003F;
        g += ((((0x003F00 - g) * factor) + (bias * 0x000100)) >> 4) & 0x003F00;
    }
    else
    {
        rb -= (((rb * factor) + (bias * 0x010001)) >> 4) & 0x3F003F;
        g -= (((g * factor) + (bias * 0x000100)) >> 4) & 0x003F00;
    }
    return rb | g;
}
inline uint32_t ToXrgb(uint32_t v)
{
    const uint32_t r = v & 0x3F, g = (v >> 8) & 0x3F, b = (v >> 16) & 0x3F;
    return ((r << 2) | (r >> 4)) << 16 | ((g << 2) | (g >> 4)) << 8 | ((b << 2) | (b >> 4));
}

void BgOrder(const FdEngineLayers& e, int prio[4], int order[4])
{
    int left[4];
    for (int b = 0; b < 4; b++) prio[b] = left[b] = e.bgcnt[b] & 3;
    for (int i = 0; i < 4; i++)
    {
        int best = 0, bestP = -1;
        for (int b = 0; b < 4; b++)
            if (left[b] >= bestP) { best = b; bestP = left[b]; }
        order[i] = best;
        left[best] = -1;
    }
}

// libsim renders once per picture. Keep the VBlank copy, never game heap pointers.
struct WipeRows
{
    bool active;
    uint16_t h[192];
};
WipeRows wipeRows[2][2] = {};

extern "C" void FD_WipeRows(int engine, int window, const int16_t* left, const int16_t* right)
{
    if ((unsigned)engine >= 2 || (unsigned)window >= 2) return;
    auto& rows = wipeRows[engine][window];
    rows.active = left && right;
    if (rows.active)
        for (int y = 0; y < 192; ++y)
            rows.h[y] = (uint8_t(left[y]) << 8) | uint8_t(right[y]);
}

inline uint32_t WindowMask(const FdEngineLayers& e, int engine, int x, int y, size_t o)
{
    const uint32_t dispcnt = e.dispcnt;
    const bool win0 = dispcnt & 0x2000, win1 = dispcnt & 0x4000, winObj = (dispcnt & 0x8000) && e.objWin;
    if (!win0 && !win1 && !winObj) return 0x3F;
    auto inside = [x, y, engine](int window, uint16_t h, uint16_t v) {
        const auto& rows = wipeRows[engine][window];
        if (rows.active) { h = rows.h[y]; v = 192; }
        const int x1 = h >> 8, x2 = h & 0xFF, y1 = v >> 8, y2 = v & 0xFF;
        return (x1 <= x2 ? x >= x1 && x < x2 : x >= x1 || x < x2) &&
               (y1 <= y2 ? y >= y1 && y < y2 : y >= y1 || y < y2);
    };
    if (win0 && inside(0, e.win0h, e.win0v)) return e.winin & 0x3F;
    if (win1 && inside(1, e.win1h, e.win1v)) return (e.winin >> 8) & 0x3F;
    if (winObj && e.objWin[o + 3] > 25) return (e.winout >> 8) & 0x3F;
    return e.winout & 0x3F;
}

struct Effects
{
    uint32_t bldcnt, effect, eva, evb, evy;
    explicit Effects(const FdEngineLayers& e)
        : bldcnt(e.bldcnt), effect((e.bldcnt >> 6) & 3), eva(std::min(16, e.bldalpha & 0x1F)),
          evb(std::min(16, (e.bldalpha >> 8) & 0x1F)), evy(std::min(16, e.bldy & 0x1F)) {}

    uint32_t Composite(uint32_t mask, uint32_t v1, uint8_t f1, uint32_t v2, uint8_t f2) const
    {
        const uint32_t target2 = (f2 & 0x40) ? 0x0100 : (uint32_t)f2 << 8;
        if ((f1 & 0x40) && (bldcnt & target2))
        {
            const uint32_t a = (f1 & 0x1F) + 1;
            return a == 32 ? v1 : BlendScaled(v1, v2, a, 32 - a, 5);
        }
        const uint32_t t1 = (f1 & 0x40) ? 0x01 : f1;
        if ((bldcnt & t1) && (mask & 0x20))
        {
            if (effect == 1 && (bldcnt & target2)) return BlendScaled(v1, v2, eva, evb, 4);
            if (effect == 2) return BrightStep(v1, evy, 0x8, true);
            if (effect == 3) return BrightStep(v1, evy, 0x7, false);
        }
        return v1;
    }
};

inline uint32_t MasterBright(const FdEngineLayers& e, uint32_t c)
{
    const int mode = (e.masterBright >> 14) & 3, factor = std::min(16, e.masterBright & 0x1F);
    return mode == 1 ? BrightStep(c, factor, 0x0, true) : mode == 2 ? BrightStep(c, factor, 0xF, false) : c;
}

void Compose(const FdEngineLayers& e, bool mainEngine, const uint32_t* w3d, uint8_t hide, uint32_t* out, uint8_t* flags,
             uint8_t* objPrioOut, uint32_t* preBright = nullptr)
{
    const uint32_t dispcnt = e.dispcnt;
    const bool is3d = mainEngine && (dispcnt & 0x8);
    const bool bg3d = is3d && w3d && (dispcnt & 0x100) && !(hide & 1);
    const uint8_t* bg[4];
    for (int b = 0; b < 4; b++)
        bg[b] = e.bg[b] && ((dispcnt >> (8 + b)) & 1) && !(hide & (1 << b)) ? e.bg[b] : nullptr;
    if (is3d) bg[0] = nullptr;
    const bool objOn = (dispcnt & 0x1000) && !(hide & 0x10);
    int prio[4], order[4];
    BgOrder(e, prio, order);
    const Effects fx(e);
    const uint32_t backdrop = Bgr555(e.backdrop), backdropX = ToXrgb(backdrop);
    const uint8_t* obj[4];
    for (int j = 0; j < 4; j++) obj[j] = (dispcnt & 0x1000) ? e.obj[j] : nullptr;
    const bool windows = (dispcnt & 0x6000) || ((dispcnt & 0x8000) && e.objWin);
    const int brightMode = (e.masterBright >> 14) & 3;
    const uint32_t brightFactor = std::min(16, e.masterBright & 0x1F);
    const bool backToo = fx.effect != 0 || (bg3d && (e.bldcnt & 0x3F00));
    bool on[4];
    for (int b = 0; b < 4; b++) on[b] = (b == 0 && bg3d) || bg[b];
    int8_t seq[5][6];
    for (int j = 0; j < 5; j++)
    {
        const int op = j - 1;
        int n = 0;
        bool placed = op < 0;
        for (int i = 3; i >= 0; i--)
        {
            if (!placed && prio[order[i]] >= op) { seq[j][n++] = -1; placed = true; }
            if (on[order[i]]) seq[j][n++] = (int8_t)order[i];
        }
        if (!placed) seq[j][n++] = -1;
        while (n < 6) seq[j][n++] = -2;
    }
    auto rows = [&]<bool kWin, bool kTwo, int kBright, bool kFused>()
    {
        constexpr int need = kTwo ? 2 : 1;
        uint8_t lineMask[256];
        for (int y = 0; y < 192; y++)
        {
            const int row = e.topScreen ? 383 - y : 191 - y;
            if constexpr (kWin)
                for (int x = 0; x < 256; x++) lineMask[x] = (uint8_t)WindowMask(e, !mainEngine, x, y, ((size_t)row * 256 + x) * 4);
            const size_t rowo = (size_t)row * 1024, outo = (size_t)y * 256;
            const uint32_t* wrow = w3d ? w3d + outo : nullptr;
            for (int x = 0; x < 256; x++)
            {
                const size_t o = rowo + (size_t)x * 4;
                const uint32_t mask = kWin ? lineMask[x] : 0x3F;
                int front = 4;
                for (int j = 0; j < 4; j++)
                    if (obj[j] && obj[j][o + 3] > 25) { front = j; break; }
                objPrioOut[outo + x] = (uint8_t)front;
                const bool sprite = front < 4 && objOn && (!kWin || (mask & 0x10));
                uint32_t v1 = kFused ? backdropX : backdrop, v2 = v1;
                uint8_t f1 = 0x20, f2 = 0x20;
                int got = 0;
                auto put = [&](uint32_t v, uint8_t f) {
                    if (!got++) { v1 = v; f1 = f; } else { v2 = v; f2 = f; }
                };
                for (const int8_t* s = seq[sprite ? front + 1 : 0]; got < need && *s != -2; s++)
                {
                    const int b = *s;
                    if (b < 0) put(kFused ? X8(obj[front] + o) : C6(obj[front] + o), 0x10);
                    else if (!kWin || (mask & (1u << b)))
                    {
                        if (b == 0 && bg3d)
                        {
                            const uint32_t w = wrow[x], a8 = w >> 24;
                            if (a8 > 25) put(kFused ? ToXrgb(w & 0xFFFFFF) : w & 0xFFFFFF, (uint8_t)(0x40 | ((a8 * 31 + 127) / 255)));
                        }
                        else if (bg[b][o + 3] > 25)
                            put(kFused ? X8(bg[b] + o) : C6(bg[b] + o), (uint8_t)(1 << b));
                    }
                }
                const uint32_t c = backToo ? fx.Composite(mask, v1, f1, v2, f2) : v1;
                if (preBright) preBright[outo + x] = c;
                const uint32_t shown = kBright == 1 ? BrightStep(c, brightFactor, 0x0, true)
                                     : kBright == 2 ? BrightStep(c, brightFactor, 0xF, false) : c;
                out[outo + x] = kFused ? shown : ToXrgb(shown);
                flags[outo + x] = f1;
            }
        }
    };
    auto dispatch = [&]<int kBright>() {
        if (windows) { if (backToo) rows.template operator()<true, true, kBright, false>(); else rows.template operator()<true, false, kBright, false>(); }
        else if (kBright == 0 && !backToo && !preBright) rows.template operator()<false, false, 0, true>();
        else if (backToo) rows.template operator()<false, true, kBright, false>();
        else rows.template operator()<false, false, kBright, false>();
    };
    if (brightMode == 1) dispatch.template operator()<1>();
    else if (brightMode == 2) dispatch.template operator()<2>();
    else dispatch.template operator()<0>();
}

struct SideContext
{
    uint32_t dispcnt;
    bool bg3d;
    int order[4];
    uint32_t backdrop;
    Effects fx;
    explicit SideContext(const FdEngineLayers& e)
        : dispcnt(e.dispcnt), bg3d((e.dispcnt & 0x8) && (e.dispcnt & 0x100)), backdrop(Bgr555(e.backdrop)), fx(e)
    {
        int prio[4];
        BgOrder(e, prio, order);
    }
    uint32_t Colour(uint32_t w, const uint16_t bgPix[4], uint32_t mask) const
    {
        uint32_t v1 = backdrop, v2 = v1;
        uint8_t f1 = 0x20, f2 = 0x20;
        auto put = [&](uint32_t c, uint8_t f) { v2 = v1; f2 = f1; v1 = c; f1 = f; };
        for (int i = 0; i < 4; i++)
        {
            const int b = order[i];
            if (!(mask & (1 << b)) || !((dispcnt >> (8 + b)) & 1)) continue;
            if (b == 0 && (dispcnt & 0x8))
            {
                if (bg3d && (w >> 24) > 25) put(w & 0xFFFFFF, (uint8_t)(0x40 | (((w >> 24) * 31 + 127) / 255)));
            }
            else if (bgPix[b] & 0x8000)
                put(Bgr555(bgPix[b]), (uint8_t)(1 << b));
        }
        return fx.Composite(mask, v1, f1, v2, f2);
    }
};

// ---- display capture and VRAM display ----

inline bool InLcdc(const FdEngineLayers& a, int bank) { return (a.vramcnt[bank] & 0x87) == 0x80; }

void VramDisplay(const FdEngineLayers& a, uint32_t* out)
{
    const int bank = (a.dispcnt >> 18) & 3;
    if (!a.lcdcVram || !InLcdc(a, bank)) { std::fill(out, out + 256 * 192, 0u); return; }
    const uint16_t* vram = (const uint16_t*)(a.lcdcVram + bank * 0x20000);
    for (int i = 0; i < 256 * 192; i++) out[i] = ToXrgb(MasterBright(a, Bgr555(vram[i])));
}

inline uint16_t CapturePixel(uint32_t cap, uint32_t src, uint16_t vb)
{
    const int mode = (cap >> 29) & 3;
    if (mode == 1) return vb;
    const bool from3D = cap & (1u << 24);
    const uint32_t v = from3D ? (src & 0xFFFFFF) : src, aA = from3D ? ((src >> 24) > 25) : 1;
    const uint32_t rA = (v >> 1) & 0x1F, gA = (v >> 9) & 0x1F, bA = (v >> 17) & 0x1F;
    if (mode == 0) return (uint16_t)(rA | gA << 5 | bA << 10 | aA << 15);
    const uint32_t eva = std::min<uint32_t>(16, cap & 0x1F), evb = std::min<uint32_t>(16, (cap >> 8) & 0x1F);
    const uint32_t rB = vb & 0x1F, gB = (vb >> 5) & 0x1F, bB = (vb >> 10) & 0x1F, aB = vb >> 15;
    const uint32_t rD = std::min<uint32_t>(0x1F, (rA * aA * eva + rB * aB * evb + 8) >> 4);
    const uint32_t gD = std::min<uint32_t>(0x1F, (gA * aA * eva + gB * aB * evb + 8) >> 4);
    const uint32_t bD = std::min<uint32_t>(0x1F, (bA * aA * eva + bB * aB * evb + 8) >> 4);
    return (uint16_t)(rD | gD << 5 | bD << 10 | (((eva ? aA : 0) | (evb ? aB : 0)) << 15));
}

inline uint32_t CaptureSrcBOffset(const FdEngineLayers& a, uint32_t cap)
{
    return ((a.dispcnt >> 16) & 3) != 2 ? ((cap >> 26) & 3) << 14 : 0;
}

inline const uint16_t* CaptureSrcB(const FdEngineLayers& a, uint32_t cap)
{
    const int srcBank = (a.dispcnt >> 18) & 3;
    return !(cap & (1u << 25)) && InLcdc(a, srcBank) ? (const uint16_t*)(a.lcdcVram + srcBank * 0x20000) : nullptr;
}

int Capture(const FdEngineLayers& a, uint32_t cap, const uint32_t* pre, const uint32_t* w3d)
{
    static const int kSize[4][2] = { { 128, 128 }, { 256, 64 }, { 256, 128 }, { 256, 192 } };
    const int width = kSize[(cap >> 20) & 3][0], height = kSize[(cap >> 20) & 3][1], dest = (cap >> 16) & 3;
    if (!InLcdc(a, dest)) return -1;
    uint16_t* dst = (uint16_t*)(a.lcdcVram + dest * 0x20000);
    const uint16_t* srcB = CaptureSrcB(a, cap);
    const uint32_t srcBOfs = CaptureSrcBOffset(a, cap), dstOfs = ((cap >> 18) & 3) << 14;
    const bool from3D = cap & (1u << 24);
    for (int y = 0; y < height; y++)
    {
        uint32_t d = (dstOfs + y * width) & 0xFFFF, b = (srcBOfs + y * 256) & 0xFFFF;
        for (int x = 0; x < width; x++, d = (d + 1) & 0xFFFF, b = (b + 1) & 0xFFFF)
            dst[d] = CapturePixel(cap, from3D ? (w3d ? w3d[y * 256 + x] : 0) : pre[y * 256 + x], srcB ? srcB[b] : 0);
    }
    return dest;
}

// ---- 3D world readback ----

enum : unsigned { GL_NEAREST_ = 0x2600, GL_COLOR_BUFFER_BIT_ = 0x4000, GL_SCISSOR_TEST_ = 0x0C11, GL_PACK_ALIGNMENT_ = 0x0D05 };
typedef void (*BlitFn)(int, int, int, int, int, int, int, int, unsigned, unsigned);

struct World
{
    unsigned tex = 0, fbo = 0, smallTex = 0, smallFbo = 0;
    int w = 0, h = 0, sw = 0;
    std::vector<uint8_t> rgba;
    BlitFn blit = nullptr;

    static void Make(unsigned& t, unsigned& f, int w, int h)
    {
        auto& g = fdxgl::gl();
        if (!t) g.GenTextures(1, &t);
        if (!f) g.GenFramebuffers(1, &f);
        g.BindTexture(fdxgl::TEXTURE_2D, t);
        g.TexImage2D(fdxgl::TEXTURE_2D, 0, fdxgl::RGBA8, w, h, 0, fdxgl::RGBA, fdxgl::UNSIGNED_BYTE, nullptr);
        g.TexParameteri(fdxgl::TEXTURE_2D, fdxgl::TEXTURE_MIN_FILTER, fdxgl::LINEAR);
        g.TexParameteri(fdxgl::TEXTURE_2D, fdxgl::TEXTURE_MAG_FILTER, fdxgl::LINEAR);
        g.TexParameteri(fdxgl::TEXTURE_2D, fdxgl::TEXTURE_WRAP_S, fdxgl::CLAMP_TO_EDGE);
        g.TexParameteri(fdxgl::TEXTURE_2D, fdxgl::TEXTURE_WRAP_T, fdxgl::CLAMP_TO_EDGE);
        g.BindFramebuffer(fdxgl::FRAMEBUFFER, f);
        g.FramebufferTexture2D(fdxgl::FRAMEBUFFER, fdxgl::COLOR_ATTACHMENT0, fdxgl::TEXTURE_2D, t, 0);
    }

    bool Grab(unsigned g3Fbo, int g3W, int g3H, int dispSel, int scale)
    {
        auto& g = fdxgl::gl();
        if (!blit) blit = (BlitFn)fdx_gl_proc("glBlitFramebuffer");
        if (!blit || g3W <= 0 || g3H <= 0 || scale <= 0) return false;
        const int half = g3H / 2, small = g3W / scale;
        if (g3W != w || half != h || small != sw)
        {
            w = g3W; h = half; sw = small;
            Make(tex, fbo, w, h);
            Make(smallTex, smallFbo, sw, 192);
            rgba.assign((size_t)sw * 192 * 4, 0);
        }
        g.Disable(GL_SCISSOR_TEST_);
        const int y0 = dispSel ? half : 0;
        g.BindFramebuffer(fdxgl::READ_FRAMEBUFFER, g3Fbo);
        g.BindFramebuffer(fdxgl::DRAW_FRAMEBUFFER, fbo);
        blit(0, y0, w, y0 + half, 0, 0, w, h, GL_COLOR_BUFFER_BIT_, GL_NEAREST_);
        g.BindFramebuffer(fdxgl::READ_FRAMEBUFFER, fbo);
        g.BindFramebuffer(fdxgl::DRAW_FRAMEBUFFER, smallFbo);
        blit(0, 0, w, h, 0, 0, sw, 192, GL_COLOR_BUFFER_BIT_, GL_NEAREST_);
        g.BindFramebuffer(fdxgl::READ_FRAMEBUFFER, smallFbo);
        g.PixelStorei(GL_PACK_ALIGNMENT_, 4);
        g.ReadPixels(0, 0, sw, 192, fdxgl::RGBA, fdxgl::UNSIGNED_BYTE, rgba.data());
        return true;
    }
};

struct View
{
    NtrView ntrView;
    Scene scene;
    bool manualFlip = false;
    FdEngineLayers eng[2] = {};
    bool engSet[2] = {};
    std::vector<uint32_t> px[2], wide, w3d, pre;
    struct WideBank { bool valid = false; std::vector<uint16_t> side, center; } wideBank[4];
    int sideExtend = 0;
    std::vector<uint32_t> w3dSide, preSide, capSides, capWide;
    WideImage capImage, battleImage, worldImage;
    std::vector<uint8_t> fl[2], op[2], cursorMask;
    World world;
    BattleWide battleWide;
    uint16_t lineScroll[192][4][2] = {};
    uint16_t lineBlend[192][3] = {};
    uint8_t pal[0x400] = {};
    SDL_Renderer renderer;
    GpuCompositor* compositor = nullptr;
    SDL_Texture* worldTexture = nullptr;
    int outW = 0, outH = 0;
    uint32_t pictureFrame = 0;
    std::string lastName;
    bool haveLast = false, lastHaveWorld = false, lastCapWideNow = false, lastBattle = false;

    void Init()
    {
        ColourTables();
        const char* code = FD_GameCode();
        if (!code || !ntrView.Init(code, ".", false)) return;
        const auto& names = NtrWatch::Names();
        for (size_t i = 0; i < names.size() && i < NtrWatch::kMax; i++)
        {
            const std::string& n = names[i];
            if (n == "FieldInput_Update" || n == "Battle_BattleMain" || n == "Battle_Main")
                g_playbackBit[i] = 1;
            else if (n == "BattleInput_CheckTouch" || n == "BattleSystem_MenuInput" ||
                     n == "RunTextPrinter" || n == "SysTask_RunTextPrinter" ||
                     n == "Task_StartMenu" || n == "StartMenu_Main")
                g_playbackBit[i] = 2;
        }
    }

    void FillScreens(ScreenImage screens[8])
    {
        for (int i = 0; i < 8; i++) screens[i] = {};
        for (int s = 0; s < 2; s++) { screens[s].pixels = px[s].data(); screens[s].flags = fl[s].data(); }
        screens[2].pixels = g_dexCover[0];
        screens[3].pixels = g_dexCover[1];
        screens[4].pixels = g_dexPages[0];
        screens[5].pixels = g_dexPages[1];
        screens[7].pixels = ntrView.shoesPic.data();
    }

    bool BankCurrent(int n, const uint16_t* now) const
    {
        return wideBank[n].valid && sideExtend && !memcmp(wideBank[n].center.data(), now, 256 * 192 * 2);
    }

    int BgShowsBank(const FdEngineLayers& a, int b) const
    {
        const uint32_t mode = a.dispcnt & 7;
        const bool bitmap = b == 2 ? mode == 5 : mode >= 3 && mode <= 5;
        if (!a.bg[b] || !((a.dispcnt >> (8 + b)) & 1) || !bitmap || (a.bgcnt[b] & 0x84) != 0x84) return -1;
        for (int n = 0; n < 4; n++)
        {
            const WideBank& w = wideBank[n];
            if (!w.valid || !sideExtend) continue;
            int drawn = 0, same = 0;
            for (int y = 0; y < 192; y += 3)
            {
                const int row = a.topScreen ? 383 - y : 191 - y;
                for (int x = 0; x < 256; x += 5)
                {
                    const uint8_t* p = a.bg[b] + ((size_t)row * 256 + x) * 4;
                    if (p[3] <= 25) continue;
                    drawn++;
                    const uint16_t c = w.center[y * 256 + x];
                    if ((c & 0x8000) && C6(p) == Bgr555(c)) same++;
                }
            }
            if (drawn >= 1000 && same * 100 >= drawn * 98) return n;
        }
        return -1;
    }

    void CaptureSides(uint32_t cap, int dest, const uint16_t* srcWide, const uint16_t* srcEdge)
    {
        WideBank& w = wideBank[dest];
        w.valid = false;
        if (!sideExtend || ((cap >> 20) & 3) != 3 || ((cap >> 18) & 3) != 0) return;
        const int sw2 = 2 * sideExtend;
        const bool from3D = cap & (1u << 24);
        w.side.resize((size_t)192 * sw2);
        for (int y = 0; y < 192; y++)
            for (int k = 0; k < sw2; k++)
            {
                const size_t i = (size_t)y * sw2 + k;
                const uint16_t vb = srcWide ? srcWide[i] : srcEdge ? srcEdge[y * 2 + (k >= sideExtend)] : 0;
                w.side[i] = CapturePixel(cap, from3D ? w3dSide[i] : preSide[i], vb);
            }
        const uint16_t* bank = (const uint16_t*)(eng[0].lcdcVram + dest * 0x20000);
        w.center.assign(bank, bank + 256 * 192);
        w.valid = true;
    }

    // Read the game's red battle cursor to drive the panel outline, then erase it from the touch screen.
    void BattleCursor()
    {
        const bool cmd = !strcmp(scene.name, "battle-cmd"), moves = !strcmp(scene.name, "battle-moves");
        if ((!cmd && !moves) || px[1].size() < 256 * 192 || fl[1].size() < 256 * 192) return;
        uint32_t* p = px[1].data();
        uint8_t* f = fl[1].data();
        auto isRed = [&](int i) {
            const uint32_t c = p[i];
            return LayerClass(f[i]) == LAYER_OBJ && ((c >> 16) & 0xFF) >= 200 && ((c >> 8) & 0xFF) <= 40 && (c & 0xFF) <= 40;
        };
        int x0 = 256, y0 = 192, x1 = -1, y1 = -1, n = 0;
        for (int y = 24; y < 192; y++)
            for (int x = 0; x < 256; x++)
                if (isRed(y * 256 + x)) { n++; x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y); }
        if (n < 96 || n > 400 || x1 - x0 < 60 || y1 - y0 < 30) { ntrView.battleSel = -1; return; }
        const int cx = (x0 + x1) / 2, cy = (y0 + y1) / 2;
        const int sel = cmd ? (cy < 140 ? 0 : cx < 85 ? 1 : cx < 171 ? 3 : 2)
                            : (cy >= 150 ? -1 : (cx < 128 ? 0 : 1) + (cy < 84 ? 0 : 2));
        ntrView.battleSel = sel;
        if (sel < 0) return;
        const int X0 = x0 - 2, X1 = x1 + 2, Y0 = y0 - 2, Y1 = y1 + 2;
        if (cursorMask.size() < 256 * 192) cursorMask.assign(256 * 192, 0);
        uint8_t* mask = cursorMask.data();
        const int minY = std::max(Y0, 0), maxY = std::min(Y1, 191);
        const int minX = std::max(X0, 0), maxX = std::min(X1, 255);
        for (int y = minY; y <= maxY; y++)
            for (int x = minX; x <= maxX; x++)
            {
                const int i = y * 256 + x;
                if (!((x < X0 + 14 || x > X1 - 14) && (y < Y0 + 13 || y > Y1 - 13)) || LayerClass(f[i]) != LAYER_OBJ) continue;
                const uint32_t c = p[i];
                const int r = (c >> 16) & 0xFF, g = (c >> 8) & 0xFF, b = c & 0xFF;
                mask[i] = (r >= 200 && g <= 40 && b <= 40) || (r >= 246 && g >= 246 && b >= 246);
            }
        for (int pass = 0; pass < 2; pass++)
            for (int y = minY; y <= maxY; y++)
            {
                const bool level = y < Y0 + 6 || y > Y1 - 6;
                if (level != (pass == 1)) continue;
                for (int x = minX; x <= maxX; x++)
                {
                    if (!mask[y * 256 + x]) continue;
                    int sx = x, sy = y;
                    if (level) for (int step = x < cx ? 1 : -1; sx >= 0 && sx < 256 && mask[y * 256 + sx];) sx += step;
                    else for (int step = y < cy ? 1 : -1; sy >= 0 && sy < 192 && mask[sy * 256 + x];) sy += step;
                    if (sx >= 0 && sx < 256 && sy >= 0 && sy < 192) { p[y * 256 + x] = p[sy * 256 + sx]; f[y * 256 + x] = f[sy * 256 + sx]; }
                }
            }
        for (int y = minY; y <= maxY; y++)
            memset(mask + y * 256 + minX, 0, (size_t)(maxX - minX + 1));
    }

    std::vector<uint32_t> presentation;
    std::vector<uint8_t> presentationFlags;

    // HGSS uses 0..255 for a full-width vertical shutter (e.g. evolution).
    // Its exclusive last column would stretch the outside layer across the
    // entire right margin. Continue the interior only in the wide view.
    void ContinueShutter(const FdEngineLayers& a, ScreenImage& top)
    {
        if ((!scene.wide && !scene.edgeFill) || !a.topScreen || (a.dispcnt & 0xE000) != 0x2000 ||
            wipeRows[0][0].active || a.win0h != 255 || (a.winin & 31) != 31 ||
            (a.winout & 31) == 31) return;
        const int first = a.win0v >> 8, end = std::min<int>(192, a.win0v & 255);
        if (first >= end) return;
        presentation = px[0];
        presentationFlags = fl[0];
        for (int y = first; y < end; ++y)
        {
            const int i = y * 256 + 255;
            if (LayerClass(fl[0][i]) == LAYER_OBJ || LayerClass(fl[0][i - 1]) == LAYER_OBJ) continue;
            presentation[i] = px[0][i - 1];
            presentationFlags[i] = fl[0][i - 1];
        }
        top.pixels = presentation.data();
        top.flags = presentationFlags.data();
    }

    // After a skipped VBlank the battle's full-width sprite shutter can
    // precede scene detection. The field renderer would remove pieces of
    // its edge as stray sprites. Only extend a completely row-flat image.
    bool SpriteShutter() const
    {
        bool covered = false;
        for (int y = 0; y < 192; ++y)
        {
            const int i = y * 256;
            if (px[0][i] != px[0][i + 255]) return false;
            if (LayerClass(fl[0][i]) == LAYER_OBJ || LayerClass(fl[0][i + 255]) == LAYER_OBJ)
                covered = true;
        }
        if (!covered) return false;
        for (int i = 0; i < 256 * 192; i += 256)
            for (int x = 1; x < 255; ++x)
                if (px[0][i + x] != px[0][i]) return false;
        return true;
    }

    void PickScene(const MergedView& view, ScreenImage* screens)
    {
        const FdEngineLayers& a = eng[0];
        BattleCursor();
        ntrView.g4.engA.MasterBrightness = eng[0].masterBright;
        ntrView.g4.engB.MasterBrightness = eng[1].masterBright;
        scene = ntrView.Frame(view.width, screens, eng[0].topScreen != 0, manualFlip);
        ContinueShutter(a, screens[0]);
        MergedPrepareEdgeWindows(scene, screens);
        const uint32_t mode = a.dispcnt & 7;
        const bool bg2Bitmap = (a.dispcnt & (1 << 10)) && ((mode == 5 && (a.bgcnt[2] & 0x80)) || mode == 6);
        const bool bg3Bitmap = (a.dispcnt & (1 << 11)) && mode >= 3 && mode <= 5 && (a.bgcnt[3] & 0x80);
        const bool under3D = eng[0].topScreen && (a.dispcnt & (1 << 3)) && (a.dispcnt & (1 << 8)) &&
            (((a.bldcnt & (1 << 10)) && bg2Bitmap) || ((a.bldcnt & (1 << 11)) && bg3Bitmap));
        const bool fading = pictureFrame && ntrView.frame - pictureFrame < 10;
        if (scene.wide && MergedEdgesArePicture(scene, screens, under3D, fading, fading))
            pictureFrame = ntrView.frame ? ntrView.frame : 1;
        scene.narrow = scene.wide && pictureFrame && ntrView.frame - pictureFrame < 10;
        if (lastName != scene.name)
        {
            lastName = scene.name;
            Log("frame %u: %s%s", ntrView.frame, scene.name, scene.wide ? " (wide)" : "");
        }
    }

    void DrawView(int winW, int winH, const ScreenImage* screens, const WideImage* drawn, bool reuse = false)
    {
        renderer.outW = winW;
        renderer.outH = winH;
        renderer.windowFbo = 0;
        renderer.target = nullptr;
        if (!compositor)
        {
            compositor = new GpuCompositor(&renderer);
            compositor->KeepFrame = true;
        }
        auto& g = fdxgl::gl();
        g.Disable(fdxgl::DEPTH_TEST);
        g.Disable(fdxgl::CULL_FACE);
        g.Disable(GL_SCISSOR_TEST_);
        g.Disable(fdxgl::STENCIL_TEST);
        g.ColorMask(1, 1, 1, 1);
        g.BindFramebuffer(fdxgl::FRAMEBUFFER, 0);
        g.Viewport(0, 0, winW, winH);
        renderer.ResetGlCache();
        compositor->Draw(scene, screens, winW, winH, false, drawn, reuse);
    }

    bool Repeat(int winW, int winH)
    {
        if (!haveLast || !compositor || winW != outW || winH != outH) return false;
        const MergedView view = MergedMakeView(winW, winH);
        FdxGlState saved;
        saved.Save();
        ScreenImage screens[8];
        FillScreens(screens);
        PickScene(view, screens);
        const WideImage* drawn = lastHaveWorld ? &worldImage : nullptr;
        if (scene.edgeFill && view.width >= 300 && lastBattle) { scene.wide = true; drawn = &battleImage; }
        else if (lastCapWideNow && scene.wide && !scene.items.empty() && scene.items[0].screen == 0) { drawn = &capImage; scene.narrow = false; }
        DrawView(winW, winH, screens, drawn, true);
        saved.Load();
        return true;
    }

    void Frame(int winW, int winH, unsigned g3Fbo, int g3W, int g3H, int dispSel, bool paused)
    {
        if (!engSet[0] || !engSet[1]) return;
        engSet[0] = engSet[1] = false;
        if (!fdxgl::gl().Load()) return;
        outW = winW;
        outH = winH;
        const MergedView view = MergedMakeView(winW, winH);
        FdxGlState saved;
        saved.Save();

        const FdEngineLayers& a = eng[0];
        const bool show3D = ((a.dispcnt >> 16) & 3) == 1 && (a.dispcnt & 0x100) && (a.dispcnt & 0x8);
        const int bright = (a.masterBright >> 14) & 3;
        const bool fullFade = (bright == 1 || bright == 2) && (a.masterBright & 0x1F) >= 16;
        const int scale = g3H / 384 > 0 ? g3H / 384 : 1;
        const uint32_t cap = a.dispcapcnt && a.lcdcVram ? *a.dispcapcnt : 0;
        const bool capture = cap & 0x80000000u;
        const bool capture3D = capture && ((cap >> 29) & 3) != 1 && (a.dispcnt & 0x8) &&
                               ((cap & (1u << 24)) || (a.dispcnt & 0x100));
        worldImage = WideImage();
        WideImage& wi = worldImage;
        const bool grabbed = (show3D || fullFade || capture3D) && world.Grab(g3Fbo, g3W, g3H, dispSel, scale);
        const bool haveWorld = (show3D || fullFade) && grabbed;
        const int ww = world.sw;
        if (haveWorld)
        {
            wide.resize((size_t)ww * 192);
            for (int y = 0; y < 192; y++)
            {
                const uint8_t* src = world.rgba.data() + (size_t)(191 - y) * ww * 4;
                uint32_t* dst = wide.data() + (size_t)y * ww;
                for (int x = 0; x < ww; x++, src += 4)
                    dst[x] = (uint32_t)(src[3] > 25 ? src[3] : 0) << 24 | (uint32_t)src[0] << 16 | (uint32_t)src[1] << 8 | src[2];
            }
            wi.pixels = wide.data();
            wi.w = ww;
            wi.h = 192;
            int mode = bright, f = std::min(16, a.masterBright & 0x1F);
            if ((mode != 1 && mode != 2) || !f)
            {
                const int effect = (a.bldcnt >> 6) & 3;
                mode = (a.bldcnt & 1) && effect >= 2 ? (effect == 2 ? 1 : 2) : 0;
                f = mode ? std::min(16, a.bldy & 0x1F) : 0;
            }
            wi.fadeMode = mode;
            wi.fade = f;
        }
        if (grabbed)
        {
            w3d.resize(256 * 192);
            int cols[256];
            for (int x = 0; x < 256; x++)
                cols[x] = std::clamp((int)MergedWideX(view.originX + (x + 0.5f) * view.unit, ww, winW, winH), 0, ww - 1);
            for (int y = 0; y < 192; y++)
            {
                const uint8_t* src = world.rgba.data() + (size_t)(191 - y) * ww * 4;
                for (int x = 0; x < 256; x++)
                {
                    const uint8_t* p = src + cols[x] * 4;
                    w3d[y * 256 + x] = (uint32_t)p[3] << 24 | (uint32_t)g_w6[p[2]] << 16 | (uint32_t)g_w6[p[1]] << 8 | g_w6[p[0]];
                }
            }
        }

        int extend = view.width >= 300 && a.topScreen ? (int)std::ceil((view.width - 256.0f) / 2.0f) : 0;
        if (extend > 384) extend = 0;
        if (extend != sideExtend) { sideExtend = extend; for (WideBank& w : wideBank) w.valid = false; }
        const int sw2 = 2 * extend, dispModeA = (a.dispcnt >> 16) & 3;
        int shownBank = -1, bgBank[4] = { -1, -1, -1, -1 };
        if (extend && a.lcdcVram)
        {
            const int n = (a.dispcnt >> 18) & 3;
            if (dispModeA == 2 && InLcdc(a, n) && BankCurrent(n, (const uint16_t*)(a.lcdcVram + n * 0x20000))) shownBank = n;
            if (dispModeA == 1) for (int b = 2; b < 4; b++) bgBank[b] = BgShowsBank(a, b);
        }
        // The live world normally replaces backdrop pixels. During a wipe those
        // pixels hide the world. Use the same placed image as display captures
        // so that both the center and the sides respect the window masks.
        const bool wipe = extend && show3D && grabbed &&
            (((a.dispcnt & 0x2000) && wipeRows[0][0].active) ||
             ((a.dispcnt & 0x4000) && wipeRows[0][1].active));
        // The exclusive 255 boundary is still used by the raw DS image.
        auto fullWipeRow = [&](int y) {
            return wipe && (a.dispcnt & 0xE000) == 0x2000 && wipeRows[0][0].h[y] == 255;
        };
        const bool capWideNow = wipe || shownBank >= 0 || bgBank[2] >= 0 || bgBank[3] >= 0;
        if (extend && (capWideNow || capture))
        {
            if (grabbed) w3dSide.resize((size_t)192 * sw2);
            else w3dSide.assign((size_t)192 * sw2, 0u);
            preSide.resize((size_t)192 * sw2);
            int cols[2 * 384];
            for (int k = 0; k < sw2 && grabbed; k++)
            {
                const int bx = k < extend ? k - extend : 256 + k - extend;
                cols[k] = std::clamp((int)MergedWideX(view.originX + (bx + 0.5f) * view.unit, ww, winW, winH), 0, ww - 1);
            }
            const SideContext sideCtx(a);
            for (int y = 0; y < 192; y++)
            {
                const uint8_t* src = grabbed ? world.rgba.data() + (size_t)(191 - y) * ww * 4 : nullptr;
                const int row = a.topScreen ? 383 - y : 191 - y;
                const uint32_t maskL = WindowMask(a, 0, 0, y, ((size_t)row * 256) * 4);
                const int right = fullWipeRow(y) ? 254 : 255;
                const uint32_t maskR = WindowMask(a, 0, right, y, ((size_t)row * 256 + right) * 4);
                for (int k = 0; k < sw2; k++)
                {
                    const size_t i = (size_t)y * sw2 + k;
                    if (src)
                    {
                        const uint8_t* p = src + cols[k] * 4;
                        w3dSide[i] = (uint32_t)p[3] << 24 | (uint32_t)g_w6[p[2]] << 16 | (uint32_t)g_w6[p[1]] << 8 | g_w6[p[0]];
                    }
                    uint16_t bgPix[4] = {};
                    for (int b = 2; b < 4; b++) if (bgBank[b] >= 0) bgPix[b] = wideBank[bgBank[b]].side[i];
                    preSide[i] = sideCtx.Colour(w3dSide[i], bgPix, k < extend ? maskL : maskR);
                }
            }
            if (capWideNow)
            {
                capSides.resize((size_t)192 * sw2);
                for (size_t i = 0; i < capSides.size(); i++)
                    capSides[i] = 0xFF000000u | ToXrgb(MasterBright(a, shownBank >= 0 ? Bgr555(wideBank[shownBank].side[i]) : preSide[i]));
            }
        }

        for (int e = 0; e < 2; e++)
        {
            const FdEngineLayers& l = eng[e];
            const int s = l.topScreen ? 0 : 1;
            px[s].resize(256 * 192);
            fl[s].resize(256 * 192);
            op[e].resize(256 * 192);
            if (e == 0 && capture) pre.resize(256 * 192);
            Compose(l, e == 0, e == 0 && grabbed ? w3d.data() : nullptr, s == 0 ? ntrView.topDrop : 0, px[s].data(),
                    fl[s].data(), op[e].data(), e == 0 && capture ? pre.data() : nullptr);
            if (e != 0) continue;
            if (((l.dispcnt >> 16) & 3) == 2) VramDisplay(l, px[s].data());
            if (capture)
            {
                const uint16_t* srcB = CaptureSrcB(l, cap);
                const int srcBank = (l.dispcnt >> 18) & 3;
                const bool srcWide = srcB && CaptureSrcBOffset(l, cap) == 0 && BankCurrent(srcBank, srcB);
                uint16_t srcEdge[2 * 192];
                if (srcB)
                    for (int y = 0; y < 192; y++)
                    {
                        const uint32_t b = (CaptureSrcBOffset(l, cap) + y * 256) & 0xFFFF;
                        srcEdge[y * 2] = srcB[b];
                        srcEdge[y * 2 + 1] = srcB[(b + 255) & 0xFFFF];
                    }
                const int captured = Capture(l, cap, pre.data(), grabbed ? w3d.data() : nullptr);
                if (captured >= 0)
                {
                    __atomic_store_n(&g_fdCapturedBanks[captured], 1, __ATOMIC_RELEASE);
                    CaptureSides(cap, captured, srcWide ? wideBank[srcBank].side.data() : nullptr, srcB ? srcEdge : nullptr);
                }
                if (*l.dispcapcnt == cap) *l.dispcapcnt = cap & ~0x80000000u;
            }
        }
        ScreenImage screens[8];
        FillScreens(screens);
        if (!paused) PickScene(view, screens);

        const WideImage* drawn = haveWorld ? &wi : nullptr;
        bool battle = false;
        if (scene.edgeFill && view.width >= 300)
        {
            const int tu = eng[0].topScreen ? 0 : 1;
            const FdEngineLayers& t = eng[tu];
            for (int y = 0; y < 192; y++)
            {
                for (int b = 0; b < 4; b++) { lineScroll[y][b][0] = t.hofs[b]; lineScroll[y][b][1] = t.vofs[b]; }
                lineBlend[y][0] = t.bldcnt;
                lineBlend[y][1] = t.bldy & 0x1F;
                lineBlend[y][2] = t.masterBright;
            }
            if (t.bgPltt && t.objPltt) { memcpy(pal, t.bgPltt, 0x200); memcpy(pal + 0x200, t.objPltt, 0x200); }
            BattleWide::Engine be { FD_VBlankCount(), t.dispcnt, { t.bgcnt[0], t.bgcnt[1], t.bgcnt[2], t.bgcnt[3] },
                (uint8_t)(t.winout & 0xFF), t.bgVram, t.objVram, t.bgVramSize, t.objVramSize, op[tu].data(),
                lineScroll, lineBlend, t.bgPltt && t.objPltt ? pal : nullptr, t.oam };
            const int bExt = (int)std::ceil((view.width - 256.0f) / 2.0f);
            if (battleWide.GrabEngine(be, screens[0], bExt, drawn, view.width, tu))
            {
                battleWide.Render(battleImage);
                scene.wide = true;
                drawn = &battleImage;
                battle = true;
            }
        }
        else if (strcmp(scene.name, "battle-submenu") && strcmp(scene.name, "summary") && strcmp(scene.name, "naming"))
            battleWide.Reset();

        const bool shutter = !battle && !capWideNow && extend && haveWorld && scene.wide && SpriteShutter();
        if ((capWideNow || shutter) && !battle && scene.wide && !scene.items.empty() && scene.items[0].screen == 0)
        {
            const int w = 256 + sw2;
            capWide.resize((size_t)w * 192);
            for (int y = 0; y < 192; y++)
            {
                uint32_t* row = capWide.data() + (size_t)y * w;
                if (shutter)
                {
                    std::fill_n(row, w, 0xFF000000u | px[0][y * 256]);
                    continue;
                }
                const uint32_t* side = capSides.data() + (size_t)y * sw2;
                std::copy(side, side + extend, row);
                for (int x = 0; x < 256; x++) row[extend + x] = 0xFF000000u | px[0][y * 256 + x];
                std::copy(side + extend, side + sw2, row + extend + 256);
                if (fullWipeRow(y))
                    row[extend + 255] = side[extend];
            }
            capImage = WideImage();
            capImage.pixels = capWide.data();
            capImage.w = w;
            capImage.h = 192;
            capImage.placed = true;
            capImage.baseX = -extend;
            drawn = &capImage;
            scene.narrow = false;
        }
        lastBattle = battle;

        if (haveWorld)
        {
            worldTexture = FdxSdl_WrapTexture(worldTexture, world.tex, world.w, world.h);
            wi.zcTex = worldTexture;
            wi.zcSlot = -1;
            wi.zcStale = false;
        }
        DrawView(winW, winH, screens, drawn);
        saved.Load();
        haveLast = true;
        lastHaveWorld = haveWorld;
        lastCapWideNow = capWideNow || shutter;
    }

    bool Touch(int x, int y, int winW, int winH, int& tx, int& ty)
    {
        if (!outW || !outH || winW <= 0 || winH <= 0) return false;
        const MergedView mv = MergedMakeView(outW, outH);
        const float bx = ((float)x * outW / winW - mv.originX) / mv.unit;
        const float by = ((float)y * outH / winH - mv.originY) / mv.unit;
        if (!MergedTouch(scene, bx, by, tx, ty)) return false;
        tx = std::clamp(tx, 0, 255);
        ty = std::clamp(ty, 0, 191);
        return true;
    }
};

View* g_view;

View* TheView()
{
    if (!g_view && FD_GameCode())
    {
        g_view = new View();
        g_view->Init();
    }
    return g_view && g_view->ntrView.on ? g_view : nullptr;
}

} // namespace

extern "C" void FD_Watch(const char* name, int* slot)
{
    FD_WatchImpl(name, slot);
    if (*slot >= 0) g_fdPlaybackEvents.fetch_or(g_playbackBit[*slot], std::memory_order_relaxed);
}

extern "C" int FD_ViewOn(void) { return TheView() ? 1 : 0; }

extern "C" float FD_ViewWideScale(int winW, int winH)
{
    return winW > 0 && winH > 0 ? std::clamp(MergedMakeView(winW, winH).width / 256.0f, 1.0f, 2.5f) : 1.0f;
}

extern "C" void FD_ViewEngine(int isSub, const FdEngineLayers* e)
{
    if (View* v = TheView(); v && e) { v->eng[isSub ? 1 : 0] = *e; v->engSet[isSub ? 1 : 0] = true; }
}

extern "C" void FD_ViewFrame(int winW, int winH, unsigned g3Fbo, int g3W, int g3H, int dispSel, int paused)
{
    if (View* v = TheView()) v->Frame(winW, winH, g3Fbo, g3W, g3H, dispSel, paused != 0);
}

extern "C" int FD_ViewRepeat(int winW, int winH)
{
    View* v = TheView();
    return v && v->Repeat(winW, winH) ? 1 : 0;
}

extern "C" int FD_Merged_MapTouch(int px, int py, int winW, int winH, int* outDsX, int* outDsY)
{
    int tx = 0, ty = 0;
    if (View* v = TheView())
    {
        if (!v->Touch(px, py, winW, winH, tx, ty)) return 0;
    }
    else
    {
        if (winW <= 0 || winH <= 0) return 0;
        float w = (float)winW, h = w * 384.0f / 256.0f;
        if (h > winH) { h = (float)winH; w = h * 256.0f / 384.0f; }
        tx = (int)((px - (winW - w) / 2) * 256.0f / w);
        ty = (int)((py - ((winH - h) / 2 + h / 2)) * 192.0f / (h / 2));
        if (tx < 0 || tx > 255 || ty < 0 || ty > 191) return 0;
    }
    *outDsX = tx;
    *outDsY = ty;
    return 1;
}

extern "C" void FD_ToggleBottomOverlay(void) { if (View* v = TheView()) v->manualFlip = !v->manualFlip; }
extern "C" int FD_BottomOverlayOn(void) { return g_view && g_view->manualFlip ? 1 : 0; }
