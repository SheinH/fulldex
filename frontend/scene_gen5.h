// frontend/scene_gen5.h -- written by tools/native/make_scene_gen5.py from main.cpp: do not edit, run it again.
//
// The layouts of Black 2, White 2, Black, White and Platinum chosen from the game functions that ran, as main.cpp's
// pickSceneBw2 chooses them, for a program with no melonDS (eidos's native Black and White, host/fdx_view.cpp).
// Gen5Funcs are main.cpp's Bw2Funcs with their lookup by name; Gen5ScenePicker is pickSceneBw2, the state it keeps
// in main.cpp as its members, and what only the emulator knows handed in (the top screen's fade, the weather's
// particles, Gen 4's battle input). Boundless Black 2's own layouts stay off: the native build plays no ROM hacks.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

#include "funcwatch.h"
#include "merged.h"
#include "gen5strip.h"
#include "bw1.h"
#include "platinum.h"
#include "ds_hack_profiles.h"
#include "regional_profiles.h"
#include "gamecode.h"
#include "scene_settle.h"

struct Gen5Funcs
{
    int field = -1, fieldMenu = -1, bag = -1, battle = -1;
    int battleCommand = -1, battleMove = -1, party = -1, trainerCard = -1, townMap = -1;
    int options = -1, summary = -1, dexList = -1, dexEntry = -1, box = -1;
    // The Options' start (it runs a few frames before the screen's main function), and a 3D
    // cutscene (Demo3D) with whether it is drawn across both screens (its dual camera).
    int optionsInit = -1, demo3D = -1, dual3D = -1;
    // The overworld opening one of the X menu's screens (Options, the Bag, ...) or coming back
    // from one: it runs while the X menu fades out and in again.
    int fieldAppCall = -1, fieldOpen = -1;
    // The Pokedex's opening (Black 2 and White 2); Black and White's has no function of its
    // own, so it is their Pokedex running with neither the list nor an entry up.
    int dexOpen = -1, dexApp = -1;
    int startContinue = -1, confirmDialog = -1, startMain = -1, intro = -1, nameEntry = -1;
    int battleList = -1, battleBag = -1, battleChoice = -1, battleYesNo = -1;
    int battleScenario = -1;     // a Pokestar Studios shoot's SCENARIO, the film's page on the touch screen
    int battleLines = -1;        // a shoot's choice of lines, in speech bubbles on the touch screen
    int theaterCount = -1, theaterBriefing = -1, theaterCredits = -1; // Pokestar Studios' theater around a film
    int battleYesNoPoll = -1;
    int setupSingle = -1, setupDouble = -1, setupTriple = -1, setupRotation = -1;
    std::vector<int> setupOther; // the other kinds of battle (multi, link), where named
    int fieldmap = -1;           // the overworld, every frame
    int save = -1, saveWrite = -1;
    int saveCrc = -1;            // the save's checksums, worked out before it is written
    std::vector<int> levelUpWin; // the level-up window in a battle (BtlvCore_Wait*LevelUp*)
    int battleTarget = -1;       // choosing a move's target (double, triple, rotation battles)
    int evolution = -1;          // the evolution scene, which the battle fades out into
    // The bar of Poke Balls (each side's party) that slides in as a trainer battle starts,
    // across the places of the HP boxes: made, its task each frame, removed.
    int ballBarCreate = -1, ballBarTask = -1, ballBarDelete = -1;
    int dowsing = -1, dowsingSub = -1; // the Dowsing Machine's rods on the touch screen (#365)
    int cgearPower = -1;         // the C-Gear's turn on / turn off question, on the touch screen alone
    std::vector<int> weatherObj; // the weathers with particles (see Scene::weatherObj)

    // (main.cpp's lookup: the names it finds are added to names, the functions to watch.)
    void Find(FuncWatch& funcWatch, std::vector<std::string>& bw2Names)
    {
        Gen5Funcs& bw2 = *this;
        auto bw2Find = [&](const char* name) {
            bw2Names.push_back(name);
            return funcWatch.Find(name);
        };
        bw2.field = bw2Find("FieldmapProc_Update");     // the overworld, every frame
        bw2.fieldMenu = bw2Find("EventFieldMenu_Callback"); // the X menu over the overworld
        bw2.bag = bw2Find("ItemMenuProc_Main");         // the Bag
        bw2.battle = bw2Find("BtlMain_ProcMain");       // any battle
        bw2.battleCommand = bw2Find("BtlvCore_WaitCommandSelect"); // FIGHT / BAG / POKEMON / RUN
        bw2.battleMove = bw2Find("BtlvCore_WaitMoveSelect");       // the four moves
        bw2.party = bw2Find("PokeListProc_Main");       // the party
        bw2.trainerCard = bw2Find("TrainerCard_Main");
        bw2.townMap = bw2Find("TownMap_ProcMain");      // the town map and Fly
        bw2.options = bw2Find("ConfigPanel_Main");      // Options
        bw2.optionsInit = bw2Find("ConfigPanel_Init");
        bw2.demo3D = bw2Find("Demo3D_Main");
        bw2.dual3D = bw2Find("Demo3DEngine_SetDual3DCamera");
        bw2.fieldAppCall = bw2Find("EventFieldAppCall_Callback");
        bw2.fieldOpen = bw2Find("EventFieldOpen_Callback");   // the overworld loading again after a screen
        bw2.summary = bw2Find("PStatus_ProcMain");      // a Pokemon's summary
        bw2.dexList = bw2Find("ZknListSeq_Main");       // the Pokedex list
        bw2.dexEntry = bw2Find("ZukanDetail_Main");     // a Pokedex entry
        bw2.dexOpen = bw2Find("ZukanOpen_Main");        // the Pokedex's opening
        bw2.dexApp = bw2Find("ZUKAN_Update");           // Black and White's Pokedex, all of it
        bw2.box = bw2Find("Box2Proc_Main");             // the PC's boxes
        bw2.startContinue = bw2Find("StartMenu_Continue"); // CONTINUE chosen on the start menu
        bw2.startMain = bw2Find("StartMenu_Main");      // the start menu (CONTINUE, NEW GAME, ...)
        bw2.intro = bw2Find("IntroProc_Main");          // a new game's introduction (the professor)
        bw2.nameEntry = bw2Find("NameEntry_ProcMain");  // entering a name (the keyboard)
        bw2.confirmDialog = bw2Find("ConfirmDialog_Update"); // a YES / NO question
        bw2.battleList = bw2Find("BPlistMain_Task");    // the party in a battle (POKEMON, or after fainting)
        bw2.battleBag = bw2Find("BBagMain_Task");       // the Bag in a battle
        bw2.battleChoice = bw2Find("BChoiceMain_Task"); // a choice on the touch screen in a battle
        bw2.battleScenario = bw2Find("BtlvCore_WaitScenario"); // a shoot's SCENARIO (Pokestar Studios)
        bw2.battleLines = bw2Find("BtlvCore_WaitChoice");      // a shoot's lines to choose from
        bw2.theaterCount = bw2Find("PkwdCount_Main");          // a film's countdown, the studio's logo, its title
        bw2.theaterBriefing = bw2Find("PkwdBriefing_Main");    // the narrator setting a film's scene, the audience below
        bw2.theaterCredits = bw2Find("PkwdBriefing_CreditsMain"); // the cast rolling up after it
        bw2.battleYesNo = bw2Find("BtlvInput_YesNoTask"); // YES / NO in a battle ("Use next Pokemon?")
        // The opening task ends before the player answers. The poll lasts for the question.
        bw2.battleYesNoPoll = bw2Find("BtlvCore_PollYesNo");
        bw2.setupSingle = bw2Find("BtlMain_SetupAloneSingle"); // which kind of battle starts
        bw2.setupDouble = bw2Find("BtlMain_SetupAloneDouble");
        bw2.setupTriple = bw2Find("BtlMain_SetupAloneTriple");
        bw2.setupRotation = bw2Find("BtlMain_SetupAloneRotation");
        for (const char* f : { "BtlMain_SetupAloneMulti", "BtlMain_SetupCommSingle", "BtlMain_SetupCommDouble",
                               "BtlMain_SetupCommTriple", "BtlMain_SetupCommRotation" })
            bw2.setupOther.push_back(bw2Find(f));
        bw2.fieldmap = bw2Find("FieldmapProc_Update");
        bw2.save = bw2Find("EventSave_Callback");       // SAVE from the X menu, until it is done
        // Waits for the save memory: while the game writes its save it does nothing else, for
        // over a second, not even the overworld (see the save layout).
        bw2.saveWrite = bw2Find("CARD_WaitBackupAsync");
        // Boundless Black 2's 1 MB save is checked (CRC-16) and written in turns that stop the
        // game for up to two seconds each, a new game's introduction's too (it saves the new
        // game while the professor talks): nothing else runs then but these two.
        bw2.saveCrc = bw2Find("MATH_CalcCRC16CCITT");
        bw2.battleTarget = bw2Find("BtlvCore_WaitTargetSelect");
        bw2.evolution = bw2Find("ShinkaDemo_Main");
        bw2.ballBarCreate = bw2Find("BtlvBGauge_Create");
        bw2.ballBarTask = bw2Find("BtlvBGauge_SlideTask");
        bw2.ballBarDelete = bw2Find("BtlvBGauge_Delete");
        bw2.dowsing = bw2Find("Dowsing_Update");
        bw2.dowsingSub = bw2Find("FieldSubscreen_Dowsing_Update");
        bw2.cgearPower = bw2Find("FieldSubscreen_CGearPowerOnOff_Update");
        for (const char* f : { "BtlvCore_WaitLevelUpWin", "BtlvCore_WaitLevelUpStats", "BtlvCore_WaitCloseLevelUpWin" })
            bw2.levelUpWin.push_back(bw2Find(f));
        // The weathers with particles, each running in its own overlay (75: snow, 76: rain, 77:
        // sandstorm; pokebw2's include/field/weather_*.h) while it fades in, lasts and fades out.
        for (const char* w : { "Flake", "Blizzard", "Flutter", "Speck", "Rain", "Thunder", "GustyRain", "Sandstorm" })
            for (const char* phase : { "_Main", "_FadeIn", "_FadeOut" })
                bw2.weatherObj.push_back(bw2Find((std::string(w) + phase).c_str()));
    }
};

// Black 2 and White 2's Pokedex list in a wide view: beside the column of both screens, their
// background continued to the view's edges. The rows that are plain across (the title bar, the
// band with the picture, the button bar) are their edge column stretched; the grid (cells of 8
// pixels, the same on both screens) is copies of an empty stretch of it, 32 pixels from the top
// screen's left edge, which the list never reaches.
inline void Bw2DexSides(Scene& sc, float viewWidth)
{
    if (sc.items.size() < 2) return;
    const Element& top = sc.items[0];
    const float k = top.scale, x0 = top.dx, x1 = x0 + 256 * k, L = 128 - viewWidth / 2, R = 128 + viewWidth / 2;
    const float topY = top.dy, botY = sc.items[1].dy;
    const bool crisp = top.crisp;
    struct Band
    {
        int screen, y, h, gridY; // gridY < 0: plain rows
    };
    static const Band bands[] = {
        { 0, 0, 49, -1 }, { 0, 49, 127, 49 }, { 0, 176, 16, 176 },
        { 1, 0, 16, 176 }, { 1, 16, 80, -1 }, { 1, 96, 72, 56 }, { 1, 168, 24, -1 },
    };
    auto put = [&](Element e, float x, float y, float stretch) {
        e.dx = x;
        e.dy = y;
        e.scale = k;
        e.stretchX = stretch;
        e.crisp = crisp;
        sc.items.push_back(e);
    };
    for (const Band& b : bands)
    {
        const float y = (b.screen ? botY : topY) + b.y * k;
        if (b.gridY < 0)
        {
            put(Crop(b.screen, 0, b.y, 1, b.h), L - 1, y, (x0 - L + 1) / k);
            put(Crop(b.screen, 255, b.y, 1, b.h), x1, y, (R + 1 - x1) / k);
            continue;
        }
        const float tw = 32 * k;
        for (float x = x0 - tw; x > L - tw; x -= tw) put(Crop(0, 0, b.gridY, 32, b.h), x, y, 1);
        for (float x = x1; x < R; x += tw) put(Crop(0, 0, b.gridY, 32, b.h), x, y, 1);
    }
}

// Their Pokedex cover: only the Poke Ball on the touch screen. In a wide view it is
// scaled so the red that met the DS's left and right edges meets the view's edges
// (a little of the top and bottom is cropped). Gaps stay the grey around it, not
// the white flash that ends the opening.
inline void Bw2DexCover(Scene& sc, float viewWidth, const ScreenImage* screens)
{
    sc.name = "pokedex-open";
    const float L = 128 - viewWidth / 2;
    const float k = viewWidth > 256 ? viewWidth / 256.0f : 1.0f;
    Element ball = FullScreen(1);
    ball.dx = L;
    ball.dy = 96 - 192 * k / 2;
    ball.scale = k;
    sc.items = { ball };
    if (viewWidth <= 256 || !screens || !screens[1].pixels) return;
    const uint32_t c = screens[1].pixels[1 * 256 + 1] & 0xFFFFFF;
    const int r = (c >> 16) & 0xFF, g = (c >> 8) & 0xFF, b = c & 0xFF;
    static uint32_t side = 0x495151;
    if (r <= 90 && g <= 100 && b <= 100) side = c;
    sc.items.insert(sc.items.begin(), FillRect(L - 1, -1, (int)std::ceil(viewWidth) + 3, 194, side));
}


struct Gen5ScenePicker
{
    FuncWatch& funcWatch;
    PtFuncs& pt;
    Gen5Funcs& bw2;
    Bw1Layouts& bw1;
    int& battleButtons;
    bool& manualFlip;
    bool& wantBottom;
    bool& cgearHidden;
    bool& touchLargeNow;
    uint32_t& frame;
    uint32_t& battleStripUntil;
    const std::string& gameCode;
    bool& ptDexBtns;
    int& contestDressFunc;
    int& musicalDressFunc;
    std::function<bool()> topScreenFaded;
    std::function<bool()> weatherParticles;
    std::function<Scene(float, const ScreenImage*)> gen4BattleInput;

    // pickSceneBw2's own state in main.cpp
    Scene lastKnownBw2;
    uint32_t lastKnownBw2Frame = 0;
    Element bw2BoxesTop = {};
    std::vector<Element> bw2Boxes;
    uint32_t bw2BoxesFrame = 0;
    uint32_t lastBw2SpecialFrame = 0;
    int bw2ChoiceMissing = 0;
    uint32_t bw2LinesFrame = 0;
    Gen5Strip::Black2MegaNav bw2MegaNav;
    // (Platinum's Underground swaps the screens: the top one shown by engine B.)
    bool topOnEngineA = true;
    // (Boundless Black 2: none here.)
    bool boundlessPresentation = false;
    std::vector<int> boundlessDex, boundlessWarp, boundlessCinema;
    bool boundlessWatched(const std::vector<int>&, unsigned) const { return false; }

    Scene Pick(float viewWidth, const ScreenImage* screens)
    {
        ptDexBtns = false;
        Scene sc;
        sc.smartEdges = true;
        auto only = [&](const char* name, int screen) {
            sc.name = name;
            sc.items = { FullScreen(screen) };
        };
        const bool wideView = viewWidth >= 300;
        // The world is widened on any view wider than the DS's own (3:2 screens showed it 4:3
        // with black bars beside it); wideView still decides where menus and buttons go, which
        // needs the room.
        const bool worldWide = viewWidth > 256.5f;
        // A panel of touch-screen controls in the lower right corner of the view, below the
        // player's HP box (whose numbers end at y 132), over the empty right part of the
        // message box, keeping the game's own arrangement so that the D-pad moves the
        // highlight where it looks like it should.
        auto cornerPanel = [&](Element crop, float scale, float inset = 0, bool moves = false) { // (inset: room left at its right)
            const float pad = 2;
            const float w = crop.sw * scale, h = crop.sh * scale;
            const float x = (wideView ? 128 + viewWidth / 2 : 256.0f) - w - pad - 2 - inset;
            const float y = 192 - h - pad - 1;
            sc.items.push_back(FillRect(x - pad, y - pad, (int)(w + 2 * pad), (int)(h + 2 * pad), 0x14141C));
            sc.items.back().border = true;
            crop.dx = x;
            crop.dy = y;
            crop.scale = scale;
            // (Boundless Black 2's moves beside its Mega Evolution button: Gen5Strip::MovesPiece.)
            if (moves) Gen5Strip::MovesPiece(sc, crop);
            else sc.items.push_back(crop);
        };
        // The edges of the view the bottom screen fills when it stands against the right edge.
        const float viewLeft = 128 - viewWidth / 2, viewRight = 128 + viewWidth / 2;
        // Platinum's screens other than battles and the overworld (frontend/platinum.h). False
        // for a screen it has no layout for.
        auto ptApp = [&]() {
            auto ran = [&](int f) { return funcWatch.Ran(f, 2); };
            // One screen at full height, the bars beside it in colours from its edges.
            auto alone = [&](const char* name, int screen) {
                only(name, screen);
                sc.softBars = true;
            };
            if (ran(pt.party))
            {
                // The top screen; the touch screen only has Poke Balls. (Its edges are bands of
                // blue that would turn to streaks: one blue beside it instead.)
                only("party", 0);
                sc.bgScreen = 0;
                sc.bgX = 1;
                sc.bgY = 140;
                // (That blue is the band beside each Pokemon in the left column, but the chosen one's orange frame covers
                // its band: the first band that isn't orange, #245.)
                if (screens)
                    for (const int y : { 140, 92, 28 })
                    {
                        const uint32_t c = screens[0].pixels[y * 256 + 1];
                        if ((int)((c >> 16) & 0xFF) <= (int)(c & 0xFF) + 40) { sc.bgY = y; break; }
                    }
            }
            else if (ran(pt.bag)) alone("bag", 0);       // the touch screen: the pockets, which LEFT and RIGHT reach
            else if (ran(pt.summary)) alone("summary", 0);
            else if (ran(pt.options)) alone("options", 0);
            else if (ran(pt.journal)) alone("journal", 0);
            else if (ran(pt.moveReminder)) alone("move-reminder", 0);
            else if (ran(pt.townMap)) alone("map", 0);   // the touch screen: a zoom button
            else if (ran(pt.dex))
            {
                // The list beside its three buttons (SEARCH, SWITCH, CHECK), not the Poke Ball:
                // a click on the ball was turning it and scrolling the list. Y, X and A still
                // press those buttons. A page (no list buttons) keeps both screens.
                ptDexBtns = wideView && screens && PtFuncs::DexListButtons(screens[1].pixels);
                if (ptDexBtns)
                {
                    // List beside SEARCH / SWITCH / CHECK. B QUIT sits on the touch screen's
                    // top right (over the ball we dropped); a 140-wide crop clips it to "B Q",
                    // so it is cut out and placed in the empty header above SEARCH. The list
                    // is cropped to its scrollbar, its header grey continues across the button
                    // bar, and the buttons overlap by one pixel, so the join is not a hairline.
                    const int quitX = 114, quitW = 52, quitH = 16, btnW = 140, listW = 253;
                    Element list = Crop(0, 0, 0, listW, 192);
                    Element body = Crop(1, 0, quitH, btnW, 192 - quitH);
                    Element quit = Crop(1, quitX, 0, quitW, quitH);
                    Element bar = Crop(0, listW - 2, 0, 2, quitH);
                    const float k = std::min(1.0f, viewWidth / (float)(listW + btnW));
                    const float L = 128 - (listW + btnW) * k / 2;
                    const float dy = 96 - 192 * k / 2;
                    list.scale = body.scale = quit.scale = bar.scale = k;
                    list.dx = L;
                    body.dx = L + listW * k - k;
                    bar.dx = body.dx;
                    quit.dx = body.dx + 10 * k;
                    list.dy = bar.dy = quit.dy = dy;
                    body.dy = dy + quitH * k;
                    bar.stretchX = (btnW + 1) / 2.0f;
                    list.crisp = body.crisp = quit.crisp = bar.crisp = true;
                    sc.name = "pokedex";
                    sc.items = { list, bar, body, quit };
                }
                else
                    sc = Stack("pokedex", { Crop(0, 0, 0, 256, 192), Crop(1, 0, 0, 256, 192) }, true, viewWidth);
            }
            else if (ran(pt.trainerCard))
                // The card and its badges.
                sc = Stack("trainer-card", { Crop(0, 0, 0, 256, 192), Crop(1, 0, 0, 256, 192) }, true, viewWidth);
            else if (ran(pt.box))
                sc = Stack("pc-box", { Crop(0, 0, 0, 256, 192), Crop(1, 0, 0, 256, 192) }, true, viewWidth);
            else if (ran(pt.naming))
                // The question (the top screen's message box) above the name and the keyboard.
                sc = Stack("naming", { Crop(0, 0, 144, 256, 48), Crop(1, 0, 0, 256, 192) }, false, viewWidth);
            else if (ran(pt.evolution) || ran(pt.eggHatch)) alone("evolution", 0);
            else if (ran(pt.intro))
            {
                // A new game's introduction: Professor Rowan, his words and the pages on the
                // controls are all on the top screen; the touch screen only has a pattern, except
                // for his two questions answered by a touch (PtFuncs::IntroTouch). For those, the
                // YES / NO buttons or the Poke Ball are cut out of the touch screen and stand at
                // the right edge of the view, above the message box (y 144 on), touchable.
                alone("intro", 0);
                const int touch = screens ? PtFuncs::IntroTouch(screens[1].pixels) : 0;
                if (touch)
                {
                    Element crop = touch == PtFuncs::INTRO_YESNO ? Crop(1, 94, 64, 54, 74) : Crop(1, 56, 24, 146, 148);
                    const float scale = touch == PtFuncs::INTRO_YESNO ? 1.0f : 0.6f;
                    const float pad = 2, w = crop.sw * scale, h = crop.sh * scale;
                    const float x = (wideView ? viewRight : 256.0f) - w - pad - 2, y = 72 - h / 2;
                    sc.items.push_back(FillRect(x - pad, y - pad, (int)(w + 2 * pad), (int)(h + 2 * pad), 0x14141C));
                    sc.items.back().border = true;
                    crop.dx = x;
                    crop.dy = y;
                    crop.scale = scale;
                    sc.items.push_back(crop);
                    sc.name = "intro-touch";
                }
            }
            else if (ran(pt.starter))
            {
                // The briefcase on the grass, in 3D: widened like the world.
                only("starter", 0);
                sc.wide = worldWide;
            }
            else return false;
            return true;
        };
        if (cgearHidden)
        {
            // CONTINUE, while the C-Gear's question is answered unseen (see where keys are
            // sent to the game): black, as the fade out of the start menu ends.
            sc.name = "continue";
            sc.items = { FillRect(viewLeft - 1, 0, (int)viewWidth + 3, 192, 0x000000) };
            return sc;
        }
        // Keep the stock layout for cinematics: never add a touch-screen inset.
        // Apply only in the cinematic itself, not over another live application.
        const bool boundlessFilm = boundlessPresentation && boundlessWatched(boundlessCinema, 3) &&
            !funcWatch.Ran(bw2.battle, 3) && !funcWatch.Ran(bw2.fieldMenu, 3);
        const bool dualCutscene = !bw1.on && !pt.on && funcWatch.Ran(bw2.demo3D, 3) && funcWatch.Ran(bw2.dual3D, 30) &&
            !funcWatch.Ran(bw2.battle, 3) && !funcWatch.Ran(bw2.fieldMenu, 3);
        if (manualFlip)
            // The player asked for the other screen (right stick click, F1): an escape hatch
            // for whatever a layout leaves out.
            only("manual", wantBottom ? 0 : 1);
        else if ((pt.on && funcWatch.Ran(pt.naming, 2)) || funcWatch.Ran(bw2.nameEntry, 2))
            // The keyboard, below the question it answers. Ahead of the battles: naming a
            // Pokemon just caught opens the keyboard while the battle still runs underneath,
            // and the battle's layout then hid the keyboard, leaving nothing to answer with
            // (GitHub #63).
            sc = Stack("naming", { Crop(0, 0, 144, 256, 48), Crop(1, 0, 0, 256, 192) }, false, viewWidth);
        else if (dualCutscene)
            // A 3D cutscene drawn across both screens as one tall picture (its dual camera: the
            // Plasma Frigate rising out of Driftveil's bay, Kyurem and Zekrom in the Giant Chasm,
            // Zekrom forming again): the top screen above the touch screen, as the DS has them, for
            // all of it. It was the two side by side, the picture cut in two, and one screen alone
            // whenever the other was white or black, in a flash or a fade. (A cutscene on the top
            // screen alone stays one screen, below.)
            sc = Stack("cutscene-both", { Crop(0, 0, 0, 256, 192), Crop(1, 0, 0, 256, 192) }, false, viewWidth);
        else if (boundlessFilm && screens &&
                 (ScreenBlank(screens[1].pixels) || ScreenBlank(screens[0].pixels)))
        {
            const int screen = ScreenBlank(screens[0].pixels) ? 1 : 0;
            only("one-screen", screen);
        }
        else if (pt.on && funcWatch.Ran(pt.battle, 2))
        {
            // Platinum: a battle. Its Bag and party are touch-screen pages; its commands and
            // moves are SoulSilver's, drawn alike (gen4BattleInput); otherwise the top screen,
            // its background continued to the view's edges (battlewide.h).
            const bool bottomBlank = !screens || ScreenBlank(screens[1].pixels);
            if (funcWatch.Ran(pt.battleBag, 2) || funcWatch.Ran(pt.battleParty, 2))
                only("battle-submenu", 1);
            else if (screens && (funcWatch.Ran(pt.battleInput, 2) || (frame < battleStripUntil && !bottomBlank)))
                sc = gen4BattleInput(viewWidth, screens);
            else
            {
                only("battle", 0);
                sc.edgeFill = true;
            }
        }
        else if (pt.on && funcWatch.Ran(pt.saving, 8) && lastKnownBw2Frame)
            // Platinum writing its save: for a few seconds nothing else runs, not even the
            // overworld; the layout that was up stays.
            return lastKnownBw2;
        else if (pt.on && ptApp())
            ; // Platinum's other screens (ptApp, above)
        else if (pt.on && funcWatch.Ran(pt.field, 16) && !topOnEngineA)
        {
            // The Underground: the game swaps the screens there, the world on the touch screen
            // (tapped to send out the radar's ping, and its own messages and menus drawn over it)
            // and the radar on the top one: its map (x 55-200, y 4-141) over a grid. The world
            // widened across the view as the overworld is (the compositor goes by the first
            // piece's screen), and the radar's map over its top left corner.
            const float left = 128 - viewWidth / 2, gap = 4;
            sc.name = "underground";
            sc.items = { FullScreen(1) };
            sc.wide = worldWide;
            // (Its wireless signal icon in the top right corner, x 232-255, y 0-19, is left out of
            // the world's piece and drawn as a piece of its own: continued to the view's edge, as
            // the world piece's edges are, it would be drawn out as a line.)
            {
                Element& world = sc.items[0];
                world.holeCount = 1;
                const int icon[4] = { 232, 0, 256, 20 };
                std::copy(icon, icon + 4, world.holes[0]);
                Element ic = Crop(1, 232, 0, 24, 20);
                ic.dx = 232;
                ic.dy = 0;
                ic.drop = LAYER_3D | LAYER_BACKDROP;
                ic.crisp = true;
                sc.items.push_back(ic);
            }
            Element map = Crop(0, 55, 4, 146, 138);
            map.scale = 0.5f;
            map.dx = std::max(left + gap, -146 * map.scale / 2);
            map.dy = gap;
            sc.items.push_back(map);
            // (Without the widescreen picture, the bars beside the world in its earth colour.)
            sc.bgColor = 0xAE695D;
        }
        else if (pt.on && funcWatch.Ran(pt.field, 16))
        {
            // The overworld, the X menu and anything else over it on the top screen, the
            // world widened; the Poketch on the touch screen is left out (the right stick
            // click shows it).
            only("top", 0);
            sc.wide = worldWide;
            sc.weatherObj = pt.Weather(funcWatch, 4); // rain, snow, ...: repeated to the view's edges
            static const bool noWeatherFix = getenv("SSR_TEST_NO_WEATHER_FIX") != nullptr; // (tests: the before picture)
            sc.weatherBg = !noWeatherFix && pt.AnyRan(funcWatch, pt.dustBg, 4) ? LAYER_BG2 : 0;
            // (A weather's shade over the whole screen leaves the first and last columns unshaded: they take their
            // neighbours' colours, so no dark line runs down the edges of the 4:3 picture.)
            if (!noWeatherFix && screens && screens[0].pixels && pt.AnyRan(funcWatch, pt.shadeBg, 4))
            {
                uint32_t* px = const_cast<uint32_t*>(screens[0].pixels);
                for (int y = 0; y < 192; y++) { px[y * 256] = px[y * 256 + 1]; px[y * 256 + 255] = px[y * 256 + 254]; }
            }
            if (getenv("SSR_LAYER_HIST") && frame % 60 == 0 && screens && screens[0].flags)
            {
                int n[16] = {}, edge[16] = {};
                for (int i = 0; i < 256 * 192; i++) { const int c = LayerClass(screens[0].flags[i]) & 15; n[c]++; if ((i & 255) < 8 || (i & 255) > 247) edge[c]++; }
                fprintf(stderr, "[layers] frame %u weather %d:", (unsigned)frame, (int)sc.weatherObj);
                for (int i = 1; i < 16; i++) if (n[i]) fprintf(stderr, " bg%d=%d (edges %d)", i, n[i], edge[i]);
                fprintf(stderr, "\n");
            }
            if (wideView && funcWatch.Ran(pt.startMenu, 2))
            {
                // The X menu (its box x 154-253, y 0-181 of the top screen) stands against the
                // view's right edge, as the game has it against the screen's, with the world
                // where it was.
                sc.name = "start-menu";
                Element& top = sc.items[0];
                top.holeCount = 1;
                const int box[4] = { 152, 0, 256, 184 };
                std::copy(box, box + 4, top.holes[0]);
                Element m = Crop(0, box[0], box[1], box[2] - box[0], box[3] - box[1]);
                m.dx = viewRight - (box[2] - box[0]);
                m.dy = box[1];
                m.drop = LAYER_3D | LAYER_BACKDROP;
                m.crisp = true;
                m.wideOnly = true;
                sc.items.push_back(m);
            }
        }
        else if (funcWatch.Ran(bw2.theaterCount, 2) || funcWatch.Ran(bw2.theaterBriefing, 2) ||
                 funcWatch.Ran(bw2.theaterCredits, 2))
            // Pokestar Studios' theater around a film: its countdown, the studio's logo and the
            // film's title (PkwdCount), the narrator setting the scene (PkwdBriefing) and the cast
            // rolling up after it, on the top screen, the audience in their seats on the touch
            // screen. The film's screen alone at full height between black bars, as a cinema shows
            // it: the two screens side by side gave the audience half the view, and the countdown
            // flicked to them and back. (The film itself is the battle, below.)
            only("pokestar-theater", 0);
        else if (funcWatch.Ran(bw2.battle, 2) && (funcWatch.Ran(bw2.battleList, 2) || funcWatch.Ran(bw2.battleBag, 2) ||
                                                 funcWatch.Ran(bw2.battleScenario, 2)))
        {
            // The party (after POKEMON, or to send out the next one after fainting), the Bag or a
            // Pokestar Studios shoot's SCENARIO (the film's title, plot, mission, script and cast):
            // a whole touch-screen page, shown as it is. As it fades in and out the touch screen
            // is one colour (black) for a few frames: the battle stays on screen for those, its HP
            // boxes where it had them, rather than the whole view going black.
            only("battle-list", 1);
            if (!bw1.on && screens && Gen5Strip::OneColour(screens[1]))
            {
                sc.items = { FullScreen(0) };
                sc.wide = worldWide;
                if (funcWatch.CurrentFrame() - bw2BoxesFrame < 600 && !topScreenFaded())
                    Gen5Strip::KeepBoxes(sc, bw2BoxesTop, bw2Boxes, 1);
            }
        }
        else if (funcWatch.Ran(bw2.battle, 2) && funcWatch.Ran(bw2.battleLines, 4))
        {
            // A Pokestar Studios shoot's choice of lines, in speech bubbles down the whole touch
            // screen: below the message box they answer, every bubble whole (StudioLinesScene).
            // Until the bubbles are there (the idle Poke Ball, then black, then a fade in) and
            // once they have gone, the battle stays on screen, as for the pages above.
            const uint32_t now = funcWatch.CurrentFrame();
            if (screens && (Gen5Strip::StudioBubblesShown(screens[1]) ||
                            (bw2LinesFrame && now - bw2LinesFrame <= 2 && Gen5Strip::StudioBubblesShown(screens[1], true))))
            {
                sc = StudioLinesScene(viewWidth);
                bw2LinesFrame = now;
            }
            else
            {
                only("studio-lines", 0);
                sc.wide = worldWide;
                if (now - bw2BoxesFrame < 600 && !topScreenFaded())
                    Gen5Strip::KeepBoxes(sc, bw2BoxesTop, bw2Boxes, 1);
            }
        }
        else if (funcWatch.Ran(bw2.battle, 2) && (funcWatch.Ran(bw2.battleChoice, 4) ||
            funcWatch.Ran(bw2.battleYesNo, 4) || funcWatch.Ran(bw2.battleYesNoPoll, 1)))
        {
            // A question in the battle ("Will you switch your Pokemon?"), its two answers on the
            // touch screen: the arena as wide as the battle's, its HP boxes where the battle had
            // them a moment ago, and with BATTLE BUTTONS at STRIP the answers on the message box's
            // band in their own shapes, as the moves are (Gen5Strip::ChoiceBars), once they are in
            // their places. A choice drawn some other way (its bars not in their places for half
            // a second) keeps the rectangular pieces cut here. (Black and White: frontend/bw1.h.)
            sc = BattleChoiceScene(viewWidth);
            sc.wide = worldWide;
            if (!bw1.on && screens)
            {
                if (funcWatch.CurrentFrame() - bw2BoxesFrame < 600 && !topScreenFaded())
                    Gen5Strip::KeepBoxes(sc, bw2BoxesTop, bw2Boxes, 1);
                if (battleButtons == 1 || battleButtons == 4)
                {
                    const Scene cut = sc;
                    if (Gen5Strip::ChoiceBars(sc, (wideView ? 128 + viewWidth / 2 : 256.0f) - 2, screens, 147, 42))
                        bw2ChoiceMissing = 0;
                    else if (++bw2ChoiceMissing > 30)
                        sc = cut;
                }
            }
        }
        else if (funcWatch.Ran(bw2.battle, 2))
        {
            // The battle is drawn in 3D on the top screen, so the widescreen renderer shows
            // more of the arena; the messages are 2D and stay where they are.
            only("battle", 0);
            sc.wide = worldWide;
            // A single battle on a wide view: the HP boxes keep the game's own places but against
            // the view's edges, as the game has them against the screen's: the enemy's in the
            // upper left, the player's in the lower right, above the touch-screen panel. Where
            // they were, the wide arena shows. A double, triple or rotation battle keeps the
            // game's own places.
            int kind = 0; // 1 single, 2 another kind, 0 not seen (a snapshot loaded mid-battle)
            uint32_t seen = 0;
            const int setups[4] = { bw2.setupSingle, bw2.setupDouble, bw2.setupTriple, bw2.setupRotation };
            for (int k = 0; k < 4; k++)
                if (funcWatch.LastFrame(setups[k]) > seen)
                {
                    seen = funcWatch.LastFrame(setups[k]);
                    kind = k == 0 ? 1 : 2;
                }
            for (int f : bw2.setupOther)
                if (funcWatch.LastFrame(f) > seen) { seen = funcWatch.LastFrame(f); kind = 2; }
            // A setup from before the overworld last ran was an earlier battle's: this one started
            // some other way (Black and White's multi battles, with a partner, have no named setup)
            // and is told by its boxes below, not taken for the last battle's kind (GitHub #112).
            if (kind && funcWatch.LastFrame(bw2.fieldmap) > seen) kind = 0;
            if (!kind && screens && screens[0].flags)
                // Not seen: told by its boxes (a single battle has one at each of their places).
                kind = Gen5Strip::BattleKindByBoxes(screens[0].flags);
            // (The compositor leaves the boxes where they are in any frame without the wide arena.)
            // The player's box is lifted this much, to clear the corner panel's frame (and, with
            // the buttons on the message box, STRIP, to make room for the row of the party's balls
            // under it, above the FIGHT! plate).
            const int BattleBoxLift = !bw1.on && (battleButtons == 1 || battleButtons == 4) ? 8 : 4;
            // (Boundless Black 2's TERRAIN and WEATHER tabs in the view's top left corner, 33 rows at 0.72 from
            // row 2, and a little room under them.)
            constexpr int BoundlessTabsHeight = 28;
            // How much of a part of the top screen is 2D, in tenths: where the HP boxes are, some
            // of it; none when the boxes are not shown (the screen going black into an evolution,
            // where the wide arena can still show the last picture through the holes); nearly all
            // under a layer over the whole screen. The boxes move while either side has some (a
            // side whose Pokemon have all fainted has none) and neither is covered.
            auto tenths2D = [&](int x0, int y0, int x1, int y1) {
                if (!screens || !screens[0].flags) return 5;
                int n = 0;
                for (int y = y0; y < y1; y++)
                    for (int x = x0; x < x1; x++)
                    {
                        const uint8_t cl = LayerClass(screens[0].flags[y * 256 + x]);
                        n += cl != LAYER_3D && cl != LAYER_BACKDROP;
                    }
                return n * 10 / ((x1 - x0) * (y1 - y0));
            };
            const int foes2D = tenths2D(0, 4, 124, 70), mine2D = tenths2D(136, 78, 256, 147);
            // (And not with the screen as it is shown black there: the battle fading out into an
            // evolution, with the boxes still in place underneath.)
            auto lit = [&](int x0, int y0, int x1, int y1) {
                if (!screens || !screens[0].pixels) return true;
                int n = 0;
                for (int y = y0; y < y1; y++)
                    for (int x = x0; x < x1; x++)
                    {
                        const uint32_t c = screens[0].pixels[y * 256 + x];
                        n += ((c >> 16) & 0xFF) + ((c >> 8) & 0xFF) + (c & 0xFF) > 48;
                    }
                return n * 20 > (x1 - x0) * (y1 - y0);
            };
            // (Nor under a move's background over the whole screen in 2D, Agility's streaks or Psychic's
            // waves: a background at both of the screen's edges on half the rows or more, where in a battle
            // only the message's box reaches them. Where the boxes were, the waves were cut out, the black
            // of the arena behind them, and shown again at the view's edges.)
            int edgeBg[2] = {};
            if (screens && screens[0].flags)
                for (int y = 0; y < 192; y++)
                    for (int side = 0; side < 2; side++)
                        edgeBg[side] += (LayerClass(screens[0].flags[y * 256 + (side ? 255 : 0)]) & 0x0F) != 0;
            // (Agility's yellow streaks are 3D, in front of its blue background: that is at the edges on 100 to
            // 192 rows; in a battle the message's box alone, 42.)
            const bool fullBg = edgeBg[0] >= 90 && edgeBg[1] >= 90;
            // A Pokestar Studios film played in the theater (Gen5Strip::FilmLetterbox): it has no HP
            // boxes; the pieces moved for them cut the film's cut-ins (its actors' portraits, sprites
            // over most of the screen) into pieces and moved them about. Its black bands go across
            // the view (below).
            int filmTop = 0, filmBottom = 192;
            const bool film = worldWide && screens && !bw1.on && Gen5Strip::FilmLetterbox(screens[0], filmTop, filmBottom);
            const bool boxesShown = !film && (foes2D >= 1 || mine2D >= 1) && foes2D < 9 && mine2D < 9 && !fullBg
                && (lit(0, 4, 124, 70) || lit(136, 78, 256, 147)) && !funcWatch.Ran(bw2.evolution, 2)
                // (Nor while the bars of Poke Balls are up as a trainer battle starts: they cross
                // the boxes' places, and moving those cut the bars into pieces. The battle keeps
                // the screen's own places then, before the boxes come in.)
                && !(funcWatch.Ran(bw2.ballBarTask, 3) || funcWatch.LastFrame(bw2.ballBarCreate) > funcWatch.LastFrame(bw2.ballBarDelete));
            // ... or the top screen darkened or whitened (master brightness): the holes would show
            // the wide arena at full brightness through it.
            const bool fading = topScreenFaded();
            // (Boundless Black 2's boxes stay at the view's edges through its moves' and stat changes'
            // effects too (BtlvCore_WaitMoveEffect, BtlvCore_WaitRankEffect, BtlvScu_WaitMoveEffect). They
            // went back to the screen's own places for as long as an effect ran, in every turn, and jumped
            // from the edges to the middle and back. The effects' backgrounds (BG2, BG3) stay where they
            // are, over the boxes' places too (keepBanners below), as the abilities' banners do.)
            if (wideView && (kind == 1 || kind == 2) && !fading && boxesShown)
            {
                // A single battle: the enemy's box covers x 4-109, y 30-51 of the top screen, the
                // player's x 142-255, y 110-138 (with room for them to shake when hit). A double,
                // triple or rotation battle: the foes' two or three boxes x 4-120, y 8-66, the
                // player's x 140-255, y 82-145 (measured in Black 2 and White 2).
                Element& top = sc.items[0];
                top.holeCount = 2;
                // While the level-up window is open (above the player's box, x 150-255, y 34-132,
                // its last rows over the box) the window moves with the box: the piece starts at
                // its top, or the box would cut through the list of stats.
                bool levelUp = false;
                for (int f : bw2.levelUpWin) levelUp |= funcWatch.Ran(f, 3);
                const bool one = kind == 1;
                // (The player's piece starts 2 to 4 pixels left of its box: Boundless Black 2's Mega
                // Evolution mark, left of the name, starts at x 136. Cut at 138, its outline's two columns
                // stayed behind beside where the box had been.)
                int enemy[4] = { 0, one ? 26 : 4, one ? 116 : 124, one ? 56 : 70 },
                    mine[4] = { one ? 134 : 132, levelUp ? 20 : one ? 106 : 78, 256, one ? 142 : 147 };
                // (Boundless Black 2's Definitive Edition's BATTLE INFO: the Pokemon's types in icons beside
                // their boxes, across the pieces' edges, the foe's right of its level and the player's left
                // of its box. Each piece takes in the sprites right beside it (Gen5Strip::SpritesBeside), the
                // player's over its box's rows (not the level-up window's), or an icon was cut in two: a part
                // went with the box to the view's edge and the rest stayed.)
                if (boundlessPresentation && screens && screens[0].flags)
                {
                    enemy[2] = Gen5Strip::SpritesBeside(screens[0].flags, enemy[2], 1, enemy[1], enemy[3], 16);
                    mine[0] = Gen5Strip::SpritesBeside(screens[0].flags, mine[0], -1, one ? 106 : 78, mine[3], 16);
                }
                std::copy(enemy, enemy + 4, top.holes[0]);
                std::copy(mine, mine + 4, top.holes[1]);
                // A side whose boxes are gone keeps its place: while a Poke Ball is thrown the
                // camera turns to the foe and the player's box is put away, and the ball, its
                // shadow and the shakes land inside that box's place, where a moved piece would cut
                // the ball in two and show its other half at the view's edge. (A box covers more
                // than a tenth of its side's area; the ball and its sparkles far less.) The piece
                // stays in the list with no size, so that the Black and White layouts
                // (frontend/bw1.h) still find each side's piece where they look for it.
                if (foes2D < 1) std::fill(top.holes[0], top.holes[0] + 4, 0);
                if (mine2D < 1 && !levelUp) std::fill(top.holes[1], top.holes[1] + 4, 0);
                // (The enemy's box starts 4 pixels in from the left edge of its piece, as from the
                // screen's; the player's runs to the right edge of its piece.)
                Element e = Crop(0, enemy[0], enemy[1], enemy[2] - enemy[0], enemy[3] - enemy[1]);
                e.dx = viewLeft;
                // (Boundless Black 2's foes' boxes in a double, triple or rotation battle lower by the height of
                // its TERRAIN and WEATHER tabs, which go in the view's top left corner above them, as in a
                // single battle: Black2FieldEffects below.)
                e.dy = enemy[1] + (gameCode == "IMWE" && !one ? BoundlessTabsHeight : 0);
                e.drop = LAYER_3D | LAYER_BACKDROP;
                e.crisp = true;
                e.wideOnly = true;
                if (foes2D < 1) e.sw = e.sh = 0;
                Element m = Crop(0, mine[0], mine[1], mine[2] - mine[0], mine[3] - mine[1]);
                m.dx = viewRight - (mine[2] - mine[0]);
                m.dy = mine[1] - BattleBoxLift;
                m.drop = LAYER_3D | LAYER_BACKDROP;
                m.crisp = true;
                m.wideOnly = true;
                if (mine2D < 1 && !levelUp) m.sw = m.sh = 0;
                // Boundless Black 2 announces an ability in a banner across the screen beside the Pokemon
                // (the player's on BG2 from the left edge, over rows 120-140 to x 135 in a single battle;
                // the foe's on BG3 from the right edge): the banner's end inside the player's place went
                // with the box, the rest stayed (Ogerpon's MOLD BREAKER). The pieces take the boxes'
                // layers and the sprites beside them; the banners stay where they are, the part inside a
                // piece's place drawn there again over the holes (which leave out every layer). Not the
                // player's while the level-up window is open: that moves with the box.
                const uint8_t banners = LAYER_BG2 | LAYER_BG3;
                const bool keepBanners[2] = { boundlessPresentation && e.sw > 0, boundlessPresentation && m.sw > 0 && !levelUp };
                if (keepBanners[0]) e.drop |= banners;
                if (keepBanners[1]) m.drop |= banners;
                // Boundless Black 2's level-up window ends two columns short of the screen's right edge
                // (x 162-253, rows 34-141 in the Definitive Edition, on BG3), which the player's box
                // reaches: against the view's edge with the box, it stood apart from it. It is drawn
                // against the edge, as many columns wider where it is plain top to bottom (between the
                // stats' names and numbers): its part left of there where it was, the rest moved right.
                std::vector<Element> window;
                int win[4];
                uint8_t winLayer = 0;
                if (levelUp && !bw1.on && m.sw > 0 && screens && Gen5Strip::LevelUpWindow(screens[0].flags, win, winLayer))
                {
                    const int gap = 256 - win[2];
                    const int split = gap >= 1 && gap <= 4 && win[0] >= mine[0] && win[1] >= mine[1] && win[3] <= mine[3]
                        ? Gen5Strip::PlainColumns(screens[0].pixels, win, gap) : -1;
                    if (split >= 0)
                    {
                        m.drop |= winLayer;
                        Element left = Crop(0, win[0], win[1], split + gap - win[0], win[3] - win[1]);
                        left.dx = m.dx + (win[0] - mine[0]);
                        Element right = Crop(0, split, win[1], win[2] - split, win[3] - win[1]);
                        right.dx = m.dx + (split - mine[0]) + gap;
                        for (Element* part : { &left, &right })
                        {
                            part->dy = win[1] - BattleBoxLift;
                            part->drop = (uint8_t)~winLayer;
                            part->crisp = true;
                            part->wideOnly = true;
                            window.push_back(*part);
                        }
                    }
                }
                // (The foes' piece first, then the player's: frontend/bw1.h and the party's rows below
                // find them so, as the first two pieces drawn only over the wide world.)
                sc.items.push_back(e);
                sc.items.push_back(m);
                sc.items.insert(sc.items.end(), window.begin(), window.end());
                for (int side = 0; side < 2; side++)
                {
                    if (!keepBanners[side]) continue;
                    const int* r = side ? mine : enemy;
                    Element stay = Crop(0, r[0], r[1], r[2] - r[0], r[3] - r[1]);
                    stay.dx = r[0];
                    stay.dy = r[1];
                    stay.drop = (uint8_t)~banners;
                    stay.crisp = true;
                    stay.wideOnly = true;
                    sc.items.push_back(stay);
                }
            }
            bw2BoxesTop = sc.items[0];
            bw2Boxes.clear();
            for (const Element& e : sc.items)
                if (e.wideOnly) bw2Boxes.push_back(e);
            bw2BoxesFrame = funcWatch.CurrentFrame();
            const bool moves = funcWatch.Ran(bw2.battleMove, 1), command = !moves && funcWatch.Ran(bw2.battleCommand, 1);
            // Choosing the target of a move in a double, triple or rotation battle: the foes'
            // panels above, the player's side below (touch screen rows 22-131).
            const uint32_t targetFrame = funcWatch.LastFrame(bw2.battleTarget);
            const bool boundlessTarget = boundlessPresentation && funcWatch.Ran(bw2.battleTarget, 6) &&
                targetFrame >= std::max(funcWatch.LastFrame(bw2.battleMove), funcWatch.LastFrame(bw2.battleCommand));
            const bool target = boundlessTarget || (!moves && !command && funcWatch.Ran(bw2.battleTarget, 1));
            // The touch screen's buttons, as BATTLE BUTTONS in the pause menu says (Black's are
            // drawn differently: frontend/bw1.h changes the corner panel made here into its own):
            //   STRIP (the default): the buttons in their own shapes on the message box's band,
            //   right of its text (Gen5Strip::Black2, frontend/gen5strip.h), on any view. Drawn a
            //   few frames longer than the menus' functions run (as the command menu turns into
            //   the moves neither runs for a frame or two, which blinked the buttons away): the
            //   strip draws only buttons the touch screen shows in their places.
            //   PANEL: the touch screen's panel as tall as the message box, at its right end.
            //   CORNER: that panel in the lower right corner, larger, standing above the box. A
            //   battle with two or three Pokemon on each side has as many HP boxes down the right,
            //   the lowest one ending at row 145, which the corner panel would cover: there it is
            //   PANEL.
            int style = bw1.on || !screens ? 0 : battleButtons;
            // (CLASSIC, the earlier STRIP: Black 2 and White 2 had the corner panel with it.)
            if (style == 3) style = 0;
            // (SUN AND MOON: the strip, its command buttons Sun and Moon's: Gen5Strip::Commands.)
            if (style == 4) style = 1;
            const bool strip = style == 1 && (funcWatch.Ran(bw2.battleMove, 4) ||
                funcWatch.Ran(bw2.battleCommand, 4) || funcWatch.Ran(bw2.battleTarget, 4) || boundlessTarget);
            if (!wideView && style != 1) style = 0;
            if (wideView && screens && !bw1.on && kind == 2 && style == 0) style = 2;
            // Boundless Black 2's TERRAIN and WEATHER, on the command menu's touch screen
            // (Gen5Strip::Black2FieldEffects): in the view's upper left corner, as Ultra Sun and
            // Ultra Moon's weather, above the foe's box in a single battle (its piece from row 26),
            // right of the foes' boxes in the others (theirs x 0-123).
            if (boundlessPresentation && command && !target && screens)
            {
                // (In a wide view the foes' boxes of the other kinds of battle are lowered below them, as the
                // single battle's box is below them; at 4:3 they stay where the game has them, the tabs right
                // of them.)
                Gen5Strip::Black2FieldEffects(sc, screens[1], wideView ? viewLeft + 3 : kind == 2 ? 126 : 3, 2, 0.72f, &Gen5Strip::Kept());
            }
            if (strip)
            {
                // Where the parties' rows of balls go (Gen5Strip::PartyRows), where the boxes were
                // moved above: under the foes' boxes, right-aligned to their arrows' tips (x 109 of
                // their piece, 120 with two or three a side), their last rows 25 and 62 below its
                // top; in a single battle under the player's box, right-aligned to it, its last
                // row 32 below the piece's top.
                Gen5Strip::PartyPlaces party;
                const Element* piece[2] = {};
                for (const Element& e : sc.items)
                    if (e.wideOnly && !piece[1]) (piece[0] ? piece[1] : piece[0]) = &e;
                if (piece[1] && sc.items[0].holeCount == 2)
                {
                    const bool one = piece[0]->sy == 26;
                    if (piece[0]->sw > 0)
                    {
                        party.foeRight = piece[0]->dx + (one ? 109 : 120);
                        party.foeTop = piece[0]->dy + (one ? 27 : 63);
                    }
                    if (piece[1]->sw > 0 && one && piece[1]->sy == 106)
                    {
                        party.mineRight = piece[1]->dx + piece[1]->sw - 3;
                        party.mineTop = piece[1]->dy + 33;
                    }
                }
                Gen5Strip::Black2(sc, wideView ? viewRight : 256, screens, moves || target || !command, party,
                    boundlessTarget, boundlessPresentation, boundlessPresentation && !target, bw2MegaNav.focused);
            }
            else if ((moves || command || target) && style == 2)
            {
                // PANEL: the corner panel's piece as tall as the message box (rows 147-189),
                // against the view's right edge. (Boundless Black 2's Mega Evolution button at its
                // right end, as on STRIP: Gen5Strip::Black2Mega.)
                Element c = target ? Crop(1, 0, 22, 256, 110) : moves ? Crop(1, 0, 30, 256, 98) : Crop(1, 0, 78, 256, 114);
                c.scale = 43.0f / c.sh;
                const int mega = boundlessPresentation && moves && !target && screens ? Gen5Strip::Black2Mega(screens[1]) : -1;
                const float megaW = mega >= 0 ? 56 * c.scale : 0;
                c.dx = viewRight - 2 - c.sw * c.scale - (mega >= 0 ? megaW + 3 : 0);
                c.dy = 147;
                c.border = true;
                sc.items.push_back(c);
                if (mega >= 0) Gen5Strip::Black2MegaButton(sc, screens[1], mega, viewRight - 2 - megaW, 147, megaW, 43, c.scale, bw2MegaNav.focused);
            }
            else if (style == 1) {} // (STRIP between two menus: nothing)
            else if (moves && !target)
            {
                // (Boundless Black 2's Mega Evolution button at the right end, the moves left of it.)
                const int mega = boundlessPresentation && screens ? Gen5Strip::Black2Mega(screens[1]) : -1;
                const float megaW = 56 * 0.5f, edge = wideView ? 128 + viewWidth / 2 : 256.0f;
                cornerPanel(Crop(1, 0, 30, 256, 98), 0.5f, mega >= 0 ? megaW + 4 : 0); // the four moves, two by two (49 high)
                if (mega >= 0) Gen5Strip::Black2MegaButton(sc, screens[1], mega, edge - 2 - 2 - megaW, 192 - 49 - 2 - 1, megaW, 49, 0.5f, bw2MegaNav.focused);
            }
            else if (target)
                cornerPanel(Crop(1, 0, 22, 256, 110), 0.45f); // the targets (50 high)
            else if (command)
                cornerPanel(Crop(1, 0, 78, 256, 114), 0.44f); // FIGHT above BAG, RUN and POKEMON (50 high)
            if (film)
            {
                // The cut-ins' portraits (sprites) reach the screen's edges: drawn as a piece of
                // their own, so that the scene, not their edge columns drawn out as streaks, goes on
                // beside the screen.
                sc.items[0].drop |= LAYER_OBJ;
                Element sprites = FullScreen(0);
                sprites.drop = LAYER_3D | LAYER_BACKDROP | LAYER_BG0 | LAYER_BG1 | LAYER_BG2 | LAYER_BG3;
                sc.items.push_back(sprites);
                // The film's black bands across the whole view, as a widescreen film has them, the
                // subtitles on the lower one: the bands are the screen's backdrop, which the wide
                // arena showed through, the subtitles over the scene in strips.
                const int bands[2][2] = { { 0, filmTop }, { filmBottom, 192 } };
                for (const auto& band : bands)
                {
                    sc.items.push_back(FillRect(viewLeft - 1, (float)band[0], (int)viewWidth + 3, band[1] - band[0], 0x000000));
                    Element words = Crop(0, 0, band[0], 256, band[1] - band[0]);
                    words.dy = (float)band[0];
                    words.drop = LAYER_3D | LAYER_BACKDROP;
                    words.crisp = true;
                    sc.items.push_back(words);
                }
            }
        }
        else if (funcWatch.Ran(bw2.options, 2) || funcWatch.Ran(bw2.optionsInit, 24))
        {
            // The explanation of the chosen option (a box near the bottom of the other screen)
            // above the list of options. (Boundless Black 2's Definitive Edition: its JUKEBOX's
            // list of songs, or the keyboard to search it, in a panel over the middle of the
            // other screen and played with the buttons: that screen whole while it is up.)
            // From its start (ConfigPanel_Init, the screen loading for 18 frames after it before its
            // main function runs), and ahead of the X menu and the overworld, which ran until it
            // opened: the overworld alone showed for those frames, into the screen's fading in, and
            // on the Definitive Edition's own page (R).
            if (screens && Gen5Strip::OptionsPanel(screens[0]))
                only("options-panel", 0);
            else
                sc = Stack("options", { Crop(0, 0, 146, 256, 44), Crop(1, 0, 0, 256, 192) }, false, viewWidth);
        }
        else if (funcWatch.Ran(bw2.save, boundlessPresentation ? 16 : 8) ||
                 (funcWatch.Ran(bw2.saveWrite, boundlessPresentation ? 16 : 8) && !strcmp(lastKnownBw2.name, "save")))
        {
            // Saving from the X menu: the question, YES / NO, the card of the saved game and
            // the progress of the save are all on the touch screen (the top one keeps the
            // overworld, with a save icon over the player, and the top of a message box with an
            // arrow pointing down). Shown as the overworld with the message box along its
            // bottom, where the game's other messages are, and the rest of the touch screen as a
            // panel in the upper right corner. (While the save is written the game runs nothing
            // else for more than a second: the layout stays, rather than the two screens side
            // by side popping up for that time, as they did.)
            only("save", 0);
            sc.wide = worldWide;
            sc.weatherObj = weatherParticles();
            if (worldWide) sc.items[0].drop = LAYER_BG1; // the strip pointing at the other screen (as in the X menu)
            SaveScreenPieces(sc, wideView, viewRight, screens);
        }
        else if (funcWatch.Ran(bw2.fieldMenu, 8) || // (it skips a few frames while the menu opens)
                 (funcWatch.Ran(bw2.fieldAppCall, 80) && (funcWatch.Ran(bw2.field, 16) || funcWatch.Ran(bw2.fieldOpen, 16))))
        {
            // The menu's buttons at the right edge, mostly beside the overworld, in the game's
            // own grid of two columns, so that the D-pad moves the highlight where it looks
            // like it should. (And while the overworld fades out into one of its screens, or loads
            // and fades in again after one, with the menu coming back over it: the overworld alone
            // was shown for those frames, full size, between the menu and Options, as the Options
            // opened and closed.)
            only("start-menu", 0);
            sc.wide = worldWide;
            sc.weatherObj = weatherParticles();
            // The strip along the bottom of the top screen (BG1, with an arrow down) only says
            // to look at the other screen; without it the overworld shows there instead (only where
            // the world is widened: a 4:3 view has nothing under it, and showed a black band, which
            // the menu's bar covers while it is drawn).
            // The menu itself: its buttons against the view's right edge, in the game's own grid of
            // two columns so that the D-pad moves the highlight where it looks like it should, above
            // the touch screen's bar with its cross across the foot of the view (Gen5Strip::FieldMenu).
            // (None while the menu is opening or closing: the overworld alone then.)
            const bool drawn = screens && Gen5Strip::FieldMenu(sc, screens[1], viewLeft, viewRight, MergedUnit(), funcWatch.CurrentFrame());
            if (worldWide || drawn) sc.items[0].drop = LAYER_BG1;
        }
        else if (funcWatch.Ran(bw2.field, 16) && !(boundlessPresentation &&
                 (funcWatch.Ran(bw2.box, 3) || funcWatch.Ran(bw2.dexOpen, 3) || boundlessWatched(boundlessDex, 3))))
        {
            only("top", 0);
            sc.wide = worldWide;
            sc.weatherObj = weatherParticles();
            if (funcWatch.Ran(bw2.cgearPower, 8) && screens && screens[1].pixels && [&] {
                    // (While its message box is up across the top of the touch screen: the power
                    // function goes on running under the C-Gear itself once it is on.)
                    int light = 0;
                    for (int y = 8; y < 40; y += 2)
                        for (int x = 16; x < 240; x += 4)
                        {
                            const uint32_t c = screens[1].pixels[y * 256 + x];
                            light += ((c >> 16) & 0xFF) > 200 && ((c >> 8) & 0xFF) > 200 && (c & 0xFF) > 200;
                        }
                    return light * 2 > 16 * 56;
                }())
                // The C-Gear's power button: "Turn on the C-Gear and establish communications?",
                // its YES and NO, its warning and the message after it, all on the touch screen and
                // answered only by touch. The overworld alone hid them, and the game waited for an
                // answer no one could see (Discord: stuck after turning the C-Gear on or off).
                sc = TouchLargeScene(viewWidth, "cgear-power");
            else if (funcWatch.Ran(bw2.dowsing, 2) || funcWatch.Ran(bw2.dowsingSub, 2))
            {
                // The Dowsing Machine: the rods and close button on the touch screen as a
                // touchable panel in the upper right corner (same as Black and White, #294 / #365).
                Element p = Crop(1, 0, 0, 256, 192);
                p.scale = wideView ? 0.42f : 0.36f;
                p.dx = viewRight - 4 - 256 * p.scale;
                p.dy = 4;
                p.border = true;
                sc.items.push_back(p);
            }
            // (Boundless Black 2's DexNav search: what it is searching for, from the touch screen.)
            else if (boundlessPresentation) DexNavSearchPieces(sc, wideView, viewRight, screens);
        }
        else if (funcWatch.Ran(bw2.bag, 2))
            sc = BagScene(viewWidth, screens);
        else if (funcWatch.Ran(bw2.summary, 2))
            // Both pages (memo and details; stats and moves) use both screens.
            sc = Stack("summary", { Crop(0, 0, 0, 256, 192), Crop(1, 0, 0, 256, 192) }, true, viewWidth);
        else if (funcWatch.Ran(bw2.box, 2))
            // The chosen Pokemon's card (moves, ability, item) beside the box.
            sc = Stack("pc-box", { Crop(0, 0, 0, 256, 192), Crop(1, 0, 0, 256, 192) }, true, viewWidth);
        else if (funcWatch.Ran(bw2.dexOpen, 2) ||
                 (funcWatch.Ran(bw2.dexApp, 2) && !funcWatch.Ran(bw2.dexList, 2) && !funcWatch.Ran(bw2.dexEntry, 2)))
            // The opening: only the Poke Ball, filling the view, until the list takes over.
            Bw2DexCover(sc, viewWidth, screens);
        else if (funcWatch.Ran(bw2.dexEntry, 2) && !boundlessPresentation)
        {
            // An entry: on INFO and AREA the other screen is an empty grid; on CRY it has the
            // Pokemon and its name: both screens side by side then (PR #281).
            if (screens && DexTopHasContent(screens[0]))
                sc = Stack("pokedex-page", { Crop(0, 0, 0, 256, 192), Crop(1, 0, 0, 256, 192) }, true, viewWidth);
            else
                only("pokedex-entry", 1);
        }
        else if (funcWatch.Ran(bw2.dexList, 2) || (boundlessPresentation &&
                 (funcWatch.Ran(bw2.dexEntry, 3) || boundlessWatched(boundlessDex, 3))))
        {
            // The list runs on from the top screen into the bottom one: one column, as on the DS,
            // with the background carried on to the edges of a wide view.
            sc = Stack("pokedex-list", { Crop(0, 0, 0, 256, 192), Crop(1, 0, 0, 256, 192) }, false, viewWidth);
            if (viewWidth > 256) Bw2DexSides(sc, viewWidth);
        }
        else if (funcWatch.Ran(bw2.townMap, 2))
            // The map (the place's name is on its own banner); the other screen's card of
            // flavour text is one press away (the escape hatch above).
            only("town-map", 1);
        else if (funcWatch.Ran(bw2.party, 2))
            only("party", 1);         // the top screen only has a backdrop
        else if (funcWatch.Ran(bw2.trainerCard, 2))
            only("trainer-card", 1);  // likewise
        else if (funcWatch.Ran(bw2.startMain, 2) && !funcWatch.Ran(bw2.startContinue, 2))
        {
            // The start menu: its list (the top screen) beside the saved game's cards (the
            // bottom one), across the whole view on the dark grey of the menu's own background
            // (merged.h, CleanMenu): the list's buttons without the Poke Ball and stripes behind
            // them (BG3), the cards without the stripes (BG2). The list goes on below the screen
            // (the DS shows its eighth entry cut in half), and so does the lower card: both are
            // drawn on below the screens (belowscreen.h). (After CONTINUE, the screens with the
            // C-Gear's questions are shown whole, below.)
            // The list: eight entries 24 rows apart from row 16 (x 33-223), the last one below
            // the screen. The cards: the saved game's (rows 15-114) and the key system's (from
            // row 117), which runs off the bottom of the screen and is never drawn further: it
            // is cut below its text and closed with the saved game's card's bottom edge.
            const int extra = 16;
            const bool regionalMenu = RegionalProfiles::Find(gameCode.c_str()) != nullptr || gameCode == "IRBS" || gameCode == "IRES" || gameCode == "IRDS"; // (Spanish Gen 5: as when they had profiles)
            // Keep complete rows for the new profiles: German labels exceed the English crop.
            Element list = Crop(0, regionalMenu ? 0 : 32, 15, regionalMenu ? 256 : 194, 193);
            Element cards = Crop(1, regionalMenu ? 0 : 22, 14, regionalMenu ? 256 : 214, 166);
            Element closing = Crop(1, regionalMenu ? 0 : 22, 109, regionalMenu ? 256 : 214, 6);
            list.drop = cards.drop = closing.drop = LAYER_BACKDROP;
            sc = CleanMenu("launch-menu", { list, cards }, viewWidth, 0x1c1c1c);
            // The key system's card is only there once the game has it to show (not in a new
            // save): without it there is nothing to close, and the closing edge would stand
            // alone under the saved game's card. It is there when anything other than the
            // background's own stripes (each row's colour at the screen's left edge) is drawn
            // where the card would be.
            bool keyCard = false;
            if (screens)
                for (int y = 120; y < 166 && !keyCard; y += 2)
                    for (int x = 30; x < 226; x += 4)
                        if (screens[1].pixels[y * 256 + x] != screens[1].pixels[y * 256 + 4]) { keyCard = true; break; }
            if (keyCard)
            {
                const Element& c = sc.items.back();
                closing.scale = c.scale;
                closing.dx = c.dx;
                closing.dy = c.dy + c.sh * c.scale;
                closing.crisp = true;
                sc.items.push_back(closing);
            }
            sc.extraRows[0] = extra;
            sc.redrawSkip[0] = 1 << 3;   // the list without the Poke Ball and stripes (BG3)
            sc.redrawUnscroll[0] = 2;     // the list whole, also when the game has scrolled it
            sc.redrawSkip[1] = 1 << 2;   // the cards without the stripes (BG2)
        }
        else if (funcWatch.Ran(bw2.nameEntry, 2))
            // The keyboard, below the question it answers ("Your name?", in the message box at
            // the bottom of the other screen).
            sc = Stack("naming", { Crop(0, 0, 144, 256, 48), Crop(1, 0, 0, 256, 192) }, false, viewWidth);
        else if (funcWatch.Ran(bw2.intro, boundlessPresentation ? 16 : 2))
        {
            // A new game's introduction: everything (the professor, the questions, the choice
            // between the two characters) is on the top screen; the other only has a pattern.
            only("intro", 0);
            sc.softBars = true;
        }
        else
        {
            // Nothing recognised. Mostly a moment between screens (a fade, a button pressed in
            // battle) in which none of the watched functions runs: the last layout stays for
            // up to 45 frames. After that this is a screen without a layout of its own, and
            // both screens are shown side by side, so nothing is hidden.
            // A screen played only on the touch screen (g_touchLargeFuncs): the touch screen at the
            // full height of the view on its right, the top screen smaller in the room left of it
            // (on a 4:3 view, the touch screen alone).
            // The contests' dressing up (Diamond, Pearl, Platinum): of the top screen only the theme
            // (its box along the top) and the countdown in the heart matter (its message box stays
            // empty while the clock runs). They are cut out: the theme at the top right over the
            // touch screen, as wide as it, and the heart large at the left. Only while the theme's
            // box is up (white inside, its dark edge at the left): the instructions before and the
            // stage after keep the layouts they had.
            if (wideView && screens && screens[0].pixels && contestDressFunc >= 0 && funcWatch.Ran(contestDressFunc, 2) &&
                !ScreenBlank(screens[1].pixels))
            {
                auto lum = [&](int x, int y) {
                    const uint32_t c = screens[0].pixels[y * 256 + x];
                    return (((c >> 16) & 0xFF) + ((c >> 8) & 0xFF) + (c & 0xFF)) / 3;
                };
                if (lum(60, 12) > 235 && lum(120, 12) > 235 && lum(200, 12) > 235 && lum(4, 12) < 90)
                {
                    const float left = 128 - viewWidth / 2, right = 128 + viewWidth / 2, gap = 4;
                    const float ts = 192.0f / (192.0f + 26.0f * 256.0f / 250.0f); // touch screen's scale
                    const float tw = 256 * ts, themeScale = tw / 250;
                    Element theme = Crop(0, 2, 2, 250, 26);
                    theme.scale = themeScale;
                    theme.dx = right - tw;
                    theme.dy = 0;
                    Element touch = Crop(1, 0, 0, 256, 192);
                    touch.scale = ts;
                    touch.dx = right - tw;
                    touch.dy = 26 * themeScale;
                    Element heart = Crop(0, 56, 30, 144, 74);
                    const float room = right - tw - left - 2 * gap;
                    heart.scale = std::min({ 1.25f, room / 144, 192.0f / 74 });
                    heart.dx = left + gap + (room - 144 * heart.scale) / 2;
                    heart.dy = (192 - 74 * heart.scale) / 2;
                    sc.name = "contest-dressing";
                    sc.items = { heart, theme, touch };
                    // (The rest of the view in the top screen's pink, from a plain spot of it.)
                    sc.bgScreen = 0;
                    sc.bgX = 60;
                    sc.bgY = 40;
                    lastKnownBw2 = sc;
                    lastKnownBw2Frame = funcWatch.CurrentFrame();
                    return sc;
                }
            }
            // The Musical's dressing up (Black and White): of the top screen only its message box
            // (y 146-191: what to do, then the name and description of the prop picked up)
            // matters; the curtain above it is decoration. The box at the touch screen's width
            // over it, the two in the middle of the view, the rest in the curtain's pink.
            if (wideView && screens && musicalDressFunc >= 0 && funcWatch.Ran(musicalDressFunc, 2) &&
                !ScreenBlank(screens[1].pixels))
            {
                const float ts = 192.0f / (192.0f + 46.0f);
                const float tw = 256 * ts;
                Element box = Crop(0, 0, 146, 256, 46);
                box.scale = ts;
                box.dx = 128 - tw / 2;
                box.dy = 0;
                Element touch = Crop(1, 0, 0, 256, 192);
                touch.scale = ts;
                touch.dx = 128 - tw / 2;
                touch.dy = 46 * ts;
                sc.name = "musical-dressing";
                sc.items = { box, touch };
                sc.bgScreen = 0;
                sc.bgX = 8;
                sc.bgY = 100;
                lastKnownBw2 = sc;
                lastKnownBw2Frame = funcWatch.CurrentFrame();
                return sc;
            }
            if (touchLargeNow && screens && !ScreenBlank(screens[1].pixels))
            {
                sc = TouchLargeScene(viewWidth, "touch-large");
                lastKnownBw2 = sc;
                lastKnownBw2Frame = funcWatch.CurrentFrame();
                return sc;
            }
            const bool wasSpecial = lastBw2SpecialFrame && lastKnownBw2Frame == lastBw2SpecialFrame;
            const unsigned keepFrames = boundlessPresentation && (wasSpecial || boundlessWatched(boundlessWarp, 8)) ? 90 : 45;
            if (lastKnownBw2Frame && funcWatch.CurrentFrame() - lastKnownBw2Frame <= keepFrames)
                return lastKnownBw2;
            // Both screens one colour (a fade to black or white between two screens, however
            // long): the last layout stays, rather than the two screens side by side popping up.
            const bool topBlank = screens && ScreenBlank(screens[0].pixels);
            const bool bottomBlank = screens && ScreenBlank(screens[1].pixels);
            if (lastKnownBw2Frame && topBlank && bottomBlank)
                return lastKnownBw2;
            if (topBlank && bottomBlank)
            {
                // (Both one colour before any known screen, as the game starts: that colour
                // over the whole view.)
                only("one-screen", 0);
                sc.bgScreen = 0;
                return sc;
            }
            // One screen with nothing on it (one colour), as in the logos and the opening
            // before the title screen: the other one alone at full size, the bars beside it
            // in soft colours from its edges (white beside a white logo). A change between that and both screens waits until
            // it has lasted 6 frames, so that a screen fading out first does not flash a layout.
            static int shownAlone = -1, wantAlone = -1;
            static uint32_t wantSince = 0;
            const int alone = topBlank == bottomBlank ? -1 : topBlank ? 1 : 0;
            const uint32_t now = funcWatch.CurrentFrame();
            if (alone != wantAlone)
            {
                wantAlone = alone;
                wantSince = now;
            }
            if (wantAlone != shownAlone && now - wantSince >= 6) shownAlone = wantAlone;
            if (shownAlone >= 0)
            {
                only("one-screen", shownAlone);
                // Soft bars from its edges where those are plain (a logo on white or black);
                // beside a picture (the opening's painted movie) they would be streaks of its
                // edge colours: black bars there, as around any film.
                bool plainEdges = true;
                if (screens && screens[shownAlone].pixels)
                    for (int side = 0; side < 2 && plainEdges; side++)
                    {
                        int lo = 255 * 3, hi = 0;
                        for (int y = 0; y < 192; y++)
                        {
                            const uint32_t c = screens[shownAlone].pixels[y * 256 + (side ? 255 : 0)];
                            const int l = ((c >> 16) & 0xFF) + ((c >> 8) & 0xFF) + (c & 0xFF);
                            lo = std::min(lo, l);
                            hi = std::max(hi, l);
                        }
                        plainEdges = hi - lo <= 90;
                    }
                sc.bgScreen = plainEdges ? shownAlone : -1;
                sc.bgX = 0;
                sc.bgY = 0;
                sc.softBars = plainEdges;
                return sc;
            }
            // (Platinum: a moment of an event in the overworld in which its own function stops for
            // a little longer, a fade with only a message on the top screen: the last layout up
            // to 2 seconds after the overworld last ran.)
            if (pt.on && lastKnownBw2Frame && funcWatch.Ran(pt.field, 120))
                return lastKnownBw2;
            sc = Stack("spread", { Crop(0, 0, 0, 256, 192), Crop(1, 0, 0, 256, 192) }, true, viewWidth);
            return sc;
        }
        lastKnownBw2 = sc;
        lastKnownBw2Frame = funcWatch.CurrentFrame();
        if (boundlessPresentation && (!strcmp(sc.name, "intro") || !strcmp(sc.name, "save") ||
            !strcmp(sc.name, "pc-box") || !strcmp(sc.name, "naming"))) lastBw2SpecialFrame = lastKnownBw2Frame;
        return sc;
    }
};
