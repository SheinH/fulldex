// Merged single-screen view.
//
// The view is built from rectangles cut out of the two DS screens. Usually one
// screen fills it and parts of the other are drawn over it, with chosen graphics
// layers (typically that screen's background) made transparent so only its buttons
// and panels appear. Which pieces are used depends on what the game is doing; see
// pickScene in main.cpp.
#pragma once
#include <cstdint>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>
#include <SDL.h>
#include "../melonDS/src/SsrEdge.h"

// Layer classes, derived from the 2D renderer's per-pixel flags.
enum : uint8_t
{
    LAYER_BG0 = 0x01,
    LAYER_BG1 = 0x02,
    LAYER_BG2 = 0x04,
    LAYER_BG3 = 0x08,
    LAYER_OBJ = 0x10,
    LAYER_BACKDROP = 0x20,
    LAYER_3D = 0x40,
};

inline uint8_t LayerClass(uint8_t flag)
{
    if (flag & 0x40) return (flag & 0x80) ? LAYER_OBJ : LAYER_3D;
    if (flag & 0x90) return LAYER_OBJ;
    if (flag & 0x0F) return flag & 0x0F;
    return LAYER_BACKDROP;
}

// The output pixel a piece starts at, from its position in output pixels (originX + dx * unit): the pixel
// that position falls in, but a position a hair short of a whole pixel (within 0.01, as sums of scaled sizes
// come out in floats) is that pixel. Cut down to the one before, a piece drawn in whole pixels began a column
// early, over the end of the piece before it, and left a column of what is under it at its other end.
inline int MergedPixel(float v)
{
    const float whole = std::floor(v);
    return (int)(v - whole > 0.99f ? whole + 1 : v);
}

// One piece of the merged view: a rectangle of one DS screen drawn somewhere in it.
// Positions are in base pixels: the 256x192 area a full screen occupies when the
// view is 4:3. On wider outputs the view extends left and right of that area.
struct Element
{
    int screen;           // 0 = top, 1 = bottom, -1 = a plain rectangle of colour keys[0] (sw x sh)
    int sx, sy, sw, sh;   // source rectangle on that screen
    float dx, dy;         // destination of its top left corner
    float scale;          // destination size per source pixel
    uint8_t drop;         // layer classes that are not drawn
    uint8_t alpha;        // opacity of what is drawn
    bool crisp;           // nearest-neighbour instead of filtered sampling
    // Source pixels at or beyond both of these coordinates are not drawn (cuts out a lower right corner).
    int cutX = 256, cutY = 192;
    // Source pixels of exactly these colours are not drawn (e.g. the ruling of a paper background).
    uint32_t keys[4] = { 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF };
    // If set, colours within this distance per channel of keys[0] are not drawn either.
    int keyTolerance = 0;
    // If set, dark greys are not drawn either: greys (colours whose three channels lie within 28
    // of one another, black too) no brighter than this. A label comes off the dark behind it, its
    // colours and its light greys and whites kept, also once the screen is lightened or darkened
    // with the brightness set to match (Gen 5's battle buttons, whose touch screen lightens while
    // a button is pressed).
    int keyGrey = 0;
    // If set, the keys only apply within this many source pixels of the piece's edge (to
    // trim the rim of a rounded button without touching the same colour inside it).
    int keyRing = 0;
    // If set, sprite pixels within this many source pixels of a corner (in both directions)
    // are not drawn: a cursor drawn as sprites at the corners of buttons whose labels are
    // sprites too.
    int dropSpriteCorner = 0;
    // Mirrors the piece left to right / top to bottom (to close a box the game leaves open
    // at the screen's edge with a copy of its other side).
    bool flipX = false, flipY = false;
    // Drawn this many times wider than `scale` makes it (a strip of one colour across, widened
    // as one piece: the battle buttons' plain middles).
    float stretchX = 1.0f;
    // Draws a dark outline around the piece, for a panel that floats over another picture.
    bool border = false;
    uint32_t borderColor = 0x282830;
    int borderWidth = 0;  // in 8ths of a base pixel; 0 = the usual 6
    float borderRadius = 0; // rounds the outline's corners: radius of its inner edge, in base pixels
    // Up to two more rectangles of the source (x0, y0, x1, y1, exclusive) that are not drawn:
    // where a part of the screen is drawn elsewhere instead (Black 2's HP boxes in a wide battle).
    // (They apply only over a widescreen world, which shows through them; without one the
    // piece is drawn whole, and pieces marked wideOnly, the parts drawn elsewhere, are not.)
    int holeCount = 0;
    int holes[2][4] = {};
    bool wideOnly = false;

    // Whether source pixel (x, y) is left out by the cut corner or a hole.
    bool Skips(int x, int y) const
    {
        if (x >= cutX && y >= cutY) return true;
        for (int i = 0; i < holeCount; i++)
            if (x >= holes[i][0] && y >= holes[i][1] && x < holes[i][2] && y < holes[i][3]) return true;
        return false;
    }
};

// The columns [x0, x1) a rounded rectangle covers in output row y (pixel centres), or
// x0 >= x1 if none. The rectangle is (rx, ry, rw, rh) with corner radius r.
inline void RoundedRowExtent(int rx, int ry, int rw, int rh, float r, int y, int& x0, int& x1)
{
    x0 = x1 = 0;
    if (y < ry || y >= ry + rh) return;
    float inset = 0;
    const float cy = y + 0.5f;
    float d = -1;
    if (cy < ry + r) d = ry + r - cy;
    else if (cy > ry + rh - r) d = cy - (ry + rh - r);
    if (d > 0) inset = r - std::sqrt(std::max(0.0f, r * r - d * d));
    x0 = rx + (int)(inset + 0.5f);
    x1 = rx + rw - (int)(inset + 0.5f);
}

// Draws one row of an outline of thickness t around (rx, ry, rw, rh) whose inner edge has
// corner radius r: calls fill(xa, xb) for each span of it in output row y.
template <typename F>
inline void OutlineRow(int rx, int ry, int rw, int rh, int t, float r, int y, F fill)
{
    int ox0, ox1, ix0, ix1;
    RoundedRowExtent(rx - t, ry - t, rw + 2 * t, rh + 2 * t, r > 0 ? r + t : 0, y, ox0, ox1);
    if (ox1 <= ox0) return;
    RoundedRowExtent(rx, ry, rw, rh, r, y, ix0, ix1);
    if (ix1 <= ix0) { fill(ox0, ox1); return; }
    if (ix0 > ox0) fill(ox0, ix0);
    if (ox1 > ix1) fill(ix1, ox1);
}

struct Scene
{
    const char* name = "top";
    std::vector<Element> items; // drawn in order, later ones on top
    // Colour behind the pieces: black, or sampled from this pixel of a screen so the
    // parts of the view no piece covers continue that screen's background.
    int bgScreen = -1, bgX = 0, bgY = 0;
    uint32_t bgColor = 0; // or this colour (0xRRGGBB, 0: none) when no screen pixel is given
    // The first piece is the top screen showing the 3D world: when a widescreen image of
    // that world is available it fills the view, and only the 2D parts of the piece (text
    // boxes and the like) are drawn over it.
    bool wide = false;
    // The first piece is the top screen in a battle: the bars beside it are filled with
    // each row's outermost pixel, darkening outwards, so that the sky, the ground and the
    // HP boxes that run off the screen carry on to the edge of the view instead of
    // stopping at black.
    bool edgeFill = false;
    // With edgeFill: the rows of a text box on the top screen widened to the view (WideBoxFind,
    // WideBoxPixel): its frame's ends at the edges, the border and the white carried on between.
    // -1: none.
    int wideBox[2] = { -1, -1 };
    // With `wide`: 2D reaching the top screen's edge is continued beside it only where it is
    // a fill (the same colour for 8 pixels: a wipe, a flash, a window), not a picture (a
    // snapshot of the world shown in 2D, which would turn into streaks), and a translucent
    // fill is blended with the wide world instead of the screen's own 3D (stripes otherwise).
    bool smartEdges = false;
    // Rows of a closed 2D window whose non-repeating border must stay inside the
    // original screen, including its otherwise-flat top and bottom strokes.
    uint8_t edgeWindow[2][192] = {};
    // With `wide`: rows of a wipe made of bands that come in from the screen's sides behind a
    // row of teeth (HeartGold's and SoulSilver's wild encounters). Per side and row, 1: the
    // world beside the screen; 2: the band, in edgeBandColor, as far as the view's edge;
    // 0: decided from the screen's edge column as usual.
    uint8_t edgeBand[2][192] = {};
    uint32_t edgeBandColor[2][192] = {};
    bool suppressIsolatedRightBackdrop = false;
    bool keepWideOverBackdrop = false;
    int isolatedBackdropRows = 2; // the longest gap suppressIsolatedRightBackdrop takes, in rows

    // With `wide`: this frame shows the top screen at 4:3 after all, while the widescreen
    // renderer keeps running (a picture in 2D covers the world; see MergedEdgesArePicture).
    bool narrow = false;
    // A single screen at full height on a wide view: the bars beside it in soft colours from
    // its edges (MergedNarrowBars) rather than one colour.
    bool softBars = false;
    // With `wide`: the game's weather particles (sprites over the world: sand, rain, snow) are
    // on the top screen; they are repeated beside it (the screen's sprites at their place one
    // screen width to the left and right), so that the weather reaches the edges of the view.
    // Only in rows where the world shows beside the screen on both sides: where 2D is
    // continued on either (an area's banner, a text box, a wipe; a banner's slanted edge
    // reaches one side before the other), other sprites (the banner's badge and words) would
    // be repeated with them.
    bool weatherObj = false;
    // A weather drawn in a background as well (Platinum's sandstorm: its dust in BG2, over the world): that layer's
    // pixels repeated beside the screen like the particles, three quarters over the world there. 0: none.
    uint8_t weatherBg = 0;
    // With `wide`: background layers (LAYER_BG2...) that fill the top screen with something
    // falling across the world, a screen wide and scrolled: repeated beside the screen as
    // weatherObj's sprites are (a wider screen would show them so), and never continued from
    // the screen's edge, where each of their pixels became a streak to the view's edge.
    // HeartGold's falling leaves while the Kimono Girls dance for Ho-Oh.
    uint8_t weatherRepeat = 0;
    // With `wide`: background layers drawn beside the screen in the world image (Black 2 and White 2's
    // move backgrounds, bw2widebg.h): never continued from the screen's edge either.
    uint8_t besideBg = 0;
    // The layer classes repeated beside the screen (weatherObj, weatherRepeat).
    uint8_t WeatherClasses() const { return (weatherObj ? LAYER_OBJ : 0) | weatherRepeat; }
    // Rows of each screen drawn on below its last line (belowscreen.h), which its pieces may
    // show: the screen images then have 192 + extraRows rows.
    int extraRows[2] = { 0, 0 };
    // A screen drawn again from its background layers (belowscreen.h, RenderScreenRows), all of
    // its rows and those below it, without the layers named here (bit n for background n) and
    // without blending between layers; its sprites as the game drew them. -1: as the game drew
    // it. For a menu's buttons and cards without the picture behind them, and without that
    // picture blended into them (the pieces then leave out LAYER_BACKDROP).
    int redrawSkip[2] = { -1, -1 };
    // With redrawSkip: the background whose vertical scroll is undone in that drawing (all the
    // layers drawn move with it), so that a list the game scrolls is always shown whole, from
    // its top, its highlight moving down it; the sprites move with it. -1: as scrolled.
    int redrawUnscroll[2] = { -1, -1 };
    // The merged Boundless move menu is actually showing its Mega Evolution control.
    bool black2MegaShown = false;
};


// A plain rectangle, for the backing of a group of pieces.
inline Element FillRect(float dx, float dy, int w, int h, uint32_t rgb)
{
    Element e = { -1, 0, 0, w, h, dx, dy, 1.0f, 0, 255, true };
    e.keys[0] = rgb;
    return e;
}

// How dark the edge fill is at the outer edge of the view (in 256ths of full brightness).
enum { EdgeFillOuter = 96 };

// The 3D world drawn across the whole view (see GPU3D_Wide.h), and the brightness the
// game currently applies to its screen (fades), which has to be applied to it as well.
struct WideImage
{
    const uint32_t* pixels = nullptr; // top byte 0 where nothing was drawn
    int w = 0, h = 0;
    int fadeMode = 0;   // 0 none, 1 towards white, 2 towards black
    int fade = 0;       // 0..16
    // Instead of the 3D world across the whole view: the whole top screen widened (see
    // battlewide.h), in base pixels from base x `baseX`, already with its fades. It replaces
    // the first piece, which is not drawn.
    bool placed = false;
    int baseX = 0;
    // Not 0: the world as it last was, held while a still picture of it covers the top screen (see main.cpp), one
    // number for each time.
    int held = 0;
    // High-resolution 4:3 3D only (widescreen disabled or 4:3 aspect): fills the centered 256x192 top screen rect,
    // not the side bars.
    bool centerOnly = false;
    // While a still picture covers the top screen with the 3D layer in front of it (Black 2's badge, a trainer's
    // cut-in), this image (held 0) is what the 3D draws now: beside the picture it lies over the bars there, as
    // over the picture (see MergedHeldWorldSides for the held world).
    bool liveOver = false;
    uint64_t serial = 0; // changes with the world pixels; 0 means an untracked image
    bool transparentRear = false; // the published GPU world started with a transparent rear plane

    // Android, SSR_WIDE_ZEROCOPY=1 (widezc.h): the picture is also in this SDL texture, where the
    // graphics chip drew it (slot zcSlot), so gpucompose.h need not upload it. zcStale: `pixels`
    // does not hold the picture; only its outermost columns were looked at, and every row has
    // something drawn at both ends (MergedFillWideHoles then fills nothing).
    void* zcTex = nullptr;
    int zcSlot = -1;
    bool zcStale = false;
};

struct ScreenImage
{
    const uint32_t* pixels;   // 256x192 XRGB (taller with Scene::extraRows)
    const uint8_t* flags;     // 256x192 renderer flags, may be null (likewise)
    // Each row's first and last pixel before blending, how it is blended with the 3D world,
    // and whether the pixels next to it match (GPU2D::SoftRenderer::EdgeColour, EdgeBlend and
    // EdgeFlat); may be null. See Scene::smartEdges.
    const uint32_t* edge = nullptr;
    const uint16_t* edgeBlend = nullptr;
    const uint8_t* edgeFlat = nullptr;
    // Where a row's edge pixel is a sprite over a background, that background's colour as the screen would show it
    // without the sprite, top byte 0xFF (GPU2D::SoftRenderer::EdgeUnder); top byte 0 where not. May be null.
    const uint32_t* edgeUnder = nullptr;
};

// The colour the edge fill continues on row `y` of a side (0 left, 1 right): the outermost of
// the screen's last few columns that isn't black. Some scenes leave a black column or two at
// the screen's edge (SoulSilver's evolution, its right side), which would make the whole bar
// black. frontend/gpucompose.h's DrawEdgeFill uses it too.
inline uint32_t EdgeFillColour(const ScreenImage& top, int y, int side)
{
    const uint32_t* row = top.pixels + y * 256;
    for (int i = 0; i < 4; i++)
    {
        const uint32_t c = row[side ? 255 - i : i];
        if (((c >> 16) & 0xFF) > 8 || ((c >> 8) & 0xFF) > 8 || (c & 0xFF) > 8) return c;
    }
    return row[side ? 255 : 0];
}

// How many of a row's outermost columns EdgeFillColour went past as black (at most 2): those are
// covered with the fill's colour too, after the screen is drawn, or the game's own black column
// (SoulSilver's evolution, its right side) shows as a thin black line between the screen and the
// bar. 0 when the row has no colour near the edge at all (a black row stays as it is).
inline int EdgeFillInset(const ScreenImage& top, int y, int side)
{
    const uint32_t* row = top.pixels + y * 256;
    for (int i = 0; i < 4; i++)
    {
        const uint32_t c = row[side ? 255 - i : i];
        if (((c >> 16) & 0xFF) > 8 || ((c >> 8) & 0xFF) > 8 || (c & 0xFF) > 8) return std::min(i, 2);
    }
    return 0;
}

// A HeartGold/SoulSilver text box (the message window under an evolution) widened to the view.
// Its frame is a border line from column 2 to 253 on its first and last rows and down columns 2
// and 253, outside it the screen's background: y0, y1 are those rows.
inline bool WideBoxFind(const ScreenImage& top, int& y0, int& y1)
{
    const uint32_t* p = top.pixels;
    auto rgb = [&](int x, int y) { return p[y * 256 + x] & 0xFFFFFF; };
    auto line = [&](int y) {
        const uint32_t c = rgb(2, y);
        if (rgb(0, y) == c || rgb(255, y) == c) return false;
        for (int x = 3; x <= 253; x++)
            if (rgb(x, y) != c) return false;
        return true;
    };
    for (int a = 96; a < 176; a++)
    {
        if (!line(a)) continue;
        const uint32_t c = rgb(2, a);
        for (int b = 191; b > a + 16; b--)
        {
            if (!line(b) || rgb(2, b) != c) continue;
            bool sides = true;
            for (int y = a; y <= b && sides; y++) sides = rgb(2, y) == c && rgb(253, y) == c;
            if (!sides) continue;
            y0 = a;
            y1 = b;
            return true;
        }
    }
    return false;
}

// The widened box: the screen's columns up to WideBoxLeft (the frame and its shading on the
// left) moved out by `shift`, the columns from WideBoxRight on moved out as far the other way,
// and the gaps between filled from the box: on a border row its pattern, which repeats every 8
// pixels (so `shift` is a multiple of 8 and it joins up on both sides), on the rows of the
// text the box's own colour there (WideBoxFill). The text itself stays where it is.
constexpr int WideBoxLeft = 12, WideBoxRight = 236;
inline int WideBoxShift(float originX, float unit) { return (int)(originX / unit) / 8 * 8; }
// The colour a gap of a text row is filled with: the box's white from a column the text never
// reaches (it starts at column 16 and the shading on the right at 235; the column right beside a
// gap can be the faint shading of the rows next to the border, which would run across it as a line).
struct WideBoxRow { uint32_t fill[2]; };
inline WideBoxRow WideBoxFill(const ScreenImage& top, int sy)
{
    const uint32_t* row = top.pixels + sy * 256;
    return { { row[WideBoxLeft + 3], row[WideBoxRight - 3] } };
}
inline uint32_t WideBoxPixel(const ScreenImage& top, int sy, int vx, int shift, const WideBoxRow& f)
{
    const uint32_t* row = top.pixels + sy * 256;
    if (vx < WideBoxLeft - shift) return row[std::clamp(vx + shift, 0, 255)];
    if (vx < WideBoxLeft)
    {
        const bool pattern = std::equal(row + WideBoxLeft, row + WideBoxLeft + 8, row + WideBoxLeft + 8);
        return pattern ? row[WideBoxLeft + ((vx - (WideBoxLeft - shift)) & 7)] : f.fill[0];
    }
    if (vx < WideBoxRight) return row[vx];
    if (vx < WideBoxRight + shift)
    {
        const bool pattern = std::equal(row + WideBoxRight - 8, row + WideBoxRight, row + WideBoxRight - 16);
        return pattern ? row[WideBoxRight - 8 + ((vx - WideBoxRight) & 7)] : f.fill[1];
    }
    return row[std::clamp(vx - shift, 0, 255)];
}

// The colour of the weather particle beside the top screen at base x bx (outside 0..255) and
// row sy, if there is one there: a pixel of one of the layer classes the scene repeats (see
// Scene::weatherObj, Scene::weatherRepeat).
inline bool MergedWeatherPixel(const ScreenImage& top, int bx, int sy, uint32_t& rgb, uint8_t classes = LAYER_OBJ)
{
    const int sx = ((bx % 256) + 256) % 256;
    const size_t i = (size_t)sy * 256 + sx;
    if (!(LayerClass(top.flags[i]) & classes)) return false;
    rgb = top.pixels[i] & 0xFFFFFF;
    return true;
}

// The weather's background (Scene::weatherBg) beside the top screen at base x bx and row sy, if it is there.
inline bool MergedWeatherBgPixel(const ScreenImage& top, uint8_t bg, int bx, int sy, uint32_t& rgb)
{
    if (!bg || !top.flags) return false;
    const int sx = ((bx % 256) + 256) % 256;
    const size_t i = (size_t)sy * 256 + sx;
    if (LayerClass(top.flags[i]) != bg) return false;
    rgb = top.pixels[i] & 0xFFFFFF;
    return true;
}

// Mapping between base pixels and output pixels.
struct MergedView
{
    float unit;       // output pixels per base pixel
    float originX;    // output position of base pixel (0, 0)
    float originY;
    float width;      // width of the whole view in base pixels (256 when the output is 4:3 or narrower)
};

// ASPECT RATIO: the widest the view may be, width / height (0: the output's own shape). A
// narrower one stands in the middle of the output, black bars beside it (MergedBlackBars).
inline float g_mergedAspect = 0;

// Output pixels per base pixel of the view being drawn (MergedMakeView's unit), set each frame by the
// program that draws it: for pieces drawn a whole number of output pixels per DS pixel, which keeps
// pixel art sharp. 0 where nothing sets it.
inline float& MergedUnit() { static float unit = 0; return unit; }

// The output columns the view covers, after ASPECT RATIO: x0 to x1.
inline void MergedViewColumns(int outW, int outH, int& x0, int& x1)
{
    int w = outW;
    if (g_mergedAspect > 0 && outH > 0 && outW > outH * g_mergedAspect) w = (int)(outH * g_mergedAspect + 0.5f);
    x0 = (outW - w) / 2;
    x1 = x0 + w;
}

inline MergedView MergedMakeView(int outW, int outH)
{
    int x0, x1;
    MergedViewColumns(outW, outH, x0, x1);
    const int viewW = x1 - x0;
    MergedView v;
    v.unit = outH / 192.0f;
    if (viewW / 256.0f < v.unit) v.unit = viewW / 256.0f;
    v.originX = (outW - 256 * v.unit) / 2;
    v.originY = (outH - 192 * v.unit) / 2;
    v.width = viewW / v.unit;
    return v;
}

// An unplaced world image covers the selected view, not the window's side bars.
// When centerOnly is set (4:3 upscaled 3D), it covers only the centered 256x192 screen rect.
// Keep coverage tests, hole filling and both compositors in the same coordinate space.
inline float MergedWideX(float outputX, int wideW, int outW, int outH, bool centerOnly = false)
{
    if (centerOnly)
    {
        const MergedView v = MergedMakeView(outW, outH);
        return (outputX - v.originX) * wideW / std::max(1.0f, 256.0f * v.unit);
    }
    int x0, x1;
    MergedViewColumns(outW, outH, x0, x1);
    return (outputX - x0) * wideW / std::max(1, x1 - x0);
}

// What continues the top screen's row sy beside it in a wide view (side 0 left, 1 right):
// rgb * eva / 16 + the wide world * evb / 16 (eva 0, evb 16: nothing, the world shows).
// pattern: instead, the row's 16 pixels at that edge repeated outwards, as they are.
struct EdgeContinuation
{
    uint32_t rgb;
    int eva, evb;
    bool pattern = false;
    int row = -1; // (pattern: the row whose 16 edge pixels are repeated; another of the band's when a sprite is over this one's)
    bool none() const { return eva == 0 && evb == 16 && !pattern; }
};

// The screen pixel that continues row sy at base x (left of 0 or right of 255) when the row
// continues as a pattern: the 16 pixels at that edge, repeated.
inline uint32_t MergedEdgePatternPixel(const ScreenImage& top, int sy, int x)
{
    const int m = x < 0 ? ((x % 16) + 16) % 16 : 240 + (x - 256) % 16;
    return top.pixels[sy * 256 + m] & 0xFFFFFF;
}

// A horizontal tile is continued only if the adjacent inward tile matches.
inline bool MergedEdgeTileRepeats(const ScreenImage& top, int y, int side)
{
    for (int k = 0; k < 16; ++k)
    {
        const int x = side ? 255 - k : k, inner = side ? x - 16 : x + 16;
        if (top.flags[y * 256 + x] != top.flags[y * 256 + inner] ||
            ((top.pixels[y * 256 + x] ^ top.pixels[y * 256 + inner]) & 0xFFFFFF)) return false;
    }
    return true;
}

// Whether the 16 pixels at the edge repeat within themselves (the same 8 twice): a fine tiled
// pattern, as the dotted bands with a place's name and the season. Those go on as tiles even
// where the next tile in has letters on it (Black 2's SUMMER reaches the last tile but one).
inline bool MergedEdgePeriodic(const ScreenImage& top, int y, int side)
{
    const int x0 = side ? 240 : 0;
    for (int k = 0; k < 8; ++k)
        if (top.flags[y * 256 + x0 + k] != top.flags[y * 256 + x0 + k + 8] ||
            ((top.pixels[y * 256 + x0 + k] ^ top.pixels[y * 256 + x0 + k + 8]) & 0xFFFFFF)) return false;
    return true;
}
inline bool MergedEdgeTiled(const ScreenImage& top, int y, int side)
{
    return MergedEdgeTileRepeats(top, y, side) || MergedEdgePeriodic(top, y, side);
}

// Find whole opaque background bands with a non-repeating edge, once per scene.
// Suppressing just their patterned rows leaves the window's flat horizontal strokes
// sticking out into the world. A genuinely tiled banner and a solid fade still extend.
// A window on the top screen whose frame runs down a column or three in from a side, with the
// 3D world (or the backdrop) in the outermost column beside it: SoulSilver's and HeartGold's text
// box across the foot of the screen in the overworld, in any of the frames the options offer, and
// the YES/NO box at its right. The edge column steps in past that column of world to the frame
// (MergedEdgeColumn, for a background scrolled by a pixel), and the frame's colour went on beside
// the screen as a bar sticking out of the box on each side. Its rows show the world there instead.
// (A background covering the whole height, as the Fly animation's sky, is not a window.)
inline void MergedPrepareInsetWindows(Scene& scene, const ScreenImage& top)
{
    if (!scene.wide || !top.flags) return;
    auto inset = [&](int y, int side) {
        const int x = side ? 255 : 0, dir = side ? -1 : 1;
        const uint8_t outer = LayerClass(top.flags[y * 256 + x]);
        if (outer != LAYER_3D && outer != LAYER_BACKDROP) return false;
        for (int k = 1; k <= 3; k++)
        {
            const uint8_t flag = top.flags[y * 256 + x + dir * k];
            if (!(LayerClass(flag) & 0x0F)) continue;
            // (The same layer at the other side's edge: a band across the whole width scrolled by a pixel or
            // more, as HeartGold's and SoulSilver's Fly sky, not a box with the world on both sides of it.
            // A box inset by a pixel on both sides, as the text box's 18th frame is, has the world in the
            // other side's outermost column too: still a box.)
            const int ox = side ? 0 : 255, odir = side ? 1 : -1;
            const uint8_t otherOuter = LayerClass(top.flags[y * 256 + ox]);
            if (otherOuter != LAYER_3D && otherOuter != LAYER_BACKDROP)
                for (int j = 0; j <= 3; j++)
                    if (top.flags[y * 256 + ox + odir * j] == flag) return false;
            return true;
        }
        return false;
    };
    for (int side = 0; side < 2; ++side)
        for (int y = 0; y < 192;)
        {
            if (!inset(y, side)) { ++y; continue; }
            const int first = y;
            while (y < 192 && inset(y, side)) ++y;
            if (y - first >= 8 && y - first <= 100) std::fill(scene.edgeWindow[side] + first, scene.edgeWindow[side] + y, 1);
        }
}

inline void MergedPrepareEdgeWindows(Scene& scene, const ScreenImage* screens)
{
    for (auto& side : scene.edgeWindow) std::fill(std::begin(side), std::end(side), 0);
    if (!scene.smartEdges && !scene.items.empty() && scene.items[0].screen >= 0 && screens[scene.items[0].screen].pixels)
        MergedPrepareInsetWindows(scene, screens[scene.items[0].screen]);
    if (!scene.smartEdges || scene.items.empty() || scene.items[0].screen < 0) return;
    const ScreenImage& top = screens[scene.items[0].screen];
    if (!top.flags || !top.pixels || !top.edgeBlend || !top.edgeFlat) return;
    for (int side = 0; side < 2; ++side)
    {
        const int x = side ? 255 : 0;
        for (int y = 0; y < 192;)
        {
            const uint8_t cls = LayerClass(top.flags[y * 256 + x]);
            if (!(cls & 0x0F) || (top.edgeBlend[y * 2 + side] >> 8) != 0) { ++y; continue; }
            const int first = y;
            bool window = false;
            do
            {
                if (!(top.edgeFlat[y * 2 + side] & 3))
                {
                    bool band = true;
                    const uint8_t flag = top.flags[y * 256 + x];
                    for (int k = 0; k < 16; ++k)
                    {
                        const int sx = side ? 255 - k : k;
                        if (top.flags[y * 256 + sx] != flag || scene.items[0].Skips(sx, y)) { band = false; break; }
                    }
                    if (band && !MergedEdgeTiled(top, y, side)) window = true;
                }
                ++y;
            } while (y < 192 && LayerClass(top.flags[y * 256 + x]) == cls && (top.edgeBlend[y * 2 + side] >> 8) == 0);
            if (window) std::fill(scene.edgeWindow[side] + first, scene.edgeWindow[side] + y, 1);
        }
    }
}

// The column whose colour goes on beside the screen: the outermost one, or the next in when the
// outermost is the 3D world alone and the 2D layer is flat from there (a background scrolled by
// one pixel, as in the Fly animation's sky). The same choice as the one in GPU2D_Soft.cpp.
// (Sprites crossing the 2D layer are passed over: the clouds over the band of HeartGold's field move cut-ins.)
inline int MergedEdgeColumn(const ScreenImage& top, int sy, int side)
{
    const int x = side ? 255 : 0, dir = side ? -1 : 1;
    if (!top.flags || LayerClass(top.flags[sy * 256 + x]) != LAYER_3D) return x;
    if (LayerClass(top.flags[sy * 256 + x + dir]) == LAYER_3D) return x;
    uint8_t layer = 0;
    for (int k = 1; k < 9; k++)
    {
        const uint8_t f = top.flags[sy * 256 + x + dir * k];
        if (LayerClass(f) == LAYER_OBJ || f == layer) continue;
        if (!layer && LayerClass(f) != LAYER_3D) layer = f;
        else return x;
    }
    return x + dir;
}

// Keep the wide world beside a short gap in the DS-resolution 3D coverage. A
// black backdrop pixel exposed at the seam would otherwise paint the whole wing.
inline bool MergedIsolatedRightBackdrop(const ScreenImage& top, int y, int rows = 2)
{
    if (y < 1 || y > 190 || !top.flags || !top.pixels) return false;
    const auto darkBackdrop = [&](int row) {
        const int i = row * 256 + 255;
        return top.flags[i] == LAYER_BACKDROP && (top.pixels[i] & 0x00F0F0F0u) == 0;
    };
    const auto world = [&](int row, int x) {
        return LayerClass(top.flags[row * 256 + x]) == LAYER_3D;
    };
    if (!darkBackdrop(y) || !world(y, 247)) return false;
    // The run of such rows through y, up to `rows` (two; Origin HeartGold's are three: Scene::isolatedBackdropRows).
    int above = y - 1, below = y + 1;
    while (above >= 0 && below - above <= rows + 1 && darkBackdrop(above)) above--;
    while (below < 192 && below - above <= rows + 1 && darkBackdrop(below)) below++;
    return above >= 0 && below < 192 && below - above <= rows + 1 &&
        world(above, 255) && world(below, 255);
}

// Whether the sprite in row sy's edge column sx (MergedEdgeColumn) belongs to a figure or a small shape rather than
// a fill: the run of rows through sy where that column is a sprite is less than 16 rows long (a cloud of the field
// move cut-ins, an arm), or some row of it is not one colour across the 8 outer pixels (an outline, shading),
// where a wipe or a flash is a large shape of one colour in every row.
inline bool MergedEdgeFigure(const ScreenImage& top, int sy, int side, int sx)
{
    const int dir = side ? -1 : 1;
    auto flatRow = [&](int y) {
        const int i = y * 256 + sx;
        for (int k = 1; k < 8; k++)
            if (top.flags[i + dir * k] != top.flags[i] || ((top.pixels[i + dir * k] ^ top.pixels[i]) & 0xFFFFFF)) return false;
        return true;
    };
    int rows = 0;
    for (int step = -1; step <= 1; step += 2)
        for (int y = step < 0 ? sy : sy + 1; y >= 0 && y < 192 && std::abs(y - sy) <= 64 && LayerClass(top.flags[y * 256 + sx]) == LAYER_OBJ; y += step)
        {
            if (!flatRow(y)) return true;
            rows++;
        }
    return rows < 16;
}

inline EdgeContinuation MergedEdgeContinuation(const Scene& scene, const ScreenImage& top, int sy, int side, bool borrow = true)
{
    const int sx = MergedEdgeColumn(top, sy, side);
    const EdgeContinuation none = { 0, 0, 16 };
    // (Nor where the piece leaves the screen out: that part is drawn elsewhere.)
    if (scene.items[0].Skips(sx, sy)) return none;
    // A wipe's band from this side, or the other side's band that has not come this far.
    if (scene.edgeBand[side][sy]) return scene.edgeBand[side][sy] == 2 ? EdgeContinuation{ scene.edgeBandColor[side][sy] & 0xFFFFFF, 16, 0 } : none;
    // (Nor a layer that is repeated or drawn beside the screen instead: Scene::weatherRepeat, besideBg.)
    if (top.flags && (LayerClass(top.flags[sy * 256 + sx]) & (scene.weatherRepeat | scene.besideBg))) return none;
    // A sprite over a band at the edge (the badge beside a place's name, a pixel in from the
    // screen's side in Black 2): the row goes on as the band's nearest row of the same kind
    // does (two, four... rows away: the bands' dots alternate by row), where the band is at
    // the edge on both rows in the same colour and that row has no sprite on its edge tile.
    if (borrow && scene.smartEdges && top.edge && top.edgeBlend && top.edgeFlat && (LayerClass(top.flags[sy * 256 + sx]) & 0x0F))
    {
        bool sprite = false;
        for (int k = 0; k < 16 && !sprite; k++)
            sprite = LayerClass(top.flags[sy * 256 + (side ? 255 - k : k)]) == LAYER_OBJ;
        if (sprite)
            for (int d = 2; d <= 32; d += 2)
                for (int dir = -1; dir <= 1; dir += 2)
                {
                    const int y = sy + dir * d;
                    if (y < 0 || y >= 192) continue;
                    if (top.flags[y * 256 + sx] != top.flags[sy * 256 + sx] || ((top.pixels[y * 256 + sx] ^ top.pixels[sy * 256 + sx]) & 0xFFFFFF)) continue;
                    bool clear = true;
                    for (int k = 0; k < 16 && clear; k++)
                        clear = LayerClass(top.flags[y * 256 + (side ? 255 - k : k)]) != LAYER_OBJ;
                    if (!clear) continue;
                    EdgeContinuation c = MergedEdgeContinuation(scene, top, y, side, false);
                    if (c.none()) continue;
                    if (c.pattern && c.row < 0) c.row = y;
                    return c;
                }
    }
    // A figure over a background at the edge (a Gym Leader's arm or cape across the band of HeartGold's and
    // SoulSilver's introductions): the background under it goes on beside the screen, as if the figure ended at the
    // screen's side, where the DS cuts it off. Drawn out from the edge, the figure's own colours were streaks.
    if (!scene.smartEdges && top.edgeUnder && top.flags && top.pixels && (top.edgeUnder[sy * 2 + side] >> 24) &&
        !scene.edgeWindow[side][sy] && LayerClass(top.flags[sy * 256 + sx]) == LAYER_OBJ && MergedEdgeFigure(top, sy, side, sx))
        return { top.edgeUnder[sy * 2 + side] & 0xFFFFFF, 16, 0 };
    // A sprite across the edge of a band that is continued from the next column in (the Fly sky's streaks in
    // HeartGold and SoulSilver, in the outermost column or the next): the row goes on as
    // the nearest band row without a sprite at its edge, where the band goes on both above and below it.
    if (borrow && top.flags && (LayerClass(top.flags[sy * 256 + sx]) == LAYER_3D || LayerClass(top.flags[sy * 256 + sx]) == LAYER_OBJ))
    {
        bool sprite = false;
        for (int k = 0; k < 16 && !sprite; k++)
            sprite = LayerClass(top.flags[sy * 256 + (side ? 255 - k : k)]) == LAYER_OBJ;
        if (sprite)
        {
            EdgeContinuation band[2]; int dist[2] = { 99, 99 };
            for (int dir = -1; dir <= 1; dir += 2)
                for (int d = 1; d <= 8; d++)
                {
                    const int y = sy + dir * d;
                    if (y < 0 || y >= 192) break;
                    bool clear = true;
                    for (int k = 0; k < 16 && clear; k++)
                        clear = LayerClass(top.flags[y * 256 + (side ? 255 - k : k)]) != LAYER_OBJ;
                    if (!clear) continue;
                    const EdgeContinuation c = MergedEdgeContinuation(scene, top, y, side, false);
                    if (!c.none()) { band[dir > 0] = c; dist[dir > 0] = d; }
                    break;
                }
            if (dist[0] < 99 && dist[1] < 99) return band[dist[1] < dist[0]];
        }
    }
    if (scene.edgeWindow[side][sy]) return none;
    const uint8_t cls = LayerClass(top.flags[sy * 256 + sx]);
    // (Not a layer the scene leaves out: that one is not drawn on the screen either.)
    if (cls == LAYER_3D || (cls & scene.items[0].drop)) return none;
    if (scene.suppressIsolatedRightBackdrop && !scene.smartEdges && side == 1 && sx == 255 &&
        cls == LAYER_BACKDROP && MergedIsolatedRightBackdrop(top, sy, scene.isolatedBackdropRows)) return none;
    const EdgeContinuation finished = { top.pixels[sy * 256 + sx] & 0xFFFFFF, 16, 0 };
    if (!scene.smartEdges || !top.edge || !top.edgeBlend || !top.edgeFlat)
    {
        // A sprite goes on only as a fill (a wipe, a flash): a snowflake or a rain drop on the
        // edge column would otherwise become a line to the edge of the view (SoulSilver's snow),
        // and so would a cloud of the field move cut-ins left over the world (MergedEdgeFigure).
        if (cls == LAYER_OBJ && top.pixels && MergedEdgeFigure(top, sy, side, sx)) return none;
        if (cls == LAYER_OBJ)
            for (int k = 1; k < 8; k++)
            {
                const int x = side ? 255 - k : k;
                if (LayerClass(top.flags[sy * 256 + x]) != LAYER_OBJ || ((top.pixels[sy * 256 + x] ^ top.pixels[sy * 256 + sx]) & 0xFFFFFF))
                    return none;
            }
        return finished;
    }
    const uint16_t blend = top.edgeBlend[sy * 2 + side];
    const int eva = blend & 0xFF, evb = blend >> 8;
    if (!(top.edgeFlat[sy * 2 + side] & 1))
    {
        // Not one colour at the edge. A band of one background, not mixed with the world,
        // across the 16 pixels at the edge (the dotted banners with a place's name and the
        // season) goes on as its pattern; anything else (a sprite, a picture) leaves the
        // world showing.
        const uint8_t flag = top.flags[sy * 256 + sx];
        if (evb != 0 || (top.edgeFlat[sy * 2 + side] & 2) || !(cls & 0x0F)) return none;
        // A frame edge or advance arrow can occupy one background just like a tiled
        // banner. Repeat only when the next inward tile actually has the same pattern
        // (otherwise Platinum's frame 18 grows extra borders and arrows in the margins), or
        // when the edge tile repeats within itself (MergedEdgePeriodic).
        auto tiled = [&](int y) {
            bool inner = true;
            for (int k = 0; k < 16; k++)
            {
                const int x = side ? 255 - k : k;
                const int in = side ? x - 16 : x + 16;
                if (top.flags[y * 256 + x] != flag || scene.items[0].Skips(x, y)) return false;
                if (top.flags[y * 256 + in] != flag || scene.items[0].Skips(in, y) ||
                    ((top.pixels[y * 256 + x] ^ top.pixels[y * 256 + in]) & 0xFFFFFF)) inner = false;
            }
            return inner || MergedEdgePeriodic(top, y, side);
        };
        const int row = tiled(sy) ? sy : -1;
        if (row < 0) return none;
        EdgeContinuation p = finished;
        p.pattern = true;
        p.row = row;
        return p;
    }
    // Not mixed with the 3D world: as the screen shows it (with any fade or brightening).
    if (evb == 0) return finished;
    return { top.edge[sy * 2 + side] & 0xFFFFFF, eva, evb };
}

// Whether row sy of the top screen is nothing but black backdrop across its whole width: the 3D
// layer is switched off there, as a door's wipe does while it opens or closes. The widescreen
// world, which knows nothing of that, would show through the whole row (the 4:3 middle appeared
// at once while the sides were still being wiped), so the row is black across the view.
inline bool MergedBlankRow(const ScreenImage& top, int sy)
{
    if (!top.flags || !top.pixels || sy < 0 || sy >= 192) return false;
    for (int x = 0; x < 256; x++)
        if (LayerClass(top.flags[sy * 256 + x]) != LAYER_BACKDROP || (top.pixels[sy * 256 + x] & 0xFFFFFF)) return false;
    return true;
}

inline bool MergedBackdropGap(const Scene& scene, const ScreenImage& top, const WideImage& wide, int y, int x, int side,
    const EdgeContinuation& edge)
{
    return scene.keepWideOverBackdrop && !scene.smartEdges && !scene.narrow && !wide.held && !wide.placed &&
        wide.transparentRear && !(wide.fadeMode && wide.fade) && top.edgeFlat && top.edgeBlend &&
        (top.edgeFlat[y * 2 + side] & melonDS::SsrEdge3DGap) && top.edgeBlend[y * 2 + side] == 16 &&
        top.flags[y * 256 + x] == LAYER_BACKDROP && !edge.pattern && edge.eva == 16 && edge.evb == 0;
}

// Test only raw GPU pixels. The world upload can fill genuine holes, and the screen can
// sample either adjacent row when the DS's integer scanlines do not scale evenly.
class MergedWingCoverage
{
public:
    MergedWingCoverage(const WideImage& wide, const MergedView& view, int outW, int outH, int y, bool smooth)
        : Wide(wide), Smooth(smooth)
    {
        MergedViewColumns(outW, outH, ViewLeft, ViewRight);
        ScaleX = static_cast<float>(Wide.w) / (ViewRight - ViewLeft);
        const float scaleY = static_cast<float>(Wide.h) / outH;
        FirstY = std::clamp(static_cast<int>(std::floor((view.originY + y * view.unit - 1) * scaleY - 0.5f)), 0, Wide.h - 1);
        LastY = std::clamp(static_cast<int>(std::ceil((view.originY + (y + 1) * view.unit + 1) * scaleY + 0.5f)), 0, Wide.h - 1);
    }

    bool Opaque(int x) const
    {
        if (x < ViewLeft || x >= ViewRight) return false;
        const float at = (x - ViewLeft) * ScaleX;
        const float center = at + 0.5f * ScaleX;
        const int cpu = static_cast<int>(at);
        const int gpu = static_cast<int>(std::floor(center - (Smooth ? 0.5f : 0.0f)));
        const int firstX = std::max(0, std::min(cpu, gpu));
        const int lastX = std::min(Wide.w - 1, std::max(cpu, gpu + Smooth));
        for (int y = FirstY; y <= LastY; ++y)
            for (int sx = firstX; sx <= lastX; ++sx)
                if ((Wide.pixels[(size_t)y * Wide.w + sx] >> 24) != 255) return false;
        return true;
    }

private:
    const WideImage& Wide;
    const bool Smooth;
    int ViewLeft, ViewRight, FirstY, LastY;
    float ScaleX;
};

// Whether the weather's particles are repeated beside the top screen in row sy (see
// Scene::weatherObj): only where neither side continues 2D.
inline bool MergedWeatherRow(const Scene& scene, const ScreenImage& top, int sy)
{
    return MergedEdgeContinuation(scene, top, sy, 0).none() && MergedEdgeContinuation(scene, top, sy, 1).none();
}

// Separate sprites in the outer columns, rather than one tall shape such as the player or a
// follower, are a particle weather (snow, rain, sand). HeartGold and SoulSilver name no
// weather function, unlike Platinum and the Black games, so the picture is what says to
// repeat those sprites beside the screen.
inline bool MergedParticleWeather(const ScreenImage& top)
{
    if (!top.flags) return false;
    int runs = 0;
    for (int side = 0; side < 2; side++)
    {
        bool prev = false;
        for (int y = 0; y < 192; y++)
        {
            bool obj = false;
            for (int k = 0; k < 16 && !obj; k++)
            {
                const int x = side ? 255 - k : k;
                if (LayerClass(top.flags[y * 256 + x]) == LAYER_OBJ) obj = true;
            }
            if (obj && !prev) runs++;
            prev = obj;
        }
    }
    return runs >= 4;
}

// The world held beside a still picture of it (WideImage::held), moved and faded as the game moves and fades
// the picture. Black 2 zooms into its snapshot of the street as the player walks through a door (the
// snapshot's background scaled: texel = (ref + (a b; c d) * pixel) / 256, 8.8 fixed point) and then fades it
// (eva / 16) into the room behind (evb / 16 of the live world): beside the screen the street stood still while
// the screen zoomed, and stayed after the room had come in. The picture's texel (tx, ty) is the base pixel it
// was taken from; the held world covers the view's width at the screen's 192 rows. nullptr: nothing to change
// (the picture neither moved nor blended), the held world is used as it is.
inline const uint32_t* MergedHeldWorldFollow(const WideImage& held, const WideImage& live, int a, int b, int c, int d,
    int refX, int refY, int eva, int evb, std::vector<uint32_t>& out)
{
    if (!held.pixels || held.placed || held.w <= 0 || held.h <= 0) return nullptr;
    const bool moved = a != 256 || b != 0 || c != 0 || d != 256 || refX != 0 || refY != 0;
    const bool blended = evb > 0 && live.pixels && !live.placed && live.w == held.w && live.h == held.h;
    if (!moved && !blended) return nullptr;
    eva = std::clamp(eva, 0, 16);
    evb = std::clamp(evb, 0, 16);
    out.resize((size_t)held.w * held.h);
    const float k = 192.0f / held.h;               // base pixels per pixel of the held world
    const float left = 128 - 0.5f * held.w * k;    // the base x of its left edge
    for (int wy = 0; wy < held.h; wy++)
    {
        const float by = (wy + 0.5f) * k - 0.5f;
        const uint32_t* h = held.pixels + (size_t)wy * held.w;
        const uint32_t* l = blended ? live.pixels + (size_t)wy * held.w : nullptr;
        uint32_t* o = out.data() + (size_t)wy * held.w;
        // (The texel along the row: a step of a * k / 256 for each pixel to the right.)
        float tx = (refX + a * (left + 0.5f * k - 0.5f) + b * by) / 256.0f;
        float ty = (refY + c * (left + 0.5f * k - 0.5f) + d * by) / 256.0f;
        const float dtx = a * k / 256.0f, dty = c * k / 256.0f;
        for (int wx = 0; wx < held.w; wx++, tx += dtx, ty += dty)
        {
            uint32_t t = h[wx];
            if (moved)
            {
                const int sx = (int)std::floor((tx + 0.5f - left) / k), sy = (int)std::floor((ty + 0.5f) / k);
                t = sx >= 0 && sx < held.w && sy >= 0 && sy < held.h ? held.pixels[(size_t)sy * held.w + sx] : 0;
            }
            if (blended)
            {
                const uint32_t w = l[wx];
                const uint32_t tc = t >> 24 ? t : 0, wc = w >> 24 ? w : 0;
                uint32_t mix = (t | w) & 0xFF000000u;
                for (int shift = 0; shift < 24; shift += 8)
                    mix |= (uint32_t)std::min(255u, (((tc >> shift) & 0xFF) * eva + ((wc >> shift) & 0xFF) * evb) / 16) << shift;
                t = mix;
            }
            o[wx] = t;
        }
    }
    return out.data();
}

// Whether the held world (WideImage::held) is of the scene the still picture on the top screen shows: the
// screen's outer columns match it on at least half the rows (a band across them aside). Once it matches, it
// stays so for that picture, so the sides don't flicker through a flash. (Where the screen's column is 3D, a
// flash or a band the 3D draws, it is no part of the picture, and is not compared: MergedHeldWorldSides.)
inline bool MergedHeldWorld(const WideImage& wide, const ScreenImage& top, int outW, int outH)
{
    if (!wide.held || !wide.pixels || wide.placed || wide.w <= 0 || wide.h <= 0 || !top.pixels || outH <= 0) return false;
    static int lastHeld = 0;
    static bool lastOK = false;
    if (wide.held == lastHeld && lastOK) return true;
    const MergedView v = MergedMakeView(outW, outH);
    int rows = 0, same = 0;
    for (int sy = 2; sy < 192; sy += 4)
    {
        const int wy = std::clamp((int)((v.originY + (sy + 0.5f) * v.unit) * wide.h / outH), 0, wide.h - 1);
        for (int side = 0; side < 2; side++)
        {
            const int sx = side ? 252 : 3;
            if (top.flags && LayerClass(top.flags[sy * 256 + sx]) == LAYER_3D) continue;
            const int wx = std::clamp((int)MergedWideX(v.originX + (sx + 0.5f) * v.unit, wide.w, outW, outH), 0, wide.w - 1);
            const uint32_t a = top.pixels[sy * 256 + sx], b = wide.pixels[(size_t)wy * wide.w + wx];
            rows++;
            if (!(b >> 24)) continue;
            const int d = std::abs((int)((a >> 16) & 0xFF) - (int)((b >> 16) & 0xFF)) + std::abs((int)((a >> 8) & 0xFF) - (int)((b >> 8) & 0xFF))
                + std::abs((int)(a & 0xFF) - (int)(b & 0xFF));
            same += d < 72;
        }
    }
    lastHeld = wide.held;
    lastOK = rows > 0 && same * 2 >= rows;
    return lastOK;
}

// Beside a still picture of the world that the game shows darkened or washed out, with 3D drawn over it: Black 2's
// trainer cut-ins (a gym leader's VS band, Boundless Black 2's Team Plasma) take the room or street as a picture
// (2D), darken it, and draw the band and the names over it in 3D; its badge shows the badge, its glow and rings in
// 3D over a picture of the field. The held world `held` (as it is to be shown beside the picture) is darkened or
// washed out as the picture is, by the same share for all three colours (measured at the screen's outer columns
// where the picture reaches them), kept when the held world so changed matches the picture there (as
// MergedHeldWorld finds a match). With `liveOver` (the 3D layer in front of the picture), the 3D drawn now (`live`,
// the same size) lies over it beside the screen as it does on it: opaque where it is opaque (the band, across the
// whole view), blended where it is see-through (a cut-in's sparks, the badge's rings), the held world where it
// draws nothing. Without this the held world didn't match the darkened picture, and the bars beside it were the
// picture's edges blurred down the rows: the band's red and yellow ran down the sides.
// Returns the pixels to show instead of `held`'s (in `out`), or null where nothing changes.
inline const uint32_t* MergedHeldWorldSides(const WideImage& held, const WideImage& live, const ScreenImage& top, bool liveOver,
    int outW, int outH, std::vector<uint32_t>& out)
{
    if (!held.pixels || held.placed || held.w <= 0 || held.h <= 0 || !top.pixels || !top.flags || outW <= 0 || outH <= 0) return nullptr;
    const bool haveLive = live.pixels && !live.placed && live.w == held.w && live.h == held.h;
    const MergedView v = MergedMakeView(outW, outH);
    auto worldY = [&](int sy) { return std::clamp((int)((v.originY + (sy + 0.5f) * v.unit) * held.h / outH), 0, held.h - 1); };
    auto worldX = [&](int sx) { return std::clamp((int)MergedWideX(v.originX + (sx + 0.5f) * v.unit, held.w, outW, outH), 0, held.w - 1); };
    // The picture's pixels against the held world's, 3 columns in from each edge, every 4th row.
    uint32_t a[96], b[96];
    int n = 0;
    double sumA = 0, sumB = 0;
    for (int y = 2; y < 192; y += 4)
        for (int side = 0; side < 2; side++)
        {
            const int x = side ? 252 : 3;
            if (LayerClass(top.flags[y * 256 + x]) == LAYER_3D) continue;
            const uint32_t w = held.pixels[(size_t)worldY(y) * held.w + worldX(x)];
            if (!(w >> 24)) continue;
            a[n] = top.pixels[y * 256 + x];
            b[n] = w;
            for (int sh = 0; sh <= 16; sh += 8)
            {
                sumA += (a[n] >> sh) & 0xFF;
                sumB += (b[n] >> sh) & 0xFF;
            }
            n++;
        }
    // Darkened (each colour a share f of the way to black) where the picture is darker on the whole, else washed
    // out (each colour a share f of the way to white), as the game does either; f from the means (a fit of each
    // pixel would come out flatter than it is wherever the two don't line up exactly, a door's picture as it
    // zooms). Kept when it changes the world clearly, f 0.15 or more, and the world so changed matches the
    // picture on at least half these rows.
    int lut[256];
    bool change = false;
    if (n >= 8 && sumB > 0)
    {
        const double meanA = sumA / (n * 3.0), meanB = sumB / (n * 3.0);
        const double f = meanA < meanB ? 1 - meanA / meanB : meanB < 255 ? (meanA - meanB) / (255 - meanB) : 0;
        if (f >= 0.15 && f <= 0.9)
        {
            for (int i = 0; i < 256; i++)
                lut[i] = std::clamp((int)std::lround(meanA < meanB ? i * (1 - f) : i + (255 - i) * f), 0, 255);
            int same = 0;
            for (int i = 0; i < n; i++)
            {
                int d = 0;
                for (int sh = 0; sh <= 16; sh += 8) d += std::abs((int)((a[i] >> sh) & 0xFF) - lut[(b[i] >> sh) & 0xFF]);
                same += d < 48;
            }
            change = same * 2 >= n;
        }
    }
    const bool over = liveOver && haveLive;
    if (!change && !over) return nullptr;
    // (The 3D only beside the screen: the screen covers the rest.)
    const int left = worldX(0), right = worldX(255);
    out.resize((size_t)held.w * held.h);
    for (int wy = 0; wy < held.h; wy++)
    {
        const uint32_t* hrow = held.pixels + (size_t)wy * held.w;
        const uint32_t* lrow = over ? live.pixels + (size_t)wy * held.w : nullptr;
        uint32_t* o = out.data() + (size_t)wy * held.w;
        for (int x = 0; x < held.w; x++)
        {
            uint32_t c = hrow[x];
            if (change)
                c = (c & 0xFF000000u) | (uint32_t)lut[(c >> 16) & 0xFF] << 16 | (uint32_t)lut[(c >> 8) & 0xFF] << 8 | (uint32_t)lut[c & 0xFF];
            if (lrow && (x < left || x > right))
            {
                const uint32_t l = lrow[x], al = l >> 24;
                if (al == 0xFF)
                    c = l;
                else if (al)
                {
                    uint32_t mixed = std::max(c >> 24, al) << 24;
                    for (int sh = 0; sh <= 16; sh += 8)
                        mixed |= ((((l >> sh) & 0xFF) * al + ((c >> sh) & 0xFF) * (255 - al) + 127) / 255) << sh;
                    c = mixed;
                }
            }
            o[x] = c;
        }
    }
    return out.data();
}

// A pixel of the wide world with the game's fade (WideImage::fadeMode, fade); black where nothing was drawn.
inline uint32_t MergedWorldPixel(uint32_t c, const WideImage& wide)
{
    if (!(c >> 24)) c = 0;
    const int f = wide.fade, mode = wide.fadeMode;
    if (!mode || !f) return 0xFF000000 | c;
    uint32_t r = (c >> 16) & 0xFF, g = (c >> 8) & 0xFF, b = c & 0xFF;
    if (mode == 1) { r += (255 - r) * f / 16; g += (255 - g) * f / 16; b += (255 - b) * f / 16; }
    else { r = r * (16 - f) / 16; g = g * (16 - f) / 16; b = b * (16 - f) / 16; }
    return 0xFF000000 | (r << 16) | (g << 8) | b;
}

inline void MergedNarrowBands(const Scene& scene, const ScreenImage& top, uint32_t left[192], uint32_t right[192])
{
    // (The band and the picture are one bitmap in these games, so the band's rows are told by their colour: the
    // 16 pixels nearest each edge mostly one colour (the streaks crossing it aside), on both sides, in runs that
    // together, with gaps of up to 8 rows between them, make 24 rows or more. Each row goes on in its most common
    // colour at that edge. Flat scenery at one side only (a pavement in the picture) keeps its bar.)
    if (!scene.wide || !top.pixels) return;
    bool flat[192]; uint32_t colour[2][192];
    for (int y = 0; y < 192; y++)
    {
        const uint32_t* row = top.pixels + y * 256;
        flat[y] = true;
        for (int side = 0; side < 2; side++)
        {
            uint32_t best = 0; int bestN = 0;
            for (int i = 1; i < 17; i++)
            {
                const uint32_t c = row[side ? 255 - i : i] & 0xFFFFFF;
                int n = 0;
                for (int k = 1; k < 17; k++) n += (row[side ? 255 - k : k] & 0xFFFFFF) == c;
                if (n > bestN) { bestN = n; best = c; }
            }
            flat[y] = flat[y] && bestN >= 11;
            colour[side][y] = best;
        }
    }
    for (int y = 0; y < 192;)
    {
        if (!flat[y]) { y++; continue; }
        const int first = y;
        int last = y;
        for (int gap = 0; y < 192 && gap <= 8; y++)
        {
            if (flat[y]) { last = y; gap = 0; }
            else gap++;
        }
        y = last + 1;
        if (last - first + 1 < 24) continue;
        for (int side = 0; side < 2; side++)
        {
            uint32_t c = colour[side][first];
            for (int r = first; r <= last; r++)
            {
                if (flat[r]) c = colour[side][r];
                (side ? right : left)[r] = 0xFF000000u | c;
            }
        }
    }
}

// Whether a picture in a bitmap background (not a fill, not blended with the world) reaches a
// third or more of the top screen's left or right edge: the Surf and Fly cut-ins show a
// snapshot of the world that way, which no continuation beside the screen would match.
// (Tiled backgrounds, such as the sea beside a bridge, are scenery, not snapshots.)
// under3D: a bitmap background is under the 3D layer and blended with it (main.cpp), so that where the 3D is
// translucent the picture shows through it; an edge pixel of translucent 3D counts as the picture's too.
// Heartfelt Gold's Elite Four introductions darken their snapshot of the world so.
// In SoulSilver, HeartGold and the hacks made from them (no smartEdges), a picture in tiles covering the whole
// screen with no 3D anywhere on it counts too, as the one Heartfelt Gold shows on entering Viridian Forest: its
// rows' edges, a background that is not one colour across the 8 outer pixels, had become streaks. fading: such a
// picture was there a moment ago (main.cpp); while it fades into the world, blended with it, it still counts.
// Rows where see-through 3D lies over the picture, blended with it, count too (edgeFlat's SsrEdgeSeeThrough), and
// with `stay` (the view 4:3 for such a picture already) rows of one colour of it: Black 2's badge shows its glow
// and rings over a picture of the field, dark in Driftveil's gym, and the view went wide and back whenever a ring
// crossed the screen's edges (PR #281).
inline bool MergedEdgesArePicture(const Scene& scene, const ScreenImage screens[2], bool under3D = false, bool fading = false,
                                  bool stay = false)
{
    if (scene.items.empty() || scene.items[0].screen < 0) return false;
    const ScreenImage& top = screens[scene.items[0].screen];
    if (!top.flags || !top.edgeBlend || !top.edgeFlat) return false;
    bool tiled = !scene.smartEdges;
    for (int i = 0; i < 256 * 192 && tiled; i++) tiled = LayerClass(top.flags[i]) != LAYER_3D;
    for (int side = 0; side < 2; side++)
    {
        int rows = 0;
        for (int y = 0; y < 192; y++)
        {
            const uint8_t flag = top.flags[y * 256 + (side ? 255 : 0)], cls = LayerClass(flag);
            const uint8_t raw = top.edgeFlat[y * 2 + side];
            const uint8_t flat = raw & 3; // (bit 2: SsrEdge3DGap, PR #287; bit 3: SsrEdgeSeeThrough, PR #281)
            if (scene.items[0].Skips(side ? 255 : 0, y)) continue;
            // (A 3D pixel's flag holds its alpha, 0 to 31.)
            if (under3D && cls == LAYER_3D && (flag & 0x1F) < 31) rows++;
            else if (cls == LAYER_3D && (raw & melonDS::SsrEdgeSeeThrough)) rows++;
            else if (cls != LAYER_3D && !(cls & scene.items[0].drop) && (!(top.edgeBlend[y * 2 + side] >> 8) || (tiled && fading)) &&
                     (flat == 2 || (stay && flat == 3) || (tiled && (cls & 0x0F) && !(flat & 1))))
                rows++;
        }
        if (rows >= 64) return true;
    }
    return false;
}

inline Element FullScreen(int screen)
{
    return { screen, 0, 0, 256, 192, 0, 0, 1.0f, 0, 255, true };
}

inline Element Crop(int screen, int sx, int sy, int sw, int sh)
{
    return { screen, sx, sy, sw, sh, 0, 0, 1.0f, 0, 255, false };
}

// The bottom screen on a display of its own (a dual-screen handheld's second display, DUAL SCREEN WIDE):
// the merged view is the top screen alone, as a DS's top screen is. A scene with any piece of the
// bottom screen, or of a picture made from it (the Pokedex's covers and pages, the kept tab), becomes
// the top screen at full height, the widened world still beside it where the scene had one. Menus
// such as Black 2's Bag and Summary then no longer split the view into both screens, shrink the
// touch screen into a corner or show it alone (#340). True if the scene was changed.
inline bool MergedTopScreenOnly(Scene& scene)
{
    if (std::none_of(scene.items.begin(), scene.items.end(), [](const Element& e) { return e.screen >= 1; }))
        return false;
    scene.items = { FullScreen(0) };
    if (!scene.wide) scene.softBars = true;
    if (scene.bgScreen >= 1) scene.bgScreen = -1;
    for (int s = 0; s < 2; s++)
    {
        scene.extraRows[s] = 0;
        scene.redrawSkip[s] = -1;
        scene.redrawUnscroll[s] = -1;
    }
    scene.black2MegaShown = false;
    return true;
}

// A battle's question ("Use next Pokemon?") stays at full size on the top screen. The two
// answers from the touch screen sit at the right end of the message bar, under the text,
// so nothing covers the battle or the question.
inline Scene BattleChoiceScene(float viewWidth)
{
    Scene sc;
    sc.name = "battle-choice";
    sc.wide = viewWidth >= 300;
    sc.smartEdges = true;
    sc.items = { FullScreen(0) };
    const float right = 128 + viewWidth / 2 - 4;    // the bar's right end
    const float room = right - 170;                 // the question's text ends near x 166
    const float k = std::max(0.3f, std::min(0.42f, room / 252));
    const float h = 47 * k, gap = 2;
    float y = 148 + (41 - (2 * h + gap)) / 2;       // the bar: rows 147 to 189
    for (int top : { 33, 80 })                      // SWITCH POKEMON, then KEEP BATTLING
    {
        Element b = Crop(1, 2, top, 252, 47); // with the red cursor brackets
        b.scale = k;
        b.dx = right - 252 * k;
        b.dy = y;
        sc.items.push_back(b);
        y += h + gap;
    }
    return sc;
}

// Whether the top screen of a Black 2 Pokedex entry shows more than its page's grid. On INFO and AREA it is
// the grid alone (two colours over rows 24-139), and the entry shows the touch screen by itself; on CRY it
// has the Pokemon and its name (Boundless Black 2's FORMS, its forms), which that left out.
inline bool DexTopHasContent(const ScreenImage& top)
{
    if (!top.pixels) return false;
    uint32_t colour[8] = {};
    int count[8] = {}, kinds = 0, total = 0, rest = 0;
    for (int y = 24; y < 140; y += 2)
        for (int x = 8; x < 248; x += 2)
        {
            const uint32_t c = top.pixels[y * 256 + x] & 0xFFFFFF;
            total++;
            int i = 0;
            while (i < kinds && colour[i] != c) i++;
            if (i < kinds) count[i]++;
            else if (kinds < 8) { colour[kinds] = c; count[kinds++] = 1; }
            else rest++;
        }
    std::sort(count, count + kinds, [](int a, int b) { return a > b; });
    const int grid = count[0] + (kinds > 1 ? count[1] : 0);
    return total > 0 && grid * 100 < total * 97;
}

// Black and Black 2's Bag: the touch screen alone while browsing the pockets; once an item is
// chosen (its card on the top screen), both screens side by side.
inline Scene BagScene(float viewWidth, const ScreenImage* screens)
{
    const float viewLeft = 128 - viewWidth / 2, viewRight = 128 + viewWidth / 2;
    int text = 0;
    if (screens && screens[0].pixels)
        for (int y = 28; y < 152; y += 2)
            for (int x = 8; x < 248; x += 2)
            {
                const uint32_t c = screens[0].pixels[y * 256 + x];
                text += ((c >> 16) & 0xFF) > 200 && ((c >> 8) & 0xFF) > 200 && (c & 0xFF) > 200;
            }
    Scene sc;
    sc.name = "bag";
    Element list = FullScreen(1);
    sc.items = { list };
    if (text >= 12)
    {
        // An item chosen: both screens side by side, as the DS shows them (the card on the
        // top screen, the message and the choices on the touch screen), so that neither covers
        // the other; the rest of the view in the card's own blue.
        const float k = std::min(1.0f, viewWidth / 512);
        Element top = Crop(0, 0, 0, 256, 192), touch = Crop(1, 0, 0, 256, 192);
        top.scale = touch.scale = k;
        top.dx = 128 - 256 * k;
        touch.dx = 128;
        top.dy = touch.dy = 96 - 96 * k;
        top.crisp = touch.crisp = k == 1.0f;
        sc.name = "bag";
        sc.items = { top, touch };
        const uint32_t blue = screens && screens[0].pixels ? screens[0].pixels[100 * 256 + 4] & 0xFFFFFF : 0x103070;
        sc.items.insert(sc.items.begin(), FillRect(viewLeft - 1, -1, (int)std::ceil(viewWidth) + 3, 194, blue));
        return sc;
    }
    sc.bgScreen = 1;
    sc.bgX = 2;
    sc.bgY = 2;
    return sc;
}

// Arranges crops as one column (or one row), scaled together to fill the view.
// Black and Black 2's save screen (SAVE in the X menu): the question, YES / NO, the card of the
// saved game and the progress of the save are all on the touch screen, laid out alike in both
// games. Added to a scene of the overworld: the touch screen's message box (y 2-45) at full size
// along the bottom of the view, where the games' other messages are, and the rest of the touch
// screen (y 46-191: the card, YES / NO over its upper right corner, then when the game was last
// saved or the progress of the save) as a panel in the upper right corner. Each only while it is
// there: the card once its white row of Pokemon is drawn (not over the black of the screen
// before it), the box while it is white inside at its left and right ends, where no text goes
// (at the start and between the question and the save the games have a heading there instead).
inline void SaveScreenPieces(Scene& sc, bool wideView, float viewRight, const ScreenImage* screens)
{
    if (!screens || !screens[1].pixels) return;
    auto lum = [&](int x, int y) {
        const uint32_t c = screens[1].pixels[y * 256 + x];
        return (((c >> 16) & 0xFF) + ((c >> 8) & 0xFF) + (c & 0xFF)) / 3;
    };
    if (lum(20, 108) > 200)
    {
        const float scale = 0.6f, pad = 2;
        Element panel = Crop(1, 0, 46, 256, 146);
        panel.scale = scale;
        panel.dx = (wideView ? viewRight : 256.0f) - 256 * scale - pad - 2;
        // (Below the top of the view, where a phone's touch R button and the FPS counter are: at the
        // very top they covered YES, which could not be touched there. 36 to 124, above the box at 148.)
        panel.dy = 36;
        panel.border = true;
        panel.crisp = true;
        sc.items.push_back(panel);
    }
    if (lum(5, 24) > 230 && lum(250, 24) > 230)
    {
        Element box = Crop(1, 0, 2, 256, 44);
        box.dy = 192 - 44;
        box.crisp = true;
        sc.items.push_back(box);
    }
}

// Boundless Black 2's DexNav search (its key item: a Pokemon hidden in the grass or water near the
// player, found by creeping up on it): the touch screen says what is being searched for instead of
// the C-Gear, on dark greys (0x181818 along the top and the bottom, 0x303030 between, the Pokemon's
// box outlined in 0xCBCBCB at x 4): the place and the search level (rows 0-14), the Pokemon, its
// level, its chain and an egg move (its box, rows 17-87), its potential, held item and ability (rows
// 105-143) and the steps left (rows 168-191). Added to a scene of the overworld: those four strips,
// one under the other, as a panel in the upper right corner, as the save screen's card is.
inline bool DexNavSearchShown(const ScreenImage& touch)
{
    if (!touch.pixels) return false;
    auto at = [&](int x, int y) { return touch.pixels[y * 256 + x] & 0xFFFFFF; };
    return at(0, 0) == 0x181818 && at(255, 0) == 0x181818 && at(0, 14) == 0x181818 && at(255, 14) == 0x181818 &&
           at(0, 16) == 0x303030 && at(255, 16) == 0x303030 && at(4, 20) == 0xCBCBCB && at(4, 79) == 0xCBCBCB &&
           at(0, 185) == 0x181818 && at(255, 191) == 0x181818;
}
inline void DexNavSearchPieces(Scene& sc, bool wideView, float viewRight, const ScreenImage* screens)
{
    if (!screens || !DexNavSearchShown(screens[1])) return;
    static const int strips[4][2] = { { 0, 15 }, { 15, 75 }, { 102, 44 }, { 167, 25 } };
    const float scale = wideView ? 0.4f : 0.34f, pad = 2;
    float h = 0;
    for (const auto& strip : strips) h += strip[1] * scale;
    const float x = (wideView ? viewRight : 256.0f) - 256 * scale - pad - 2;
    float y = pad + 2;
    // (One frame around them all, in the panel's own dark.)
    Element frame = FillRect(x, y, (int)std::ceil(256 * scale), (int)std::ceil(h), 0x181818);
    frame.border = true;
    sc.items.push_back(frame);
    for (const auto& strip : strips)
    {
        Element e = Crop(1, 0, strip[0], 256, strip[1]);
        e.scale = scale;
        e.dx = x;
        e.dy = y;
        sc.items.push_back(e);
        y += strip[1] * scale;
    }
}

// A screen played on the touch screen: the touch screen at the full height of the view on its
// right, the top screen smaller in the room left of it (on a 4:3 view, the touch screen alone).
inline Scene TouchLargeScene(float viewWidth, const char* name)
{
    const float left = 128 - viewWidth / 2, right = 128 + viewWidth / 2, gap = 4;
    Scene sc;
    sc.name = name;
    Element touch = Crop(1, 0, 0, 256, 192);
    touch.scale = 1;
    touch.dx = right - 256;
    touch.dy = 0;
    touch.crisp = true;
    const float topScale = std::min(1.0f, (right - 256 - left - 2 * gap) / 256);
    if (topScale >= 0.25f)
    {
        Element topEl = Crop(0, 0, 0, 256, 192);
        topEl.scale = topScale;
        topEl.dx = left + gap + (right - 256 - left - 2 * gap - 256 * topScale) / 2;
        topEl.dy = (192 - 192 * topScale) / 2;
        sc.items.push_back(topEl);
    }
    else
        touch.dx = 0; // (the touch screen alone, in the middle)
    sc.items.push_back(touch);
    return sc;
}

inline Scene Stack(const char* name, std::vector<Element> crops, bool horizontal, float viewWidth)
{
    float w = 0, h = 0;
    for (const Element& e : crops)
    {
        if (horizontal)
        {
            w += e.sw;
            if (e.sh > h) h = (float)e.sh;
        }
        else
        {
            h += e.sh;
            if (e.sw > w) w = (float)e.sw;
        }
    }
    float scale = 192.0f / h;
    if (viewWidth / w < scale) scale = viewWidth / w;
    float x = 128 - w * scale / 2, y = 96 - h * scale / 2;
    Scene sc;
    sc.name = name;
    for (Element e : crops)
    {
        e.scale = scale;
        if (horizontal)
        {
            e.dx = x;
            e.dy = y + (h - e.sh) * scale / 2;
            x += e.sw * scale;
        }
        else
        {
            e.dx = x + (w - e.sw) * scale / 2;
            e.dy = y;
            y += e.sh * scale;
        }
        e.crisp = scale == 1.0f;
        sc.items.push_back(e);
    }
    return sc;
}

// A Pokestar Studios shoot's choice of lines (Black 2 and White 2): two to four of them in speech
// bubbles down the whole touch screen (rows 8-39, 48-79, 88-119 and 128-159 with four), answering
// what was just said in the top screen's message box (rows 147-189). The box above the bubbles, both at one scale, as a
// name is entered below its question: every bubble whole, not the two pieces of the touch screen
// a battle's question has (BattleChoiceScene).
inline Scene StudioLinesScene(float viewWidth)
{
    return Stack("studio-lines", { Crop(0, 0, 147, 256, 43), Crop(1, 0, 0, 256, 192) }, false, viewWidth);
}

// A menu made of a few pieces of the screens (a list, a card) laid out side by side across the
// whole view, on a plain colour: every piece at one scale, as large as fits the view's width and
// height with the given gap between pieces and margin around them, their tops level, the group
// in the middle. Each piece's drop names the layer behind it on its screen (the game's
// decoration), which is left out, so the pieces stand on the plain colour whole and with clean
// edges instead of cut out of a picture. Text and outlines are drawn with nearest pixels.
inline Scene CleanMenu(const char* name, std::vector<Element> pieces, float viewWidth, uint32_t fill,
    float gap = 8, float margin = 8)
{
    float w = gap * (pieces.empty() ? 0 : pieces.size() - 1), h = 0;
    for (const Element& e : pieces)
    {
        w += e.sw;
        h = std::max(h, (float)e.sh);
    }
    const float room = viewWidth - 2 * margin;
    float scale = std::min((room - gap * (pieces.size() - 1)) / (w - gap * (pieces.size() - 1)),
                           (192.0f - 2 * margin) / h);
    float x = 128 - (w - gap * (pieces.size() - 1)) * scale / 2 - gap * (pieces.size() - 1) / 2;
    const float y = 96 - h * scale / 2;
    Scene sc;
    sc.name = name;
    sc.items.push_back(FillRect(128 - viewWidth / 2 - 1, -1, (int)viewWidth + 3, 194, fill));
    for (Element e : pieces)
    {
        e.scale = scale;
        e.dx = x;
        e.dy = y;
        e.crisp = true;
        x += e.sw * scale + gap;
        sc.items.push_back(e);
    }
    return sc;
}

// Puts a smaller side panel to the left of a main piece, sized so that together they fill
// the width of a wide view; on a view too narrow for that, stacks the panel above instead.
inline Scene SideBySide(const char* name, Element side, Element mainEl, float viewWidth)
{
    if (viewWidth < 300) return Stack(name, { side, mainEl }, false, viewWidth);
    // The side panel is drawn at 0.7 of the main piece's scale unless there is room for more.
    float sm = viewWidth / (mainEl.sw + 0.7f * side.sw);
    if (192.0f / mainEl.sh < sm) sm = 192.0f / mainEl.sh;
    float ss = (viewWidth - mainEl.sw * sm) / side.sw;
    if (ss > sm) ss = sm;
    float x = 128 - (side.sw * ss + mainEl.sw * sm) / 2;
    side.scale = ss;
    side.dx = x;
    side.dy = 96 - side.sh * ss / 2;
    side.crisp = false;
    mainEl.scale = sm;
    mainEl.dx = x + side.sw * ss;
    mainEl.dy = 96 - mainEl.sh * sm / 2;
    mainEl.crisp = sm == 1.0f;
    Scene sc;
    sc.name = name;
    sc.items = { side, mainEl };
    return sc;
}

// Builds an overlay from whatever is left of a screen once the given layers are
// dropped: finds the bounding box of the remaining pixels (ignoring the corner at and
// beyond cutX, cutY), scales
// it down if it is larger than maxW x maxH, and puts it where it hides the fewest
// pixels of the `protect` layers on the screen underneath. Returns false if nothing
// is left to draw.
inline bool SmartOverlay(const ScreenImage screens[2], int screen, int cutX, int cutY, uint8_t drop,
    float maxW, float maxH, uint8_t protect, uint8_t alpha, Element& out)
{
    const uint8_t* flags = screens[screen].flags;
    if (!flags) return false;
    int x0 = 256, y0 = 192, x1 = -1, y1 = -1;
    for (int y = 0; y < 192; y++)
        for (int x = 0; x < 256; x++)
            if (!(x >= cutX && y >= cutY) && !(LayerClass(flags[y * 256 + x]) & drop))
            {
                if (x < x0) x0 = x;
                if (x > x1) x1 = x;
                if (y < y0) y0 = y;
                if (y > y1) y1 = y;
            }
    if (x1 < x0 || y1 < y0) return false;
    // Snap outwards to a coarse grid so small animations do not move the overlay.
    x0 &= ~7;
    y0 &= ~7;
    x1 = (x1 | 7) < 255 ? (x1 | 7) : 255;
    y1 = (y1 | 7) < 191 ? (y1 | 7) : 191;
    int sw = x1 - x0 + 1, sh = y1 - y0 + 1;

    float fit = 1.0f;
    if (maxW / sw < fit) fit = maxW / sw;
    if (maxH / sh < fit) fit = maxH / sh;

    // Candidate anchors: a 3x3 grid, scored by how much protected content they cover.
    // If every position at full size hides a lot, smaller sizes are tried as well.
    const uint8_t* under = screens[1 - screen].flags;
    float best = 1e30f, bestX = 0, bestY = 0, scale = fit;
    static const float shrink[] = { 1.0f, 0.8f, 0.65f };
    for (float k : shrink)
    {
        float sc = fit * k, w = sw * sc, h = sh * sc;
        for (int ay = 0; ay < 3; ay++)
            for (int ax = 0; ax < 3; ax++)
            {
                float px = (256 - w) * ax / 2, py = (192 - h) * ay / 2;
                float cost = 0;
                if (under)
                    for (int y = (int)py; y < (int)(py + h) && y < 192; y += 2)
                        for (int x = (int)px; x < (int)(px + w) && x < 256; x += 2)
                            if (LayerClass(under[y * 256 + x]) & protect) cost += 1;
                // Mild preferences: larger, to the right, and off the centre.
                cost += (1.0f - k) * 40 + (2 - ax) * 0.5f + (ax == 1 && ay == 1 ? 2.0f : 0.0f);
                if (cost < best)
                {
                    best = cost;
                    bestX = px;
                    bestY = py;
                    scale = sc;
                }
            }
    }
    out = { screen, x0, y0, sw, sh, bestX, bestY, scale, drop, alpha, false, cutX, cutY };
    return true;
}

inline bool MergedKeyed(const Element& el, uint32_t rgb)
{
    if (rgb == el.keys[0] || rgb == el.keys[1] || rgb == el.keys[2] || rgb == el.keys[3]) return true;
    if (el.keyGrey)
    {
        const int r = (rgb >> 16) & 0xFF, g = (rgb >> 8) & 0xFF, b = rgb & 0xFF;
        const int top = std::max({ r, g, b });
        if (top <= el.keyGrey && top - std::min({ r, g, b }) <= 28) return true;
    }
    if (!el.keyTolerance) return false;
    int t = el.keyTolerance, k = (int)el.keys[0];
    return std::abs((int)((rgb >> 16) & 0xFF) - ((k >> 16) & 0xFF)) <= t &&
        std::abs((int)((rgb >> 8) & 0xFF) - ((k >> 8) & 0xFF)) <= t && std::abs((int)(rgb & 0xFF) - (k & 0xFF)) <= t;
}

// Whether a piece is drawn with nearest-pixel sampling. With SMOOTH SCALING off, all are. With it
// on, a piece marked crisp stays sharp only where each of its pixels becomes a whole number of
// screen pixels: at an uneven scale (a 720-line phone shows each DS pixel 3.75 high) nearest
// sampling makes some pixels a line bigger than others, and the picture shimmered as the camera
// moved, smooth scaling on or not (GitHub #69).
inline bool MergedNearest(const Element& el, float scale, bool smooth)
{
    if (!smooth) return true;
    return el.crisp && std::fabs(scale - std::round(scale)) < 0.01f;
}

// SHARP PIXELS AT AN UNEVEN SCALE (GitHub #69): a piece drawn with nearest pixels at a scale
// that is not a whole number (a 720-line phone shows each DS pixel 3.75 lines high) had its
// pixels come out in two sizes, 3 and 4 lines, which shifted about as the camera moved: the
// world shimmered. Such a piece is drawn as if blown up a whole number of times and then
// filtered to its size: every pixel is the same size, and only the seams between pixels are
// blended. At a whole-number scale it is drawn as before.
inline bool MergedSharp(float scaleX, float scaleY)
{
    auto uneven = [](float s) { return s > 1.0f && std::fabs(s - std::round(s)) >= 0.01f; };
    return uneven(scaleX) || uneven(scaleY);
}

// With `smooth` off every piece is drawn with nearest-pixel sampling (hard edges, and fast);
// with it on, pieces that are not marked crisp are filtered. The rows of the picture are
// shared out between a few threads.
// Whether the widescreen world has something drawn where the top screen's pixel (sx, sy) is
// shown. Over the world, the top screen's backdrop (the colour behind everything) is left out
// wherever the world has something: the DS's own 3D can leave a hairline gap where two
// polygons meet (along the road of Skyarrow Bridge), and the backdrop showing through it there
// would be drawn over the world's floor, enlarged into a line.
inline bool MergedWideCovers(const WideImage& wide, const MergedView& v, int outW, int outH, int sx, int sy)
{
    const int x = (int)std::floor(MergedWideX(v.originX + (sx + 0.5f) * v.unit, wide.w, outW, outH, wide.centerOnly));
    const int y = wide.centerOnly ? (int)((sy + 0.5f) * wide.h / 192.0f)
                                  : (int)((v.originY + (sy + 0.5f) * v.unit) * wide.h / outH);
    if (x < 0 || x >= wide.w || y < 0 || y >= wide.h) return false;
    return (wide.pixels[(size_t)y * wide.w + x] >> 24) != 0;
}

// The world's pixel where the top screen's pixel (sx, sy) is shown (0 outside it).
inline uint32_t MergedWidePixelAt(const WideImage& wide, const MergedView& v, int outW, int outH, int sx, int sy)
{
    const int x = (int)std::floor(MergedWideX(v.originX + (sx + 0.5f) * v.unit, wide.w, outW, outH, wide.centerOnly));
    const int y = wide.centerOnly ? (int)((sy + 0.5f) * wide.h / 192.0f)
                                  : (int)((v.originY + (sy + 0.5f) * v.unit) * wide.h / outH);
    if (x < 0 || x >= wide.w || y < 0 || y >= wide.h) return 0;
    return wide.pixels[(size_t)y * wide.w + x];
}

// Over the world, a pixel of the top screen's 3D that is see-through there (flag: its layer flags), with the 3D in
// front of a picture (WideImage::liveOver: Black 2's badge, its glow and rings over a picture of the field), is shown
// as the screen has it, blended with the picture, where the world's own pixel (worldPixel) is see-through too or
// has nothing: the world's is blended with nothing, and the rings came out solid white. (Not on the screen's
// outermost rows and columns (sx, sy), where the DS outlines and smooths a polygon's edge along the screen's: a
// flash across the view had a dark frame there.)
inline bool MergedKeepSeeThrough(const WideImage& wide, uint8_t flag, uint32_t worldPixel, int sx, int sy)
{
    return wide.liveOver && (flag & 0xC0) == 0x40 && (flag & 0x1F) < 31 && (worldPixel >> 24) != 0xFF && sx > 0 && sx < 255 &&
        sy > 0 && sy < 191;
}

// A pixel of the world as it is shown with the 3D in front of a picture (WideImage::liveOver): where it is
// see-through, over black (as the picture is beside the screen), not at its full colour.
inline uint32_t MergedSeeThroughOverBlack(uint32_t c)
{
    const uint32_t a = c >> 24;
    if (a == 0xFF || !a) return c;
    uint32_t o = 0xFF000000u;
    for (int sh = 0; sh <= 16; sh += 8) o |= ((((c >> sh) & 0xFF) * a + 127) / 255) << sh;
    return o;
}

// The widescreen 3D picture with its holes beside the screen filled: where the game drew
// nothing further out (a white flash drawn as one polygon the size of the DS's view, the
// ground ending where the game stopped drawing it), each row goes on in the last colour drawn
// on the way out from the screen's edge. Rows that have nothing drawn at the edge itself (the
// sky of a 2D background behind the world) are left as they are: what continues there is the
// screen's own edge (MergedEdgeContinuation). In px: a copy; screenX0, screenX1: the columns
// of the picture where the DS's screen begins and ends.
inline const uint32_t* MergedFillWideHoles(const WideImage& wide, int screenX0, int screenX1, std::vector<uint32_t>& px)
{
    const int w = wide.w, h = wide.h;
    screenX0 = std::clamp(screenX0, 0, w);
    screenX1 = std::clamp(screenX1, 0, w);
    bool holes = false;
    for (int y = 0; y < h && !holes; y++)
    {
        const uint32_t* row = wide.pixels + (size_t)y * w;
        holes = (screenX0 > 0 && !(row[0] >> 24)) || (screenX1 < w && !(row[w - 1] >> 24));
    }
    if (!holes) return wide.pixels;
    // Not where a room ends: indoors, a floor that ends inside the DS's own view has nothing
    // under it down to the bottom of the picture, while outdoors the ground always reaches the
    // bottom (the camera looks down at it). There the gap beside a wall is the room's real end,
    // and going on in the wall's last colour drew it out into stripes (GitHub #60).
    for (int x = screenX0; x < screenX1; x += 4)
    {
        if (wide.pixels[(size_t)(h - 1) * w + x] >> 24) continue;
        for (int y = h - 2; y >= 0; y--)
            if (wide.pixels[(size_t)y * w + x] >> 24) return wide.pixels;
    }
    px.assign(wide.pixels, wide.pixels + (size_t)w * h);
    for (int y = 0; y < h; y++)
    {
        uint32_t* row = &px[(size_t)y * w];
        uint32_t last = 0;
        for (int x = screenX0 - 1; x >= 0; x--)
        {
            if (row[x] >> 24) last = row[x];
            else if (last) row[x] = last | 0xFF000000;
        }
        last = 0;
        for (int x = screenX1; x < w; x++)
        {
            if (row[x] >> 24) last = row[x];
            else if (last) row[x] = last | 0xFF000000;
        }
    }
    return px.data();
}

// A picture shown 4:3 on a wide view (Scene::narrow, in the middle of the world: a battle's
// opening with a snapshot of the screen, a flash, a cut-in): the bars beside it go on in soft
// colours from the picture's edges, each row the average of the 8 pixels at that edge over
// the 17 rows around it, rather than black, so that the view does not seem to shrink.
// calm: the bars beside a 2D picture that covers the world for a moment (a door's zoom, a key
// item's cut-in, Fly): averaged over 81 rows instead of 17 and darkened by a third, so that the
// trees and houses at the picture's edges are not drawn out into streaks across the bars.
// A band of flat colour over the 2D picture (Fly's sky in Black, White, Black 2 and White 2, over a snapshot of the
// world): its rows go on to the edges of the view in their own colour, as they would beside the live world; the
// picture's rows keep their bars.
struct Scene;
inline void MergedNarrowBands(const Scene& scene, const ScreenImage& top, uint32_t left[192], uint32_t right[192]);
inline void MergedNarrowBars(const ScreenImage& s, uint32_t left[192], uint32_t right[192], bool calm = false)
{
    const int reach = calm ? 40 : 8;
    const uint32_t keep = calm ? 170 : 256; // (in 256ths)
    for (int side = 0; side < 2; side++)
    {
        // (Calm: of the picture alone, not the 3D over it, where there is any of the picture at this edge: a cut-in's
        // band and the badge's rings ran down the bars. The 3D goes on beside it by itself: WideImage::liveOver.)
        bool picture = false;
        if (calm && s.flags)
            for (int y = 0; y < 192 && !picture; y++)
                for (int k = 0; k < 8 && !picture; k++) picture = LayerClass(s.flags[y * 256 + (side ? 255 - k : k)]) != LAYER_3D;
        uint32_t rowSum[192][4];
        for (int y = 0; y < 192; y++)
        {
            uint32_t r = 0, g = 0, b = 0, n = 0;
            for (int k = 0; k < 8; k++)
            {
                const int i = y * 256 + (side ? 255 - k : k);
                if (picture && LayerClass(s.flags[i]) == LAYER_3D) continue;
                const uint32_t c = s.pixels[i];
                r += (c >> 16) & 0xFF;
                g += (c >> 8) & 0xFF;
                b += c & 0xFF;
                n++;
            }
            rowSum[y][0] = r;
            rowSum[y][1] = g;
            rowSum[y][2] = b;
            rowSum[y][3] = n;
        }
        uint32_t* out = side ? right : left;
        uint32_t r = 0, g = 0, b = 0, n = 0;
        for (int k = 0; k <= reach; k++)
        {
            r += rowSum[k][0]; g += rowSum[k][1]; b += rowSum[k][2]; n += rowSum[k][3];
        }
        for (int y = 0; y < 192; y++)
        {
            out[y] = n ? 0xFF000000 | (r / n * keep >> 8) << 16 | (g / n * keep >> 8) << 8 | (b / n * keep >> 8) : 0xFF000000;
            // (The next row's blur differs only at the two ends of its window.)
            if (y >= reach)
            {
                r -= rowSum[y - reach][0]; g -= rowSum[y - reach][1]; b -= rowSum[y - reach][2]; n -= rowSum[y - reach][3];
            }
            if (y + reach + 1 < 192)
            {
                r += rowSum[y + reach + 1][0]; g += rowSum[y + reach + 1][1]; b += rowSum[y + reach + 1][2]; n += rowSum[y + reach + 1][3];
            }
        }
    }
}

// Black where ASPECT RATIO leaves the output beside the view.
inline void MergedBlackBars(std::vector<uint32_t>& out, int outW, int outH)
{
    int x0, x1;
    MergedViewColumns(outW, outH, x0, x1);
    if (x0 <= 0 && x1 >= outW) return;
    for (int y = 0; y < outH; y++)
    {
        uint32_t* row = &out[(size_t)y * outW];
        std::fill(row, row + x0, 0xFF000000u);
        std::fill(row + x1, row + outW, 0xFF000000u);
    }
}

inline void MergedCompose(const Scene& scene, const ScreenImage screens[2], int outW, int outH, std::vector<uint32_t>& out,
    bool smooth = false, const WideImage* wide = nullptr)
{
    uint32_t bg = 0xFF000000;
    if (scene.bgScreen >= 0) bg |= screens[scene.bgScreen].pixels[scene.bgY * 256 + scene.bgX] & 0xFFFFFF;
    else if (scene.bgColor) bg |= scene.bgColor & 0xFFFFFF;
    const bool useWide = scene.wide && !scene.narrow && wide && wide->pixels && wide->w > 0 && wide->h > 0;
    out.resize((size_t)outW * outH);
    const MergedView v = MergedMakeView(outW, outH);

    const bool placed = useWide && wide->placed;
    std::vector<uint32_t> wideFilled;
    const uint32_t* widePx = useWide && !placed
        ? MergedFillWideHoles(*wide, (int)std::floor(MergedWideX(v.originX, wide->w, outW, outH, wide->centerOnly)),
              (int)std::ceil(MergedWideX(v.originX + 256 * v.unit, wide->w, outW, outH, wide->centerOnly)), wideFilled)
        : nullptr;
    std::vector<int> wcol;
    if (useWide)
    {
        wcol.resize(outW);
        for (int x = 0; x < outW; x++)
            wcol[x] = placed ? (int)std::floor((x + 0.5f - v.originX) / v.unit) - wide->baseX
                            : std::clamp((int)MergedWideX((float)x, wide->w, outW, outH, wide->centerOnly), 0, wide->w - 1);
    }

    // Each piece with its place in the output and, for nearest-pixel drawing, the source
    // column of every output column.
    struct Piece
    {
        Element el;
        float s, sx; // scale down and across
        int x0, y0, w, h, xa, xb, border;
        bool nearest, sharp = false;
        std::vector<int> col;
    };
    std::vector<Piece> pieces;
    pieces.reserve(scene.items.size());
    for (const Element& item : scene.items)
    {
        if (placed && &item == &scene.items[0]) continue;
        if (item.wideOnly && (!useWide || wide->centerOnly)) continue;
        Piece p;
        p.el = item;
        // Over a widescreen or 4:3 high-res world only the 2D parts of the top screen are drawn.
        if (useWide && !placed && pieces.empty()) p.el.drop |= LAYER_3D;
        if (!useWide || wide->centerOnly) p.el.holeCount = 0;
        p.s = v.unit * p.el.scale;
        p.sx = p.s * p.el.stretchX;
        p.x0 = MergedPixel(v.originX + p.el.dx * v.unit);
        p.y0 = MergedPixel(v.originY + p.el.dy * v.unit);
        p.w = (int)(p.el.sw * p.sx + 0.5f);
        p.h = (int)(p.el.sh * p.s + 0.5f);
        p.border = 0;
        if (p.el.border)
        {
            p.border = (int)(v.unit * (p.el.borderWidth ? p.el.borderWidth : 6) / 8.0f + 0.5f);
            if (p.border < 1) p.border = 1;
        }
        p.nearest = MergedNearest(p.el, p.s, smooth);
        p.sharp = p.nearest && MergedSharp(p.sx, p.s);
        if (p.sharp) p.nearest = false;
        p.xa = p.x0 < 0 ? -p.x0 : 0;
        p.xb = p.x0 + p.w > outW ? outW - p.x0 : p.w;
        if (p.el.alpha > 0 && p.nearest && p.xb > p.xa)
        {
            p.col.resize(p.w);
            for (int x = p.xa; x < p.xb; x++)
            {
                int sx = (int)((x + 0.5f) / p.sx);
                if (sx >= p.el.sw) sx = p.el.sw - 1;
                p.col[x] = p.el.sx + (p.el.flipX ? p.el.sw - 1 - sx : sx);
            }
        }
        pieces.push_back(std::move(p));
    }

    // Precompute per-DS-row tables once per frame instead of repeating per output scanline.
    bool rowBlank[192] = {};
    EdgeContinuation rowEdge[2][192];
    int rowEdgeCol[2][192] = {};
    bool rowWeather[192] = {};
    const bool hasWideTop = useWide && !placed && !scene.items.empty() && scene.items[0].screen >= 0 &&
        screens[scene.items[0].screen].flags != nullptr;
    if (hasWideTop)
    {
        const ScreenImage& top = screens[scene.items[0].screen];
        for (int sy = 0; sy < 192; sy++)
        {
            rowBlank[sy] = MergedBlankRow(top, sy);
            if (!wide->centerOnly)
            {
                rowEdge[0][sy] = MergedEdgeContinuation(scene, top, sy, 0);
                rowEdge[1][sy] = MergedEdgeContinuation(scene, top, sy, 1);
                if (!rowEdge[0][sy].none()) rowEdgeCol[0][sy] = MergedEdgeColumn(top, sy, 0);
                if (!rowEdge[1][sy].none()) rowEdgeCol[1][sy] = MergedEdgeColumn(top, sy, 1);
                rowWeather[sy] = rowEdge[0][sy].none() && rowEdge[1][sy].none();
            }
        }
    }

    uint32_t narrowBar[2][192];
    const bool narrowBars = (scene.softBars || (scene.wide && scene.narrow)) && !scene.items.empty() && scene.items[0].screen >= 0 &&
        v.originX > 0;
    if (narrowBars) MergedNarrowBars(screens[scene.items[0].screen], narrowBar[0], narrowBar[1], scene.wide && scene.narrow);
    // (Beside a still picture of the world, the world as it last was, when it is of the same scene; the band
    // across the picture still goes on over it.)
    const bool heldWorld = narrowBars && scene.wide && scene.narrow && wide && MergedHeldWorld(*wide, screens[scene.items[0].screen], outW, outH);
    if (heldWorld) std::fill(&narrowBar[0][0], &narrowBar[0][0] + 2 * 192, 0u);
    // (Otherwise the 3D in front of the picture over the bars: WideImage::liveOver.)
    const bool liveOverBars = narrowBars && !heldWorld && scene.wide && scene.narrow && wide && wide->liveOver && !wide->held &&
        !wide->placed && !wide->centerOnly && wide->pixels && wide->w > 0 && wide->h > 0;
    if (narrowBars && scene.wide && scene.narrow) MergedNarrowBands(scene, screens[scene.items[0].screen], narrowBar[0], narrowBar[1]);

    auto rows = [&](int ya, int yb) {
        // Background: one colour, or the widescreen 3D picture with the game's fade applied.
        if (!useWide)
        {
            std::fill(out.begin() + (size_t)ya * outW, out.begin() + (size_t)yb * outW, bg);
            if (narrowBars)
                for (int y = ya; y < yb; y++)
                {
                    const int sy = std::clamp((int)((y - v.originY) / v.unit), 0, 191);
                    uint32_t* dst = &out[(size_t)y * outW];
                    const int left = std::min((int)v.originX, outW), right = std::max((int)(v.originX + 256 * v.unit), 0);
                    if (heldWorld)
                    {
                        const uint32_t* wrow = wide->pixels + (size_t)std::clamp((int)((int64_t)y * wide->h / outH), 0, wide->h - 1) * wide->w;
                        for (int side = 0; side < 2; side++)
                            for (int x = side ? right : 0; x < (side ? outW : left); x++)
                            {
                                const uint32_t band = narrowBar[side][sy];
                                dst[x] = (band >> 24) ? band
                                    : MergedWorldPixel(wrow[std::clamp((int)MergedWideX((float)x, wide->w, outW, outH), 0, wide->w - 1)], *wide);
                            }
                    }
                    else
                    {
                        std::fill(dst, dst + left, narrowBar[0][sy]);
                        std::fill(dst + right, dst + outW, narrowBar[1][sy]);
                        if (liveOverBars)
                        {
                            const uint32_t* wrow = wide->pixels + (size_t)std::clamp((int)((int64_t)y * wide->h / outH), 0, wide->h - 1) * wide->w;
                            for (int side = 0; side < 2; side++)
                                for (int x = side ? right : 0; x < (side ? outW : left); x++)
                                {
                                    const uint32_t raw = wrow[std::clamp((int)MergedWideX((float)x, wide->w, outW, outH), 0, wide->w - 1)];
                                    const uint32_t a = raw >> 24;
                                    if (!a) continue;
                                    const uint32_t c = MergedWorldPixel(raw, *wide), d = dst[x];
                                    uint32_t o = 0xFF000000;
                                    for (int sh = 0; sh <= 16; sh += 8)
                                        o |= ((((c >> sh) & 0xFF) * a + ((d >> sh) & 0xFF) * (255 - a) + 127) / 255) << sh;
                                    dst[x] = o;
                                }
                        }
                    }
                }
            const ScreenImage& top = screens[scene.items.empty() || scene.items[0].screen < 0 ? 0 : scene.items[0].screen];
            const int left = (int)v.originX, right = (int)(v.originX + 256 * v.unit);
            if (scene.edgeFill && left > 0)
                for (int y = ya; y < yb; y++)
                {
                    int sy = (int)((y - v.originY) / v.unit);
                    if (sy < 0 || sy >= 192) continue;
                    uint32_t* dst = &out[(size_t)y * outW];
                    for (int side = 0; side < 2; side++)
                    {
                        const uint32_t c = EdgeFillColour(top, sy, side);
                        const int x0 = side ? right : 0, x1 = side ? outW : left;
                        for (int x = x0; x < x1; x++)
                        {
                            // 256 beside the screen, EdgeFillOuter at the edge of the view.
                            const int d = side ? x - right : left - 1 - x, span = side ? outW - right : left;
                            const uint32_t k = 256 - (256 - EdgeFillOuter) * d / (span > 1 ? span - 1 : 1);
                            dst[x] = 0xFF000000 | ((((c >> 16) & 0xFF) * k >> 8) << 16) | ((((c >> 8) & 0xFF) * k >> 8) << 8) | ((c & 0xFF) * k >> 8);
                        }
                    }
                }
        }
        else if (placed)
        {
            for (int y = ya; y < yb; y++)
            {
                uint32_t* dst = &out[(size_t)y * outW];
                const int sy = (int)std::floor((y + 0.5f - v.originY) / v.unit);
                if (sy < 0 || sy >= wide->h)
                {
                    std::fill(dst, dst + outW, 0xFF000000);
                    continue;
                }
                const uint32_t* row = wide->pixels + (size_t)sy * wide->w;
                for (int x = 0; x < outW; x++)
                {
                    const int c = wcol[x];
                    dst[x] = (c >= 0 && c < wide->w) ? (0xFF000000 | row[c]) : 0xFF000000;
                }
            }
        }
        else
        {
            const int f = wide->fade, mode = wide->fadeMode;
            const int wx0 = wide->centerOnly ? std::clamp((int)std::lround(v.originX), 0, outW) : 0;
            const int wx1 = wide->centerOnly ? std::clamp((int)std::lround(v.originX + 256 * v.unit), 0, outW) : outW;
            const int wy0 = wide->centerOnly ? std::clamp((int)std::lround(v.originY), 0, outH) : 0;
            const int wy1 = wide->centerOnly ? std::clamp((int)std::lround(v.originY + 192 * v.unit), 0, outH) : outH;
            for (int y = ya; y < yb; y++)
            {
                uint32_t* dst = &out[(size_t)y * outW];
                if (wide->centerOnly && (y < wy0 || y >= wy1))
                {
                    std::fill(dst, dst + outW, bg);
                    continue;
                }
                if (wide->centerOnly)
                {
                    if (wx0 > 0) std::fill(dst, dst + wx0, bg);
                    if (wx1 < outW) std::fill(dst + wx1, dst + outW, bg);
                }
                const int wy = wide->centerOnly
                    ? std::clamp((int)((int64_t)(y - wy0) * wide->h / std::max(1, wy1 - wy0)), 0, wide->h - 1)
                    : (int)((int64_t)y * wide->h / outH);
                const uint32_t* row = widePx + (size_t)wy * wide->w;
                if ((!mode || !f) && wide->liveOver)
                    for (int x = wx0; x < wx1; x++)
                    {
                        const uint32_t c = row[wcol[x]];
                        dst[x] = (c >> 24) ? (0xFF000000 | MergedSeeThroughOverBlack(c)) : 0xFF000000;
                    }
                else if (!mode || !f)
                    for (int x = wx0; x < wx1; x++)
                    {
                        uint32_t c = row[wcol[x]];
                        dst[x] = (c >> 24) ? (0xFF000000 | c) : 0xFF000000;
                    }
                else
                    for (int x = wx0; x < wx1; x++)
                    {
                        uint32_t c = row[wcol[x]];
                        if (!(c >> 24)) c = 0;
                        else if (wide->liveOver) c = MergedSeeThroughOverBlack(c);
                        uint32_t r = (c >> 16) & 0xFF, g = (c >> 8) & 0xFF, b = c & 0xFF;
                        if (mode == 1)
                        {
                            r += (255 - r) * f / 16;
                            g += (255 - g) * f / 16;
                            b += (255 - b) * f / 16;
                        }
                        else
                        {
                            r = r * (16 - f) / 16;
                            g = g * (16 - f) / 16;
                            b = b * (16 - f) / 16;
                        }
                        dst[x] = 0xFF000000 | (r << 16) | (g << 8) | b;
                    }
                // Where something 2D reaches an edge of the top screen (a wipe closing in, a
                // flash, a full-screen cover), it is continued to the edge of the view;
                // otherwise the world would still show beside it.
                if (hasWideTop)
                {
                    const ScreenImage& top = screens[scene.items[0].screen];
                    int sy = (int)((y - v.originY) / v.unit);
                    if (sy >= 0 && sy < 192)
                    {
                        const bool blank = rowBlank[sy];
                        if (blank) std::fill(dst + wx0, dst + wx1, 0xFF000000);
                        if (wide->centerOnly) continue;
                        const int left = (int)v.originX, right = (int)(v.originX + 256 * v.unit);
                        for (int side = 0; side < 2; side++)
                        {
                            const EdgeContinuation& c = rowEdge[side][sy];
                            if (c.none()) continue;
                            // (Continued from the next column in, the outermost column, the 3D world
                            // alone, is covered too: no slit at the screen's edge.)
                            const int edgeColumn = rowEdgeCol[side][sy];
                            const int cover = edgeColumn != (side ? 255 : 0) ? (int)std::ceil(v.unit) : 0;
                            const int xa = side ? std::max(right - cover, 0) : 0, xb = side ? outW : std::min(left + cover, outW);
                            if (!blank && MergedBackdropGap(scene, top, *wide, sy, edgeColumn, side, c))
                            {
                                const MergedWingCoverage coverage(*wide, v, outW, outH, sy, smooth);
                                for (int x = xa; x < xb; ++x)
                                    if (!coverage.Opaque(x)) dst[x] = 0xFF000000u | c.rgb;
                                continue;
                            }
                            if (c.pattern)
                            {
                                for (int x = xa; x < xb; x++)
                                {
                                    const int bx = (int)std::floor((x - v.originX) / v.unit);
                                    dst[x] = 0xFF000000 | MergedEdgePatternPixel(top, c.row >= 0 ? c.row : sy, side ? std::max(bx, 256) : std::min(bx, -1));
                                }
                                continue;
                            }
                            if (c.evb == 0 && c.eva == 16)
                            {
                                if (xa < xb) std::fill(dst + xa, dst + xb, 0xFF000000 | c.rgb);
                                continue;
                            }
                            const uint32_t r = ((c.rgb >> 16) & 0xFF) * c.eva, g = ((c.rgb >> 8) & 0xFF) * c.eva, b = (c.rgb & 0xFF) * c.eva;
                            for (int x = xa; x < xb; x++)
                            {
                                const uint32_t d = dst[x];
                                const uint32_t nr = std::min<uint32_t>(255, (r + ((d >> 16) & 0xFF) * c.evb) / 16);
                                const uint32_t ng = std::min<uint32_t>(255, (g + ((d >> 8) & 0xFF) * c.evb) / 16);
                                const uint32_t nb = std::min<uint32_t>(255, (b + (d & 0xFF) * c.evb) / 16);
                                dst[x] = 0xFF000000 | nr << 16 | ng << 8 | nb;
                            }
                        }
                        // The weather's particles beside the screen (Scene::weatherObj, weatherRepeat).
                        if (const uint8_t classes = scene.WeatherClasses(); classes && rowWeather[sy])
                            for (int side = 0; side < 2; side++)
                            {
                                const int xa = side ? std::max(right, 0) : 0, xb = side ? outW : std::min(left, outW);
                                for (int x = xa; x < xb; x++)
                                {
                                    uint32_t rgb;
                                    const int bx = (int)std::floor((x - v.originX) / v.unit);
                                    if (MergedWeatherPixel(top, bx, sy, rgb, classes))
                                        dst[x] = 0xFF000000 | rgb;
                                    else if (MergedWeatherBgPixel(top, scene.weatherBg, bx, sy, rgb))
                                    {
                                        const uint32_t d = dst[x];
                                        dst[x] = 0xFF000000 | ((((rgb >> 16) & 0xFF) * 3 + ((d >> 16) & 0xFF)) / 4) << 16 |
                                                 ((((rgb >> 8) & 0xFF) * 3 + ((d >> 8) & 0xFF)) / 4) << 8 | (((rgb & 0xFF) * 3 + (d & 0xFF)) / 4);
                                    }
                                }
                            }
                    }
                }
            }
        }

        for (const Piece& p : pieces)
        {
            const Element& el = p.el;
            const int x0 = p.x0, y0 = p.y0, w = p.w, h = p.h;
            if (p.border)
            {
                const int t = p.border;
                const float r = el.borderRadius * v.unit;
                for (int y = std::max(ya, y0 - t); y < std::min(yb, y0 + h + t); y++)
                    OutlineRow(x0, y0, w, h, t, r, y, [&](int xa, int xb) {
                        for (int x = std::max(xa, 0); x < std::min(xb, outW); x++) out[(size_t)y * outW + x] = 0xFF000000 | el.borderColor;
                    });
            }
            if (el.alpha == 0) continue;
            if (el.screen < 0)
            {
                // A rectangle of one colour, with its corners rounded like its outline.
                const float r = el.borderRadius * v.unit;
                for (int y = std::max(ya, y0); y < std::min(yb, y0 + h); y++)
                {
                    int xa = x0, xb = x0 + w;
                    if (r > 0) RoundedRowExtent(x0, y0, w, h, r, y, xa, xb);
                    if (el.alpha == 255)
                        for (int x = std::max(0, xa); x < std::min(outW, xb); x++)
                            out[(size_t)y * outW + x] = 0xFF000000 | el.keys[0];
                    else
                    {
                        // (Translucent: a shade over what is below, e.g. a button not chosen.)
                        const uint32_t al = el.alpha, ia = 255 - al, c = el.keys[0];
                        for (int x = std::max(0, xa); x < std::min(outW, xb); x++)
                        {
                            uint32_t& d = out[(size_t)y * outW + x];
                            const uint32_t r = (((d >> 16) & 0xFF) * ia + ((c >> 16) & 0xFF) * al) / 255;
                            const uint32_t g = (((d >> 8) & 0xFF) * ia + ((c >> 8) & 0xFF) * al) / 255;
                            const uint32_t b = ((d & 0xFF) * ia + (c & 0xFF) * al) / 255;
                            d = 0xFF000000 | (r << 16) | (g << 8) | b;
                        }
                    }
                }
                continue;
            }
            const ScreenImage& src = screens[el.screen];
            const float s = p.s, sX = p.sx;
            // (Over the world, the first piece's backdrop where the world has something is left
            // out: see MergedWideCovers.)
            const bool overWorld = useWide && !placed && &p == &pieces[0];
            const uint32_t* widePxRaw = overWorld ? wide->pixels : nullptr;

            const int oya = std::max(ya, y0), oyb = std::min(yb, y0 + h);
            if (p.nearest)
            {
                // Nearest-pixel path: one table lookup per output pixel. This is the path used
                // unless smooth scaling is on, and it has to stay cheap at 1440p and above.
                const int xa = p.xa, xb = p.xb;
                if (xb <= xa) continue;
                const int* col = p.col.data();
                const bool keyed = el.keys[0] != 0xFFFFFFFF || el.keyGrey;
                const bool spriteKey = el.dropSpriteCorner > 0 && src.flags;
                const bool plain = !(el.drop && src.flags) && !keyed && !spriteKey && el.alpha == 255 && el.cutX >= 256 && !el.holeCount;
                for (int oy = oya; oy < oyb; oy++)
                {
                    int sy = (int)((oy - y0 + 0.5f) / s);
                    if (sy >= el.sh) sy = el.sh - 1;
                    if (el.flipY) sy = el.sh - 1 - sy;
                    sy += el.sy;
                    const uint32_t* row = src.pixels + sy * 256;
                    const uint8_t* frow = src.flags ? src.flags + sy * 256 : nullptr;
                    uint32_t* dst = out.data() + (ptrdiff_t)oy * outW + x0;
                    if (plain)
                    {
                        for (int x = xa; x < xb; x++) dst[x] = 0xFF000000 | row[col[x]];
                        continue;
                    }
                    for (int x = xa; x < xb; x++)
                    {
                        int sx = col[x];
                        if (el.Skips(sx, sy)) continue;
                        if (el.drop && frow && (LayerClass(frow[sx]) & el.drop) &&
                            !(overWorld && MergedKeepSeeThrough(*wide, frow[sx], widePxRaw[(size_t)((int64_t)oy * wide->h / outH) * wide->w + wcol[x0 + x]], sx, sy)))
                            continue;
                        if (overWorld && frow && LayerClass(frow[sx]) == LAYER_BACKDROP &&
                            (widePxRaw[(size_t)((int64_t)oy * wide->h / outH) * wide->w + wcol[x0 + x]] >> 24))
                            continue;
                        uint32_t c = row[sx];
                        if (spriteKey && LayerClass(frow[sx]) == LAYER_OBJ &&
                            std::min(sx - el.sx, el.sx + el.sw - 1 - sx) < el.dropSpriteCorner &&
                            std::min(sy - el.sy, el.sy + el.sh - 1 - sy) < el.dropSpriteCorner)
                            continue;
                        if (keyed && MergedKeyed(el, c & 0xFFFFFF) &&
                            (!el.keyRing || std::min({ sx - el.sx, el.sx + el.sw - 1 - sx, sy - el.sy, el.sy + el.sh - 1 - sy }) < el.keyRing))
                            continue;
                        if (el.alpha == 255)
                            dst[x] = 0xFF000000 | c;
                        else
                        {
                            uint32_t d = dst[x], al = el.alpha, ia = 255 - al;
                            uint32_t r = (((c >> 16) & 0xFF) * al + ((d >> 16) & 0xFF) * ia) / 255;
                            uint32_t g = (((c >> 8) & 0xFF) * al + ((d >> 8) & 0xFF) * ia) / 255;
                            uint32_t bl = ((c & 0xFF) * al + (d & 0xFF) * ia) / 255;
                            dst[x] = 0xFF000000 | (r << 16) | (g << 8) | bl;
                        }
                    }
                }
                continue;
            }

            for (int oy = oya; oy < oyb; oy++)
            {
                // Filtered sample position in source pixels, centred.
                float fy = (oy - y0 + 0.5f) / s - 0.5f;
                if (fy < 0) fy = 0;
                int iy = (int)fy;
                float wy = fy - iy;
                const float wyNear = wy; // (before MergedSharp: which source row is nearest)
                if (p.sharp) wy = std::clamp((wy - 0.5f) * s + 0.5f, 0.0f, 1.0f);
                int iy1 = iy + 1 < el.sh ? iy + 1 : iy;
                for (int x = 0; x < w; x++)
                {
                    int ox = x0 + x;
                    if (ox < 0 || ox >= outW) continue;
                    float fx = (x + 0.5f) / sX - 0.5f;
                    if (fx < 0) fx = 0;
                    int ix = (int)fx;
                    float wx = fx - ix;
                    const float wxNear = wx;
                    if (p.sharp) wx = std::clamp((wx - 0.5f) * sX + 0.5f, 0.0f, 1.0f);
                    int ix1 = ix + 1 < el.sw ? ix + 1 : ix;
                    // TEXT STAYS SHARP (GitHub #183): MergedSharp's blended seams softened the
                    // text of message boxes and menus. Where the nearest source pixel is one of
                    // the 2D background layers (the game's text boxes, menus and windows: they do
                    // not move with the camera, so they cannot shimmer), it is taken whole, as
                    // before 1.6.
                    float wyHere = wy;
                    if (p.sharp && src.flags)
                    {
                        const int nx = wxNear < 0.5f ? ix : ix1, ny = wyNear < 0.5f ? iy : iy1;
                        const int nsx = el.sx + (el.flipX ? el.sw - 1 - nx : nx), nsy = el.sy + (el.flipY ? el.sh - 1 - ny : ny);
                        const uint8_t lc = LayerClass(src.flags[nsy * 256 + nsx]);
                        if (lc >= 1 && lc <= 0x0F)
                        {
                            wx = wxNear < 0.5f ? 0.0f : 1.0f;
                            wyHere = wyNear < 0.5f ? 0.0f : 1.0f;
                        }
                    }

                    float acc[3] = { 0, 0, 0 }, cover = 0;
                    const int px[4] = { ix, ix1, ix, ix1 };
                    const int py[4] = { iy, iy, iy1, iy1 };
                    const float wt[4] = { (1 - wx) * (1 - wyHere), wx * (1 - wyHere), (1 - wx) * wyHere, wx * wyHere };
                    for (int k = 0; k < 4; k++)
                    {
                        int srcX = el.sx + (el.flipX ? el.sw - 1 - px[k] : px[k]);
                        int srcY = el.sy + (el.flipY ? el.sh - 1 - py[k] : py[k]);
                        if (el.Skips(srcX, srcY)) continue;
                        int si = srcY * 256 + srcX;
                        if (el.drop && src.flags && (LayerClass(src.flags[si]) & el.drop) &&
                            !(overWorld && MergedKeepSeeThrough(*wide, src.flags[si], MergedWidePixelAt(*wide, v, outW, outH, srcX, srcY), srcX, srcY)))
                            continue;
                        if (overWorld && src.flags && LayerClass(src.flags[si]) == LAYER_BACKDROP &&
                            MergedWideCovers(*wide, v, outW, outH, srcX, srcY))
                            continue;
                        uint32_t c = src.pixels[si];
                        // (As in the nearest-pixel path and the GPU compose.)
                        if (el.dropSpriteCorner > 0 && src.flags && LayerClass(src.flags[si]) == LAYER_OBJ &&
                            std::min(srcX - el.sx, el.sx + el.sw - 1 - srcX) < el.dropSpriteCorner &&
                            std::min(srcY - el.sy, el.sy + el.sh - 1 - srcY) < el.dropSpriteCorner)
                            continue;
                        if (MergedKeyed(el, c & 0xFFFFFF) &&
                            (!el.keyRing || std::min({ srcX - el.sx, el.sx + el.sw - 1 - srcX, srcY - el.sy, el.sy + el.sh - 1 - srcY }) < el.keyRing))
                            continue;
                        acc[0] += ((c >> 16) & 0xFF) * wt[k];
                        acc[1] += ((c >> 8) & 0xFF) * wt[k];
                        acc[2] += (c & 0xFF) * wt[k];
                        cover += wt[k];
                    }
                    if (cover <= 0.001f) continue;

                    uint32_t& d = out[(size_t)oy * outW + ox];
                    float a = cover * el.alpha / 255.0f;
                    float dr = ((d >> 16) & 0xFF) * (1 - a) + (acc[0] / cover) * a;
                    float dg = ((d >> 8) & 0xFF) * (1 - a) + (acc[1] / cover) * a;
                    float db = (d & 0xFF) * (1 - a) + (acc[2] / cover) * a;
                    d = 0xFF000000 | ((uint32_t)dr << 16) | ((uint32_t)dg << 8) | (uint32_t)db;
                }
            }
        }
        // Beside an edge fill, the screen's own black outermost columns take the bar's colour
        // (EdgeFillInset).
        if (!useWide && scene.edgeFill && v.originX > 0 && !scene.items.empty() && scene.items[0].screen >= 0)
        {
            const ScreenImage& top = screens[scene.items[0].screen];
            const int left = (int)v.originX, right = (int)(v.originX + 256 * v.unit);
            for (int y = ya; y < yb; y++)
            {
                const int sy = (int)((y - v.originY) / v.unit);
                if (sy < 0 || sy >= 192 || y < v.originY) continue;
                for (int side = 0; side < 2; side++)
                {
                    const int inset = EdgeFillInset(top, sy, side);
                    if (!inset) continue;
                    const uint32_t c = 0xFF000000 | EdgeFillColour(top, sy, side);
                    const int w = (int)(inset * v.unit + 0.5f);
                    const int x0 = std::max(side ? right - w : left, 0), x1 = std::min(side ? right : left + w, outW);
                    std::fill(&out[(size_t)y * outW + x0], &out[(size_t)y * outW + x1], c);
                }
            }
            // A text box widened to the view (Scene::wideBox).
            const int shift = scene.wideBox[0] >= 0 ? WideBoxShift(v.originX, v.unit) : 0;
            if (shift > 0)
                for (int y = ya; y < yb; y++)
                {
                    if (y < v.originY) continue;
                    const int sy = (int)((y - v.originY) / v.unit);
                    if (sy < scene.wideBox[0] || sy > scene.wideBox[1] || sy >= 192) continue;
                    uint32_t* dst = &out[(size_t)y * outW];
                    const WideBoxRow f = WideBoxFill(top, sy);
                    const int xa = std::max(0, (int)(v.originX - shift * v.unit)), xb = std::min(outW, (int)(v.originX + (256 + shift) * v.unit + 0.5f));
                    for (int x = xa; x < xb; x++)
                    {
                        const int vx = (int)std::floor((x - v.originX) / v.unit);
                        if (vx >= WideBoxLeft && vx < WideBoxRight) continue;
                        dst[x] = 0xFF000000 | WideBoxPixel(top, sy, vx, shift, f);
                    }
                }
        }
    };

    // Small pictures are not worth waking worker threads for; larger ones reuse a small
    // persistent pool instead of spawning and joining OS threads every frame.
    int threads = (size_t)outW * outH < 400000 ? 1 : (int)std::thread::hardware_concurrency() / 2;
    if (threads < 1) threads = 1;
    if (threads > 6) threads = 6;
    struct Pool
    {
        void Run(int count, const std::function<void(int, int)>& fn, int height)
        {
            if (count <= 1) { fn(0, height); return; }
            std::unique_lock<std::mutex> runLock(RunMutex, std::try_to_lock);
            if (!runLock.owns_lock()) { fn(0, height); return; }
            const int workers = count - 1;
            {
                std::lock_guard<std::mutex> lk(M);
                if ((int)Workers.size() < workers)
                {
                    const int start = (int)Workers.size();
                    Workers.reserve(workers);
                    for (int i = start; i < workers; i++)
                        Workers.emplace_back([this, i]() { Loop(i); });
                }
                Fn = &fn;
                Height = height;
                Total = count;
                Active = workers;
                Remaining = workers;
                Gen++;
            }
            CvWork.notify_all();
            fn(0, height / count);
            std::unique_lock<std::mutex> lk(M);
            CvDone.wait(lk, [&]() { return Remaining == 0; });
            Fn = nullptr;
        }
        ~Pool()
        {
            {
                std::lock_guard<std::mutex> lk(M);
                Stop = true;
                Gen++;
            }
            CvWork.notify_all();
            for (auto& t : Workers)
                if (t.joinable()) t.join();
        }
    private:
        void Loop(int idx)
        {
            uint64_t seen = 0;
            for (;;)
            {
                const std::function<void(int, int)>* fn = nullptr;
                int ya = 0, yb = 0;
                {
                    std::unique_lock<std::mutex> lk(M);
                    CvWork.wait(lk, [&]() { return Stop || Gen != seen; });
                    if (Stop) return;
                    seen = Gen;
                    if (idx >= Active) continue;
                    fn = Fn;
                    const int slot = idx + 1;
                    ya = Height * slot / Total;
                    yb = Height * (slot + 1) / Total;
                }
                (*fn)(ya, yb);
                {
                    std::lock_guard<std::mutex> lk(M);
                    if (--Remaining == 0) CvDone.notify_one();
                }
            }
        }
        std::mutex RunMutex, M;
        std::condition_variable CvWork, CvDone;
        std::vector<std::thread> Workers;
        const std::function<void(int, int)>* Fn = nullptr;
        int Height = 0, Total = 1, Active = 0, Remaining = 0;
        uint64_t Gen = 0;
        bool Stop = false;
    };
    static Pool pool;
    pool.Run(threads, rows, outH);
}

// Maps a position in base pixels to touchscreen coordinates, through whichever
// bottom-screen element is topmost there.
inline bool MergedTouch(const Scene& scene, float bx, float by, int& tx, int& ty)
{
    for (int i = (int)scene.items.size() - 1; i >= 0; i--)
    {
        const Element& el = scene.items[i];
        float lx = (bx - el.dx) / (el.scale * el.stretchX), ly = (by - el.dy) / el.scale;
        if (lx < 0 || ly < 0 || lx >= el.sw || ly >= el.sh) continue;
        if (el.screen != 1) continue; // top-screen elements and plain rectangles are not touchable but do not block
        tx = el.sx + (int)lx;
        ty = el.sy + (int)ly;
        return true;
    }
    return false;
}
