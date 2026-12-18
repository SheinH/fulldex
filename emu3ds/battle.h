// emu3ds: the single-screen battle buttons, as FullDex's built 3DS games have them (omega-nx's battle.rs, ported):
// in a battle the bottom screen's menus are not shown whole in the corner but as their own buttons over the top
// screen, drawn by the battle program from the bottom screen as it is this frame (battle_look.h, battle_gl.h).
// Omega Ruby, Alpha Sapphire, X and Y: orasfix's look, the menu up told by the textures the game draws it with
// (the core's fulldex_watch, the same hashes as battle.rs). Ultra Sun and Ultra Moon: CharizardMT's look
// (usumfix), the screen up read from the bottom screen's pixels (usum_scene.h). A tap on a button touches the
// bottom screen where that button is.
#pragma once
#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>
#include "battle_look.h"
#include "usum_scene.h"

namespace Battle {

using Look::Piece;
using Look::Button;
using Look::Shape;
using Look::Pan;
using Look::Body;
using Look::Probe;

enum Menu { NONE, COMMANDS, MOVES, TARGETS, BAG, PARTY, PARTYCHOICE, PARTYWAIT, PARTYWHERE, ITEMS, ITEM, DETAILS };
inline const char* Name(Menu m)
{
    static const char* n[] = { "none", "commands", "moves", "targets", "bag", "party", "party choice", "party wait", "party where", "items", "item", "details" };
    return n[m];
}

// the textures watched for (battle.rs): hash, width, height
struct Marker { uint64_t hash; uint32_t w, h; };
enum { M_COMMANDS, M_MOVES, M_MOVES_PANELS, M_TARGETS, M_DETAILS0, M_DETAILS1,
       M_MOVES_XY, M_TARGETS_XY, M_BAG_XY, M_PARTY_XY, M_ITEMS_XY, M_ITEM_XY, M_SUMMARY_XY, M_HORDE_XY,
       M_COMMANDS_US, M_MOVES_US, M_EXTRA0, M_EXTRA1, M_EXTRA2, M_EXTRA3, M_EXTRA4, M_COUNT };
inline const Marker* Markers()
{
    static const Marker m[M_COUNT] = {
        { 0x8535cf198ec59946ull, 64, 64 },   // the command menu's FIGHT burst
        { 0xccfefc1481fa76c4ull, 32, 32 },   // a small picture of the move list
        { 0xd1cdf89593504900ull, 256, 64 },  // the move list's panels
        { 0xbe86baf718a0e94full, 128, 64 },  // the target picker's plates
        { 0x85aa8b72db5dfc37ull, 256, 64 },  // a Pokemon picked from the party: two of its frames
        { 0xfbc8e6e2fc470e8aull, 256, 64 },
        { 0x0b2631df9e5ed538ull, 32, 32 },   // X and Y: the move list's own
        { 0x1fc37ae1a78583c9ull, 128, 64 },  // X and Y: the target picker's plates
        { 0x18f4cf988a69a75eull, 256, 128 }, // X and Y: the bag's pockets
        { 0xc195a0fc3255e9deull, 32, 32 },   // X and Y: the party's slots
        { 0xd15cafd02f3b8d64ull, 256, 64 },  // X and Y: a pocket's items
        { 0xcc2624b69b6619adull, 32, 8 },    // X and Y: an item's page
        { 0xa19caef0cc6ad1c2ull, 64, 64 },   // X and Y: a Pokemon's summary
        { 0x3175093cef700804ull, 512, 128 }, // X and Y: a horde battle
        { 0xadef8ace204177c1ull, 64, 64 },   // Ultra Sun and Moon: the FIGHT burst
        { 0x5f87dbb731b9d3a9ull, 256, 256 }, // Ultra Sun and Moon: the move list
        { 0x1b3f13f4a2cf5c30ull, 64, 32 },   // the move list's other buttons: the small buttons' frame,
        { 0x56a17262764baed7ull, 64, 64 },   // the rotate arrows,
        { 0x0e525e4e73354125ull, 64, 32 },   // and three of the Mega button's and greyed SHIFT's
        { 0x50b23e5c09e92ae0ull, 64, 32 },
        { 0x955b6cccce051c55ull, 64, 32 },
    };
    return m;
}

enum Game { G_NONE, G_ORAS, G_XY, G_USUM };
inline Game GameOf(const std::string& id)
{
    if (id == "000400000011C400" || id == "000400000011C500") return G_ORAS;
    if (id == "0004000000055D00" || id == "0004000000055E00") return G_XY;
    if (id == "00040000001B5000" || id == "00040000001B5100") return G_USUM;
    // (Sun and Moon: their battles laid out as Ultra Sun and Moon's, as the built games: the same screens, read the same way)
    if (id == "0004000000164800" || id == "0004000000175E00") return G_USUM;
    return G_NONE;
}
inline bool Knows(const std::string& id) { return GameOf(id) != G_NONE; }

constexpr uint64_t RECENT = 6;         // frames a marker counts for after it was last drawn with
constexpr uint32_t IDLE_TEXTURES = 3;  // the most draws the bottom screen has with only the dimmed menu
constexpr uint64_t ICON_WAIT = 20;     // frames the icon on FIGHT waits for the burst to fade in
constexpr uint64_t WHOLE_WAIT = 40;    // X and Y: frames the bottom screen is wanted whole before it shows so

// what the corner shows: the bottom screen whole, nothing, or the buttons
enum Show { WHOLE, HIDE, BUTTONS };

// the input a frame had: the frame, each marker's last frame and draws in it, the bottom screen's draws this
// frame, A held or the screen touched, B pressed
struct Frame
{
    uint64_t now;
    const uint64_t* last;
    const uint32_t* times;
    uint32_t drawsNow;
    bool choosing, back;
};

// ---- CharizardMT's numbers (usumfix): lettering, refits, colours
using Look::Mask;
using Look::Fit;
constexpr Mask M_FIGHT { 246, 111, 73, 21, { 267, 114, 277, 116 }, { 286, 113, 304, 114 }, { 255, 118, 296, 118 }, { 0, 0 } };
constexpr Mask M_MON_T { 0, 111, 76, 19, { 29, 116, 40, 119 }, { 57, 116, 34, 118 }, { 32, 118, 71, 120 }, { 0, 0 } };
constexpr Mask M_MON_W { 0, 93, 71, 17, { 57, 97, 66, 99 }, { 39, 98, 62, 99 }, { 33, 95, 6, 101 }, { 0, 0 } };
constexpr Mask M_BAG { 0, 178, 36, 16, { 11, 181, 29, 183 }, { 16, 182, 15, 183 }, { 4, 183, 25, 184 }, { 0, 0 } };
// (Sun and Moon's BAG label sits elsewhere on its plate)
constexpr Mask M_BAG_SM { 17, 177, 34, 17, { 22, 182, 25, 183 }, { 27, 181, 33, 181 }, { 22, 186, 29, 188 }, { 0, 0 } };
constexpr Mask M_RUN { 139, 218, 40, 17, { 149, 223, 158, 224 }, { 152, 222, 163, 223 }, { 143, 220, 171, 221 }, { 0, 0 } };
constexpr Mask M_ZPOW { 0, 158, 86, 20, { 48, 164, 27, 166 }, { 65, 163, 51, 165 }, { 5, 160, 78, 162 }, { 0, 0 } };
constexpr Mask M_ZEMB { 0, 82, 111, 68, { 52, 108, 33, 114 }, { 53, 83, 36, 95 }, { 88, 117, 39, 125 }, { 3, 106 } };
constexpr Mask M_MEGA1 { 1, 146, 44, 14, { 19, 149, 37, 154 }, { 36, 148, 25, 152 }, { 3, 148, 17, 150 }, { 0, 0 } };
constexpr Mask M_MEGA2 { 1, 163, 82, 17, { 45, 167, 65, 169 }, { 58, 167, 69, 168 }, { 18, 165, 55, 168 }, { 0, 0 } };
constexpr Mask M_MSYM { 21, 60, 58, 70, { 47, 72, 60, 86 }, { 46, 75, 44, 88 }, { 51, 61, 56, 79 }, { 0, 0 } };
constexpr Fit F_FIGHT { 256, 72, 319.5f, 170, 103, 136, 319.5f, 0.37f, -1, 0, -1 };
constexpr Fit F_MON_T { 0.5f, 70, 50, 150, 108, 134, 0.5f, 0.456f, -1, 0, 1 };
constexpr Fit F_MON_W { 0.5f, 64, 52, 92, 0, 0, 0.5f, 0.36f, -1, 0, 1 };
constexpr Fit F_BAG { 0.5f, 132, 62, 176, 0, 0, 0.5f, 0.45f, -1, 0, 1 };
constexpr Fit F_RUN { 112, 205, 208, 240, 0, 0, 159, 1 / 1.45f, 226.5f, 1 / 1.45f, 0 };
constexpr Fit F_RUN_WIDE { 113, 205, 206, 240, 0, 0, 159, 1 / 1.45f, 226.5f, 1 / 1.45f, -1 };
constexpr float G_ZCOL[6] = { 3, 40, 42, 198, 79, 178 };
constexpr float G_BACK[6] = { 1, 5, 212, 239, 0, 0 };
constexpr float BACK_CROP[4] = { 4, 215.5f, 23, 234.5f };
constexpr float BALL_CROP[4] = { 3.5f, 3.5f, 23.5f, 23.5f };
constexpr float WEATHER_CROP[4] = { 136, 1, 188, 31 };
constexpr float ALWAYS[8] = {};

// ---- the menus up, frame by frame (battle.rs's menu(), shown())
struct Tracker
{
    Game game = G_NONE;
    Menu menu = NONE;
    Show show = WHOLE;
    uint32_t count = 99;   // the draws of the last frame that drew the bottom screen
    uint64_t drawn = 0;    // that frame
    uint64_t now = 0;
    const uint64_t* last = nullptr;
    const uint32_t* times = nullptr;
    bool menuSeen = false; uint64_t menuSeenAt = 0;
    bool commandsUp = false, picked = false; uint64_t commandsSince = 0, pickedAt = 0, lastChoose = 0;
    // X and Y
    Menu held = NONE; uint64_t heldAt = 0;
    uint64_t oneSince = ~0ull, choice = 0, choiceSeen = 0, otherSince = ~0ull, backAt = 0, whereAt = 0, wholeAt = 0, lastUp = 0, wholeSince = ~0ull;
    bool where = false;
    Menu settledMenu = NONE; uint64_t settledAt = 0;
    // Ultra Sun and Moon
    UsScene::Reader reader;
    UsScene::Scene scene;
    bool sceneOn = false;  // a battle of theirs is on: the bottom screen read back
    bool sm = false;       // Sun and Moon (laid out as Ultra Sun and Moon)
    bool inBattle = false; // the battle's module is loaded (Sun and Moon: their own textures are not watched, so this says a battle is on)
    uint64_t usSeen = 0;
    int lastSel = -1; uint64_t lastSelAt = 0;

    bool Idle() const { return count <= IDLE_TEXTURES; }
    uint64_t Seen(int m) const { return last[m]; }
    bool Recent(uint64_t s) const { return s != 0 && now - s <= RECENT; }
    uint64_t Settled(Menu m) { if (m != settledMenu) { settledMenu = m; settledAt = now; } return now - settledAt; }
    bool IconReady() const { return commandsUp && !picked && now - commandsSince >= ICON_WAIT; }

    // A held or the screen touched (a new press once), B pressed
    void Input(bool choosing, bool back)
    {
        if (back) backAt = now;
        if (choosing)
        {
            lastChoose = now;
            if (commandsUp && !picked) { picked = true; pickedAt = now; }
        }
    }

    Menu MenuXY()
    {
        const struct { int m; Menu menu; } all[] = { { M_COMMANDS, COMMANDS }, { M_MOVES_XY, MOVES }, { M_TARGETS, TARGETS }, { M_TARGETS_XY, TARGETS }, { M_BAG_XY, BAG },
                                                     { M_PARTY_XY, PARTY }, { M_ITEMS_XY, ITEMS }, { M_ITEM_XY, ITEM } };
        Menu m = NONE;
        uint64_t at = 0;
        if (!Idle())
            for (const auto& a : all)
            {
                const uint64_t s = Seen(a.m);
                if (s != 0 && s + 2 >= drawn && now - drawn <= 600 && s >= at) { at = s; m = a.menu; }
            }
        if (m != NONE) { held = m; heldAt = now; }
        else if (held == TARGETS && Idle()) m = NONE;
        else if (now - heldAt <= (Idle() ? 20u : 30u)) m = held;
        const uint32_t partyTimes = times[M_PARTY_XY];
        const bool two = m == PARTY && partyTimes == 2;
        if (choice != 0) choiceSeen = now;
        const uint64_t chose = choiceSeen;
        bool other = m == PARTY ? partyTimes >= 3 : m != NONE;
        if (other) otherSince = std::min(otherSince, now); else otherSince = ~0ull;
        other = other && now - otherSince >= 6;
        if (other) where = false;
        else if (two && chose != 0 && now - chose <= 90 && now - backAt > 60) { if (!where) { where = true; whereAt = now; } }
        if (backAt > whereAt) where = false;
        const bool whereUp = where && m == PARTY;
        const uint64_t sum = Seen(M_SUMMARY_XY);
        const bool summary = sum != 0 && sum + 2 >= drawn;
        if (summary) { menuSeen = true; wholeAt = now; }
        const bool one = !summary && !whereUp && m == PARTY && partyTimes == 1;
        uint64_t since = ~0ull;
        if (one) { oneSince = std::min(oneSince, now); since = oneSince; } else oneSince = ~0ull;
        uint64_t newest = 0;
        for (int k : { M_COMMANDS, M_MOVES_XY, M_TARGETS, M_TARGETS_XY, M_BAG_XY, M_PARTY_XY, M_ITEMS_XY, M_ITEM_XY }) newest = std::max(newest, Seen(k));
        if (!summary && one && now - since >= 1 && now - since < 8 && choice == 0) { menuSeen = true; return PARTYWAIT; }
        Menu out;
        if (summary) out = NONE;
        else if (whereUp) out = PARTYWHERE;
        else if (one && now - since >= 8) { choice = now; out = PARTYCHOICE; }
        else if (choice != 0 && newest <= choice && !Idle()) out = PARTYCHOICE;
        else { choice = 0; out = m; }
        if (out != NONE) menuSeen = true;
        const bool cmds = out == COMMANDS;
        if (cmds) lastUp = now;
        const bool gone = !cmds && now - lastUp > 10;
        if (cmds && !commandsUp) { commandsUp = true; commandsSince = now; }
        else if (gone) { commandsUp = false; picked = false; }
        if (cmds && picked && now - pickedAt > 45 && now - Seen(M_COMMANDS) <= 1) { picked = false; commandsSince = now; }
        return out;
    }

    Menu MenuORAS()
    {
        const uint64_t commands = Seen(M_COMMANDS), moves = std::max({ Seen(M_MOVES), Seen(M_MOVES_PANELS), Seen(M_MOVES_XY) });
        const uint64_t targets = Seen(M_TARGETS);
        const uint64_t details = Recent(Seen(M_DETAILS0)) && Recent(Seen(M_DETAILS1)) ? std::min(Seen(M_DETAILS0), Seen(M_DETAILS1)) : 0;
        const struct { uint64_t s; Menu m; } all[] = { { commands, COMMANDS }, { moves, MOVES }, { targets, TARGETS }, { details, DETAILS } };
        Menu out = NONE;
        uint64_t at = 0;
        for (const auto& a : all) if (Recent(a.s) && a.s >= at) { at = a.s; out = a.m; }
        if (out != NONE) menuSeen = true;
        const bool cmds = out == COMMANDS;
        if (cmds && !commandsUp) { commandsUp = true; commandsSince = now; }
        else if (!cmds) { commandsUp = false; picked = false; }
        return out;
    }

    // this frame: what the corner shows and the menu up
    void Update(const Frame& f)
    {
        now = f.now; last = f.last; times = f.times;
        if (f.drawsNow) { count = f.drawsNow; drawn = now; }
        Input(f.choosing, f.back);
        if (game == G_USUM)
        {
            // their battles: read back while one of the battle's own textures has been drawn in the last minute
            for (int m : { M_COMMANDS_US, M_MOVES_US, M_COMMANDS, M_MOVES, M_MOVES_PANELS }) usSeen = std::max(usSeen, Seen(m));
            sceneOn = sm ? inBattle : usSeen != 0 && now - usSeen <= 3600;
            return; // (the scene is read in SceneFrom, with the read-back)
        }
        const Menu m = game == G_XY ? MenuXY() : MenuORAS();
        menu = m;
        Show s;
        if (m == NONE)
            s = !menuSeen ? WHOLE : (Idle() && now - wholeAt > 10) ? HIDE : WHOLE;
        else if (m == TARGETS && game == G_XY && count < 16) s = HIDE;
        else if (game == G_XY && (Settled(m) < 12 || m == PARTYWAIT)) s = HIDE;
        else s = BUTTONS;
        if (m != NONE) Settled(m);
        // X and Y: the whole bottom screen only after it has been wanted for WHOLE_WAIT frames running
        if (s == WHOLE && game == G_XY && menuSeen)
        {
            if (wholeSince == ~0ull) wholeSince = now;
            if (now - wholeSince < WHOLE_WAIT) s = HIDE;
        }
        else wholeSince = ~0ull;
        if (m == NONE && now - menuSeenAt > 3600) menuSeen = false;
        if (m != NONE) menuSeenAt = now;
        show = s;
    }

    // Ultra Sun and Moon: the scene from this frame's read-back; save: the bottom screen should be saved now
    void SceneFrom(const uint8_t* rgb, bool& save)
    {
        save = false;
        if (!rgb) { scene = UsScene::Scene(); show = WHOLE; return; }
        scene = reader.Read(rgb, now, save);
        if (scene.state == UsScene::NONE) show = reader.KnownWithin(now, 10) ? HIDE : WHOLE;
        else if (scene.state == UsScene::IDLE) show = HIDE;
        else show = BUTTONS;
    }
};

// ---- layouts

// orasfix's (battle.rs's layout_at): Omega Ruby, Alpha Sapphire, X and Y. top: x, y, w, h of the top screen
inline void LayoutAt(Tracker& t, Menu menu, const float top[4], float size, std::vector<Piece>& pieces, std::vector<Button>& buttons)
{
    using namespace Look;
    const bool xy = t.game == G_XY;
    const float s = 0.85f * top[3] / 720.0f * std::clamp(size, 50.0f, 200.0f) / 100.0f;
    const float gx = top[0], gy = top[1], gw = top[2], gh = top[3];
    const float bottom = gy + gh - 20 * s, right = gx + gw - 22 * s;
    Drawing d(s, t.now);
    const size_t first = d.pieces.size();
    const Shape square { 0, 0, 10 * s };
    const float back = 58 * s;
    switch (menu)
    {
    case COMMANDS:
    {
        const float tw = 420 * s, gap = 9 * s, rh = 56 * s, fh = 66 * s, rw = (tw - 2 * gap) / 3;
        const float x0 = right - tw, ry = bottom - rh, fy = ry - gap - fh;
        const Shape small { 1, 7 * s, 0 }, big { 1, 10 * s, 0 }, badge { 0, 0, 9 * s };
        const size_t start0 = d.pieces.size();
        d.Panel(ART_FIGHT, x0, fy, tw, fh, big, &PROBE_FIGHT);
        if (t.IconReady()) { const float bs = fh - 16 * s; d.IconBadge(x0 + 18 * s, fy + 8 * s, bs, badge); }
        d.Btn(x0, fy, tw, fh, 160, 100);
        const Label* labels[3] = { &LAB_BAG, &LAB_RUN, &LAB_MON };
        const Probe* probes[3] = { &PROBE_BAG, &PROBE_RUN, &PROBE_MON };
        const float at[3][2] = { { 46, 212 }, { 160, 218 }, { 276, 211 } };
        static const float veto[4] = { 150.5f, 204.5f, 180.5f, 204.5f };
        for (int i = 0; i < 3; i++)
        {
            const float x = x0 + i * (rw + gap);
            d.LabelBtn(*labels[i], x, ry, rw, rh, small, probes[i], 1.65f * s, i == 1 ? veto : nullptr);
            d.Btn(x, ry, rw, rh, at[i][0], at[i][1]);
        }
        // (X and Y light the button the game's arrow is on from where the arrow is drawn: not read here, so none)
        if (xy) d.Unprobe(start0);
        break;
    }
    case MOVES:
    {
        const float bw = 214 * s, bh = 62 * s, gap = 10 * s;
        const float x0 = right - 2 * bw - gap, y1 = bottom - bh, y0 = y1 - gap - bh;
        const Shape panel { 1, 9 * s, 0 };
        const float moves[4][4] = { { 0, 42, 152, 56 }, { 163, 42, 157, 56 }, { 0, 100, 152, 60 }, { 163, 100, 157, 60 } };
        const float pos[4][2] = { { x0, y0 }, { x0 + bw + gap, y0 }, { x0, y1 }, { x0 + bw + gap, y1 } };
        for (int m = 0; m < 4; m++)
        {
            const MoveArt& art = (m & 1) == 0 ? MOVE_LEFT : xy ? MOVE_RIGHT_XY : MOVE_RIGHT;
            const size_t start = d.pieces.size();
            d.MovePanel(art, m >= 2 ? 60.0f : 0.0f, pos[m][0], pos[m][1], bw, bh, panel, MOVE_PROBE[m]);
            if (xy) d.Unprobe(start);
            d.Btn(pos[m][0], pos[m][1], bw, bh, moves[m][0] + moves[m][2] / 2, moves[m][1] + moves[m][3] / 2);
        }
        // what the battle adds below the moves: Mega Evolution, back, SHIFT or the turn buttons (each only while drawn)
        const bool rotation = t.Recent(t.Seen(M_EXTRA1));
        const bool mega = !rotation && t.Recent(t.Seen(M_EXTRA3));
        bool anyExtra = false;
        for (int e = M_EXTRA0; e <= M_EXTRA4; e++) anyExtra = anyExtra || t.Recent(t.Seen(e));
        const bool smallBtn = !mega && anyExtra;
        const float big = 2 * bh + gap;
        const float bkx = x0 - gap - back - (mega ? big + gap : 0);
        d.LabelBtn(LAB_BACK, bkx, bottom - back, back, back, square, nullptr, 1.55f * s, nullptr);
        d.Btn(bkx, bottom - back, back, back, 291, 220);
        if (mega)
        {
            const size_t start = d.pieces.size();
            d.Mega(x0 - gap - big, y0, big);
            const float pts[6] = { 118.5f, 204.5f, 176.5f, 180.5f, 128.5f, 191.5f };
            d.OnlyWhen(start, 3, pts, 6);
            d.Btn(x0 - gap - big, y0, big, big, 160, 199);
        }
        if (rotation)
        {
            const float r = 54 * s, ry = bottom - r - 2 * s;
            const Shape circle { 0, 0, r * 0.5f };
            const float p0[4] = { 8.5f, 210.5f, 12.5f, 222.5f }, p1[6] = { 58.5f, 210.5f, 62.5f, 222.5f, 50.5f, 214.5f };
            const float at[2][2] = { { 25.5f, 215.5f }, { 75.5f, 201 } };
            for (int i = 0; i < 2; i++)
            {
                const float rx = bkx - (2 - i) * (r + gap);
                const size_t start = d.pieces.size();
                d.Panel(ART_ROT[i], rx, ry, r, r, circle, nullptr);
                if (i == 0) d.OnlyWhen(start, 2, p0, 4); else d.OnlyWhen(start, 2, p1, 6);
                d.Btn(rx, ry, r, r, at[i][0], at[i][1]);
            }
        }
        else if (smallBtn)
        {
            const float sw = 92 * s, sh = back, sx = bkx - gap - sw;
            const size_t start = d.pieces.size();
            d.LabelBtn(LAB_SHIFT, sx, bottom - sh, sw, sh, square, nullptr, 1.25f * s, nullptr);
            const float pts[4] = { 69.5f, 236.5f, 11.5f, 226.5f };
            d.OnlyWhen(start, 2, pts, 4);
            d.Btn(sx, bottom - sh, sw, sh, 24, 226);
        }
        break;
    }
    case PARTYCHOICE:
    {
        const float k = 1.4f * s, gap = 10 * s, bw = 120 * k, bh = 28 * k, wide = 2 * bw + gap;
        const Shape pill { 0, 0, bh * 0.5f };
        const float x0 = right - wide, y2 = bottom - bh, y1 = y2 - gap - bh;
        const float cells[2][4] = { { 4, 196, 120, 28 }, { 130, 196, 120, 28 } };
        for (int i = 0; i < 2; i++)
        {
            const float* c = cells[i];
            const float x = x0 + i * (bw + gap);
            const float src[4] = { c[0] + 1.5f, c[1] + 1.5f, c[0] + c[2] - 1.5f, c[1] + c[3] - 1.5f };
            d.Ringed(src, x, y2, bw, bh, pill, false);
            d.Btn(x, y2, bw, bh, c[0] + c[2] / 2, c[1] + c[3] / 2);
        }
        const float top1[4] = { 5.5f, 162.5f, 248.5f, 187.5f };
        d.Ringed(top1, x0, y1, wide, bh, pill, false);
        d.Btn(x0, y1, wide, bh, 127, 175);
        const float kc = wide / 308, ch = 103 * kc;
        const float card[4] = { 8, 45, 312, 144 };
        d.Ringed(card, x0, y1 - gap - ch, wide, ch, Shape { 0, 0, 15 * kc }, false);
        d.Btn(x0, y1 - gap - ch, wide, ch, 160, 120);
        const size_t start = d.pieces.size();
        const float band[4] = { 0, 169, 320, 205 };
        d.Panel(band, x0, y1, wide, bh, Shape { 0, 0, bh * 0.5f }, nullptr);
        const float four[8] = { 20.5f, 200.5f, 100.5f, 200.5f, 150.5f, 200.5f, 225.5f, 200.5f };
        d.OnlyWhenFour(start, 5, four);
        const float bkx = x0 - gap - back;
        d.LabelBtn(LAB_BACK, bkx, bottom - back, back, back, square, nullptr, 1.55f * s, nullptr);
        d.Btn(bkx, bottom - back, back, back, 291, 220);
        break;
    }
    case PARTYWHERE:
    {
        const float k = 1.4f * s, gap = 10 * s, bw = 120 * k, bh = 28 * k, wide = 2 * bw + gap;
        const float x0 = right - wide, by = bottom - bh;
        const float msg[4] = { 0, 203, 250, 228 };
        d.Panel(msg, x0, by, wide, bh, Shape { 0, 0, bh * 0.5f }, nullptr);
        const float kc = bw / 140, ch = 59 * kc, cy = by - gap - ch;
        const Shape card { 0, 0, ch * 0.36f };
        const float cells[2][4] = { { 15, 115, 155, 174 }, { 165, 115, 305, 174 } };
        for (int i = 0; i < 2; i++)
        {
            const float x = x0 + i * (bw + gap);
            d.Ringed(cells[i], x, cy, bw, ch, card, false);
            d.Btn(x, cy, bw, ch, (cells[i][0] + cells[i][2]) / 2, (cells[i][1] + cells[i][3]) / 2);
        }
        const float hw = 128 * kc, hh = 66 * kc;
        const float mon[4] = { 96, 26, 224, 92 };
        d.Ringed(mon, x0 + (wide - hw) / 2, cy - gap - hh, hw, hh, Shape { 0, 0, 12 * kc }, false);
        const float bkx = x0 - gap - back;
        d.LabelBtn(LAB_BACK, bkx, bottom - back, back, back, square, nullptr, 1.55f * s, nullptr);
        d.Btn(bkx, bottom - back, back, back, 291, 220);
        break;
    }
    case BAG:
    case PARTY:
    {
        const bool bag = menu == BAG;
        const float bagCells[4][4] = { { 6, 12, 148, 72 }, { 166, 12, 147, 72 }, { 6, 97, 148, 72 }, { 166, 97, 147, 72 } };
        const float partyCells[6][4] = { { 0, 4, 158, 50 }, { 161, 8, 159, 50 }, { 0, 64, 158, 50 }, { 161, 68, 159, 50 }, { 0, 124, 158, 50 }, { 161, 128, 159, 50 } };
        const int rows = bag ? 2 : 3;
        const float k = bag ? 1.45f * s : 1.4f * s, gap = 10 * s;
        const float* c0 = bag ? bagCells[0] : partyCells[0];
        const float cw = c0[2] * k, ch = c0[3] * k;
        const float foot = bag ? 29 * k : 0;
        const float x0 = right - 2 * cw - gap;
        const float topY = bottom - foot - (bag ? gap : 0) - rows * ch - (rows - 1) * gap;
        const Shape shape { 0, 0, bag ? 14 * s : ch * 0.5f };
        for (int i = 0; i < 2 * rows; i++)
        {
            const float* c = bag ? bagCells[i] : partyCells[i];
            const float x = x0 + (i % 2) * (cw + gap), y = topY + (i / 2) * (ch + gap);
            if (bag)
            {
                const float px = c[0] + 8, py = c[1] + 8, pw = c[2] - 10, ph = 62;
                const float pr[4] = { px, py, px + pw, py + ph };
                d.Panel(pr, x + 8 * k, y + 8 * k, pw * k, ph * k, Shape { 0, 0, ph * k * 0.5f }, nullptr);
                const float ix = c[0] + 1, iy = c[1] + 2, id = 31;
                const float ir[4] = { ix, iy, ix + id, iy + id };
                d.Panel(ir, x + 1 * k, y + 2 * k, id * k, id * k, Shape { 0, 0, id * k * 0.5f }, nullptr);
            }
            else
            {
                const float r[4] = { c[0], c[1], c[0] + c[2], c[1] + c[3] };
                d.Panel(r, x, y, cw, ch, shape, nullptr);
            }
            d.Btn(x, y, cw, ch, c[0] + c[2] / 2, c[1] + c[3] / 2);
        }
        if (bag)
        {
            const float lw = 240 * k, lh = foot;
            const float r[4] = { 5, 200, 245, 229 };
            d.Panel(r, right - lw, bottom - lh, lw, lh, Shape { 0, 0, lh * 0.5f }, nullptr);
            d.Btn(right - lw, bottom - lh, lw, lh, 125, 214);
        }
        const float bkx = x0 - gap - back;
        d.LabelBtn(LAB_BACK, bkx, bottom - back, back, back, square, nullptr, 1.55f * s, nullptr);
        d.Btn(bkx, bottom - back, back, back, 291, 220);
        break;
    }
    case ITEMS:
    {
        const float k = 1.4f * s, gap = 10 * s, cw = 152 * k, ch = 44 * k, foot = 45 * k;
        const float x0 = right - 2 * cw - gap, topY = bottom - foot - gap - 3 * ch - 2 * gap;
        for (int i = 0; i < 6; i++)
        {
            static const float rowsY[3] = { 12, 72, 132 };
            const float cx = i % 2 ? 163.0f : 3.0f, cy = rowsY[i / 2];
            const float x = x0 + (i % 2) * (cw + gap), y = topY + (i / 2) * (ch + gap);
            const float r1[4] = { cx + 2, cy, cx + 152, cy + 30 };
            d.Panel(r1, x + 2 * k, y, 150 * k, 30 * k, Shape { 0, 0, 15 * k }, nullptr);
            const float r2[4] = { cx + 74, cy + 28, cx + 129, cy + 42 };
            d.Panel(r2, x + 74 * k, y + 28 * k, 55 * k, 14 * k, Shape { 0, 0, 7 * k }, nullptr);
            d.Btn(x, y, cw, ch, cx + 77, cy + 15);
        }
        const float fy = bottom - foot;
        const float arrows[2][2] = { { 7, 29.5f }, { 72, 94.5f } };
        for (auto& a : arrows)
        {
            const float x = x0 + (a[0] - 3) * k;
            const float r[4] = { a[0], 187, a[0] + 45, 232 };
            d.Panel(r, x, fy, 45 * k, 45 * k, Shape { 0, 0, 22.5f * k }, nullptr);
            d.Btn(x, fy, 45 * k, 45 * k, a[1], 210);
        }
        const float nm[4] = { 120, 190, 252, 232 };
        d.Panel(nm, x0 + 117 * k, fy + 2 * k, 132 * k, 42 * k, Shape { 0, 0, 8 * k }, nullptr);
        const float bkx = x0 - gap - back;
        d.LabelBtn(LAB_BACK, bkx, bottom - back, back, back, square, nullptr, 1.55f * s, nullptr);
        d.Btn(bkx, bottom - back, back, back, 291, 220);
        break;
    }
    case ITEM:
    {
        const float k = 1.45f * s, gap = 10 * s, pw = 300 * k, ph = 110 * k, uw = 230 * k, uh = 28 * k;
        const float x0 = right - pw;
        const float card[4] = { 0, 38, 300, 148 };
        d.Panel(card, x0, bottom - uh - gap - ph, pw, ph, Shape { 0, 0, 12 * s }, nullptr);
        const float use[4] = { 15, 200, 245, 228 };
        d.Panel(use, right - uw, bottom - uh, uw, uh, Shape { 0, 0, uh * 0.5f }, nullptr);
        d.Btn(right - uw, bottom - uh, uw, uh, 130, 214);
        const float bkx = right - uw - gap - back;
        d.LabelBtn(LAB_BACK, bkx, bottom - back, back, back, square, nullptr, 1.55f * s, nullptr);
        d.Btn(bkx, bottom - back, back, back, 291, 220);
        break;
    }
    case DETAILS:
    {
        const float cw = 400 * s, gap = 9 * s, rh = 54 * s, ch = cw * 92 / 212;
        const float x0 = right - cw, row = bottom - rh, ry = row - gap - rh, cy = ry - gap - ch;
        const Shape big { 1, 10 * s, 0 }, small { 1, 7 * s, 0 };
        d.Panel(ART_CARD, x0, cy, cw, ch, big, &PROBE_CARD);
        d.Btn(x0, cy, cw, ch, 160, 96);
        size_t start = d.pieces.size();
        d.LabelBtn(LAB_RESTORE, x0, ry, cw, rh, small, &PROBE_RESTORE, 1.55f * s, nullptr);
        d.Btn(x0, ry, cw, rh, 126, 174);
        const float half = (cw - gap) / 2;
        d.LabelBtn(LAB_SUMMARY, x0, row, half, rh, small, &PROBE_SUMMARY, 1.55f * s, nullptr);
        d.Btn(x0, row, half, rh, 62, 210);
        d.LabelBtn(LAB_CHECK, x0 + half + gap, row, half, rh, small, &PROBE_CHECK, 1.45f * s, nullptr);
        d.Btn(x0 + half + gap, row, half, rh, 189, 210);
        const float on[4] = { 60.5f, 175.5f, 230.5f, 176.5f };
        d.OnlyWhen(start, 2, on, 4);
        start = d.pieces.size();
        const float mh = 2 * rh + gap;
        const float dark[4] = { 0.10f, 0.11f, 0.12f, 0.92f };
        d.Plate(x0, ry, cw, mh, small, dark);
        const float ww = cw * 0.88f, wh = cw * 0.88f * 22 / 198;
        d.Words(ART_MESSAGE, x0 + (cw - ww) / 2, ry + (mh - wh) / 2, ww, wh);
        const float msg[6] = { 280.5f, 228.5f, 270.5f, 236.5f, 60.5f, 175.5f };
        d.OnlyWhen(start, 2, msg, 6);
        const float bkx = x0 - gap - back;
        d.LabelBtn(LAB_BACK, bkx, bottom - back, back, back, square, &PROBE_DETAILS_BACK, 1.55f * s, nullptr);
        d.Btn(bkx, bottom - back, back, back, 291, 220);
        break;
    }
    case TARGETS:
    {
        const bool triple = xy ? (t.Seen(M_HORDE_XY) != 0 && t.now - t.Seen(M_HORDE_XY) <= 120) : t.times[M_TARGETS] >= 5;
        const float xs2[2] = { 39, 199 }, xs3[3] = { 9, 119, 229 };
        const float* xs = triple ? xs3 : xs2;
        const int n = triple ? 3 : 2;
        const float hp = 56 * s, gap = 10 * s, tabH = 28 * s, ov = 6 * s, w = 96 * hp / 39, rowH = hp + tabH - ov;
        const float xl = right - (n * w + (n - 1) * gap);
        const float rows[2] = { bottom - hp - gap - rowH, bottom - hp };
        for (int r = 0; r < 2; r++)
            for (int c = 0; c < n; c++)
            {
                const float x = xl + c * (w + gap), dy = 75.0f * r, y = rows[r];
                if (xy)
                {
                    static const float sx3[3] = { 1, 111, 221 }, sx2[2] = { 31, 191 };
                    const float sx = triple ? sx3[c] : sx2[c];
                    const float src[4] = { sx, 41 + dy, sx + 98, 100 + dy };
                    d.Panel(src, x, y - tabH + ov, w, rowH, Shape { 0, 0, 12 * s }, nullptr);
                }
                else d.Target(xs[c], dy, x, y, w, hp);
                d.Btn(x, y - tabH + ov, w, rowH, xs[c] + 41, 80 + dy);
            }
        const float bkx = xl - gap - back;
        d.LabelBtn(LAB_BACK, bkx, bottom - back, back, back, square, nullptr, 1.55f * s, nullptr);
        d.Btn(bkx, bottom - back, back, back, 291, 220);
        break;
    }
    default:
        break;
    }
    // only while the game really shows the menu, not blurred and dimmed while it waits on the other side
    if (menu == COMMANDS) { const float f[8] = { 95.5f, 126.5f, 114.5f, 114.5f, 192.5f, 105.5f, 221.5f, 103.5f }; d.OnlyWhenFour(first, 4, f); }
    else if (menu == MOVES && !xy) { const float f[8] = { 76.5f, 98.5f, 263.5f, 99.5f, 4.5f, 153.5f, 59.5f, 150.5f }; d.OnlyWhenFour(first, 5, f); }
    pieces = std::move(d.pieces);
    buttons = std::move(d.buttons);
}

// ---- CharizardMT's Ultra Sun and Moon (usumfix's lay_*, battle.rs's scene_*)

inline void SceneBack(Look::Drawing& d, float x, float y, float sz, float u, bool saved = false)
{
    const size_t start = d.pieces.size();
    const Pan p { x, y, sz, sz, 9 * u, true };
    d.PanShadow(p);
    d.PanDraw(p, Body::Face(BACK_CROP), true, nullptr);
    d.Disc(31.75f, 217.25f, 6.8f, x + sz - 4 * u, y + 4 * u, 12 * u);
    d.Btn(x, y, sz, sz, 13.5f, 224.5f);
    if (saved) for (size_t i = start; i < d.pieces.size(); i++) d.pieces[i].saved = true;
}

inline void SceneInfoColumn(Look::Drawing& d, const UsScene::Scene& sc, float x, float bottom, float u)
{
    std::vector<int> slots;
    for (int i = 0; i < 4; i++) if (sc.iconHave[i]) slots.push_back(i);
    const int n = (int)slots.size();
    if (!n) return;
    const float cell = 58 * u, gap = 4 * u, pad = 5 * u, w = 66 * u;
    const int vis = std::min(n, 3);
    const float vh = vis * cell + (vis - 1) * gap + 2 * pad + (n > vis ? 18 * u : 0);
    const Pan col { x, bottom - vh, w, vh, 10 * u, true };
    d.PanShadow(col);
    d.PanDraw(col, Body::Solid(0.07f, 0.11f, 0.21f, 0.94f), true, nullptr);
    const float top = col.y + pad, bot = col.y + vh - pad;
    static const float FOE[2][3] = { { 0.86f, 0.27f, 0.38f }, { 0.45f, 0.10f, 0.20f } };
    static const float OUR[2][3] = { { 0.22f, 0.52f, 0.96f }, { 0.10f, 0.22f, 0.55f } };
    for (int k = 0; k < n; k++)
    {
        const int slot = slots[k];
        const float cy = top + k * (cell + gap);
        if (cy + cell > bot + 0.5f) continue;
        const Pan c { x + pad, cy, w - 2 * pad, cell, 7 * u, true };
        const float (*az)[3] = slot < 2 ? FOE : OUR;
        float st[7][3];
        for (int i = 0; i < 7; i++) { const float t = i / 6.0f; for (int j = 0; j < 3; j++) st[i][j] = az[0][j] + (az[1][j] - az[0][j]) * t; }
        d.PanDraw(c, Body::Stops(st, 0.12f, 0), false, nullptr);
        const float bx = UsScene::INFO_AT[slot][0], by = UsScene::INFO_AT[slot][1], ks = 1.45f * u;
        const float ix0 = (float)((int)bx - 2), iy0 = (float)((int)by - 2);
        const float icx = sc.iconC[slot][0], icy = sc.iconC[slot][1];
        const float dx0 = x + w * 0.5f - (icx - ix0) * ks, dy0 = cy + cell * 0.5f - (icy - iy0) * ks;
        const float topCut = std::max(c.y - dy0, 0.0f) / ks, botCut = std::max((dy0 + 40 * ks) - (c.y + cell), 0.0f) / ks;
        const float src[4] = { ix0, iy0 + topCut, ix0 + 46, iy0 + 40 - botCut };
        d.IconUs(src, dx0, dy0 + topCut * ks, 46 * ks, (40 - topCut - botCut) * ks);
        if (sc.info[slot]) d.Disc(bx, by, 8.5f, c.x + 9 * u, cy + 9 * u, 8 * u);
        d.Btn(c.x, c.y, c.w, c.h, icx, icy);
    }
    if (n > vis) d.PanDraw(Pan { col.x + col.w - 5 * u, top, 3 * u, 26 * u, 2 * u, true }, Body::Solid(0.95f, 0.98f, 1.0f, 0.55f), false, nullptr);
}

inline void SceneCommands(Tracker& t, const UsScene::Scene& sc, float u, float lx, float ly, float lw, float lh, Look::Drawing& d)
{
    const float r = lx + lw - 20 * u, b = ly + lh - 16 * u;
    const float w = 412 * u, fh = 84 * u, rh = 60 * u, g = 8 * u;
    const Pan fight { r - w, b - rh - g - fh, w, fh, 12 * u, false };
    enum K { KBAG, KRUN, KBACK, KMON };
    std::vector<K> kinds;
    if (sc.bag) kinds.push_back(KBAG);
    kinds.push_back(sc.run || !sc.back ? KRUN : KBACK);
    kinds.push_back(KMON);
    const int nr = (int)kinds.size();
    const float rw = (w - (nr - 1) * g) / nr;
    std::vector<Pan> cells;
    for (int i = 0; i < nr; i++) cells.push_back(Pan { fight.x + i * (rw + g), b - rh, rw, rh, 9 * u, false });
    const Pan ball { fight.x - 10 * u - 60 * u, b - 60 * u, 60 * u, 60 * u, 9 * u, true };
    const Pan wthr { lx + 20 * u, ly + 20 * u, 83 * u, 48 * u, 10 * u, true };
    d.PanShadow(fight);
    for (const Pan& c : cells) d.PanShadow(c);
    if (sc.ball) d.PanShadow(ball);
    if (sc.weather) d.PanShadow(wthr);
    // (the choice last read, kept for a second and a half, so the glow does not blink with the game's own pulse)
    int cmdSel = -1;
    if (sc.cmdSel >= 0) { t.lastSel = sc.cmdSel; t.lastSelAt = t.now; cmdSel = sc.cmdSel; }
    else if (t.now - t.lastSelAt < 90) cmdSel = t.lastSel;
    size_t start = d.pieces.size();
    d.PanDraw(fight, Body::MakeFit(F_FIGHT), true, nullptr);
    if (cmdSel == 0) d.PulseFirst(start);
    d.LabelUs(M_FIGHT, fight.x + fight.w * 0.5f, fight.y + fight.h * 0.5f, 1.75f * u, true, 3, 1.5f, ALWAYS);
    d.Btn(fight.x, fight.y, fight.w, fight.h, 282, 150);
    for (int i = 0; i < nr; i++)
    {
        const Pan& p = cells[i];
        const float cx = p.x + p.w * 0.5f, cy = p.y + p.h * 0.5f;
        start = d.pieces.size();
        const int sel = kinds[i] == KBAG ? 3 : kinds[i] == KRUN ? 1 : kinds[i] == KMON ? 2 : -2;
        switch (kinds[i])
        {
        case KBAG:
            d.PanDraw(p, Body::MakeFit(F_BAG), true, nullptr);
            d.LabelUs(t.sm ? M_BAG_SM : M_BAG, cx, cy, 1.45f * u, true, 3, 1.5f, ALWAYS);
            d.Btn(p.x, p.y, p.w, p.h, 30, 150);
            break;
        case KRUN:
            d.PanDraw(p, Body::MakeFit(nr == 2 ? F_RUN_WIDE : F_RUN), true, nullptr);
            d.LabelUs(M_RUN, cx, cy, 1.45f * u, true, 3, 1.5f, ALWAYS);
            d.Btn(p.x, p.y, p.w, p.h, 160, 226);
            break;
        case KBACK:
        {
            d.PanDraw(p, Body::Column(G_BACK, 0.10f, 0), true, nullptr);
            const float a = p.h * 0.8f;
            const Pan ar { cx - a * 0.5f, cy - a * 0.5f, a, a, 5 * u, true };
            d.PanDraw(ar, Body::Face(BACK_CROP), false, nullptr);
            d.Disc(31.75f, 217.25f, 6.8f, ar.x + ar.w + 3 * u, ar.y + 3 * u, 11 * u);
            d.Btn(p.x, p.y, p.w, p.h, 13.5f, 224.5f);
            break;
        }
        case KMON:
            if (sc.bag)
            {
                d.PanDraw(p, Body::MakeFit(F_MON_W), true, nullptr);
                d.LabelUs(M_MON_W, cx, cy, 1.45f * u, true, 3, 1.5f, ALWAYS);
                d.Btn(p.x, p.y, p.w, p.h, 30, 75);
            }
            else
            {
                d.PanDraw(p, Body::MakeFit(F_MON_T), true, nullptr);
                d.LabelUs(M_MON_T, cx, cy, 1.45f * u, true, 3, 1.5f, ALWAYS);
                d.Btn(p.x, p.y, p.w, p.h, 30, 150);
            }
            break;
        }
        if (cmdSel == sel) d.PulseFirst(start);
    }
    if (sc.ball)
    {
        d.PanDraw(ball, Body::Face(BALL_CROP), true, nullptr);
        d.Disc(31.75f, 22.5f, 6.8f, ball.x + ball.w - 4 * u, ball.y + 4 * u, 12 * u);
        d.Btn(ball.x, ball.y, ball.w, ball.h, 13.5f, 13.5f);
    }
    if (sc.weather)
    {
        d.PanDraw(wthr, Body::Face(WEATHER_CROP), true, nullptr);
        d.Btn(wthr.x, wthr.y, wthr.w, wthr.h, 160, 16);
    }
    SceneInfoColumn(d, sc, r - 66 * u, fight.y - 12 * u, u);
}

inline void SceneMoves(const UsScene::Scene& sc, float u, float lx, float ly, float lw, float lh, Look::Drawing& d)
{
    const float k = 1.25f * u, gap = 3 * k, bottom = ly + lh - 14 * u, wbar = 176 * k, hbar = 50 * k;
    int n = 0;
    for (bool b : sc.bars) n += b;
    n = std::max(n, 1);
    const float topY = bottom - n * hbar - (n - 1) * gap, stackLeft = lx + lw - wbar;
    float y = topY, leftEdge = stackLeft;
    const bool zb = sc.state == UsScene::ZMOVE;
    for (int b = 0; b < 4; b++)
    {
        if (!sc.bars[b]) continue;
        const float t = 22.0f + 50.0f * b;
        if (zb && b == 3)
        {
            const float wz = (320 - 53) * k;
            d.ZbarUs(lx + lw - wz, y + (173 - 172) * k, k);
            leftEdge = lx + lw - wz;
            y += hbar + gap;
            continue;
        }
        const size_t start = d.pieces.size();
        d.BarUs(t, stackLeft, y, k, Probe {});
        d.LitSince(start, sc.sel == b && !zb);
        if (zb) d.AlphaSince(start, 0.55f);
        else d.Btn(stackLeft, y, wbar, hbar, 240, t + 25);
        y += hbar + gap;
    }
    if (sc.big && sc.state == UsScene::MOVES)
    {
        const float cw = 108 * u;
        const Pan c { stackLeft - 12 * u - cw, topY, cw, bottom - topY, 12 * u, false };
        d.PanShadow(c);
        const size_t start = d.pieces.size();
        const float cx = c.x + cw * 0.5f;
        if (UsScene::Sm() && sc.bigKind != 2)
        {
            // Sun and Moon: their Z-Power button is a big pale gold hexagon, so Ultra Sun and Moon's column (sampled from
            // their button) came out cream: the column is Ultra Sun and Moon's gold, and Sun and Moon's own emblem and
            // Z-POWER a rounded badge in it, cut from their button
            static const float GOLD[7][3] = { { 0.91f, 0.85f, 0.27f }, { 0.93f, 0.85f, 0.27f }, { 0.90f, 0.81f, 0.23f }, { 0.89f, 0.79f, 0.20f },
                                              { 0.76f, 0.61f, 0.13f }, { 0.59f, 0.39f, 0.01f }, { 0.75f, 0.56f, 0.00f } };
            d.PanDraw(c, Body::Stops(GOLD, 0.12f, 0.08f), true, nullptr);
            const float a = cw - 10 * u, ah = a * (110.0f / 96.0f);
            const float face[4] = { 8, 46, 104, 156 };
            d.PanDraw(Pan { c.x + 5 * u, c.y + c.h * 0.42f - ah * 0.5f, a, ah, 10 * u, true }, Body::Face(face), false, nullptr);
        }
        else if (sc.bigKind == 1)
        {
            d.PanDraw(c, Body::Column(G_ZCOL, 0.12f, 0.08f), true, nullptr);
            d.LabelUs(M_ZEMB, cx, c.y + c.h * 0.36f, (cw - 14 * u) / M_ZEMB.w, false, 0, 0, ALWAYS);
            d.LabelUs(M_ZPOW, cx, c.y + c.h * 0.76f, (cw - 22 * u) / M_ZPOW.w, true, 3, 1.5f, ALWAYS);
        }
        else if (sc.bigKind == 2)
        {
            static const float RAINBOW[7][3] = { { 1.00f, 0.52f, 0.60f }, { 1.00f, 0.71f, 0.45f }, { 1.00f, 0.90f, 0.47f }, { 0.64f, 0.93f, 0.52f }, { 0.44f, 0.86f, 0.95f }, { 0.50f, 0.63f, 1.00f }, { 0.75f, 0.52f, 1.00f } };
            d.PanDraw(c, Body::Stops(RAINBOW, 0.18f, 0), true, nullptr);
            d.LabelUs(M_MSYM, cx, c.y + c.h * 0.33f, (cw * 0.62f) / M_MSYM.w, false, 0, 0, ALWAYS);
            const float kl = (cw - 26 * u) / M_MEGA2.w, h1 = M_MEGA1.h * kl, h2 = M_MEGA2.h * kl, gm = 3 * kl + 3 * u;
            const float top1 = c.y + c.h * 0.78f - (h1 + gm + h2) * 0.5f;
            d.LabelUs(M_MEGA1, cx, top1 + h1 * 0.5f, kl, true, 3, 1.5f, ALWAYS);
            d.LabelUs(M_MEGA2, cx, top1 + h1 + gm + h2 * 0.5f, kl, true, 3, 1.5f, ALWAYS);
        }
        else
        {
            d.PanDraw(c, Body::Column(G_ZCOL, 0.12f, 0.08f), true, nullptr);
            const float a = cw - 8 * u;
            const float face[4] = { 14, 70, 104, 160 };
            d.PanDraw(Pan { c.x + 4 * u, c.y + (c.h - a) * 0.5f, a, a, 6 * u, true }, Body::Face(face), false, nullptr);
        }
        d.GlowFirst(start, sc.bigOn, sc.sel == 4);
        d.Btn(c.x, c.y, c.w, c.h, 50, 110);
        leftEdge = c.x;
    }
    const float sz = 60 * u;
    SceneBack(d, leftEdge - 12 * u - sz, bottom - sz, sz, u);
}

inline void SceneTargets(const UsScene::Scene& sc, float u, float lx, float ly, float lw, float lh, Look::Drawing& d)
{
    const float k = 1.1f * u, gx = 10 * u, gy = 8 * u, right = lx + lw - 20 * u, bottom = ly + lh - 16 * u;
    const float wh = 142 * k, hh = 72 * k, gl = right - 2 * wh - gx, gt = bottom - 2 * hh - gy;
    for (int i = 0; i < 4; i++)
    {
        float x0, y0;
        UsScene::HexAt(i, x0, y0);
        const float x = gl + (i & 1) * (wh + gx), y = gt + (i >> 1) * (hh + gy);
        const size_t start = d.pieces.size();
        d.HexUs(x0, y0, x, y, k);
        d.LitSince(start, sc.sel == i);
        d.Btn(x, y, wh, hh, x0 + 71, y0 + 36);
        if (sc.sel == i) d.HexTipUs(x0, y0, (i & 1) ? -153.0f : 153.0f, x, y, k);
    }
    const float sz = 60 * u;
    SceneBack(d, gl - 14 * u - sz, bottom - sz, sz, u);
}

inline void SceneYesNo(float u, float lx, float ly, float lw, float lh, Look::Drawing& d)
{
    const float k = u, gap = 8 * u, right = lx + lw - 22 * u, bottom = ly + lh - 142 * u;
    const float yes[4] = { 8, 73, 306, 104 }, no[4] = { 10, 139, 304, 169 };
    const float wy = (yes[2] - yes[0]) * k, hy = (yes[3] - yes[1]) * k, wn = (no[2] - no[0]) * k, hn = (no[3] - no[1]) * k;
    d.FlatUs(no, right - wn, bottom - hn, k);
    d.Btn(right - wn, bottom - hn, wn, hn, (no[0] + no[2]) * 0.5f, (no[1] + no[3]) * 0.5f);
    d.FlatUs(yes, right - wy, bottom - hn - gap - hy, k);
    d.Btn(right - wy, bottom - hn - gap - hy, wy, hy, (yes[0] + yes[2]) * 0.5f, (yes[1] + yes[3]) * 0.5f);
}

inline void SceneMoveInfo(const UsScene::Scene& sc, float u, float lx, float ly, float lw, float lh, Look::Drawing& d)
{
    const float k = 1.25f * u, g = 2.2f, raise = sc.zinfo ? 20.0f : 0.0f;
    static const float TOP[9] = { 42.17f, 37.37f, 38.45f, 42.12f, 46.37f, 49.31f, 50.13f, 50.13f, 50.12f };
    static const float BOT[9] = { 191.03f, 191.09f, 191.24f, 191.71f, 194.75f, 199.04f, 202.62f, 203.60f, 198.81f };
    float tops[9];
    for (int i = 0; i < 9; i++) tops[i] = TOP[i] - raise;
    const float ymin = 37.2f - raise, ymax = 203.75f;
    const float x0 = lx + lw - 320 * k, y0 = ly + lh - 14 * u - (ymax + g - ymin) * k;
    d.WavyUs(tops, BOT, ymin, ymax, x0, y0, k, g);
    const float sz = 60 * u;
    SceneBack(d, x0 - (6 + g) * k - 14 * u - sz, ly + lh - 14 * u - sz, sz, u, true);
}

// Ultra Sun and Moon: the buttons for the screen read back (empty: nothing shown)
inline void LayoutUs(Tracker& t, const float top[4], float size, std::vector<Piece>& pieces, std::vector<Button>& buttons)
{
    const float u = top[3] / 720.0f * std::clamp(size, 50.0f, 200.0f) / 100.0f;
    Look::Drawing d(u, t.now);
    const UsScene::Scene& sc = t.scene;
    switch (sc.state)
    {
    case UsScene::COMMANDS: SceneCommands(t, sc, u, top[0], top[1], top[2], top[3], d); break;
    case UsScene::MOVES: case UsScene::ZMOVE: SceneMoves(sc, u, top[0], top[1], top[2], top[3], d); break;
    case UsScene::TARGETS: SceneTargets(sc, u, top[0], top[1], top[2], top[3], d); break;
    case UsScene::YESNO: SceneYesNo(u, top[0], top[1], top[2], top[3], d); break;
    case UsScene::MOVEINFO: SceneMoveInfo(sc, u, top[0], top[1], top[2], top[3], d); break;
    default: break;
    }
    pieces = std::move(d.pieces);
    buttons = std::move(d.buttons);
}

inline void Layout(Tracker& t, const float top[4], float size, std::vector<Piece>& pieces, std::vector<Button>& buttons)
{
    if (t.game == G_USUM) LayoutUs(t, top, size, pieces, buttons);
    else LayoutAt(t, t.menu, top, size, pieces, buttons);
}

// where a tap at (x, y) of the window touches the bottom screen through a button (false: on none)
inline bool Touched(const std::vector<Button>& buttons, float x, float y, float& bx, float& by)
{
    for (const Button& b : buttons)
        if (x >= b.area[0] && y >= b.area[1] && x < b.area[0] + b.area[2] && y < b.area[1] + b.area[3]) { bx = b.at[0]; by = b.at[1]; return true; }
    return false;
}

} // namespace Battle
