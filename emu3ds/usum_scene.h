// emu3ds: Ultra Sun and Moon's battle screens read from the bottom screen's pixels, as CharizardMT's add-on reads
// them (usumfix.c's read_scene, icon_read; omega-nx's usum_scene.rs, ported). The read-back: 320 x 240 RGB from the
// top left, made each frame while a battle of theirs is on (main.cpp).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace UsScene {

enum State { NONE, IDLE, COMMANDS, MOVES, ZMOVE, TARGETS, YESNO, MOVEINFO };
inline const char* Name(State s) { static const char* n[] = { "none", "idle", "commands", "moves", "zmove", "targets", "yesno", "moveinfo" }; return n[s]; }

struct Scene
{
    State state = NONE;
    bool bag = false, ball = false, weather = false, run = false, back = false;
    bool info[4] {};
    bool bars[4] {};
    bool big = false;
    int bigKind = 0;
    bool bigOn = false;
    int sel = -1, cmdSel = -1;
    bool zinfo = false;
    bool iconHave[4] {};
    float iconC[4][2] {};
};

struct Pt { int x, y, r, g, b; };
static const Pt PT_ARENA[8] = { { 37, 1, 8, 109, 149 }, { 33, 9, 49, 193, 221 }, { 25, 2, 34, 190, 222 }, { 38, 13, 16, 157, 197 }, { 286, 9, 49, 193, 221 }, { 280, 0, 8, 106, 149 }, { 293, 3, 65, 205, 230 }, { 281, 23, 126, 219, 255 } };
static const Pt PT_ARENA_DIM[8] = { { 38, 0, 2, 31, 44 }, { 4, 10, 29, 46, 75 }, { 12, 2, 32, 45, 72 }, { 12, 10, 30, 47, 71 }, { 289, 3, 2, 33, 44 }, { 280, 3, 2, 32, 46 }, { 296, 3, 63, 75, 75 }, { 317, 20, 75, 74, 75 } };
// Sun and Moon: the same points of their commands' backdrop, lit and darkened (sampled from Sun's commands and move list)
static const Pt PT_ARENA_SM[8] = { { 37, 1, 171, 224, 252 }, { 33, 9, 168, 223, 252 }, { 25, 2, 170, 223, 252 }, { 38, 13, 169, 223, 252 }, { 286, 9, 148, 189, 251 }, { 280, 0, 180, 226, 252 }, { 293, 3, 150, 189, 252 }, { 281, 23, 170, 223, 252 } };
static const Pt PT_ARENA_DIM_SM[8] = { { 38, 0, 50, 66, 74 }, { 4, 10, 49, 65, 74 }, { 12, 2, 50, 66, 74 }, { 12, 10, 49, 65, 74 }, { 289, 3, 44, 56, 74 }, { 280, 3, 44, 56, 74 }, { 296, 3, 44, 56, 74 }, { 317, 20, 50, 66, 74 } };
// Sun and Moon are read too (their battles laid out as Ultra Sun and Moon's): set by main.cpp
inline bool& Sm() { static bool sm = false; return sm; }
static const Pt PT_WAIT[10] = { { 59, 0, 160, 168, 250 }, { 53, 1, 163, 154, 253 }, { 275, 1, 158, 158, 255 }, { 260, 2, 173, 189, 255 }, { 56, 238, 134, 150, 241 }, { 50, 238, 124, 132, 239 }, { 277, 239, 123, 164, 247 }, { 268, 239, 140, 165, 255 }, { 131, 135, 222, 246, 197 }, { 186, 101, 231, 239, 222 } };
static const Pt PT_RUN[8] = { { 128, 221, 79, 236, 236 }, { 194, 212, 72, 236, 236 }, { 133, 221, 71, 233, 236 }, { 125, 224, 71, 232, 230 }, { 137, 223, 71, 232, 230 }, { 121, 222, 79, 236, 229 }, { 198, 213, 79, 242, 229 }, { 130, 225, 71, 229, 230 } };
static const Pt PT_BACK[8] = { { 11, 222, 255, 255, 255 }, { 4, 221, 107, 190, 255 }, { 17, 222, 189, 227, 255 }, { 23, 222, 107, 190, 255 }, { 32, 221, 254, 247, 240 }, { 35, 230, 255, 255, 255 }, { 15, 231, 231, 247, 255 }, { 0, 231, 74, 182, 255 } };
static const Pt PT_ICIRC[4] = { { 159, 77, 34, 153, 255 }, { 147, 82, 85, 187, 255 }, { 153, 82, 85, 187, 255 }, { 161, 83, 85, 187, 255 } };
static const Pt PT_HEX[4][5] = {
    { { 68, 42, 255, 255, 255 }, { 74, 42, 255, 255, 255 }, { 106, 43, 255, 255, 255 }, { 46, 42, 255, 255, 255 }, { 84, 43, 255, 255, 255 } },
    { { 233, 42, 255, 255, 255 }, { 239, 42, 255, 255, 255 }, { 252, 43, 255, 255, 255 }, { 218, 43, 255, 255, 255 }, { 246, 42, 255, 255, 255 } },
    { { 84, 128, 25, 127, 93 }, { 124, 128, 25, 127, 93 }, { 118, 128, 25, 127, 93 }, { 76, 128, 25, 127, 93 }, { 99, 128, 25, 127, 93 } },
    { { 274, 130, 13, 115, 81 }, { 268, 130, 13, 115, 81 }, { 209, 130, 15, 117, 83 }, { 186, 130, 15, 117, 83 }, { 180, 130, 15, 114, 81 } },
};
static const Pt PT_YESNO[10] = { { 230, 98, 0, 76, 164 }, { 257, 98, 0, 76, 164 }, { 302, 82, 0, 255, 162 }, { 212, 98, 0, 76, 164 }, { 218, 98, 0, 76, 164 }, { 74, 165, 120, 232, 255 }, { 182, 165, 120, 232, 255 }, { 165, 165, 120, 232, 255 }, { 80, 165, 120, 232, 255 }, { 148, 165, 120, 232, 255 } };
static const int MI_PT[16][2] = { { 210, 65 }, { 185, 64 }, { 189, 65 }, { 209, 69 }, { 199, 91 }, { 192, 90 }, { 180, 88 }, { 197, 87 }, { 221, 105 }, { 170, 102 }, { 197, 107 }, { 206, 107 }, { 23, 88 }, { 28, 88 }, { 26, 83 }, { 21, 82 } };
static const int MZ_PT[16][2] = { { 35, 73 }, { 31, 73 }, { 27, 73 }, { 37, 75 }, { 24, 75 }, { 43, 78 }, { 51, 68 }, { 54, 71 }, { 192, 69 }, { 165, 69 }, { 160, 70 }, { 186, 68 }, { 232, 171 }, { 236, 171 }, { 240, 171 }, { 244, 171 } };

struct MaskPts { int plate[10][2], fill[10][2]; };
static const MaskPts MP_FIGHT = { { { 267, 114 }, { 277, 116 }, { 267, 117 }, { 255, 118 }, { 296, 118 }, { 276, 119 }, { 260, 120 }, { 283, 121 }, { 282, 123 }, { 265, 127 } },
                                  { { 286, 113 }, { 304, 114 }, { 282, 115 }, { 309, 116 }, { 250, 119 }, { 249, 121 }, { 248, 122 }, { 281, 123 }, { 284, 126 }, { 296, 129 } } };
static const MaskPts MP_ZPOW = { { { 5, 160 }, { 78, 162 }, { 48, 164 }, { 27, 166 }, { 69, 167 }, { 52, 169 }, { 32, 171 }, { 54, 172 }, { 15, 174 }, { 69, 175 } },
                                 { { 5, 161 }, { 79, 161 }, { 65, 163 }, { 51, 165 }, { 25, 167 }, { 61, 168 }, { 15, 170 }, { 64, 171 }, { 60, 173 }, { 83, 174 } } };
static const MaskPts MP_ZEMB = { { { 52, 108 }, { 33, 114 }, { 88, 117 }, { 39, 125 }, { 48, 130 }, { 75, 132 }, { 73, 134 }, { 73, 136 }, { 72, 139 }, { 83, 148 } },
                                 { { 53, 83 }, { 36, 95 }, { 74, 100 }, { 54, 105 }, { 80, 109 }, { 23, 114 }, { 52, 118 }, { 67, 124 }, { 62, 141 }, { 81, 148 } } };
static const MaskPts MP_MEGA2 = { { { 18, 165 }, { 45, 167 }, { 55, 168 }, { 65, 169 }, { 67, 170 }, { 14, 172 }, { 25, 173 }, { 36, 174 }, { 38, 175 }, { 79, 176 } },
                                  { { 4, 166 }, { 63, 166 }, { 58, 167 }, { 69, 168 }, { 73, 169 }, { 79, 170 }, { 79, 171 }, { 16, 173 }, { 69, 175 }, { 68, 176 } } };
static const MaskPts MP_MSYM = { { { 51, 61 }, { 47, 72 }, { 56, 79 }, { 60, 86 }, { 68, 92 }, { 31, 98 }, { 65, 103 }, { 71, 110 }, { 69, 116 }, { 53, 128 } },
                                 { { 44, 70 }, { 46, 75 }, { 39, 82 }, { 44, 85 }, { 44, 88 }, { 53, 90 }, { 53, 93 }, { 34, 96 }, { 45, 99 }, { 60, 103 } } };

// the arena's info buttons (the orange "+" by each Pokemon): the foes' left and right, ours left and right
static const float INFO_AT[4][2] = { { 130.5f, 52.5f }, { 182.5f, 60.5f }, { 98.5f, 122.5f }, { 150.5f, 130.5f } };
constexpr int ICON_W = 46, ICON_H = 40;

struct Bottom
{
    const uint8_t* d;
    void px(int x, int y, int c[3]) const
    {
        x = std::clamp(x, 0, 319); y = std::clamp(y, 0, 239);
        const uint8_t* p = d + (y * 320 + x) * 3;
        c[0] = p[0]; c[1] = p[1]; c[2] = p[2];
    }
    float lum(int x, int y) const { int c[3]; px(x, y, c); return (0.299f * c[0] + 0.587f * c[1] + 0.114f * c[2]) / 255.0f; }
    float ptsFrac(const Pt* p, int n, int dx, int dy, int tol) const
    {
        int ok = 0;
        for (int i = 0; i < n; i++)
        {
            const int x = p[i].x + dx, y = p[i].y + dy;
            if (x < 0 || x >= 320 || y < 0 || y >= 240) continue;
            int c[3]; px(x, y, c);
            if (std::abs(c[0] - p[i].r) <= tol && std::abs(c[1] - p[i].g) <= tol && std::abs(c[2] - p[i].b) <= tol) ok++;
        }
        return n ? (float)ok / n : 0;
    }
    float regionFrac(int x0, int y0, int x1, int y1, int kind) const;
    bool redIn(int x0, int y0, int x1, int y1) const;
    bool maskOk(const MaskPts& m, float threshold) const
    {
        float d = 0, l = 0;
        for (int i = 0; i < 10; i++) { d += lum(m.plate[i][0], m.plate[i][1]); l += lum(m.fill[i][0], m.fill[i][1]); }
        return l / 10 - d / 10 > threshold;
    }
};

enum Kind { K_FIGHT, K_FIGHT2, K_GOLD, K_BAG, K_BAGSM, K_BRIGHT, K_RED, K_TABBLUE, K_PURPLE, K_ORANGE, K_ORANGE2 };
inline bool PxIs(int kind, const int c[3])
{
    const int r = c[0], g = c[1], b = c[2];
    switch (kind)
    {
    case K_FIGHT: return r > 150 && g < r - 60;
    case K_FIGHT2: return r > 150 && g < r - 40;
    case K_GOLD: return r > 200 && g > 160 && b < 120;
    case K_BAG: return r > 220 && g > 120 && g < 235 && b < 100;
    case K_BAGSM: return r > 130 && g > 100 && b < 60 && std::abs(r - g) < 70; // (Sun and Moon's BAG: olive yellow)
    case K_ORANGE: return r > 230 && g > 120 && g < 190 && b < 90;
    case K_ORANGE2: return r > 220 && g > 60 && g < 160 && b < 100;
    case K_BRIGHT: return r + g + b > 450;
    case K_RED: return r > 190 && g < 90 && b < 90;
    case K_TABBLUE: return b > 150 && r < 60 && g < 150;
    case K_PURPLE: return r > 110 && b > 140 && g < 100 && r > g + 40;
    }
    return false;
}
inline float Bottom::regionFrac(int x0, int y0, int x1, int y1, int kind) const
{
    int n = 0, ok = 0;
    for (int y = y0; y < y1; y += 2)
        for (int x = x0; x < x1; x += 2) { n++; int c[3]; px(x, y, c); if (PxIs(kind, c)) ok++; }
    return n ? (float)ok / n : 0;
}
inline bool Bottom::redIn(int x0, int y0, int x1, int y1) const
{
    int n = 0;
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) { if (x < 0 || x >= 320 || y < 0 || y >= 240) continue; int c[3]; px(x, y, c); if (PxIs(K_RED, c)) n++; }
    return n >= 8;
}

inline void HexAt(int i, float& x, float& y) { x = (i & 1) ? 165.0f : 12.0f; y = i < 2 ? 42.0f : 126.0f; }
inline bool InHex(int i, float x, float y)
{
    float x0, y0; HexAt(i, x0, y0);
    const float dx = x - x0, dy = y - y0;
    if (dx < 0 || dx > 142 || dy < 0 || dy > 72) return false;
    const float t = std::fabs(dy - 36) / 36 * 16;
    return dx >= t && dx <= 142 - t;
}

// the game's cursor on the commands with RUN: FIGHT 0, RUN 1, POKEMON 2, BAG 3 (-1: not read)
inline int CmdRead(const Bottom& b, bool bag, bool back)
{
    auto avg = [&](int x0, int y0, int x1, int y1) { float t = 0, n = 0; for (int y = y0; y < y1; y += 2) for (int x = x0; x < x1; x += 2) { t += b.lum(x, y); n++; } return t / n * 255; };
    // Sun and Moon: their lettering rests brighter and hardly pulses; the game's red arrow by FIGHT says it is chosen
    if (Sm())
    {
        if (b.redIn(232, 104, 258, 132)) return 0;
        std::vector<float> lift;
        if (bag) lift = { -1e30f, avg(140, 212, 180, 234) - 110.5f, avg(4, 66, 48, 90) - 153.5f, avg(8, 138, 52, 172) - 158.5f };
        else lift = { -1e30f, avg(140, 212, 180, 234) - 110.5f, avg(10, 95, 40, 125) - 135 };
        int i = 0; float m = -1e30f;
        for (int k = 0; k < (int)lift.size(); k++) if (lift[k] > m) { m = lift[k]; i = k; }
        return m > 6 ? i : -1;
    }
    const float fight = avg(270, 100, 310, 140) - 93, run = avg(140, 212, 180, 234) - 93;
    std::vector<float> lift;
    if (bag) lift = { fight, run, avg(4, 66, 48, 90) - 173.3f, avg(8, 138, 52, 172) - 195.4f };
    else if (back) lift = { fight, -1e30f, avg(10, 95, 40, 125) - 135 };
    else lift = { fight, run, avg(10, 95, 40, 125) - 135 };
    int i = 0; float m = -1e30f;
    for (int k = 0; k < (int)lift.size(); k++) if (lift[k] > m) { m = lift[k]; i = k; }
    return m > 4 ? i : -1;
}

// one try at the icon in its box (usumfix's icon_try): how many pixels it has, and its box
inline int IconTry(const Bottom& b, int slot, float ratio, int bx[4])
{
    const float cx = INFO_AT[slot][0], cy = INFO_AT[slot][1];
    const int x0 = (int)cx - 2, y0 = (int)cy - 2;
    static float l[ICON_H][ICON_W];
    static bool disc[ICON_H][ICON_W], dark[ICON_H][ICON_W], wall[ICON_H][ICON_W], reach[ICON_H][ICON_W], m[ICON_H][ICON_W];
    static int lab[ICON_H][ICON_W];
    for (int y = 0; y < ICON_H; y++)
        for (int x = 0; x < ICON_W; x++)
        {
            l[y][x] = b.lum(x0 + x, y0 + y);
            const float dx = (x0 + x) + 0.5f - cx, dy = (y0 + y) + 0.5f - cy;
            disc[y][x] = dx * dx + dy * dy < 11.5f * 11.5f;
        }
    for (int y = 0; y < ICON_H; y++)
        for (int x = 0; x < ICON_W; x++)
        {
            float nb = 0;
            for (int j = -1; j <= 1; j++)
                for (int i = -1; i <= 1; i++)
                {
                    if (!i && !j) continue;
                    const int yy = std::clamp(y + j, 0, ICON_H - 1), xx = std::clamp(x + i, 0, ICON_W - 1);
                    nb = std::max(nb, l[yy][xx]);
                }
            dark[y][x] = l[y][x] < ratio * nb && l[y][x] < 150.0f / 255 && !disc[y][x];
        }
    for (int y = 0; y < ICON_H; y++)
        for (int x = 0; x < ICON_W; x++)
            wall[y][x] = dark[y][x] || (y > 0 && dark[y - 1][x]) || (y < ICON_H - 1 && dark[y + 1][x]) || (x > 0 && dark[y][x - 1]) || (x < ICON_W - 1 && dark[y][x + 1]);
    std::vector<std::pair<int, int>> st;
    for (int y = 0; y < ICON_H; y++)
        for (int x = 0; x < ICON_W; x++)
        {
            reach[y][x] = false;
            if ((x == 0 || y == 0 || x == ICON_W - 1 || y == ICON_H - 1 || disc[y][x]) && !wall[y][x]) { reach[y][x] = true; st.push_back({ x, y }); }
        }
    while (!st.empty())
    {
        auto [x, y] = st.back(); st.pop_back();
        const int d[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
        for (auto& dd : d)
        {
            const int xx = x + dd[0], yy = y + dd[1];
            if (xx < 0 || yy < 0 || xx >= ICON_W || yy >= ICON_H || reach[yy][xx] || wall[yy][xx]) continue;
            reach[yy][xx] = true; st.push_back({ xx, yy });
        }
    }
    for (int y = 0; y < ICON_H; y++)
        for (int x = 0; x < ICON_W; x++)
        {
            bool inside = !reach[y][x];
            if (inside) inside = (y == 0 || !reach[y - 1][x]) && (y == ICON_H - 1 || !reach[y + 1][x]) && (x == 0 || !reach[y][x - 1]) && (x == ICON_W - 1 || !reach[y][x + 1]);
            m[y][x] = inside && !disc[y][x];
        }
    for (int it = 0; it < 40; it++)
    {
        std::vector<std::pair<int, int>> drop;
        for (int y = 0; y < ICON_H; y++)
            for (int x = 0; x < ICON_W; x++)
            {
                if (!m[y][x]) continue;
                int nb = 0;
                for (int j = -1; j <= 1; j++)
                    for (int i = -1; i <= 1; i++)
                    {
                        if (!i && !j) continue;
                        const int yy = y + j, xx = x + i;
                        if (yy >= 0 && xx >= 0 && yy < ICON_H && xx < ICON_W && m[yy][xx]) nb++;
                    }
                if (nb <= 1) drop.push_back({ x, y });
            }
        if (drop.empty()) break;
        for (auto& p : drop) m[p.second][p.first] = false;
    }
    std::vector<int> sizes;
    for (int y = 0; y < ICON_H; y++) for (int x = 0; x < ICON_W; x++) lab[y][x] = -1;
    for (int y = 0; y < ICON_H; y++)
        for (int x = 0; x < ICON_W; x++)
        {
            if (!m[y][x] || lab[y][x] != -1) continue;
            const int id = (int)sizes.size();
            int n = 0;
            lab[y][x] = id; st.push_back({ x, y });
            while (!st.empty())
            {
                auto [px, py] = st.back(); st.pop_back();
                n++;
                for (int j = -1; j <= 1; j++)
                    for (int i = -1; i <= 1; i++)
                    {
                        const int xx = px + i, yy = py + j;
                        if (xx < 0 || yy < 0 || xx >= ICON_W || yy >= ICON_H || lab[yy][xx] != -1 || !m[yy][xx]) continue;
                        lab[yy][xx] = id; st.push_back({ xx, yy });
                    }
            }
            sizes.push_back(n);
        }
    int big = 0;
    for (int v : sizes) big = std::max(big, v);
    const int keepMin = std::max(big / 5, 20);
    int total = 0;
    bx[0] = ICON_W; bx[1] = ICON_H; bx[2] = -1; bx[3] = -1;
    for (int y = 0; y < ICON_H; y++)
        for (int x = 0; x < ICON_W; x++)
        {
            if (!m[y][x] || sizes[lab[y][x]] < keepMin) continue;
            total++;
            bx[0] = std::min(bx[0], x); bx[1] = std::min(bx[1], y); bx[2] = std::max(bx[2], x); bx[3] = std::max(bx[3], y);
        }
    return total;
}

inline bool IconRead(const Bottom& b, int slot, float c[2])
{
    const float cx = INFO_AT[slot][0], cy = INFO_AT[slot][1];
    const int x0 = (int)cx - 2, y0 = (int)cy - 2;
    int bx[4] {}, total = 0;
    for (float ratio : { 0.6f, 0.66f, 0.72f }) { total = IconTry(b, slot, ratio, bx); if (total >= 120) break; }
    if (total >= 40) { c[0] = x0 + (bx[0] + bx[2] + 1) * 0.5f; c[1] = y0 + (bx[1] + bx[3] + 1) * 0.5f; return true; }
    c[0] = cx + 18; c[1] = cy + 17;
    return false;
}

inline Scene ReadScene(const Bottom& b)
{
    Scene s;
    auto white = [&](const int p[][2], int n) { int c = 0; for (int i = 0; i < n; i++) { int v[3]; b.px(p[i][0], p[i][1], v); if (v[0] >= 200 && v[1] >= 200 && v[2] >= 200) c++; } return c; };
    if (white(MI_PT, 16) * 8 >= 16 * 7) { s.state = MOVEINFO; return s; }
    if (white(MZ_PT, 16) * 16 >= 16 * 15) { s.state = MOVEINFO; s.zinfo = true; return s; }
    const float lit = std::max(b.ptsFrac(PT_ARENA, 8, 0, 0, 36), b.ptsFrac(PT_ARENA_SM, 8, 0, 0, 36));
    const float dim = std::max(b.ptsFrac(PT_ARENA_DIM, 8, 0, 0, 36), b.ptsFrac(PT_ARENA_DIM_SM, 8, 0, 0, 36)), back = b.ptsFrac(PT_BACK, 8, 0, 0, 36);
    if (dim >= 0.75f && back >= 0.75f)
    {
        int nb = 0;
        for (int i = 0; i < 4; i++) { s.bars[i] = b.ptsFrac(PT_ICIRC, 4, 0, 50 * (i - 1), 36) >= 0.75f; nb += s.bars[i]; }
        int hexes = 0;
        for (int h = 0; h < 4; h++) if (b.ptsFrac(PT_HEX[h], 5, 0, 0, 36) >= 0.6f) hexes++;
        if (hexes > 0 && nb == 0)
        {
            s.state = TARGETS;
            int best = 0;
            for (int i = 0; i < 4; i++)
            {
                const int tx = (i & 1) ? 165 : 13, ty = i < 2 ? 78 : 162;
                int n = 0;
                for (int y = ty - 14; y <= ty + 14; y++)
                    for (int x = tx - 14; x <= tx + 10; x++)
                    {
                        if (x < 0 || x >= 320 || y < 0 || y >= 240) continue;
                        int c[3]; b.px(x, y, c);
                        if (!PxIs(K_RED, c)) continue;
                        bool inAny = false;
                        for (int j = 0; j < 4; j++) inAny = inAny || InHex(j, x + 0.5f, y + 0.5f);
                        if (!inAny) n++;
                    }
                if (n > best) { best = n; s.sel = i; }
            }
        }
        else if (s.bars[0])
        {
            s.state = MOVES;
            s.big = b.regionFrac(10, 60, 90, 170, K_BRIGHT) > 0.3f;
            s.bigOn = s.big && b.regionFrac(84, 20, 140, 60, K_PURPLE) + b.regionFrac(126, 60, 142, 180, K_PURPLE) + b.regionFrac(84, 180, 140, 215, K_PURPLE) > 0.12f;
            for (int i = 0; i < 4; i++) if (s.bars[i] && b.redIn(142, 38 + 50 * i, 160, 56 + 50 * i)) s.sel = i;
            if (s.big && b.redIn(8, 92, 30, 112)) s.sel = 4;
            s.bigKind = b.maskOk(MP_ZEMB, 0.2f) && b.maskOk(MP_ZPOW, 0.2f) ? 1 : b.maskOk(MP_MSYM, 0.2f) && b.maskOk(MP_MEGA2, 0.2f) ? 2 : 0;
        }
        else if (b.regionFrac(100, 182, 300, 214, K_GOLD) > 0.5f)
        {
            s.state = ZMOVE;
            for (bool& v : s.bars) v = true;
        }
    }
    else if (dim >= 0.75f)
    {
        if (b.ptsFrac(PT_YESNO, 10, 0, 0, 36) >= 0.8f) s.state = YESNO;
        else if (b.maskOk(MP_FIGHT, 0.12f)) s.state = COMMANDS;
        else if (Sm()) s.state = IDLE; // (Sun and Moon: their darkened backdrop alone, the battle's start or a move playing, is a wait)
    }
    else if (b.ptsFrac(PT_WAIT, 10, 0, 0, 30) >= 0.8f) s.state = IDLE;
    else if (lit >= 0.75f)
        s.state = b.regionFrac(262, 36, 316, 76, K_FIGHT) >= 0.2f && b.regionFrac(262, 160, 316, 200, K_FIGHT2) >= 0.2f ? COMMANDS : IDLE;
    if (s.state == COMMANDS)
    {
        s.bag = b.regionFrac(5, 135, 55, 175, K_BAG) >= 0.5f || (Sm() && b.regionFrac(5, 135, 55, 175, K_BAGSM) >= 0.5f);
        s.ball = b.regionFrac(27, 19, 38, 30, K_ORANGE) >= 0.3f;
        s.weather = b.regionFrac(128, 8, 191, 18, K_TABBLUE) >= 0.5f;
        s.run = b.ptsFrac(PT_RUN, 8, 0, 0, 36) >= 0.5f;
        s.back = b.ptsFrac(PT_BACK, 8, 0, 0, 36) >= 0.75f;
        for (int i = 0; i < 4; i++)
        {
            const int cx = (int)INFO_AT[i][0], cy = (int)INFO_AT[i][1];
            int c[3]; b.px(cx, cy, c);
            s.info[i] = b.regionFrac(cx - 7, cy - 7, cx + 8, cy + 8, K_ORANGE2) >= 0.3f && c[0] > 200 && c[1] > 200 && c[2] > 200;
        }
        for (int slot = 0; slot < 4; slot++) s.iconHave[slot] = IconRead(b, slot, s.iconC[slot]);
    }
    return s;
}

// the scene kept frame to frame (usumfix's frame loop): the arrow bobs, so a place seen last is kept while the screen
// is the same; save: the moves' back button is kept lit for a move's details (the caller saves the bottom screen)
struct Reader
{
    bool have = false;
    Scene last;
    unsigned long long known = 0; // (the frame a battle screen was last known)
    Scene Read(const uint8_t* rgb, unsigned long long now, bool& save)
    {
        const Bottom bottom { rgb };
        Scene s = ReadScene(bottom);
        if (have)
        {
            const Scene& prev = last;
            if (s.sel < 0 && s.state == prev.state) s.sel = prev.sel;
            if (s.state == COMMANDS && prev.state == COMMANDS && prev.bag) s.bag = true;
            if (s.state == MOVES && prev.state == MOVES && s.big && prev.big && s.bigKind == 0) s.bigKind = prev.bigKind;
        }
        if (s.state == COMMANDS && (s.run || (s.back && !s.bag)))
        {
            s.cmdSel = CmdRead(bottom, s.bag, !s.run);
            if (s.cmdSel < 0 && have && last.state == COMMANDS) s.cmdSel = last.cmdSel;
        }
        save = s.state == MOVES || s.state == ZMOVE || s.state == TARGETS;
        if (s.state != NONE) known = now;
        last = s; have = true;
        return s;
    }
    bool KnownWithin(unsigned long long now, unsigned long long frames) const { return known != 0 && now - known < frames; }
};

} // namespace UsScene
