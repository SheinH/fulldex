// tools/native/ntr_view.h -- FullDex's single-screen layouts in the native games on libntr (Platinum, HeartGold,
// SoulSilver), copied into libntr's simulator by tools/native/ntr_scenes.py (libraries/sim/src/fdx/).
//
// The layouts are FullDex's own code, not a copy: frontend/scene_gen5.h (which layout a frame shows, from the game
// functions that ran: main.cpp's pickSceneBw2, Platinum's among them), frontend/scene_gen4battle.h (a battle's
// commands and moves: main.cpp's gen4BattleInput), scene_settle.h (a layout held while it fades, a new one asked for
// a few frames) and the battle strip's keys (main.cpp: the arrows move the outline, A touches the chosen button), as
// eidos's host/fdx_view.cpp does for Black and White. What melonDS tells the emulator is told by the game instead:
// which watched functions ran (the fixes put FD_Watch at their top: plat_fixes.py), and the two screens as the
// simulator drew them. The simulator draws the Scene (ntr_render.h).
#pragma once
#ifndef FULLDEX_NO_MELONDS
#define FULLDEX_NO_MELONDS
#endif
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "scene_settle.h"
#include "scene_gen5.h"
#include "scene_gen4battle.h"
#include "scene_gen4.h"
#include "sm_buttons.h"

// The game's side: FD_Watch(name, &slot) at the top of each watched function (slot: the game's own cache of the
// function's number here, -1 at first). The names are those the layouts look up (NtrView::Init).
extern "C" void FD_Watch(const char* name, int* slot);
// The game's code (CPUE, IPKE, IPGE): written by the fixes, weak (a game built without them has no layouts).
// (A weak definition here, not a weak reference: Apple's linker refuses a weak reference nothing defines, and the
// game's own, written by the fixes, takes its place wherever it is there.)
extern "C" __attribute__((weak)) const char* FD_GameCode(void) { return nullptr; }
// HeartGold and SoulSilver: each application's overlay, "Name=section;..." (hgss_fixes.py), weak.
extern "C" __attribute__((weak)) const char* FD_AppSections(void) { return nullptr; }

namespace NtrWatch
{
constexpr int kMax = 512;
inline std::vector<std::string>& Names() { static std::vector<std::string> n; return n; }
inline std::atomic<unsigned>* Hits() { static std::atomic<unsigned> h[kMax]; return h; }
inline std::atomic<bool>& Ready() { static std::atomic<bool> r { false }; return r; }
}

struct NtrView
{
    FuncWatch funcWatch;
    PtFuncs pt;
    Gen5Funcs bw2;
    Bw1Layouts bw1;
    int battleButtons = Bw1Layouts::BUTTONS_STRIP;
    bool manualFlip = false, wantBottom = false, cgearHidden = false, touchLargeNow = false;
    uint32_t frame = 0, battleStripUntil = 0;
    std::string gameCode;
    bool ptDexBtns = false;
    int contestDressFunc = -1, musicalDressFunc = -1;
    bool topFaded = false;
    int battleSel = 0, battleUnknown = 0;
    bool battleFightOnly = false, battleMega = false;
    std::unique_ptr<Gen4BattleInput> battleInput;
    std::unique_ptr<Gen5ScenePicker> picker;
    Scene scene;
    std::string lastLogged;
    bool on = false, hgss = false;
    // A screen played only on the touch screen is up (main.cpp's touchOnlyNow: the stick's touch cursor comes on), and
    // of those one shown with the touch screen large (touchLargeNow)
    bool touchOnlyNow = false;
    std::vector<int> touchOnlyFuncs, touchLargeFuncs;
    unsigned seen[NtrWatch::kMax] = {};
    // HeartGold and SoulSilver (scene_gen4.h, as main.cpp's pickScene and its work between frames)
    Gen4ScenePicker g4;
    std::vector<std::string> bottomApps; // (main.cpp's AutoFocus)
    int focusPending = 0;
    bool focusWant = false;
    uint8_t topDrop = 0; // the layers left out of the top screen (main.cpp's rc_hide_layers: the X menu's strip)
    std::vector<int> saveWrite;
    std::vector<std::string> appSections;
    std::vector<int> sectionWatchIds;
    bool HgssInit(const char* code)
    {
        hgss = true;
        static const char* const focus[] = { "Task_StartMenu", "Task_StartMenu_WaitApp", "BattleInput_CheckTouch",
            "TouchscreenListMenu_HandleInput", "sub_0203D264", "sub_0203D288", "sub_0203D2CC", "sub_0203D2EC", "sub_0203D304",
            "TouchSaveApp_HandleSaveConfirmation", "ov27_0225C434", "ov31_0225D7A0", "TouchscreenHitbox_FindRectAtTouchHeld",
            "TouchscreenHitbox_FindRectAtTouchNew", "TouchscreenHitbox_FindHitboxAtTouchNew", "TouchscreenHitbox_FindHitboxAtTouchHeld",
            "TouchscreenHitbox_TouchHeldIsIn", "TouchscreenHitbox_TouchNewIsIn", "FieldMap_Main", "EvolutionScene_Task",
            "HandleWriteSaveAsync_NormalData", "HandleWriteSaveAsync_PCBoxes", "Task_LeavesEffect",
            "FieldInput_Update", "Battle_BattleMain", "RunTextPrinter" };
        static const char* const sections[] = { "OVY_12", "OVY_108", "OVY_120", "OVY_29", "OVY_68", "OVY_40", "OVY_8",
            "OVY_6", "OVY_7", "field", "touch_save_app" };
        std::vector<std::string> names(std::begin(focus), std::end(focus));
        for (const char* sname : sections) names.push_back(std::string("sec:") + sname);
        const char* sectionsTable = FD_AppSections();
        const std::string table = sectionsTable ? sectionsTable : "";
        for (size_t at = 0; at < table.size();)
        {
            size_t end = table.find(';', at);
            if (end == std::string::npos) end = table.size();
            const std::string item = table.substr(at, end - at);
            const size_t eq = item.find('=');
            if (eq != std::string::npos)
            {
                const std::string n = item.substr(0, eq), sec = item.substr(eq + 1);
                names.push_back("app:" + n);
                names.push_back("appmain:" + n);
                g4.apps.push_back({ n, sec == "main" ? std::string() : sec });
                if (sec != "main" && std::find(appSections.begin(), appSections.end(), sec) == appSections.end())
                {
                    appSections.push_back(sec);
                    names.push_back("sec:" + sec);
                }
            }
            at = end + 1;
        }
        if ((int)names.size() > NtrWatch::kMax) names.resize(NtrWatch::kMax);
        NtrWatch::Names() = names;
        NtrWatch::Ready() = true;
        funcWatch.LoadNames(names);
        sectionWatchIds.clear();
        for (const std::string& sec : appSections)
        {
            g4.sectionStreak.push_back({ sec, 0u });
            sectionWatchIds.push_back(funcWatch.Find("sec:" + sec));
        }
        g4.watch = &funcWatch;
        g4.FindProbes();
        for (const char* n : { "HandleWriteSaveAsync_NormalData", "HandleWriteSaveAsync_PCBoxes" }) saveWrite.push_back(funcWatch.Find(n));
        for (const char* n : { "Bag", "PartyMenu", "NamingScreen", "Pokegear", "GearConfigure", "GearMap", "GearPhone", "GearRadio",
                 "TownMap", "PCBox", "EasyChat", "VoltorbFlip", "Pokedex", "ScratchOffCards", "AlphPuzzle", "TrainerCard",
                 "TrainerCardSignature", "BugContestSwapMon", "WirelessTradeSelectMon", "OptionsMenu", "MainMenu", "CheckSave",
                 "DeleteSave", "ApricornBox", "PalPad", "BerryPots" })
            bottomApps.push_back(n);
        battleInput.reset(new Gen4BattleInput { funcWatch, pt, frame, g4.battleStripUntil, gameCode, battleSel,
            battleFightOnly, battleMega, battleUnknown });
        g4.gen4BattleInput = [this](float w, const ScreenImage* sc) { return (*battleInput)(w, sc); };
        on = true;
        fprintf(stderr, "[fdx-scenes] %s: %zu watched functions, %zu applications, layouts on\n", code, names.size(), g4.apps.size());
        return true;
    }

    // HeartGold and SoulSilver's Running Shoes button (main.cpp's shoesPix): the game has it on the touch screen beside
    // its X menu (x 182-255, y 89-130) but greys it out while the menu is open, and the single-screen view shows the
    // touch screen only then. Its picture is kept from the last frame the overworld showed it and drawn as a bar under
    // the menu's panel with its key and state under that (screen kShoes: ShoesPicture), where Y or a touch toggles it:
    // the menu closed (B), the button touched, the menu opened again (X), one step after another (ShoesKeys).
    static constexpr int kShoes = 7;
    static constexpr int SHOES_X = 182, SHOES_Y = 89, SHOES_W = 74, SHOES_H = 42;
    std::vector<uint32_t> shoesPix = std::vector<uint32_t>(SHOES_W * SHOES_H, 0);
    std::vector<uint32_t> shoesPic = std::vector<uint32_t>(256 * 192, 0); /* the bar (rows 0-37) and its label (rows 40-50) */
    std::vector<uint32_t> shoesRaw, shoesSrc;
    std::vector<int> shoesOpen, shoesCleared;
    bool shoesOn = false, shoesPixNew = false;
    int shoesAdded = 0; /* pieces ShoesLayout added to the scene (taken off again before the next frame's) */
    unsigned shoesPicSerial = 0; /* bumped when shoesPic changes */
    std::string shoesKey = "Y", shoesLabelMade;
    int shoesBarW = 0;
    int shoesStep = 0;
    uint32_t shoesStepAt = 0, prevShoesY = 0;
    float shoesRect[4] = {}; // where the bar is, in the view's units (x, y, w, h); w 0: not shown
    void ShoesCapture(const uint32_t* tb)
    {
        if (!tb) return;
        auto nearC = [&](int x, int y, uint32_t c) {
            const uint32_t p = tb[y * 256 + x];
            return std::abs((int)((p >> 16) & 255) - (int)(c >> 16)) < 14 && std::abs((int)((p >> 8) & 255) - (int)((c >> 8) & 255)) < 14 &&
                std::abs((int)(p & 255) - (int)(c & 255)) < 14;
        };
        static const bool dbg = getenv("FULLDEX_SHOES_DEBUG") != nullptr;
        if (dbg && g4.frame % 100 == 0)
            fprintf(stderr, "[shoes] frame %u: field %d menu %d px %06x %06x %06x\n", g4.frame, (int)g4.fieldActive(),
                (int)g4.probeActive(g4.probeStartMenu), tb[100 * 256 + 186] & 0xFFFFFF, tb[120 * 256 + 186] & 0xFFFFFF, tb[93 * 256 + 230] & 0xFFFFFF);
        if (!g4.fieldActive() || g4.probeActive(g4.probeStartMenu) || !nearC(186, 100, 0xBA6910) || !nearC(186, 120, 0xBA6910) ||
            !nearC(230, 93, 0xEBAA59))
            return;
        if (g4.shoesSeen && shoesRaw.size() == SHOES_W * SHOES_H)
        {
            bool same = true;
            for (int y = 0; y < SHOES_H && same; y++)
            {
                const uint32_t* row = tb + (SHOES_Y + y) * 256 + SHOES_X;
                const uint32_t* prev = shoesRaw.data() + y * SHOES_W;
                for (int x = 0; x < SHOES_W; x++)
                    if ((row[x] & 0xFFFFFFu) != prev[x]) { same = false; break; }
            }
            if (same) return;
        }
        shoesRaw.resize(SHOES_W * SHOES_H);
        std::vector<uint32_t>& sp = shoesPix;
        for (int y = 0; y < SHOES_H; y++)
        {
            const uint32_t* row = tb + (SHOES_Y + y) * 256 + SHOES_X;
            uint32_t* rawRow = shoesRaw.data() + y * SHOES_W;
            uint32_t* spRow = sp.data() + y * SHOES_W;
            for (int x = 0; x < SHOES_W; x++)
            {
                const uint32_t rgb = row[x] & 0xFFFFFFu;
                rawRow[x] = rgb;
                spRow[x] = rgb | 0xFF000000u;
            }
        }
        // (the right side, cut flat at the screen's edge: the left side's outline, rim and corners mirrored over it)
        for (int y = 0; y < SHOES_H; y++)
            for (int k = 0; k < 3; k++) sp[y * SHOES_W + SHOES_W - 1 - k] = sp[y * SHOES_W + 2 + k];
        { // (the shoes moved to the middle of the part shown: the face's colour over where they were, drawn again moved over)
            shoesSrc.assign(sp.begin(), sp.end());
            const std::vector<uint32_t>& src = shoesSrc;
            int x0 = SHOES_W, x1 = -1;
            for (int y = 2; y < SHOES_H - 2; y++)
                for (int x = 8; x < SHOES_W - 5; x++)
                    if (src[y * SHOES_W + x] != src[y * SHOES_W + 8]) { x0 = std::min(x0, x); x1 = std::max(x1, x); }
            const int dx = x1 >= x0 ? (int)std::lround(37.5 - (x0 + x1) / 2.0) : 0;
            if (dx)
                for (int y = 2; y < SHOES_H - 2; y++)
                {
                    const uint32_t face = src[y * SHOES_W + 8];
                    for (int x = x0; x <= x1; x++) sp[y * SHOES_W + x] = face;
                    for (int x = x0; x <= x1; x++)
                        if (src[y * SHOES_W + x] != face && x + dx >= 5 && x + dx <= 70) sp[y * SHOES_W + x + dx] = src[y * SHOES_W + x];
                }
        }
        { // (the touch screen's grey outside the button's dark outline left out)
            const uint32_t outline = sp[(SHOES_H / 2) * SHOES_W + 2];
            shoesOpen.clear();
            shoesCleared.clear();
            auto reach = [&](int x, int y) {
                uint32_t& p = sp[y * SHOES_W + x];
                if (p != outline && (p >> 24)) { p &= 0x00FFFFFFu; shoesOpen.push_back(y * SHOES_W + x); shoesCleared.push_back(y * SHOES_W + x); }
            };
            for (int x = 0; x < SHOES_W; x++) { reach(x, 0); reach(x, SHOES_H - 1); }
            for (int y = 0; y < SHOES_H; y++) { reach(0, y); reach(SHOES_W - 1, y); }
            while (!shoesOpen.empty() && shoesCleared.size() <= 300)
            {
                const int i = shoesOpen.back();
                shoesOpen.pop_back();
                const int x = i % SHOES_W, y = i / SHOES_W;
                if (x > 0) reach(x - 1, y);
                if (x + 1 < SHOES_W) reach(x + 1, y);
                if (y > 0) reach(x, y - 1);
                if (y + 1 < SHOES_H) reach(x, y + 1);
            }
            if (shoesCleared.size() > 300)
                for (int i : shoesCleared) sp[i] |= 0xFF000000u;
        }
        if (!g4.shoesSeen) fprintf(stderr, "[fdx-scenes] frame %u: the Running Shoes button seen\n", g4.frame);
        g4.shoesSeen = true;
        shoesPixNew = true;
        shoesOn = nearC(200, 120, 0xBA6910); // (off: the shoes grey on the orange)
    }
    // A 5x7 font for the label (its key and RUN ON / OFF, as main.cpp writes it).
    static const uint8_t* ShoesGlyph(char c)
    {
        static const uint8_t az[26][7] = { { 14, 17, 17, 31, 17, 17, 17 }, { 30, 17, 17, 30, 17, 17, 30 }, { 14, 17, 16, 16, 16, 17, 14 },
            { 30, 17, 17, 17, 17, 17, 30 }, { 31, 16, 16, 30, 16, 16, 31 }, { 31, 16, 16, 30, 16, 16, 16 }, { 14, 17, 16, 23, 17, 17, 15 },
            { 17, 17, 17, 31, 17, 17, 17 }, { 14, 4, 4, 4, 4, 4, 14 }, { 7, 2, 2, 2, 2, 18, 12 }, { 17, 18, 20, 24, 20, 18, 17 },
            { 16, 16, 16, 16, 16, 16, 31 }, { 17, 27, 21, 21, 17, 17, 17 }, { 17, 17, 25, 21, 19, 17, 17 }, { 14, 17, 17, 17, 17, 17, 14 },
            { 30, 17, 17, 30, 16, 16, 16 }, { 14, 17, 17, 17, 21, 18, 13 }, { 30, 17, 17, 30, 20, 18, 17 }, { 15, 16, 16, 14, 1, 1, 30 },
            { 31, 4, 4, 4, 4, 4, 4 }, { 17, 17, 17, 17, 17, 17, 14 }, { 17, 17, 17, 17, 17, 10, 4 }, { 17, 17, 17, 21, 21, 21, 10 },
            { 17, 17, 10, 4, 10, 17, 17 }, { 17, 17, 10, 4, 4, 4, 4 }, { 31, 1, 2, 4, 8, 16, 31 } };
        static const uint8_t dg[10][7] = { { 14, 17, 19, 21, 25, 17, 14 }, { 4, 12, 4, 4, 4, 4, 14 }, { 14, 17, 1, 2, 4, 8, 31 },
            { 31, 2, 4, 2, 1, 17, 14 }, { 2, 6, 10, 18, 31, 2, 2 }, { 31, 16, 30, 1, 1, 17, 14 }, { 6, 8, 16, 30, 17, 17, 14 },
            { 31, 1, 2, 4, 8, 8, 8 }, { 14, 17, 17, 14, 17, 17, 14 }, { 14, 17, 17, 15, 1, 2, 12 } };
        static const uint8_t colon[7] = { 0, 12, 12, 0, 12, 12, 0 }, dash[7] = { 0, 0, 0, 31, 0, 0, 0 }, none[7] = {};
        if (c >= 'a' && c <= 'z') c = (char)(c - 32);
        if (c >= 'A' && c <= 'Z') return az[c - 'A'];
        if (c >= '0' && c <= '9') return dg[c - '0'];
        return c == ':' ? colon : c == '-' ? dash : none;
    }
    // The bar as wide as the panel (bw source pixels) and its label, into shoesPic (main.cpp's drawing of it).
    void ShoesPicture(int bw)
    {
        const std::string label = shoesKey + ": RUN " + (shoesOn ? "ON" : "OFF");
        const int bh = SHOES_H - 4;
        bw = std::clamp(bw, 16, 256);
        std::fill(shoesPic.begin(), shoesPic.end(), 0u);
        const std::vector<uint32_t>& sp = shoesPix;
        for (int r = 0; r < bh; r++)
            for (int c = 0; c < bw; c++)
            {
                const int dx = std::min(c, bw - 1 - c), dy = std::min(r, bh - 1 - r);
                const int sxy = dy < 3 && dy <= dx ? (r < bh / 2 ? 2 + dy : SHOES_H - 3 - dy) * SHOES_W + 8
                    : dx < 3 ? (2 + r) * SHOES_W + 4 + dx : (2 + r) * SHOES_W + 8;
                shoesPic[r * 256 + c] = sp[sxy] & 0xFFFFFF;
            }
        int sx0 = SHOES_W, sx1 = -1;
        for (int y = 3; y < SHOES_H - 3; y++)
            for (int x = 8; x < SHOES_W - 5; x++)
                if (sp[y * SHOES_W + x] != sp[y * SHOES_W + 8]) { sx0 = std::min(sx0, x); sx1 = std::max(sx1, x); }
        if (sx1 >= sx0)
        {
            const int at = (bw - (sx1 - sx0 + 1)) / 2 - sx0;
            for (int y = 3; y < SHOES_H - 3; y++)
                for (int x = sx0; x <= sx1; x++)
                    if (sp[y * SHOES_W + x] != sp[y * SHOES_W + 8] && x + at >= 0 && x + at < bw)
                        shoesPic[(y - 2) * 256 + x + at] = sp[y * SHOES_W + x] & 0xFFFFFF;
        }
        if (!shoesOn) // (off: the border's oranges the greys the face has in their place, the bar all grey)
        {
            const uint32_t top = sp[10 * SHOES_W + 8] & 0xFFFFFF, band = sp[21 * SHOES_W + 8] & 0xFFFFFF, low = sp[30 * SHOES_W + 8] & 0xFFFFFF;
            for (int r = 0; r < bh; r++)
                for (int c = 0; c < bw; c++)
                {
                    uint32_t& v = shoesPic[r * 256 + c];
                    if (v == 0xBA6910) v = low;
                    else if (v == 0xEBAA59) v = top;
                    else if (v == 0xD38A30) v = band;
                }
        }
        // (the label: white letters on black, the black left out when drawn; a box of its own goes behind it)
        int x = 1;
        for (char ch : label)
        {
            const uint8_t* g = ShoesGlyph(ch);
            for (int r = 0; r < 7; r++)
                for (int k = 0; k < 5; k++)
                    if (g[r] & (16 >> k) && x + k < 256) shoesPic[(41 + r) * 256 + x + k] = 0xFFFFFF;
            x += 6;
        }
        shoesBarW = bw;
        shoesLabelMade = label;
        shoesPicSerial++;
    }
    // After the layout is picked: the X menu with the button seen gets the bar and its label under its panel.
    void ShoesLayout()
    {
        shoesRect[2] = 0;
        if (!hgss || !g4.shoesSeen || strcmp(scene.name, "start-menu") || scene.items.size() < 2) return;
        const Element* pp = nullptr;
        for (const Element& e : scene.items)
            if (e.screen == 1 && (!pp || e.sw * e.sh > pp->sw * pp->sh)) pp = &e;
        if (!pp) return;
        const Element panel = *pp;
        const float sc = panel.scale;
        const int bw = panel.sw, bh = SHOES_H - 4;
        const std::string label = shoesKey + ": RUN " + (shoesOn ? "ON" : "OFF");
        if (bw != shoesBarW || label != shoesLabelMade || shoesPixNew) ShoesPicture(bw);
        shoesPixNew = false;
        const float x = panel.dx, y = panel.dy + panel.sh * sc + 4.5f;
        shoesRect[0] = x; shoesRect[1] = y; shoesRect[2] = bw * sc; shoesRect[3] = bh * sc;
        Element bar { kShoes, 0, 0, bw, bh, x, y, sc, 0, 255, true };
        bar.border = true;
        scene.items.push_back(bar);
        const int tw = (int)label.size() * 6 + 1;
        const float ls = sc * 0.8f, lw = tw * ls, lx = x + bw * sc / 2 - lw / 2, ly = y + bh * sc + 1.5f;
        Element box { -1, 0, 0, tw + 4, 11, lx - 2 * ls, ly, ls, 0, 0xC0, false };
        box.keys[0] = 0x000000;
        box.borderRadius = 1.0f;
        scene.items.push_back(box);
        Element text { kShoes, 0, 39, tw, 11, lx, ly + 0.5f * ls, ls, 0, 255, true };
        text.keys[0] = 0x000000;
        scene.items.push_back(text);
        shoesAdded = 3;
    }
    bool ShoesHit(float bx, float by) const
    {
        return shoesRect[2] > 0 && bx >= shoesRect[0] && bx < shoesRect[0] + shoesRect[2] && by >= shoesRect[1] &&
            by < shoesRect[1] + shoesRect[3] + 9;
    }
    void ShoesStart() { if (shoesStep == 0) { shoesStep = 1; shoesStepAt = frame; } }
    // Each frame's keys for the button: yHeld (the DS's Y now). Returns the keys to press (bit 1 B, bit 10 X); hideY:
    // Y kept from the game (it does nothing in the menu); a touch on the button while touching is set.
    uint32_t ShoesKeys(bool yHeld, bool& hideY, bool& touching, int& touchX, int& touchY)
    {
        hideY = false;
        if (!hgss) return 0;
        const bool yEdge = yHeld && !prevShoesY;
        prevShoesY = yHeld;
        if (shoesRect[2] > 0 && !strcmp(scene.name, "start-menu"))
        {
            if (yEdge) ShoesStart();
            hideY = true;
        }
        const bool menuOpenNow = g4.probeActive(g4.probeStartMenu);
        const uint32_t since = frame - shoesStepAt;
        uint32_t press = 0;
        if (shoesStep == 1)
        {
            press |= 2;
            if (since >= 3) { shoesStep = 2; shoesStepAt = frame; }
        }
        else if (shoesStep == 2)
        {
            if (!menuOpenNow && g4.fieldActive() && since >= 8) { shoesStep = 3; shoesStepAt = frame; }
            else if (since > 120) shoesStep = 0;
        }
        else if (shoesStep == 3)
        {
            touching = true;
            touchX = SHOES_X + SHOES_W / 2;
            touchY = SHOES_Y + SHOES_H / 2;
            if (since >= 4) { shoesStep = 4; shoesStepAt = frame; }
        }
        else if (shoesStep == 4)
        {
            if (since >= 10) press |= 1u << 10;
            if (since >= 13)
            {
                shoesStep = 0;
                fprintf(stderr, "[fdx-scenes] frame %u: running shoes %s\n", frame, shoesOn ? "on" : "off");
            }
        }
        return press;
    }

    // main.cpp's work between two frames for pickScene, the pick, and what main.cpp does with the layout after it.
    Scene HgssFrame(float viewWidth, const ScreenImage* screens, bool topOnEngineA, bool userFlip)
    {
        Gen4ScenePicker& e = g4;
        e.frame = funcWatch.CurrentFrame();
        e.topOnEngineA = topOnEngineA;
        const uint32_t now = e.frame;
        const uint32_t *top = screens[0].pixels, *bot = screens[1].pixels;
        bool appBottom = false;
        for (const std::string& a : bottomApps) if (e.appActive(a.c_str())) appBottom = true;
        if (e.sectionActive("OVY_40")) appBottom = true;
        const bool athlon = e.appActive("PokeathlonCourse") || e.appActive("PokeathlonUnkApp");
        auto topTextBox = [&]() {
            auto light = [](uint32_t c) { return ((c >> 16) & 0xFF) >= 0xD8 && ((c >> 8) & 0xFF) >= 0xD8 && (c & 0xFF) >= 0xD8; };
            auto dark = [](uint32_t c) { return ((c >> 16) & 0xFF) < 0x70 && ((c >> 8) & 0xFF) < 0x70 && (c & 0xFF) < 0x70; };
            int n = 0;
            for (int y : { 160, 168, 176 }) for (int x = 16; x < 228; x++) n += light(top[y * 256 + x]);
            return n >= 3 * 212 * 6 / 10 && dark(top[168 * 256 + 244]) && dark(top[168 * 256 + 248]);
        };
        if (athlon && !ScreenBlank(bot) && !topTextBox()) appBottom = true;
        e.athlonNow = athlon;
        touchOnlyNow = athlon || e.appActive("AlphPuzzle") || e.appActive("TrainerCardSignature");
        e.appBottomNow = appBottom;
        {
            const unsigned last = e.ProbeLast(e.probeFieldMap);
            e.fieldHeldByFade = last && last + 90 >= now && ScreenBlank(top) && !appBottom;
        }
        const bool fieldNow = (e.ProbeLast(e.probeFieldMap) + 1 >= now && e.ProbeLast(e.probeFieldMap)) || e.fieldHeldByFade;
        for (size_t i = 0; i < g4.sectionStreak.size(); i++)
        {
            const int f = i < sectionWatchIds.size() ? sectionWatchIds[i] : funcWatch.Find("sec:" + g4.sectionStreak[i].first);
            const unsigned last = funcWatch.LastFrame(f);
            if (!last || last + 3 < now) g4.sectionStreak[i].second = 0;
            else if (last == now) g4.sectionStreak[i].second++;
        }
        if (e.sectionWithin("OVY_8", 0) && !e.sectionWithin("OVY_6", 0) && !e.sectionWithin("OVY_7", 0)) e.battleSubmenuLast = now;
        { // (main.cpp's AutoFocus::Update)
            const bool topBlank = ScreenBlank(top), botBlank = ScreenBlank(bot);
            bool want = focusWant;
            int hold = 12;
            if (topBlank && botBlank) ;
            else if (appBottom && !fieldNow) { want = true; hold = 1; }
            else if (fieldNow && !topBlank) { want = false; hold = 1; }
            else if (topBlank) { if (fieldNow) { want = false; hold = 1; } else { want = true; hold = 45; } }
            else if (botBlank) want = false;
            else
            {
                want = false;
                for (const std::string& a : bottomApps) if (e.appRunning(a.c_str())) want = true;
            }
            if (want == focusWant) focusPending = 0;
            else if (++focusPending >= hold) { focusWant = want; focusPending = 0; }
        }
        e.wantBottom = focusWant;
        e.manualFlip = userFlip;
        bool writing = false;
        for (int f : saveWrite) { const unsigned last = funcWatch.LastFrame(f); if (last && last + 8 >= now) writing = true; }
        e.fieldHeldBySave = writing && e.fieldActive();
        ShoesCapture(bot);
        Scene picked = e.Pick(false, viewWidth, screens);
        // (A whole screen alone whose sides are one colour fills the view with that colour.)
        if (picked.items.size() == 1 && !picked.wide && picked.bgScreen < 0)
        {
            const Element& el = picked.items[0];
            if (el.screen >= 0 && el.screen < 2 && el.sx == 0 && el.sy == 0 && el.sw == 256 && el.sh == 192)
            {
                const uint32_t* px = screens[el.screen].pixels;
                const uint32_t c0 = px[0] & 0xFFFFFF;
                bool uniform = c0 != 0;
                for (int y = 0; y < 192 && uniform; y++)
                    for (int x : { 0, 1, 2, 3, 252, 253, 254, 255 })
                        if ((px[y * 256 + x] & 0xFFFFFF) != c0) { uniform = false; break; }
                if (uniform) { picked.bgScreen = el.screen; picked.bgX = 0; picked.bgY = 0; }
            }
        }
        SceneAppHold(picked, frame, fieldNow, appBottom, false, false);
        { // (the X menu's strip on the top screen left out while the menu is open: main.cpp's rc_hide_layers)
            const uint8_t* tf = screens[0].flags;
            auto is2D = [&](int x, int y) { const uint8_t c = LayerClass(tf[y * 256 + x]); return c != LAYER_3D && c != LAYER_BACKDROP; };
            const bool strip = tf && e.sectionActive("field") && !e.sectionActive("OVY_12") && is2D(0, 152) && is2D(255, 152) &&
                is2D(0, 189) && is2D(255, 189) && LayerClass(tf[170 * 256 + 128]) == LAYER_OBJ &&
                LayerClass(tf[60 * 256 + 128]) == LAYER_3D && LayerClass(tf[100 * 256 + 20]) == LAYER_3D;
            if (e.appActive("TownMap")) { e.lastFlyMapFrame = now ? now : 1; e.lastMenuishFrame = 0; e.menuReturn = 0; }
            else
            {
                if (appBottom) e.lastFlyMapFrame = 0;
                if (e.probeActive(e.probeStartMenu) || appBottom) e.lastMenuishFrame = now;
            }
            const bool flyReturn = e.lastFlyMapFrame && now >= e.lastFlyMapFrame && now - e.lastFlyMapFrame < 90;
            if (e.probeActive(e.probeStartMenu) && e.fieldActive()) e.menuReturn = 0;
            else if (!flyReturn && strip && e.lastMenuishFrame && now - e.lastMenuishFrame < 180) e.menuReturn = 30;
            else if (e.menuReturn > 0) e.menuReturn--;
            const bool menuOpen = !flyReturn && ((e.probeActive(e.probeStartMenu) && e.fieldActive()) || e.menuReturn > 0);
            topDrop = menuOpen ? 0x18 : 0;
        }
        return picked;
    }

    // code: the game's code; dir: a folder to write the ROM header PtFuncs reads the code from
    bool Init(const char* code, const std::string& dir, bool sunMoon)
    {
        if (!code || strlen(code) != 4) return false;
        gameCode = code;
        if (!strcmp(code, "IPKE") || !strcmp(code, "IPGE"))
        {
            SmButtons::S().on = sunMoon;
            return HgssInit(code);
        }
        // (PtFuncs reads the code from a ROM: a header with it is enough, as eidos's fdx_rom_code_path.)
        const std::string hdr = dir + "/fulldex-native-code.bin";
        if (FILE* f = fopen(hdr.c_str(), "wb"))
        {
            unsigned char h[0x200] = {};
            memcpy(h, "POKEMON PL\0\0", 12);
            memcpy(h + 0x0C, code, 4);
            fwrite(h, 1, sizeof h, f);
            fclose(f);
        }
        // The names the layouts look up (a first pass finds none, the second the names watched).
        std::vector<std::string> names;
        {
            FuncWatch none;
            PtFuncs p;
            Gen5Funcs g;
            Bw1Layouts b;
            p.Init(hdr, none, names);
            if (!p.on) g.Find(none, names);
            b.Init(hdr, none, names);
        }
        // (main.cpp's g_touchOnlyFuncs and g_touchLargeFuncs: screens played only on the touch screen)
        for (const char* n : { "VisualCompetition_Main", "MUSICAL_DRESSUP_SYS_Main", "PoffinBerrySelection_RunPoffinCookingApp",
                 "Mining_GameTask", "CapsuleMenu_Main", "SignatureApp_Main", "TRCARD_SYS_StateWaitEditProc", "TrainerCard_Main",
                 "FieldInput_Update", "SysTask_RunTextPrinter" })
            if (std::find(names.begin(), names.end(), n) == names.end()) names.push_back(n);
        if ((int)names.size() > NtrWatch::kMax) names.resize(NtrWatch::kMax);
        NtrWatch::Names() = names;
        NtrWatch::Ready() = true;
        funcWatch.LoadNames(names);
        std::vector<std::string> found;
        bw2.Find(funcWatch, found);
        bw1.Init(hdr, funcWatch, found);
        pt.Init(hdr, funcWatch, found);
        if (pt.on) bw2 = Gen5Funcs();
        bw1.battleButtons = battleButtons;
        contestDressFunc = funcWatch.Find("VisualCompetition_Main");
        musicalDressFunc = funcWatch.Find("MUSICAL_DRESSUP_SYS_Main");
        for (const char* n : { "PoffinBerrySelection_RunPoffinCookingApp", "Mining_GameTask", "VisualCompetition_Main", "CapsuleMenu_Main",
                 "SignatureApp_Main", "MUSICAL_DRESSUP_SYS_Main", "TRCARD_SYS_StateWaitEditProc", "TrainerCard_Main" })
            if (funcWatch.Find(n) >= 0) touchOnlyFuncs.push_back(funcWatch.Find(n));
        for (const char* n : { "PoffinBerrySelection_RunPoffinCookingApp", "MUSICAL_DRESSUP_SYS_Main" })
            if (funcWatch.Find(n) >= 0) touchLargeFuncs.push_back(funcWatch.Find(n));
        SmButtons::S().on = sunMoon;
        battleInput.reset(new Gen4BattleInput { funcWatch, pt, frame, battleStripUntil, gameCode, battleSel,
            battleFightOnly, battleMega, battleUnknown });
        picker.reset(new Gen5ScenePicker { funcWatch, pt, bw2, bw1, battleButtons, manualFlip, wantBottom, cgearHidden,
            touchLargeNow, frame, battleStripUntil, gameCode, ptDexBtns, contestDressFunc, musicalDressFunc,
            [this]() { return topFaded; }, []() { return false; },
            [this](float w, const ScreenImage* s) { return (*battleInput)(w, s); } });
        on = pt.on;
        fprintf(stderr, "[fdx-scenes] %s: %zu watched functions, layouts %s\n", code, names.size(), on ? "on" : "off");
        return on;
    }

    // One frame: the functions entered since the last, the layout for the two screens (256x192 0xRRGGBB, flags as
    // merged.h's LayerClass reads them, or null). topOnEngineA: the main engine draws the top screen.
    const Scene& Frame(float viewWidth, const ScreenImage* screens, bool topOnEngineA, bool userFlip)
    {
        funcWatch.NextFrame();
        std::atomic<unsigned>* hits = NtrWatch::Hits();
        for (int i = 0; i < (int)NtrWatch::Names().size(); i++)
        {
            const unsigned h = hits[i].load(std::memory_order_relaxed);
            if (h != seen[i]) { funcWatch.Entered(i); seen[i] = h; }
        }
        if (hgss) frame = funcWatch.CurrentFrame(); /* (one count of frames: the probes' and the strip's) */
        else frame++;
        SmButtons::S().clock = frame;
        if (hgss)
        {
            if (shoesAdded && (int)scene.items.size() >= shoesAdded) scene.items.resize(scene.items.size() - shoesAdded);
            shoesAdded = 0;
            Scene picked = HgssFrame(viewWidth, screens, topOnEngineA, userFlip);
            bool writing = false;
            for (int f : saveWrite) { const unsigned last = funcWatch.LastFrame(f); if (last && last + 8 >= g4.frame) writing = true; }
            const unsigned fm = funcWatch.LastFrame(g4.probeFieldMap);
            SceneSettle(scene, picked, writing, (fm && fm + 1 >= g4.frame) || g4.fieldHeldByFade,
                ScreenBlank(screens[0].pixels) && ScreenBlank(screens[1].pixels), false);
            if (topDrop && !scene.items.empty() && scene.items[0].screen == 0) scene.items[0].drop |= topDrop;
            ShoesLayout();
        }
        else
        {
        touchOnlyNow = touchLargeNow = false;
        for (int f : touchOnlyFuncs) if (funcWatch.Ran(f, 2)) touchOnlyNow = true;
        for (int f : touchLargeFuncs) if (funcWatch.Ran(f, 2)) touchLargeNow = true;
        manualFlip = userFlip;
        wantBottom = false;
        picker->topOnEngineA = topOnEngineA;
        Scene picked = picker->Pick(viewWidth, screens);
        SceneAppHold(picked, frame, false, false, pt.on, funcWatch.Ran(pt.field, 2) || funcWatch.Ran(bw2.field, 16));
        SceneSettle(scene, picked, funcWatch.Ran(bw2.saveWrite, 8) || funcWatch.Ran(bw2.saveCrc, 8), false,
            ScreenBlank(screens[0].pixels) && ScreenBlank(screens[1].pixels), pt.on);
        }
        // (FULLDEX_SCENE_LOG=1: each new layout and its pieces, for the tests)
        static const bool log = getenv("FULLDEX_SCENE_LOG") != nullptr;
        if (log && lastLogged != scene.name)
        {
            lastLogged = scene.name;
            fprintf(stderr, "[fdx-scenes] frame %u: %s (%zu pieces, redraw %d/%d)\n", frame, scene.name, scene.items.size(),
                scene.redrawSkip[0], scene.redrawSkip[1]);
            for (const Element& e : scene.items)
                fprintf(stderr, "  s%d %d,%d %dx%d at %.1f,%.1f x%.3f sx%.2f drop %02x a%d keys %06x cut %d,%d holes %d wide %d edge %d\n",
                    e.screen, e.sx, e.sy, e.sw, e.sh, e.dx, e.dy, e.scale, e.stretchX, e.drop, e.alpha, e.keys[0] & 0xFFFFFF,
                    e.cutX, e.cutY, e.holeCount, (int)scene.wide, (int)scene.edgeFill);
        }
        return scene;
    }

    // The battle strip's keys (main.cpp): while the commands or the moves are shown, the arrows move the outline
    // (battleSel) and A touches the chosen button, B in the moves touches CANCEL; those keys do not reach the game.
    // pressed: the DS keys held now (bit 0 A, 1 B, 4 RIGHT, 5 LEFT, 6 UP, 7 DOWN). Returns the keys to keep from the
    // game; touch: a touch to give it this frame (touching set).
    std::string stripKind;
    uint32_t prevStripKeys = 0, prevSmKeys = 0;
    int stripTouch = 0, stripTouchX = 0, stripTouchY = 0, lastMove = 0;
    uint32_t lastStripFrame = 0;
    bool smWasShown = false;
    int smTouch = 0, smX = 0, smY = 0, megaRow = 0;
    uint32_t& StripUntil() { return hgss ? g4.battleStripUntil : battleStripUntil; }
    uint32_t Keys(uint32_t keys, const uint32_t* bottom, bool& touching, int& touchX, int& touchY)
    {
        enum { KEY_A = 0, KEY_B = 1, KEY_RIGHT = 4, KEY_LEFT = 5, KEY_UP = 6, KEY_DOWN = 7 };
        uint32_t hide = 0;
        {
            SmButtons::State& sm = SmButtons::S();
            if (SmButtons::Shown())
            {
                if (!smWasShown) { prevSmKeys = keys; sm.sel = SmButtons::FIGHT; smWasShown = true; }
                const uint32_t edge = keys & ~prevSmKeys;
                prevSmKeys = keys;
                const int keyOf[4] = { KEY_LEFT, KEY_RIGHT, KEY_UP, KEY_DOWN };
                for (int k = 0; k < 4; k++)
                    if (edge & (1u << keyOf[k])) sm.sel = SmButtons::Move(sm.sel, k);
                if (edge & (1u << KEY_A))
                {
                    smTouch = 4;
                    smX = sm.touch[sm.sel][0];
                    smY = sm.touch[sm.sel][1];
                }
                hide |= (1u << KEY_LEFT) | (1u << KEY_RIGHT) | (1u << KEY_UP) | (1u << KEY_DOWN) | (1u << KEY_A);
            }
            else
                smWasShown = false;
            if (smTouch > 0)
            {
                touching = true;
                touchX = smX;
                touchY = smY;
                smTouch--;
            }
        }
        const bool cmd = !strcmp(scene.name, "battle-cmd") && !SmButtons::Shown(), moves = !strcmp(scene.name, "battle-moves");
        if (cmd || moves)
        {
            if (frame - lastStripFrame > 1800) lastMove = 0;
            lastStripFrame = frame;
            bool checkSel = false;
            if (stripKind != scene.name)
            {
                stripKind = scene.name;
                battleSel = moves ? lastMove : 0;
                checkSel = moves;
                prevStripKeys = keys;
            }
            const uint32_t edge = keys & ~prevStripKeys;
            prevStripKeys = keys;
            static const int cmdX[4] = { 128, 39, 216, 128 }, cmdY[4] = { 84, 168, 168, 172 };
            static const int movX[4] = { 64, 192, 64, 192 }, movY[4] = { 52, 52, 116, 116 };
            auto usable = [&](int i) {
                if (cmd) return !battleFightOnly || i == 0;
                if (i == 4) return battleMega;
                if (!bottom) return i == 0;
                for (int y = movY[i] - 16; y <= movY[i] - 12; y++)
                    for (int x = movX[i] - 28; x <= movX[i] + 28; x++)
                    {
                        const uint32_t c = bottom[y * 256 + x];
                        if (((c >> 16) & 0xFF) > 200 && ((c >> 8) & 0xFF) > 200 && (c & 0xFF) > (pt.on ? 140u : 200u))
                            return true;
                    }
                return false;
            };
            if (checkSel && !usable(battleSel)) battleSel = 0;
            static const int8_t cmdTo[4][4] = { { 1, 2, 0, 3 }, { 1, 3, 0, 1 }, { 3, 2, 0, 2 }, { 1, 2, 0, 3 } };
            static const int8_t movTo[4][4] = { { 0, 1, 0, 2 }, { 0, 1, 1, 3 }, { 2, 3, 0, 2 }, { 2, 3, 1, 3 } };
            const int keyOf[4] = { KEY_LEFT, KEY_RIGHT, KEY_UP, KEY_DOWN };
            for (int k = 0; k < 4; k++)
                if (edge & (1u << keyOf[k]))
                {
                    if (moves && battleSel == 4)
                    {
                        if (keyOf[k] != KEY_LEFT) continue;
                        for (int to : { 2 * megaRow + 1, 2 * megaRow, 3 - 2 * megaRow, 2 - 2 * megaRow })
                            if (usable(to)) { battleSel = to; break; }
                        continue;
                    }
                    const int to = (cmd ? cmdTo : movTo)[battleSel][k];
                    if (moves && keyOf[k] == KEY_RIGHT && usable(4) && ((battleSel & 1) || !usable(to)))
                    {
                        megaRow = battleSel >> 1;
                        battleSel = 4;
                    }
                    else if (usable(to)) battleSel = to;
                }
            if (edge & (1u << KEY_A))
            {
                const int pick = battleSel;
                if (moves && pick == 4)
                {
                    if (usable(4)) { stripTouch = 4; stripTouchX = 212; stripTouchY = 172; }
                }
                else
                {
                    stripTouch = 4;
                    if (moves) lastMove = battleSel;
                    if (!pt.on) StripUntil() = (cmd && pick == 0) ? frame + 20 : 0;
                    stripTouchX = cmd ? cmdX[pick] : movX[pick];
                    stripTouchY = cmd ? cmdY[pick] : movY[pick];
                }
            }
            if (moves && (edge & (1u << KEY_B)))
            {
                stripTouch = 4;
                if (!pt.on) StripUntil() = frame + 20;
                stripTouchX = 128;
                stripTouchY = 172;
            }
            hide |= (1u << KEY_LEFT) | (1u << KEY_RIGHT) | (1u << KEY_UP) | (1u << KEY_DOWN) | (1u << KEY_A) | (1u << KEY_B);
        }
        else
            stripKind.clear();
        if (stripTouch > 0)
        {
            touching = true;
            touchX = stripTouchX;
            touchY = stripTouchY;
            stripTouch--;
        }
        return hide;
    }
};

// The game's watch (FD_Watch): the function's number among the names, looked up once into the game's slot.
extern "C" inline void FD_WatchImpl(const char* name, int* slot)
{
    if (!NtrWatch::Ready()) return;
    if (*slot == -1)
    {
        *slot = -2;
        const std::vector<std::string>& n = NtrWatch::Names();
        for (int i = 0; i < (int)n.size(); i++)
            if (n[i] == name) { *slot = i; break; }
    }
    if (*slot >= 0) NtrWatch::Hits()[*slot].fetch_add(1, std::memory_order_relaxed);
}
