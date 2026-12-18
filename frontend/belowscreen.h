// More of a screen than the DS shows: its background layers drawn on below its last line,
// from their maps in video memory, as the 2D engine would draw them if the screen were
// taller. For screens where what the game has ready below the screen is worth showing on a
// taller view: Black 2's start menu, whose list goes on below the screen (the DS shows its
// eighth entry cut in half; the rest is reached by scrolling).
//
// Only what can be drawn without the screen's own picture: text (tiled) backgrounds, with
// the scroll, palettes and brightness of the screen's last line. Not sprites, rotating or
// bitmap backgrounds, windows or blending between layers; nor the 3D layer. A background
// that fills the screen's last line but whose map stops there (a pattern behind everything
// else, made only as tall as the screen) goes on mirrored about that line, rather than leaving
// the backdrop colour.
#pragma once
#include <cstdint>
#include <cstring>
#include <functional>
#include <vector>
#ifndef FULLDEX_NO_MELONDS // (the native build has no melonDS: BelowScreenSource, below)
#include "NDS.h"
#include "GPU2D_Soft.h"
#endif

namespace BelowScreenDetail
{
template <typename ReadVram16, typename ReadVram8, typename ReadScroll>
inline bool RenderRows(uint32_t dispcnt, const uint16_t bgcnt[4], bool engineA, const unsigned char* pal,
    const uint16_t blend[3], ReadVram16 vram16, ReadVram8 vram8, ReadScroll scroll, int firstRow, int rows,
    uint32_t* out, uint8_t* flagsOut, int skipLayers, int unscrollY)
{
    if (((dispcnt >> 16) & 3) != 1) return false;           // not the usual display
    if (dispcnt & (1u << 30)) return false;                 // extended palettes: not handled
    const int mode = dispcnt & 7;

    struct Layer { int num, prio; bool c256; int mapW, mapH; uint32_t charBase, mapBase; };
    Layer layers[4];
    int n = 0;
    for (int prio = 0; prio < 4; prio++)
        for (int b = 0; b < 4; b++)
        {
            const uint16_t cnt = bgcnt[b];
            if (!(dispcnt & (0x100 << b)) || (cnt & 3) != prio || (skipLayers & (1 << b))) continue;
            if (b == 0 && (dispcnt & 8)) continue;          // the 3D layer
            // Text backgrounds only: BG0 and BG1 always, BG2 in modes 0-1, BG3 in mode 0.
            if ((b == 2 && mode > 1) || (b == 3 && mode > 0)) continue;
            Layer& l = layers[n++];
            l.num = b;
            l.prio = prio;
            l.c256 = (cnt & 0x80) != 0;
            l.mapW = (cnt & 0x4000) ? 512 : 256;
            l.mapH = (cnt & 0x8000) ? 512 : 256;
            l.charBase = ((cnt >> 2) & 0xF) * 0x4000;
            l.mapBase = ((cnt >> 8) & 0x1F) * 0x800;
            if (engineA)
            {
                l.charBase += ((dispcnt >> 24) & 7) * 0x10000;
                l.mapBase += ((dispcnt >> 27) & 7) * 0x10000;
            }
        }
    auto palette = [&](uint32_t off) -> uint16_t { uint16_t v; memcpy(&v, pal + (off & 0x1FE), 2); return v; };
    const int evy = blend[1] < 16 ? blend[1] : 16;
    const int mbMode = (blend[2] >> 14) & 3, mb = (blend[2] & 0x1F) < 16 ? (blend[2] & 0x1F) : 16;
    auto colour = [&](uint16_t c, int target) -> uint32_t {
        const int effect = (blend[0] & (1 << target)) ? (blend[0] >> 6) & 3 : 0;
        int ch[3] = { (c & 0x1F) << 1, ((c >> 5) & 0x1F) << 1, ((c >> 10) & 0x1F) << 1 };
        for (int& v : ch)
        {
            if (effect == 2) v += ((63 - v) * evy + 8) >> 4;
            else if (effect == 3) v -= (v * evy + 7) >> 4;
            if (mbMode == 1) v += ((63 - v) * mb) >> 4;
            else if (mbMode == 2) v -= (v * mb + 15) >> 4;
        }
        auto to8 = [](int v) { return (uint32_t)((v << 2) | (v >> 4)); };
        return 0xFF000000 | (to8(ch[0]) << 16) | (to8(ch[1]) << 8) | to8(ch[2]);
    };
    const uint32_t backdrop = colour(palette(0), 5);
    // Precompute the 256-entry post-blend palette LUT once per active layer.
    uint32_t palLut[4][256];
    for (int i = 0; i < n; i++)
    {
        palLut[i][0] = 0;
        for (int idx = 1; idx < 256; idx++)
            palLut[i][idx] = colour(palette((uint32_t)idx * 2), layers[i].num);
    }

    auto sampleAt = [&](const Layer& l, int scrollX, int sy, int x) -> int {
        const int sx = (scrollX + x) & (l.mapW - 1);
        const int tx = sx >> 3, ty = sy >> 3;
        // 32x32-tile blocks: across first, then down (a 256-wide map has one across).
        const uint32_t block = (uint32_t)((tx >> 5) + (ty >> 5) * (l.mapW >> 8));
        const uint16_t e = vram16(l.mapBase + block * 0x800 + (uint32_t)(((ty & 31) << 5) + (tx & 31)) * 2);
        int px = sx & 7, py = sy & 7;
        if (e & 0x400) px = 7 - px;
        if (e & 0x800) py = 7 - py;
        if (l.c256) return vram8(l.charBase + (e & 0x3FF) * 64 + py * 8 + px);
        const uint8_t two = vram8(l.charBase + (e & 0x3FF) * 32 + py * 4 + (px >> 1));
        const int idx = (px & 1) ? two >> 4 : two & 0xF;
        return idx ? idx + (e >> 12) * 16 : 0;
    };

    // The layers that fill the screen's last line (nearly all of it).
    bool fills[4] = {};
    for (int i = 0; i < n; i++)
    {
        const int scx = scroll(191, layers[i].num, 0);
        const int sy = (scroll(191, layers[i].num, 1) - unscrollY + 191) & (layers[i].mapH - 1);
        int covered = 0;
        for (int x = 0; x < 256; x++)
            if (sampleAt(layers[i], scx, sy, x)) covered++;
        fills[i] = covered >= 240;
    }

    for (int r = 0; r < rows; r++)
    {
        const int y = firstRow + r;
        const int line = y < 191 ? (y < 0 ? 0 : y) : 191;
        int rowScrollX[4], rowSy[4];
        int mirScrollX[4] = {}, mirSy[4] = {};
        for (int i = 0; i < n; i++)
        {
            rowScrollX[i] = scroll(line, layers[i].num, 0);
            rowSy[i] = (scroll(line, layers[i].num, 1) - unscrollY + y) & (layers[i].mapH - 1);
        }
        const bool mirror = y >= 192;
        if (mirror)
        {
            const int my = 190 - ((y - 192) % 191);
            const int mline = my < 191 ? (my < 0 ? 0 : my) : 191;
            for (int i = 0; i < n; i++)
                if (fills[i])
                {
                    mirScrollX[i] = scroll(mline, layers[i].num, 0);
                    mirSy[i] = (scroll(mline, layers[i].num, 1) - unscrollY + my) & (layers[i].mapH - 1);
                }
        }
        uint32_t* row = out + (size_t)r * 256;
        uint8_t* flagRow = flagsOut ? flagsOut + (size_t)r * 256 : nullptr;
        for (int x = 0; x < 256; x++)
        {
            uint32_t c = backdrop;
            uint8_t flag = 0;
            bool found = false;
            for (int i = 0; i < n && !found; i++)
                if (const int idx = sampleAt(layers[i], rowScrollX[i], rowSy[i], x))
                {
                    c = palLut[i][idx];
                    flag = (uint8_t)(1 << layers[i].num);
                    found = true;
                }
            // Nothing there: the layers that filled the last line, mirrored about it (their rows
            // going back up from the last, which keeps a background's stripes and closes a shape
            // cut by the screen's edge, as Black 2's grey circle behind its start menu, instead
            // of drawing it on as a straight band).
            if (!found && mirror)
                for (int i = 0; i < n && !found; i++)
                    if (fills[i])
                        if (const int idx = sampleAt(layers[i], mirScrollX[i], mirSy[i], x))
                        {
                            c = palLut[i][idx];
                            flag = (uint8_t)(1 << layers[i].num);
                            found = true;
                        }
            row[x] = c;
            if (flagRow) flagRow[x] = flag;
        }
    }
    return true;
}
} // namespace BelowScreenDetail

#ifndef FULLDEX_NO_MELONDS
// Rows [192, 192 + rows) of engine unitNum's screen into out (256 wide, XRGB as the screens
// are), and, given flagsOut, each pixel's layer as the renderer's per-pixel flags have it (bit
// n for background n, 0 for the backdrop), so that a layout can leave a layer out below the
// screen too. False if the screen is not made the way this can draw (out is then left alone).
//
// RenderScreenRows draws rows [firstRow, firstRow + rows) the same way, from the top of the
// screen if asked, and can leave out background layers (skipLayers: bit n for background n):
// a menu's buttons without the picture behind them, and without the picture blended into
// them (no layer is blended with another here).
//
// unscrollY is taken off every layer's vertical scroll: a list the game has scrolled is drawn
// as it is before scrolling (all of it, on a view tall enough).
inline bool RenderScreenRows(melonDS::NDS& nds, int unitNum, int firstRow, int rows, uint32_t* out,
    uint8_t* flagsOut = nullptr, int skipLayers = 0, int unscrollY = 0)
{
    using namespace melonDS;
    const GPU2D::Unit& unit = unitNum == 0 ? nds.GPU.GPU2D_A : nds.GPU.GPU2D_B;
    auto* renderer = static_cast<GPU2D::SoftRenderer*>(&nds.GPU.GetRenderer2D());
    auto vram16 = [&](uint32_t a) -> uint16_t { return unitNum == 0 ? nds.GPU.ReadVRAM_ABG<u16>(a) : nds.GPU.ReadVRAM_BBG<u16>(a); };
    auto vram8 = [&](uint32_t a) -> uint8_t { return unitNum == 0 ? nds.GPU.ReadVRAM_ABG<u8>(a) : nds.GPU.ReadVRAM_BBG<u8>(a); };
    auto scroll = [&](int line, int bg, int axis) -> int { return renderer->LineScroll[unitNum][line][bg][axis]; };
    return BelowScreenDetail::RenderRows(unit.DispCnt, unit.BGCnt, unitNum == 0, renderer->PalSnap[unitNum],
        renderer->LineBlend[unitNum][191], vram16, vram8, scroll, firstRow, rows, out, flagsOut, skipLayers, unscrollY);
}

inline bool RenderBelowScreen(melonDS::NDS& nds, int unitNum, int rows, uint32_t* out, uint8_t* flagsOut = nullptr)
{
    return RenderScreenRows(nds, unitNum, 192, rows, out, flagsOut);
}
#endif // FULLDEX_NO_MELONDS

// The same for a program with no melonDS (eidos's native Black and White): what the screen's 2D engine draws from,
// handed over as it was at the end of the frame (one scroll for the whole screen there).
struct BelowScreenSource
{
    uint32_t dispcnt = 0;
    uint16_t bgcnt[4] = {};
    bool engineA = true;                              // engine A (its character and map bases from DISPCNT)
    std::function<uint16_t(uint32_t)> vram16;         // the engine's background video memory, from its start
    std::function<uint8_t(uint32_t)> vram8;
    const unsigned char* vramRaw = nullptr;
    uint32_t vramSize = 0;
    const unsigned char* pal = nullptr;               // the engine's background palette (512 bytes)
    std::function<int(int line, int bg, int axis)> scroll; // a background's scroll (axis 0 across, 1 down)
    uint16_t blend[3] = {};                           // BLDCNT, its EVY, the master brightness
};

inline bool RenderScreenRows(const BelowScreenSource& src, int firstRow, int rows, uint32_t* out,
    uint8_t* flagsOut = nullptr, int skipLayers = 0, int unscrollY = 0)
{
    if (!src.pal || !src.scroll) return false;
    const bool hasRaw = src.vramRaw && src.vramSize > 0;
    if (!hasRaw && (!src.vram16 || !src.vram8)) return false;
    auto scroll = [&](int line, int bg, int axis) -> int { return src.scroll(line, bg, axis); };
    if (hasRaw)
    {
        const unsigned char* raw = src.vramRaw;
        const uint32_t sz = src.vramSize;
        if (sz >= 2 && (sz & (sz - 1)) == 0)
        {
            const uint32_t mask = sz - 1;
            auto vram16 = [raw, mask](uint32_t a) -> uint16_t { uint16_t v; memcpy(&v, raw + (a & mask & ~1u), 2); return v; };
            auto vram8 = [raw, mask](uint32_t a) -> uint8_t { return raw[a & mask]; };
            return BelowScreenDetail::RenderRows(src.dispcnt, src.bgcnt, src.engineA, src.pal, src.blend,
                vram16, vram8, scroll, firstRow, rows, out, flagsOut, skipLayers, unscrollY);
        }
        auto vram16 = [raw, sz](uint32_t a) -> uint16_t {
            if (a + 1 >= sz) return 0;
            uint16_t v; memcpy(&v, raw + a, 2); return v;
        };
        auto vram8 = [raw, sz](uint32_t a) -> uint8_t { return a < sz ? raw[a] : 0; };
        return BelowScreenDetail::RenderRows(src.dispcnt, src.bgcnt, src.engineA, src.pal, src.blend,
            vram16, vram8, scroll, firstRow, rows, out, flagsOut, skipLayers, unscrollY);
    }
    auto vram16 = [&](uint32_t a) -> uint16_t { return src.vram16(a); };
    auto vram8 = [&](uint32_t a) -> uint8_t { return src.vram8(a); };
    return BelowScreenDetail::RenderRows(src.dispcnt, src.bgcnt, src.engineA, src.pal, src.blend,
        vram16, vram8, scroll, firstRow, rows, out, flagsOut, skipLayers, unscrollY);
}
