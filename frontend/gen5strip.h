// The battle's buttons on the message box's band (BATTLE BUTTONS: STRIP) in the Gen 5 games:
// what Black and White's strip (frontend/bw1.h) and Black 2 and White 2's (here) both use, and
// Black 2 and White 2's strip itself.
//
// On the DS the battle's buttons are on the touch screen, drawn on a big Poke Ball. The strip
// puts them on the top screen's message box, right of its text, in their own shapes without the
// Ball behind them, so that they look like part of the battle's own screen rather than a piece of
// the other one. Every piece keeps its place relative to the others (scaled), so that a click
// lands on the button it shows and the D-pad moves the cursor as it looks; the game's own cursor
// comes with the button it is on.
#pragma once
#include <algorithm>
#include <cstring>
#include <cstdint>
#include <vector>

#include "merged.h"
#include "sm_buttons.h"

namespace Gen5Strip
{
// Whether a screen is all one colour (black or white between two pages, as it fades).
inline bool OneColour(const ScreenImage& screen)
{
    if (!screen.pixels) return false;
    const uint32_t c = screen.pixels[0] & 0xFFFFFF;
    for (int i = 1; i < 256 * 192; i++)
        if ((screen.pixels[i] & 0xFFFFFF) != c) return false;
    return true;
}

// Where the battle's message ("What will Tepig do?") ends: the rightmost column of its white
// letters on the message box's band (rows 150-186 of the top screen).
inline int MessageEnd(const ScreenImage& top)
{
    if (!top.pixels) return 0;
    for (int x = 255; x >= 0; x--)
    {
        int n = 0;
        for (int y = 150; y < 187; y++)
        {
            const uint32_t c = top.pixels[y * 256 + x];
            n += ((c >> 16) & 0xFF) > 220 && ((c >> 8) & 0xFF) > 220 && (c & 0xFF) > 220;
        }
        if (n >= 2) return x + 1;
    }
    return 0;
}

// The box around the cursor's brackets on the touch screen (below its status bar): the pixels
// of their colour, which nothing else on these screens has. False when it is not shown.
inline bool CursorBox(const uint32_t* px, uint32_t colour, int& x0, int& y0, int& x1, int& y1)
{
    x0 = 256, y0 = 192, x1 = -1, y1 = -1;
    if (!px) return false;
    for (int y = 16; y < 192; y++)
        for (int x = 0; x < 256; x++)
            if ((px[y * 256 + x] & 0xFFFFFF) == colour)
            {
                x0 = std::min(x0, x); y0 = std::min(y0, y);
                x1 = std::max(x1, x); y1 = std::max(y1, y);
            }
    return x1 >= 0;
}

// The HP boxes where the battle had them a moment ago (against the view's edges, the wide arena
// showing where they were), for a scene of the battle's top screen made without them (a choice in
// the battle, a fade): battleTop is the battle's top piece as it was (its holes), boxes the boxes'
// pieces, inserted into the list at `at`. They do not jump back to the screen's places and out
// again.
inline void KeepBoxes(Scene& sc, const Element& battleTop, const std::vector<Element>& boxes, size_t at)
{
    if (sc.items.empty() || !battleTop.holeCount || boxes.empty()) return;
    sc.items[0].holeCount = battleTop.holeCount;
    std::copy(&battleTop.holes[0][0], &battleTop.holes[0][0] + 8, &sc.items[0].holes[0][0]);
    sc.items.insert(sc.items.begin() + std::min(at, sc.items.size()), boxes.begin(), boxes.end());
}

// The kind of a battle told by its HP boxes on the top screen (`flags`, its layer flags), for one
// whose setup was not seen (a snapshot loaded mid-battle): 1 a single battle, one box at each of
// its places (the foe's within rows 20-99 of the left half, 32 rows at most; the player's within
// rows 60-141 of the right half, 34 at most), 2 any other. Rows that are 2D at both of the
// screen's edges are left out, as no box reaches across the screen: a Pokestar Studios shoot's
// SCENE banner (sprites over rows 88-103) is one. (From row 20: a shoot's film strip is above the
// foe's box, rows 2-14.)
// (Not BG2 and BG3: Boundless Black 2's banners that announce an ability, the player's from the
// left edge over rows 120-140, the foe's from the right over rows 61-76, which made the player's
// side of a single battle 77 rows high, a double battle.)
inline int BattleKindByBoxes(const uint8_t* flags)
{
    auto is2D = [&](int x, int y) {
        const uint8_t cl = LayerClass(flags[y * 256 + x]);
        return cl != LAYER_3D && cl != LAYER_BACKDROP && cl != LAYER_BG2 && cl != LAYER_BG3;
    };
    auto height = [&](int x0, int y0, int x1, int y1) {
        int top = 999, bottom = -1;
        for (int y = y0; y < y1; y++)
        {
            if (is2D(0, y) && is2D(255, y)) continue;
            for (int x = x0; x < x1; x++)
                if (is2D(x, y)) { top = std::min(top, y); bottom = std::max(bottom, y); }
        }
        return bottom - top + 1;
    };
    const int enemyH = height(0, 20, 128, 100), mineH = height(128, 60, 256, 142);
    return enemyH > 0 && enemyH <= 32 && mineH > 0 && mineH <= 34 ? 1 : 2;
}

// Where a piece of a battle's top screen around HP boxes ends once it takes in the sprites right
// beside it: from `edge` (the piece's first column outside it, dir 1: its right end, exclusive;
// dir -1: its left end) out towards the screen's middle, over rows y0-y1, as long as a column
// has a sprite pixel there (a gap of up to 2 columns crossed), at most `most` columns. Boundless
// Black 2's Definitive Edition's BATTLE INFO puts the Pokemon's types beside its box in icons
// (sprites): the foe's right of its level (x 110-119, rows 29-41, in a single battle), the
// player's two above each other left of its box (x 131-141, rows 110-134), across the pieces'
// edges (116 and 134).
inline int SpritesBeside(const uint8_t* flags, int edge, int dir, int y0, int y1, int most)
{
    if (!flags) return edge;
    int reach = edge, gap = 0;
    for (int i = 0; i < most; i++)
    {
        const int x = dir > 0 ? edge + i : edge - 1 - i;
        if (x < 0 || x > 255) break;
        bool sprite = false;
        for (int y = std::max(y0, 0); y < std::min(y1, 192) && !sprite; y++) sprite = LayerClass(flags[y * 256 + x]) == LAYER_OBJ;
        if (sprite) { reach = dir > 0 ? x + 1 : x; gap = 0; }
        else if (++gap > 2) break;
    }
    return reach;
}

// The level-up window of a battle (the Pokemon's stats as it grows a level, above the player's HP
// box): the rectangle of one BG layer around (208, 64), every pixel of it that layer's (x0, y0, x1,
// y1, exclusive; Boundless Black 2's Definitive Edition's x 162-253, rows 34-141, on BG3), and its
// layer. False when there is none there.
inline bool LevelUpWindow(const uint8_t* flags, int rect[4], uint8_t& layer)
{
    if (!flags) return false;
    const int cx = 208, cy = 64;
    layer = LayerClass(flags[cy * 256 + cx]);
    if (layer != LAYER_BG0 && layer != LAYER_BG1 && layer != LAYER_BG2 && layer != LAYER_BG3) return false;
    auto on = [&](int x, int y) { return LayerClass(flags[y * 256 + x]) == layer; };
    int x0 = cx, x1 = cx + 1, y0 = cy, y1 = cy + 1;
    while (x0 > 0 && on(x0 - 1, cy)) x0--;
    while (x1 < 256 && on(x1, cy)) x1++;
    while (y0 > 0 && on(cx, y0 - 1)) y0--;
    while (y1 < 192 && on(cx, y1)) y1++;
    if (x1 - x0 < 48 || y1 - y0 < 48) return false;
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++)
            if (!on(x, y)) return false;
    rect[0] = x0, rect[1] = y0, rect[2] = x1, rect[3] = y1;
    return true;
}

// Where a window (rect: x0, y0, x1, y1, exclusive, on the screen `px`) can be made n columns wider
// without a seam, the n columns from there drawn twice: inside its longest run of columns alike top
// to bottom (a level-up window's between its stats' names and their numbers), with a column of the
// run on each side of them. -1 if no run is long enough.
inline int PlainColumns(const uint32_t* px, const int rect[4], int n)
{
    if (!px || n < 1) return -1;
    auto alike = [&](int a, int b) {
        for (int y = rect[1]; y < rect[3]; y++)
            if ((px[y * 256 + a] & 0xFFFFFF) != (px[y * 256 + b] & 0xFFFFFF)) return false;
        return true;
    };
    int best = 0, bestStart = -1, run = 1;
    for (int x = rect[0] + 1; x < rect[2]; x++)
    {
        run = alike(x - 1, x) ? run + 1 : 1;
        if (run > best) best = run, bestStart = x - run + 1;
    }
    return best >= n + 2 ? bestStart + (best - n) / 2 : -1;
}

// Whether a Pokestar Studios shoot's speech bubbles are on the touch screen (StudioLinesScene): their
// near-white insides below the status bar, some 5,000 pixels each. Not while the battle's idle Poke
// Ball is still there as the choice begins, nor while the screen fades from black into them (master
// brightness: they are grey then). `going`: once they have been shown, any light colour counts, for
// the line picked flashing blue, the others greying as they go and the picked one left over the Ball.
inline bool StudioBubblesShown(const ScreenImage& touch, bool going = false)
{
    if (!touch.pixels) return false;
    int light = 0;
    for (int i = 16 * 256; i < 192 * 256 && light < 2000; i++)
    {
        const uint32_t c = touch.pixels[i];
        const int r = (c >> 16) & 0xFF, g = (c >> 8) & 0xFF, b = c & 0xFF;
        light += going ? r + g + b > 400 : r > 200 && g > 200 && b > 200;
    }
    return light >= 2000;
}

// A Pokestar Studios film played in the theater (Black 2 and White 2): the battle on the top screen
// letterboxed, its 3D between two black bands of the backdrop (rows 0-7 and 158-191), the film's
// subtitles on the lower one. Whether the top screen is so, and where the bands end: rows from the
// top (4 to 40 of them) and from the bottom (16 to 64, which may carry 2D: the subtitles) with no
// 3D in them and their backdrop black, and something other than that black on the first row
// between them. (A battle has its arena on its top rows; a fade to black has no rows between.)
inline bool FilmLetterbox(const ScreenImage& top, int& barTop, int& barBottom)
{
    barTop = 0;
    barBottom = 192;
    if (!top.pixels || !top.flags) return false;
    auto bar = [&](int y, bool words) {
        for (int x = 0; x < 256; x++)
        {
            const uint8_t cl = LayerClass(top.flags[y * 256 + x]);
            const uint32_t c = top.pixels[y * 256 + x];
            if (cl == LAYER_3D) return false;
            if (cl == LAYER_BACKDROP ? ((c >> 16) & 0xFF) + ((c >> 8) & 0xFF) + (c & 0xFF) > 48 : !words) return false;
        }
        return true;
    };
    while (barTop < 41 && bar(barTop, false)) barTop++;
    while (barBottom > 127 && bar(barBottom - 1, true)) barBottom--;
    return barTop >= 4 && barTop <= 40 && 192 - barBottom >= 16 && 192 - barBottom <= 64 && !bar(barTop, true);
}

// Whether the Options screen has a panel up over the middle of its other screen: Boundless Black
// 2's Definitive Edition's JUKEBOX, its list of songs or the keyboard to search it, on BG0 over
// x 8-247 and rows 8-130 (the screen's pattern behind it is BG1; Black 2's has nothing there but
// that pattern, its explanation's box below, BG0 over rows 146-188). Rows 40 and 100 are taken.
inline bool OptionsPanel(const ScreenImage& top)
{
    if (!top.flags) return false;
    for (int y : { 40, 100 })
    {
        int bg0 = 0;
        for (int x = 0; x < 256; x++) bg0 += LayerClass(top.flags[y * 256 + x]) == LAYER_BG0;
        if (bg0 < 192) return false;
    }
    return true;
}

// Black 2 and White 2's X menu over the overworld on one view, made of the game's own pieces. The touch
// screen holds up to six buttons, two to a row (126 x 44 pixels each from x 2 and 130, rows 48 apart from
// y 22; the menu fills them row by row) on a grid pattern, and along its foot a bar (rows 165-191) with the
// red cross that closes the menu (x 229-242). Here:
//   - the overworld a little darker behind the menu;
//   - the bar across the foot of the view, its cross at the right end (touched, it closes the menu), its
//     plain middle (one column) widened;
//   - the buttons in their own shapes (the pattern around them left out), in the game's own grid so that
//     the D-pad moves the highlight where it looks like it should, flush in the view's bottom right corner
//     on the bar, each with a shadow down and to the right; each with its icon (completed) at its left and its
//     name beside it, each column's buttons as much narrower as that leaves them room for (FieldMenuPlan);
// all at a whole number of output pixels per DS pixel (`unit`: MergedUnit; twice the DS's own on a Steam
// Deck) so that the pixel art stays sharp. As the menu comes up the buttons slide in from the right, a row
// after the one above, the bar rises from the foot of the view and the darkening fades in; as it goes the
// darkening fades out. `now`: the frame. False while the touch screen has no buttons (the menu opening or
// closing).
struct FieldMenuMotion
{
    bool seen = false;
    uint32_t shownFrom = 0, shownLast = 0; // the frames the buttons came up and were last there
    // Per slot (row * 2 + column): which of FieldMenuIcons its icon is, from while the slot is not chosen (the
    // chosen button's icon is drawn in other colours, two rows higher); -1 until then, or for an icon not known.
    int8_t kind[6] = { -1, -1, -1, -1, -1, -1 };
};
inline FieldMenuMotion& FieldMenuNow() { static FieldMenuMotion m; return m; }

enum
{
    FieldMenuIconGap = 8,  // between an icon and its name
    FieldMenuInset = 2,    // the icons in from the button's inside, at its left
    FieldMenuMargin = 5,   // at least, right of the widest icon and name in a column
    FieldMenuCut = 82,     // where a button is made narrower: columns taken out from here (plain face from x 81, right
                           // of its stripe and the chosen button's short second one, up to x 120)
    FieldMenuMostTrim = 38,
};

// The face of an X menu button with nothing on it at (x, y) of its slot, where icons go (x 3-35, rows 3-39),
// as it is at x 36, right of every icon: along the top the tab's lines (rows 3-5), along the foot the frame's
// inner line (row 39), and between them the face's dark colour from x 4 (as on row 38, plain left of the
// face's stripe) and the frame's inner line down x 3 (as along row 39). The chosen button's icon bobs from a
// row above where it is otherwise to two below: into the tab's lines, and the Pokedex's (the tallest) over
// rows 38 and 39, where the face was once read (its own colours then taken for the face's: the icon left out,
// or drawn without its outline over stripes of its colours).
inline uint32_t FieldMenuFace(const ScreenImage& touch, int bx, int by, int x, int y)
{
    const int row = y >= 6 && y <= 38 ? (x == 3 ? 39 : 38) : y;
    return touch.pixels[(by + row) * 256 + bx + 36] & 0xFFFFFF;
}

// Black 2's six X menu icons, each completed by hand. The game draws every icon as if it ran on under the
// button's left edge: cut at x 3 of its slot (the sprite's art itself stops there), which beside its name in
// the middle of the button looked half drawn. Each is known by the size of what shows of it (from x 3: w
// columns, h rows; the chosen button's is the same drawing two rows higher, in other colours); what is drawn
// at its left (`missing` columns) carries its own lines on in its own way to where they meet:
//   - the Poke Ball: its right side mirrored (a ball, its band and button a little left of the middle);
//   - the Pokedex: its left corner, the rim down its upper left edge and the thick rim along its lower one;
//   - the Bag: its left side, an outline straight down like its right one, the lines across the bag (the
//     top's, the flap's lower edge, the pocket's, the bottom) running into it;
//   - the trainer card: its top edge on to its top left corner, its left edge down from there parallel to its
//     right one, and its three lines of writing on to a pixel short of that edge;
//   - the report (SAVE): its page's left edge on down to the corner where the curl along its foot comes up
//     to meet it;
//   - the DS (OPTIONS): its lower half's left corner, where the rim down its upper left edge meets the thick
//     one along its lower edge (its lower screen then in the middle of it, as its upper is in its upper half).
// `rows`: per row from the icon's top (fewer: none below), the columns left of x 3 from the furthest, then x
// 3 itself (the icon's own first column, drawn again: on the chosen button the highlight's frame covers it):
// '.' nothing, '#' the icon's dark colour (its rim and inside), 'L' its light one, 's' its shade, 'm' (the
// Poke Ball's) its middle one; `colours`: where each of those four is in the icon (column from x 3, row from
// its top, clear of the tab's lines), read from it each frame (the chosen button's icon is in other colours).
struct FieldMenuIcon
{
    int w, h, missing;
    int8_t colours[4][2];
    const char* rows[32];
};
inline const FieldMenuIcon FieldMenuIcons[6] = {
    { 20, 24, 4, { { 2, 6 }, { 16, 6 }, { 17, 6 }, { 17, 7 } }, // POKEMON
      { ".....", ".....", "....#", "...##", "..##L", "..#ms", ".#sL#", ".#ms#", "#sL##", "#ms##", "#Ls##", "#Lms#",
        "#LLLm", "#LsmL", "#ms#s", "#sL##", ".#ms#", ".#sL#", "..#ms", "..##L", "...##", "....#" } },
    { 23, 32, 6, { { 3, 6 }, { 4, 6 }, { 10, 6 }, { 10, 6 } }, // POKEDEX
      { ".......", ".......", ".......", ".......", ".......", ".......", ".......", ".......", ".......", ".......",
        ".......", "......#", "......#", ".....#s", ".....#L", "....#sL", "....#LL", "...#sss", "...#L##", "..#ss##",
        "..#L###", ".#ss###", ".#L####", "#sLLs##", "#sLLLLs", ".##sLLL", "...##sL", ".....##" } },
    { 25, 25, 3, { { 6, 6 }, { 2, 6 }, { 4, 6 }, { 4, 6 } }, // BAG
      { "....", ".###", "#LLs", "#Lss", "#L##", "#Lss", "#LLL", "#Lss", "#L##", "#L##", "#L##", "#L##", "#Lss",
        "#LLL", "#LLL", "#Lss", "#L##", "#L##", "#L##", "#LLs", ".##s", "...#" } },
    { 27, 26, 8, { { 4, 6 }, { 2, 6 }, { 3, 6 }, { 3, 6 } }, // trainer card
      { ".........", ".........", ".........", ".........", ".........", "........#", "....###sL", "####sLLs#",
        "#sLLs####", ".#L#####s", ".#ss#sLLs", "..#L#####", "..#ss#sLL", "...#L####", "...#ss#sL", "....#L###",
        "....#ss##", ".....#L##", ".....#ss#", "......#L#", "......#ss", ".......#L", ".......#s", "........#",
        "........#" } },
    { 24, 25, 6, { { 2, 6 }, { 7, 6 }, { 5, 6 }, { 5, 6 } }, // SAVE
      { ".......", ".......", ".......", ".......", ".......", "......#", "......#", "......s", "......L", "....#ss",
        "....#L#", "...#ss#", "...#L##", "..#ss##", "..#L###", ".#ss###", ".#L####", "#sLs###", "#sLLLs#", ".##sLLL",
        "...##sL", ".....##" } },
    { 27, 28, 10, { { 6, 6 }, { 12, 6 }, { 7, 6 }, { 7, 6 } }, // OPTIONS
      { "...........", "...........", "...........", "...........", "...........", "...........", "...........",
        "...........", "...........", "...........", "...........", "...........", "...........", ".........##",
        ".......##sL", ".....##sLs#", "...##sLs###", ".##sLs####s", "##sLLLLs##s", "..##sLLLLs#", "....##sLLLL",
        "......##sLL", "........##s", "..........#" } },
};

// An X menu button's name and icon (its name on BG2 over the button (BG1), its icon a sprite at its left).
// The game writes every name from x 48 of its slot and puts every icon against the button's left edge, so
// the short names (BAG, SAVE) stood left of the button's middle with the button empty right of them, every
// icon well apart from its name (18-25 pixels) and cut off at its left (FieldMenuIcons); drawn on their
// own, without the grid around them, that showed. Here the icon, completed, goes FieldMenuInset in from the
// button's left (as in every button of its column, which is as wide as its widest icon and name need), and
// the name FieldMenuIconGap pixels after it.
//   Where the name was, the button's face is drawn again from below it along the face's 45-degree stripe
// (dark left of it, lighter right; the chosen button's in blues), which lines that stripe up: from rows below
// the name down to row 36 (rows 37-38 of the chosen button have a second, short stripe), in as many bands as
// that takes. Where the icon was (left of that stripe) the face is plain (FieldMenuFace), and the icon is
// what differs from it. On the chosen button the whole face is a sprite too (the game draws the highlight
// over the button), so its icon is cut from it by the face's colours (`keys`, up to four) rather than as the
// sprite layer.
// Relative to the slot: the name at (x, y), w x h; each band's first row, rows and the distance its face is
// taken from (down and right); the icon's visible part from x 3 (iw wide; on the chosen button its first
// column is the highlight's frame) and rows iy-iy+ih-1, which of FieldMenuIcons it is (`kind`, -1 for one not
// known, drawn as it is) and the columns drawn at its left (`missing`). `kind` keeps which icon the slot's is
// from when it was not chosen. False for a slot whose name was not found, whose face could not be drawn again
// under it, or whose name and icon together would not fit inside the button.
struct FieldMenuPlan
{
    int x = 0, y = 0, w = 0, h = 0;
    int bands = 0;
    int band[3][3] = {};
    bool icon = false, chosen = false;
    int iy = 0, iw = 0, ih = 0, kind = -1, missing = 0;
    int most = 1 << 20; // the furthest right the icon and name can start (FieldMenuPlanFor)
    uint32_t keys[4] = { 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF };
    // The icon (completed) and the name together, and where the name starts in that.
    int Width() const { return Lead() + w; }
    int Lead() const { return icon ? missing + iw + FieldMenuIconGap : 0; }
};
inline bool FieldMenuPlanFor(const ScreenImage& touch, int bx, int by, int8_t& kind, FieldMenuPlan& p)
{
    p = FieldMenuPlan();
    if (!touch.flags || !touch.pixels) return false;
    auto at = [&](int x, int y) { return touch.pixels[(by + y) * 256 + bx + x] & 0xFFFFFF; };
    int x0 = 126, y0 = 44, x1 = -1, y1 = -1, iy0 = 44, ix1 = -1, iy1 = -1;
    for (int y = 0; y < 44; y++)
        for (int x = 0; x < 126; x++)
        {
            if (LayerClass(touch.flags[(by + y) * 256 + bx + x]) == LAYER_BG2)
                x0 = std::min(x0, x), y0 = std::min(y0, y), x1 = std::max(x1, x), y1 = std::max(y1, y);
            else if (x >= 3 && x < 36 && y >= 3 && y < 40 && at(x, y) != FieldMenuFace(touch, bx, by, x, y))
                iy0 = std::min(iy0, y), ix1 = std::max(ix1, x), iy1 = std::max(iy1, y);
        }
    if (x1 < 0 || y0 < 12) return false;
    p.x = x0, p.y = y0, p.w = x1 - x0 + 1, p.h = y1 - y0 + 1;
    const int room = 36 - y1;
    if (room < 1) return false;
    for (int y = y0; y <= y1; y += room)
    {
        const int last = std::min(y1, y + room - 1), down = 36 - last;
        if (p.bands == 3 || x1 + down > 120) return false;
        p.band[p.bands][0] = y, p.band[p.bands][1] = last - y + 1, p.band[p.bands][2] = down;
        p.bands++;
    }
    if (ix1 < 0) return true;
    p.icon = true;
    p.iy = iy0, p.iw = ix1 - 2, p.ih = iy1 - iy0 + 1;
    p.chosen = LayerClass(touch.flags[(by + 30) * 256 + bx + 100]) == LAYER_OBJ;
    if (!p.chosen || kind < 0)
    {
        int known = -1;
        for (int i = 0; i < 6; i++)
            if (FieldMenuIcons[i].w == p.iw && FieldMenuIcons[i].h == p.ih) known = i;
        if (!p.chosen) kind = (int8_t)known;
        p.kind = known;
    }
    else p.kind = kind;
    p.missing = p.kind >= 0 ? FieldMenuIcons[p.kind].missing : 0;
    if (p.Width() > 117 - 4) return false; // (too long to go beside its icon inside the button)
    // Above row 12 the button is only its tab (the face reaching x 32 + row, left of the tab's slanted edge;
    // right of it the button's top edge), and the icon goes two rows higher when chosen, as the game draws it:
    // `most` keeps the icon's top inside the tab then (and so in the same place chosen or not).
    for (int y = p.iy; y < p.iy + p.ih; y++)
    {
        const int row = y - (p.chosen ? 0 : 2);
        if (row >= 12) break;
        for (int x = 3 + p.iw - 1; x >= 3; x--)
            if (at(x, y) != FieldMenuFace(touch, bx, by, x, y))
            {
                p.most = std::min(p.most, 35 + row - p.missing - x);
                break;
            }
    }
    int n = 0;
    for (int y = p.iy; p.chosen && y < p.iy + p.ih; y++)
        for (int x = 3; x < 3 + p.iw; x++)
        {
            const uint32_t face = FieldMenuFace(touch, bx, by, x, y);
            if (std::find(p.keys, p.keys + n, face) != p.keys + n) continue;
            if (n == 4) { p.icon = false; return true; }
            p.keys[n++] = face;
        }
    return true;
}

inline bool FieldMenu(Scene& sc, const ScreenImage& touch, float viewLeft, float viewRight, float unit, uint32_t now)
{
    FieldMenuMotion& m = FieldMenuNow();
    const uint32_t* px = touch.pixels;
    struct Slot { int row, col; FieldMenuPlan plan; bool planned; };
    std::vector<Slot> slots;
    int rows = 0;
    auto at = [&](int x, int y) { return px[y * 256 + x] & 0xFFFFFF; };
    // Only while the bar has its cross (x 229-242, rows 174-185) over its plain colour, and its shading
    // (lighter on row 170 than on row 180): the game puts the bar away first as the menu closes, flat for a
    // frame (its cross still on it; drawn, the bar went flat under the menu) and then gone, two frames before
    // the buttons slide off, their icons left behind in a frame between (drawn, the icons were on the wrong
    // buttons).
    const bool up = px && at(235, 180) != at(0, 180) && at(220, 180) == at(0, 180) && at(0, 170) != at(0, 180);
    for (int row = 0; row < 3 && up; row++)
        for (int col = 0; col < 2; col++)
        {
            // A button in its place: its frame (light, blue on the one chosen) down its left edge, along the
            // top of its tab and along its foot, inside an outline of another colour down its left edge and
            // under its foot (on row 42 of its slot), the pattern below that. (The game slides the buttons up
            // into their places as the menu opens and down off the screen as it closes, the icons left where
            // they are: cut in their places, those frames showed buttons cut through and icons on the pattern.)
            const int bx = col ? 130 : 2, by = 22 + row * 48;
            const uint32_t frame = at(bx + 2, by + 20), outline = at(bx, by + 20), below = at(bx + 60, by + 43);
            const int lum = (((frame >> 16) & 0xFF) + ((frame >> 8) & 0xFF) + (frame & 0xFF)) / 3;
            if (lum > 100 && frame != outline && at(bx + 3, by + 4) == frame && at(bx + 60, by + 40) == frame &&
                at(bx + 60, by + 42) == outline && below != outline && below != frame)
            {
                slots.push_back({ row, col, {}, false });
                rows = row + 1;
            }
        }
    auto ease = [](float t) { t = std::clamp(t, 0.0f, 1.0f); return 1 - (1 - t) * (1 - t) * (1 - t); };
    const float darkest = 77; // (30%)
    auto darken = [&](float amount) {
        Element dim = FillRect(viewLeft, 0, (int)std::ceil(viewRight - viewLeft), 192, 0x000000);
        dim.alpha = (uint8_t)(darkest * amount);
        if (dim.alpha) sc.items.push_back(dim);
    };
    if (slots.empty())
    {
        if (m.seen && now >= m.shownLast && now - m.shownLast < 8) darken(1 - (now - m.shownLast) / 8.0f);
        return false;
    }
    if (!m.seen || now < m.shownLast || now - m.shownLast > 2)
    {
        m.shownFrom = now;
        std::fill(m.kind, m.kind + 6, (int8_t)-1);
    }
    m.seen = true;
    m.shownLast = now;
    const float t = (float)(now - m.shownFrom);
    const int k = unit > 0 ? std::max(1, (int)std::lround(unit * 0.48f)) : 0;
    const float s = k ? k / unit : 0.48f; // (base pixels per DS pixel)
    const float rise = ease(t / 6);
    darken(rise);
    const float barTop = 192 - 27 * s;
    // Each button's name and icon (FieldMenuPlan); a column's buttons narrower by as many columns (out of the
    // plain face from x FieldMenuCut) as leaves FieldMenuInset left of its widest icon and name and
    // FieldMenuMargin right of them, so that a column of short names (BAG, SAVE) has no wide empty face beside
    // them. A column without
    // buttons is as narrow as the other. Any button whose name was not found is drawn as the game has it, and
    // none narrower.
    int widest[2] = { 0, 0 };
    bool all = true, used[2] = { false, false };
    for (Slot& slot : slots)
    {
        const int bx = slot.col ? 130 : 2, by = 22 + slot.row * 48;
        slot.planned = FieldMenuPlanFor(touch, bx, by, m.kind[slot.row * 2 + slot.col], slot.plan);
        all = all && slot.planned;
        used[slot.col] = true;
        if (slot.planned) widest[slot.col] = std::max(widest[slot.col], slot.plan.Width());
    }
    int trims[2] = { 0, 0 };
    for (int col = 0; col < 2 && all; col++)
        trims[col] = std::clamp(117 - widest[col] - FieldMenuInset - FieldMenuMargin, 0, (int)FieldMenuMostTrim);
    if (!used[0]) trims[0] = trims[1];
    if (!used[1]) trims[1] = trims[0];
    // A button shows x 0-124 of its slot, less the columns taken out, rows 2-42 (a tab at its top left, rows
    // 2-7, over the rest from row 8); the grid's pattern (its two colours) around it is left out. Flush in the
    // view's bottom right corner: against its right edge and on the bar; 3 between the columns as in the game.
    const uint32_t pattern = px[21 * 256 + 1] & 0xFFFFFF, lines = px[20 * 256 + 1] & 0xFFFFFF;
    const float right = viewRight, foot = barTop;
    const int lastFoot = 22 + (rows - 1) * 48 + 43;
    for (const Slot& slot : slots)
    {
        const int bx = slot.col ? 130 : 2, by = 22 + slot.row * 48, trim = trims[slot.col];
        const FieldMenuPlan& plan = slot.plan;
        const float in = ease((t - slot.row) / 6);
        const float x = right - (125 - trims[1]) * s - (slot.col ? 0 : (128 - trim) * s) + (1 - in) * 48 * s,
                    y = foot - (lastFoot - by) * s;
        const uint8_t alpha = (uint8_t)(255 * std::min(1.0f, in * 1.5f));
        Element shadow = FillRect(x + 2 * s, y + 10 * s, 125 - trim, 35, 0x000000);
        shadow.scale = s;
        shadow.alpha = (uint8_t)(96 * in);
        if (shadow.alpha) sc.items.push_back(shadow);
        if (!alpha) continue;
        auto piece = [&](int sx, int sy, int w, int h, int toX, int toY) {
            Element e = Crop(1, bx + sx, by + sy, w, h);
            e.scale = s;
            e.dx = x + toX * s;
            e.dy = y + toY * s;
            e.crisp = true;
            e.alpha = alpha;
            return e;
        };
        // The face over where the name was (under the button, which leaves the name out).
        for (int i = 0; slot.planned && i < plan.bands; i++)
        {
            const int first = plan.band[i][0], bandRows = plan.band[i][1], down = plan.band[i][2];
            sc.items.push_back(piece(plan.x + down, first + down, plan.w, bandRows, plan.x, first));
        }
        // The button: its left part, then its right end moved in by the columns taken out.
        for (int part = 0; part < 2; part++)
        {
            if (part && !trim) break;
            const int from = part ? FieldMenuCut + trim : 0, w = trim ? (part ? 126 - from : (int)FieldMenuCut) : 126;
            Element b = piece(from, 0, w, 44, part ? (int)FieldMenuCut : 0, 0);
            b.keys[0] = pattern;
            b.keys[1] = lines;
            b.keyRing = 8;
            if (slot.planned) b.drop = LAYER_BG2;
            sc.items.push_back(b);
        }
        if (!slot.planned) continue;
        // The icon FieldMenuInset in from the button's inside (from x 4), as in every button of the column, or
        // as far right as the icon can go (FieldMenuPlan::most); the name after it.
        const int start = std::min(4 + (int)FieldMenuInset, plan.most);
        Element word = piece(plan.x, plan.y, plan.w, plan.h, start + plan.Lead(), plan.y);
        word.drop = (uint8_t)~LAYER_BG2;
        sc.items.push_back(word);
        if (!plan.icon) continue;
        // The face over where the icon was: a row at a time across the tab's lines and the frame's line along
        // the foot, between them a column of a colour at a time.
        auto face = [&](int fx, int fy, int w, int h, uint32_t rgb) {
            Element f = FillRect(x + fx * s, y + fy * s, w, h, rgb);
            f.scale = s;
            f.alpha = alpha;
            sc.items.push_back(f);
        };
        const int faceFrom = std::max(plan.iy, 6), iconEnd = plan.iy + plan.ih, faceTo = std::min(iconEnd, 39);
        for (int r = plan.iy; r < iconEnd; r++)
            if (r < 6 || r >= 39) face(3, r, plan.iw, 1, FieldMenuFace(touch, bx, by, 3, r));
        for (int c = 3; faceFrom < faceTo && c < 3 + plan.iw;)
        {
            const uint32_t rgb = FieldMenuFace(touch, bx, by, c, faceFrom);
            int run = 1;
            while (c + run < 3 + plan.iw && FieldMenuFace(touch, bx, by, c + run, faceFrom) == rgb) run++;
            face(c, faceFrom, run, faceTo - faceFrom, rgb);
            c += run;
        }
        // The icon, and left of it what completes it (and its own first column again), a run of a colour at a
        // time, its colours read from it.
        Element i = piece(3, plan.iy, plan.iw, plan.ih, start + plan.missing, plan.iy);
        if (plan.chosen) std::copy(plan.keys, plan.keys + 4, i.keys);
        else i.drop = (uint8_t)~LAYER_OBJ;
        sc.items.push_back(i);
        if (plan.kind < 0) continue;
        const FieldMenuIcon& known = FieldMenuIcons[plan.kind];
        uint32_t colour[4];
        for (int c = 0; c < 4; c++) colour[c] = at(bx + 3 + known.colours[c][0], by + plan.iy + known.colours[c][1]);
        for (int r = 0; r < plan.ih; r++)
        {
            const char* row = r < 32 ? known.rows[r] : nullptr;
            if (!row) continue;
            for (int c = 0; row[c];)
            {
                const char* roles = "#Lsm";
                const char* role = std::strchr(roles, row[c]);
                int run = 1;
                while (row[c + run] == row[c]) run++;
                if (role && row[c] != '.') face(start + plan.missing - known.missing + c, plan.iy + r, run, 1, colour[role - roles]);
                c += run;
            }
        }
    }
    // The bar last, over the lowest buttons' shadows.
    Element bar = Crop(1, 0, 165, 1, 27);
    bar.scale = s;
    bar.stretchX = (viewRight - viewLeft) / s;
    bar.dx = viewLeft;
    bar.dy = barTop + (1 - rise) * 27 * s;
    bar.crisp = true;
    sc.items.push_back(bar);
    Element cross = Crop(1, 220, 165, 36, 27);
    cross.scale = s;
    cross.dx = viewRight - 36 * s;
    cross.dy = bar.dy;
    cross.crisp = true;
    sc.items.push_back(cross);
    return true;
}

// A choice on the touch screen in a battle, its question on the top screen ("Will you switch your
// Pokemon?"): two bars (BG1, long hexagons as the moves are, x 9-246, rows 34-77 and 82-125, their
// words on BG2) with the backdrop around them, the cursor's brackets (sprites) beside the one it
// is on. As the moves are: in their own shapes on the message box's band (rows bandTop to bandTop
// + bandHeight), right of the question, as tall as the band (0.44, smaller if the question leaves
// less room), instead of the touch screen's pieces already in the scene, and only once they are in
// their places (the bars' insides in the middle below their words, the backdrop between them and
// beside them): not the Ball turning into them, before. False when they are not in their places
// (the scene then has no pieces of the touch screen).
inline bool ChoiceBars(Scene& sc, float right, const ScreenImage* screens, float bandTop, float bandHeight)
{
    sc.items.erase(std::remove_if(sc.items.begin(), sc.items.end(), [](const Element& e) { return e.screen == 1; }),
        sc.items.end());
    const uint8_t* fl = screens[1].flags;
    auto layer = [&](int x, int y) { return LayerClass(fl[y * 256 + x]); };
    if (!fl || layer(128, 70) != LAYER_BG1 || layer(128, 118) != LAYER_BG1 || layer(128, 80) != LAYER_BACKDROP ||
        layer(0, 80) != LAYER_BACKDROP || layer(255, 80) != LAYER_BACKDROP)
        return false;
    const float s = std::max(0.36f, std::min(0.44f, (right - (MessageEnd(screens[0]) + 4)) / 256));
    Element bars = Crop(1, 0, 32, 256, 96);
    bars.scale = s;
    bars.dx = right - 256 * s;
    bars.dy = bandTop + (bandHeight - 96 * s) / 2;
    bars.drop = LAYER_BACKDROP;
    sc.items.push_back(bars);
    return true;
}

// Where the parties' rows of balls go (top screen pixels; a right edge < 0: not drawn).
struct PartyPlaces { float foeRight = -1, foeTop = 0, mineRight = -1, mineTop = 0; };

// The parties' rows of balls (sprites: a ball for each Pokemon, a dot for each empty place),
// which every one of these menus has, the foe trainer's above the buttons and the player's below
// them: not with the buttons but by the HP boxes, as the game's own bars of balls show them as a
// trainer battle starts. The foe's under the foes' boxes, as large as they are; the player's
// under the player's (in a single battle: in the others its boxes reach the band) at 0.75,
// between the box and the band. foe, mine: their pieces of the touch screen.
inline void PartyRows(Scene& sc, const PartyPlaces& party, Element foe, Element mine)
{
    const uint8_t allBackgrounds = LAYER_BG0 | LAYER_BG1 | LAYER_BG2 | LAYER_BG3 | LAYER_BACKDROP;
    if (party.foeRight >= 0)
    {
        foe.dx = party.foeRight - foe.sw;
        foe.dy = party.foeTop;
        foe.drop = allBackgrounds;
        foe.crisp = true;
        sc.items.push_back(foe);
    }
    if (party.mineRight >= 0)
    {
        mine.scale = 0.75f;
        mine.dx = party.mineRight - mine.sw * mine.scale;
        mine.dy = party.mineTop;
        mine.drop = allBackgrounds;
        sc.items.push_back(mine);
    }
}

// The strip's rounded buttons: the command menu's (Commands) and the ones below the moves (back,
// SHIFT, the rotation's), as the battle's other buttons are rounded (the moves, the Pokemon a
// move is aimed at, the party). Each is in the colours of the game's own button, read off the
// touch screen every frame (its inside, its outline), so that it lights up as the game's does
// while it is pressed and dims with it, with the game's own label or icon on it: its colours and
// its light greys, the dark around them left out. A click anywhere on one goes to the game's
// button.
struct RoundButton
{
    int label[4];            // its label or icon on the touch screen (x, y, w, h)
    int touch[4];            // where a click on it goes (x, y, w, h: inside the game's button)
    int fill[2];             // where its inside is read (4 x 4 pixels of its pattern, averaged)
    int outline[2];          // where its outline is read
    uint32_t outlineColour;  // ... its colour where a sprite covers that pixel
    float labelScale;        // the label's size, times the grid's
    uint32_t key;            // a colour of the label's surroundings not drawn either (0: none)
    bool plain;              // the label drawn whole (the dark around it is the inside's colour)
};

// The rounded button b in the view's rectangle (x, y, w, h), its label at s * b.labelScale, shift
// view pixels right of the middle. The label's left edge in the view.
inline float Round(Scene& sc, const ScreenImage& touch, const RoundButton& b, float x, float y, float w, float h,
    float s, float shift = 0, int labelScreen = 1, uint8_t labelDrop = 0)
{
    const uint32_t* px = touch.pixels;
    const uint8_t* fl = touch.flags;
    unsigned r = 0, g = 0, bl = 0;
    for (int j = 0; j < 4; j++)
        for (int i = 0; i < 4; i++)
        {
            const uint32_t c = px[(b.fill[1] + j) * 256 + b.fill[0] + i];
            r += (c >> 16) & 0xFF;
            g += (c >> 8) & 0xFF;
            bl += c & 0xFF;
        }
    r /= 16; g /= 16; bl /= 16;
    Element e = FillRect(x, y, 1000, (int)std::lround(1000 * h / w), r << 16 | g << 8 | bl);
    e.scale = w / 1000;
    e.border = true;
    const int o = b.outline[1] * 256 + b.outline[0];
    e.borderColor = fl && LayerClass(fl[o]) == LAYER_OBJ ? b.outlineColour : px[o] & 0xFFFFFF;
    e.borderRadius = 2.5f;
    sc.items.push_back(e);
    // (At most as large as leaves it 3 grid pixels clear of the button's sides.)
    const float ls = std::min({ s * b.labelScale, (w - 6 * s) / b.label[2], (h - 6 * s) / b.label[3] });
    Element l = Crop(labelScreen, b.label[0], b.label[1], b.label[2], b.label[3]);
    l.drop = labelDrop;
    l.scale = ls;
    l.dx = x + (w - b.label[2] * ls) / 2 + shift;
    l.dy = y + (h - b.label[3] * ls) / 2;
    if (!b.plain)
    {
        // (Greys as light as the inside and a little lighter: the dark around the label, and
        // any outlines of its letters.)
        l.keyGrey = (int)std::max({ r, g, bl }) + 40;
        if (b.key) l.keys[0] = b.key;
    }
    sc.items.push_back(l);
    return l.dx;
}

// The cursor's brackets (sprites, 16 x 16 at the corners of its box x0-x1, y0-y1 on the touch
// screen, their outlines included) at the corners of the view's rectangle (x, y, w, h), 3 grid
// pixels outside it, at the grid's scale s. (mirrorRight: the right ones drawn as the left ones
// turned over, as the game draws them, where other sprites are under the right ones: Boundless
// Black 2's TERRAIN and WEATHER boxes, Black2FieldEffects.)
inline void Brackets(Scene& sc, int x0, int y0, int x1, int y1, float x, float y, float w, float h, float s, bool mirrorRight = false)
{
    for (int k = 0; k < 4; k++)
    {
        const bool right = k & 1, down = k & 2;
        const bool mirror = right && mirrorRight && x0 >= 1;
        const int sx = std::clamp(right && !mirror ? x1 - 14 : x0 - 1, 0, 240), sy = std::clamp(down ? y1 - 14 : y0 - 1, 0, 176);
        // (The box's corner pixel on the rectangle's corner pixel, moved out.)
        const float cx = right ? x + w - s + 3 * s : x - 3 * s, cy = down ? y + h - s + 3 * s : y - 3 * s;
        Element e = Crop(1, sx, sy, 16, 16);
        e.scale = s;
        e.dx = cx - ((right ? x1 : x0) - (mirror ? x1 - 14 : sx)) * s;
        e.dy = cy - ((down ? y1 : y0) - sy) * s;
        e.flipX = mirror;
        e.drop = LAYER_BG0 | LAYER_BG1 | LAYER_BG2 | LAYER_BG3 | LAYER_BACKDROP;
        sc.items.push_back(e);
    }
}

// Where a click on the view's rectangle (x, y, w, h) goes: onto t (x, y, w, h) of the touch
// screen, laid over it and not drawn.
inline void TouchArea(Scene& sc, const int t[4], float x, float y, float w, float h)
{
    Element e = Crop(1, t[0], t[1], t[2], t[3]);
    e.dx = x;
    e.dy = y;
    e.scale = h / t[3];
    e.stretchX = w / (t[2] * e.scale);
    e.alpha = 0;
    sc.items.push_back(e);
}

// Pieces of the touch screen kept from earlier frames, drawn where the game covers them now.
struct KeptTab
{
    uint32_t* pixels = nullptr; int screen = -1; bool valid = false;
    // The FIGHT! button's label as it was last seen whole (at its place on the touch screen):
    // labelValid, of the label at label[] (x, y, w, h). Commands.
    bool labelValid = false; int label[4] = {};
};
// The one main.cpp keeps (its g_keptTab as screen 7), for the WEATHER tab and the FIGHT! label.
inline KeptTab& Kept() { static KeptTab k; return k; }

// The command menu as the strip draws it, in both games: FIGHT!, BAG, RUN and POKEMON as rounded
// buttons (Round) on the moves' grid, so that the menu and the moves take the same rows of the
// band: FIGHT! across the upper row and BAG, RUN and POKEMON under it, left to right, as the
// touch screen has them (the D-pad moves the cursor as it looks). FIGHT! has the icons of the
// player's Pokemon in a double or triple battle beside its label (the one being given its
// command lit), as the touch screen has them below it. The cursor's brackets come to the corners
// of the button it is on.
struct CommandLook
{
    int cell[4][4];          // FIGHT!, BAG, RUN, POKEMON on the moves' grid (x, y, w, h)
    RoundButton button[4];
    uint32_t cursor;         // the colour of the cursor's brackets
    bool ownWords = false;   // its words not FIGHT, BAG and RUN: shown as the game has them with SUN AND MOON too
};

// The four buttons for `look`, the grid's touch-screen pixel (x, y) at (left + x * s, top + y * s).
inline void Commands(Scene& sc, const ScreenImage& touch, const CommandLook& look, float left, float top, float s,
                     bool mirrorRight = false, bool boundedIcons = false)
{
    const uint32_t* px = touch.pixels;
    const uint8_t* fl = touch.flags;
    if (!px) return;
    if (SmButtons::S().on && !look.ownWords)
    {
        // BATTLE BUTTONS: SUN AND MOON (sm_buttons.h): the four cells' room, the buttons shown
        // FIGHT, POKEMON, BAG, RUN (the cells' FIGHT!, BAG, RUN, POKEMON), each over its game button.
        float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
        for (const auto& c : look.cell)
        {
            x0 = std::min(x0, left + c[0] * s); y0 = std::min(y0, top + c[1] * s);
            x1 = std::max(x1, left + (c[0] + c[2]) * s); y1 = std::max(y1, top + (c[1] + c[3]) * s);
        }
        static const int from[SmButtons::COUNT] = { 0, 3, 1, 2 };
        int t[SmButtons::COUNT][4];
        for (int b = 0; b < SmButtons::COUNT; b++)
            for (int k = 0; k < 4; k++) t[b][k] = look.button[from[b]].touch[k];
        SmButtons::Draw(sc, x0, y0, x1 - x0, y1 - y0, t, false);
        return;
    }
    // The icons of a double or triple battle (sprites, x 78-176, rows 109-125; none in a single
    // battle, the player's row of balls starting at row 127). (iconsTop: Boundless Black 2's
    // larger icons reach up over FIGHT!'s label, from row 92.)
    int ix0 = 256, iy0 = 192, ix1 = -1, iy1 = -1;
    if (fl)
        // Boundless can show unrelated sprites on the outskirts of this crop.
        // Limit the source to the actual badge row; button geometry is unchanged.
        for (int y = boundedIcons ? 109 : 100; y < (boundedIcons ? 126 : 127); y++)
            for (int x = boundedIcons ? 78 : 60; x < (boundedIcons ? 177 : 197); x++)
                if (LayerClass(fl[y * 256 + x]) == LAYER_OBJ)
                {
                    ix0 = std::min(ix0, x); iy0 = std::min(iy0, y);
                    ix1 = std::max(ix1, x); iy1 = std::max(iy1, y);
                }
    // (Their tops: Boundless Black 2's icons are taller and reach up over FIGHT!'s label, from row 97
    // in its Definitive Edition's double battles; from row 109 they showed headless. Row by row up
    // over the icons' own columns, as long as a row has some of them.)
    if (fl && boundedIcons && ix1 >= ix0)
        for (int y = iy0 - 1; y >= 88; y--)
        {
            bool any = false;
            for (int x = ix0; x <= ix1 && !any; x++) any = LayerClass(fl[y * 256 + x]) == LAYER_OBJ;
            if (!any) break;
            iy0 = y;
        }
    const bool icons = ix1 - ix0 >= 8;
    auto rect = [&](int i, float& x, float& y, float& w, float& h) {
        const int* c = look.cell[i];
        x = left + c[0] * s; y = top + c[1] * s; w = c[2] * s; h = c[3] * s;
    };
    for (int i = 0; i < 4; i++)
    {
        float x, y, w, h;
        rect(i, x, y, w, h);
        if (i == 0 && icons)
        {
            // The label and the icons side by side, 10 pixels apart, in the middle together.
            const RoundButton& b = look.button[0];
            const float ls = s * b.labelScale;
            const int iw = ix1 - ix0 + 1, ih = iy1 - iy0 + 1, gap = 10;
            // Where icons cover the label (Boundless Black 2's reach up over it), the label as it was
            // last seen whole, kept; until then without the icons' pieces. (The icons beside it here
            // left their tops on it, and were drawn without them.)
            bool covered = false;
            for (int yy = b.label[1]; yy < b.label[1] + b.label[3] && !covered; yy++)
                for (int xx = b.label[0]; xx < b.label[0] + b.label[2] && !covered; xx++)
                    covered = LayerClass(fl[yy * 256 + xx]) == LAYER_OBJ;
            KeptTab& kept = Kept();
            const bool same = kept.labelValid && !memcmp(kept.label, b.label, sizeof kept.label);
            int labelScreen = 1;
            uint8_t labelDrop = 0;
            if (!covered && kept.pixels)
            {
                for (int yy = b.label[1]; yy < b.label[1] + b.label[3]; yy++)
                    memcpy(kept.pixels + yy * 256 + b.label[0], px + yy * 256 + b.label[0], b.label[2] * 4);
                memcpy(kept.label, b.label, sizeof kept.label);
                kept.labelValid = true;
            }
            else if (covered && same && kept.screen >= 0) labelScreen = kept.screen;
            else if (covered && kept.pixels && kept.screen >= 0)
            {
                // (Not seen whole yet, a double battle's first command: the label with each pixel an
                // icon covers as the nearest one along its row that it doesn't, which mends the
                // underline and the letters' feet, all an icon covers of it. Kept until seen whole.)
                for (int yy = b.label[1]; yy < b.label[1] + b.label[3]; yy++)
                {
                    uint32_t* row = kept.pixels + yy * 256;
                    const uint8_t* frow = fl + yy * 256;
                    for (int xx = b.label[0]; xx < b.label[0] + b.label[2]; xx++)
                    {
                        if (LayerClass(frow[xx]) != LAYER_OBJ) { row[xx] = px[yy * 256 + xx]; continue; }
                        int from = -1;
                        for (int d = 1; d < b.label[2] && from < 0; d++)
                        {
                            if (xx - d >= b.label[0] && LayerClass(frow[xx - d]) != LAYER_OBJ) from = xx - d;
                            else if (xx + d < b.label[0] + b.label[2] && LayerClass(frow[xx + d]) != LAYER_OBJ) from = xx + d;
                        }
                        row[xx] = from >= 0 ? px[yy * 256 + from] : 0x202020;
                    }
                }
                labelScreen = kept.screen;
            }
            else if (covered) labelDrop = LAYER_OBJ;
            const float labelX = Round(sc, touch, b, x, y, w, h, s, -(gap + iw) * ls / 2, labelScreen, labelDrop);
            Element e = Crop(1, ix0, iy0, iw, ih);
            e.scale = ls;
            e.dx = labelX + (b.label[2] + gap) * ls;
            e.dy = y + (h - ih * ls) / 2;
            e.drop = LAYER_BG0 | LAYER_BG1 | LAYER_BG2 | LAYER_BG3 | LAYER_BACKDROP;
            sc.items.push_back(e);
        }
        else
            Round(sc, touch, look.button[i], x, y, w, h, s);
    }
    // The cursor's box: FIGHT!'s is the whole upper part of the screen (the only one that tall);
    // BAG's, RUN's and POKEMON's are below row 120, left, middle and right.
    int x0, y0, x1, y1;
    if (CursorBox(px, look.cursor, x0, y0, x1, y1))
    {
        const int middle = (x0 + x1) / 2;
        const int on = y1 - y0 >= 90 ? 0 : y0 < 120 ? -1 : middle < 85 ? 1 : middle > 171 ? 3 : 2;
        if (on >= 0)
        {
            float x, y, w, h;
            rect(on, x, y, w, h);
            Brackets(sc, x0, y0, x1, y1, x, y, w, h, s, mirrorRight);
        }
    }
    for (int i = 0; i < 4; i++)
    {
        float x, y, w, h;
        rect(i, x, y, w, h);
        TouchArea(sc, look.button[i].touch, x, y, w, h);
    }
}

// A button the touch screen has below the moves (back, SHIFT, the rotation's), as the strip
// draws it: a rounded button (Round) as tall as the moves' two rows, left of them.
struct BelowButton
{
    RoundButton look;
    int x0, x1;              // its columns on the touch screen (where its cursor is)
    int width;               // its width on the grid
};

// The buttons below the moves, `n` of them in the touch screen's order, right to left from the
// view's x `from` (gap view pixels apart, at the grid's scale s), in the rows y to y + h; the
// cursor's brackets (colour `cursor`) on the one it is on.
inline void Below(Scene& sc, const ScreenImage& touch, const BelowButton* const* buttons, int n, float from, float y,
    float h, float s, float gap, uint32_t cursor)
{
    int x0, y0, x1, y1;
    const bool on = touch.pixels && CursorBox(touch.pixels, cursor, x0, y0, x1, y1) && y0 >= 132;
    float x = from;
    for (int i = n - 1; i >= 0; i--)
    {
        const BelowButton& b = *buttons[i];
        const float w = b.width * s;
        x -= gap + w;
        Round(sc, touch, b.look, x, y, w, h, s);
        if (on && (x0 + x1) / 2 >= b.x0 && (x0 + x1) / 2 <= b.x1) Brackets(sc, x0, y0, x1, y1, x, y, w, h, s);
        TouchArea(sc, b.look.touch, x, y, w, h);
    }
}

// Black 2 and White 2's command menu (Commands): the touch screen's FIGHT! plate (x 82-173, rows
// 50-138: inside 0x202020, outline 0xF3F3FB, its banner x 84-171, rows 87-104) and BAG, RUN and
// POKEMON (hexagons of dotted grey, 0x282828 and 0x383838, each with a bar across it in its
// label's colour, 0xFBCB28, 0x20A2FB and 0x71DB30, the label on the bar).
inline const CommandLook& Black2Commands()
{
    static const CommandLook look = {
        { { 2, 35, 252, 42 }, { 2, 83, 80, 42 }, { 88, 83, 80, 42 }, { 174, 83, 80, 42 } },
        {
            { { 84, 87, 88, 18 }, { 100, 60, 56, 60 }, { 126, 66 }, { 128, 53 }, 0xF3F3FB, 1.2f, 0, false },
            { { 23, 163, 32, 10 }, { 8, 150, 60, 36 }, { 38, 148 }, { 60, 160 }, 0xFBCB28, 1.2f, 0, false },
            { { 112, 175, 32, 10 }, { 100, 158, 56, 30 }, { 126, 160 }, { 128, 173 }, 0x20A2FB, 1.2f, 0, false },
            { { 190, 161, 57, 11 }, { 188, 150, 60, 36 }, { 214, 148 }, { 185, 160 }, 0x71DB30, 1.2f, 0, false },
        },
        0xC31028,
    };
    return look;
}

// Pokestar Studios' command menu in a film's shoot (Black 2 and White 2): ACTION! where FIGHT! is, and SCENARIO
// (purple, 0xC371FB, its label x 8-66, rows 164-171) and RETIRE (x 110-146, rows 176-183) for BAG and RUN, longer
// than the labels Black2Commands cuts: they came out as "ENAR" and "RETIRI".
inline const CommandLook& Black2StudioCommands()
{
    static const CommandLook look = [] {
        CommandLook l = Black2Commands();
        const int scenario[4] = { 7, 163, 61, 10 }, retire[4] = { 109, 175, 39, 10 };
        std::copy(scenario, scenario + 4, l.button[1].label);
        l.button[1].outlineColour = 0xC371FB;
        std::copy(retire, retire + 4, l.button[2].label);
        l.ownWords = true; // (not Sun and Moon's BAG and RUN)
        return l;
    }();
    return look;
}

// Whether the command menu on the touch screen is a shoot's (Black2StudioCommands): SCENARIO's purple along the
// top of its bar (row 160), where BAG's is yellow.
inline bool Black2IsStudio(const ScreenImage& touch)
{
    if (!touch.pixels) return false;
    int purple = 0;
    for (int x = 30; x <= 60; x++)
    {
        const uint32_t c = touch.pixels[160 * 256 + x];
        purple += std::abs((int)((c >> 16) & 0xFF) - 0xC3) < 24 && std::abs((int)((c >> 8) & 0xFF) - 0x71) < 24 &&
                  std::abs((int)(c & 0xFF) - 0xFB) < 24;
    }
    return purple >= 10;
}

// Black 2 and White 2's buttons below the moves (Below): SHIFT (x 0-78, shaped and coloured as
// BAG is, its label x 25-58, rows 164-171), the two that turn the Pokemon round in a rotation
// battle (x 8-71 and 88-151, grey, 0x929292, a white icon across a bar whose light lines, 0xD3D3D3,
// run through it) and back (x 176-255, blue, 0x20A2FB, its white arrow x 210-220, rows 162-173).
inline const BelowButton& Black2Shift()
{
    static const BelowButton b = { { { 24, 163, 36, 10 }, { 8, 150, 60, 36 }, { 38, 148 }, { 60, 160 }, 0xFBCB28, 1.5f, 0, false }, 0, 78, 70 };
    return b;
}
inline const BelowButton& Black2Turn(int which)
{
    static const BelowButton b[2] = {
        { { { 28, 160, 26, 30 }, { 20, 160, 40, 28 }, { 22, 163 }, { 40, 156 }, 0x929292, 1.5f, 0xD3D3D3, false }, 8, 71, 56 },
        { { { 108, 160, 26, 30 }, { 100, 160, 40, 28 }, { 102, 163 }, { 120, 156 }, 0x929292, 1.5f, 0xD3D3D3, false }, 88, 151, 56 },
    };
    return b[which];
}
inline const BelowButton& Black2Back()
{
    static const BelowButton b = { { { 209, 161, 13, 14 }, { 186, 150, 60, 36 }, { 228, 149 }, { 230, 160 }, 0x20A2FB, 2.0f, 0, false }, 176, 255, 56 };
    return b;
}

// Boundless Black 2's Mega Evolution button (a hack of Black 2, the button its own): its Key Stone,
// a sphere drawn on BG2 in a 32 x 32 window below the moves (x 112-143, rows 144-175; x 144-175 in a
// double battle), on the dark of the touch screen's Ball (0x383838), grey until it is pressed (Y,
// or a tap on it) and in colours while the Pokemon is to Mega Evolve. Its window's left edge, -1
// when it is not there (no other screen has BG2 there: the moves' words are above it).
inline int Black2Mega(const ScreenImage& touch)
{
    const uint8_t* fl = touch.flags;
    if (!fl) return -1;
    for (int x : { 112, 144 })
        if (LayerClass(fl[150 * 256 + x + 16]) == LAYER_BG2 && LayerClass(fl[166 * 256 + x + 16]) == LAYER_BG2 &&
            LayerClass(fl[158 * 256 + x + 4]) == LAYER_BG2 && LayerClass(fl[158 * 256 + x + 27]) == LAYER_BG2)
            return x;
    return -1;
}

// The native move cursor's red brackets pulse across the corners of one of the four
// slots. Keep the game's navigation and extend the row only once it reaches its last move.
inline bool Black2MegaAtRightEdge(const uint32_t* pixels)
{
    if (!pixels) return false;
    int selected = -1, largest = 20;
    for (int slot = 0; slot < 4; slot++)
    {
        const int x = (slot % 2) * 128, y = 31 + (slot / 2) * 48;
        int red = 0;
        for (int j = 0; j < 48; j++)
            for (int i = 0; i < 24; i++)
            {
                red += (pixels[(y + j) * 256 + x + i] & 0xFFFFFF) == 0xC31028;
                red += (pixels[(y + j) * 256 + x + 127 - i] & 0xFFFFFF) == 0xC31028;
            }
        if (red > largest) { selected = slot; largest = red; }
    }
    if (selected < 0) return false;
    if (selected % 2) return true;
    // A short moveset can have an empty right slot. The move name (not the PP
    // counters, frame, or brackets) distinguishes the empty slot in that row.
    const int y = 44 + (selected / 2) * 48;
    int light = 0;
    for (int j = y; j < y + 11; j++)
        for (int x = 152; x < 232; x++)
        {
            const uint32_t c = pixels[j * 256 + x];
            light += ((c >> 16) & 0xFF) > 200 && ((c >> 8) & 0xFF) > 200 && (c & 0xFF) > 200;
        }
    return light < 12;
}

// Whether the cursor is on the Mega Evolution button this frame (main.cpp sets it from Black2MegaNav).
inline bool& MegaFocusedNow() { static bool f = false; return f; }

// The moves' piece of the touch screen (rows 32-127 of e, its source) while the cursor is on the Mega
// Evolution button: in four, a move each, without the game's cursor's brackets at the move's corners
// (sprites, as the moves' types are, which are not at the corners). Otherwise e as it is. (PR #281)
inline void MovesPiece(Scene& sc, const Element& e)
{
    if (!MegaFocusedNow()) { sc.items.push_back(e); return; }
    const size_t first = sc.items.size();
    for (int row = 0; row < 2; row++)
        for (int col = 0; col < 2; col++)
        {
            const int sx0 = std::max(e.sx, col * 128), sx1 = std::min(e.sx + e.sw, col * 128 + 128);
            const int sy0 = std::max(e.sy, row ? 80 : 0), sy1 = std::min(e.sy + e.sh, row ? 192 : 80);
            if (sx1 <= sx0 || sy1 <= sy0) continue;
            Element p = e;
            p.sx = sx0; p.sy = sy0; p.sw = sx1 - sx0; p.sh = sy1 - sy0;
            p.dx = e.dx + (sx0 - e.sx) * e.scale;
            p.dy = e.dy + (sy0 - e.sy) * e.scale;
            p.dropSpriteCorner = 16;
            p.border = false;
            sc.items.push_back(p);
        }
    if (e.border)
    {
        // (The panel's outline, once, around the four.)
        Element o = FillRect(e.dx, e.dy, 1000, (int)std::lround(1000.0f * e.sh / e.sw), 0);
        o.scale = e.sw * e.scale / 1000;
        o.alpha = 0;
        o.border = true;
        o.borderColor = e.borderColor;
        sc.items.insert(sc.items.begin() + first, o);
    }
}

class Black2MegaNav
{
    uint32_t previous = 0, captured = 0;

public:
    enum : uint32_t // DS key mask: kept independent of the frontend's physical key bindings.
    {
        A = 1u << 0, B = 1u << 1, Right = 1u << 4, Left = 1u << 5,
        Up = 1u << 6, Down = 1u << 7, Y = 1u << 11
    };
    bool focused = false;

    uint32_t Update(uint32_t keys, bool shown, bool rightEdge, bool touching)
    {
        const uint32_t edge = keys & ~previous;
        previous = keys;
        captured &= keys;
        uint32_t toggle = 0;
        const uint32_t focusKeys = A | Right | Left | Up | Down;
        if (!shown || touching) focused = false;
        else if (focused)
        {
            // Keep the game's cursor where it was. Let B cancel normally; Left
            // returns to that same move. Never leak a held A into move confirmation.
            captured |= keys & focusKeys;
            if (edge & (B | Left)) focused = false;
            else if (edge & A) toggle = Y; // Native Mega toggle, including eligibility checks.
        }
        else if (rightEdge && (edge & Right) && !(keys & (A | B | Left | Y)))
        {
            focused = true;
            captured |= keys & focusKeys;
        }
        return (keys & ~captured) | toggle;
    }
};

// That button at the right end of the moves as the strip draws them, as Heartfelt Gold's is
// (HeartGold and SoulSilver's strip): a rounded button in the Ball's dark as tall as their two rows
// (x, y, w, h in the view), the sphere in its middle without the dark around it, at most as large as
// leaves it 3 grid pixels clear of the button's sides (s: the grid's scale). A click on it goes to
// the game's button.
inline void Black2MegaButton(Scene& sc, const ScreenImage& touch, int windowX, float x, float y, float w, float h, float s,
                             bool focused = false)
{
    sc.black2MegaShown = true;
    const uint32_t* px = touch.pixels;
    unsigned r = 0, g = 0, bl = 0;
    for (int j = 0; j < 2; j++)
        for (int i = 0; i < 2; i++)
        {
            const uint32_t c = px[(144 + j) * 256 + windowX + i];
            r += (c >> 16) & 0xFF;
            g += (c >> 8) & 0xFF;
            bl += c & 0xFF;
        }
    Element e = FillRect(x, y, 1000, (int)std::lround(1000 * h / w), (r / 4) << 16 | (g / 4) << 8 | (bl / 4));
    e.scale = w / 1000;
    e.border = true;
    e.borderColor = focused ? 0x72E5FF : 0xC3C3C3;
    if (focused) e.borderWidth = 12;
    e.borderRadius = 2.5f;
    sc.items.push_back(e);
    // A small label in the existing control, without moving or shrinking the moves.
    static constexpr unsigned label[5][4] = {
        { 0x11, 0x1F, 0x0F, 0x0E }, { 0x1B, 0x10, 0x10, 0x11 }, { 0x15, 0x1E, 0x13, 0x1F },
        { 0x11, 0x10, 0x11, 0x11 }, { 0x11, 0x1F, 0x0F, 0x11 }
    };
    const float unit = w / 28, labelX = x + (w - 23 * unit) / 2, labelY = y + h - 8 * unit;
    const uint32_t labelColor = focused ? 0xA4F0FF : 0xE8E8E8;
    for (int row = 0; row < 5; row++)
        for (int letter = 0; letter < 4; letter++)
        {
            const unsigned bits = label[row][letter];
            for (int col = 0; col < 5;)
            {
                if (!(bits & (0x10u >> col))) { col++; continue; }
                int run = 1;
                while (col + run < 5 && (bits & (0x10u >> (col + run)))) run++;
                Element bar = FillRect(labelX + (letter * 6 + col) * unit, labelY + row * unit, run, 1, labelColor);
                bar.scale = unit;
                sc.items.push_back(bar);
                col += run;
            }
        }
    Element k = Crop(1, windowX, 144, 32, 32);
    const float iconH = labelY - y;
    k.scale = std::min({ 2.0f * s, (w - 6 * s) / 32, (iconH - 4 * s) / 32 });
    k.dx = x + (w - 32 * k.scale) / 2;
    k.dy = y + (iconH - 32 * k.scale) / 2;
    k.drop = LAYER_BG0 | LAYER_BG1 | LAYER_BG3 | LAYER_OBJ | LAYER_BACKDROP;
    sc.items.push_back(k);
    const int t[4] = { windowX + 2, 146, 28, 28 };
    TouchArea(sc, t, x, y, w, h);
}

// Boundless Black 2's TERRAIN and WEATHER (a hack of Black 2: a battle's terrain and weather shown
// on the command menu's touch screen, in its upper right corner over the Ball): each a tab with its
// name (rows 20-27) over a picture of it (rows 29-52), sprites 40 x 33, right-aligned in two places 48
// pixels apart (x 211-250: the one alone, or WEATHER; x 163-202: TERRAIN beside it). Drawn at the
// view's (x, y) instead, at `scale`, left to right as the touch screen has them, as Ultra Sun and Ultra
// Moon's weather is drawn in the corner of the screen; a click on one goes to the game's.
// The cursor's top right bracket on FIGHT! (where the cursor is at the start of every turn; it
// pulses, a pixel in and out each way: its outline from x 239, 240 or 241) covers the right one's
// tab from x 239, the end of its word, and the picture's corner below from x 246: the tab's end
// (x 239-250, rows 20-28) is drawn from `kept` instead, the tab as it was when the cursor was
// elsewhere, while the rest of its word is the same (else it is left dark); in the corner (x
// 246-250, rows 29-52) the bracket's pixels, its outline (0x282828), white, red, pink and grey,
// are the kept tab's, or none. (Its outline was drawn there before, a dark line or dot beside the
// picture that moved as the bracket pulsed: Boundless Black 2's sandstorm, whose shadow is there.)
// kept: an image the compositor reads as a screen of its own (its number `screen`), the tab's
// pixels at the touch screen's places, the rest 0xFF00FF (not drawn). The view's width they take.

// Whether one of those is in its place at x sx (163 or 211): a picture all sprite, and the tab's
// left half (nothing else of the command menu is).
inline bool Black2FieldEffect(const ScreenImage& touch, int sx)
{
    const uint8_t* fl = touch.flags;
    if (!touch.pixels || !fl) return false;
    auto obj = [&](int xx, int yy) { return LayerClass(fl[yy * 256 + xx]) == LAYER_OBJ; };
    int sprite = 0, all = 0;
    for (int yy = 31; yy < 51; yy += 2)
        for (int xx = sx + 2; xx < sx + 38; xx += 2, all++) sprite += obj(xx, yy);
    for (int xx = sx + 2; xx < sx + 20; xx += 2, all++) sprite += obj(xx, 24);
    return sprite * 20 >= all * 19;
}
inline float Black2FieldEffects(Scene& sc, const ScreenImage& touch, float x, float y, float scale, KeptTab* kept = nullptr)
{
    const uint32_t* px = touch.pixels;
    const uint8_t* fl = touch.flags;
    if (!px || !fl) return 0;
    auto obj = [&](int xx, int yy) { return LayerClass(fl[yy * 256 + xx]) == LAYER_OBJ; };
    const uint32_t none = 0xFF00FF;
    auto tab = [&](int xx, int yy) { return obj(xx, yy) ? px[yy * 256 + xx] & 0xFFFFFF : none; };
    float at = x;
    for (int sx : { 163, 211 })
    {
        if (!Black2FieldEffect(touch, sx)) continue;
        auto piece = [&](int cx, int cy, int cw, int ch, int screen) {
            Element e = Crop(screen, cx, cy, cw, ch);
            e.scale = scale;
            e.dx = at + (cx - sx) * scale;
            e.dy = y + (cy - 20) * scale;
            e.drop = screen == 1 ? LAYER_BG0 | LAYER_BG1 | LAYER_BG2 | LAYER_BG3 | LAYER_BACKDROP : 0;
            sc.items.push_back(e);
            return &sc.items.back();
        };
        bool bracket = false;
        for (int yy = 20; yy <= 31 && sx == 211 && !bracket; yy++)
            for (int xx = 239; xx < 256 && !bracket; xx++) bracket = obj(xx, yy) && (px[yy * 256 + xx] & 0xFFFFFF) == 0xC31028;
        if (!bracket)
        {
            piece(sx, 20, 40, 33, 1);
            if (sx == 211 && kept && kept->pixels)
            {
                for (int yy = 20; yy <= 28; yy++)
                    for (int xx = 211; xx <= 250; xx++) kept->pixels[yy * 256 + xx] = tab(xx, yy);
                for (int yy = 29; yy <= 52; yy++)
                    for (int xx = 246; xx <= 250; xx++) kept->pixels[yy * 256 + xx] = tab(xx, yy);
                kept->valid = true;
            }
        }
        else
        {
            bool same = kept && kept->pixels && kept->valid && kept->screen >= 0;
            for (int yy = 20; yy <= 27 && same; yy++)
                for (int xx = 211; xx <= 238 && same; xx++) same = kept->pixels[yy * 256 + xx] == tab(xx, yy);
            piece(211, 20, 28, 33, 1);
            piece(239, 29, 7, 24, 1);
            if (kept && kept->pixels && kept->screen >= 0)
            {
                for (int yy = 29; yy <= 52; yy++)
                    for (int xx = 246; xx <= 250; xx++)
                    {
                        const uint32_t c = tab(xx, yy);
                        const bool cursor = c == 0x282828 || c == 0xF3F3FB || c == 0xC31028 || c == 0xEB7192 || c == 0x828282;
                        uint32_t& k = kept->pixels[yy * 256 + xx];
                        k = !cursor ? c : same ? k : none;
                    }
                piece(246, 29, 5, 24, kept->screen)->keys[0] = none;
            }
            else
            {
                Element* corner = piece(246, 29, 5, 24, 1);
                corner->keys[0] = 0xC31028; corner->keys[1] = 0xEB7192; corner->keys[2] = 0x828282; corner->keys[3] = 0x282828;
            }
            if (same) piece(239, 20, 12, 9, kept->screen)->keys[0] = none;
            else
            {
                Element dark = FillRect(at + 28 * scale, y, 10, 8, 0x202020);
                dark.scale = scale;
                sc.items.push_back(dark);
            }
        }
        const int t[4] = { sx, 20, 40, 33 };
        TouchArea(sc, t, at, y, 40 * scale, 33 * scale);
        at += 48 * scale;
    }
    return at > x ? at - x - 8 * scale : 0;
}

// Black and White's command menu (Commands): the FIGHT! lens (x 51-204, rows 63-112, inside
// 0x413030, its label x 101-154, rows 82-92, outlined in black on it: drawn whole) and the octagons
// of BAG, RUN and POKEMON (the dotted grey, 0x383838 to 0x494949, outlined in white, 0xFBFBFB, as
// the moves are; FIGHT! too).
inline const CommandLook& BlackCommands()
{
    static const CommandLook look = {
        { { 2, 34, 252, 44 }, { 2, 82, 80, 44 }, { 88, 82, 80, 44 }, { 174, 82, 80, 44 } },
        {
            { { 100, 81, 56, 13 }, { 70, 70, 116, 36 }, { 73, 84 }, { 40, 135 }, 0xFBFBFB, 1.2f, 0, true },
            { { 29, 163, 22, 10 }, { 12, 145, 56, 40 }, { 38, 148 }, { 40, 135 }, 0xFBFBFB, 1.2f, 0, false },
            { { 116, 173, 23, 10 }, { 100, 158, 56, 30 }, { 126, 160 }, { 128, 151 }, 0xFBFBFB, 1.2f, 0, false },
            { { 195, 160, 52, 13 }, { 188, 145, 56, 40 }, { 214, 148 }, { 216, 135 }, 0xFBFBFB, 1.2f, 0, false },
        },
        0xFB0092,
    };
    return look;
}

// Black and White's buttons below the moves (Below), octagons as BAG, RUN and POKEMON are: SHIFT
// (x 0-77, its label x 25-55, rows 164-171), the rotation's (x 2-77 and 82-157, grey icons x 26-53,
// rows 160-190) and back (x 178-255, its blue arrow x 203-225, rows 154-173).
inline const BelowButton& BlackShift()
{
    static const BelowButton b = { { { 24, 163, 33, 10 }, { 12, 145, 56, 40 }, { 38, 148 }, { 40, 135 }, 0xFBFBFB, 1.5f, 0, false }, 0, 77, 64 };
    return b;
}
inline const BelowButton& BlackTurn(int which)
{
    static const BelowButton b[2] = {
        { { { 25, 160, 31, 31 }, { 14, 155, 52, 34 }, { 57, 170 }, { 40, 151 }, 0xFBFBFB, 1.5f, 0, false }, 2, 77, 56 },
        { { { 105, 160, 31, 31 }, { 94, 155, 52, 34 }, { 137, 170 }, { 120, 151 }, 0xFBFBFB, 1.5f, 0, false }, 82, 157, 56 },
    };
    return b[which];
}
inline const BelowButton& BlackBack()
{
    static const BelowButton b = { { { 202, 153, 25, 22 }, { 190, 145, 56, 40 }, { 214, 148 }, { 216, 135 }, 0xFBFBFB, 1.5f, 0, false }, 178, 255, 56 };
    return b;
}

// Black 2 and White 2's battle buttons (STRIP), on the message box's band (rows 148-187) right of
// its text: on the command menu FIGHT!, BAG, RUN and POKEMON as rounded buttons (Commands); on the
// move menu (and the choice of a move's target) the buttons two by two, with the ones the touch
// screen has below them (back, SHIFT, the rotation's) beside them. viewRight: the right edge of the view; grid: the moves or targets
// rather than the command menu, when the touch screen's layers cannot tell; party: where the
// parties' rows of balls go.
inline void Black2(Scene& sc, float viewRight, const ScreenImage* screens, bool grid, const PartyPlaces& party,
                   bool targetActive = false, bool boundedIcons = false, bool showMega = true, bool megaFocused = false)
{
    // Which menu the touch screen shows, by the layers at a few places: the command menu's
    // banners (BG0: BAG, RUN, POKEMON) and the inside of the FIGHT! plate above its banner (the
    // backdrop); or buttons (BG1) two by two with the backdrop beside them: the moves, or the
    // Pokemon a move can be aimed at in a double or triple battle (two or three across), in the
    // same rows (34-125). While one menu turns into another the next one's function already runs:
    // nothing is drawn until the buttons are in their places. (Without the layers: the menu whose
    // function runs.)
    const uint8_t* fl = screens[1].flags;
    auto layer = [&](int x, int y) { return fl ? LayerClass(fl[y * 256 + x]) : 0; };
    if (fl)
    {
        // (BAG, RUN and POKEMON slide up into their places, 8 rows a frame: their tops, rows 145,
        // 155 and 145, are the last of them there.)
        const bool commands = layer(39, 170) == LAYER_BG0 && layer(127, 180) == LAYER_BG0 &&
                              layer(216, 170) == LAYER_BG0 && layer(128, 70) == LAYER_BACKDROP &&
                              layer(39, 146) == LAYER_BG0 && layer(127, 156) == LAYER_BG0 && layer(216, 146) == LAYER_BG0;
        // (Inside the buttons below their words, which are on other layers; row 80 at the
        // screen's edges is between them, and the Ball's red on the command menu. While a target
        // is chosen its blinking cursor, a sprite, covers the left edge every other moment: the
        // strip vanished then, and the targets flickered in double battles.)
        auto clear = [&](int x, int y) { const int l = layer(x, y); return l == LAYER_BACKDROP || l == LAYER_OBJ; };
        const bool buttons = layer(40, 74) == LAYER_BG1 && layer(216, 74) == LAYER_BG1 &&
                             layer(40, 120) == LAYER_BG1 && layer(216, 120) == LAYER_BG1 &&
                             clear(0, 80) && clear(255, 80);
        // A target can use different layers than a move; the game's own
        // active target poll is a better signal than those four pixels.
        const bool targetGrid = targetActive && !commands && screens[1].pixels && !OneColour(screens[1]);
        if (!commands && !buttons && !targetGrid) return;
        grid = buttons || targetGrid;
    }
    float right = viewRight - 2;
    // The buttons are drawn smaller where they would reach the message (a long name on a narrow
    // view): at least 4 pixels clear of it.
    const float room = right - (MessageEnd(screens[0]) + 4);
    // The rows of balls: the foe's x 105-151, rows 44-51 on the command menu and 20-27 on the
    // others; the player's x 80-171, rows 128-142.
    PartyRows(sc, party, Crop(1, 104, grid ? 19 : 43, 49, 10), Crop(1, 79, 127, 94, 16));
    if (!grid)
    {
        // FIGHT!, BAG, RUN and POKEMON as rounded buttons on the moves' grid (Commands), as wide
        // as the moves are with nothing beside them: 113 at 0.44, smaller, to 0.36, where the
        // message leaves less room.
        const float s = std::clamp(room / 256, 0.36f, 0.44f);
        // (Mirror the right-hand FIGHT! brackets where the TERRAIN/WEATHER tab is under them;
        // use only the doubles icon row for the other sprites copied onto this button.)
        // (In Pokestar Studios' shoots SCENARIO and RETIRE, their labels longer: Black2StudioCommands, PR #281.)
        Commands(sc, screens[1], Black2IsStudio(screens[1]) ? Black2StudioCommands() : Black2Commands(), right - 256 * s,
                 148 + (40 - 96 * s) / 2 - 32 * s, s, (showMega || boundedIcons) && Black2FieldEffect(screens[1], 211), boundedIcons);
        return;
    }
    // The moves (127 x 44 each, at x 0 and 128, rows 34 and 82: name, type and PP), or the targets
    // (two or three across, rows 35-125), as tall as the band, without the dark field behind them
    // (the moves' types and the cursor are sprites, and stay). The buttons below them go left of
    // them in the same order, as rounded buttons as tall as their two rows (Below): in a triple
    // battle SHIFT, in a rotation battle the two that turn the Pokemon round, and back. Where the
    // message leaves too little room for all of them at 0.44, they are drawn smaller, down to
    // 0.36, and then without back (B goes back as well).
    const BelowButton* below[3];
    int n = 0;
    if (layer(39, 175) == LAYER_BG0 && layer(39, 150) == LAYER_BG0) below[n++] = &Black2Shift();
    else if (layer(39, 175) == LAYER_BG0) below[n++] = &Black2Turn(0);
    if (layer(120, 175) == LAYER_BG0) below[n++] = &Black2Turn(1);
    const bool back = layer(216, 175) == LAYER_BG0;
    // (Boundless Black 2's Mega Evolution button, at the right end: Black2Mega.)
    const int mega = showMega && !targetActive ? Black2Mega(screens[1]) : -1, megaWidth = 56;
    const float gap = 3;
    auto fit = [&](bool withBack) {
        float w = 256, k = 0;
        for (int i = 0; i < n; i++) { w += below[i]->width; k++; }
        if (withBack) { w += Black2Back().width; k++; }
        if (mega >= 0) { w += megaWidth; k++; }
        return (room - gap * k) / w;
    };
    const bool drawBack = back && (fit(true) >= 0.36f || !fl);
    const float s = std::max(0.36f, std::min(0.44f, fit(drawBack)));
    if (drawBack) below[n++] = &Black2Back();
    if (mega >= 0)
    {
        Black2MegaButton(sc, screens[1], mega, right - megaWidth * s, 148 + (40 - 96 * s) / 2 + 3 * s, megaWidth * s, 90 * s, s, megaFocused);
        right -= megaWidth * s + gap;
    }
    const float left = right - 256 * s, top = 148 + (40 - 96 * s) / 2 - 32 * s;
    Element buttons = Crop(1, 0, 32, 256, 96);
    buttons.scale = s;
    buttons.dx = left;
    buttons.dy = top + 32 * s;
    buttons.drop = LAYER_BACKDROP;
    if (mega >= 0) MovesPiece(sc, buttons);
    else sc.items.push_back(buttons);
    Below(sc, screens[1], below, n, left, top + 35 * s, 90 * s, s, gap, 0xC31028);
}
} // namespace Gen5Strip
