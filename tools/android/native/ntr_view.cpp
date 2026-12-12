/*
 * ntr_view.cpp -- FullDex's single-screen view for the native SoulSilver and HeartGold on Android (libfdview.a in the
 * Android kit, built by build_android_ntr_kit.py; libsim calls it through fd_view.h).
 *
 * The layouts are FullDex's own code, as in upstream's native Black and White (eidos host/fdx_view.cpp):
 * frontend/scene_gen4_wide.h (main.cpp's pickScene for SoulSilver and HeartGold, written by tools/native/make_scene_gen4_wide.py),
 * merged.h (the picture made from the pieces), gpucompose.h (drawn by the graphics chip) and battlewide.h (the battle
 * drawn out to the view's edges from the engine's own layers). What main.cpp reads from
 * melonDS comes from libsim instead:
 *   - the two screens with each pixel's layer: libsim's layer buffers composed here with melonDS's rules and colours
 *     (its 6-bit blending, its widening of the DS's 5-bit colours), as FullDex's layouts look for exact colours;
 *   - the widescreen world: libsim's 3D framebuffer, widened by g_fdWideScale (build_android_ntr_kit.py), as a texture
 *     for the compositor and a 1x copy read back for the top screen's 3D pixels and the layouts;
 *   - which game functions, applications and overlays ran: g_fdWatchLast, stamped by the game
 *     (tools/android/native/hgss_watch.py).
 */
#define FULLDEX_NO_MELONDS
#include "SDL.h" // fdx_sdl/, first on the include path: the part of SDL's renderer gpucompose.h draws with
#include "scene_gen4_wide.h"
#include "scene_gen5.h" // FULLDEX_RPV_VIEW: main.cpp's Platinum layouts (pickSceneBw2 with PtFuncs)
#include "gpucompose.h"
#include "battlewide.h"
#include "fd_view.h"

#if defined(__ANDROID__) /* FULLDEX_DSK_LOG: desktop builds (tools/native/desktop) log to stderr only */
#include <android/log.h>
#endif
#include <sys/stat.h>
#include <unistd.h>

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <memory>
#include <string>
#include <vector>

extern "C" {
// The game's function watch (fd_watch.c, written by hgss_watch.py): absent from games without it (Platinum).
extern unsigned g_fdWatchFrame __attribute__((weak));
extern unsigned g_fdWatchLast[] __attribute__((weak));
extern const unsigned g_fdWatchCount __attribute__((weak));
extern const char* const g_fdWatchNames[] __attribute__((weak));
extern const char* const g_fdWatchApps[] __attribute__((weak));
// FULLDEX_RPV_VIEW: "platinum" in Platinum's watch (plat_watch.py), absent from SoulSilver's and HeartGold's.
extern const char g_fdWatchGame[] __attribute__((weak));
void* SDL_GL_GetProcAddress(const char* proc);

float g_fdWideScale = 1.0f;
void* fdx_gl_proc(const char* name) { return SDL_GL_GetProcAddress(name); }

// Counted by the game's FullDex patch (hgss-fulldex.patch, plat-fulldex.patch: FULLDEX_HGGAME), kept by upstream's
// libsim on the other systems; weak, so a definition of the game's own wins.
__attribute__((weak)) int g_fdBattleTick, g_fdBattleSubTick, g_fdBattleInputTick, g_fdStartMenuOpen;
}

namespace {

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

bool WatchPresent() { return &g_fdWatchCount != nullptr && g_fdWatchNames != nullptr && g_fdWatchLast != nullptr; }

// ---- melonDS's colours (GPU2D_Soft.h): channels of 6 bits, red in the low byte, green in the next, blue above ----

uint8_t g_c6[256]; // libsim's 8-bit 2D channel, SIM_u16ToRGB's (c * 527 + 23) >> 6, back to the DS's 5 bits, << 1
uint8_t g_w6[256]; // the 3D's 8-bit channel to 6 bits
uint8_t g_x8[256]; // FULLDEX_SPEED_COMPOSE_X8: the 2D channel straight to the 8-bit XRGB channel, ToXrgb(C6) in one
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
// FULLDEX_SPEED_COMPOSE_X8: a 2D layer's pixel already as Compose would show it (C6 then ToXrgb): one table a channel.
inline uint32_t X8(const uint8_t* p) { return (uint32_t)g_x8[p[0]] << 16 | (uint32_t)g_x8[p[1]] << 8 | g_x8[p[2]]; }
inline uint32_t Bgr555(uint16_t c) { return ((c & 31) << 1) | (((c >> 5) & 31) << 9) | (((c >> 10) & 31) << 17); }

inline uint32_t Blend4(uint32_t v1, uint32_t v2, uint32_t eva, uint32_t evb)
{
    uint32_t r = (((v1 & 0x00003F) * eva) + ((v2 & 0x00003F) * evb) + 0x000008) >> 4;
    uint32_t g = ((((v1 & 0x003F00) * eva) + ((v2 & 0x003F00) * evb) + 0x000800) >> 4) & 0x007F00;
    uint32_t b = ((((v1 & 0x3F0000) * eva) + ((v2 & 0x3F0000) * evb) + 0x080000) >> 4) & 0x7F0000;
    if (r > 0x00003F) r = 0x00003F;
    if (g > 0x003F00) g = 0x003F00;
    if (b > 0x3F0000) b = 0x3F0000;
    return r | g | b;
}
inline uint32_t Blend5(uint32_t v1, uint32_t v2, uint32_t alpha5)
{
    const uint32_t eva = (alpha5 & 0x1F) + 1, evb = 32 - eva;
    if (eva == 32) return v1;
    uint32_t r = (((v1 & 0x00003F) * eva) + ((v2 & 0x00003F) * evb) + 0x000010) >> 5;
    uint32_t g = ((((v1 & 0x003F00) * eva) + ((v2 & 0x003F00) * evb) + 0x001000) >> 5) & 0x007F00;
    uint32_t b = ((((v1 & 0x3F0000) * eva) + ((v2 & 0x3F0000) * evb) + 0x100000) >> 5) & 0x7F0000;
    if (r > 0x00003F) r = 0x00003F;
    if (g > 0x003F00) g = 0x003F00;
    if (b > 0x3F0000) b = 0x3F0000;
    return r | g | b;
}
inline uint32_t BrightUp(uint32_t v, uint32_t factor, uint32_t bias)
{
    uint32_t rb = v & 0x3F003F, g = v & 0x003F00;
    rb += ((((0x3F003F - rb) * factor) + (bias * 0x010001)) >> 4) & 0x3F003F;
    g += ((((0x003F00 - g) * factor) + (bias * 0x000100)) >> 4) & 0x003F00;
    return rb | g;
}
inline uint32_t BrightDown(uint32_t v, uint32_t factor, uint32_t bias)
{
    uint32_t rb = v & 0x3F003F, g = v & 0x003F00;
    rb -= (((rb * factor) + (bias * 0x010001)) >> 4) & 0x3F003F;
    g -= (((g * factor) + (bias * 0x000100)) >> 4) & 0x003F00;
    return rb | g;
}
// 6 bits a channel to the 0xRRGGBB melonDS shows: (c << 2) | (c >> 4)
inline uint32_t ToXrgb(uint32_t v)
{
    const uint32_t r = v & 0x3F, g = (v >> 8) & 0x3F, b = (v >> 16) & 0x3F;
    return ((r << 2) | (r >> 4)) << 16 | ((g << 2) | (g >> 4)) << 8 | ((b << 2) | (b >> 4));
}

// The parts of melonDS's compositing that Compose and the captured pictures' sides (SideColour) share.

// The BGs back to front as libsim orders them: the larger priority number first, of two alike the larger BG number.
void BgOrder(const FdEngineLayers& e, int prio[4], int order[4])
{
    for (int b = 0; b < 4; b++) prio[b] = e.bgcnt[b] & 3;
    int left[4] = { prio[0], prio[1], prio[2], prio[3] };
    for (int i = 0; i < 4; i++)
    {
        int best = 0, bestP = -1;
        for (int b = 0; b < 4; b++)
            if (left[b] >= 0 && left[b] >= bestP) { best = b; bestP = left[b]; }
        order[i] = best;
        left[best] = -1;
    }
}

// The window mask at screen pixel (x, y) (melonDS's WindowMask): bits 0-3 the BGs, 4 the sprites, 5 colour effects.
// o: the pixel's offset in the layer buffers, for the sprite window.
inline uint32_t WindowMask(const FdEngineLayers& e, int x, int y, size_t o)
{
    const uint32_t dispcnt = e.dispcnt;
    const bool win0 = dispcnt & 0x2000, win1 = dispcnt & 0x4000, winObj = (dispcnt & 0x8000) && e.objWin;
    if (!win0 && !win1 && !winObj) return 0x3F;
    auto inside = [x, y](uint16_t h, uint16_t v) {
        const int x1 = h >> 8, x2 = h & 0xFF, y1 = v >> 8, y2 = v & 0xFF;
        const bool inX = x1 <= x2 ? x >= x1 && x < x2 : x >= x1 || x < x2;
        const bool inY = y1 <= y2 ? y >= y1 && y < y2 : y >= y1 || y < y2;
        return inX && inY;
    };
    if (win0 && inside(e.win0h, e.win0v)) return e.winin & 0x3F;
    if (win1 && inside(e.win1h, e.win1v)) return (e.winin >> 8) & 0x3F;
    if (winObj && e.objWin[o + 3] > 25) return (e.winout >> 8) & 0x3F;
    return e.winout & 0x3F;
}

// The colour effect (melonDS's ColorComposite) of the front layer (v1, flag f1) over the one behind it (v2, f2).
struct Effects
{
    uint32_t bldcnt, effect, eva, evb, evy;
    explicit Effects(const FdEngineLayers& e)
        : bldcnt(e.bldcnt), effect((e.bldcnt >> 6) & 3), eva(std::min(16, e.bldalpha & 0x1F)),
          evb(std::min(16, (e.bldalpha >> 8) & 0x1F)), evy(std::min(16, e.bldy & 0x1F)) {}

    uint32_t Composite(uint32_t mask, uint32_t v1, uint8_t f1, uint32_t v2, uint8_t f2) const
    {
        const uint32_t target2 = (f2 & 0x40) ? 0x0100 : (uint32_t)f2 << 8;
        if ((f1 & 0x40) && (bldcnt & target2)) return Blend5(v1, v2, f1 & 0x1F);
        const uint32_t t1 = (f1 & 0x40) ? 0x01 : f1;
        if ((bldcnt & t1) && (mask & 0x20))
        {
            if (effect == 1) { if (bldcnt & target2) return Blend4(v1, v2, eva, evb); }
            else if (effect == 2) return BrightUp(v1, evy, 0x8);
            else if (effect == 3) return BrightDown(v1, evy, 0x7);
        }
        return v1;
    }
};

inline uint32_t MasterBright(const FdEngineLayers& e, uint32_t c)
{
    const int mode = (e.masterBright >> 14) & 3, factor = std::min(16, e.masterBright & 0x1F);
    if (mode == 1) return BrightUp(c, factor, 0x0);
    if (mode == 2) return BrightDown(c, factor, 0xF);
    return c;
}

// One screen from an engine's layers, as melonDS's software renderer makes it (GPU2D_Soft.cpp): the two front layers
// of each pixel, by priority, inside the windows; their colour effect (ColorComposite); the master brightness. The
// pixel's flag is melonDS's (merged.h, LayerClass): BG n 1 << n, sprites 0x10, the backdrop 0x20, 3D 0x40 | alpha.
// mainEngine: engine A, whose BG0 can be the 3D. w3d: the 3D under this screen (6-bit colour, its 8-bit alpha in the
// top byte), null for none. hide: layers left out (bit n BG n, 0x10 sprites: main.cpp's rc_hide_layers). objPrioOut:
// the front sprite's priority at each pixel, 4 for none, windows aside (melonDS's ObjPrio, for battlewide.h).
// preBright: if set, each pixel before the master brightness, 6-bit (display capture's source A).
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
    const uint32_t backdrop = Bgr555(e.backdrop);
    // What each pixel reads of e, in locals: the stores to flags and objPrioOut, byte arrays, may alias e, so the
    // compiler would otherwise read these again for every pixel. The window mask is made a line at a time, and only
    // while a window is on (WindowMask gives 0x3F otherwise).
    const uint8_t* obj[4];
    for (int j = 0; j < 4; j++) obj[j] = (dispcnt & 0x1000) ? e.obj[j] : nullptr;
    const bool windows = (dispcnt & 0x6000) || ((dispcnt & 0x8000) && e.objWin);
    const int brightMode = (e.masterBright >> 14) & 3;
    const uint32_t brightFactor = std::min(16, e.masterBright & 0x1F);
    // The colour effect reads only the front layer, except when that is the 3D and the layer behind it is one
    // the blend reaches (Composite's first test, Blend5). Only the front two can show either way, so the loop
    // below stops as soon as it has what it needs. The layers to try, front to back, for each sprite priority
    // (none, or 0-3): the four BGs in `order` with the sprite where its priority puts it, in front of every
    // layer of the same or a larger priority number.
    const bool backToo = fx.effect != 0 || (bg3d && (e.bldcnt & 0x3F00));
    // The layers that can be put at all: off or hidden ones are left out of the sequence below (with the 3D standing
    // in for BG0 where it is the one shown).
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
    // Two row loops: with a window, the mask a pixel at a time, and without, where every layer passes. Without, the
    // test is out of the pixel loop and the mask the colour effect gets is 0x3F, so it never drops a layer either.
    // Inside each, the layers behind the front one are only looked for when the effect can read them.
    // (kFused: no effect, no master brightness, no pre-brightness picture: a 2D layer's pixel is converted straight to
    // the shown 8-bit XRGB, one table a channel, and the backdrop is a constant; the 3D stays 6-bit and converts as
    // before. FULLDEX_SPEED_COMPOSE_X8.)
    const uint32_t backdropX = ToXrgb(backdrop);
    auto rows = [&]<bool kWin, bool kTwo, int kBright, bool kFused>()
    {
        constexpr int need = kTwo ? 2 : 1;
        uint8_t lineMask[256];
        for (int y = 0; y < 192; y++)
        {
            const int row = e.topScreen ? 383 - y : 191 - y;
            if constexpr (kWin)
                for (int x = 0; x < 256; x++) lineMask[x] = (uint8_t)WindowMask(e, x, y, ((size_t)row * 256 + x) * 4);
            const size_t rowo = (size_t)row * 1024;
            const uint32_t* wrow = w3d ? w3d + (size_t)y * 256 : nullptr; // read only while bg3d (w3d set)
            const size_t outo = (size_t)y * 256;
            for (int x = 0; x < 256; x++)
            {
                const size_t o = rowo + (size_t)x * 4;
                const uint32_t mask = kWin ? lineMask[x] : 0x3F;
                // The sprite in front (one a pixel, as the DS's sprite line has), at its priority.
                int front = 4;
                for (int j = 0; j < 4; j++)
                    if (obj[j] && obj[j][o + 3] > 25) { front = j; break; }
                objPrioOut[outo + x] = (uint8_t)front;
                const bool sprite = front < 4 && objOn && (!kWin || (mask & 0x10));
                uint32_t v1 = kFused ? backdropX : backdrop, v2 = v1;
                uint8_t f1 = 0x20, f2 = 0x20;
                int got = 0;
                for (const int8_t* s = seq[sprite ? front + 1 : 0]; got < need; s++)
                {
                    const int b = *s;
                    if (b == -2) break;
                    if (b < 0)
                    {
                        if (!got) { v1 = kFused ? X8(obj[front] + o) : C6(obj[front] + o); f1 = 0x10; }
                        else { v2 = kFused ? X8(obj[front] + o) : C6(obj[front] + o); f2 = 0x10; }
                        got++;
                    }
                    else if (!kWin || (mask & (1u << b)))
                    {
                        if (b == 0 && bg3d)
                        {
                            const uint32_t w = wrow[x], a8 = w >> 24;
                            if (a8 > 25)
                            {
                                const uint32_t c3 = kFused ? ToXrgb(w & 0xFFFFFF) : w & 0xFFFFFF;
                                if (!got) { v1 = c3; f1 = (uint8_t)(0x40 | ((a8 * 31 + 127) / 255)); }
                                else { v2 = c3; f2 = (uint8_t)(0x40 | ((a8 * 31 + 127) / 255)); }
                                got++;
                            }
                        }
                        else if (bg[b][o + 3] > 25)
                        {
                            if (!got) { v1 = kFused ? X8(bg[b] + o) : C6(bg[b] + o); f1 = (uint8_t)(1 << b); }
                            else { v2 = kFused ? X8(bg[b] + o) : C6(bg[b] + o); f2 = (uint8_t)(1 << b); }
                            got++;
                        }
                    }
                }
                const uint32_t c = backToo ? fx.Composite(mask, v1, f1, v2, f2) : v1;
                if (preBright) preBright[outo + x] = c;
                // (MasterBright)
                const uint32_t shown = kBright == 1 ? BrightUp(c, brightFactor, 0x0)
                                     : kBright == 2 ? BrightDown(c, brightFactor, 0xF) : c;
                out[outo + x] = kFused ? shown : ToXrgb(shown);
                flags[outo + x] = f1;
            }
        }
    };
    // The master brightness is the same for every pixel: three pixel loops rather than one that tests it each time.
    if (brightMode == 1)
    {
        if (windows) { if (backToo) rows.template operator()<true, true, 1, false>(); else rows.template operator()<true, false, 1, false>(); }
        else { if (backToo) rows.template operator()<false, true, 1, false>(); else rows.template operator()<false, false, 1, false>(); }
    }
    else if (brightMode == 2)
    {
        if (windows) { if (backToo) rows.template operator()<true, true, 2, false>(); else rows.template operator()<true, false, 2, false>(); }
        else { if (backToo) rows.template operator()<false, true, 2, false>(); else rows.template operator()<false, false, 2, false>(); }
    }
    else
    {
        if (windows) { if (backToo) rows.template operator()<true, true, 0, false>(); else rows.template operator()<true, false, 0, false>(); }
        else if (!backToo && !preBright) rows.template operator()<false, false, 0, true>(); // FULLDEX_SPEED_COMPOSE_X8
        else { if (backToo) rows.template operator()<false, true, 0, false>(); else rows.template operator()<false, false, 0, false>(); }
    }
}

// Engine A's picture beside the screen, before the master brightness, 6-bit, where only the 3D and pictures captured
// wide (WideBank) go on: on row y, with the window of the screen's column edgeX beside it. w: the 3D there (6-bit
// colour, 8-bit alpha in the top byte; 0 for none). bgPix: each BG's pixel there (BGR555, bit 15 set where drawn), 0
// for a BG that does not go on.
uint32_t SideColour(const FdEngineLayers& e, uint32_t w, const uint16_t bgPix[4], int edgeX, int y)
{
    const uint32_t dispcnt = e.dispcnt;
    const bool bg3d = (dispcnt & 0x8) && (dispcnt & 0x100);
    int prio[4], order[4];
    BgOrder(e, prio, order);
    const int row = e.topScreen ? 383 - y : 191 - y;
    const uint32_t mask = WindowMask(e, edgeX, y, ((size_t)row * 256 + edgeX) * 4);
    uint32_t v1 = Bgr555(e.backdrop), v2 = v1;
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
    return Effects(e).Composite(mask, v1, f1, v2, f2);
}

// ---- display capture and VRAM display (melonDS's GPU2D_Soft.cpp, DoCapture and DrawScanline's display modes) ----

// A bank of A-D mapped to LCDC, where capture writes and the VRAM display reads.
inline bool InLcdc(const FdEngineLayers& a, int bank) { return (a.vramcnt[bank] & 0x87) == 0x80; }

// Engine A's display mode 2: the screen is VRAM bank (DISPCNT bits 18-19), 256x192 BGR555, with the master
// brightness; black when that bank is not LCDC. The pixels' flags stay the graphics' (melonDS draws those anyway).
void VramDisplay(const FdEngineLayers& a, uint32_t* out)
{
    const int bank = (a.dispcnt >> 18) & 3;
    if (!a.lcdcVram || !InLcdc(a, bank))
    {
        std::fill(out, out + 256 * 192, 0u);
        return;
    }
    const uint16_t* vram = (const uint16_t*)(a.lcdcVram + bank * 0x20000);
    for (int i = 0; i < 256 * 192; i++) out[i] = ToXrgb(MasterBright(a, Bgr555(vram[i])));
}

// One pixel of a capture (DISPCAPCNT cap): source A, src (the picture before the master brightness, 6-bit, or with
// from3D the 3D, its 8-bit alpha in the top byte); source B, vb (BGR555); or the two blended.
inline uint16_t CapturePixel(uint32_t cap, uint32_t src, uint16_t vb)
{
    const int mode = (cap >> 29) & 3;
    if (mode == 1) return vb;
    uint32_t v, aA;
    if (cap & (1u << 24))
    {
        v = src & 0xFFFFFF;
        aA = (src >> 24) > 25;
    }
    else
    {
        v = src;
        aA = 1;
    }
    const uint32_t rA = (v >> 1) & 0x1F, gA = (v >> 9) & 0x1F, bA = (v >> 17) & 0x1F;
    if (mode == 0) return (uint16_t)(rA | gA << 5 | bA << 10 | aA << 15);
    const uint32_t eva = std::min<uint32_t>(16, cap & 0x1F), evb = std::min<uint32_t>(16, (cap >> 8) & 0x1F);
    const uint32_t rB = vb & 0x1F, gB = (vb >> 5) & 0x1F, bB = (vb >> 10) & 0x1F, aB = vb >> 15;
    const uint32_t rD = std::min<uint32_t>(0x1F, (rA * aA * eva + rB * aB * evb + 8) >> 4);
    const uint32_t gD = std::min<uint32_t>(0x1F, (gA * aA * eva + gB * aB * evb + 8) >> 4);
    const uint32_t bD = std::min<uint32_t>(0x1F, (bA * aA * eva + bB * aB * evb + 8) >> 4);
    const uint32_t aD = (eva ? aA : 0) | (evb ? aB : 0);
    return (uint16_t)(rD | gD << 5 | bD << 10 | aD << 15);
}

// Where a capture's source B starts in its bank (DISPCAPCNT cap): the capture's own offset unless the screen shows
// that bank, which it then reads from its start.
inline uint32_t CaptureSrcBOffset(const FdEngineLayers& a, uint32_t cap)
{
    return ((a.dispcnt >> 16) & 3) != 2 ? ((cap >> 26) & 3) << 14 : 0;
}

// Source B's bank (null for none: the main-memory FIFO is not had, it reads zero).
inline const uint16_t* CaptureSrcB(const FdEngineLayers& a, uint32_t cap)
{
    const int srcBank = (a.dispcnt >> 18) & 3;
    return !(cap & (1u << 25)) && InLcdc(a, srcBank) ? (const uint16_t*)(a.lcdcVram + srcBank * 0x20000) : nullptr;
}

// One frame's capture by DISPCAPCNT (cap, its enable bit set) into its bank: source A the engine's picture before the
// master brightness (pre, 6-bit) or its 3D (w3d, null for none); source B a VRAM bank; or the two blended. Returns
// the bank written, -1 for none.
int Capture(const FdEngineLayers& a, uint32_t cap, const uint32_t* pre, const uint32_t* w3d)
{
    static const int kSize[4][2] = { { 128, 128 }, { 256, 64 }, { 256, 128 }, { 256, 192 } };
    const int width = kSize[(cap >> 20) & 3][0], height = kSize[(cap >> 20) & 3][1];
    const int dest = (cap >> 16) & 3;
    if (!InLcdc(a, dest)) return -1;
    uint16_t* dst = (uint16_t*)(a.lcdcVram + dest * 0x20000);
    const uint16_t* srcB = CaptureSrcB(a, cap);
    const uint32_t srcBOfs = CaptureSrcBOffset(a, cap);
    const uint32_t dstOfs = ((cap >> 18) & 3) << 14;
    const bool from3D = cap & (1u << 24);
    for (int y = 0; y < height; y++)
    {
        uint32_t d = (dstOfs + y * width) & 0xFFFF, b = (srcBOfs + y * 256) & 0xFFFF;
        for (int x = 0; x < width; x++, d = (d + 1) & 0xFFFF, b = (b + 1) & 0xFFFF)
            dst[d] = CapturePixel(cap, from3D ? (w3d ? w3d[y * 256 + x] : 0) : pre[y * 256 + x], srcB ? srcB[b] : 0);
    }
    return dest;
}

// ---- the 3D world: libsim's 3D framebuffer, the main engine's half, as a texture and a 1x copy read back ----

enum : unsigned { GL_NEAREST_ = 0x2600, GL_COLOR_BUFFER_BIT_ = 0x4000, GL_SCISSOR_TEST_ = 0x0C11, GL_PACK_ALIGNMENT_ = 0x0D05 };
typedef void (*BlitFn)(int, int, int, int, int, int, int, int, unsigned, unsigned);

struct World
{
    unsigned tex = 0, fbo = 0, smallTex = 0, smallFbo = 0;
    int w = 0, h = 0, sw = 0;
    std::vector<uint8_t> rgba;   // the 1x copy, bottom row first (as read)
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

    // The main engine's 3D, g3W x g3H/2 at the 3D's resolution; false if it cannot be had.
    bool Grab(unsigned g3Fbo, int g3W, int g3H, int dispSel, int scale)
    {
        auto& g = fdxgl::gl();
        if (!blit) blit = (BlitFn)fdx_gl_proc("glBlitFramebuffer");
        if (!blit || g3W <= 0 || g3H <= 0 || scale <= 0) return false;
        const int half = g3H / 2, small = g3W / scale;
        if (g3W != w || half != h || small != sw)
        {
            w = g3W;
            h = half;
            sw = small;
            Make(tex, fbo, w, h);
            Make(smallTex, smallFbo, sw, 192);
            rgba.assign((size_t)sw * 192 * 4, 0);
            Log("world %dx%d (1x %dx192)", w, h, sw);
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
    FuncWatch funcWatch;
    Gen4Focus focus;
    PtFuncs pt;
    int battleButtons = 1;
    uint32_t frame = 0;
    uint32_t lastDump = 0;
    std::string gameCode;
    std::unique_ptr<Gen4ScenePicker> picker;
    // FULLDEX_RPV_VIEW: Platinum (g_fdWatchGame): main.cpp's pickSceneBw2 with PtFuncs (scene_gen5.h), as upstream's
    // eidos view uses it, and then SceneAppHold and SceneSettle (scene_settle.h); its battle panels are the SoulSilver
    // picker's gen4BattleInput, which knows Platinum's (pt.on). Off for SoulSilver and HeartGold.
    bool plat = false;
    Gen5Funcs bw2;
    Bw1Layouts bw1;
    std::unique_ptr<Gen5ScenePicker> picker5;
    bool cgearHidden = false, touchLargeNow = false, ptDexBtns = false;
    int contestDressFunc = -1, musicalDressFunc = -1;
    Scene scene;
    FdEngineLayers eng[2] = {};
    bool engSet[2] = {};
    std::vector<uint32_t> px[2], wide, w3d, pre;
    int lastCapState = 1 << 4;
    // Captured pictures widened to the view. A capture takes in only the DS's 256 columns, but the view showed the
    // picture wider, so with each whole-screen capture the view also keeps what it showed beside them (the 3D, and
    // pictures captured wide). Where the top screen then shows that bank, as display mode 2 shows it or as a
    // direct-colour BG2 or BG3 does unmoved, those sides are drawn beside it, not black bars. center: the bank as the
    // capture left it, to tell whether the game has since written it another way.
    struct WideBank
    {
        bool valid = false;
        std::vector<uint16_t> side, center; // side: 192 rows of sideExtend columns left, then sideExtend right
    };
    WideBank wideBank[4];
    int sideExtend = 0;                               // the view's columns each side of the screen's 256, 0: none
    std::vector<uint32_t> w3dSide, preSide, capSides; // beside the screen, as WideBank::side: the 3D; the picture
                                                      // before the master brightness (6-bit); what is shown there
    std::vector<uint32_t> capWide;
    WideImage capImage;
    bool lastCapWide = false;
    std::vector<uint8_t> fl[2], op[2];
    World world;
    // Battles drawn out to the view's edges (main.cpp's takeWideImageNow): the top screen's engine as it drew this frame.
    BattleWide battleWide;
    WideImage battleImage;
    uint16_t lineScroll[192][4][2] = {};
    uint16_t lineBlend[192][3] = {};
    uint8_t pal[0x400] = {};
    SDL_Renderer renderer;
    GpuCompositor* compositor = nullptr;
    SDL_Texture* worldTexture = nullptr;
    int outW = 0, outH = 0;
    uint32_t pictureFrame = 0;
    std::string dumpDir, lastName;
    bool lastBattle = false;
    // The last frame drawn, for Repeat: the world it showed (wi in Frame), whether it had a world, and whether a
    // captured picture could be shown wide (capWideNow).
    WideImage worldImage;
    bool haveLast = false, lastHaveWorld = false, lastCapWideNow = false;
    double tGrab = 0, tCompose = 0, tDraw = 0, tRepeat = 0, tStart = 0;
    int timed = 0, repeats = 0;
    // The timing window in vblanks: the file fdview-interval in the game's folder, once at the view's start.
    int window = 600;
    // The game thread's own CPU time (FULLDEX_SPEED_CPU_TIMING): what a vblank costs on the CPU, as against the
    // time it waits for the display. Less CPU time lets the big cores hold 60 at a lower clock.
    double cpuLast = 0, cpuSum = 0;
    bool cpuValid = false;

    static double Now()
    {
        timespec ts;
        clock_gettime(CLOCK_MONOTONIC, &ts);
        return ts.tv_sec + ts.tv_nsec * 1e-9;
    }

    static double NowCpu()
    {
        timespec ts;
        clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts);
        return ts.tv_sec + ts.tv_nsec * 1e-9;
    }

    void Init()
    {
        ColourTables();
        std::vector<std::string> names;
        for (unsigned i = 0; i < g_fdWatchCount && g_fdWatchNames[i]; i++) names.push_back(g_fdWatchNames[i]);
        funcWatch.LoadNames(names);
        // (Gen4Focus keeps pointers into the list: made whole before the picker.)
        Gen4Apps().clear();
        if (g_fdWatchApps)
            for (int i = 0; g_fdWatchApps[i] && g_fdWatchApps[i + 1]; i += 2)
                Gen4Apps().push_back(Gen4App { g_fdWatchApps[i], g_fdWatchApps[i + 1] });
        if (const char* rom = getenv("FULLDEX_ROM"))
            if (FILE* f = fopen(rom, "rb"))
            {
                char code[5] = {};
                if (fseek(f, 0x0C, SEEK_SET) == 0 && fread(code, 1, 4, f) == 4) gameCode = code;
                fclose(f);
            }
        if (gameCode.empty()) gameCode = "IPGE";
        picker.reset(new Gen4ScenePicker(funcWatch, focus, frame, gameCode, pt, battleButtons));
        picker->merged = true;
        if (&g_fdWatchGame != nullptr && !strcmp(g_fdWatchGame, "platinum")) // FULLDEX_RPV_VIEW
        {
            std::vector<std::string> ptNames;
            pt.Init(getenv("FULLDEX_ROM") ? getenv("FULLDEX_ROM") : "", funcWatch, ptNames);
            if (!pt.on)
            {
                // (A ROM whose header code is not Platinum's, such as a hack that changed it: the watch is Platinum's.)
                const std::string code = gameCode;
                gameCode = "CPUE";
                Log("Platinum's watch with game code %s: taken as CPUE", code.c_str());
            }
            plat = true;
            contestDressFunc = funcWatch.Find("VisualCompetition_Main");
            picker5.reset(new Gen5ScenePicker { funcWatch, pt, bw2, bw1, battleButtons, focus.manualFlip, focus.wantBottom,
                cgearHidden, touchLargeNow, frame, picker->battleStripUntil, gameCode, ptDexBtns, contestDressFunc,
                musicalDressFunc, []() { return false; }, []() { return false; },
                [this](float w, const ScreenImage* sc) { return picker->gen4BattleInput(w, sc); } });
            Log("Platinum's layouts: field %d, menu %d, battle %d%s", pt.field, pt.startMenu, pt.battle, pt.on ? "" : " (off)");
        }
        // Pictures for checking the view, every 120 frames, where a folder fdview is: in the game's folder, or the
        // ROM's.
        struct stat st;
        std::string rom = getenv("FULLDEX_ROM") ? getenv("FULLDEX_ROM") : "";
        for (std::string d : { std::string("fdview"), rom.substr(0, rom.find_last_of('/') + 1) + "fdview" })
            if (dumpDir.empty() && stat(d.c_str(), &st) == 0 && S_ISDIR(st.st_mode)) dumpDir = d;
        char cwd[512] = {};
        if (!getcwd(cwd, sizeof cwd)) cwd[0] = 0;
        Log("FullDex's layouts for %s: %zu watched names, %zu applications (folder %s)%s%s", gameCode.c_str(),
            names.size(), Gen4Apps().size(), cwd, dumpDir.empty() ? "" : ", pictures in ", dumpDir.c_str());
        // The timing line's window, for a test: fdview-interval in the game's folder, vblanks a line; 600 without it.
        const char* intervalPath = "fdview-interval";
        if (FILE* f = fopen(intervalPath, "rb"))
        {
            int n = 0;
            const bool read = fscanf(f, "%d", &n) == 1;
            fclose(f);
            if (read)
            {
                window = std::clamp(n, 60, 6000);
                Log("timing window %d vblanks (fdview-interval)", window);
            }
        }
    }

    // Whether bank n's wide copy is the bank as it is now (now: its 256x192 pixels).
    bool BankCurrent(int n, const uint16_t* now) const
    {
        const WideBank& w = wideBank[n];
        return w.valid && sideExtend && !memcmp(w.center.data(), now, 256 * 192 * 2);
    }

    // The bank whose wide copy engine A's BG b (2 or 3, a direct-colour bitmap) shows as captured, unmoved: nearly
    // every pixel it draws is that capture's at the same place. -1 for none.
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

    // After a capture into dest: its wide copy, from the sides as the view showed them (preSide, w3dSide) and source
    // B's sides (srcWide: its wide copy, or null for none; srcEdge: its 2 x 192 edge pixels then, left and right,
    // which go on beside it where it has no wide copy; null for no source B). Only whole-screen captures are kept.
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

    void WritePpm(const char* path, const uint32_t* px, int w, int h)
    {
        if (FILE* f = fopen(path, "wb"))
        {
            fprintf(f, "P6\n%d %d\n255\n", w, h);
            for (int i = 0; i < w * h; i++)
            {
                const unsigned char c[3] = { (unsigned char)(px[i] >> 16), (unsigned char)(px[i] >> 8), (unsigned char)px[i] };
                fwrite(c, 1, 3, f);
            }
            fclose(f);
        }
    }

    // The functions entered in the game's frame just run (main.cpp: NextFrame before the frame, the layout after).
    void WatchFrame()
    {
        funcWatch.NextFrame();
        const unsigned now = g_fdWatchFrame;
        for (unsigned i = 0; i < g_fdWatchCount; i++)
            if (g_fdWatchLast[i] == now) funcWatch.Entered((int)i);
        g_fdWatchFrame = now + 1;
        frame++;
    }

    // The scene for these screens: the picker, the edge windows, a picture covering the world shown at 4:3.
    // The game's own cursor on the battle buttons (four red corners, sprites). The panel draws its own outline
    // from battleSel, and it reads each button's colours from the touch screen, so the corners are read for the
    // chosen button and then taken out of the picture: each of their pixels gets the colour and the layer beside it in
    // its row.
    // (main.cpp keeps the keys from the game, so the corners never show there.)
    int lastBattleSel = -2;
    void BattleCursor()
    {
        const bool cmd = !strcmp(scene.name, "battle-cmd"), moves = !strcmp(scene.name, "battle-moves");
        if (!cmd && !moves) return;
        if (px[1].size() < 256 * 192 || fl[1].size() < 256 * 192) return;
        uint32_t* p = px[1].data();
        uint8_t* f = fl[1].data();
        auto corner = [&](int i) {
            const uint32_t c = p[i];
            return LayerClass(f[i]) == LAYER_OBJ && ((c >> 16) & 0xFF) >= 200 && ((c >> 8) & 0xFF) <= 40 && (c & 0xFF) <= 40;
        };
        int x0 = 256, y0 = 192, x1 = -1, y1 = -1, n = 0;
        for (int y = 24; y < 192; y++)
            for (int x = 0; x < 256; x++)
                if (corner(y * 256 + x))
                {
                    n++;
                    if (x < x0) x0 = x;
                    if (x > x1) x1 = x;
                    if (y < y0) y0 = y;
                    if (y > y1) y1 = y;
                }
        if (n < 96 || n > 400 || x1 - x0 < 60 || y1 - y0 < 30)
        {
            picker->battleSel = -1;
            return;
        }
        const int cx = (x0 + x1) / 2, cy = (y0 + y1) / 2;
        int sel;
        if (cmd) sel = cy < 140 ? 0 : cx < 85 ? 1 : cx < 171 ? 3 : 2;
        else sel = cy >= 150 ? -1 : (cx < 128 ? 0 : 1) + (cy < 84 ? 0 : 2);
        if (sel != lastBattleSel)
        {
            lastBattleSel = sel;
            Log("frame %u: battle cursor %d (%d pixels, %d,%d to %d,%d)", frame, sel, n, x0, y0, x1, y1);
        }
        picker->battleSel = sel;
        if (sel < 0) return; // (Cancel has no outline of the panel's own: the game's corners stay.)
        // Each corner is red arms on a white backing two pixels wider (12 by 6 and 6 by 11 pixels with it). Labels
        // are sprites too and some are near white, so only the four corners' own areas are cleaned.
        const int X0 = x0 - 2, X1 = x1 + 2, Y0 = y0 - 2, Y1 = y1 + 2;
        std::vector<uint8_t> mask(256 * 192, 0);
        auto inCorner = [&](int x, int y) { return (x < X0 + 14 || x > X1 - 14) && (y < Y0 + 13 || y > Y1 - 13); };
        for (int y = std::max(Y0, 0); y <= std::min(Y1, 191); y++)
            for (int x = std::max(X0, 0); x <= std::min(X1, 255); x++)
            {
                const int i = y * 256 + x;
                if (!inCorner(x, y) || LayerClass(f[i]) != LAYER_OBJ) continue;
                const uint32_t c = p[i];
                const int r = (c >> 16) & 0xFF, g = (c >> 8) & 0xFF, b = c & 0xFF;
                mask[i] = (r >= 200 && g <= 40 && b <= 40) || (r >= 246 && g >= 246 && b >= 246);
            }
        // The upright arms take what is above or below them (a button is the same down its edge), then the level
        // arms what is beside them (and the same along its top and bottom).
        for (int pass = 0; pass < 2; pass++)
            for (int y = std::max(Y0, 0); y <= std::min(Y1, 191); y++)
            {
                const bool level = y < Y0 + 6 || y > Y1 - 6;
                if (level != (pass == 1)) continue;
                for (int x = std::max(X0, 0); x <= std::min(X1, 255); x++)
                {
                    if (!mask[y * 256 + x]) continue;
                    int sx = x, sy = y;
                    if (level)
                        for (const int step = x < cx ? 1 : -1; sx >= 0 && sx < 256 && mask[y * 256 + sx];) sx += step;
                    else
                        for (const int step = y < cy ? 1 : -1; sy >= 0 && sy < 192 && mask[sy * 256 + x];) sy += step;
                    if (sx < 0 || sx > 255 || sy < 0 || sy > 191) continue;
                    p[y * 256 + x] = p[sy * 256 + sx];
                    f[y * 256 + x] = f[sy * 256 + sx]; // (not a sprite any more: a layout takes sprites for labels)
                }
            }
    }

    void PickScene(const MergedView& view, ScreenImage* screens)
    {
        const FdEngineLayers& a = eng[0];
        BattleCursor();
        picker->topOnEngineA = eng[0].topScreen != 0;
        picker->engineA.MasterBrightness = eng[0].masterBright;
        picker->engineB.MasterBrightness = eng[1].masterBright;
        if (plat && picker5) // FULLDEX_RPV_VIEW: Platinum, as main.cpp after pickSceneBw2 (eidos's view)
        {
            picker5->topOnEngineA = eng[0].topScreen != 0;
            Scene picked = picker5->Pick(view.width, screens);
            SceneAppHold(picked, frame, false, false, true, funcWatch.Ran(pt.field, 2));
            SceneSettle(scene, picked, false, false, ScreenBlank(screens[0].pixels) && ScreenBlank(screens[1].pixels), true);
        }
        else
        {
        picker->Before(screens[0].pixels, screens[1].pixels);
        Scene picked = picker->Pick(false, view.width, screens);
        picker->After(scene, picked, screens);
        }
        MergedPrepareEdgeWindows(scene, screens);
        // A picture in 2D covering the world is shown at 4:3 (main.cpp, pictureFrame).
        const uint32_t mode = a.dispcnt & 7;
        const bool bg2Bitmap = (a.dispcnt & (1 << 10)) && ((mode == 5 && (a.bgcnt[2] & 0x80)) || mode == 6);
        const bool bg3Bitmap = (a.dispcnt & (1 << 11)) && mode >= 3 && mode <= 5 && (a.bgcnt[3] & 0x80);
        const bool under3D = eng[0].topScreen && (a.dispcnt & (1 << 3)) && (a.dispcnt & (1 << 8)) &&
            (((a.bldcnt & (1 << 10)) && bg2Bitmap) || ((a.bldcnt & (1 << 11)) && bg3Bitmap));
        const bool fading = pictureFrame && frame - pictureFrame < 10;
        if (scene.wide && MergedEdgesArePicture(scene, screens, under3D, fading, fading)) pictureFrame = frame ? frame : 1;
        scene.narrow = scene.wide && pictureFrame && frame - pictureFrame < 10;
        if (lastName != scene.name)
        {
            lastName = scene.name;
            Log("frame %u: %s%s", frame, scene.name, scene.wide ? " (wide)" : "");
        }
    }

    // The window drawn by the graphics chip from the scene, the screens, and the picture over them (drawn: the world
    // from its own texture, a battle drawn to the edges, a captured picture; null for none).
    void DrawView(int winW, int winH, const ScreenImage* screens, const WideImage* drawn, bool reuse = false)
    {
        renderer.outW = winW;
        renderer.outH = winH;
        renderer.windowFbo = 0;
        renderer.target = nullptr;
        if (!compositor)
        {
            compositor = new GpuCompositor(&renderer);
            // (A vblank in which the game drew nothing new, Repeat, copies the picture composed last.)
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
        compositor->Draw(scene, screens, winW, winH, false, drawn, reuse);
    }

    // Where the view's time goes, every 600 vblanks: milliseconds a frame drawn whole, and a frame repeated (Repeat);
    // the frames a second, both kinds.
    void Timing(double grab, double compose, double draw, double end, bool repeated)
    {
        // The game thread's CPU time a vblank: the thread's CPU clock at each vblank's end, the intervals summed
        // over the window (FULLDEX_SPEED_CPU_TIMING).
        const double cpu = NowCpu();
        if (cpuValid) cpuSum += cpu - cpuLast;
        cpuLast = cpu;
        cpuValid = true;
        if (repeated)
        {
            tRepeat += draw;
            repeats++;
        }
        else
        {
            tGrab += grab;
            tCompose += compose;
            tDraw += draw;
        }
        if (++timed < window) return;
        const int whole = timed - repeats;
        // The schedule's sleep: time the vblanks had to spare, which the rate cannot show at 60 frames a second. It
        // counts low: the swap's wait for the display's refresh takes up spare time first (0.06 ms on the Air X at 60).
        Log("view: grab %.2f ms, layers and layout %.2f ms, draw %.2f ms; %d of %d the last picture again, %.2f ms; "
            "spare %.2f ms a vblank; %.1f frames a second; cpu %.2f ms a vblank", whole ? tGrab / whole * 1e3 : 0.0,
            whole ? tCompose / whole * 1e3 : 0.0, whole ? tDraw / whole * 1e3 : 0.0, repeats, timed,
            repeats ? tRepeat / repeats * 1e3 : 0.0, FD_TakeSleptNs() / 1e6 / timed, tStart ? timed / (end - tStart) : 0.0,
            cpuSum / timed * 1e3);
        tGrab = tCompose = tDraw = tRepeat = 0;
        timed = repeats = 0;
        tStart = end;
        cpuSum = 0;
    }

    // A vblank in which the game drew nothing new (FD_ViewRepeat): the last picture again. The function watch and the
    // scene picker run as on every vblank, on the screens composed last; the world, the layers, captures and the
    // battle's edges are not made again. False: no picture to repeat.
    bool Repeat(int winW, int winH)
    {
        if (!haveLast || !compositor || winW != outW || winH != outH) return false;
        const double t0 = Now();
        const MergedView view = MergedMakeView(winW, winH);
        WatchFrame();
        FdxGlState saved;
        saved.Save();
        ScreenImage screens[2];
        for (int s = 0; s < 2; s++)
        {
            screens[s].pixels = px[s].data();
            screens[s].flags = fl[s].data();
        }
        PickScene(view, screens);
        // What the last frame drew over the screens, as Frame chooses it.
        const WideImage* drawn = lastHaveWorld ? &worldImage : nullptr;
        if (scene.edgeFill && view.width >= 300 && lastBattle)
        {
            scene.wide = true;
            drawn = &battleImage;
        }
        else if (lastCapWideNow && scene.wide && !scene.items.empty() && scene.items[0].screen == 0)
        {
            drawn = &capImage;
            scene.narrow = false;
        }
        DrawView(winW, winH, screens, drawn, true);
        saved.Load();
        const double t1 = Now();
        Timing(0, 0, t1 - t0, t1, true);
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
        if (!paused) WatchFrame();
        const double t0 = Now();
        FdxGlState saved;
        saved.Save();

        // The world, engine A's 3D (main.cpp: shown while engine A's BG0 is its 3D, or while the screen is wholly
        // faded, the picture kept).
        const FdEngineLayers& a = eng[0];
        const bool show3D = ((a.dispcnt >> 16) & 3) == 1 && (a.dispcnt & 0x100) && (a.dispcnt & 0x8);
        const int bright = (a.masterBright >> 14) & 3;
        const bool fullFade = (bright == 1 || bright == 2) && (a.masterBright & 0x1F) >= 16;
        const int scale = g3H / 384 > 0 ? g3H / 384 : 1;
        // Display capture this frame (DISPCAPCNT's enable bit, which the game sets each frame it wants one): its source
        // A the 3D, or the picture with the 3D in it, needs the 3D read back even where the screen shows a VRAM bank.
        const uint32_t cap = a.dispcapcnt && a.lcdcVram ? *a.dispcapcnt : 0;
        const bool capture = cap & 0x80000000u;
        const bool capture3D = capture && ((cap >> 29) & 3) != 1 && (a.dispcnt & 0x8) &&
                               ((cap & (1u << 24)) || (a.dispcnt & 0x100));
        worldImage = WideImage();
        WideImage& wi = worldImage;
        const bool grabbed = (show3D || fullFade || capture3D) && world.Grab(g3Fbo, g3W, g3H, dispSel, scale);
        const bool haveWorld = (show3D || fullFade) && grabbed;
        const double t1 = Now();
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
                if ((a.bldcnt & 1) && effect >= 2)
                {
                    mode = effect == 2 ? 1 : 2;
                    f = std::min(16, a.bldy & 0x1F);
                }
                else
                    mode = 0;
            }
            wi.fadeMode = mode;
            wi.fade = f;
        }
        if (grabbed)
        {
            // The 3D under the screen's pixels: the world's columns where the view puts them (merged.h, MergedWideX).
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

        // Captured pictures widened (WideBank): beside the top screen, where engine A is there in a wide view.
        int extend = view.width >= 300 && a.topScreen ? (int)std::ceil((view.width - 256.0f) / 2.0f) : 0;
        if (extend > 384) extend = 0;
        if (extend != sideExtend)
        {
            sideExtend = extend;
            for (WideBank& w : wideBank) w.valid = false;
        }
        const int sw2 = 2 * extend;
        const int dispModeA = (a.dispcnt >> 16) & 3;
        int shownBank = -1, bgBank[4] = { -1, -1, -1, -1 };
        if (extend && a.lcdcVram)
        {
            const int n = (a.dispcnt >> 18) & 3;
            if (dispModeA == 2 && InLcdc(a, n) && BankCurrent(n, (const uint16_t*)(a.lcdcVram + n * 0x20000))) shownBank = n;
            if (dispModeA == 1)
                for (int b = 2; b < 4; b++) bgBank[b] = BgShowsBank(a, b);
        }
        const bool sideBgs = bgBank[2] >= 0 || bgBank[3] >= 0;
        const bool capWideNow = shownBank >= 0 || sideBgs;
        if (extend && (capWideNow || capture))
        {
            w3dSide.assign((size_t)192 * sw2, 0u);
            preSide.resize((size_t)192 * sw2);
            int cols[2 * 384];
            for (int k = 0; k < sw2 && grabbed; k++)
            {
                const int bx = k < extend ? k - extend : 256 + k - extend;
                cols[k] = std::clamp((int)MergedWideX(view.originX + (bx + 0.5f) * view.unit, ww, winW, winH), 0, ww - 1);
            }
            for (int y = 0; y < 192; y++)
            {
                const uint8_t* src = grabbed ? world.rgba.data() + (size_t)(191 - y) * ww * 4 : nullptr;
                for (int k = 0; k < sw2; k++)
                {
                    const size_t i = (size_t)y * sw2 + k;
                    if (src)
                    {
                        const uint8_t* p = src + cols[k] * 4;
                        w3dSide[i] = (uint32_t)p[3] << 24 | (uint32_t)g_w6[p[2]] << 16 | (uint32_t)g_w6[p[1]] << 8 | g_w6[p[0]];
                    }
                    uint16_t bgPix[4] = {};
                    for (int b = 2; b < 4; b++)
                        if (bgBank[b] >= 0) bgPix[b] = wideBank[bgBank[b]].side[i];
                    preSide[i] = SideColour(a, w3dSide[i], bgPix, k < extend ? 0 : 255, y);
                }
            }
            // What the view shows there: display mode 2's bank, or the picture.
            if (capWideNow)
            {
                capSides.resize((size_t)192 * sw2);
                for (size_t i = 0; i < capSides.size(); i++)
                    capSides[i] = 0xFF000000u |
                        ToXrgb(MasterBright(a, shownBank >= 0 ? Bgr555(wideBank[shownBank].side[i]) : preSide[i]));
            }
        }

        // The two screens. (The top one without its strip's layers while the X menu is open: picker->hideTop, as
        // main.cpp's rc_hide_layers, from the last frame.)
        ScreenImage screens[2];
        for (int e = 0; e < 2; e++)
        {
            const FdEngineLayers& l = eng[e];
            const int s = l.topScreen ? 0 : 1;
            px[s].resize(256 * 192);
            fl[s].resize(256 * 192);
            op[e].resize(256 * 192);
            if (e == 0 && capture) pre.resize(256 * 192);
            Compose(l, e == 0, e == 0 && grabbed ? w3d.data() : nullptr, s == 0 ? picker->hideTop : 0, px[s].data(),
                    fl[s].data(), op[e].data(), e == 0 && capture ? pre.data() : nullptr);
            if (e != 0) continue;
            // Engine A shows a VRAM bank (display mode 2) as it was before this frame's capture, which then writes,
            // as the DS's does a line at a time. The game sets the enable bit again for each frame it captures.
            const int dispMode = (l.dispcnt >> 16) & 3;
            if (dispMode == 2) VramDisplay(l, px[s].data());
            int captured = -1;
            if (capture)
            {
                // (Source B's wide copy, or its edge columns, as they were before the capture, which may write it.)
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
                captured = Capture(l, cap, pre.data(), grabbed ? w3d.data() : nullptr);
                if (captured >= 0)
                {
                    g_fdCapturedBanks[captured] = 1;
                    CaptureSides(cap, captured, srcWide ? wideBank[srcBank].side.data() : nullptr, srcB ? srcEdge : nullptr);
                }
                if (*l.dispcapcnt == cap) *l.dispcapcnt = cap & ~0x80000000u;
            }
            const int capState = dispMode << 4 | (captured + 1);
            if (capState != lastCapState && !paused)
            {
                if (dispMode == 2 || captured >= 0 || (lastCapState >> 4) == 2 || (lastCapState & 0xF))
                    Log("frame %u: display mode %d (bank %c), capture %s (DISPCAPCNT %08x)", frame, dispMode,
                        'A' + ((l.dispcnt >> 18) & 3), captured >= 0 ? "on" : "off", cap);
                lastCapState = capState;
            }
        }
        for (int s = 0; s < 2; s++)
        {
            screens[s].pixels = px[s].data();
            screens[s].flags = fl[s].data();
        }

        if (!paused) PickScene(view, screens);

        // A battle drawn out to the view's edges from its own layers, in place of the edges smeared (main.cpp,
        // takeWideImageNow). libsim draws a frame with one scroll and one blend for all its lines.
        const WideImage* drawn = haveWorld ? &wi : nullptr;
        bool battle = false;
        if (scene.edgeFill && view.width >= 300)
        {
            const int tu = eng[0].topScreen ? 0 : 1;
            const FdEngineLayers& t = eng[tu];
            for (int y = 0; y < 192; y++)
            {
                for (int b = 0; b < 4; b++)
                {
                    lineScroll[y][b][0] = t.hofs[b];
                    lineScroll[y][b][1] = t.vofs[b];
                }
                lineBlend[y][0] = t.bldcnt;
                lineBlend[y][1] = t.bldy & 0x1F;
                lineBlend[y][2] = t.masterBright;
            }
            if (t.bgPltt && t.objPltt)
            {
                memcpy(pal, t.bgPltt, 0x200);
                memcpy(pal + 0x200, t.objPltt, 0x200);
            }
            BattleWide::Engine be;
            // (The game's vblanks, not the pictures made: fast forward makes a picture for few of them, and the
            // opponent moved to its place a step a picture, slowly beside everything else.)
            be.frame = FD_VBlankCount();
            be.dispcnt = t.dispcnt;
            for (int b = 0; b < 4; b++) be.bgcnt[b] = t.bgcnt[b];
            be.winOut = (uint8_t)(t.winout & 0xFF);
            be.bgVram = t.bgVram;
            be.objVram = t.objVram;
            be.bgVramSize = t.bgVramSize;
            be.objVramSize = t.objVramSize;
            be.objPrio = op[tu].data();
            be.lineScroll = lineScroll;
            be.lineBlend = lineBlend;
            be.pal = t.bgPltt && t.objPltt ? pal : nullptr;
            be.oam = t.oam;
            const int extend = (int)std::ceil((view.width - 256.0f) / 2.0f);
            if (battleWide.GrabEngine(be, screens[0], extend, drawn, view.width, tu))
            {
                battleWide.Render(battleImage);
                scene.wide = true;
                drawn = &battleImage;
                battle = true;
            }
        }
        else if (strcmp(scene.name, "battle-submenu") && strcmp(scene.name, "summary") && strcmp(scene.name, "naming"))
            battleWide.Reset();
        // A captured picture on the top screen, with its sides (WideBank) beside it: the whole top screen, placed.
        const bool capWideShown = capWideNow && !battle && scene.wide && !scene.items.empty() && scene.items[0].screen == 0;
        if (capWideShown)
        {
            const int w = 256 + sw2;
            capWide.resize((size_t)w * 192);
            for (int y = 0; y < 192; y++)
            {
                uint32_t* row = capWide.data() + (size_t)y * w;
                const uint32_t* side = capSides.data() + (size_t)y * sw2;
                std::copy(side, side + extend, row);
                for (int x = 0; x < 256; x++) row[extend + x] = 0xFF000000u | px[0][y * 256 + x];
                std::copy(side + extend, side + sw2, row + extend + 256);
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
        if (capWideShown != lastCapWide && !paused)
        {
            lastCapWide = capWideShown;
            Log("frame %u: captured picture drawn wide %s (display mode %d, bank %c; BG2 bank %d, BG3 bank %d)", frame,
                capWideShown ? "on" : "off", dispModeA, 'A' + ((a.dispcnt >> 18) & 3), bgBank[2], bgBank[3]);
        }
        if (battle != lastBattle)
        {
            lastBattle = battle;
            Log("frame %u: battle drawn to the edges %s", frame, battle ? "on" : "off");
        }

        const double t2 = Now();
        // Drawn by the graphics chip, the world from its own texture.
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
        lastCapWideNow = capWideNow;
        const double t3 = Now();
        if (!paused) Timing(t1 - t0, t2 - t1, t3 - t2, t3, false);

        // (Not frame % 120 == 0: the view draws once a game frame, two vblanks, so the frames it draws on can all be
        // odd and none of them was ever a multiple of 120.)
        if (!dumpDir.empty() && !paused && frame / 120 != lastDump)
        {
            lastDump = frame / 120;
            char path[600];
            // (The touch screen's sprites, white: what a layout reads as LAYER_OBJ.)
            std::vector<uint32_t> obj(256 * 192);
            for (int i = 0; i < 256 * 192; i++) obj[i] = LayerClass(fl[1][i]) == LAYER_OBJ ? 0xFFFFFF : 0;
            snprintf(path, sizeof path, "%s/obj_%06u.ppm", dumpDir.c_str(), frame);
            WritePpm(path, obj.data(), 256, 192);
            std::vector<uint32_t> both(256 * 384);
            memcpy(both.data(), px[0].data(), 256 * 192 * 4);
            memcpy(both.data() + 256 * 192, px[1].data(), 256 * 192 * 4);
            snprintf(path, sizeof path, "%s/raw_%06u.ppm", dumpDir.c_str(), frame);
            WritePpm(path, both.data(), 256, 384);
            if (haveWorld)
            {
                snprintf(path, sizeof path, "%s/world_%06u.ppm", dumpDir.c_str(), frame);
                WritePpm(path, wide.data(), ww, 192);
            }
            snprintf(path, sizeof path, "%s/regs_%06u.txt", dumpDir.c_str(), frame);
            if (FILE* f = fopen(path, "w"))
            {
                fprintf(f, "scene %s%s, world %s (%dx%d, 3D fbo %u %dx%d, display %d)\n", scene.name,
                        scene.wide ? " wide" : "", haveWorld ? "on" : "off", ww, 192, g3Fbo, g3W, g3H, dispSel);
                for (int e = 0; e < 2; e++)
                {
                    const FdEngineLayers& l = eng[e];
                    fprintf(f, "engine %c: top %d dispcnt %08x bgcnt %04x %04x %04x %04x ofs %d,%d %d,%d %d,%d %d,%d\n"
                               "  bldcnt %04x bldalpha %04x bldy %04x bright %04x winin %04x winout %04x backdrop %04x\n",
                            'A' + e, l.topScreen, l.dispcnt, l.bgcnt[0], l.bgcnt[1], l.bgcnt[2], l.bgcnt[3], l.hofs[0],
                            l.vofs[0], l.hofs[1], l.vofs[1], l.hofs[2], l.vofs[2], l.hofs[3], l.vofs[3], l.bldcnt,
                            l.bldalpha, l.bldy, l.masterBright, l.winin, l.winout, l.backdrop);
                }
                fclose(f);
            }
            if (capWideShown)
            {
                snprintf(path, sizeof path, "%s/capwide_%06u.ppm", dumpDir.c_str(), frame);
                WritePpm(path, capWide.data(), capImage.w, capImage.h);
            }
            if (battle && battleImage.pixels)
            {
                snprintf(path, sizeof path, "%s/battle_%06u.ppm", dumpDir.c_str(), frame);
                WritePpm(path, battleImage.pixels, battleImage.w, battleImage.h);
            }
        }
    }

    bool Touch(int x, int y, int winW, int winH, int& tx, int& ty)
    {
        if (!outW || !outH || winW <= 0 || winH <= 0) return false;
        // (The input's window size may be in points, the view's in pixels.)
        const float px = (float)x * outW / winW, py = (float)y * outH / winH;
        const MergedView mv = MergedMakeView(outW, outH);
        const float bx = (px - mv.originX) / mv.unit, by = (py - mv.originY) / mv.unit;
        if (!MergedTouch(scene, bx, by, tx, ty)) return false;
        tx = std::clamp(tx, 0, 255);
        ty = std::clamp(ty, 0, 191);
        return true;
    }
};

View* g_view;

View* TheView()
{
    if (!g_view && WatchPresent())
    {
        g_view = new View();
        g_view->Init();
    }
    return g_view;
}

} // namespace

extern "C" int FD_ViewOn(void) { return WatchPresent() ? 1 : 0; }

extern "C" float FD_ViewWideScale(int winW, int winH)
{
    if (winW <= 0 || winH <= 0) return 1.0f;
    return std::clamp(MergedMakeView(winW, winH).width / 256.0f, 1.0f, 2.5f);
}

extern "C" void FD_ViewEngine(int isSub, const FdEngineLayers* e)
{
    View* v = TheView();
    if (!v || !e) return;
    v->eng[isSub ? 1 : 0] = *e;
    v->engSet[isSub ? 1 : 0] = true;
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
        // (No view: libsim's vertical layout, the touch screen in the lower half.)
        if (winW <= 0 || winH <= 0) return 0;
        float w = (float)winW, h = w * 384.0f / 256.0f;
        if (h > winH) { h = (float)winH; w = h * 256.0f / 384.0f; }
        const float x0 = (winW - w) / 2, y0 = (winH - h) / 2 + h / 2;
        tx = (int)((px - x0) * 256.0f / w);
        ty = (int)((py - y0) * 192.0f / (h / 2));
        if (tx < 0 || tx > 255 || ty < 0 || ty > 191) return 0;
    }
    *outDsX = tx;
    *outDsY = ty;
    return 1;
}

extern "C" void FD_Merged_NoteKey(int keyBit, int down) { (void)keyBit; (void)down; }

extern "C" void FD_ToggleBottomOverlay(void)
{
    if (View* v = TheView()) v->focus.manualFlip = !v->focus.manualFlip;
}
extern "C" int FD_BottomOverlayOn(void) { return g_view && g_view->focus.manualFlip ? 1 : 0; }
extern "C" int FD_GetOverlayRect(int* x, int* y, int* w, int* h, int* winW, int* winH)
{
    (void)x; (void)y; (void)w; (void)h; (void)winW; (void)winH;
    return 0;
}
