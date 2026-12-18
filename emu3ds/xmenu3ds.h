// emu3ds: the game's own X menu on the one screen, as FullDex's built 3DS games lay it out (omega-nx's menus.rs,
// ported): its buttons cut out of the bottom screen and laid over the world, a tap on one touching the bottom screen
// where it came from. Omega Ruby, Alpha Sapphire, X and Y: the buttons in a column on the right (James chose 1), Up
// and Down along it sent to the game as its own moves over its two columns. Ultra Sun and Ultra Moon: the
// six pill buttons two by two in the lower right corner, back and save under them, the game's page marker above
// (James chose A). Which menu is up comes from the textures the game draws it with (the core's fulldex_watch, the
// same hashes as menus.rs) and the modules it has loaded (scene3ds.h).
#pragma once
#include <array>
#include <algorithm>
#include <cstdint>
#include <vector>
#include "battle_look.h"

namespace XMenu3ds {

// a texture only drawn while X and Y's or Omega Ruby and Alpha Sapphire's X menu is up (64x32 RGBA8)
constexpr uint64_t X_MENU = 0xd28fe561cc8a93ceull;
// the X menu's Pokemon and Pokedex icons (32x32): early in the game one or both are missing and the buttons are
// fewer, packed from the first place (Omega Ruby and Alpha Sapphire's two, X and Y's own two)
constexpr uint64_t X_ICONS[4] = { 0x374588e9b9f871e9ull, 0x9ff38bd522a31064ull, 0x711af21c8d2490f1ull, 0x8ac878048682582cull };
// Ultra Sun and Ultra Moon: the X menu's pill-shaped buttons (leaves on each; 32x64, found on Ultra Moon)
constexpr uint64_t XMENU_US = 0xffef6bb2c033876bull;
constexpr int WATCHED = 5 + 1; // (X_MENU, the four icons, XMENU_US: in that order) // (X_MENU, the four icons, XMENU_US at each size: in that order)

// the six buttons on the bottom screen (x, y, w, h), in the game's order: two columns of three
constexpr float X_BUTTONS[6][4] = { { 5, 42, 148, 36 }, { 165, 42, 150, 36 }, { 5, 102, 148, 36 }, { 165, 102, 150, 36 }, { 5, 162, 148, 36 }, { 165, 162, 150, 36 } };
// Ultra Sun and Moon's: the six, then back and save
constexpr float X_US[8][4] = { { 27, 28, 121, 60 }, { 176, 28, 116, 60 }, { 27, 90, 121, 58 }, { 176, 90, 116, 58 }, { 27, 150, 121, 58 }, { 176, 150, 116, 58 }, { 0, 208, 36, 32 }, { 183, 208, 137, 32 } };
constexpr float US_MARK[4] = { 136, 7, 62, 19 }; // (the page marker, its lit pill the page)

enum Kind { NONE, XY, US, SM }; // (SM: Sun and Moon, whose X menu is one of menus3ds.h's screens; nothing here for it)
enum Key { K_NONE, K_UP, K_DOWN, K_LEFT, K_RIGHT };

struct State
{
    Kind kind = NONE;     // the game's kind of X menu
    bool up = false;      // the X menu is up
    uint64_t now = 0;
    uint8_t count = 0;    // X and Y: the most buttons seen while it has been up
    int at = 0;           // X and Y: where the game's cursor is, along the column (the game keeps it between openings)
    std::vector<Key> send; int held = 0; // X and Y: the game's own D-pad presses still to send, and frames into this one
    uint64_t movedAt = 0;

    // each frame: the watched textures' last frames (in WATCHED's order), whether the right module is loaded, in a battle
    void Update(uint64_t frame, const uint64_t* last, bool moduleLoaded, bool battle)
    {
        now = frame;
        auto recent = [&](uint64_t s) { return s != 0 && now - s <= 6; };
        bool on = false;
        if (kind == XY) on = !battle && moduleLoaded && recent(last[0]);
        else if (kind == US) { for (int i = 5; i < WATCHED; i++) on = on || recent(last[i]); on = on && !battle && moduleLoaded; }
        if (on && kind == XY)
        {
            int n = 4;
            for (int i = 1; i <= 4; i++) n += recent(last[i]) ? 1 : 0;
            count = (uint8_t)std::max<int>(count, std::min(n, 6));
        }
        if (!on && up) { count = 0; send.clear(); held = 0; }
        up = on;
    }
    int Count() const { return std::max<int>(count, 4); }
    // X and Y: Up or Down pressed with the menu up: the game's presses for a move along the column (the game moves over two
    // columns of three: Down along the column is Right from a pair's left button, Left then Down from its right one)
    void Press(Key k)
    {
        if (kind != XY || !up || !send.empty()) return;
        const int n = Count(), a = std::min(at, n - 1);
        if (k == K_UP && a > 0) { send = a % 2 == 1 ? std::vector<Key>{ K_LEFT } : std::vector<Key>{ K_UP, K_RIGHT }; at = a - 1; }
        else if (k == K_DOWN && a + 1 < n) { send = a % 2 == 0 ? std::vector<Key>{ K_RIGHT } : std::vector<Key>{ K_LEFT, K_DOWN }; at = a + 1; }
        held = 0;
        if (!send.empty()) movedAt = now;
    }
    // each frame the core runs: the game's D-pad key held down now (held two frames, let go ten: X and Y look at the pad
    // every other frame and miss a press while their cursor slides)
    Key Send()
    {
        if (send.empty()) return K_NONE;
        held++;
        if (held > 2)
        {
            if (held >= 2 + 10) { send.erase(send.begin()); held = 0; }
            return K_NONE;
        }
        return send.front();
    }
    // the D-pad the game is given itself while the menu's column is up (Up and Down are turned into Send's)
    bool TakesPad() const { return kind == XY && up; }
    // a tap on the bottom screen at (x, y) with the menu up: on a button, the cursor kept here goes there
    void Touched(float x, float y)
    {
        if (kind != XY) return;
        for (int i = 0; i < 6; i++)
            if (x >= X_BUTTONS[i][0] && x < X_BUTTONS[i][0] + X_BUTTONS[i][2] && y >= X_BUTTONS[i][1] && y < X_BUTTONS[i][1] + X_BUTTONS[i][3]) at = i;
    }
};

// Ultra Sun and Moon: the L and R plates either side of the page marker (window pixels), so it shows that L and R swap
// the pages; their letters are drawn over the pieces (LetterBlocks); ok while laid out
struct Plates { bool ok = false; float r[2][4] = {}; };
inline Plates& LrPlates() { static Plates p; return p; }
// a letter (L or R) as blocks on a 5 x 7 grid, in a box: x, y, w, h of each block
inline std::vector<std::array<float, 4>> LetterBlocks(char ch, float x, float y, float w, float h)
{
    static const char* L[7] = { "#....", "#....", "#....", "#....", "#....", "#....", "#####" };
    static const char* R[7] = { "####.", "#...#", "#...#", "####.", "#.#..", "#..#.", "#...#" };
    const char** g = ch == 'L' ? L : R;
    std::vector<std::array<float, 4>> out;
    const float cw = w / 5, chh = h / 7;
    for (int r = 0; r < 7; r++)
        for (int c = 0; c < 5; )
        {
            if (g[r][c] != '#') { c++; continue; }
            int e = c; while (e < 5 && g[r][e] == '#') e++;
            out.push_back({ x + c * cw, y + r * chh, (e - c) * cw, chh });
            c = e;
        }
    return out;
}

// the pieces over the top screen's area (x, y, w, h in window pixels), laid out on a 1280 x 720 canvas centred on it
inline void Layout(const State& st, const float area[4], std::vector<Look::Piece>& pieces, std::vector<Look::Button>& buttons)
{
    using namespace Look;
    LrPlates().ok = false;
    const float k = std::min(area[2] / 1280.0f, area[3] / 720.0f);
    const float ox = area[0] + std::max(0.0f, (area[2] - 1280 * k) / 2), oy = area[1] + std::max(0.0f, (area[3] - 720 * k) / 2);
    Drawing d(k, st.now);
    // a button: its place on the bottom screen (x, y, w, h), with m more round it (the game's cursor brackets), at a
    // place on the canvas; a tap on it touches its middle
    auto cut = [&](const float b[4], float m, float x, float y, float w, float h, float radius)
    {
        const float src[4] = { std::max(0.0f, b[0] - m), std::max(0.0f, b[1] - m), std::min(320.0f, b[0] + b[2] + m), std::min(240.0f, b[1] + b[3] + m) };
        const float X = ox + x * k, Y = oy + y * k, W = w * k, H = h * k;
        d.Panel(src, X, Y, W, H, Shape { 0, 0, radius * k }, nullptr);
        d.Btn(X, Y, W, H, b[0] + b[2] / 2, b[1] + b[3] / 2);
    };
    if (st.kind == XY)
    {
        // the six (or fewer) in a column on the right, twice their size, the game's own cursor brackets round the
        // chosen one (cut with 4 more round each)
        const float s = 2.0f, h = 36 * s, gap = 8, m = 4;
        const int n = st.Count();
        float y = (720 - (n * (h + 2 * m * s) + (n - 1) * gap)) / 2;
        for (int i = 0; i < n; i++)
        {
            const float w = (X_BUTTONS[i][2] + 2 * m) * s, hh = (X_BUTTONS[i][3] + 2 * m) * s;
            cut(X_BUTTONS[i], m, 1280 - 16 - w, y, w, hh, 12);
            y += hh + gap;
        }
    }
    else if (st.kind == US)
    {
        // A, at 1.3: the six packed two by two in the corner with small even gaps, back and save in their own row under
        // them, the game's page marker above
        const float s = 1.3f, gap = 6, rowGap = 3, edge = 12;
        const float* back = X_US[6]; const float* save = X_US[7];
        const float sw = save[2] * s, sh = save[3] * s, sx = 1280 - edge - sw, sy = 720 - edge - sh;
        cut(save, 0, sx, sy, sw, sh, 14);
        cut(back, 0, sx - 10 - back[2] * s, sy, back[2] * s, back[3] * s, 14);
        const float w1 = X_US[1][2] * s, w0 = X_US[0][2] * s, x1 = 1280 - edge - w1, x0 = x1 - gap - w0;
        float heights[3], total = 0;
        for (int r = 0; r < 3; r++) { heights[r] = X_US[r * 2][3] * s; total += heights[r]; }
        float y = sy - gap - total - 2 * rowGap;
        const float lh = US_MARK[3] * s, top = y - gap - 34;
        const float mark[4] = { US_MARK[0], US_MARK[1], US_MARK[0] + US_MARK[2], US_MARK[1] + US_MARK[3] };
        d.Panel(mark, ox + (x0 + 46) * k, oy + (top + (34 - lh) / 2) * k, US_MARK[2] * s * k, lh * k, Shape { 0, 0, 10 * k }, nullptr);
        // (the L and R plates either side of it, light, as the built games draw them)
        static const float light[4] = { 0.91f, 0.925f, 0.94f, 1 };
        const float px[2] = { x0, x0 + 52 + US_MARK[2] * s };
        Plates& pl = LrPlates();
        for (int i = 0; i < 2; i++)
        {
            d.Plate(ox + px[i] * k, oy + top * k, 40 * k, 34 * k, Shape { 0, 0, 9 * k }, light);
            pl.r[i][0] = ox + px[i] * k; pl.r[i][1] = oy + top * k; pl.r[i][2] = 40 * k; pl.r[i][3] = 34 * k;
        }
        pl.ok = true;
        for (int r = 0; r < 3; r++)
        {
            for (int c = 0; c < 2; c++)
            {
                const float* b = X_US[r * 2 + c];
                cut(b, 0, c == 0 ? x0 : x1, y, b[2] * s, b[3] * s, 14);
            }
            y += heights[r] + rowGap;
        }
    }
    pieces = std::move(d.pieces);
    buttons = std::move(d.buttons);
}

} // namespace XMenu3ds
