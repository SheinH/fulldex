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

@FOCUS@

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
@BATTLE_INPUT@
    }

    bool gen4BattleIdleBlind(const ScreenImage* screens)
    {
@IDLE_BLIND@
    }

    bool gen4BattleBlind(float viewWidth, const ScreenImage* screens, Scene& out)
    {
@BLIND@
    }

    Scene Pick(bool cursorInUse, float viewWidth, const ScreenImage* screens)
    {
@PICK@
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
