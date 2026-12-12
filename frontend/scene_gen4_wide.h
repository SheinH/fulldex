// frontend/scene_gen4_wide.h -- written by tools/native/make_scene_gen4_wide.py from main.cpp and its template
// tools/native/scene_gen4_template.h: do not edit, run it again.
//
// The layouts of SoulSilver and HeartGold chosen from the game functions, applications and overlays that ran, as
// main.cpp's pickScene chooses them, for a program with no melonDS (the native game on Android,
// tools/android/native/ntr_view.cpp). Gen4Focus is main.cpp's AutoFocus; Gen4ScenePicker is pickScene with the battle
// helpers it calls, the state main.cpp keeps for them as members, and main.cpp's probes, applications and overlays
// answered from a FuncWatch the native game fills:
//   a function by its name                  "Task_StartMenu"   (tools/focus_symbols.txt's names)
//   an overlay, any of its functions        "section:OVY_12"   (main.lsf's names: "field", "OVY_12", ...)
//   an application's start, frames or end   "app:Bag"          (gen/apps_table.cpp's names)
//   an application's frames alone           "app-main:Bag"
// Before and After are main.cpp's frame loop around pickScene (its merged view, SoulSilver and HeartGold), kept by
// hand in the template.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

#include "funcwatch.h"
#include "merged.h"
#include "gen5strip.h"
#include "platinum.h"
#include "sm_buttons.h"
#include "ds_hack_profiles.h"
#include "regional_profiles.h"
#include "gamecode.h"
#include "scene_settle.h"

// The applications FullDex knows by name and the overlay holding each one's code (main.cpp: rc_apps), with their
// entries in the native game's watch ("app:NAME", "app-main:NAME"; -1: not in this game).
struct Gen4App
{
    const char* name;
    const char* section;
    int any = -1, main = -1;
};
inline std::vector<Gen4App>& Gen4Apps()
{
    static std::vector<Gen4App> apps;
    return apps;
}
inline FuncWatch*& Gen4Watch()
{
    static FuncWatch* watch = nullptr;
    return watch;
}
inline bool Gen4AppMainRan(const Gen4App& app, unsigned frames) { return Gen4Watch() && Gen4Watch()->Ran(app.main, frames); }

struct Gen4Focus
{
    int mode = 0;              // 0 automatic, 1 top screen large, 2 bottom screen large
    bool wantBottom = false;   // current automatic decision
    bool manualFlip = false;
    int pending = 0;           // frames the opposite decision has been stable
    std::vector<const Gen4App*> bottomApps;
    std::vector<const Gen4App*> athlonApps;
    std::vector<const Gen4App*> touchOnlyApps; // played only by touch: the stick touch cursor comes on there

    void Init()
    {
        // Applications whose controls and content are on the bottom screen.
        static const char* names[] = {
            "Bag", "PartyMenu", "NamingScreen", "Pokegear", "GearConfigure", "GearMap", "GearPhone", "GearRadio",
            "TownMap", "PCBox", "EasyChat", "VoltorbFlip", "Pokedex", "ScratchOffCards", "AlphPuzzle",
            "TrainerCard", "TrainerCardSignature", "BugContestSwapMon", "WirelessTradeSelectMon", "OptionsMenu",
            "MainMenu", "CheckSave", "DeleteSave", "ApricornBox", "PalPad", "BerryPots",
        };
        for (unsigned i = 0; i < Gen4Apps().size(); i++)
            for (const char* n : names)
                if (!strcmp(Gen4Apps()[i].name, n)) bottomApps.push_back(&Gen4Apps()[i]);
        // The Pokeathlon: choosing the Pokemon and the events are played on the touch screen,
        // but the announcer talks in a box on the top screen and each event's title card is
        // on the top screen alone (see AthlonBottom).
        for (unsigned i = 0; i < Gen4Apps().size(); i++)
            if (!strcmp(Gen4Apps()[i].name, "PokeathlonCourse") || !strcmp(Gen4Apps()[i].name, "PokeathlonUnkApp"))
                athlonApps.push_back(&Gen4Apps()[i]);
        // The Ruins of Alph's sliding puzzle takes no buttons at all, not even to quit (GitHub #108).
        for (unsigned i = 0; i < Gen4Apps().size(); i++)
            if (!strcmp(Gen4Apps()[i].name, "AlphPuzzle") || !strcmp(Gen4Apps()[i].name, "TrainerCardSignature"))
                touchOnlyApps.push_back(&Gen4Apps()[i]);
    }

    // A HeartGold/SoulSilver text box on the top screen: white across its middle rows and the
    // dark end with the arrow at the right. (The Pokemon chooser's medal panel is white in
    // the same place but runs to the edge.)
    static bool TopTextBox(const uint32_t* top)
    {
        auto light = [](uint32_t c) { return ((c >> 16) & 0xFF) >= 0xD8 && ((c >> 8) & 0xFF) >= 0xD8 && (c & 0xFF) >= 0xD8; };
        auto dark = [](uint32_t c) { return ((c >> 16) & 0xFF) < 0x70 && ((c >> 8) & 0xFF) < 0x70 && (c & 0xFF) < 0x70; };
        int n = 0;
        for (int y : { 160, 168, 176 })
            for (int x = 16; x < 228; x++) n += light(top[y * 256 + x]);
        return n >= 3 * 212 * 6 / 10 && dark(top[168 * 256 + 244]) && dark(top[168 * 256 + 248]);
    }

    // The Pokeathlon on the touch screen, except while the announcer talks or the touch
    // screen is empty (an event's title card).
    bool AthlonBottom(bool active, const uint32_t* top, const uint32_t* bot) const
    {
        return active && top && bot && !Blank(bot) && !TopTextBox(top);
    }

    static bool Blank(const uint32_t* fb)
    {
        uint32_t c = fb[0] & 0xFFFFFF;
        for (int i = 1; i < 256 * 192; i++)
            if ((fb[i] & 0xFFFFFF) != c) return false;
        return true;
    }

    // appBottom: one of bottomApps is starting, running or ending (its probes, which see
    // the start and end too, unlike the check below).
    void Update(const uint32_t* top, const uint32_t* bot, bool fieldNow = false, bool appBottom = false)
    {
        bool topBlank = Blank(top), botBlank = Blank(bot);
        bool want = wantBottom;
        int hold = 12;
        if (topBlank && botBlank)
            ; // fade or load: keep whatever is showing
        else if (appBottom && !fieldNow)
        {
            // Straight to the bottom screen, even while it is still dark and the other one
            // is not: an application loading draws one screen before the other, and
            // following that showed the top screen first and then switched.
            want = true;
            hold = 1;
        }
        else if (fieldNow && !topBlank)
        {
            // Back in the overworld: the application that was open is over, even though
            // its code ran a few frames ago.
            want = false;
            hold = 1;
        }
        else if (topBlank)
        {
            if (fieldNow)
            {
                // Overworld fade or a cave load: the top screen is one colour for a while.
                // Stay on the world. Treating that darkness as an application left Dark Cave
                // on the touch screen (GitHub #5).
                want = false;
                hold = 1;
            }
            else
            {
                // A top screen of one colour is also what a flash or fade looks like for a
                // moment, so this has to last before the bottom screen is shown instead.
                want = true;
                hold = 45;
            }
        }
        else if (botBlank)
            want = false;
        else
        {
            want = false;
            for (const Gen4App* app : bottomApps)
                if (Gen4AppMainRan(*app, 6)) want = true;
        }
        if (want == wantBottom)
        {
            pending = 0;
            return;
        }
        // Require the new state to hold briefly so transitions do not flicker.
        if (++pending >= hold)
        {
            wantBottom = want;
            manualFlip = false;
            pending = 0;
        }
    }

    bool Swapped() const
    {
        bool base = mode == 0 ? wantBottom : mode == 2;
        return base != manualFlip;
    }
};

// The part of a 2D engine's registers the picker reads (main.cpp: melonDS's GPU2D units).
struct Gen4Engine
{
    uint16_t MasterBrightness = 0;
};

struct Gen4ScenePicker
{
    FuncWatch& funcWatch;
    Gen4Focus& focus;
    uint32_t& frame;            // main.cpp's frame count (the frames shown)
    const std::string& gameCode;
    PtFuncs& pt;                // (Platinum: off here)
    int& battleButtons;         // main.cpp: cfg.battleButtons

    // What the view knows: whether it shows the merged layout, and the 2D engines' registers.
    bool merged = true;
    bool topOnEngineA = true;
    Gen4Engine engineA, engineB;

    // main.cpp's probes, as watched functions (-1: not in this game)
    int probeStartMenu = -1, probeStartMenuWait = -1, probeBattleInput = -1;
    int probeSave[6] = { -1, -1, -1, -1, -1, -1 };
    int probeChoice[1] = { -1 };
    int probeMart = -1;
    int probeTouch[6] = { -1, -1, -1, -1, -1, -1 };
    int probeFieldMap = -1, probeEvolution = -1, probeLeaves = -1;
    int probeSaveWrite[2] = { -1, -1 };

    // main.cpp's state for the picker (see there)
    bool fieldHeldBySave = false, fieldHeldByFade = false;
    int menuReturn = 0;
    unsigned lastMenuishFrame = 0, lastFlyMapFrame = 0;
    static const int SHOES_X = 182, SHOES_Y = 89, SHOES_W = 74, SHOES_H = 42;
    static constexpr float SHOES_GAP = 4.5f, SHOES_LABEL = 8;
    std::vector<uint32_t> shoesPix = std::vector<uint32_t>(SHOES_W * SHOES_H);
    bool shoesSeen = false, shoesOn = false;
    int shoesStep = 0;
    uint32_t shoesStepAt = 0;
    float shoesRect[4] = {};
    int battleUnknown = 0;
    uint32_t battleStripUntil = 0, battleBlindUntil = 0;
    int battleSel = 0;
    bool battleFightOnly = false, battleMega = false;
    // Per application in Gen4Apps(): the overlay that holds its code when no other application's code is there (its
    // entry in the watch, -1 none), and the frames on which that overlay has run since it started running.
    std::vector<int> appOwnSection;
    std::vector<unsigned> ownStreak;
    unsigned battleSubmenuLast = 0;
    bool appBottomNow = false, athlonNow = false, touchOnlyNow = false, touchLargeNow = false;
    std::string stripNav;
    int stripSel = 0, stripPubSel = -1, stripPubMenu = 0;
    uint32_t cursorShownUntil = 0;
    // (A single-screen build of the game, a ROM hack's own addresses, melonDS's DS GPU renderer: none here.)
    uint8_t singleScreenFlag[4] = {};
    uint32_t singleFieldFrame = 0;
    const void* hackProbes = nullptr;
    bool fixHeartGoldWideEdges = false, UseDSGpu = false;
    bool singleView() const { return false; }
    int topUnitOf() const { return topOnEngineA ? 0 : 1; }

    // main.cpp's file-scope state for the picker: the Pokedex's cover and list pages kept (drawn as screens 2 to 5),
    // and what of it the view shows.
    uint32_t dexCover[2][256 * 192] = {};
    bool dexCoverKept = false;
    uint32_t dexPages[2][256 * 192] = {};
    bool dexPagesKept = false;
    uint32_t dexPaper = 0xFBFBFB;
    std::vector<uint32_t> dexRuling;
    int dexShown = 0;

    Gen4ScenePicker(FuncWatch& funcWatch, Gen4Focus& focus, uint32_t& frame, const std::string& gameCode, PtFuncs& pt,
        int& battleButtons)
        : funcWatch(funcWatch), focus(focus), frame(frame), gameCode(gameCode), pt(pt), battleButtons(battleButtons)
    {
        Gen4Watch() = &funcWatch;
        probeStartMenu = funcWatch.Find("Task_StartMenu");
        probeStartMenuWait = funcWatch.Find("Task_StartMenu_WaitApp");
        probeBattleInput = funcWatch.Find("BattleInput_CheckTouch");
        const char* const save[] = { "sub_0203D264", "sub_0203D288", "sub_0203D2CC", "sub_0203D2EC", "sub_0203D304",
            "TouchSaveApp_HandleSaveConfirmation" };
        for (int i = 0; i < 6; i++) probeSave[i] = funcWatch.Find(save[i]);
        probeChoice[0] = funcWatch.Find("ov27_0225C434");
        probeMart = funcWatch.Find("ov31_0225D7A0");
        const char* const touch[] = { "TouchscreenHitbox_FindRectAtTouchHeld", "TouchscreenHitbox_FindRectAtTouchNew",
            "TouchscreenHitbox_FindHitboxAtTouchNew", "TouchscreenHitbox_FindHitboxAtTouchHeld",
            "TouchscreenHitbox_TouchHeldIsIn", "TouchscreenHitbox_TouchNewIsIn" };
        for (int i = 0; i < 6; i++) probeTouch[i] = funcWatch.Find(touch[i]);
        probeFieldMap = funcWatch.Find("FieldMap_Main");
        probeEvolution = funcWatch.Find("EvolutionScene_Task");
        probeLeaves = funcWatch.Find("Task_LeavesEffect");
        probeSaveWrite[0] = funcWatch.Find("HandleWriteSaveAsync_NormalData");
        probeSaveWrite[1] = funcWatch.Find("HandleWriteSaveAsync_PCBoxes");
        for (Gen4App& app : Gen4Apps())
        {
            app.any = funcWatch.Find(std::string("app:") + app.name);
            app.main = funcWatch.Find(std::string("app-main:") + app.name);
        }
        // (main.cpp: per application, the overlay that holds its code when no other application's code is there.)
        appOwnSection.assign(Gen4Apps().size(), -1);
        ownStreak.assign(Gen4Apps().size(), 0);
        for (size_t i = 0; i < Gen4Apps().size(); i++)
        {
            const Gen4App& a = Gen4Apps()[i];
            if (!strcmp(a.section, "main") || !strcmp(a.section, "field")) continue;
            unsigned sharing = 0;
            for (const Gen4App& b : Gen4Apps())
                if (!strcmp(b.section, a.section)) sharing++;
            if (sharing == 1) appOwnSection[i] = funcWatch.Find(std::string("section:") + a.section);
        }
        focus.Init();
    }

    // main.cpp's probes, applications and overlays (see there)
    unsigned rc_current_frame() const { return funcWatch.CurrentFrame(); }
    unsigned rc_probe_last_frame(int probe) const { return funcWatch.LastFrame(probe); }
    bool probeActive(int probe) const
    {
        unsigned last = rc_probe_last_frame(probe);
        return last && last + 3 >= rc_current_frame();
    }
    bool saveWriting() const
    {
        for (int probe : probeSaveWrite)
        {
            unsigned last = rc_probe_last_frame(probe);
            if (last && last + 8 >= rc_current_frame()) return true;
        }
        return false;
    }
    bool fieldActive() const
    {
        unsigned last = rc_probe_last_frame(probeFieldMap);
        return (last && last + 16 >= rc_current_frame()) || fieldHeldBySave || fieldHeldByFade;
    }
    bool appActive(const char* name) const
    {
        for (const Gen4App& app : Gen4Apps())
            if (!strcmp(app.name, name) && funcWatch.Ran(app.any, 6)) return true;
        const unsigned waitLast = rc_probe_last_frame(probeStartMenuWait);
        if (waitLast && waitLast + 3 >= rc_current_frame())
            for (size_t i = 0; i < Gen4Apps().size(); i++)
                if (!strcmp(Gen4Apps()[i].name, name) && appOwnSection[i] >= 0 && ownStreak[i] >= 8)
                    return true;
        return false;
    }
    bool sectionWithin(const char* name, unsigned frames) const
    {
        return funcWatch.Ran(std::string("section:") + name, frames);
    }
    bool sectionActive(const char* name) const { return sectionWithin(name, 3); }

    Scene gen4BattleInput(float viewWidth, const ScreenImage* screens)
    {
        Scene sc;
        sc.name = "battle";
        sc.items = { FullScreen(0) };
        sc.edgeFill = true;
        const uint32_t* b = screens[1].pixels;
        auto rgb = [&](int x, int y, int& r, int& g, int& bl) {
            uint32_t c = b[y * 256 + x];
            r = (c >> 16) & 0xFF; g = (c >> 8) & 0xFF; bl = c & 0xFF;
        };
        auto blue = [&](int x, int y) { int r, g, bl; rgb(x, y, r, g, bl); return bl > 150 && r < 110 && g > 90 && g < 200 && bl > r + 60; };
        auto red = [&](int x, int y) { int r, g, bl; rgb(x, y, r, g, bl); return r > 180 && g < 120 && bl < 120; };
        auto orange = [&](int x, int y) { int r, g, bl; rgb(x, y, r, g, bl); return r > 180 && g > 110 && g < 200 && bl < 110; };
        // A button's outline: dark grey (65), or mid grey (178, then 138) for the few frames a press
        // flashes the button white and then a pale tint. (Never the touch screen's background:
        // white, or light green in grass.)
        auto edge = [&](int x, int y) {
            int r, g, bl;
            rgb(x, y, r, g, bl);
            return std::max({ r, g, bl }) - std::min({ r, g, bl }) < 16 && r < 200;
        };
        auto lit = [&](int x, int y) { int r, g, bl; rgb(x, y, r, g, bl); return r > 160 && g > 160 && bl > 160; };
        auto megaFace = [&](int x, int y) {
            int r, g, bl;
            rgb(x, y, r, g, bl);
            return blue(x, y) || (bl > 230 && g > 190 && r > 100);
        };
        // (Platinum's first battle has FIGHT alone: no Bag, no running, no party yet.)
        // (Platinum: which panel the battle drew last, when known. Its "Use next Pokemon?" is a
        // red bar on top like the first battle's FIGHT, with RUN below it in neither colour.)
        const int ptPanel = pt.on ? pt.BattlePanel(funcWatch) : 0;
        // (Diamond and Pearl: the panel drawn last alone, their colours unchecked against these.)
        const bool dpShown = pt.dp && !ScreenBlank(screens[1].pixels);
        battleFightOnly = pt.dp ? dpShown && ptPanel == 2
                                : pt.on && (ptPanel == 0 || ptPanel == 2) &&
                                  red(128, 60) && !orange(40, 160) && !blue(128, 166) && !blue(40, 166);
        // HeartGold and SoulSilver flash a pressed command button white then a pale tint for ~6
        // frames while the other buttons stay in their normal colours. Recognising that press
        // flash keeps the command strip alive right up to the panel swap instead of blinking to
        // an empty strip.
        const bool fightFlash = !pt.on && !red(128, 60) && lit(128, 60) && edge(128, 40);
        const bool bagFlash = !pt.on && !orange(40, 160) && lit(40, 160) && edge(40, 145);
        const bool runFlash = !pt.on && !blue(128, 166) && (lit(128, 166) || megaFace(128, 166)) && edge(128, 153);
        const int hgCmdNorm = (red(128, 60) ? 1 : 0) + (orange(40, 160) ? 1 : 0) + (blue(128, 166) ? 1 : 0);
        const bool hgCmd = !pt.on && hgCmdNorm >= 2 && (red(128, 60) || fightFlash) &&
                           (orange(40, 160) || bagFlash) && (blue(128, 166) || runFlash);
        const bool cmd = pt.dp ? (dpShown && ptPanel == 1) || battleFightOnly
                               : pt.on ? ((red(128, 60) && orange(40, 160) && blue(128, 166) && ptPanel != 4) || battleFightOnly)
                                       : hgCmd;
        // HG-Engine (Heartfelt Gold and the other HeartGold and SoulSilver hacks built on it): when
        // the Pokemon can Mega Evolve, the move list's CANCEL bar is shorter (it ends at x 174) and
        // a button with the Mega Evolution symbol takes the rest of its row (x 177-246, y 153-191;
        // touched at x 176-247, y 152-191). It is CANCEL's blue, but its middle, where (216, 166)
        // was read, is the symbol (a sprite, in greys): the move list was not recognised and the
        // whole touch screen was pasted over the battle instead (battle-menu). For a few frames
        // after a press the button flashes white, then pale blue, while the move list stays up.
        // Between the two buttons are their outlines (edge), CANCEL's at x 173-174 and the
        // button's at 177-178, round two pixels of the touch screen's background (x 175-176):
        // those outlines tell this row from a whole CANCEL bar, blue there (or flashing white or
        // pale blue, never grey). (The background itself did not: light green in grass, it is
        // white in a building's battles, the Gyms' among them, the white the button flashes, so
        // the move list went unrecognised there.)
        auto bar = [&](int x) { return blue(x, 166) && (pt.on || edge(x, 153)); };
        auto barFlash = [&](int x) { return !pt.on && (blue(x, 166) || megaFace(x, 166) || lit(x, 166)) && edge(x, 153); };
        const bool megaButton = !pt.on && (blue(40, 166) || barFlash(40)) && (blue(128, 166) || barFlash(128)) &&
                                edge(174, 166) && edge(177, 166) && megaFace(186, 166) && megaFace(238, 166);
        // (HeartGold and SoulSilver: a button along the bottom, the move list's CANCEL bar or the commands' RUN, has
        // its outline across row 153, above its blue (dark grey, or mid grey while a press flashes it). The touch
        // screen's own background can be that blue too: in the Elite Four's Will's room it is blue all over
        // (65, 121, 154), and between the choices, with no buttons on it, it was taken for the move's targets and
        // shown whole beside the battle the whole time, and for the move list before that.)
        // A move's targets in a double battle (HeartGold, SoulSilver and the hacks built on them, as Heartfelt
        // Gold): the same CANCEL bar along the bottom as the move list, over buttons of one colour (the
        // Pokémon: the other side's orange, those the move cannot reach grey) where a move's button is white
        // where its name is. It was taken for the move list, and the strip showed those buttons cut and one of
        // them as chosen, a move that hits both of the other side's Pokémon among them. It is shown whole, as a
        // card (battle-menu, below). (The first button's name area, left of the name and above and below its
        // letters, is read: the background above the button is the room's own colour, white in a building, blue in
        // Will's room, and was not a move's. A pressed button flashes white for a few frames.)
        auto light = [&](int x, int y) { int r, g, bl; rgb(x, y, r, g, bl); return r > 200 && g > 200 && bl > 200; };
        const bool moveFace = light(16, 34) && light(16, 46);
        const bool targets = !pt.on && !cmd && bar(40) && bar(128) && !moveFace;
        const bool cancelFlash = !pt.on && !cmd && moveFace && edge(16, 25) &&
                                 barFlash(40) && barFlash(128) && (barFlash(216) || megaButton) && !blue(128, 166);
        const bool moves = pt.dp ? dpShown && ptPanel == 3
                                 : !cmd && !targets && ptPanel != 4 &&
                                   ((bar(40) && bar(128) && (blue(216, 166) || megaButton)) || cancelFlash);
        battleMega = moves && megaButton;
        // The Yes / No panel (battle-yesno, below): red above blue. It is read above the labels,
        // whose letters can be where it was read before ("Switch Pokemon" has one at (128, 64): in
        // the Switch battle style that question went unrecognised, and the whole touch screen was
        // pasted over the battle). A press flashes its button white and then a pale tint for a few
        // frames, in a grey outline, the other unchanged.
        const bool yes = red(128, 50) || red(128, 64), no = blue(128, 124) || blue(128, 136);
        const bool yesNo = !pt.dp && !bar(128) && !orange(40, 160) &&
                           ((yes && no) || (yes && lit(128, 124) && edge(128, 112)) || (no && lit(128, 50) && edge(128, 40)));
        const bool idle = ScreenBlank(screens[1].pixels) || (!bar(128) && !red(128, 60) && !cmd && !moves);
        battleUnknown = (cmd || moves || idle || yesNo) ? 0 : battleUnknown + 1;
        // (Another of Platinum's panels, known for what it is: the touch screen shown at once.)
        if (ptPanel == 4 && !cmd && !moves && !ScreenBlank(screens[1].pixels)) battleUnknown = std::max(battleUnknown, 20);
        // Only hold the strip between commands and moves (FIGHT or B/CANCEL), never after BAG,
        // POKeMON, RUN, or choosing a move so battle messages and submenus appear immediately.
        if (pt.on)
        {
            if (cmd) battleStripUntil = frame + 20;
            else if (moves || idle) battleStripUntil = 0;
        }
        else
        {
            if (fightFlash || cancelFlash) battleStripUntil = frame + 18;
            else if (bagFlash || runFlash) battleStripUntil = 0;
            else if (cmd || moves) { /* keep any pending hold set by A on FIGHT or B on CANCEL */ }
            else if (ScreenBlank(screens[1].pixels)) battleStripUntil = 0;
        }
        const float L = 128 - viewWidth / 2;
        auto put = [&](int sx, int sy, int sw, int sh, float x, float y, float scale) {
            sc.items.push_back({ 1, sx, sy, sw, sh, x, y, scale, 0, 255, false });
        };
        if (cmd || moves || frame < battleStripUntil)
        {
            // (Neither: the panel without buttons, while the next ones slide in.)
            sc.name = cmd ? "battle-cmd" : moves ? "battle-moves" : "battle-strip";
            // The bottom band of the view (y 144-191, the message box's rows, below the
            // player's HP box which the wide battle moves to the right edge and which ends
            // at y 139) in two halves: the message box ("What will X do?") in the left half,
            // the buttons in the right half, so that the player's Pokemon and the message
            // stay in sight. The box is its left part (the text ends by x 146 with the
            // longest name) closed with a mirrored copy of its left edge; the buttons keep
            // the touch screen's arrangement: FIGHT above BAG, RUN and POKeMON; the four
            // moves two by two.
            const float bandY = 144, bandH = 48, viewL = 128 - viewWidth / 2, viewR = 128 + viewWidth / 2;
            // (Another language's message is longer: "¿Qué debería hacer CHIMCHAR?" ends near x 232, so
            // its box takes up to 60% of the view and the buttons the rest.)
            const bool translated = !DsHackProfiles::Find(gameCode) && BaseGameCode(gameCode) != gameCode;
            // A narrow view (4:3, 3:2: under 300 wide) has no room for the message beside the
            // buttons: the buttons take the whole band, the message (the question they answer)
            // left out. Both Pokemon and both HP boxes stay in sight, which the touch screen's
            // panel over the lower left covered there (GitHub #54, #67).
            // BATTLE BUTTONS: SUN AND MOON: the command buttons in Sun and Moon's proportions (1025
            // wide to 375 high) at the band's right end, the message box in the rest of it (on a
            // narrow view too, where there is room for it beside them).
            // (The message keeps at least 150, where the longest "What will ... do?" ends; the buttons
            // are made smaller to fit beside it, and where that leaves them under 80 wide the message
            // goes, as on STRIP's narrow view.)
            const bool sunMoon = cmd && SmButtons::S().on;
            const float smWant = (bandH - 6) * 1025.0f / 375;
            const int smRest = std::max(150, (int)(viewWidth - smWant - 18));
            const bool narrow = sunMoon ? viewWidth - smRest - 18 < 80 : viewWidth < 300;
            const int edgeW = narrow ? 0 : 10, half = (int)(viewWidth / 2) - edgeW;
            const int boxW = narrow ? 0 : sunMoon ? std::min(246, smRest)
                : std::min(246, translated ? std::max(half, std::min(240, (int)(viewWidth * 0.6f) - edgeW)) : half);
            if (!narrow)
            {
                sc.items.push_back({ 0, 0, 144, boxW, 48, viewL, bandY, 1.0f, 0, 255, false });
                Element boxEdge = { 0, 0, 144, edgeW, 48, viewL + boxW, bandY, 1.0f, 0, 255, false };
                boxEdge.flipX = true;
                sc.items.push_back(boxEdge);
            }
            const float panelX = viewL + boxW + edgeW, panelY = bandY, panelR = viewR, panelB = bandY + bandH;
            // (The margins leave room for the outlines, which are drawn outside each button: the
            // chosen one's red outline stays inside the half, clear of the scene above.)
            const bool hgssStyle = !pt.on;
            const float panelW = panelR - panelX, panelH = panelB - panelY, pad = hgssStyle ? 2.5f : 3.0f, gap = 4.0f;
            // (The band's own colour around the message box.)
            sc.items.push_back(FillRect(panelX, panelY, (int)std::ceil(panelW) + 1, (int)panelH, 0x202020));
            // Each button's outline is drawn around the item listed here for it (in the order
            // of battleSel).
            std::vector<size_t> outlined;
            struct BtnBox { float x, y, w, h; size_t backIdx; };
            std::vector<BtnBox> hgssBoxes;
            // The buttons fill the half: FIGHT, BAG and RUN from its left (after the message
            // box) and POKeMON to the right edge of the view, the chosen one's outline on it;
            // the moves the same width.
            const float innerX = panelX + pad, innerW = hgssStyle ? (panelW - 2 * pad) : (panelW - pad - 16 / 8.0f);
            const float rowH = (panelH - 2 * pad - gap) / 2, rowY = panelY + pad, row2Y = rowY + rowH + gap;
            auto fillBox = [&](float rx, float ry, float rw, float rh, uint32_t col, float radius = 0.0f) {
                Element e = FillRect(rx, ry, 1000, std::max(1, (int)std::lround(1000 * rh / rw)), col);
                e.scale = rw / 1000;
                e.borderRadius = radius;
                sc.items.push_back(e);
                return sc.items.size() - 1;
            };
            // A button cut from the touch screen (sx, sy, sw x sh) drawn dw wide and rowH
            // high: its label (lx0..lx1, everything that is not plain) stays as it is, and
            // the plain columns tileX..tileX+tileW (the button is one colour across there)
            // are repeated on both sides of it to fill the width. A dark rectangle under it
            // carries its outline.
            struct Cut { int sx, sy, sw, sh, lx0, lx1, tileX, tileW; };
            // (Beside the Mega Evolution button a move can have less room than its button: it is
            // drawn narrower to fit, rather than over its neighbours.)
            bool narrowToFit = false;
            // (FIGHT: its label is drawn in the middle of the button's width whatever the width; see below.)
            bool centreLabel = false;
            auto button = [&](const Cut& c, float dx, float dy, float dw, uint8_t drop) {
                auto rowColour = [&](int y) {
                    uint32_t flat = 0;
                    int bestN = 0;
                    for (int x = c.tileX; x < c.tileX + c.tileW; x++)
                    {
                        const uint32_t col = b[y * 256 + x] & 0xFFFFFF;
                        int n = 0;
                        for (int x2 = c.tileX; x2 < c.tileX + c.tileW; x2++)
                            if ((b[y * 256 + x2] & 0xFFFFFF) == col) n++;
                        if (n > bestN) { bestN = n; flat = col; }
                    }
                    return flat;
                };
                if (hgssStyle)
                {
                    // Authentic HGSS command button: dark charcoal rounded outer border (#383838),
                    // crisp white rounded inner bevel (#FBFBFB), glossy two-tone rounded face read
                    // live from the touch screen, and the crisp DS label centred on top.
                    const size_t bi = fillBox(dx, dy, dw, rowH, 0xFBFBFB, 2.2f);
                    sc.items[bi].border = true;
                    sc.items[bi].borderColor = 0x383838;
                    sc.items[bi].borderWidth = 8;
                    hgssBoxes.push_back({ dx, dy, dw, rowH, bi });
                    const float bevel = 0.6f;
                    const float ix = dx + bevel, iy = dy + bevel, iw = dw - 2 * bevel, ih = rowH - 2 * bevel;
                    const float r = 1.6f;
                    uint32_t flatRow[64];
                    const int rows = std::min(c.sh, 64);
                    for (int y = 0; y < rows; y++) flatRow[y] = rowColour(c.sy + y);
                    const uint32_t topCol = flatRow[std::min(1, rows - 1)];
                    const uint32_t botCol = flatRow[std::max(0, rows - 2)];
                    int hy0 = rows, hy1 = -1;
                    for (int y = 0; y < rows; y++)
                    {
                        if (flatRow[y] != topCol && hy0 == rows) hy0 = y;
                        if (flatRow[y] != botCol) hy1 = y;
                    }
                    fillBox(ix, iy, iw, ih, botCol, r);
                    if (topCol != botCol && hy0 < rows)
                    {
                        const float midY = std::clamp((float)hy0 / rows, 0.2f, 0.72f) * ih;
                        fillBox(ix, iy, iw, std::min(ih - r, midY + r + 0.5f), topCol, r);
                        const float rowStep = ih / rows;
                        for (int y = hy0; y <= std::min(hy1, rows - 1); y++)
                        {
                            const float ty = iy + y * rowStep;
                            if (ty < iy + r || ty + rowStep > iy + ih - r) continue;
                            fillBox(ix, ty, iw, rowStep + 0.35f, flatRow[y], 0.0f);
                        }
                    }
                    int lx0 = c.lx0, lx1 = c.lx1;
                    {
                        auto plain = [&](int x) {
                            for (int y = 0; y < rows; y++)
                                if ((b[(c.sy + y) * 256 + x] & 0xFFFFFF) != flatRow[y]) return false;
                            return true;
                        };
                        const int end = c.sx + c.sw;
                        int a = c.tileX + c.tileW;
                        while (a < end && plain(a)) a++;
                        int rr = end - 1;
                        while (rr > a && !plain(rr)) rr--;
                        int e = rr;
                        while (e > a && plain(e)) e--;
                        if (a < end && rr > a && e >= a && e < rr)
                        {
                            lx0 = std::min(lx0, a);
                            lx1 = std::max(lx1, e + 1);
                        }
                    }
                    const float scl = ih / c.sh;
                    const float maxW = iw - 2 * r;
                    const float lw = (lx1 - lx0) * scl;
                    put(lx0, c.sy, lx1 - lx0, c.sh, ix + (iw - std::min(lw, maxW)) / 2, iy, scl);
                    sc.items.back().drop = drop;
                    if (lw > maxW) sc.items.back().stretchX = maxW / lw;
                    // Invisible full-button touch area so clicking anywhere inside the button works.
                    Element touch = { 1, c.sx, c.sy, c.sw, c.sh, dx, dy, rowH / c.sh, 0, 0, false };
                    touch.stretchX = dw / c.sw / touch.scale;
                    sc.items.push_back(touch);
                    return;
                }
                const float scl = rowH / c.sh;
                // (Sized exactly, not to whole base pixels, so that the edges of buttons
                // above one another line up.)
                Element backing = FillRect(dx, dy, 1000, (int)std::lround(1000 * rowH / dw), 0x101218);
                backing.scale = dw / 1000;
                outlined.push_back(sc.items.size());
                sc.items.push_back(backing);
                auto piece = [&](int sx, int sw, float x) {
                    put(sx, c.sy, sw, c.sh, x, dy, scl);
                    sc.items.back().drop = drop;
                };
                // (A button narrower than its cut: beside the wider message box of a translated game, as
                // in Spanish Platinum, where FIGHT was drawn at its full width, over the buttons beside
                // it, its unshaded ends showing past its outline. It is drawn as a wide one is, its
                // colours across its width and its label in the middle, without the plain ends, the
                // label narrowed only if it is wider still.)
                const bool tight = dw < c.sw * scl - 0.5f;
                if (!centreLabel && dw <= c.sw * scl + 0.5f && (!tight || narrowToFit))
                {
                    piece(c.sx, c.sw, dx + (dw - c.sw * scl) / 2);
                    if (narrowToFit && dw < c.sw * scl)
                    {
                        sc.items.back().dx = dx;
                        sc.items.back().stretchX = dw / (c.sw * scl);
                    }
                    return;
                }
                // The label as drawn, in whatever language the game is: from the first column after
                // the plain ones that is not plain to the last before the plain columns at the right
                // end, measured on the button itself each time. The cuts were measured on one
                // language's labels; a wider label in another was split, its ends drawn at the ends
                // of the button. The cut's own range is kept as the least, so a label that fits it
                // is drawn as before.
                int lx0 = c.lx0, lx1 = c.lx1;
                {
                    uint32_t flatRow[64];
                    const int rows = std::min(c.sh, 64);
                    for (int y = 0; y < rows; y++) flatRow[y] = rowColour(c.sy + y);
                    auto plain = [&](int x) {
                        for (int y = 0; y < rows; y++)
                            if ((b[(c.sy + y) * 256 + x] & 0xFFFFFF) != flatRow[y]) return false;
                        return true;
                    };
                    const int end = c.sx + c.sw;
                    int a = c.tileX + c.tileW;
                    while (a < end && plain(a)) a++;
                    int r = end - 1;
                    while (r > a && !plain(r)) r--; // (past the right end's rounded edge)
                    int e = r;
                    while (e > a && plain(e)) e--;
                    if (a < end && r > a && e >= a && e < r)
                    {
                        lx0 = std::min(lx0, a);
                        lx1 = std::max(lx1, e + 1);
                    }
                }
                for (int y0 = c.sy; y0 < c.sy + c.sh;)
                {
                    const uint32_t col = rowColour(y0);
                    int y1 = y0 + 1;
                    while (y1 < c.sy + c.sh && rowColour(y1) == col) y1++;
                    const float top = (y0 - c.sy) * scl;
                    const float bottom = y1 < c.sy + c.sh ? (y1 - c.sy) * scl + 0.5f : rowH;
                    Element body = FillRect(dx, dy + top, 1000, (int)std::lround(1000 * (bottom - top) / dw), col);
                    body.scale = dw / 1000;
                    sc.items.push_back(body);
                    y0 = y1;
                }
                if (!centreLabel && !tight)
                {
                    piece(c.sx, lx0 - c.sx, dx);
                    piece(lx1, c.sx + c.sw - lx1, dx + dw - (c.sx + c.sw - lx1) * scl);
                }
                piece(lx0, lx1 - lx0, dx + (dw - (lx1 - lx0) * scl) / 2);
                if (tight && (lx1 - lx0) * scl > dw)
                {
                    sc.items.back().dx = dx;
                    sc.items.back().stretchX = dw / ((lx1 - lx0) * scl);
                }
            };
            if (cmd && SmButtons::S().on)
            {
                // BATTLE BUTTONS: SUN AND MOON (sm_buttons.h): FIGHT across the top, POKeMON, BAG
                // and RUN under it, in the room the buttons and the party take; each over its game
                // button (FIGHT's the whole upper part of the touch screen). Platinum's first battle:
                // FIGHT alone.
                static const int hgTouch[SmButtons::COUNT][4] = { { 30, 40, 196, 90 }, { 182, 151, 68, 34 }, { 6, 152, 66, 34 }, { 94, 158, 68, 34 } };
                static const int ptTouch[SmButtons::COUNT][4] = { { 39, 40, 178, 90 }, { 188, 154, 56, 33 }, { 12, 154, 56, 33 }, { 100, 162, 56, 30 } };
                // (Sun and Moon's proportions: lower, in the band's middle, where the room is narrower.)
                const float bandRoom = 2 * rowH + gap, smWide = std::min(innerW, bandRoom * 1025.0f / 375), smH = smWide * 375 / 1025;
                SmButtons::Draw(sc, innerX + innerW - smWide, rowY + (bandRoom - smH) / 2, smWide, smH, pt.on ? ptTouch : hgTouch, battleFightOnly);
            }
            else if (cmd)
            {
                // FIGHT above BAG and RUN, as wide as the two; the party beside it, above
                // POKeMON. Each button is the coloured inside of the touch screen's button
                // with its label, cut to the same height (the buttons are one colour across,
                // apart from the label).
                static const Cut cuts[4] = { { 30, 60, 196, 34, 80, 147, 33, 4 }, { 6, 152, 66, 34, 30, 51, 9, 4 },
                                             { 182, 151, 68, 34, 192, 241, 185, 4 }, { 94, 158, 68, 34, 118, 139, 97, 4 } };
                // (Platinum's buttons are shaded towards their edges: their flat insides only. The
                // label is all of it but the plain columns at each end, as "BOLSA" and "HUIR" in
                // Spanish Diamond are wider than "BAG" and "RUN" and were split across the button.)
                static const Cut ptCuts[4] = { { 39, 64, 178, 34, 54, 202, 50, 4 }, { 12, 154, 56, 33, 18, 62, 14, 4 },
                                               { 188, 154, 56, 33, 192, 240, 188, 4 }, { 100, 162, 56, 30, 106, 150, 102, 4 } };
                const Cut* cut = pt.on ? ptCuts : cuts;
                const float cellW = (innerW - 2 * gap) / 3;
                // FIGHT's label, the Pokemon's icon and the word, in the middle of the button. The
                // game puts the word in the middle of its tall button and the icon left of it, so
                // the two together are left of the middle and above it: cut to the strip's height
                // the label stood left of centre and against the top edge, which the outline round
                // the chosen button made plain. The cut's rows are centred on the label (wherever
                // the icon reaches: everything on the button that is not its colour of that row)
                // and the label is drawn in the middle of the button's width, over its colours.
                Cut fight = cut[0];
                if (!pt.on)
                {
                    int x0 = 256, x1 = -1, y0 = 192, y1 = -1;
                    for (int y = 48; y < 121; y++)
                    {
                        const uint32_t face = b[y * 256 + 40] & 0xFFFFFF;
                        for (int x = 41; x < 216; x++)
                            if ((b[y * 256 + x] & 0xFFFFFF) != face)
                            {
                                x0 = std::min(x0, x);
                                x1 = std::max(x1, x);
                                y0 = std::min(y0, y);
                                y1 = std::max(y1, y);
                            }
                    }
                    if (x1 >= x0 && x1 - x0 < 140 && y1 - y0 < fight.sh - 2)
                    {
                        fight.lx0 = x0 - 2;
                        fight.lx1 = x1 + 3;
                        fight.sy = std::clamp((y0 + y1 + 1) / 2 - fight.sh / 2, 45, 124 - fight.sh);
                    }
                    centreLabel = true;
                }
                button(fight, innerX, rowY, 2 * cellW + gap, 0);                            // FIGHT
                centreLabel = false;
                if (!battleFightOnly)
                {
                    button(cut[1], innerX, row2Y, cellW, 0);                                    // BAG
                    button(cut[2], innerX + 2 * (cellW + gap), row2Y, innerW - 2 * (cellW + gap), 0); // POKeMON
                    button(cut[3], innerX + cellW + gap, row2Y, cellW, 0);                      // RUN
                }
                // The party: the balls on the touch screen's top row (a ball for each
                // Pokemon, a grey dot for an empty place; sprites, taken without their
                // background), three over three with room between them. Each is cut on its
                // own, 19 pixels apart from x 3 (both games; cutting three at a time put the
                // second three a pixel off and clipped their tops; the outer pixel all round is
                // left out, part of the outline anyway), and drawn without its dark
                // outline (0x383030 in Platinum, 0x414141 in SoulSilver), which showed as a
                // grey ring on the panel: the panel shows through it instead.
                const float partyX = innerX + 2 * (cellW + gap), partyW = innerW - 2 * (cellW + gap);
                const uint8_t drop = LAYER_BG0 | LAYER_BG1 | LAYER_BG2 | LAYER_BG3 | LAYER_BACKDROP;
                // (The ball of the Pokemon whose turn it is rocks from side to side, up to 4 pixels
                // out of its place: cut to its place alone, it lost that side. The cut takes the
                // columns between it and the next ball while the ball is in them. In HGSS
                // the whole animation fits in rows 5–21. The game's Fight cursor is also a
                // sprite and can reach row 22, directly below the first ball.)
                auto putBall = [&](int i, int size, float x, float y, float scale) {
                    const uint8_t* fl = screens[1].flags;
                    const int x0 = 4 + 19 * i, gapW = 19 - size;
                    const int rowPad = hgssStyle ? 0 : 2;
                    auto column = [&](int cx) {
                        if (!fl || cx < 0 || cx > 255) return false;
                        for (int cy = 5 - rowPad; cy < 5 + size + rowPad; cy++)
                            if (LayerClass(fl[cy * 256 + cx]) == LAYER_OBJ) return true;
                        return false;
                    };
                    // (Moved right: its first column is empty. Moved left: its last one.)
                    auto movedRight = [&](int k) { return k >= 0 && k < 6 && !column(4 + 19 * k) && column(4 + 19 * k + size); };
                    auto movedLeft = [&](int k) { return k >= 0 && k < 6 && !column(4 + 19 * k + size - 1) && column(4 + 19 * k - 1); };
                    int left = 0, right = 0;
                    if (movedLeft(i) && !movedRight(i - 1))
                        while (left < gapW && column(x0 - left - 1)) left++;
                    if (movedRight(i))
                        while (right < gapW && column(x0 + size + right)) right++;
                    const int rows = left || right ? rowPad : 0;
                    put(x0 - left, 5 - rows, size + left + right, size + 2 * rows, x - left * scale, y - rows * scale, scale);
                };
                const float ball = 17, ballGapX = 4, ballGapY = 4; // (source pixels)
                const float ps = std::min(partyW / (3 * ball + 2 * ballGapX), (rowH - 1) / (2 * ball + ballGapY));
                const float px = partyX + (partyW - (3 * ball + 2 * ballGapX) * ps) / 2;
                const float py = rowY + (rowH - (2 * ball + ballGapY) * ps) / 2;
                for (int i = 0; i < 6; i++)
                {
                    putBall(i, (int)ball, px + (i % 3) * (ball + ballGapX) * ps, py + (i / 3) * (ball + ballGapY) * ps, ps);
                    sc.items.back().drop = drop;
                    sc.items.back().keys[0] = 0x383030;
                    sc.items.back().keys[1] = 0x414141;
                }
            }
            else if (moves)
            {
                // The four moves two by two, each its button's rows 9-46 of 54 (name, type
                // and PP, between the frame's rounded corners), widened with the plain
                // columns just inside its sides. There is no room for the CANCEL bar; B
                // cancels.
                // HG-Engine's Mega Evolution button, where the touch screen has it (see
                // megaButton above), is the panel's right end, as tall as both rows, as it is
                // the right end of the touch screen's bottom row: the moves keep the room their
                // buttons need (at 16:9) and the button the rest, from 26 to 40 wide (where that
                // leaves the moves less than their buttons' width, at 16:10, they are narrowed).
                const float natural = 126 * rowH / 38;
                const float megaW = battleMega ? std::clamp(innerW - 2 * natural - 3 * gap, 26.0f, 40.0f) : 0;
                const float movesW = battleMega ? innerW - megaW - gap : innerW;
                const float cellW = (movesW - gap) / 2;
                static const int slotX[4] = { 1, 129, 1, 129 }, slotY[4] = { 25, 25, 89, 89 };
                narrowToFit = battleMega;
                for (int i = 0; i < 4; i++)
                {
                    const float mx = innerX + (i & 1) * (cellW + gap);
                    const float my = (i >> 1) ? row2Y : rowY;
                    const float mw = (i & 1) ? movesW - cellW - gap : cellW;
                    if (hgssStyle)
                    {
                        // Authentic HGSS move card: dark charcoal outer frame (#303030), crisp
                        // white inner bevel (#FBFBFB), full 4-sided two-tone type-colored border
                        // sampled live from the touch screen, luminous inner highlight rim, white
                        // upper / warm-cream lower card face, and full unclipped move name/type/PP.
                        const int sx = slotX[i], sy = slotY[i];
                        const size_t bi = fillBox(mx, my, mw, rowH, 0xFBFBFB, 2.2f);
                        sc.items[bi].border = true;
                        sc.items[bi].borderColor = 0x303030;
                        sc.items[bi].borderWidth = 8;
                        hgssBoxes.push_back({ mx, my, mw, rowH, bi });
                        const float bevel = 0.6f;
                        const float ix = mx + bevel, iy = my + bevel, iw = mw - 2 * bevel, ih = rowH - 2 * bevel;
                        const uint32_t topRim = b[(sy + 4) * 256 + (sx + 64)] & 0xFFFFFF;
                        const uint32_t hiRim = b[(sy + 5) * 256 + (sx + 64)] & 0xFFFFFF;
                        const uint32_t botRim = b[(sy + 49) * 256 + (sx + 64)] & 0xFFFFFF;
                        fillBox(ix, iy, iw, ih, botRim, 1.6f);
                        if (topRim != botRim)
                        {
                            fillBox(ix, iy, iw, ih * 0.56f, topRim, 1.6f);
                            fillBox(ix, iy + ih * 0.44f, iw, ih * 0.10f, topRim, 0.0f);
                            fillBox(ix, iy + ih * 0.52f, iw, ih * 0.10f, botRim, 0.0f);
                        }
                        const float rimX = 2.5f, rimY = 1.45f;
                        const float bx = ix + rimX, by = iy + rimY, bw = iw - 2 * rimX, bh = ih - 2 * rimY;
                        uint32_t bodyRow[32];
                        for (int y = 0; y < 32; y++) bodyRow[y] = b[(sy + 12 + y) * 256 + (sx + 13)] & 0xFFFFFF;
                        const uint32_t topBody = bodyRow[0];
                        const uint32_t botBody = bodyRow[31];
                        const size_t faceIdx = fillBox(bx, by, bw, bh, botBody, 0.7f);
                        sc.items[faceIdx].border = true;
                        sc.items[faceIdx].borderColor = hiRim;
                        sc.items[faceIdx].borderWidth = 3;
                        if (topBody != botBody)
                        {
                            fillBox(bx, by, bw, bh * 0.52f, topBody, 0.7f);
                            const float rStep = bh / 32.0f;
                            for (int y = 12; y <= 18; y++)
                                fillBox(bx, by + y * rStep, bw, rStep + 0.3f, bodyRow[y], 0.0f);
                        }
                        // Move name + type badge + PP live in dy = 12..43 (32 px), dx = 13..112 (100 px).
                        const float scl = bh / 32.0f;
                        const float lw = 100 * scl;
                        const float availW = bw - 0.8f;
                        put(sx + 13, sy + 12, 100, 32, bx + (bw - std::min(lw, availW)) / 2, by, scl);
                        sc.items.back().drop = LAYER_BG2;
                        if (lw > availW) sc.items.back().stretchX = availW / lw;
                        Element touch = { 1, sx + 4, sy + 4, 118, 46, mx, my, rowH / 46.0f, 0, 0, false };
                        touch.stretchX = mw / 118.0f / touch.scale;
                        sc.items.push_back(touch);
                    }
                    else
                    {
                        // (Platinum's: the button inside its outline, its pale middle kept, the dark
                        // band just inside its sides repeated.)
                        const Cut c = Cut{ slotX[i] + 2, slotY[i] + 10, 122, 40, slotX[i] + 14, slotX[i] + 112, slotX[i] + 5, 4 };
                        button(c, mx, my, mw, LAYER_BG2);
                    }
                }
                narrowToFit = false;
                if (battleMega)
                {
                    // The Mega Evolution button (battleSel 4): its colours top to bottom over the
                    // height of the cell (a plain column of its inside, x 185, y 157-191: blue,
                    // darker towards the bottom, as the moves are; white, then pale blue, for a
                    // moment after it is pressed), with its symbol in the middle. The symbol is a
                    // sprite (x 204-221, y 164-181, its outline included), taken without the button
                    // under it; pressing the button changes it to the coloured one that says the
                    // Pokemon will Mega Evolve.
                    const float mx = innerX + movesW + gap, mw = innerX + innerW - mx, my = rowY, mh = 2 * rowH + gap;
                    const size_t bi = fillBox(mx, my, mw, mh, 0xFBFBFB, 2.2f);
                    sc.items[bi].border = true;
                    sc.items[bi].borderColor = 0x303030;
                    sc.items[bi].borderWidth = 8;
                    hgssBoxes.push_back({ mx, my, mw, mh, bi });
                    const float bevel = 0.6f;
                    const float ix = mx + bevel, iy = my + bevel, iw = mw - 2 * bevel, ih = mh - 2 * bevel;
                    const int top = 157, bottom = 192, colX = 185;
                    const uint32_t topCol = b[top * 256 + colX] & 0xFFFFFF;
                    const uint32_t botCol = b[(bottom - 1) * 256 + colX] & 0xFFFFFF;
                    fillBox(ix, iy, iw, ih, botCol, 1.6f);
                    if (topCol != botCol)
                        fillBox(ix, iy, iw, ih * 0.54f, topCol, 1.6f);
                    const float k = ih / (bottom - top);
                    for (int y0 = top; y0 < bottom;)
                    {
                        const uint32_t col = b[y0 * 256 + colX] & 0xFFFFFF;
                        int y1 = y0 + 1;
                        while (y1 < bottom && (b[y1 * 256 + colX] & 0xFFFFFF) == col) y1++;
                        const float t = (y0 - top) * k, end = y1 < bottom ? (y1 - top) * k + 0.5f : ih;
                        if (t >= 1.6f && end <= ih - 1.6f)
                            fillBox(ix, iy + t, iw, end - t, col, 0.0f);
                        y0 = y1;
                    }
                    // (Touched anywhere in the cell: the button's inside, x 181-242, y 157-191,
                    // laid over it and not drawn, so a click beside the symbol presses it too.)
                    Element touch = { 1, 181, 157, 62, 35, mx, my, mh / 35, 0, 0, false };
                    touch.stretchX = mw / 62 / touch.scale;
                    sc.items.push_back(touch);
                    const float s = std::min({ (mw - 6) / 22, (mh - 6) / 22, 1.5f });
                    put(202, 162, 22, 22, mx + (mw - 22 * s) / 2, my + (mh - 22 * s) / 2, s);
                    sc.items.back().drop = LAYER_BG0 | LAYER_BG1 | LAYER_BG2 | LAYER_BG3 | LAYER_BACKDROP;
                }
            }
            else if (hgssStyle)
            {
                // Brief 2-frame tile swap between moves and commands: show a subtle framed tray
                // matching the message box so the right half stays calm while the message box stays fixed.
                const size_t ti = fillBox(innerX, rowY, innerW, 2 * rowH + gap, 0x26282A, 2.2f);
                sc.items[ti].border = true;
                sc.items[ti].borderColor = 0x494141;
                sc.items[ti].borderWidth = 6;
            }
            if (hgssStyle && !hgssBoxes.empty())
            {
                // Authentic HGSS selection: keep unselected buttons vibrant and legible (only a
                // very gentle shade), brighten the selected button's white bevel, and draw HGSS's
                // signature red-and-white corner L-brackets around the chosen button.
                for (size_t k = 0; k < hgssBoxes.size(); k++)
                {
                    const auto& bx = hgssBoxes[k];
                    const bool chosen = (int)k == battleSel;
                    sc.items[bx.backIdx].keys[0] = chosen ? 0xFFFFFF : 0xDCDCDC;
                    sc.items[bx.backIdx].borderColor = chosen ? 0x242424 : 0x383838;
                    if (!chosen)
                    {
                        const size_t si = fillBox(bx.x, bx.y, bx.w, bx.h, 0x000000, 2.2f);
                        sc.items[si].alpha = 28;
                    }
                }
                if (battleSel >= 0 && (size_t)battleSel < hgssBoxes.size())
                {
                    const auto& bx = hgssBoxes[(size_t)battleSel];
                    const float out = 0.8f, armX = 5.5f, armY = 4.3f, thick = 1.25f, rim = 0.5f;
                    const float x0 = bx.x - out, y0 = bx.y - out;
                    const float x1 = bx.x + bx.w + out, y1 = bx.y + bx.h + out;
                    auto corner = [&](float cx, float cy, float sx, float sy) {
                        const float hx = sx > 0 ? cx : cx - armX;
                        const float hy = sy > 0 ? cy : cy - thick;
                        const float vx = sx > 0 ? cx : cx - thick;
                        const float vy = sy > 0 ? cy : cy - armY;
                        fillBox(hx - rim, hy - rim, armX + 2 * rim, thick + 2 * rim, 0xFFFFFF, 0.0f);
                        fillBox(vx - rim, vy - rim, thick + 2 * rim, armY + 2 * rim, 0xFFFFFF, 0.0f);
                        fillBox(hx, hy, armX, thick, 0xF82828, 0.0f);
                        fillBox(vx, vy, thick, armY, 0xF82828, 0.0f);
                    };
                    corner(x0, y0, +1, +1);
                    corner(x1, y0, -1, +1);
                    corner(x0, y1, +1, -1);
                    corner(x1, y1, -1, -1);
                }
            }
            else
            {
                // The chosen button is outlined in white and the others are shaded, so that the
                // choice shows at a glance on any of the buttons (a red outline was lost around the
                // red FIGHT button, and a thin one was hard to see on a TV). (The game's own cursor
                // is not used by the panel; the keys that would bring up its red corners do not
                // reach the game.)
                std::vector<Element> shades;
                for (size_t k = 0; k < outlined.size(); k++)
                {
                    const bool chosen = (int)k == battleSel;
                    Element& el = sc.items[outlined[k]];
                    el.border = true;
                    el.borderColor = chosen ? 0xFFFFFF : 0x101218;
                    // (Outlines are drawn outside the buttons: 2 base pixels fits in the gap of 4
                    // between buttons and the panel's margins.)
                    el.borderWidth = chosen ? 16 : 6;
                    if (!chosen)
                    {
                        // (A translucent black over the whole button, its backing's size: the
                        // pieces themselves overlap, and made translucent they would show stripes.)
                        Element shade = el;
                        shade.border = false;
                        shade.keys[0] = 0x000000;
                        shade.alpha = 120;
                        shades.push_back(shade);
                    }
                }
                sc.items.insert(sc.items.end(), shades.begin(), shades.end());
            }
        }
        else if (yesNo)
        {
            // The Yes / No panel ("Would you like to give a nickname?" after a catch, "Make it
            // forget another move?", and in the Switch battle style "Will you switch your
            // Pokemon?" before the other trainer's next comes out): only the two buttons, so the
            // Pokemon and the message stay in sight (the whole touch screen pasted at the lower
            // left covered them).
            sc.name = "battle-yesno";
            const float viewR = 128 + viewWidth / 2;
            const float scale = viewWidth < 300 ? 0.4f : 0.5f, gap = 4;
            // HeartGold and SoulSilver draw each button within x 8-247 (y 40-95 and 112-167),
            // its outline rounded at the corners, and the game's cursor (red corners) inside
            // that box too. Each is cut along it, the touch screen's background where the
            // outline rounds off not drawn (cut wider, with a dark frame drawn round them, each
            // had a band of the background round it: white in a building, light green in grass).
            const bool fitted = edge(8, 64) && edge(247, 64) && edge(128, 40) && edge(128, 167) &&
                                !edge(4, 64) && !edge(128, 37);
            if (fitted)
            {
                // Laid out as the commands are (battle-cmd, and as Black and White lay out their
                // own questions): in the band of the view below the battle (y 144-191, the message
                // box's rows), so that nothing of the battle is covered (above the message box
                // they covered the player's HP box). The two buttons are one above the other at
                // the band's right end, made smaller as they are (the game's cursor and a press's
                // flash with them), and the message box has the rest: its left part, closed with
                // a mirrored copy of its left edge. The box goes to x 206 at most: in these
                // questions the game draws two small boxes in the buttons' colours beyond that
                // (x 210-226), and its lines end before them.
                const float bandY = 144, bandH = 48, viewL = 128 - viewWidth / 2;
                const float s = 20.5f / 56, bw = 240 * s, bh = 56 * s, rowGap = 2, pad = 3;
                const int edgeW = 10;
                const float room = viewWidth - (bw + 2 * pad) - edgeW;
                // (The text's last column, its dark letters in the box's two lines. A line longer
                // than the room beside the buttons, on a narrow view, has the box drawn smaller to
                // fit rather than cut.)
                const uint32_t* t = screens[0].pixels;
                int textR = 0;
                for (int y = 150; y < 187; y++)
                    for (int x = 206; x > textR; x--)
                    {
                        const uint32_t c = t[y * 256 + x];
                        if (std::max({ (c >> 16) & 0xFF, (c >> 8) & 0xFF, c & 0xFF }) < 140)
                        {
                            textR = x;
                            break;
                        }
                    }
                const float need = (float)std::max(textR + 6, 120);
                const float boxScale = need > room ? room / need : 1.0f;
                const int boxW = (int)std::min(206.0f, need > room ? need : room);
                const float boxY = bandY + bandH * (1 - boxScale) / 2;
                // (The band's own colour round the box and the buttons, as round the commands.)
                sc.items.push_back(FillRect(viewL, bandY, (int)std::ceil(viewWidth) + 1, (int)bandH, 0x202020));
                sc.items.push_back({ 0, 0, 144, boxW, 48, viewL, boxY, boxScale, 0, 255, false });
                // (On a wide view the box would end short of the buttons: a plain column of it,
                // after the text and before those small boxes, is drawn wider to reach them.)
                float boxR = viewL + boxW * boxScale;
                if (boxScale == 1.0f && room > boxW + 0.5f && textR < 200)
                {
                    Element fill = { 0, 202, 144, 2, 48, boxR, boxY, 1.0f, 0, 255, false };
                    fill.stretchX = (room - boxW) / 2;
                    sc.items.push_back(fill);
                    boxR = viewL + room;
                }
                Element boxEdge = { 0, 0, 144, edgeW, 48, boxR, boxY, boxScale, 0, 255, false };
                boxEdge.flipX = true;
                sc.items.push_back(boxEdge);
                const float x = viewR - pad - bw, y1 = bandY + (bandH - 2 * bh - rowGap) / 2;
                put(8, 40, 240, 56, x, y1, s);
                put(8, 112, 240, 56, x, y1 + bh + rowGap, s);
                for (size_t k = sc.items.size() - 2; k < sc.items.size(); k++)
                {
                    // (The background as left of the buttons. Only within 2 pixels of the cut:
                    // the outline's light inner line, 2 pixels in, is the same white.)
                    sc.items[k].keys[0] = b[64 * 256 + 4] & 0xFFFFFF;
                    sc.items[k].keyTolerance = 24;
                    sc.items[k].keyRing = 2;
                }
            }
            else
            {
                const float w = 244 * scale, h = 60 * scale, x = viewR - w - 4, y1 = 144 - 2 * h - gap - 4;
                put(6, 35, 244, 60, x, y1, scale);
                put(6, 107, 244, 60, x, y1 + h + gap, scale);
                for (size_t k = sc.items.size() - 2; k < sc.items.size(); k++) sc.items[k].border = true;
            }
        }
        else if (viewWidth < 300 || battleUnknown >= 20 || targets)
        {
            sc.name = "battle-menu";
            float scale = std::min((126 - L) / 256, 98.0f / 192);
            sc.items.push_back({ 1, 0, 0, 256, 192, L + 1, 144 - 192 * scale, scale, 0, 255, false });
            sc.items.back().border = !ScreenBlank(screens[1].pixels);
        }
        return sc;
    }

    bool gen4BattleIdleBlind(const ScreenImage* screens)
    {
        if (probeBattleInput >= 0 && rc_probe_last_frame(probeBattleInput)) return false;
        if (!screens || !screens[1].pixels) return false;
        const uint32_t* b = screens[1].pixels;
        auto close = [&](int x, int y, int r, int g, int bl) {
            const uint32_t c = b[y * 256 + x];
            return std::abs((int)((c >> 16) & 0xFF) - r) < 16 && std::abs((int)((c >> 8) & 0xFF) - g) < 16 && std::abs((int)(c & 0xFF) - bl) < 16;
        };
        return close(10, 10, 130, 219, 130) && close(245, 180, 130, 219, 130) && close(128, 60, 251, 211, 170) &&
               close(128, 130, 235, 251, 211) && close(80, 96, 211, 219, 195) && close(176, 96, 211, 219, 195);
    }

    bool gen4BattleBlind(float viewWidth, const ScreenImage* screens, Scene& out)
    {
        if (probeBattleInput >= 0 && rc_probe_last_frame(probeBattleInput)) return false;
        if (!screens || !screens[1].pixels || ScreenBlank(screens[1].pixels)) return false;
        const uint32_t* b = screens[1].pixels;
        auto rgb = [&](int x, int y, int& r, int& g, int& bl) {
            uint32_t c = b[y * 256 + x];
            r = (c >> 16) & 0xFF; g = (c >> 8) & 0xFF; bl = c & 0xFF;
        };
        int r, g, bl;
        rgb(128, 60, r, g, bl);
        const bool fight = r > 180 && g < 120 && bl < 120;
        rgb(40, 160, r, g, bl);
        const bool bag = r > 180 && g > 110 && g < 200 && bl < 110;
        rgb(128, 166, r, g, bl);
        const bool party = bl > 150 && r < 110 && g > 90 && g < 200 && bl > r + 60;
        if (!(fight && bag && party) && frame >= battleBlindUntil) return false;
        Scene s = gen4BattleInput(viewWidth, screens);
        const std::string name = s.name;
        if (name != "battle-cmd" && name != "battle-moves" && name != "battle-strip") return false;
        battleBlindUntil = frame + 20;
        out = s;
        return true;
    }

    Scene Pick(bool cursorInUse, float viewWidth, const ScreenImage* screens)
    {
        Scene sc;
        dexShown = 0;
        auto only = [&](const char* name, int screen) {
            sc.name = name;
            sc.items = { FullScreen(screen) };
        };
        if (singleView())
        {
            // The game has put everything on the visible screen: the world is widened on a wide
            // view, a battle's edges are continued, and any other screen's bars take its colours.
            only("single", 0);
            if (sectionActive("OVY_12"))
            {
                sc.name = "battle";
                // The bag and party screens are 4:3 pages: no scene to continue past their edges.
                sc.edgeFill = viewWidth >= 300 && !singleScreenFlag[3];
                // The ROM says which command panel is up (1 main, 2 fight only, 4 moves) and what
                // is chosen. On a wide view they stand as a strip along the bottom, as in the
                // recomp of the original game, with the scene above left alone.
                const int menu = singleScreenFlag[1], sel = singleScreenFlag[2];
                if (menu != stripPubMenu || sel != stripPubSel) { stripPubMenu = menu; stripPubSel = sel; stripSel = sel; }
                // Same moves as the ROM's main menu: left/right along the row, up/down between rows of 2.
                if (menu == 1 || menu == 2)
                    for (char k : stripNav)
                        stripSel = k == 'L' ? std::max(0, stripSel - 1) : k == 'R' ? std::min(3, stripSel + 1)
                                 : k == 'U' ? (stripSel >= 2 ? stripSel - 2 : stripSel)
                                            : (stripSel < 2 ? stripSel + 2 : stripSel);
                stripNav.clear();
                const int shown = (menu == 1 || menu == 2) ? stripSel : sel;
                if (viewWidth >= 300 && (menu == 1 || menu == 2 || menu == 4))
                {
                    const float L = 128 - viewWidth / 2;
                    sc.name = menu == 4 ? "battle-moves" : "battle-cmd";
                    sc.items.push_back(FillRect(L, 137, (int)viewWidth + 1, 55, 0x20242C));
                    sc.items.push_back(FillRect(L, 137, (int)viewWidth + 1, 1, 0x5A6270));
                    Element label = { 0, 16, 153, 62, 16, L + 4.5f, 139.5f, 1.0f, 0, 255, false };
                    Element label2 = { 0, 16, 169, 80, 16, L + 64.5f, 139.5f, 1.0f, 0, 255, false };
                    if (menu != 4) {
                        sc.items.push_back(FillRect(L + 4, 139, 141, 16, 0xFFFFFF));
                        sc.items.push_back(label);
                        sc.items.push_back(label2);
                    }
                    const size_t firstButton = sc.items.size();
                    const float gap = 6;
                    const bool moves = menu == 4;
                    const int bw = moves ? 78 : 50, bh = moves ? 22 : 18;
                    const float sb = std::min(33.0f / bh, (viewWidth - 8 - 3 * gap) / (4 * bw));
                    float x = 128 - (4 * bw * sb + 3 * gap) / 2;
                    const float y = 156.5f + (33 - bh * sb) / 2;
                    for (int i = 0; i < 4; i++)
                    {
                        const int sx = moves ? 5 + (i & 1) * 80 : 133 + (i & 1) * 52;
                        const int sy = moves ? 141 + (i >> 1) * 24 : 149 + (i >> 1) * 20;
                        Element b = { 0, sx, sy, bw, bh, x, y, sb, 0, 255, false };
                        b.border = true;
                        b.borderColor = i == shown ? 0xF04040 : 0x101218;
                        b.borderWidth = i == shown ? 16 : 6;
                        sc.items.push_back(b);
                        x += bw * sb + gap;
                    }
                    (void)firstButton;
                }
            }
            else
            {
                if (sectionActive("field")) singleFieldFrame = rc_current_frame();
                sc.wide = viewWidth > 256.5f && (fieldActive() || (singleFieldFrame && rc_current_frame() - singleFieldFrame < 20));
                if (sc.wide && screens) sc.weatherObj = MergedParticleWeather(screens[0]);
                if (sc.wide && probeActive(probeLeaves)) sc.weatherRepeat = LAYER_BG2 | LAYER_BG3; // (as below)
            }
            return sc;
        }
        auto startMenu = [&]() {
            // (SAVE chosen: its screen, the saved game's orange card, is up on the touch screen
            // while the start menu's task still runs, for a second or two before the save's own
            // functions do: that screen whole, not cut to the menu's panel.)
            if (screens && screens[1].pixels)
            {
                auto orange = [&](int x, int y) {
                    const uint32_t c = screens[1].pixels[y * 256 + x];
                    const int r = (c >> 16) & 0xFF, g = (c >> 8) & 0xFF, b = c & 0xFF;
                    return r > 200 && g > 100 && g < 190 && b < 110;
                };
                if (orange(40, 20) && orange(20, 60) && orange(236, 20))
                {
                    only("save", 1);
                    return;
                }
            }
            only("start-menu", 0);
            // (Not while the touch screen is black, the menu closing into an application or
            // the save: it was a black box over the world for a few frames.)
            if (screens && screens[1].pixels && ScreenBlank(screens[1].pixels)) return;
            // On a wide view the panel stands at the right edge, mostly beside the overworld.
            // On the touch screen the panel is x 3-164, y 0-187: a grey frame two pixels wide at
            // its sides and foot, rounded at the foot's corners, round a dark green edge, with the
            // screen's background beside and below it. It is cut inside the frame (x 5-162, y 0-185),
            // the outline standing in for the frame all round, on a backing of the edge's colour
            // that squares off the corners (the frame's grey in them left out): no background
            // under the panel and the same edge on all four sides.
            const uint32_t* tb = screens && screens[1].pixels ? screens[1].pixels : nullptr;
            const uint32_t edge = tb ? (tb[100 * 256 + 5] & 0xFFFFFF) : 0x188241;
            const uint32_t frame = tb ? (tb[100 * 256 + 3] & 0xFFFFFF) : 0x494949;
            const int px0 = 5, pw = 158, ph = 186;
            // Flush with the view's right edge. With the Running Shoes button (a bar as wide as the
            // panel under it, its key and state under that: see shoesPix) the two stand as one
            // column in the middle of the view's height, a little smaller to fit.
            const float menuScale = shoesSeen || viewWidth < 300 ? 0.75f : 0.8f;
            const float menuX = 128 + viewWidth / 2 - pw * menuScale;
            const float below = shoesSeen ? SHOES_GAP + (SHOES_H - 4) * menuScale + SHOES_LABEL : 0;
            const float menuY = (192 - ph * menuScale - below) / 2;
            // (The backing runs on past the view's edge, so the panel meets it whatever the
            // rounding to whole pixels, the outline there off the view.)
            Element back{ -1, 0, 0, pw + 2, ph, menuX, menuY, menuScale, 0, 255, false };
            back.keys[0] = edge;
            back.border = true;
            sc.items.push_back(back);
            Element panel{ 1, px0, 0, pw, ph, menuX, menuY, menuScale, 0, 255, false };
            panel.keys[0] = frame;
            panel.keyRing = 2;
            sc.items.push_back(panel);
            // Its heading (the X button's sign and MENU, on the bar along the top, rows 0-15) is
            // left of the panel's middle: moved to the middle, the bar's colour where it was.
            if (!tb) return;
            bool bar = true;
            for (int x = px0; x < px0 + pw && bar; x++) bar = (tb[x] & 0xFFFFFF) == edge && (tb[15 * 256 + x] & 0xFFFFFF) == edge;
            int x0 = 256, x1 = -1, y0 = 192, y1 = -1;
            for (int y = 1; y < 15 && bar; y++)
                for (int x = px0; x < px0 + pw; x++)
                    if ((tb[y * 256 + x] & 0xFFFFFF) != edge)
                    {
                        x0 = std::min(x0, x); x1 = std::max(x1, x);
                        y0 = std::min(y0, y); y1 = std::max(y1, y);
                    }
            if (!bar || x1 < x0 || x1 - x0 > pw - 20) return;
            x0--; x1++; y0--; y1++; // (a pixel of the bar round it)
            const float shift = px0 + pw / 2.0f - (x0 + x1 + 1) / 2.0f;
            if (std::fabs(shift) < 1) return;
            Element cover{ -1, 0, 0, x1 - x0 + 1, y1 - y0 + 1, menuX + (x0 - px0) * menuScale, menuY + y0 * menuScale, menuScale, 0, 255, false };
            cover.keys[0] = edge;
            sc.items.push_back(cover);
            sc.items.push_back({ 1, x0, y0, x1 - x0 + 1, y1 - y0 + 1, menuX + (x0 - px0 + shift) * menuScale, menuY + y0 * menuScale,
                menuScale, 0, 255, false });
        };

        // The safety net below must not flash up for the few frames in which the field map is
        // not running during a door transition, so its condition has to hold for a while.
        static int spreadFrames = 0;
        const bool topFading = screens && screens[0].pixels && ScreenBlank(screens[0].pixels);
        // Fly lands with the X menu's task gone quiet and the field map not yet running for about a
        // second, the world already drawn on the top screen: that is not a screen without a layout
        // (the two screens joined at 4:3 flashed up for a second after every Fly).
        static unsigned lastMenuTask = 0;
        if (probeActive(probeStartMenu)) lastMenuTask = rc_current_frame();
        const bool worldAfterMenu = lastMenuTask && rc_current_frame() - lastMenuTask < 900 && screens && screens[0].flags &&
            LayerClass(screens[0].flags[60 * 256 + 128]) == LAYER_3D && LayerClass(screens[0].flags[100 * 256 + 20]) == LAYER_3D;
        // (A hack rebuilt with the overworld's code changed (Origin HeartGold), whose field map
        // function was never found: its overworld is told by the 3D world on the top screen, or
        // the two screens stood joined the whole time it was walked about, its touch menu waiting.)
        const bool blindWorld = (probeFieldMap < 0 || !rc_probe_last_frame(probeFieldMap)) && screens && screens[0].flags &&
            LayerClass(screens[0].flags[60 * 256 + 128]) == LAYER_3D && LayerClass(screens[0].flags[100 * 256 + 20]) == LAYER_3D;
        if (std::any_of(std::begin(probeTouch), std::end(probeTouch), [&](int p) { return probeActive(p); }) && !fieldActive() && !topFading && !worldAfterMenu &&
            !blindWorld && !gen4BattleIdleBlind(screens) &&
            !appActive("Battle") && !appActive("TitleScreen") && !appActive("IntroMovie") && !appActive("Credits"))
            spreadFrames++;
        else
            spreadFrames = 0;
        if (focus.manualFlip)
            only("manual", focus.wantBottom ? 0 : 1);
        else if (appActive("MainMenu") && viewWidth >= 300)
        {
            // The start menu (CONTINUE with the saved game, NEW GAME, ...) is all on the touch
            // screen; the top one is black. That screen at full height, its plain blue continued
            // to the view's edges instead of black bars.
            only("launch-menu", 1);
            sc.bgScreen = 1;
            sc.bgX = 2;
            sc.bgY = 96;
        }
        else if (appActive("TitleScreen") && !ScreenBlank(screens[0].pixels) && !ScreenBlank(screens[1].pixels))
            // The title screen (the logo above, Ho-Oh or Lugia flying below): the two side by
            // side, as the other games show theirs, instead of the logo alone. (Not the opening
            // movie: its two screens are one tall picture, the sky above the sea.)
            sc = Stack("title", { Crop(0, 0, 0, 256, 192), Crop(1, 0, 0, 256, 192) }, true, viewWidth);
        else if (appActive("IntroMovie") && !ScreenBlank(screens[1].pixels))
            // The opening movie: its two screens are one tall picture (the night sky above, the
            // sea with the moon and the legendary bird below, where most of it happens), shown
            // as on a DS, one above the other; the bottom one alone while the top is one colour.
            sc = ScreenBlank(screens[0].pixels) ? Stack("movie", { Crop(1, 0, 0, 256, 192) }, false, viewWidth)
                                                      : Stack("movie", { Crop(0, 0, 0, 256, 192), Crop(1, 0, 0, 256, 192) }, false, viewWidth);
        else if (appActive("PokemonSummary") && ScreenBlank(screens[0].pixels))
            // Fading in or out: black, not the card's empty frames on black.
            only("summary", 0);
        else if (appActive("PokemonSummary"))
        {
            // The page's card is one tall card split across the screens; its two halves stand
            // side by side after the column with the page's name and the Pokemon's name,
            // picture and item, on the page's colour. The page tabs and the party grid are
            // left out; the D-pad does both. The game frames the card on its right only (it
            // runs off the screen on the left), so the halves are cut from inside that frame
            // and each gets an even frame of its own, with what is drawn on it centred (the
            // moves list, for one, stands left of the middle).
            const uint32_t page = screens[0].pixels[100 * 256 + 1] & 0xFFFFFF;
            const uint32_t frame = 0x414141;
            Element side = Crop(0, 152, 8, 104, 184), upper = Crop(0, 0, 22, 147, 170), lower = Crop(1, 0, 0, 147, 160);
            // The lower half keeps the EXP bar, which overlaps the frame's bottom edge: the
            // edge's shading and its rounded corner are left out around it.
            lower.keys[0] = screens[1].pixels[158 * 256 + 1] & 0xFFFFFF;
            lower.keyRing = 2;
            lower.cutX = 143;
            lower.cutY = 154;
            // A move chosen on the moves page: its category, power, accuracy and description
            // come up beside the list on the lower screen, where the page tabs and the party
            // grid were (GitHub #11). They run off the screen at the right. The stats stay;
            // the details are a fourth panel. On a wide view the four sit in one row, shrunk
            // to fit. On a narrow view two rows are larger: the Pokemon and its stats above,
            // the moves and the details below.
            const uint32_t* lpx = screens[1].pixels;
            const bool moveDetails = (lpx[5 * 256 + 140] & 0xFFFFFF) == frame &&
                (lpx[6 * 256 + 200] & 0xFFFFFF) == frame && (lpx[161 * 256 + 140] & 0xFFFFFF) == frame;
            // Choosing a move to forget for a new one (a TM, a level-up): the new move has a
            // panel of its own below the list and the details have a Cancel button under them,
            // both beyond the card's usual bottom edge.
            const bool learning = moveDetails && (lpx[185 * 256 + 60] & 0xFFFFFF) == frame &&
                (lpx[185 * 256 + 10] & 0xFFFFFF) == frame;
            if (moveDetails)
                lower.sw = 130; // the list and its right edge, not the details beside it
            if (learning)
                lower.sh = 190;
            const float pad = 4, gap = 6, margin = 6, h = 189;
            const int cardW = upper.sw;
            const float card = cardW + 2 * pad;
            const int rowCards = moveDetails ? 3 : 2;
            const float rowW = side.sw + rowCards * card + rowCards * gap;
            const float rowScale = std::min((192 - 2 * margin) / h, (viewWidth - 2 * margin) / rowW);
            const float gridW = card + gap + card;
            const float gridH = h + gap + h;
            const float gridScale = std::min((192 - 2 * margin) / gridH, (viewWidth - 2 * margin) / gridW);
            const bool grid = moveDetails && gridScale > rowScale;
            const float scale = grid ? gridScale : rowScale;
            const float spanW = grid ? gridW : rowW;
            const float spanH = grid ? gridH : h;
            const float left = 128 - spanW * scale / 2;
            const float top = 96 - spanH * scale / 2;
            const float sideX = grid ? left + (card - side.sw) * scale / 2.0f : left;
            const float statsX = grid ? left + (card + gap) * scale : left + (side.sw + gap) * scale;
            const float movesX = grid ? left : statsX + (card + gap) * scale;
            const float detailsX = grid ? statsX : movesX + (card + gap) * scale;
            const float row2 = grid ? top + (h + gap) * scale : top;
            float x = sideX;
            float y = top;
            sc.name = "summary";
            {
                // The name and item boxes run off the screen at the right, and the item box
                // off its bottom too: they are closed with mirrored copies of their left and
                // top edges, and the column's shaded strip at the right is painted over
                // beside them, as is the header's shaded end.
                const uint32_t* px = screens[0].pixels;
                const uint32_t column = px[100 * 256 + 154] & 0xFFFFFF;
                Element back = FillRect(x, y, side.sw, (int)h, column);
                back.scale = scale;
                back.border = true;
                back.borderColor = frame;
                back.borderRadius = 3;
                sc.items.push_back(back);
                auto at = [&](Element e, int sx, int sy) {
                    e.scale = scale;
                    e.dx = x + (sx - 152) * scale;
                    e.dy = y + (sy - 8) * scale;
                    sc.items.push_back(e);
                };
                at(side, 152, 8);
                at(FillRect(0, 0, 10, 16, px[15 * 256 + 153] & 0xFFFFFF), 246, 8);
                auto inBox = [&](int sy) {
                    for (int sx = 156; sx <= 158; sx++)
                        if ((px[sy * 256 + sx] & 0xFFFFFF) == frame) return true;
                    return false;
                };
                for (int sy = 26; sy < 192;)
                {
                    int end = sy;
                    while (end < 192 && inBox(end) == inBox(sy)) end++;
                    if (!inBox(sy)) at(FillRect(0, 0, 4, end - sy, column), 246, sy);
                    sy = end;
                }
                Element right = Crop(0, 152, 26, 6, 166);
                right.flipX = true;
                at(right, 250, 26);
                Element bottom = Crop(0, 152, 156, 98, 2);
                bottom.flipY = true;
                at(bottom, 152, 192);
                Element corner = Crop(0, 152, 156, 6, 2);
                corner.flipX = corner.flipY = true;
                at(corner, 250, 192);
            }
            const float cardX[2] = { statsX, movesX };
            const float cardY[2] = { top, row2 };
            Element* halves[2] = { &upper, &lower };
            for (int half = 0; half < 2; half++)
            {
                Element* e = halves[half];
                x = cardX[half];
                y = cardY[half];
                Element back = FillRect(x, y, cardW + 2 * (int)pad, (int)h, page);
                back.scale = scale;
                back.border = true;
                back.borderColor = frame;
                back.borderRadius = 3;
                sc.items.push_back(back);
                // What is drawn on the card comes in blocks, one above the other with the page's
                // colour between them; each block is centred across the panel, and all of them
                // together top to bottom.
                const uint32_t* px = screens[e->screen].pixels;
                const uint32_t edge = e->keys[0];
                auto drawn = [&](int sx, int sy) {
                    const uint32_t c = px[sy * 256 + sx] & 0xFFFFFF;
                    return c != page && !(sy >= e->sy + e->sh - e->keyRing && c == edge) &&
                        !e->Skips(sx, sy);
                };
                struct Block { int y0, y1, x0, x1; };
                std::vector<Block> blocks;
                int blank = 2;
                for (int sy = e->sy; sy < e->sy + e->sh; sy++)
                {
                    int r0 = cardW, r1 = -1;
                    for (int sx = 0; sx < e->sw; sx++)
                        if (drawn(sx, sy))
                        {
                            r0 = std::min(r0, sx);
                            r1 = sx;
                        }
                    if (r1 < 0)
                    {
                        blank++;
                        continue;
                    }
                    if (blank >= 2 || blocks.empty())
                        blocks.push_back({ sy, sy, r0, r1 });
                    Block& bl = blocks.back();
                    bl.y1 = sy;
                    bl.x0 = std::min(bl.x0, r0);
                    bl.x1 = std::max(bl.x1, r1);
                    blank = 0;
                }
                if (!blocks.empty())
                {
                    const float top = y + (pad + (h - 2 * pad - (blocks.back().y1 + 1 - blocks[0].y0)) / 2.0f) * scale;
                    for (const Block& bl : blocks)
                    {
                        Element piece = *e;
                        piece.sx = bl.x0;
                        piece.sw = bl.x1 - bl.x0 + 1;
                        piece.sy = bl.y0;
                        piece.sh = bl.y1 - bl.y0 + 1;
                        piece.scale = scale;
                        piece.dx = x + (pad + (cardW - piece.sw) / 2.0f) * scale;
                        piece.dy = top + (bl.y0 - blocks[0].y0) * scale;
                        sc.items.push_back(piece);
                        // A box the game runs off the screen or into the card's frame (the
                        // ability, the number of ribbons) gets sides of its own.
                        if (bl.x0 == 0 || bl.x1 == cardW - 1)
                            for (float bx : { piece.dx - 2 * scale, piece.dx + piece.sw * scale })
                            {
                                Element side = FillRect(bx, piece.dy, 2, piece.sh, frame);
                                side.scale = scale;
                                sc.items.push_back(side);
                            }
                    }
                }
            }
            if (moveDetails)
            {
                x = detailsX;
                y = row2;
                Element back = FillRect(x, y, cardW + 2 * (int)pad, (int)h, page);
                back.scale = scale;
                back.border = true;
                back.borderColor = frame;
                back.borderRadius = 3;
                sc.items.push_back(back);
                Element details = Crop(1, 128, 5, 128, learning ? 186 : 158);
                details.scale = scale;
                details.dx = x + (pad + (cardW - details.sw - 2) / 2.0f) * scale;
                details.dy = y + (h - details.sh) / 2.0f * scale;
                sc.items.push_back(details);
                // The panel's right edge is past the screen, so the card closes it.
                Element edge = FillRect(details.dx + details.sw * scale, details.dy, 2, details.sh, frame);
                edge.scale = scale;
                sc.items.push_back(edge);
            }
            sc.bgScreen = 0;
            sc.bgX = 1;
            sc.bgY = 100;
        }
        else if (appActive("Bag"))
            // The bag screen with the description of the chosen item above it (the box at the
            // bottom of the other screen, rows 142-191; the picture of the bag above it is left
            // out).
            sc = Stack("bag", { Crop(0, 0, 142, 256, 50), Crop(1, 0, 0, 256, 192) }, false, viewWidth);
        else if (appActive("PCBox"))
            // The selected Pokemon's info card from the other screen beside the box.
        {
            sc = SideBySide("pc-box", Crop(0, 0, 34, 216, 156), Crop(1, 0, 0, 256, 192), viewWidth);
            sc.bgScreen = 0;
            sc.bgX = 236;
            sc.bgY = 100;
        }
        else if (appActive("Pokedex"))
        {
            // Every Pokedex page fills both screens, so they are joined into one page: as one
            // tall picture for the closed cover (red at both left edges), otherwise as a spread
            // with the entry on the left and the list or controls on the right.
            auto red = [&](int screen) {
                uint32_t c = screens[screen].pixels[100 * 256 + 10];
                return ((c >> 16) & 0xFF) > 180 && ((c >> 8) & 0xFF) < 100 && (c & 0xFF) < 100;
            };
            bool cover = red(0) && red(1);
            uint32_t title = screens[0].pixels[8 * 256 + 200];
            auto light = [](uint32_t c) { return ((c >> 16) & 0xFF) > 235 && ((c >> 8) & 0xFF) > 235 && (c & 0xFF) > 235; };
            // The list page has a red title bar and, once the cover has slid away, bare paper
            // between the picture and the description.
            int bare = 0;
            for (int y = 127; y < 131; y++)
                for (int x = 4; x < 96; x++) bare += light(screens[0].pixels[y * 256 + x]);
            bool listPage = ((title >> 16) & 0xFF) > 200 && ((title >> 8) & 0xFF) < 90 && (title & 0xFF) < 90 && bare > 280;
            // The detail pages have a coloured title bar on the top screen and a blue tab bar
            // at the foot of the bottom screen.
            uint32_t tab = screens[1].pixels[176 * 256 + 63];
            bool tabPage = !light(title) && (tab & 0xFF) > 150 && ((tab >> 16) & 0xFF) < 120 && !listPage &&
                (((title >> 16) & 0xFF) < 200 || ((title >> 8) & 0xFF) > 90);
            // The cover is one picture over both screens that slides away to the left as the
            // Pokedex opens (and back as it closes, the screens fading out meanwhile). While it
            // is still at the bottom screen's left edge the tall picture stays: as a spread its
            // two halves beside the pages looked like the Pokedex twice (GitHub #12).
            {
                static uint32_t coverFrame = 0;
                const uint32_t now = rc_current_frame();
                const uint32_t e = screens[1].pixels[100 * 256 + 10];
                const int er = (e >> 16) & 0xFF, eg = (e >> 8) & 0xFF, eb = e & 0xFF;
                const bool coverEdge = er >= 60 && er * 2 > eg * 5 && er * 2 > eb * 5; // (red, or darkened by a fade)
                if (cover)
                    coverFrame = now;
                else if (!listPage && !tabPage && coverEdge && coverFrame && now - coverFrame < 40)
                    cover = true;
            }
            auto put = [&](Element e, float x, float y, float scale) {
                e.dx = x;
                e.dy = y;
                e.scale = scale;
                sc.items.push_back(e);
            };
            const float W = viewWidth, L = 128 - W / 2;
            // The list as one page: the pieces of the entry on the top screen are laid out
            // again around the number grid. A title bar runs across the top; on the left are
            // the name, the picture and the type and size card; on the right the description
            // sits above the grid and its buttons. From screens `top` and `bot`, moved right by
            // `off`.
            auto listPieces = [&](int top, int bot, float off) {
                auto putKeyed = [&](Element e, float x, float y, float scale) {
                    for (size_t k = 0; k < 4 && k < dexRuling.size(); k++) e.keys[k] = dexRuling[k];
                    put(e, x, y, scale);
                };
                const float l = L + off, t = 0.77f, barH = 17 * t;
                for (float x = l; x < l + W; x += 100 * t) put(Crop(top, 140, 0, 100, 17), x, 0, t);
                put(Crop(top, 0, 0, 80, 17), l, 0, t);
                const float leftW = W * 0.43f, rightW = W - leftW, rx = l + leftW;
                const float nameW = 156 * t;
                putKeyed(Crop(top, 100, 21, 156, 39), l + (leftW - nameW) / 2, barH + 3, t);
                const float statsY = 192 - 64 * t - 2;
                putKeyed(Crop(top, 100, 62, 156, 64), l + (leftW - nameW) / 2, statsY, t);
                const float picTop = barH + 3 + 39 * t, picS = std::min((statsY - picTop) / 102, leftW / 96);
                putKeyed(Crop(top, 4, 24, 96, 102), l + (leftW - 96 * picS) / 2, picTop + (statsY - picTop - 102 * picS) / 2, picS);
                const float descS = std::min(t, (rightW - 4) / 248), descH = 56 * descS;
                putKeyed(Crop(top, 4, 132, 248, 56), rx + (rightW - 248 * descS) / 2, barH + 2, descS);
                const float gridTop = barH + 2 + descH + 1, gridS = std::min((192 - gridTop) / 192, rightW / 256);
                put(Crop(bot, 0, 0, 256, 192), rx + (rightW - 256 * gridS) / 2, 192 - 192 * gridS, gridS);
            };
            // The screens show a strip of the cover 256 pixels wide followed by the pages,
            // scrolled left by `shift` as the Pokedex opens (8 pixels a frame) and back as it
            // closes. It is found by matching the kept cover, allowing for the fade that ends
            // the closing.
            const auto& unit = topUnitOf() == 0 ? engineA : engineB;
            const int fadeMode = (unit.MasterBrightness >> 14) & 3;
            const int fade = (fadeMode == 1 || fadeMode == 2) ? std::min<int>(unit.MasterBrightness & 0x1F, 16) : 0;
            auto faded = [&](uint32_t c) {
                uint32_t out = 0;
                for (int sh = 0; sh < 24; sh += 8)
                {
                    int v = (c >> sh) & 0xFF;
                    v = fadeMode == 1 ? v + (255 - v) * fade / 16 : v - v * fade / 16;
                    out |= (uint32_t)v << sh;
                }
                return out;
            };
            auto alike = [&](uint32_t a, uint32_t b) {
                if (!fade) return (a & 0xFFFFFF) == (b & 0xFFFFFF);
                for (int sh = 0; sh < 24; sh += 8)
                    if (std::abs((int)((a >> sh) & 0xFF) - (int)((b >> sh) & 0xFF)) > 12) return false;
                return true;
            };
            int shift = -1;
            for (int d = 0; dexCoverKept && d <= 240 && shift < 0; d++)
            {
                bool same = true;
                for (int y : { 20, 150 })
                    for (int x = 0; x + d < 256 && same; x += 3)
                        same = alike(screens[0].pixels[y * 256 + x], faded(dexCover[0][y * 256 + x + d]));
                if (same) shift = d;
            }
            // Kept while it is shown closed (red at both left edges, the green slot in its
            // circle, no fade), unless it has already started to move.
            const uint32_t slot = screens[0].pixels[95 * 256 + 128];
            const bool closedNow = !fade && (screens[0].pixels[100 * 256 + 10] & 0xFFFFFF) == 0xEB3030 &&
                (screens[1].pixels[100 * 256 + 10] & 0xFFFFFF) == 0xEB3030 && ((slot >> 8) & 0xFF) > 180 && ((slot >> 16) & 0xFF) < 100;
            if (closedNow && shift <= 0)
            {
                memcpy(dexCover[0], screens[0].pixels, sizeof dexCover[0]);
                memcpy(dexCover[1], screens[1].pixels, sizeof dexCover[1]);
                dexCoverKept = true;
                shift = 0;
            }
            if (W >= 300 && (shift >= 0 || cover))
            {
                // A wide view: the cover fills it, the edge of the pages under it (a dark line
                // and an arrow) at the view's right edge and its button bar continued to both
                // edges, and it slides across the whole view in step with the screens, the
                // pages coming in behind it where the screens show them (GitHub #12).
                const int d = std::max(shift, 0);
                const bool live = d == 0; // (the screens show the whole cover)
                const int st = live ? 0 : 2, sb = live ? 1 : 3;
                const float k = 0.5f, T = d / 256.0f * W, right = L + W - T;
                sc.name = "pokedex-cover";
                sc.items.clear();
                if (live) dexShown = 1;
                auto add = [&](Element e, float x, float y, float stretch) {
                    e.dx = x;
                    e.dy = y;
                    e.scale = k;
                    e.stretchX = stretch;
                    sc.items.push_back(e);
                };
                if (!live)
                {
                    // The list page beside it, joined to its edge: as last shown, or before
                    // it has been, the part that the screens show (the pages stay still under
                    // the sliding cover, so that is their right `d` columns; while it closes
                    // the bottom screen's are not quite the list page's).
                    sc.items.push_back(FillRect(L - 1, -1, (int)W + 3, 194, dexPaper));
                    if (dexPagesKept) listPieces(4, 5, right - L);
                    const size_t first = sc.items.size();
                    if (!dexPagesKept && !fade) listPieces(0, 1, right - L);
                    for (size_t i = first; i < sc.items.size();)
                    {
                        Element& e = sc.items[i];
                        const int cut = 256 - d - e.sx;
                        if (cut >= e.sw)
                        {
                            sc.items.erase(sc.items.begin() + i);
                            continue;
                        }
                        if (cut > 0)
                        {
                            e.sx += cut;
                            e.sw -= cut;
                            e.dx += cut * e.scale;
                        }
                        i++;
                    }
                }
                const uint32_t red = live ? screens[0].pixels[100 * 256 + 10] & 0xFFFFFF : 0xEB3030;
                sc.items.push_back(FillRect(L - 1, -1, (int)std::ceil(right - L) + 1, 194, red));
                add(Crop(st, 0, 0, 240, 192), 64 - T, 0, 1);
                add(Crop(sb, 0, 0, 240, 20), 64 - T, 96, 1);
                add(Crop(sb, 0, 20, 256, 132), 64 - T, 96 + 20 * k, 1);
                add(Crop(sb, 0, 189, 256, 3), 64 - T, 96 + 189 * k, 1);
                // The pages' edge: the line down the top screen and the arrow at the top of the
                // bottom one (the rest of the bottom screen's right edge is the cover's red).
                add(Crop(st, 240, 0, 16, 192), right - 8, 0, 1);
                add(Crop(sb, 240, 0, 16, 20), right - 8, 96, 1);
                // (The bar's end columns are plain: they are stretched to the view's edges.)
                add(Crop(sb, 0, 152, 1, 37), L - T, 96 + 152 * k, (64 - L) / k);
                add(Crop(sb, 0, 152, 256, 37), 64 - T, 96 + 152 * k, 1);
                add(Crop(sb, 255, 152, 1, 37), 192 - T, 96 + 152 * k, (L + W - 192) / k);
                if (!live && fade)
                {
                    // The kept cover and page have no fade of their own.
                    Element f = FillRect(L - 1, -1, (int)W + 3, 194, fadeMode == 1 ? 0xFFFFFF : 0);
                    f.alpha = (uint8_t)(fade * 255 / 16);
                    sc.items.push_back(f);
                }
            }
            else if (cover || W < 300)
            {
                sc = Stack(cover ? "pokedex-cover" : "pokedex", { Crop(0, 0, 0, 256, 192), Crop(1, 0, 0, 256, 192) }, !cover, viewWidth);
                if (cover) dexShown = 1;
                // The view beside the tall cover in its red, not black bars: from wherever the
                // cover is in a row of the bottom screen (its edge, light at times, moves while
                // it slides; the red darkens with a fade).
                for (int x = 0; cover && x < 256; x++)
                {
                    const uint32_t c = screens[1].pixels[100 * 256 + x];
                    const int r = (c >> 16) & 0xFF, g = (c >> 8) & 0xFF, b = c & 0xFF;
                    if (r >= 60 && r * 2 > g * 5 && r * 2 > b * 5)
                    {
                        sc.bgScreen = 1;
                        sc.bgX = x;
                        sc.bgY = 100;
                        break;
                    }
                }
            }
            else if (listPage)
            {
                sc.name = "pokedex-list";
                sc.items.clear();
                // The page is drawn on plain paper: the two most common colours in an empty
                // strip of the top screen are the paper and its ruling, and the ruling is
                // left out of the rearranged pieces so that they do not show as patches.
                uint32_t paper = 0;
                std::vector<std::pair<int, uint32_t>> ruling;
                {
                    // Sampled from the empty area between the picture and the description.
                    std::map<uint32_t, int> count;
                    for (int y = 113; y < 131; y++)
                        for (int x = 4; x < 96; x++) count[screens[0].pixels[y * 256 + x] & 0xFFFFFF]++;
                    int best = 0;
                    for (auto& c : count)
                        if (c.second > best)
                        {
                            best = c.second;
                            paper = c.first;
                        }
                    uint32_t line = paper;
                    int lineCount = 0;
                    for (auto& c : count)
                        if (c.first != paper && c.second > lineCount)
                        {
                            lineCount = c.second;
                            line = c.first;
                        }
                    // The ruling also has lighter greys where lines cross; those are between
                    // the line colour and the paper, and losing one inside a picture would
                    // hardly show.
                    count.clear();
                    for (int y = 24; y < 126; y++)
                        for (int x = 4; x < 100; x++) count[screens[0].pixels[y * 256 + x] & 0xFFFFFF]++;
                    for (auto& c : count)
                    {
                        uint32_t r = (c.first >> 16) & 0xFF, g = (c.first >> 8) & 0xFF, bl = c.first & 0xFF;
                        if (r == g && g == bl && r > (line & 0xFF) && r < (paper & 0xFF)) ruling.push_back({ -c.second, c.first });
                    }
                    std::sort(ruling.begin(), ruling.end());
                    if (ruling.size() > 3) ruling.resize(3);
                    if (line != paper) ruling.push_back({ 0, line });
                    sc.bgScreen = 0;
                    for (int i = 127 * 256 + 4; i < 131 * 256; i++)
                        if ((screens[0].pixels[i] & 0xFFFFFF) == paper)
                        {
                            sc.bgX = i % 256;
                            sc.bgY = i / 256;
                            break;
                        }
                }
                dexPaper = paper;
                dexRuling.clear();
                for (auto& r : ruling) dexRuling.push_back(r.second);
                if (!fade && shift < 0)
                {
                    memcpy(dexPages[0], screens[0].pixels, sizeof dexPages[0]);
                    memcpy(dexPages[1], screens[1].pixels, sizeof dexPages[1]);
                    dexPagesKept = true;
                }
                dexShown = 2;
                listPieces(0, 1, 0);
            }
            else if (!tabPage)
            {
                // Search and anything else: both screens as the two columns of a page.
                sc = Stack("pokedex", { Crop(0, 0, 0, 256, 192), Crop(1, 0, 0, 256, 192) }, true, viewWidth);
                if (light(screens[0].pixels[2 * 256 + 250]))
                {
                    sc.bgScreen = 0;
                    sc.bgX = 250;
                    sc.bgY = 2;
                }
            }
            else
            {
                // The other pages (area, size, forms): the title bar of the top screen and the
                // tab bar of the bottom screen frame the whole view, with the two bodies as
                // the columns of one page between them.
                sc.name = "pokedex-page";
                sc.items.clear();
                for (int i = 24 * 256; i < 192 * 256; i++)
                {
                    uint32_t c = screens[0].pixels[i];
                    if (((c >> 16) & 0xFF) > 235 && ((c >> 8) & 0xFF) > 235 && (c & 0xFF) > 235)
                    {
                        sc.bgScreen = 0;
                        sc.bgX = i % 256;
                        sc.bgY = i / 256;
                        break;
                    }
                }
                const float headH = 18, footH = 28, room = 192 - headH - footH;
                const float b = std::min(W / 512, room / 170);
                put(Crop(0, 0, 21, 256, 169), L + (W / 2 - 256 * b) / 2, headH + (room - 169 * b) / 2, b);
                put(Crop(1, 0, 0, 256, 162), 128 + (W / 2 - 256 * b) / 2, headH + (room - 162 * b) / 2, b);
                for (float x = L + 200; x < L + W; x += 40) put(Crop(0, 100, 0, 40, 18), x, 0, 1);
                put(Crop(0, 0, 0, 220, 18), L, 0, 1);
                for (float x = L; x < L + W; x += 6) put(Crop(1, 61, 162, 6, 28), x, 192 - footH, 1);
                put(Crop(1, 0, 162, 256, 28), 0, 192 - footH, 1);
            }
        }
        else if (appActive("GearMap") || appActive("TownMap"))
        {
        {
            // The game's panel runs from the top screen (region, place, description) on into
            // the bottom one (the map and the prompt): the info above the map, as one panel,
            // fits any width (side by side, neither filled the height at 16:9). Fly's map
            // leaves out the marking bars (only the Pokegear map edits them; they are empty
            // here unless the player made notes, and cost a third of the size).
            const int infoRows = appActive("TownMap") ? 82 : 128;
            sc = Stack("map", { Crop(0, 0, 64, 256, infoRows), Crop(1, 0, 3, 256, 189) }, false, viewWidth);
            // The panel's own blue at the sides (taken from its left edge, so it follows fades)
            // instead of the grey around other scenes.
            if (screens[1].pixels)
                sc.items.insert(sc.items.begin(), FillRect(128 - viewWidth / 2 - 1, -1, (int)std::ceil(viewWidth) + 3, 194,
                                                           screens[1].pixels[100 * 256 + 4] & 0xFFFFFF));
        }
            sc.bgScreen = 0;
            sc.bgX = 128;
            sc.bgY = 58;
        }
        else if (appActive("GearRadio"))
            // The radio: who is speaking and what they say are in a box at the foot of the other
            // screen (rows 120 to 191); shown above the radio, as the phone's clock is.
            sc = Stack("radio", { Crop(0, 0, 120, 256, 72), Crop(1, 0, 0, 256, 192) }, false, viewWidth);
        else if (appActive("GearPhone") && screens[1].flags &&
            LayerClass(screens[1].flags[170 * 256 + 30]) == LAYER_OBJ)
            // A call in progress (the contact list is inactive and a sprite panel covers its
            // tab bar): the caller's words are in a box on the top screen.
            only("call", 0);
        else if (appActive("GearPhone"))
            // The clock and call text from the other screen above the contact list.
            sc = Stack("phone", { Crop(0, 0, 16, 256, 58), Crop(1, 0, 0, 256, 192) }, false, viewWidth);
        else if (appActive("TrainerCard"))
            // The Trainer Card: the Badge Case (the top screen) beside the card, as Platinum's.
            // Only the card was shown, so the badges needed the dual-screen layout.
            sc = Stack("trainer-card", { Crop(0, 0, 0, 256, 192), Crop(1, 0, 0, 256, 192) }, true, viewWidth);
        else if (appActive("ChooseStarter"))
        {
            // The Pokemon preview and the professor's text, with the Poke Balls from the
            // other screen inset in a corner.
            only("starter", 0);
            Element balls = Crop(1, 0, 0, 256, 150);
            if (viewWidth >= 300)
            {
                // Wide view: the preview moves to the left edge and the tray of Poke Balls
                // stands in the space that frees up on the right.
                const float L = 128 - viewWidth / 2, R = 128 + viewWidth / 2;
                sc.items[0].dx = L;
                balls.scale = std::min(0.62f, (viewWidth - 256 + 36) / 256);
                balls.dx = R - 256 * balls.scale;
                balls.dy = 72 - 75 * balls.scale;
            }
            else
            {
                balls.dx = 3;
                balls.dy = 3;
                balls.scale = 0.42f;
            }
            balls.border = viewWidth >= 300 && !ScreenBlank(screens[1].pixels);
            sc.items.push_back(balls);
        }
        else if (appActive("NamingScreen"))
            only("naming", 1);
        else if (appActive("OakSpeech") && ScreenBlank(screens[0].pixels) && !ScreenBlank(screens[1].pixels))
            // Pages of the intro that use the bottom screen alone.
            only("bottom", 1);
        else if (appActive("OakSpeech"))
        {
            // The professor on the top screen; choices from the bottom screen (its backdrop art
            // dropped) are placed where they hide the least text.
            only("intro", 0);
            Element el;
            const uint8_t drop = LAYER_BG3 | LAYER_BACKDROP;
            if (viewWidth >= 300)
            {
                // Wide view: the professor's screen moves to the left edge and its backdrop,
                // which is the same all the way across, is continued to the right edge. The
                // choices from the bottom screen (buttons, the boy and the girl) stand in
                // that extra space instead of on top of the professor.
                const float L = 128 - viewWidth / 2, R = 128 + viewWidth / 2, free = viewWidth - 256;
                // Everything on the bottom screen that is not its plain background colour is a
                // choice: buttons, or the cards of the boy and the girl. The cards and the red
                // frame around the selected one are part of the background layer, so the
                // pieces are found and cut out by colour rather than by layer.
                const uint32_t plain = screens[1].pixels[96 * 256 + 2] & 0xFFFFFF;
                // A faint Poke Ball is sometimes drawn into that background in nearly the
                // same blue; it counts as background too.
                auto nearPlain = [&](uint32_t c) {
                    return std::abs((int)((c >> 16) & 0xFF) - (int)((plain >> 16) & 0xFF)) <= 56 &&
                        std::abs((int)((c >> 8) & 0xFF) - (int)((plain >> 8) & 0xFF)) <= 56 &&
                        std::abs((int)(c & 0xFF) - (int)(plain & 0xFF)) <= 56;
                };
                int bx0 = 256, by0 = 192, bx1 = -1, by1 = -1;
                for (int y = 8; y < 184; y++)
                    for (int x = 0; x < 256; x++)
                        if (!nearPlain(screens[1].pixels[y * 256 + x] & 0xFFFFFF))
                        {
                            bx0 = std::min(bx0, x);
                            bx1 = std::max(bx1, x);
                            by0 = std::min(by0, y);
                            by1 = std::max(by1, y);
                        }
                // Alone in the lower right corner there is only a "touch to continue" hint.
                const bool found = bx1 >= bx0 && bx1 - bx0 < 250 && !(bx0 >= 144 && by0 >= 128);
                // The box around the choices only ever grows while they are up: a button that
                // flashes when pressed must not make the whole group jump about.
                static int cx0, cy0, cx1, cy1, cedge;
                static unsigned choiceSeen = 0;
                const unsigned now = rc_current_frame();
                const bool fresh = !choiceSeen || now - choiceSeen > 40;
                if (found)
                {
                    int edge = 0;
                    if (screens[0].flags)
                        for (int y = 8; y < 140; y++)
                            for (int x = 255; x > edge; x--)
                                if (!(LayerClass(screens[0].flags[y * 256 + x]) & drop))
                                {
                                    edge = x;
                                    break;
                                }
                    cx0 = fresh ? bx0 : std::min(cx0, bx0);
                    cy0 = fresh ? by0 : std::min(cy0, by0);
                    cx1 = fresh ? bx1 : std::max(cx1, bx1);
                    cy1 = fresh ? by1 : std::max(cy1, by1);
                    cedge = fresh ? edge : std::max(cedge, edge);
                    choiceSeen = now;
                }
                const bool showing = choiceSeen && now - choiceSeen <= 40;
                // While he only talks, his screen is in the middle. For a choice it slides to
                // the left edge and the choices stand in the space that frees up beside him,
                // instead of on top of him. His backdrop is the same all the way across, so it
                // is continued to both edges of the view.
                static float slide = 0;
                static unsigned slideFrame = 0;
                if (now != slideFrame)
                {
                    slide += std::clamp((showing ? 1.0f : 0.0f) - slide, -1.0f / 14, 1.0f / 14);
                    slideFrame = now;
                }
                const float ease = slide * slide * (3 - 2 * slide);
                const float picX = L * ease;
                sc.items[0].dx = picX;
                for (float x = picX - 2; x > L - 2; x -= 2)
                {
                    Element strip = Crop(0, 0, 0, 2, 192);
                    strip.dx = x;
                    strip.crisp = true;
                    sc.items.push_back(strip);
                }
                for (float x = picX + 256; x < R; x += 2)
                {
                    Element strip = Crop(0, 0, 0, 2, 192);
                    strip.dx = x;
                    strip.crisp = true;
                    sc.items.push_back(strip);
                }
                if (showing)
                {
                    int x0 = std::max(0, cx0 - 2), y0 = std::max(0, cy0 - 2);
                    el = Crop(1, x0, y0, std::min(255, cx1 + 2) - x0 + 1, std::min(191, cy1 + 2) - y0 + 1);
                    el.keys[0] = plain;
                    el.keyTolerance = 56;
                    // They may reach over the right of the professor's screen as far as
                    // there is nothing but backdrop there (above the message box).
                    float room = R - 3 - (L + cedge + 6);
                    if (room < free) room = free;
                    el.scale = std::min({ 1.25f, room / el.sw, 136.0f / el.sh });
                    float w = el.sw * el.scale, h = el.sh * el.scale;
                    el.dx = R - 3 - room + (room - w) / 2;
                    el.dy = 4 + (136 - h) / 2;
                    el.alpha = (uint8_t)(255 * ease);
                    sc.items.push_back(el);
                }
            }
            else if (SmartOverlay(screens, 1, 160, 144, drop, 180, 120, LAYER_BG0, 255, el) &&
                SmartOverlay(screens, 1, 200, 152, drop, 180, 120, LAYER_BG0, 255, el))
                // The lower right corner only ever holds a "touch to continue" hint.
                sc.items.push_back(el);
        }
        else if (std::any_of(std::begin(probeSave), std::end(probeSave), [&](int p) { return probeActive(p); }) &&
                 // Closing, the X menu's save step runs on for a few frames after the save
                 // screen is gone and the menu is back.
                 (sectionActive("touch_save_app") || !probeActive(probeStartMenu)))
            only("save", 1);
        else if (probeActive(probeMart))
            // Poke Mart: the item's description from the other screen above the list of goods.
        {
            sc = Stack("mart", { Crop(0, 0, 141, 256, 51), Crop(1, 0, 0, 256, 192) }, false, viewWidth);
            sc.bgScreen = 1;
            sc.bgX = 6;
            sc.bgY = 100;
        }
        else if (std::any_of(std::begin(probeChoice), std::end(probeChoice), [&](int p) { return probeActive(p); }))
        {
            // A question asked in the overworld: the answer buttons are on the bottom screen.
            // They are drawn, without that screen's background, at the right above the message box.
            only("choice", 0);
            Element el;
            if (SmartOverlay(screens, 1, 256, 192, LAYER_BG2 | LAYER_BG3 | LAYER_BACKDROP, 168, 136, 0, 255, el))
            {
                // Keep the piece the same while the question is up, growing it if needed, so
                // that a button flashing does not move or resize the group.
                static Element held;
                static unsigned heldAt = 0;
                const unsigned now = rc_current_frame();
                if (heldAt && now - heldAt <= 8)
                {
                    int x0 = std::min(held.sx, el.sx), y0 = std::min(held.sy, el.sy);
                    int x1 = std::max(held.sx + held.sw, el.sx + el.sw), y1 = std::max(held.sy + held.sh, el.sy + el.sh);
                    el.sx = x0;
                    el.sy = y0;
                    el.sw = x1 - x0;
                    el.sh = y1 - y0;
                    el.scale = std::min({ 1.0f, 168.0f / el.sw, 136.0f / el.sh });
                }
                held = el;
                heldAt = now;
                el.dx = (viewWidth >= 300 ? 128 + viewWidth / 2 - 3 : 252) - el.sw * el.scale;
                el.dy = 142 - el.sh * el.scale;
                sc.items.push_back(el);
            }
        }
        else if (sectionActive("OVY_108"))
            // The Safari Zone's Area Customizer and the placing of its objects (overlay 108, theirs
            // alone): the chosen area on the top screen, the areas to arrange on the touch screen.
            // Both side by side the whole time. (The top screen's card stood there alone, and what
            // was being arranged could not be seen.)
            sc = Stack("safari-areas", { Crop(0, 0, 0, 256, 192), Crop(1, 0, 0, 256, 192) }, true, viewWidth);
        else if (sectionActive("OVY_29"))
            // Mom's savings (overlay 29, the overworld's touch screen while money goes into or out
            // of the bank): the saved and the held money on the top screen, the keypad for the
            // amount on the touch screen. Both side by side. (The overworld stood alone with the
            // money windows, and the keypad could not be seen.)
            sc = Stack("bank", { Crop(0, 0, 0, 256, 192), Crop(1, 0, 0, 256, 192) }, true, viewWidth);
        else if (athlonNow)
        {
            // The Pokeathlon: both screens side by side, as the SIDE layout shows them (the
            // announcer and the scores are on the top screen while the events are played on
            // the touch screen; one of them alone always hid something).
            sc = Stack("pokeathlon", { Crop(0, 0, 0, 256, 192), Crop(1, 0, 0, 256, 192) }, true, viewWidth);
        }
        else if (sectionActive("OVY_68"))
            // The move relearner and the move tutors (overlay 68, theirs alone): the Pokemon's
            // moves on the top screen, the moves to teach and what each does on the touch screen.
            // Both side by side the whole time. (Left to the safety net below, the list showed only
            // while the game waited on the touch screen, and every press of the d-pad down the
            // list put the top screen back alone.)
            sc = Stack("relearner", { Crop(0, 0, 0, 256, 192), Crop(1, 0, 0, 256, 192) }, true, viewWidth);
        else if (menuReturn > 0)
            startMenu();
        else if (probeActive(probeStartMenuWait) && !appBottomNow)
        {
            // An application chosen in the start menu is loading (the field prepares it for a
            // while before it starts): the menu while it fades, then the bottom screen,
            // where these applications appear, instead of the top screen and both.
            if (!ScreenBlank(screens[1].pixels))
                startMenu();
            else
                only("bottom", 1);
        }
        else if (focus.wantBottom || appBottomNow)
            only("bottom", 1);
        else if ((battleSubmenuLast && battleSubmenuLast + 3 >= rc_current_frame()) ||
                 // (Opening or closing the in-battle Bag or party pauses overlay 8 for up to ~65
                 // frames while resources load or unload, with neither it nor OVY_12 running: keep
                 // battle-submenu until OVY_12, the field or an evolution resumes so the battle does
                 // not flash up at 4:3 in between.)
                 (battleSubmenuLast && battleSubmenuLast + 150 >= rc_current_frame() &&
                  !sectionActive("OVY_12") && !fieldActive() && !probeActive(probeEvolution)))
            // In-battle bag and party screens (overlay 8) fill the bottom screen.
            only("battle-submenu", 1);
        else if (probeActive(probeBattleInput) ||
            // While the commands slide out and the moves in, the game stops reading the touch
            // screen for a few frames; the strip stays up meanwhile (see battleStripUntil).
            (frame < battleStripUntil && sectionActive("OVY_12") && !ScreenBlank(screens[1].pixels)))
        {
            // Battle, choosing a command or a move. On a wide view the buttons are taken off
            // the touch screen one by one and laid out as a strip along the bottom, in place
            // of the message box (which only says "What will X do?" at that point): nothing
            // of the scene is covered. Which menu is up is read from the colours of its
            // buttons; while they slide in or out neither is recognised and no buttons are
            // shown. Anything else the battle asks on the touch screen (a target, yes or no)
            // has no strip of its own and is shown whole, as a card at the lower left.
            sc = gen4BattleInput(viewWidth, screens);
        }
        else if (gen4BattleBlind(viewWidth, screens, sc))
            ;
        else if (probeActive(probeStartMenu) && fieldActive() &&
                 !(lastFlyMapFrame && frame >= lastFlyMapFrame && frame - lastFlyMapFrame < 90))
            startMenu();
        else if (spreadFrames >= 40)
            // Safety net for screens without a layout of their own: something is waiting for a
            // touch, so both screens are shown joined as one spread rather than hiding either.
            sc = Stack("spread", { Crop(0, 0, 0, 256, 192), Crop(1, 0, 0, 256, 192) }, true, viewWidth);
        else if (cursorInUse)
            // Nothing on screen maps to the touchscreen, so show it while the cursor is out.
            only("bottom", 1);
        else
        {
            only("top", 0);
            if (sectionActive("OVY_12") || gen4BattleIdleBlind(screens))
            {
                // A battle outside its menus: messages and animations.
                sc.name = "battle";
                sc.edgeFill = true;
            }
            else if (probeActive(probeEvolution))
            {
                // An evolution (from a Rare Candy in the Bag it runs with no battle overlay):
                // its bars are the scene's colours too, and its text box reaches across the view.
                sc.edgeFill = true;
                int y0, y1;
                if (screens && screens[0].pixels && WideBoxFind(screens[0], y0, y1))
                {
                    sc.wideBox[0] = y0;
                    sc.wideBox[1] = y1;
                }
            }
        }
        // The overworld is drawn across the whole wide view by the widescreen 3D renderer.
        sc.wide = viewWidth > 256.5f && (fieldActive() || menuReturn > 0) && !sc.items.empty() && sc.items[0].screen == 0 &&
            sc.items[0].sw == 256 && sc.items[0].sh == 192 && sc.items[0].dx == 0 && sc.items[0].scale == 1.0f;
        sc.suppressIsolatedRightBackdrop = fixHeartGoldWideEdges && UseDSGpu && sc.wide && !sc.edgeFill &&
            !strcmp(sc.name, "top") && fieldActive();
        sc.keepWideOverBackdrop = sc.suppressIsolatedRightBackdrop && !fieldHeldByFade && !fieldHeldBySave && menuReturn == 0;
        // (Origin HeartGold's overworld shows such gaps on every renderer: a short black line at the
        // screen's right edge, drawn across the whole wide view on the right while standing still.)
        if (hackProbes && sc.wide && !sc.edgeFill && !strcmp(sc.name, "top") && fieldActive())
        {
            sc.suppressIsolatedRightBackdrop = true;
            sc.isolatedBackdropRows = 3;
        }
        // Snow, rain and sand are sprites. Repeat them beside the screen, as Platinum and the
        // Black games do from their weather functions (see Scene::weatherObj).
        if (sc.wide && screens) sc.weatherObj = MergedParticleWeather(screens[0]);
        // HeartGold's leaves falling on the Bell Tower while the Kimono Girls dance for Ho-Oh are
        // backgrounds 2 and 3, a screen wide and scrolled across it: repeated beside the screen
        // too, instead of each leaf at its edge drawn out into a streak to the view's edge.
        if (sc.wide && probeActive(probeLeaves)) sc.weatherRepeat = LAYER_BG2 | LAYER_BG3;
        // Wild encounter shutter wipes (overlay 120): bands of a 2D background that come in from
        // the screen's left or right side over the 3D world, each behind a row of teeth that get
        // narrower towards its front. Beside the screen a band goes on to the view's edge on the
        // side it comes from, and the world shows on the other side until the band is across:
        // the band then comes in from the view's side, as it does from the screen's on a DS.
        // (Decided from the edge column alone, a band whose first teeth were on the screen with
        // a gap at that column had the world beside it; repeated beside the screen, the bands
        // did not meet the screen's own.) Wipes with one opening have no such rows, and go on
        // from the edge column as usual.
        if (sc.wide && sectionActive("OVY_120") && screens && screens[0].flags && screens[0].pixels)
        {
            const uint8_t* fl = screens[0].flags;
            const auto isBg = [&](int x, int y) { return (LayerClass(fl[y * 256 + x]) & 0x0F) != 0; };
            int toothRows = 0;
            for (int y = 0; y < 192; y += 2)
            {
                int runs = 0;
                bool inBg = false;
                for (int x = 0; x < 256; x++)
                    if (isBg(x, y) != inBg) { inBg = !inBg; runs++; }
                if (runs >= 4) toothRows++;
            }
            if (toothRows >= 8)
                for (int y = 0; y < 192; y++)
                {
                    int first = 0, last = 255;
                    while (first < 256 && !isBg(first, y)) first++;
                    if (first == 256) continue; // no band in this row
                    while (!isBg(last, y)) last--;
                    // The runs at the band's two ends: the wider one is its body, the other a tooth.
                    int firstEnd = first, lastStart = last;
                    while (firstEnd < 255 && isBg(firstEnd + 1, y)) firstEnd++;
                    while (lastStart > 0 && isBg(lastStart - 1, y)) lastStart--;
                    const bool whole = first == 0 && firstEnd == 255;
                    bool fromLeft;
                    if (first != 255 - last) fromLeft = first < 255 - last;
                    else fromLeft = firstEnd - first >= last - lastStart;
                    sc.edgeBand[0][y] = whole || fromLeft ? 2 : 1;
                    sc.edgeBand[1][y] = whole || !fromLeft ? 2 : 1;
                    sc.edgeBandColor[0][y] = screens[0].pixels[y * 256 + first];
                    sc.edgeBandColor[1][y] = screens[0].pixels[y * 256 + last];
                }
        }
        return sc;
    }

    // ---- main.cpp's frame loop around pickScene (kept by hand: tools/native/scene_gen4_template.h) ----

    // Before pickScene: which application is up, the overlays' streaks, the field held through fades, the screen
    // the automatic focus wants. top, bot: the two screens as shown.
    bool fieldNow = false, writing = false;
    void Before(const uint32_t* top, const uint32_t* bot)
    {
        bool appBottom = false;
        for (const Gen4App* app : focus.bottomApps)
            if (appActive(app->name)) appBottom = true;
        // The Vs. Recorder (overlay 40, not in the applications table): its title and menus are all on the touch screen.
        if (sectionActive("OVY_40")) appBottom = true;
        {
            bool athlon = false;
            for (const Gen4App* app : focus.athlonApps)
                if (appActive(app->name)) athlon = true;
            if (focus.AthlonBottom(athlon, top, bot)) appBottom = true;
            athlonNow = athlon;
            bool touchOnly = false;
            for (const Gen4App* app : focus.touchOnlyApps)
                if (appActive(app->name)) touchOnly = true;
            touchOnlyNow = touchOnly;
        }
        appBottomNow = appBottom;
        {
            const unsigned last = rc_probe_last_frame(probeFieldMap);
            const unsigned now = rc_current_frame();
            fieldHeldByFade = last && last + 90 >= now && top && ScreenBlank(top) && !appBottom;
        }
        fieldNow = (rc_probe_last_frame(probeFieldMap) + 1 >= rc_current_frame() && rc_probe_last_frame(probeFieldMap)) ||
            fieldHeldByFade;
        // (A section that misses a frame or two still counts as running; only a gap of more than three frames starts
        // the count again.)
        for (size_t i = 0; i < appOwnSection.size(); i++)
        {
            if (appOwnSection[i] < 0) continue;
            const unsigned last = funcWatch.LastFrame(appOwnSection[i]);
            if (!last || last + 3 < rc_current_frame()) ownStreak[i] = 0;
            else if (last == rc_current_frame()) ownStreak[i]++;
        }
        if (sectionWithin("OVY_8", 0) && !sectionWithin("OVY_6", 0) && !sectionWithin("OVY_7", 0))
            battleSubmenuLast = rc_current_frame();
        if (top && bot) focus.Update(top, bot, fieldNow, appBottom);
        writing = saveWriting();
        fieldHeldBySave = writing && fieldActive();
    }

    // After pickScene: a lone screen whose sides are one colour fills the view with it; an application's layout held
    // while it fades out; the X menu's strip left out (hideTop: the top screen's layers to leave out, melonDS's
    // bits: 0x18 BG3 and sprites); a new layout taken once it has been asked for a few frames in a row. scene: the
    // layout shown, changed here.
    uint8_t hideTop = 0;
    void After(Scene& scene, Scene picked, const ScreenImage* screenImages)
    {
        if (picked.items.size() == 1 && !picked.wide && picked.bgScreen < 0)
        {
            const Element& el = picked.items[0];
            if (el.screen >= 0 && el.sx == 0 && el.sy == 0 && el.sw == 256 && el.sh == 192 && screenImages[el.screen].pixels)
            {
                const uint32_t* px = screenImages[el.screen].pixels;
                const uint32_t c0 = px[0] & 0xFFFFFF;
                bool uniform = c0 != 0;
                for (int y = 0; y < 192 && uniform; y++)
                    for (int x : { 0, 1, 2, 3, 252, 253, 254, 255 })
                        if ((px[y * 256 + x] & 0xFFFFFF) != c0)
                        {
                            uniform = false;
                            break;
                        }
                if (uniform)
                {
                    picked.bgScreen = el.screen;
                    picked.bgX = 0;
                    picked.bgY = 0;
                }
            }
        }
        {
            static Scene lastApp;
            static uint32_t lastAppFrame = 0;
            static const char* const appScenes[] = { "bag", "summary", "phone", "pc-box", "map", "pokedex",
                "pokedex-cover", "pokedex-list", "pokedex-page", "mart", "naming" };
            const bool isApp = std::any_of(std::begin(appScenes), std::end(appScenes),
                [&](const char* n) { return !strcmp(picked.name, n); });
            const bool generic = !strcmp(picked.name, "top") || !strcmp(picked.name, "bottom") || !strcmp(picked.name, "spread");
            if (isApp)
            {
                lastApp = picked;
                lastAppFrame = frame;
            }
            else if (generic && lastAppFrame && frame - lastAppFrame < 90 && !fieldNow && !appBottomNow)
                picked = lastApp;
            else if (!generic)
                lastAppFrame = 0;
        }
        {
            const uint8_t* tf = screenImages[0].flags;
            auto is2D = [&](int x, int y) { uint8_t c = LayerClass(tf[y * 256 + x]); return c != LAYER_3D && c != LAYER_BACKDROP; };
            const bool blindMenu = (probeFieldMap < 0 || !rc_probe_last_frame(probeFieldMap) || probeStartMenu < 0) &&
                (probeStartMenu < 0 || !rc_probe_last_frame(probeStartMenu)) && frame >= battleBlindUntil;
            const bool strip = tf && (sectionActive("field") || blindMenu) && !sectionActive("OVY_12") &&
                is2D(0, 152) && is2D(255, 152) && is2D(0, 189) && is2D(255, 189) && LayerClass(tf[170 * 256 + 128]) == LAYER_OBJ &&
                LayerClass(tf[60 * 256 + 128]) == LAYER_3D && LayerClass(tf[100 * 256 + 20]) == LAYER_3D;
            if (appActive("TownMap"))
            {
                lastFlyMapFrame = frame ? frame : 1;
                lastMenuishFrame = 0;
                menuReturn = 0;
            }
            else
            {
                if (appBottomNow) lastFlyMapFrame = 0;
                if (probeActive(probeStartMenu) || appBottomNow) lastMenuishFrame = frame;
            }
            const bool flyReturn = lastFlyMapFrame && frame >= lastFlyMapFrame && frame - lastFlyMapFrame < 90;
            if (probeActive(probeStartMenu) && fieldActive()) menuReturn = 0;
            else if (!flyReturn && strip && merged && ((lastMenuishFrame && frame - lastMenuishFrame < 180) || blindMenu))
                menuReturn = 30;
            else if (menuReturn > 0) menuReturn--;
            const bool menuOpen = merged && !flyReturn && ((probeActive(probeStartMenu) && fieldActive()) || menuReturn > 0);
            hideTop = menuOpen ? 0x18 : 0;
        }
        auto menuScene = [&](const char* n) {
            static const char* const names[] = { "start-menu", "bottom", "bag", "summary", "phone", "pc-box", "map",
                "pokedex", "pokedex-cover", "pokedex-list", "pokedex-page", "mart", "naming" };
            return std::any_of(std::begin(names), std::end(names), [&](const char* m) { return !strcmp(n, m); });
        };
        static std::string shownName, pendingName;
        static int pending = 0;
        auto hgssStrip = [](std::string_view name) {
            return name == "battle-cmd" || name == "battle-moves" || name == "battle-strip";
        };
        const uint32_t* top = screenImages[0].pixels;
        const uint32_t* bot = screenImages[1].pixels;
        if (writing && !shownName.empty())
            pending = 0;
        else if (shownName.empty() || shownName == picked.name || (hgssStrip(shownName) && hgssStrip(picked.name)) ||
                 (!strcmp(picked.name, "start-menu") && menuScene(shownName.c_str())) ||
                 (!strcmp(picked.name, "pokedex-cover") && !shownName.compare(0, 7, "pokedex")) ||
                 (ScreenBlank(top) && ScreenBlank(bot) && !sectionActive("OVY_12") && !sectionActive("OVY_8") &&
                  (menuScene(picked.name) || menuScene(shownName.c_str()))))
        {
            scene = picked;
            shownName = picked.name;
            pending = 0;
        }
        else
        {
            if (pendingName != picked.name) pending = 0;
            pendingName = picked.name;
            int need = shownName == "bottom" && fieldNow ? 1 :
                shownName == "battle-yesno" && pendingName == "battle" ? 2 :
                shownName == "battle-menu" && (pendingName == "top" || pendingName == "battle") ? 40 :
                (shownName == "starter" || shownName == "intro") && pendingName == "top" ? 16 : 4;
            if (++pending >= need)
            {
                scene = picked;
                shownName = picked.name;
                pending = 0;
            }
            else if (pendingName.compare(0, 6, "battle") != 0)
            {
                for (Element& el : scene.items) el.holeCount = 0;
                scene.items.erase(std::remove_if(scene.items.begin(), scene.items.end(),
                    [](const Element& el) { return el.wideOnly; }), scene.items.end());
            }
        }
    }
};
