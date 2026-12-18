// emu3ds: the battle buttons as FullDex's built 3DS games draw them (omega-nx's battle_look.rs, ported): every
// piece is drawn by the battle program (battle_gl.h, omega-nx's BATTLE_SOURCE) from its 80 numbers, reading the
// bottom screen as it is this frame. The geometry is orasfix's (Omega Ruby, Alpha Sapphire, X and Y) and
// CharizardMT's usumfix's (Ultra Sun and Ultra Moon). Numbers by index as BATTLE_SOURCE has them.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace Look {

constexpr int PARAMS = 80;
using P = std::array<float, PARAMS>;

// a piece: where on the window (x, y, w, h, whole pixels from the top left) and its numbers; saved: read from the
// bottom screen as last saved (the moves' back button behind a move's details)
struct Piece { int to[4]; P p; bool saved = false; };
// an area of the window that touches the bottom screen at a point
struct Button { int area[4]; float at[2]; };

// a shape: 0 a rounded box (radius), 1 slanted ends (slant), 2 pointed ends, 3 corners cut, 4 a move bar, 5 wavy
struct Shape { float kind, slant, radius; };
// a panel of usumfix's: where, its corners cut by c (or rounded by c)
struct Pan { float x, y, w, h, c; bool round; };
// usumfix's Fit: how a button's own picture is refitted to a panel
struct Fit { float x0, y0, x1, y1, b0, b1, acx, sx, acy, sy, mirror; };
// a piece of the game's lettering: its box, two points of its plate, two of its letters, two more of its plate, columns
struct Mask { float sx, sy, w, h; float plate[4], fill[4], more[4], cols[2]; };
// a button's lettering and surface
struct Label { float patch[4], letters[4], cx, cy, cut[2][4], gray[4]; };
// a move panel's parts (row 1; row 2 is 60 lower)
struct MoveArt { float name[4], badge[4], pp[4], colx_top, colx_band, line_x; };
using Probe = std::array<float, 8>;

enum BodyKind { B_FIT, B_COLUMN, B_STOPS, B_FACE, B_SOLID };
struct Body
{
    BodyKind kind;
    Fit fit {};
    float column[6] {};
    float stops[7][3] {};
    float gloss = 0, shade = 0;
    float rect[4] {}; // (a face's rectangle, a solid's colour)
    static Body MakeFit(const Fit& f) { Body b; b.kind = B_FIT; b.fit = f; return b; }
    static Body Column(const float c[6], float gloss, float shade) { Body b; b.kind = B_COLUMN; std::copy(c, c + 6, b.column); b.gloss = gloss; b.shade = shade; return b; }
    static Body Stops(const float st[7][3], float gloss, float shade) { Body b; b.kind = B_STOPS; for (int i = 0; i < 7; i++) for (int k = 0; k < 3; k++) b.stops[i][k] = st[i][k]; b.gloss = gloss; b.shade = shade; return b; }
    static Body Face(const float r[4]) { Body b; b.kind = B_FACE; std::copy(r, r + 4, b.rect); return b; }
    static Body Solid(float r, float g, float bl, float a) { Body b; b.kind = B_SOLID; b.rect[0] = r; b.rect[1] = g; b.rect[2] = bl; b.rect[3] = a; return b; }
};

inline void Rect(float x, float y, float w, float h, int out[4])
{
    out[0] = (int)std::floor(x); out[1] = (int)std::floor(y);
    out[2] = (int)std::ceil(x + w) - out[0]; out[3] = (int)std::ceil(y + h) - out[1];
}

// ---- the games' lettering and parts (battle_look.rs)
constexpr Label LAB_FIGHT_PLAIN { { 238, 92, 240, 112 }, {}, 0, 102, {}, {} };
constexpr Label LAB_BAG { { 56, 207.5f, 60, 235 }, { 10, 211, 54, 230.5f }, 31.5f, 221.5f, {}, {} };
constexpr Label LAB_RUN { { 179.6f, 208, 181.4f, 233 }, { 140.8f, 213, 178.9f, 231 }, 160, 222.5f, {}, { 140, 227.5f, 180, 232 } };
constexpr Label LAB_MON { { 247, 206, 254, 230 }, { 256.5f, 206.5f, 320, 229 }, 288.5f, 220.5f, { { 264.5f, 227.5f, 268, 229.5f }, { 317.8f, 225.6f, 320.5f, 229.5f } }, {} };
constexpr Label LAB_BACK { { 281.5f, 203, 284.5f, 238 }, { 287, 209, 316, 236.5f }, 301.5f, 223, {}, {} };
constexpr Label LAB_SHIFT { { 10.5f, 220, 12.5f, 239.5f }, { 12.5f, 220.5f, 68, 238 }, 40.25f, 229.25f, {}, {} };
constexpr Label LAB_RESTORE { { 40, 163.5f, 44, 185 }, { 96, 168, 156.5f, 182 }, 126.25f, 174.5f, {}, {} };
constexpr Label LAB_SUMMARY { { 22, 200.5f, 26, 220.5f }, { 31, 202.5f, 95.5f, 218 }, 63.25f, 210.25f, {}, {} };
constexpr Label LAB_CHECK { { 237.5f, 201, 239.5f, 220 }, { 143, 202.5f, 236.5f, 218 }, 189.75f, 210.25f, {}, {} };
constexpr float ART_CARD[4] = { 54, 52.5f, 266, 142 };
constexpr Probe Arrow(float x, float y) { return { x + 1, y + 0.5f, x - 1, y + 2.5f, x - 3, y + 3.5f, x - 5, y + 4.5f }; }
constexpr Probe PROBE_CARD = Arrow(173, 41), PROBE_RESTORE = Arrow(140, 154), PROBE_SUMMARY = Arrow(75, 188), PROBE_CHECK = Arrow(196, 190), PROBE_DETAILS_BACK = Arrow(311, 189);
constexpr float ART_MESSAGE[4] = { 2, 172.5f, 200, 194.5f };
constexpr float ART_FIGHT[4] = { 84, 89.2f, 236, 113.8f };
constexpr float ART_ROT[2][4] = { { 4, 194, 47, 237 }, { 54, 194, 97, 237 } };
constexpr MoveArt MOVE_LEFT { { 3, 52.5f, 139, 69 }, { 1, 71.5f, 51, 88.5f }, { 62, 72, 142, 88 }, 4.5f, 56.5f, 4.5f };
constexpr MoveArt MOVE_RIGHT_XY { { 177, 52.5f, 313, 69 }, { 175, 71.5f, 227, 88.5f }, { 237, 72, 319.5f, 88 }, 315.5f, 231.5f, 315.5f };
constexpr MoveArt MOVE_RIGHT { { 179.5f, 52.5f, 315.5f, 69 }, { 269.5f, 71.5f, 320, 88.5f }, { 178, 72, 258, 88 }, 315.5f, 264.5f, 315.5f };
constexpr Probe MOVE_PROBE[4] = { { 67, 45, 69, 45, 71, 45, 73, 45 }, { 257, 45, 259, 45, 261, 45, 263, 45 }, { 67, 105, 69, 105, 71, 105, 73, 105 }, { 257, 105, 259, 105, 261, 105, 263, 105 } };
constexpr Probe PROBE_FIGHT { 203, 103, 205, 103, 207, 101, 209, 99 };
constexpr Probe PROBE_BAG { 35, 183, 37, 184, 39, 184, 41, 183 };
constexpr Probe PROBE_RUN { 163, 201, 165, 201, 167, 202, 169, 201 };
constexpr Probe PROBE_MON { 291, 180, 294, 180, 297, 179, 299, 181 };

// the pieces of one frame's buttons, in window pixels; s: the scale (1 at a 720 pixel high top screen); now: the
// frame (for the pulse)
struct Drawing
{
    std::vector<Piece> pieces;
    std::vector<Button> buttons;
    float s;
    unsigned long long now = 0;
    explicit Drawing(float scale, unsigned long long frame = 0) : s(scale), now(frame) {}

    // a piece drawn at (x, y, w, h) by the numbers p; they count from the piece's top left, which Rect rounds down
    void Push(float x, float y, float w, float h, P p)
    {
        Piece pc;
        Rect(x, y, w, h, pc.to);
        p[2] += x - pc.to[0];
        p[3] += y - pc.to[1];
        pc.p = p;
        pieces.push_back(pc);
    }
    static P Shaped(float mode, Shape sh, float w, float h, float pad)
    {
        P p {};
        p[0] = mode; p[1] = sh.kind;
        p[2] = pad; p[3] = pad; p[4] = w; p[5] = h;
        p[6] = sh.radius; p[7] = sh.slant;
        return p;
    }
    void Shadow(float x, float y, float w, float h, Shape sh)
    {
        const float pad = 10 * s, off = 3 * s;
        P p = Shaped(1, sh, w, h, pad);
        p[8] = 5 * s;
        p[24] = 0; p[25] = 0; p[26] = 0; p[27] = 0.42f;
        Push(x - pad, y - pad + off, w + 2 * pad, h + 2 * pad, p);
    }
    void Frame(P& p, const Probe* probe) const
    {
        p[9] = 2.2f * s; p[10] = 2.0f * s; p[8] = 9.0f * s;
        if (probe) { p[14] = 1; std::copy(probe->begin(), probe->end(), p.begin() + 16); }
    }
    void Panel(const float src[4], float x, float y, float w, float h, Shape sh, const Probe* probe)
    {
        const float pad = 10 * s;
        Shadow(x, y, w, h, sh);
        P p = Shaped(3, sh, w, h, pad);
        std::copy(src, src + 4, p.begin() + 24);
        Frame(p, probe);
        Push(x - pad, y - pad, w + 2 * pad, h + 2 * pad, p);
    }
    // X and Y's party buttons: the game's art in FullDex's rounded edge, a white border round it, gold and thicker when chosen
    void Ringed(const float src[4], float x, float y, float w, float h, Shape sh, bool chosen)
    {
        const float pad = 10 * s;
        Shadow(x, y, w, h, sh);
        const float b = chosen ? 3 * s : 1.5f * s;
        // (the border: a plain tab, as Look::fill with its radius)
        P f = Shaped(12, Shape { 0, 0, sh.radius + b }, w + 2 * b, h + 2 * b, 1);
        f[24] = 1; f[25] = chosen ? 0.78f : 1; f[26] = chosen ? 0.10f : 1; f[27] = 1;
        if (sh.kind != 0) { f[1] = sh.kind; f[7] = sh.slant; }
        Push(x - b - 1, y - b - 1, w + 2 * b + 2, h + 2 * b + 2, f);
        P p = Shaped(3, sh, w, h, pad);
        std::copy(src, src + 4, p.begin() + 24);
        Frame(p, nullptr);
        p[9] = 0;
        Push(x - pad, y - pad, w + 2 * pad, h + 2 * pad, p);
    }
    // a piece of the game's art at (x, y, w, h), soft edges; extra sets more numbers
    template <class F> void Element(const float src[4], float x, float y, float w, float h, F extra)
    {
        P p {};
        p[0] = 4; p[4] = w; p[5] = h; p[8] = 2 * s;
        std::copy(src, src + 4, p.begin() + 24);
        extra(p);
        Push(x, y, w, h, p);
    }
    void Element(const float src[4], float x, float y, float w, float h) { Element(src, x, y, w, h, [](P&) {}); }
    // a button whose body is the game's surface row for row with its lettering, the lettering centred on it
    void LabelBtn(const Label& lb, float x, float y, float w, float h, Shape sh, const Probe* probe, float k, const float* veto)
    {
        const float pad = 10 * s;
        Shadow(x, y, w, h, sh);
        P p = Shaped(8, sh, w, h, pad);
        p[24] = lb.patch[0]; p[25] = lb.patch[2]; p[26] = lb.patch[1]; p[27] = lb.patch[3];
        p[28] = lb.cy; p[29] = h * 0.5f; p[30] = k;
        Frame(p, probe);
        if (veto) { std::copy(veto, veto + 4, p.begin() + 53); p[57] = 1; }
        Push(x - pad, y - pad, w + 2 * pad, h + 2 * pad, p);
        const float* l = lb.letters;
        if (l[2] <= l[0]) return;
        const float ex = x + w * 0.5f + (l[0] - lb.cx) * k, ey = y + h * 0.5f + (l[1] - lb.cy) * k;
        Element(l, ex, ey, (l[2] - l[0]) * k, (l[3] - l[1]) * k, [&](P& q) {
            for (int i = 0; i < 2; i++)
            {
                const float* c = lb.cut[i];
                if (c[2] > c[0]) { const int at = 37 + 4 * i; q[at] = (c[0] - l[0]) * k; q[at + 1] = (c[1] - l[1]) * k; q[at + 2] = (c[2] - l[0]) * k; q[at + 3] = (c[3] - l[1]) * k; }
            }
            const float* g = lb.gray;
            if (g[2] > g[0]) { q[45] = (g[0] - l[0]) * k; q[46] = (g[1] - l[1]) * k; q[47] = (g[2] - l[0]) * k; q[48] = (g[3] - l[1]) * k; }
        });
    }
    // a move rebuilt: its body from the panel's top and band, its name centred, badge left, PP right
    void MovePanel(const MoveArt& ma, float dy, float x, float y, float w, float h, Shape sh, const Probe& probe)
    {
        const float pad = 10 * s;
        Shadow(x, y, w, h, sh);
        P p = Shaped(5, sh, w, h, pad);
        p[24] = ma.colx_top; p[25] = 49 + dy; p[26] = ma.colx_top; p[27] = 71 + dy;
        p[28] = ma.colx_band; p[29] = 71 + dy; p[30] = ma.colx_band; p[31] = 92 + dy;
        p[32] = 0.5f; p[33] = ma.line_x; p[34] = 46.5f + dy;
        Frame(p, &probe);
        Push(x - pad, y - pad, w + 2 * pad, h + 2 * pad, p);
        const float k = h * 0.40f / 18.0f;
        auto down = [&](const float* r, float o[4]) { o[0] = r[0]; o[1] = r[1] + dy; o[2] = r[2]; o[3] = r[3] + dy; };
        float name[4], badge[4], pp[4];
        down(ma.name, name); down(ma.badge, badge); down(ma.pp, pp);
        const float nw = (name[2] - name[0]) * k, nh = (name[3] - name[1]) * k;
        Element(name, x + (w - nw) * 0.5f, y + h * 0.28f - nh * 0.5f, nw, nh);
        const float bw = (badge[2] - badge[0]) * k, bh = (badge[3] - badge[1]) * k;
        Element(badge, x + 10 * s, y + h * 0.72f - bh * 0.5f, bw, bh);
        const float pw = (pp[2] - pp[0]) * k, ph = (pp[3] - pp[1]) * k;
        Element(pp, x + w - 10 * s - pw, y + h * 0.72f - ph * 0.5f, pw, ph);
    }
    void IconBadge(float x, float y, float d, Shape sh)
    {
        const float pad = 10 * s;
        Shadow(x, y, d, d, sh);
        P p = Shaped(13, sh, d, d, pad);
        p[24] = 160; p[25] = 138; p[26] = 184; p[27] = 123; p[28] = 199;
        Frame(p, nullptr);
        Push(x - pad, y - pad, d + 2 * pad, d + 2 * pad, p);
    }
    void Mega(float x, float y, float d)
    {
        const float pad = 10 * s;
        const Shape circle { 0, 0, d * 0.5f };
        Shadow(x, y, d, d, circle);
        P p = Shaped(14, circle, d, d, pad);
        p[24] = d * 0.5f / 57.0f;
        const Probe hand { 192.5f, 213.5f, 194.5f, 214.5f, 196.5f, 215.5f, 198.5f, 208.5f };
        Frame(p, &hand);
        p[15] = 1; p[10] = 0;
        Push(x - pad, y - pad, d + 2 * pad, d + 2 * pad, p);
    }
    // one target of a double, triple or horde battle's picker (orasfix's draw_target_slot)
    void Target(float x0, float dy, float x, float y, float w, float hp)
    {
        const size_t start = pieces.size();
        const float pad = 10 * s, k = hp / 39.0f;
        const float tabH = 28 * s, ov = 6 * s;
        const float tw = w * 0.74f, ty = y - tabH + ov, tx = x + (w - tw) * 0.5f;
        const Shape tab { 0, 0, 7 * s };
        Shadow(tx, ty, tw, tabH, tab);
        P p = Shaped(12, tab, tw, tabH, pad);
        p[24] = 0.17f; p[25] = 0.17f; p[26] = 0.18f; p[27] = 0.94f;
        Frame(p, nullptr);
        p[10] = 1 * s;
        Push(tx - pad, ty - pad, tw + 2 * pad, tabH + 2 * pad, p);
        const Shape hex { 2, hp * 0.36f, 0 };
        Shadow(x, y, w, hp, hex);
        P q = Shaped(8, hex, w, hp, pad);
        q[24] = x0 + 14.5f; q[25] = x0 + 16.5f; q[26] = 57.5f + dy; q[27] = 95.5f + dy;
        q[28] = 76.5f + dy; q[29] = hp * 0.5f; q[30] = k;
        const float hand[8] = { 54.5f, 70.5f, 57.5f, 67.5f, 60.5f, 64.5f, 63.5f, 62.5f };
        Probe probe {};
        for (int i = 0; i < 4; i++) { probe[2 * i] = x0 + hand[2 * i]; probe[2 * i + 1] = hand[2 * i + 1] + dy; }
        Frame(q, &probe);
        q[15] = 1;
        const float ring[8] = { x0 - 4.5f, 77.5f + dy, x0 - 4.5f, 79.5f + dy, x0 + 30.5f, 99.5f + dy, x0 + 50.5f, 99.5f + dy };
        std::copy(ring, ring + 8, q.begin() + 58);
        q[66] = 1;
        Push(x - pad, y - pad, w + 2 * pad, hp + 2 * pad, q);
        const float icon[4] = { x0 + 12, 60.5f + dy, x0 + 73.5f, 93.5f + dy };
        const float ex = x + w * 0.5f + (icon[0] - (x0 + 41)) * k, ey = y + hp * 0.5f + (icon[1] - (76.5f + dy)) * k;
        const float iw = (icon[2] - icon[0]) * k, ih = (icon[3] - icon[1]) * k;
        const float foot[4] = { -1, -1, (x0 + 50 - icon[0]) * k, (64 + dy - icon[1]) * k };
        Element(icon, ex, ey, iw, ih, [&](P& e) { e[8] = 6 * s; std::copy(foot, foot + 4, e.begin() + 37); });
        const float name[4] = { x0 + 2, 44.5f + dy, x0 + 80, 61 + dy };
        const float nk = k * 0.92f;
        const float cx = x + w * 0.5f, cy = ty + (tabH - ov) * 0.5f + 0.5f * s;
        const float nx = cx - (x0 + 41 - name[0]) * nk, ny = cy - (52.5f + dy - name[1]) * nk;
        Element(name, nx, ny, (name[2] - name[0]) * nk, (name[3] - name[1]) * nk, [](P& e) { e[36] = 1; });
        for (size_t i = start; i < pieces.size(); i++)
        {
            P& e = pieces[i].p;
            e[67] = 1;
            e[68] = x0 + 15.5f; e[69] = 62.5f + dy; e[70] = x0 + 15.5f; e[71] = 94.8f + dy;
        }
    }
    void Plate(float x, float y, float w, float h, Shape sh, const float rgba[4])
    {
        const float pad = 10 * s;
        Shadow(x, y, w, h, sh);
        P p = Shaped(12, sh, w, h, pad);
        std::copy(rgba, rgba + 4, p.begin() + 24);
        Frame(p, nullptr);
        p[10] = 1 * s;
        Push(x - pad, y - pad, w + 2 * pad, h + 2 * pad, p);
    }
    void Words(const float src[4], float x, float y, float w, float h) { Element(src, x, y, w, h, [](P& p) { p[36] = 1; }); }
    // the pieces since start show only while the game draws what they stand for (BATTLE_SOURCE's present)
    void OnlyWhen(size_t start, float kind, const float* pts, int n)
    {
        for (size_t i = start; i < pieces.size(); i++)
        {
            P& p = pieces[i].p;
            p[67] = kind;
            std::copy(pts, pts + 4, p.begin() + 68);
            if (n >= 6) { p[72] = 1; p[73] = pts[4]; p[74] = pts[5]; }
        }
    }
    void OnlyWhenFour(size_t start, float kind, const float pts[8])
    {
        for (size_t i = start; i < pieces.size(); i++)
        {
            P& p = pieces[i].p;
            if (p[67] == 0) { p[67] = kind; std::copy(pts, pts + 8, p.begin() + 68); }
        }
    }
    void OnlyIf(size_t start, float kind, const float* pts, int n)
    {
        for (size_t i = start; i < pieces.size(); i++) { P& p = pieces[i].p; p[67] = kind; std::copy(pts, pts + n, p.begin() + 68); }
    }

    // ---- CharizardMT's look for Ultra Sun and Moon (usumfix.c)
    static Shape PanShape(const Pan& pn, float g)
    {
        if (pn.round) return Shape { 0, 0, std::max(0.0f, std::min({ pn.c + g, pn.w * 0.5f + g - 0.25f, pn.h * 0.5f + g - 0.25f })) };
        return Shape { 3, 0, pn.c + g * 0.4142f };
    }
    void PanShadow(const Pan& pn)
    {
        const float soft = 8 * s, pad = soft + 2;
        P p = Shaped(1, PanShape(pn, 0), pn.w, pn.h, pad);
        p[8] = soft;
        p[24] = 0; p[25] = 0; p[26] = 0; p[27] = 0.45f; p[28] = 1;
        Push(pn.x + 2 * s - pad, pn.y + 3 * s - pad, pn.w + 2 * pad, pn.h + 2 * pad, p);
    }
    void PanDraw(const Pan& pn, const Body& body, bool frame, const Probe* probe)
    {
        const float g = frame ? 2.5f * s : 0, w = pn.w + 2 * g, h = pn.h + 2 * g;
        const float glow = 10 * s, pad = glow + 2;
        P p = Shaped(3, PanShape(pn, g), w, h, pad);
        p[76] = 1;
        if (frame) { p[9] = 1.5f * s; p[10] = 1.0f * s; }
        p[8] = glow;
        if (probe) { p[14] = 1; p[15] = 2; std::copy(probe->begin(), probe->end(), p.begin() + 16); }
        const float inner[4] = { g, g, pn.w, pn.h };
        switch (body.kind)
        {
        case B_FACE:
        {
            const float* src = body.rect;
            const float kx = (src[2] - src[0]) / pn.w, ky = (src[3] - src[1]) / pn.h;
            p[24] = src[0] - g * kx; p[25] = src[1] - g * ky; p[26] = src[2] + g * kx; p[27] = src[3] + g * ky;
            break;
        }
        case B_FIT:
        {
            const Fit& f = body.fit;
            p[0] = 16;
            std::copy(inner, inner + 4, p.begin() + 24);
            p[28] = 0.12f; p[29] = 0.08f; p[30] = f.mirror; p[31] = f.sx / s;
            p[32] = f.acx; p[33] = f.acy; p[34] = f.sy / s;
            p[35] = f.x0; p[36] = f.y0; p[37] = f.x1; p[38] = f.y1; p[39] = f.b0; p[40] = f.b1;
            break;
        }
        case B_COLUMN:
            p[0] = 17;
            std::copy(inner, inner + 4, p.begin() + 24);
            p[28] = body.gloss; p[29] = body.shade; p[30] = 1;
            std::copy(body.column, body.column + 6, p.begin() + 31);
            break;
        case B_STOPS:
            p[0] = 17;
            std::copy(inner, inner + 4, p.begin() + 24);
            p[28] = body.gloss; p[29] = body.shade; p[30] = 0;
            for (int i = 0; i < 7; i++) for (int k = 0; k < 3; k++) p[31 + 3 * i + k] = body.stops[i][k];
            break;
        case B_SOLID:
            p[0] = 12;
            std::copy(body.rect, body.rect + 4, p.begin() + 24);
            break;
        }
        Push(pn.x - g - pad, pn.y - g - pad, w + 2 * pad, h + 2 * pad, p);
    }
    // usumfix's label: the game's lettering m centred on (cx, cy) at ks, on a pill of its plate's colour; shown only
    // while the game shows it unless when gives the check instead (all zero: always)
    void LabelUs(const Mask& m, float cx, float cy, float ks, bool pill, float padx, float pady, const float* when)
    {
        const size_t start = pieces.size();
        const float w = m.w * ks, h = m.h * ks, x = cx - w * 0.5f, y = cy - h * 0.5f;
        if (pill)
        {
            const float px = padx * ks, py = pady * ks, pw = w + 2 * px, ph = h + 2 * py;
            const Shape shape { 0, 0, std::min(pw, ph) * 0.5f - 0.25f };
            const float pad = 2;
            P p = Shaped(18, shape, pw, ph, pad);
            p[24] = m.plate[0]; p[25] = m.plate[1]; p[26] = m.plate[2]; p[27] = m.plate[3];
            p[28] = m.more[0]; p[29] = m.more[1]; p[30] = m.more[2]; p[31] = m.more[3];
            Push(x - px - pad, y - py - pad, pw + 2 * pad, ph + 2 * pad, p);
        }
        const float mg = 1.5f;
        const float key = !pill ? 3.0f : m.sx > 200 ? 1.0f : 0.0f;
        const float c0 = m.cols[1] > m.cols[0] ? m.cols[0] : m.sx, c1 = m.cols[1] > m.cols[0] ? m.cols[1] : m.sx + m.w;
        const float l0 = (c0 - m.sx) * ks, l1 = (m.sx + m.w - c1) * ks;
        const float src[4] = { c0 - mg / ks, m.sy - mg / ks, c1 + mg / ks, m.sy + m.h + mg / ks };
        Element(src, x + l0 - mg, y - mg, w - l0 - l1 + 2 * mg, h + 2 * mg, [&](P& p) { p[8] = 1; p[36] = key; });
        if (when)
        {
            bool all = true;
            for (int i = 0; i < 8; i++) all = all && when[i] == 0;
            if (!all) OnlyIf(start, 11, when, 8);
        }
        else
        {
            const float pts[8] = { m.plate[0], m.plate[1], m.plate[2], m.plate[3], m.fill[0], m.fill[1], m.fill[2], m.fill[3] };
            OnlyIf(start, 10, pts, 8);
        }
    }
    void Disc(float ax, float ay, float ar, float cx, float cy, float r)
    {
        const float g = 1.8f * s, rr = r + g, pad = 2;
        P p = Shaped(3, Shape { 0, 0, rr }, 2 * rr, 2 * rr, pad);
        p[76] = 1; p[9] = g; p[10] = 0;
        const float k = ar / r;
        p[24] = ax - rr * k; p[25] = ay - rr * k; p[26] = ax + rr * k; p[27] = ay + rr * k;
        Push(cx - rr - pad, cy - rr - pad, 2 * rr + 2 * pad, 2 * rr + 2 * pad, p);
    }
    void IconUs(const float src[4], float x, float y, float w, float h) { Element(src, x, y, w, h, [](P& p) { p[36] = 2; p[8] = 0.5f; }); }
    void BarUs(float t, float x, float y, float k, const Probe& probe)
    {
        const float w = 176 * k, h = 50 * k;
        const Shape bar { 4, 17 * k, 0 };
        {
            const float soft = 5 * k, pad = soft + 2.2f * k + 2;
            P p = Shaped(1, bar, w, h, pad);
            p[8] = soft; p[77] = 28 * k; p[78] = 2.2f * k;
            p[24] = 0; p[25] = 0; p[26] = 0; p[27] = 0.5f; p[28] = 1;
            Push(x + 2 * k - pad, y + 3 * k - pad, w + 2 * pad, h + 2 * pad, p);
        }
        const float g = 1.3f * k, glow = 7 * k, pad = g + glow + 2;
        P p = Shaped(3, bar, w, h, pad);
        p[76] = 1; p[77] = 28 * k; p[78] = g; p[9] = g; p[10] = 0; p[8] = glow;
        p[24] = 144; p[25] = t; p[26] = 320; p[27] = t + 50;
        bool any = false;
        for (float v : probe) any = any || v != 0;
        if (any) { p[14] = 1; p[15] = 2; std::copy(probe.begin(), probe.end(), p.begin() + 16); }
        Push(x - pad, y - pad, w + 2 * pad, h + 2 * pad, p);
        const float tag[4] = { 240.5f, t + 41.5f, 326.5f, t + 53.5f };
        const float tw = (tag[2] - tag[0]) * k, th = (tag[3] - tag[1]) * k;
        P q = Shaped(3, Shape { 0, 0, 5.5f * k }, tw, th, 1);
        std::copy(tag, tag + 4, q.begin() + 24);
        Push(x + (tag[0] - 144) * k - 1, y + (tag[1] - t) * k - 1, tw + 2, th + 2, q);
    }
    void PieceShadow(Shape sh, float cut, float x, float y, float w, float h, float k, float grow)
    {
        const float soft = 5 * k, pad = soft + grow * k + 2;
        P p = Shaped(1, sh, w, h, pad);
        p[8] = soft; p[77] = cut; p[78] = grow * k;
        p[24] = 0; p[25] = 0; p[26] = 0; p[27] = 0.5f; p[28] = 1;
        Push(x + 2 * k - pad, y + 3 * k - pad, w + 2 * pad, h + 2 * pad, p);
    }
    void ZbarUs(float x, float y, float k)
    {
        const float w = 267 * k, h = 53 * k;
        const Shape sh { 4, 15 * k, 0 };
        PieceShadow(sh, 31 * k, x, y, w, h, k, 2.2f);
        const float g = 1.3f * k, glow = 7 * k, pad = g + glow + 2;
        P p = Shaped(3, sh, w, h, pad);
        p[76] = 1; p[77] = 31 * k; p[78] = g; p[9] = g; p[10] = 0; p[8] = glow; p[13] = 1;
        p[24] = 53; p[25] = 173; p[26] = 320; p[27] = 226;
        Push(x - pad, y - pad, w + 2 * pad, h + 2 * pad, p);
    }
    void HexUs(float x0, float y0, float x, float y, float k)
    {
        const float w = 142 * k, h = 72 * k;
        const Shape sh { 2, 16 * k, 0 };
        PieceShadow(sh, 0, x, y, w, h, k, 2.8f);
        const float g = 1.3f * k, glow = 7 * k, pad = 0.6f * k + g + glow + 2;
        P p = Shaped(3, sh, w, h, pad);
        p[76] = 1; p[78] = 0.6f * k + g; p[9] = g; p[10] = 0; p[8] = glow;
        p[24] = x0; p[25] = y0; p[26] = x0 + 142; p[27] = y0 + 72;
        Push(x - pad, y - pad, w + 2 * pad, h + 2 * pad, p);
    }
    void HexTipUs(float x0, float y0, float adx, float x, float y, float k)
    {
        const float w = 142 * k, h = 72 * k;
        const Shape sh { 2, 16 * k, 0 };
        const float pad = 0.6f * k + 2;
        P p = Shaped(3, sh, w, h, pad);
        p[78] = 0.6f * k;
        p[24] = x0 + adx; p[25] = y0; p[26] = x0 + adx + 142; p[27] = y0 + 72;
        Push(x - pad, y - pad, 19 * k + pad, h + 2 * pad, p);
    }
    void FlatUs(const float src[4], float x, float y, float k)
    {
        const float w = (src[2] - src[0]) * k, h = (src[3] - src[1]) * k;
        const Shape sh { 0, 0, 0 };
        PieceShadow(sh, 0, x, y, w, h, k, 0.8f);
        P p = Shaped(3, sh, w, h, 1);
        std::copy(src, src + 4, p.begin() + 24);
        Push(x - 1, y - 1, w + 2, h + 2, p);
    }
    void WavyUs(const float tops[9], const float bots[9], float ymin, float ymax, float x, float y, float k, float g)
    {
        const float E = 6;
        x -= E * k;
        const float w = (320 + E) * k, h = (ymax - ymin) * k;
        const Shape sh { 5, 0, 0 };
        auto at = [](const float* c, float sx) { const float f = std::min(std::max(sx, 0.0f) / 40.0f, 8.0f); const int i = std::min((int)std::floor(f), 7); return c[i] + (c[i + 1] - c[i]) * (f - i); };
        auto curves = [&](P& p) { for (int i = 0; i < 9; i++) { const float sx = -E + (320 + E) * i / 8.0f; p[37 + i] = (at(tops, sx) - ymin) * k; p[46 + i] = (at(bots, sx) - ymin) * k; } };
        const float gk = g * k, soft = 8 * s;
        {
            const float pad = gk + soft + 2;
            P p = Shaped(1, sh, w, h, pad);
            p[8] = soft; p[78] = gk;
            p[24] = 0; p[25] = 0; p[26] = 0; p[27] = 0.45f; p[28] = 1;
            curves(p);
            Push(x + 2 * s - pad, y + 3 * s - pad, w + 2 * pad, h + 2 * pad, p);
        }
        const float pad = gk + 2;
        P p = Shaped(3, sh, w, h, pad);
        p[76] = 1; p[78] = gk; p[9] = gk; p[10] = 0;
        p[24] = -E; p[25] = ymin; p[26] = 320; p[27] = ymax;
        curves(p);
        Push(x - pad, y - pad, w + 2 * pad, h + 2 * pad, p);
    }
    void LitSince(size_t start, bool lit) { if (lit) for (size_t i = start; i < pieces.size(); i++) if (pieces[i].p[0] != 1) pieces[i].p[13] = 1; }
    void AlphaSince(size_t start, float a) { for (size_t i = start; i < pieces.size(); i++) pieces[i].p[79] = a; }
    P* FirstFramed(size_t start) { for (size_t i = start; i < pieces.size(); i++) if (pieces[i].p[0] != 1 && pieces[i].p[9] > 0) return &pieces[i].p; return nullptr; }
    void GlowFirst(size_t start, bool magenta, bool gold) { if (P* p = FirstFramed(start)) { if (magenta) { (*p)[76] = 2; (*p)[13] = 1; } else if (gold) (*p)[13] = 1; } }
    void Unprobe(size_t start) { for (size_t i = start; i < pieces.size(); i++) pieces[i].p[14] = 0; }
    // fulldex: the first framed panel since start glows gold, wider and pulsing about once a second (#264)
    void PulseFirst(size_t start)
    {
        const float t = (float)now * 6.2831853f / 60.0f, strength = 0.4f + 0.6f * (0.5f - 0.5f * std::cos(t));
        if (P* p = FirstFramed(start)) { (*p)[13] = strength; (*p)[8] = 24 * s; }
    }
    void Btn(float x, float y, float w, float h, float ax, float ay) { Button b; Rect(x, y, w, h, b.area); b.at[0] = ax; b.at[1] = ay; buttons.push_back(b); }
};

} // namespace Look
