// Pokemon GBA Widescreen: the player program. A game list of the player's ROMs, then the game
// on mGBA (with this project's wide renderer) and the widescreen patch put on it as it starts:
// one picture as wide as the screen, 60 frames a second, scaled to any size from 720p to 4K.
//
//   pokemon-gba-wide                    the game list
//   pokemon-gba-wide --game emerald     straight into a game (emerald, ultraviolet, firered, leafgreen)
//   pokemon-gba-wide --rom FILE         straight into any ROM
// Tests: --window WxH (a window of that size), --script FILE (key presses and screenshots by
// frame, for headless runs with SDL_VIDEODRIVER=offscreen; with GBAW_TEST_REALTIME set, at the
// game's real pace on the graphics card, reporting how steadily the frames came), --data DIR
// (the folder for roms, saves and settings).
#if defined(__APPLE__)
#include <TargetConditionals.h>
#if TARGET_OS_IPHONE
bool IosHardwareKeyboard(); // (frontend/ios_orient.mm, in the same program)
#endif
#endif
#include <sys/stat.h>
#include <cerrno>
#include <ctime>
#if !defined(_WIN32) && !defined(__SWITCH__)
#include <time.h>
#endif
#include <cctype>
#include <mgba/flags.h>
#include <mgba/core/config.h>
#include <mgba/core/core.h>
#include <mgba/core/log.h>
#include <mgba/core/serialize.h>
#include <mgba/internal/gba/gba.h>
#include <mgba/internal/gb/gb.h>
#include <mgba-util/audio-buffer.h>
#include <mgba-util/audio-resampler.h>
#include <mgba-util/vfs.h>

#include <SDL.h>

#include "art.h"
#include "fast_forward_button.h"
#include "fast_forward_audio.h"
#include "present_clock.h"
#include "state_file.h"
#include "hack_names.h"
#ifdef GBAW_EMBEDDED
#include "embed.h"
#include "gba_glass.h" // (the pause menu as the DS games draw it; Fulldex's frontend folder)
#include "game_folders.h" // (ONE FOLDER PER GAME)
#include "controls.h"  // (KEYS AND BUTTONS: the DS games' bindings, Fulldex's frontend folder)
#include "android_second_screen.h" // (TWO SCREENS: the companion on a dual-screen handheld's second display)
#include "companion_tabs.h"
#include "auto_state.h"
#include "state_calendar.h"
#include "gba_dex.h"       // (POKEDEX: the game's own Pokedex data and pictures, read from its ROM)
#include "gba_companion.h" // (COMPANION: the party, bag and place, read from the paused game)
#include "gba_guides.h"    // (COMPANION's GUIDE)
#include "companion_types.h"
#include "move_advice.h" // (MOVE ADVICE, after PokeDaisy's)
#include "link_gba.h" // (LINK CABLE)
// Cheats (CHEATS in the pause menu): Fulldex's, from its frontend folder (on the include path when
// built into it). All off until the player turns one on.
#if __has_include("gba_cheats.h")
#include "folders.h"
#include "gba_cheats.h"
#define GBAW_CHEATS 1
#endif
#ifdef GBAW_CHEATS
#include <mgba/core/cheats.h>
#include <mgba/internal/gba/cheats.h>
#endif
// (The launcher has stb_image too: this one's kept to this file.)
#define STB_IMAGE_STATIC
#endif
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#define STBI_NO_LINEAR
#define STBI_NO_HDR
#include "thirdparty/stb_image.h"

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>
#include <memory>
#include <string>
#include <vector>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>
#include <chrono>
#include "third_party/xbrz/xbrz.h"
// ZOOM and the look-around: PokeDaisy's WIDE (GPL-3.0), the overworld past the picture rebuilt from the game's memory.
extern "C" {
#include "pokedaisy/pk_wide.h"
}
extern "C" int pk_wide_take_fail;   // pk_wide.c, test log only
#include "pokedaisy/wide_camera.h"
#if defined(__SWITCH__)
#include <switch.h>
#ifdef GBAW_EMBEDDED
#include "switch_platform.h"
#endif
#endif

#include "android.h"
#include "games.h"
#include "gameplay.h"
#include "ff_music_gba.h"
#include "music_gba.h"
#include "follower_hgss.h"
#include "gb_wide.h" // (Game Boy widescreen: the map either side, from the game)
#include "fly_gba.h"
#include "flight_records.h"
#include "sinnoh_names.h"
#include "boxes_gba.h"
#include "items_gba.h"
#include <atomic>
#include <filesystem>
#include "touch.h"
#include "ui.h"

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif
// A phone: on-screen controls, always full screen. Android's folder picker stays __ANDROID__.
#if defined(__ANDROID__) || (defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE)
#define GBAW_PHONE 1
#endif
#if defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE
// FullDex's iOS app (frontend/ios_orient.mm): the sound plays with the silent switch on (#116).
void IosAudioPlaysWhenSilent();
#endif

using namespace gbaw;

namespace
{

constexpr int GbaW = 240, GbaH = 160;
constexpr int GbW = 160, GbH = 144; // (a Game Boy game's picture)
constexpr int GbMaxExtra = 48;          // (and the most columns it gets each side: 256 x 144, 16:9)
constexpr int MaxExtra = 112;                 // the most the game patches support a side
constexpr int MaxW = GbaW + 2 * MaxExtra;     // 464
constexpr double Fps = 60.0;                  // the GBA's 59.73 is run at the screen's 60

// GBA keys, as mGBA numbers them.
enum GbaKey { K_A, K_B, K_SELECT, K_START, K_RIGHT, K_LEFT, K_UP, K_DOWN, K_R, K_L };

void QuietLog(struct mLogger*, int, enum mLogLevel level, const char* format, va_list args)
{
    if (level & mLOG_FATAL)
    {
        vfprintf(stderr, format, args);
        fputc('\n', stderr);
    }
}
struct mLogger gQuiet = { QuietLog, nullptr };

// The window's icon: the same picture as the program's (tools/pc/make_icon.py, keep them alike).
uint32_t IconPixel(int x, int y, int s)
{
    const double fx = (x + 0.5) / s, fy = (y + 0.5) / s, r = 0.17;
    const double cx = std::min(std::max(fx, r), 1 - r), cy = std::min(std::max(fy, r), 1 - r);
    if ((fx - cx) * (fx - cx) + (fy - cy) * (fy - cy) > r * r) return 0;
    if (fx >= 0.08 && fx <= 0.92 && fy >= 0.27 && fy <= 0.73)
    {
        if (!(fx >= 0.12 && fx <= 0.88 && fy >= 0.31 && fy <= 0.69)) return 0xFFF0F0F0;
        const double d = fabs(fx - 0.5) / 0.14 + fabs(fy - 0.5) / 0.15;
        if (d <= 1) return fy < 0.5 ? 0xFFFFFFFF : 0xFFC8D0E0;
        return 0xFF0B0F18;
    }
    const int top[3] = { 0x1E, 0x8C, 0x55 }, bottom[3] = { 0x6A, 0x3F, 0xC0 };
    uint32_t c = 0xFF000000;
    for (int i = 0; i < 3; i++) c |= (uint32_t)(int)(top[i] + (bottom[i] - top[i]) * fy) << (16 - 8 * i);
    return c;
}

// ---------------------------------------------------------------------------------------------
// Settings: settings.ini beside the saves, one "key=value" per line.

struct Setting
{
    const char* key;
    const char* name;
    std::vector<std::pair<std::string, std::string>> values; // stored, shown
    const char* def;
    const char* text;
};

const std::vector<Setting>& SettingsList()
{
    static const std::vector<std::pair<std::string, std::string>> onOff = { { "0", "OFF" }, { "1", "ON" } };
    static const std::vector<Setting> l = {
        { "widescreen", "ASPECT RATIO",
          { { "auto", "AUTO" }, { "16:9", "16:9" }, { "16:10", "16:10" }, { "3:2", "3:2" }, { "4:3", "4:3" } },
          "auto",
          "AUTO: AS WIDE AS YOUR SCREEN. 3:2 AND 4:3: THE GBA'S OWN SHAPE, WITH BLACK AT THE SIDES. THE WORLD AND "
          "BATTLES FILL THE WIDTH; MENUS AND THE BAG STAY IN THE MIDDLE." },
#if !defined(__SWITCH__) && !defined(GBAW_PHONE)
        { "fullscreen", "BORDERLESS FULLSCREEN", onOff, "1",
          "ON: FILLS YOUR SCREEN AS A BORDERLESS WINDOW AT ITS OWN RESOLUTION. F11 SWITCHES BETWEEN IT AND A WINDOW." },
#endif
        { "scaling", "SCALING", { { "sharp", "SHARP" }, { "smooth", "SMOOTH" }, { "whole", "PIXEL PERFECT" } }, "sharp",
          "HOW THE GBA'S SMALL PICTURE IS ENLARGED TO YOUR SCREEN. SHARP: CRISP SQUARE PIXELS THAT FILL THE SCREEN. "
          "SMOOTH: THE PIXELS' EDGES SOFTENED. PIXEL PERFECT: ONLY WHOLE-NUMBER ZOOMS (4X, 5X, NEVER 4.5X), SO EVERY "
          "PIXEL IS EXACTLY THE SAME SIZE, WITH A THIN BLACK BORDER." },
        { "hd_filter", "HD FILTER", onOff, "0",
          "ON: THE PIXEL ART IS REDRAWN WITH SMOOTH EDGES AND CURVES (XBRZ). OFF: THE GAME'S OWN PIXELS." },
        { "lcd", "LCD EFFECT", onOff, "0", "ON: A FAINT GRID BETWEEN THE PIXELS, LIKE A GBA'S OWN SCREEN." },
        { "colour", "COLOUR CORRECTION", onOff, "0",
          "ON: THE COLOURS AS THEY LOOKED ON A GBA'S SCREEN (THE GAMES WERE MADE EXTRA BRIGHT FOR IT). "
          "OFF: THE GAME'S OWN COLOURS." },
        { "zoom", "ZOOM AND LOOK AROUND", onOff, "1",
          "ON: A CLICK OF THE RIGHT STICK (C ON A KEYBOARD, ZOOM ON THE TOUCH CONTROLS) ZOOMS OUT IN STEPS TO SHOW MORE OF "
          "THE MAP, AND THE RIGHT STICK "
          "(I, J, K, L) LOOKS AROUND IT. MENUS AND BATTLES COME BACK CLOSE BY THEMSELVES. RUBY, SAPPHIRE, EMERALD, FIRERED, "
          "LEAFGREEN, ULTRA VIOLET AND MONOMYTH." },
        { "zoom_text", "AUTO ZOOM IN", onOff, "1",
          "ON: A TEXT BOX BRINGS A ZOOMED-OUT VIEW BACK CLOSE WHILE YOU READ IT. MENUS AND BATTLES ALWAYS DO." },
        { "day_night", "DAY AND NIGHT", onOff, "0",
          "ON: OUTDOORS FOLLOWS YOUR CLOCK: A WARM DAWN, PLAIN DAY, AN ORANGE DUSK AND A BLUE NIGHT. ONLY THE COLOURS AS THEY ARE "
          "DRAWN CHANGE: NOTHING IN THE GAME OR ITS SAVE. TEXT BOXES, MENUS AND BATTLES KEEP THEIR OWN. NEEDS ZOOM AND LOOK AROUND'S GAMES." },
        { "nav_style", "NAV STYLE",
          { { "modern", "MODERN" }, { "classic", "CLASSIC" }, { "simple", "SIMPLE" }, { "wheel", "WHEEL" }, { "off", "OFF" } },
          "modern",
          "THE WATCH OF APPS, OPENED BY CLICKING THE LEFT STICK, OR WITH ITS KEY OR ITS BUTTON ON PHONES: MODERN, CLASSIC, SIMPLE OR WHEEL. ON PHONES IT IS SMALLER, AT THE RIGHT. OFF: CLICKING THE LEFT STICK OPENS THE PAUSE MENU AGAIN, AS BEFORE." },
        { "repel_prompt", "REPEL PROMPT", onOff, "1",
          "ON: WHEN A REPEL WEARS OFF AND THE BAG HAS ANOTHER, FULLDEX NAV OPENS ON ITS REPEL APP: A USES ONE, B CLOSES IT." },
        { "follower", "FOLLOWING POKEMON", onOff, "0",
          "ON: THE FIRST POKEMON OF YOUR PARTY WALKS BEHIND YOU, AS IN HEARTGOLD AND SOULSILVER. ITS SPRITES COME FROM YOUR OWN "
          "HEARTGOLD OR SOULSILVER IN THE ROMS FOLDER (THE VERY BIG ONES HAVE NONE). NEEDS ZOOM AND LOOK AROUND'S GAMES." },
        { "show_fps", "FPS COUNTER", onOff, "0", "SHOWS THE FRAMES A SECOND IN A CORNER." },
        { "volume", "VOLUME",
          { { "0", "OFF" }, { "10", "10%" }, { "20", "20%" }, { "30", "30%" }, { "40", "40%" }, { "50", "50%" },
            { "60", "60%" }, { "70", "70%" }, { "80", "80%" }, { "90", "90%" }, { "100", "100%" } },
          "100", "THE GAME'S SOUND." },
        { "music", "MUSIC",
          { { "0", "OFF" }, { "10", "10%" }, { "20", "20%" }, { "30", "30%" }, { "40", "40%" }, { "50", "50%" },
            { "60", "60%" }, { "70", "70%" }, { "80", "80%" }, { "90", "90%" }, { "100", "100%" } },
          "100", "HOW LOUD THE GAME'S MUSIC IS, ON ITS OWN: ITS SOUNDS AND CRIES STAY AS THEY ARE. IN THE GAME BOY GAMES THE MUSIC IS ON OR OFF." },
        { "ff_mute", "FAST FORWARD SOUND", { { "0", "ON" }, { "1", "OFF" } }, "0",
          "ON: THE MUSIC CARRIES ON AT ITS NORMAL SPEED AND PITCH WHILE THE GAME FAST FORWARDS. IN THE POKEMON GAMES EACH SONG "
          "PLAYS IN FULL: A HIDDEN COPY OF THE GAME RECORDS IT THE FIRST TIME YOU HEAR IT. OFF: FAST FORWARD IS SILENT." },
        { "instant_text", "INSTANT TEXT", onOff, "0",
          "ON: A TEXT BOX'S WORDS APPEAR AT ONCE, WHATEVER THE GAME'S OWN TEXT SPEED. NOTHING ELSE SPEEDS UP. "
          "RUBY, SAPPHIRE, EMERALD, FIRERED AND LEAFGREEN IN EVERY LANGUAGE, AND HACKS THAT KEPT THEIR TEXT CODE." },
        { "reusable_tms", "REUSABLE TMS", onOff, "0",
          "ON: EVERY TM STAYS IN THE BAG AFTER TEACHING ITS MOVE, AS AN HM DOES. NOTHING ELSE CHANGES." },
        { "run_indoors", "RUN INDOORS", onOff, "0",
          "ON: THE RUNNING SHOES WORK ON EVERY MAP, INDOORS TOO. EMERALD, FIRERED AND LEAFGREEN (RUBY AND SAPPHIRE DECIDE IT ANOTHER WAY)." },
        { "wild_encounters", "WILD ENCOUNTERS",
          { { "100", "NORMAL" }, { "75", "75%" }, { "50", "50%" }, { "25", "25%" }, { "0", "OFF" } }, "100",
          "HOW MANY OF THE WILD POKEMON YOU WOULD MEET IN GRASS, CAVES AND WATER STILL TURN UP. FISHING, SWEET SCENT "
          "AND THE GAME'S OWN BATTLES ARE NOT CHANGED." },
        { "fly_on", "FLY ON",
          { { "bird", "BIRD" }, { "pokemon", "YOUR FLY POKEMON" }, { "any", "ANY POKEMON" }, { "latias", "LATIAS" }, { "latios", "LATIOS" }, { "rayquaza", "RAYQUAZA" },
            { "lugia", "LUGIA" }, { "hooh", "HO-OH" }, { "deoxys", "DEOXYS" }, { "articuno", "ARTICUNO" }, { "zapdos", "ZAPDOS" }, { "moltres", "MOLTRES" }, { "balloon", "AIR BALLOON" }, { "helicopter", "HELICOPTER" }, { "zeppelin", "ZEPPELIN" }, { "plane", "PLANE" } }, "bird",
          "WHAT FREE FLIGHT CARRIES YOU ON. BIRD: THE GAME'S OWN FLY BIRD. YOUR FLY POKEMON: THE POKEMON IN YOUR PARTY THAT KNOWS FLY, "
          "ITS SPRITE FROM YOUR OWN HEARTGOLD OR SOULSILVER IN THE ROMS FOLDER (THE BIRD WHEN THERE IS NONE). ANY POKEMON: THE ONE "
          "YOU PICK IN COMPANION, FLY, FLY ON. LATIAS, LATIOS, "
          "RAYQUAZA, LUGIA, HO-OH AND DEOXYS ARE EMERALD'S OWN SPRITES (EMERALD ONLY). THE BALLOON, HELICOPTER, "
          "ZEPPELIN AND PLANE ARE POKEDAISY'S OWN PIXEL ART." },
        { "flight_clouds", "CLOUDS OVER UNEXPLORED", onOff, "1",
          "ON: WHILE YOU FLY, CLOUDS COVER THE PLACES YOU HAVEN'T BEEN YET, AND CLEAR AS YOU REACH THEM. FULLDEX NOTES EACH MAP "
          "YOU STAND ON; FOR A SAVE FROM BEFORE, THE TOWNS YOU HAVE VISITED AND THE ROUTES BESIDE THEM COUNT AS SEEN." },
        { "battle_speed", "BATTLE SPEED", { { "1", "NORMAL" }, { "2", "2X" }, { "3", "3X" }, { "4", "4X" } }, "1",
          "HOW FAST BATTLES RUN, WITHOUT FAST FORWARD: THE WHOLE BATTLE, ITS MENUS TOO. FAST FORWARD STILL GOES AT ITS OWN SPEED." },
        { "text_speed", "TEXT SPEED", { { "1", "NORMAL" }, { "2", "2X" }, { "3", "3X" }, { "4", "4X" } }, "1",
          "HOW FAST THE GAME RUNS WHILE A TEXT BOX IS UP OUTSIDE BATTLES (PEOPLE TALKING, SIGNS, THE START MENU)." },
        { "bike_speed", "BIKE SPEED", { { "1", "NORMAL" }, { "2", "2X" }, { "3", "3X" }, { "4", "4X" } }, "1",
          "HOW FAST THE GAME RUNS WHILE YOU RIDE A BIKE." },
        { "surf_speed", "SURF SPEED", { { "1", "NORMAL" }, { "2", "2X" }, { "3", "3X" }, { "4", "4X" } }, "1",
          "HOW FAST THE GAME RUNS WHILE YOU SURF OR DIVE." },
        { "no_hms", "NO HMS NEEDED", onOff, "0",
          "CUT, SURF, STRENGTH, ROCK SMASH, WATERFALL AND DIVE WORK ONCE YOU HAVE THEIR BADGE, WITHOUT A POKEMON THAT KNOWS "
          "THEM: THE FIRST POKEMON THAT ISN'T AN EGG DOES IT. ONE THAT KNOWS THE MOVE STILL GOES FIRST." },
        { "exp_share", "EXP SHARE", { { "0", "OFF" }, { "1", "SPLIT" }, { "2", "FULL EXP" } }, "0",
          "THE WHOLE PARTY GETS EXP FROM A WIN, NOT ONLY THE POKEMON THAT FOUGHT. SPLIT SHARES IT OUT; FULL EXP GIVES EACH "
          "THE EXP ONE POKEMON ALONE WOULD GET. EGGS AND FAINTED POKEMON GET NONE." },
        { "shiny_alert", "SHINY ALERT", onOff, "1",
          "A MESSAGE WHEN A SHINY POKEMON COMES OUT AGAINST YOU IN A BATTLE, SO YOU DON'T MISS ITS SPARKLE." },
        { "item_popups", "ITEM POPUPS", onOff, "1",
          "A MESSAGE WHEN AN ITEM GOES INTO YOUR BAG, SO YOU SEE WHAT YOU PICKED UP OR WERE GIVEN." },
        { "move_advice", "MOVE ADVICE", onOff, "1",
          "ON A PARTY POKEMON'S PAGE: ITS NEXT MOVES AND THE TMS IN YOUR BAG IT CAN LEARN, EACH WITH WHETHER TO LEARN IT AND WHICH MOVE TO FORGET." },
        { "egg_preview", "EGG PREVIEW", onOff, "1",
          "AN EGG IN YOUR PARTY SHOWS WHAT WILL HATCH FROM IT: ITS NAME, PICTURE, TYPES, STATS AND MOVES." },
        { "quick_hatch", "QUICK HATCH", onOff, "0",
          "IN THE PARTY, AN EGG'S PAGE LETS IT HATCH ON YOUR NEXT STEP, WITH THE GAME'S OWN HATCH SCENE. RUBY, SAPPHIRE, EMERALD, FIRERED AND LEAFGREEN." },
        { "level_cap", "LEVEL CAP", onOff, "0",
          "NO POKEMON GOES PAST THE TOP LEVEL OF THE NEXT GYM LEADER'S TEAM, AND WITH ALL EIGHT BADGES THE CHAMPION'S. THE ORIGINAL GAMES ONLY." },
        { "shiny_odds", "SHINY ODDS",
          { { "8192", "NORMAL" }, { "4096", "1 IN 4096" }, { "1024", "1 IN 1024" }, { "512", "1 IN 512" }, { "128", "1 IN 128" } }, "8192",
          "HOW OFTEN A WILD POKEMON TURNS UP SHINY. NORMAL IS THE GAME'S OWN 1 IN 8192. POKEMON ALREADY CAUGHT DON'T CHANGE, "
          "AND ONE CAUGHT SHINY STAYS SHINY WITH THIS BACK AT NORMAL. RUBY, SAPPHIRE, EMERALD, FIRERED AND LEAFGREEN." },
        { "gba_start", "START BUTTON", { { "start", "GBA START" }, { "menu", "PAUSE MENU" } }, "start",
#if defined(__SWITCH__)
          "PAUSE MENU: + OPENS THIS MENU, AND + AND - TOGETHER ARE THE GBA'S START. GBA START: + IS THE GBA'S START, "
          "AND + AND - TOGETHER OPEN THIS MENU." },
#else
          "PAUSE MENU: A CONTROLLER'S START OPENS THIS MENU, AND START AND SELECT TOGETHER ARE THE GBA'S START. "
          "GBA START: START IS THE GBA'S START, AND START AND SELECT TOGETHER OPEN THIS MENU." },
#endif
#ifdef GBAW_EMBEDDED
        // (FAST FORWARD on or off, in CONTROLS: the pause menu's tiles are the DS games' eight.)
        { "fast_lock", "FAST FORWARD", { { "0", "OFF" }, { "1", "ON" } }, "0",
          "FAST FORWARD ON OR OFF UNTIL IT IS CHANGED AGAIN, AS THE FAST FORWARD BUTTON TOGGLES IT." },
        { "auto_state", "AUTO SAVE STATE", { { "0", "OFF" }, { "1", "ON" } }, "1",
          "KEEP A SEPARATE STATE EVERY MINUTE, WHEN BACKGROUNDED AND ON EXIT. MANUAL SLOTS STAY AS THEY ARE. KEEP SAVING IN THE GAME TOO." },
        { "auto_resume", "RESUME ON START", { { "0", "OFF" }, { "1", "ON" } }, "1",
          "RESUME THIS ROM'S AUTOMATIC STATE ON THE NEXT START, KEEPING ITS NORMAL SAVE. TURN OFF TO START NORMALLY." },
#endif
        { "fast_button", "FAST FORWARD BUTTON", { { "hold", "HOLD" }, { "toggle", "TOGGLE" } }, "hold",
          "HOLD: RELEASE TO STOP. TOGGLE: PRESS ONCE TO START AND AGAIN TO STOP. FOR THE KEYBOARD AND A CONTROLLER; THE >> BUTTON ON THE SCREEN IS ALWAYS A TAP ON, A TAP OFF." },
        { "ff_speed", "FAST FORWARD SPEED", { { "2", "2X" }, { "3", "3X" }, { "4", "4X" }, { "8", "8X" } }, "3",
#if defined(GBAW_PHONE)
          "HOW FAST FAST FORWARD GOES (THE >> BUTTON ON THE SCREEN, OR HOLD A CONTROLLER'S RIGHT TRIGGER)." },
#elif defined(__SWITCH__)
          "HOW FAST FAST FORWARD GOES (HOLD ZR)." },
#else
          "HOW FAST FAST FORWARD GOES (HOLD LEFT SHIFT, OR A CONTROLLER'S RIGHT TRIGGER)." },
#endif
#if !defined(__SWITCH__)
        // (Not on the Switch: its buttons are where their labels say, as on a GBA.)
        { "buttons", "CONTROLLER BUTTONS", { { "labels", "BY LABEL" }, { "positions", "BY POSITION" } }, "labels",
          "BY LABEL: THE BUTTON PRINTED A IS THE GBA'S A. BY POSITION: THE RIGHT-HAND BUTTON IS A AND THE BOTTOM ONE IS "
          "B, AS ON A GBA, WHATEVER THEY SAY." },
#endif
    };
    return l;
}

struct Settings
{
    std::string path;
    std::map<std::string, std::string> values;
    struct Hot
    {
        std::string widescreen, scaling;
        bool hdFilter = false, colour = false, lcd = false;
        bool showFps = false, ffMute = false, fastToggleBtn = false;
        bool zoom = false, zoomText = false;
        bool dayNight = false, follower = false, flightClouds = false;
        bool runIndoors = false, autoState = false;
        bool buttonsPositions = false, gbaStartIsStart = false;
        bool repelPrompt = true, navOff = false;
        bool itemPopups = true, levelCap = false, shinyAlert = true;
        int volume = 100, ffSpeed = 4, wildEncounters = 100, shinyOdds = 0;
        int expShare = 0;
        int battleSpeed = 1, textSpeed = 1, bikeSpeed = 1, surfSpeed = 1;
    };
    Hot hot;
    uint64_t gen = 0;
    bool steamDeck = false;

    static bool ReadSteamDeck()
    {
        const char* d = std::getenv("SteamDeck");
        return d && !strcmp(d, "1");
    }

    Settings() : steamDeck(ReadSteamDeck()) { Refresh(); }

    void Refresh()
    {
        hot.widescreen = Get("widescreen");
        hot.scaling = Get("scaling");
        hot.hdFilter = Get("hd_filter") == "1";
        hot.colour = Get("colour") == "1";
        hot.lcd = Get("lcd") == "1";
        hot.showFps = Int("show_fps") != 0;
        hot.ffMute = Get("ff_mute") == "1";
        hot.fastToggleBtn = Get("fast_button") == "toggle";
        hot.zoom = Get("zoom") == "1";
        hot.zoomText = Get("zoom_text") == "1";
        hot.dayNight = Get("day_night") == "1";
        hot.follower = Get("follower") == "1";
        hot.flightClouds = Get("flight_clouds") == "1";
        hot.runIndoors = Get("run_indoors") == "1";
        hot.autoState = Get("auto_state") == "1";
        hot.buttonsPositions = Get("buttons") == "positions";
        hot.gbaStartIsStart = Get("gba_start") == "start";
        hot.repelPrompt = Get("repel_prompt") != "0";
        hot.navOff = Get("nav_style") == "off";
        hot.itemPopups = Get("item_popups") != "0";
        hot.levelCap = Get("level_cap") == "1";
        hot.shinyAlert = Get("shiny_alert") != "0";
        hot.volume = Int("volume");
        hot.ffSpeed = Int("ff_speed");
        hot.wildEncounters = atoi(Get("wild_encounters").c_str());
        hot.shinyOdds = atoi(Get("shiny_odds").c_str());
        hot.expShare = atoi(Get("exp_share").c_str());
        hot.battleSpeed = Int("battle_speed");
        hot.textSpeed = Int("text_speed");
        hot.bikeSpeed = Int("bike_speed");
        hot.surfSpeed = Int("surf_speed");
        gen++;
    }

    void Load(const std::string& p)
    {
        path = p;
        values.clear();
        std::vector<uint8_t> data;
        if (Games::ReadFile(path, data, 1 << 20))
        {
            std::string line;
            data.push_back('\n');
            for (uint8_t c : data)
            {
                if (c == '\n' || c == '\r')
                {
                    const size_t eq = line.find('=');
                    if (eq != std::string::npos) values[line.substr(0, eq)] = line.substr(eq + 1);
                    line.clear();
                }
                else
                    line += (char)c;
            }
        }
        Refresh();
    }
    void Save() const
    {
        std::string s;
        for (const auto& kv : values) s += kv.first + "=" + kv.second + "\n";
        Games::WriteFile(path, std::vector<uint8_t>(s.begin(), s.end()));
    }
    // A setting written into the file by hand under another name (aspect=, as the DS games' settings and the
    // menu call ASPECT RATIO, kept here as widescreen=): taken as that setting if its value is one of its
    // own, and passed on to Fulldex's settings too (where the next game's start brings it back from)
    void TakeAlias(const char* from, const char* to)
    {
        auto it = values.find(from);
        if (it == values.end()) return;
        const std::string v = it->second;
        values.erase(it);
        bool known = false;
        for (const Setting& st : SettingsList())
            if (std::string(st.key) == to)
                for (const auto& o : st.values) known |= o.first == v;
        if (known) values[to] = v;
        Refresh();
        Save();
        if (known) ToHost(to);
    }
    std::string Get(const char* key) const
    {
        auto it = values.find(key);
        if (it != values.end()) return it->second;
        if (!strcmp(key, "gba_start") && steamDeck) return "menu";
        for (const Setting& s : SettingsList())
            if (!strcmp(s.key, key)) return s.def;
        if (!strcmp(key, "fullscreen")) return "1";
        return "";
    }
    int Int(const char* key) const { return atoi(Get(key).c_str()); }
    // The next (d 1) or previous (d -1) value of a setting.
    void Step(const Setting& s, int d)
    {
        const std::string v = Get(s.key);
        int i = 0;
        for (size_t j = 0; j < s.values.size(); j++)
            if (s.values[j].first == v) i = (int)j;
        const int n = (int)s.values.size();
        values[s.key] = s.values[(i + d + n) % n].first;
        Refresh();
        Save();
        ToHost(s.key);
    }
    // The same setting in Fulldex's own settings file (its names and values), if Fulldex gave one.
    void ToHost(const char* key) const
    {
        auto h = values.find("host_settings");
        if (h == values.end() || h->second.empty()) return;
        const std::string v = Get(key);
        std::string hk, hv;
        if (!strcmp(key, "scaling")) { hk = "smooth"; hv = v == "smooth" ? "1" : "0"; }
        else if (!strcmp(key, "show_fps") || !strcmp(key, "volume") || !strcmp(key, "buttons") || !strcmp(key, "ff_mute") || !strcmp(key, "fast_lock") || !strcmp(key, "fast_button") || !strcmp(key, "auto_state") || !strcmp(key, "auto_resume")) { hk = key; hv = v; }
        else if (!strcmp(key, "lcd")) { hk = "gba_lcd"; hv = v; }
        else if (!strcmp(key, "widescreen")) { hk = "aspect"; hv = v == "off" ? "3:2" : v; }
        else if (!strcmp(key, "fullscreen")) { hk = key; hv = v; }
        else return;
        std::vector<uint8_t> data;
        Games::ReadFile(h->second, data, 1 << 20);
        std::string out, line;
        bool done = false;
        data.push_back('\n');
        for (size_t i = 0; i < data.size(); i++)
        {
            const char c = (char)data[i];
            if (c != '\n' && c != '\r') { line += c; continue; }
            if (c == '\r' && i + 1 < data.size() && data[i + 1] == '\n') continue;
            if (!line.compare(0, hk.size() + 1, hk + "=")) { line = hk + "=" + hv; done = true; }
            if (!line.empty()) out += line + "\n";
            line.clear();
        }
        if (!done) out += hk + "=" + hv + "\n";
        Games::WriteFile(h->second, std::vector<uint8_t>(out.begin(), out.end()));
    }
    std::string Shown(const Setting& s) const
    {
        const std::string v = Get(s.key);
        for (const auto& kv : s.values)
            if (kv.first == v) return kv.second;
        return v;
    }
};

// ---------------------------------------------------------------------------------------------
// Input: the keyboard, any number of controllers, and test scripts (which push key events).

// What the menus understand, edge-triggered.
struct MenuIn
{
    bool up = false, down = false, left = false, right = false, accept = false, back = false;
    bool menu = false, settings = false, folder = false, escape = false, erase = false;
    bool submit = false; // (Enter on a keyboard while typing: done, not the key the highlight is on)
};

// A controller button as printed on it: SDL_CONTROLLER_BUTTON_A is the button labelled A. On a PC
// SDL does that for Nintendo controllers itself; SDL on the Switch numbers the Switch's own by
// Xbox positions (its "A" is the bottom button, labelled B; its "X" the left one, labelled Y), so
// those two pairs are swapped back there, as Pokemon DS Widescreen does. (Its own inverse.)
inline int Labelled(int b)
{
#if defined(__SWITCH__)
    switch (b)
    {
    case SDL_CONTROLLER_BUTTON_A: return SDL_CONTROLLER_BUTTON_B;
    case SDL_CONTROLLER_BUTTON_B: return SDL_CONTROLLER_BUTTON_A;
    case SDL_CONTROLLER_BUTTON_X: return SDL_CONTROLLER_BUTTON_Y;
    case SDL_CONTROLLER_BUTTON_Y: return SDL_CONTROLLER_BUTTON_X;
    default: break;
    }
#endif
    return b;
}

struct Pads
{
    std::vector<SDL_GameController*> list;
    // Joysticks SDL has no GameController layout for (generic USB/DirectInput pads): opened as raw
    // SDL_Joystick, matching the launcher and DS player so controllers that work in the launcher
    // keep working in GBA and Game Boy games too.
    std::vector<SDL_Joystick*> joysticks;
    mutable std::vector<int> axesUsable; // 0 checking, 1 usable, 2 stuck non-zero
    std::vector<Uint32> openedAt;
    // (Held directions on any controller, with auto-repeat for the menus.)
    int heldDir = -1;
    Uint32 heldSince = 0, lastRepeat = 0, dirSeenAt = 0;

    static int JoyButtonToController(int button)
    {
        static const int order[] = {
            SDL_CONTROLLER_BUTTON_A, SDL_CONTROLLER_BUTTON_B, SDL_CONTROLLER_BUTTON_X, SDL_CONTROLLER_BUTTON_Y,
            SDL_CONTROLLER_BUTTON_LEFTSHOULDER, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER,
            SDL_CONTROLLER_BUTTON_BACK, SDL_CONTROLLER_BUTTON_START,
            SDL_CONTROLLER_BUTTON_LEFTSTICK, SDL_CONTROLLER_BUTTON_RIGHTSTICK, SDL_CONTROLLER_BUTTON_GUIDE
        };
        return button >= 0 && button < (int)(sizeof(order) / sizeof(order[0])) ? order[button] : -1;
    }
    bool Has(SDL_JoystickID id) const
    {
        for (SDL_GameController* c : list)
            if (SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(c)) == id) return true;
        for (SDL_Joystick* j : joysticks)
            if (SDL_JoystickInstanceID(j) == id) return true;
        return false;
    }
    bool HasJoystick(SDL_JoystickID id) const
    {
        for (SDL_Joystick* j : joysticks)
            if (SDL_JoystickInstanceID(j) == id) return true;
        return false;
    }
    void Open(int index)
    {
        if (Has(SDL_JoystickGetDeviceInstanceID(index))) return;
        if (SDL_IsGameController(index))
        {
            if (SDL_GameController* c = SDL_GameControllerOpen(index)) list.push_back(c);
            return;
        }
#if defined(GBAW_PHONE)
        return;
#else
        SDL_Joystick* j = SDL_JoystickOpen(index);
        if (!j) return;
        if (SDL_JoystickNumButtons(j) < 2)
        {
            SDL_JoystickClose(j);
            return;
        }
        joysticks.push_back(j);
        axesUsable.push_back(SDL_JoystickNumAxes(j) >= 2 ? 0 : 2);
        openedAt.push_back(SDL_GetTicks());
        const char* name = SDL_JoystickName(j);
        fprintf(stderr, "[gba] joystick without a known layout: %s (%d buttons, %d axes, %d hats)\n",
            name ? name : "?", SDL_JoystickNumButtons(j), SDL_JoystickNumAxes(j), SDL_JoystickNumHats(j));
#endif
    }
    void CloseAll()
    {
        for (SDL_GameController* c : list) SDL_GameControllerClose(c);
        list.clear();
        for (SDL_Joystick* j : joysticks) SDL_JoystickClose(j);
        joysticks.clear();
        axesUsable.clear();
        openedAt.clear();
    }
    void Close(SDL_JoystickID id)
    {
        for (size_t i = 0; i < list.size(); i++)
            if (SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(list[i])) == id)
            {
                SDL_GameControllerClose(list[i]);
                list.erase(list.begin() + (long)i);
                return;
            }
        for (size_t i = 0; i < joysticks.size(); i++)
            if (SDL_JoystickInstanceID(joysticks[i]) == id)
            {
                SDL_JoystickClose(joysticks[i]);
                joysticks.erase(joysticks.begin() + (long)i);
                axesUsable.erase(axesUsable.begin() + (long)i);
                openedAt.erase(openedAt.begin() + (long)i);
                return;
            }
    }
    // (b: as labelled, see Labelled.)
    bool Button(SDL_GameControllerButton b) const
    {
        for (SDL_GameController* c : list)
            if (SDL_GameControllerGetButton(c, (SDL_GameControllerButton)Labelled(b))) return true;
        for (SDL_Joystick* j : joysticks)
        {
            const int nb = SDL_JoystickNumButtons(j);
            for (int i = 0; i < nb; i++)
                if (JoyButtonToController(i) == (int)b && SDL_JoystickGetButton(j, i)) return true;
            if (SDL_JoystickNumHats(j) > 0)
            {
                const Uint8 h = SDL_JoystickGetHat(j, 0);
                if (b == SDL_CONTROLLER_BUTTON_DPAD_UP && (h & SDL_HAT_UP)) return true;
                if (b == SDL_CONTROLLER_BUTTON_DPAD_DOWN && (h & SDL_HAT_DOWN)) return true;
                if (b == SDL_CONTROLLER_BUTTON_DPAD_LEFT && (h & SDL_HAT_LEFT)) return true;
                if (b == SDL_CONTROLLER_BUTTON_DPAD_RIGHT && (h & SDL_HAT_RIGHT)) return true;
            }
        }
        return false;
    }
    int Axis(SDL_GameControllerAxis a) const
    {
        int best = 0;
        for (SDL_GameController* c : list)
        {
            const int v = SDL_GameControllerGetAxis(c, a);
            if (abs(v) > abs(best)) best = v;
        }
        if (a == SDL_CONTROLLER_AXIS_LEFTX || a == SDL_CONTROLLER_AXIS_LEFTY)
        {
            const int ax = a == SDL_CONTROLLER_AXIS_LEFTX ? 0 : 1;
            for (size_t k = 0; k < joysticks.size(); k++)
            {
                SDL_Joystick* j = joysticks[k];
                if (axesUsable[k] == 0 && SDL_GetTicks() - openedAt[k] >= 500)
                    axesUsable[k] = (abs(SDL_JoystickGetAxis(j, 0)) < 8000 && abs(SDL_JoystickGetAxis(j, 1)) < 8000) ? 1 : 2;
                if (axesUsable[k] == 1)
                {
                    const int v = SDL_JoystickGetAxis(j, ax);
                    if (abs(v) > abs(best)) best = v;
                }
            }
        }
        return best;
    }
    // Directions on the D-pads and left sticks: bits up, down, left, right.
    int Dirs() const
    {
        int d = 0;
        const int dead = 16000;
        if (Button(SDL_CONTROLLER_BUTTON_DPAD_UP) || Axis(SDL_CONTROLLER_AXIS_LEFTY) < -dead) d |= 1;
        if (Button(SDL_CONTROLLER_BUTTON_DPAD_DOWN) || Axis(SDL_CONTROLLER_AXIS_LEFTY) > dead) d |= 2;
        if (Button(SDL_CONTROLLER_BUTTON_DPAD_LEFT) || Axis(SDL_CONTROLLER_AXIS_LEFTX) < -dead) d |= 4;
        if (Button(SDL_CONTROLLER_BUTTON_DPAD_RIGHT) || Axis(SDL_CONTROLLER_AXIS_LEFTX) > dead) d |= 8;
        return d;
    }
    // The menus' directions from the controllers, repeating while held.
    void MenuDirs(MenuIn& in)
    {
        const int d = Dirs();
        int dir = (d & 1) ? 0 : (d & 2) ? 1 : (d & 4) ? 2 : (d & 8) ? 3 : -1;
        const Uint32 now = SDL_GetTicks();
        // (Let go for under 45 ms: still held. Some pads (an 8BitDo Lite 2 on an iPad, #202) drop the
        // D-pad for a moment while it is held, and the menu moved twice for one press.)
        if (dir >= 0) dirSeenAt = now;
        else if (heldDir >= 0 && now - dirSeenAt < 45) dir = heldDir;
        bool fire = false;
        if (dir != heldDir)
        {
            heldDir = dir;
            heldSince = lastRepeat = now;
            fire = dir >= 0;
        }
        else if (dir >= 0 && now - heldSince > 400 && now - lastRepeat > 90)
        {
            lastRepeat = now;
            fire = true;
        }
        if (!fire) return;
        if (dir == 0) in.up = true;
        if (dir == 1) in.down = true;
        if (dir == 2) in.left = true;
        if (dir == 3) in.right = true;
    }
};

// A note for whoever is looking: stderr, or Android's log (logcat) there.
void Note(const char* fmt, ...)
{
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
#if defined(__ANDROID__)
    SDL_Log("%s", buf);
#else
    fprintf(stderr, "%s\n", buf);
#endif
}

// A test script: "key FRAME NAME [HOLD]", "touch FRAME X,Y [HOLD]" (0 to 1 across the window),
// "shot FRAME FILE.bmp", "quit FRAME". Frames are the program's own, one GBA frame each; in
// real-time runs (GBAW_TEST_REALTIME) they are the game's frames from its start, which come at
// the screen's pace.
struct ScriptLine
{
    int frame;
    std::string what, arg;
    int hold;
    int done = 0; // 1: pressed (or done), 2: let go
};

// ---------------------------------------------------------------------------------------------

// RetroAchievements' map of a GBA: 32 KB of internal work RAM from 0, 256 KB of external work
// RAM from 0x8000, and 64 KB of the save RAM currently mapped from 0x48000.
#ifdef GBAW_CHEATS
// The running game for the cheats: mGBA's own reads and writes (a write to the ROM is a patch).
struct CheatBus : GbaCheats::Bus
{
    struct mCore* core = nullptr;
    uint8_t R8(uint32_t a) override { return (uint8_t)core->rawRead8(core, a, -1); }
    uint16_t R16(uint32_t a) override { return (uint16_t)core->rawRead16(core, a, -1); }
    uint32_t R32(uint32_t a) override { return core->rawRead32(core, a, -1); }
    void W8(uint32_t a, uint8_t v) override { core->rawWrite8(core, a, -1, v); }
    void W16(uint32_t a, uint16_t v) override { core->rawWrite16(core, a, -1, v); }
    void W32(uint32_t a, uint32_t v) override { core->rawWrite32(core, a, -1, v); }
};
#endif

uint32_t ReadRa(void* p, uint32_t address, uint8_t* buffer, uint32_t bytes)
{
    auto* core = (struct mCore*)p;
    if (!core || !core->board || !buffer) return 0;
    auto* gba = (struct GBA*)core->board;
    const uint8_t* iw = (const uint8_t*)gba->memory.iwram;
    const uint8_t* ew = (const uint8_t*)gba->memory.wram;
    const uint8_t* save = nullptr;
    size_t saveN = 0;
    if (gba->memory.savedata.currentBank)
    {
        // Flash: the 64 KB bank the bus shows (Pokemon's save is 128 KB of flash, one bank at a time).
        save = gba->memory.savedata.currentBank;
        saveN = 0x10000;
    }
    else if (gba->memory.savedata.data)
    {
        save = gba->memory.savedata.data;
        const size_t n = GBASavedataSize(&gba->memory.savedata);
        saveN = n < 0x10000 ? n : 0x10000;
    }
    uint32_t done = 0;
    for (; done < bytes; done++)
    {
        const uint32_t a = address + done;
        if (a < 0x8000)
        {
            if (!iw) break;
            buffer[done] = iw[a];
        }
        else if (a < 0x48000)
        {
            if (!ew) break;
            buffer[done] = ew[a - 0x8000];
        }
        else if (a < 0x58000)
        {
            const uint32_t o = a - 0x48000;
            if (!save || o >= saveN) break;
            buffer[done] = save[o];
        }
        else
            break;
    }
    return done;
}

struct App
{
    // Where things are
    std::string data, roms, saves, states;
    Settings set;

    SDL_Window* win = nullptr;
    SDL_Renderer* ren = nullptr;
    SDL_Texture* gameTex = nullptr;   // the GBA picture, MaxW x 160
    SDL_Texture* zoomTex = nullptr;   // ZOOM / LOOK AROUND: the window shown, up to 800 x 800
    SDL_Texture* zoomHdTex = nullptr; // ... through the HD filter (grown to the largest asked for)
    int zoomHdW = 0, zoomHdH = 0;
    SDL_Texture* bigTex = nullptr;    // the same scaled up by a whole number (SCALING: SHARP)
    SDL_Texture* hdTex = nullptr;     // HD FILTER: the picture redrawn by xBRZ, HdFactor times as big
    SDL_Texture* lcdTex = nullptr;    // LCD EFFECT: the grid, the size the picture is drawn at
    int lcdW = 0, lcdH = 0, lcdCols = 0, lcdRows = 0;
    uint64_t videoGen = 1, zoomGen = 1, cableGen = 1;
    uint64_t gameTexGen = 0, hdTexGen = 0, bigTexGen = 0, zoomTexGen = 0, zoomHdTexGen = 0, cableTexGen = 0;
    int gameTexW = 0, gameTexH = 0, hdTexW = 0, hdTexH = 0;
    int bigTexSrcW = 0, bigTexSrcH = 0, bigTexN = 0;
    int zoomTexW = 0, zoomTexH = 0, zoomHdTexW = 0, zoomHdTexH = 0, zoomHdTexF = 0;
    bool gameTexColour = false, hdTexColour = false, bigTexColour = false, zoomTexColour = false, zoomHdTexColour = false;
    std::vector<uint32_t> fxSrc, fxOut, colourLut;
    // Helpers for HD FILTER: xBRZ shares the picture out among the processor's cores by rows.
    struct Workers
    {
        std::vector<std::thread> threads;
        std::mutex m;
        std::condition_variable cv, done;
        std::function<void(int)> job;
        int jobs = 0, next = 0, left = 0;
        bool quit = false;
        void Start(int n)
        {
            for (int i = 0; i < n; i++) threads.emplace_back([this, i] { Loop(i); });
        }
        void Loop(int index)
        {
#if defined(__SWITCH__)
            // (A thread starts on the program's own core there: each helper to a core of its own.)
            svcSetThreadCoreMask(CUR_THREAD_HANDLE, 1 + index % 2, 1u << (1 + index % 2));
#else
            (void)index;
#endif
            std::unique_lock<std::mutex> l(m);
            for (;;)
            {
                cv.wait(l, [&] { return quit || next < jobs; });
                if (quit) return;
                const int i = next++;
                l.unlock();
                job(i);
                l.lock();
                if (--left == 0) done.notify_all();
            }
        }
        void Run(int n, const std::function<void(int)>& f)
        {
            std::unique_lock<std::mutex> l(m);
            job = f;
            jobs = n;
            next = 0;
            left = n;
            cv.notify_all();
            while (next < jobs)
            {
                const int i = next++;
                l.unlock();
                job(i);
                l.lock();
                if (--left == 0) done.notify_all();
            }
            done.wait(l, [&] { return left == 0; });
            jobs = next = 0;
        }
        ~Workers()
        {
            {
                std::lock_guard<std::mutex> l(m);
                quit = true;
            }
            cv.notify_all();
            for (std::thread& t : threads) t.join();
        }
    } workers;
    bool workersStarted = false;
    int bigW = 0, bigH = 0;
    SDL_Texture* uiTex = nullptr;
    SDL_Texture* glassTex = nullptr; // (built into Fulldex: the glass pause menu, the window's size)
    int glassTexW = 0, glassTexH = 0;
    int uiTexW = 0, uiTexH = 0;
    Canvas ui;
    struct UiStateKey
    {
        int uiW = 0, uiH = 0;
        int screen = -1;
        bool paused = false;
        bool hasCore = false;
        bool touchUi = false;
        bool padLast = false;
        uint32_t touchHeld = 0;
        bool fastToggle = false;
        bool navOpen = false;
        bool zoomOn = false;
        uint64_t touchProfileGen = 0;
        bool showFps = false;
        int fpsShown = -1;
        bool toastActive = false;
        uint64_t toastGen = 0;
        bool needFolder = false;
        uint64_t listGen = 0;
        int listSel = -1;
        int settingsBack = -1;
        int settingsSel = -1;
        uint64_t setGen = 0;
        int pausePage = -1;
        int pauseSel = -1;
        uint64_t pauseHash = 0;
        bool operator==(const UiStateKey& o) const
        {
            return uiW == o.uiW && uiH == o.uiH && screen == o.screen && paused == o.paused &&
                   hasCore == o.hasCore && touchUi == o.touchUi && padLast == o.padLast &&
                   touchHeld == o.touchHeld && fastToggle == o.fastToggle && navOpen == o.navOpen &&
                   zoomOn == o.zoomOn && touchProfileGen == o.touchProfileGen &&
                   showFps == o.showFps && fpsShown == o.fpsShown &&
                   toastActive == o.toastActive && toastGen == o.toastGen &&
                   needFolder == o.needFolder && listGen == o.listGen && listSel == o.listSel &&
                   settingsBack == o.settingsBack && settingsSel == o.settingsSel && setGen == o.setGen &&
                   pausePage == o.pausePage && pauseSel == o.pauseSel && pauseHash == o.pauseHash;
        }
        bool operator!=(const UiStateKey& o) const { return !(*this == o); }
    };
    UiStateKey lastUiKey;
    bool uiHasContent = false;
    bool uiForceRedraw = true;
    uint64_t touchProfileGen = 1, toastGen = 0, listGen = 1;
    int touchLayoutW = 0, touchLayoutH = 0;
    uint64_t touchLayoutProfGen = 0;
    int settingsScroll = 0;
    bool shortcutWas[3] = {};
    int zframes = 0;
    void ResetTexCaches()
    {
        gameTexGen = hdTexGen = bigTexGen = zoomTexGen = zoomHdTexGen = cableTexGen = 0;
        uiForceRedraw = true;
    }
    bool testMode = false;
    // Built into the all-in-one launcher (embed.h): no list of its own; QUIT GAME ends Run.
    bool embedded = false;
    std::string listCache;   // what each ROM is (Games::Scan): saves/rom-list.txt
    bool realTime = true;  // paced and drawn as for play (tests: only with GBAW_TEST_REALTIME)
    int maxTex = 8192;
    unsigned long long gameFrames = 0;
    bool shotTaken = false;

    enum Screen { LIST, SETTINGS, PLAY } screen = LIST;
    Screen settingsBack = LIST;
    std::vector<Games::Game> games;
    GbaLink::Link cable;          // LINK CABLE: the second game joined to this one
    std::vector<int> linkChoices; // (its page's games, by their place in games)
    SDL_Texture* cableTex = nullptr;
    int listSel = 0;
    int listCols = 3; // (the game list's columns, as last drawn: up and down move by a row)
    int settingsSel = 0;
#if defined(__SWITCH__)
    bool padLast = true; // the last input was a controller's (the hints follow it)
#else
    bool padLast = false;
#endif
    bool leftTrigger = false;
    bool needFolder = false;      // Android: no ROM folder chosen yet
    bool pickingFolder = false;   // Android: the folder picker is open
    // Touch: the on-screen controls (shown while the last input was a touch), the buttons each
    // finger is on, and where the menus' rows were drawn (for taps), in canvas pixels.
#if defined(GBAW_PHONE)
    bool touchUi = true;
#else
    bool touchUi = false;
#endif
    Touch::Layout touchLayout;
    TouchLayout::Profile touchProfile;
    std::map<SDL_FingerID, uint32_t> fingers;
    uint32_t touchHeld = 0;
    // A button touched and let go before the game's next frame still reaches the game, for a
    // few frames (a quick tap would otherwise come and go between two of its frames).
    uint32_t touchTap = 0;
    int touchTapFrames = 0;
    int uiScale = 1, uiOffX = 0, uiOffY = 0;
    std::vector<std::pair<UiRect, int>> tapRects; // (where, which item)
    // The games' art on the list: drawn at the screen's own resolution over the menus' canvas.
    struct ArtSpot { UiRect at; std::string code; bool chosen; };
    std::vector<ArtSpot> artSpots;
    std::map<std::string, SDL_Texture*> artTex;
    UiRect backRect, settingsRect;

    // The game
    struct mCore* core = nullptr;
    Games::Game game;
    std::vector<uint32_t> video = std::vector<uint32_t>((size_t)MaxW * GbaH);
    // ZOOM and the look-around (pokedaisy/): the game known to WIDE (by its ROM's CRC-32 before the widescreen
    // patch), the camera, the frame's middle 240 x 160 as WIDE wants it, and the window drawn after the last frame
    // (shown instead of the picture while zoomShown: past what the widescreen patch draws).
    bool pkWide = false;
    // EXPAND (PokeDaisy's way, GPL-3.0): a game with no widescreen patch that WIDE knows (Emerald Rogue) is still
    // widescreen on the map, the sides drawn from the game's map by WIDE's view, as ZOOM at 1x. noPatch: this game
    // has no patch (the picture stays the GBA's own 240 wide); expandOnly: and WIDE knows it.
    bool noPatch = false, expandOnly = false;
    // GAMEPLAY (gameplay.h): the ROM's writes for INSTANT TEXT and REUSABLE TMS, which of them are in, the game's wild
    // encounter switch, and whether pk_wide.c knows this game's field (RUN INDOORS, WILD ENCOUNTERS).
    std::vector<GbaGameplay::Write> gpText, gpTms;
    GbaGameplay::ExpShareSites gpExp; // (EXP SHARE: gSentPokesToOpponent, FULL's writes)
    bool gpExpFullOn = false;
    std::vector<GbaGameplay::CapSite> gpCap; // (LEVEL CAP: getexp's two level checks)
    int gpCapOn = 0;                         // (the cap written now; 0 none)
    int gpCapTick = 0;
    bool gpCapBattleWas = false;
    std::vector<GbaGameplay::Write> gpHm; // (NO HMS NEEDED's writes)
    bool gpHmOn = false;
    bool gpTextOn = false, gpTmsOn = false, gpField = false;
    uint32_t gpWild = 0;
    GbaGameplay::ShinyRoller shiny;
    int gpState = 0; // (the last frame's PK_FIELD_* bits)
    float tintNow[3] = { 256, 256, 256 };
    int tintSent[3] = { 256, 256, 256 }, tintFrames = 0, dnLog = 0;
    PkWideCamera::Camera camera;
    std::vector<uint32_t> frame240 = std::vector<uint32_t>((size_t)GbaW * GbaH);
    std::vector<uint32_t> zoomBuf = std::vector<uint32_t>((size_t)PkWideCamera::Camera::MaxW * PkWideCamera::Camera::MaxH);
    PkWideCamera::Window zoomWin;
    bool zoomShown = false;
    // (ZOOM pressed at 1x with the stick still: WIDE's scene is not read then (the skip), so it may be old. zoomAsk
    // is the frames left until it has been read fresh, then the step is taken; sceneFresh: the last frame read it.)
    int zoomAsk = 0;
    bool sceneFresh = false;
    int wideExtra = -1;
    GbWide::Layer gbWide; // (a Game Boy game's columns either side, from its map)
    bool gbWidePatched = false; // (its wide patch applied: its states are made with it)
    std::string gbCart; // (the cartridge's SHA-1, before any patch)
    bool gb = false; // the game is a Game Boy one (Red, Blue, Yellow): mGBA's GB core, none of the GBA extras
    bool paused = false;
    Menu pause;
    bool fastToggle = false;
    FastForwardButton fastButton;
    bool fastInputFocused = true;
    uint32_t tapDirs = 0;
    Uint32 tapSince = 0;
    bool tapSlow = false; // fast forward held, at normal speed for a direction's first quarter second
    bool plusHeld = false, plusCombo = false; // START (+) held, and SELECT (-) pressed with it
    bool comboOn = false;                     // START and SELECT pressed together, till both are let go
    Uint32 plusAt = 0, minusAt = 0;           // when START, SELECT went down
    Uint32 plusPulse = 0, minusPulse = 0;     // a short tap of one alone: given to the game till then
#ifdef GBAW_EMBEDDED
    // RetroAchievements, from the program this is built into (embed.h). None in the standalone game.
    const GbaWide::AchievementsHost* ra = nullptr;
    bool raReady = false;
    enum PausePage { P_ROOT, P_RA, P_LIST, P_LOGIN, P_CHEATS, P_DISPLAY, P_SOUND, P_CONTROLS, P_SETTINGS, P_QUIT, P_RESET, P_SAVE, P_LOAD, P_DEX, P_DEXENTRY, P_COMP, P_PARTY, P_BAG, P_PLACE, P_BATTLE, P_GUIDE, P_GAMEPLAY, P_FLY, P_FLYMON, P_BOXES, P_BOXMON, P_PARTYMON, P_ITEM, P_ITEMMON, P_ITEMMOVE, P_DEXKEYS, P_LINK, P_KEYS } pausePage = P_ROOT;
    // KEYS AND BUTTONS (CONTROLS): the same keys and buttons as the DS games, changed here for both (written
    // into Fulldex's settings, the map_ lines). keysCapture: the action waiting for its key or button.
    int keysCapture = -1;
    bool keysPad = false;
    Uint32 keysAt = 0;
    bool keysResetAsk = false;
    std::string controlsPath;
    // POKEDEX (gba_dex.h): the ROM as it was before the widescreen patch, read when first opened;
    // the species of each of its list's rows, the one whose page is open, and that one's pictures.
    std::vector<uint8_t> dexRom;
    GbaDex::Data dex;
    bool dexTried = false;
    std::vector<int> dexRows;
    // (POKEDEX SEARCH: what is typed on its SEARCH row; the list shows only the Pokemon it matches.)
    std::string dexQuery = getenv("GBAW_TEST_DEXQUERY") ? getenv("GBAW_TEST_DEXQUERY") : "";
    int dexSpecies = 0, dexPicFor = -1;
    GbaDex::Picture dexPic, dexShiny;
    // COMPANION (gba_companion.h): this game's addresses (none: not a game it knows), what was read
    // when the pause menu opened, and each party Pokemon's picture.
    const GbaCompanion::Config* compConfig = nullptr;
    GbaCompanion::Snapshot comp;
    std::vector<GbaDex::Picture> compPics;
    GbaDex::Picture foePic;
    std::vector<bool> guideShown; // (GUIDE: the answers chosen, while this game runs)
    std::string gameCode;
    // The pause menu as the DS games draw it (gba_glass.h): the page made from `pause` (BuildGlass),
    // which of pause's rows each of its items is (-1: the page's own BACK), the item chosen on it
    // (-1: the one for pause.selected), the paused game's picture it is drawn over, and a tap's
    // slider value or choice card for the chosen setting.
    GbaGlass::Page glass;
    // FULLDEX NAV (gba_glass.h, fulldex_nav.h): the DS games' watch over the running game, L3 (a click of the left
    // stick) or N. Its ENCOUNTERS count is kept beside the save states (<game>.counter: the count, then whether shown).
    bool navOpen = false, navToggle = false, navCountShown = false, navBattleWas = false, navCountLoaded = false;
    int navReturn = -1; // (a page opened from FULLDEX NAV: Back from it goes back to the watch)
    int navSel = 0, navCount = 0;
    int navRepelWas = -1; bool navRepelAsk = false, navRepelDue = false; // (REPEL PROMPT: the steps last seen; the watch opened by one wearing off)
    Uint32 navResetAsk = 0;
    uint32_t navKeysWas = 0;
    unsigned long long navBattleAt = 0;
    bool navRepelAvailable = false;
    SDL_Texture* navTex = nullptr;
    int navTexW = 0, navTexH = 0;
    bool navLastOpen = false;
    std::vector<int> glassRow;
    int glassSel = -1;
    PausePage glassPage = P_ROOT;
    std::vector<uint32_t> glassShot;
    int glassShotW = 0, glassShotH = 0;
    int glassSlider = -1, glassPick = -1;
    std::vector<const Setting*> pageSettings; // the settings on the DISPLAY, SOUND or CONTROLS page, row by row
    bool typing = false;
    int raField = 0; // 0 the user name, 1 the password
    std::string raUser, raPass;
    std::vector<std::string> achDesc; // the achievements list's descriptions, beside its rows
#endif
    bool dexTyping = false; // (typing on the POKEDEX's SEARCH row)
    int swapInterval = 1; // (Linux at 120 Hz or more: the refreshes the driver holds each picture for, #173)
#ifdef GBAW_EMBEDDED
    // TWO SCREENS (an AYN Thor's or another dual-screen handheld's bottom screen, SECOND SCREEN on in the
    // DS games' settings or at setup): the companion there as you play, as PokeDaisy has it. Read and
    // drawn again twice a second, or at once when a tab is tapped.
    std::unique_ptr<AndroidSecondScreen> second;
    int secondTab = 0, secondTabBefore = -1, secondTabRects[6][4] = {};
    bool secondDown = false, secondWasBattle = false;
    unsigned long long secondNext = 0;
    std::string secondPlaceKey;
    GbaGlass::Live secondLive;
    void SecondFrame()
    {
        if (!core || screen != PLAY) { if (second) { second->Stop(); second.reset(); } return; }
        if (!second) { second = std::make_unique<AndroidSecondScreen>(true); secondNext = 0; }
        const uint64_t st = second->State();
        if (DsDisplayState::Mode(st) == 0) { secondNext = 0; return; }
        const bool accepting = (st & DsDisplayState::AcceptingFrames) != 0;
        // (Until the display has shown a picture: one every frame.)
        bool now = secondNext == 0 || gameFrames >= secondNext || (accepting && !(st & DsDisplayState::Ready));
        const bool down = (st & DsDisplayState::Ready) && (st & (1ULL << 24));
        if (down && !secondDown)
        {
            const int x = (int)(st & 4095), y = (int)((st >> 12) & 4095);
            for (int i = 0; i < 6; i++)
                if (x >= secondTabRects[i][0] && x < secondTabRects[i][0] + secondTabRects[i][2] && y >= secondTabRects[i][1] && y < secondTabRects[i][1] + secondTabRects[i][3])
                { secondTab = i; secondTabBefore = -1; now = true; }
        }
        secondDown = down;
        if (!now || !accepting) return;
        secondNext = gameFrames + 30;
        ReadCompanion();
        GbaGlass::Live& l = secondLive;
        l.mons.clear();
        for (int i = 0; i < (int)comp.party.size(); i++) l.mons.push_back(MonCardFor(i));
        l.pockets.clear();
        for (const auto& p : comp.pockets)
        {
            GbaGlass::Live::Pocket pk;
            // (Titled as the DS games' pockets are: "TM CASE" as "TM Case", "POKE BALLS" as "Pok\xC3\xA9 Balls".)
            pk.name = DexTitle(p.first);
            if (pk.name.rfind("Tm ", 0) == 0 || pk.name.rfind("Hm ", 0) == 0) { pk.name[1] = 'M'; }
            if (pk.name.rfind("Poke ", 0) == 0) pk.name = "Pok\xC3\xA9" + pk.name.substr(4);
            pk.stacks = (int)p.second.size();
            for (const auto& it : p.second) pk.total += it.quantity;
            l.pockets.push_back(pk);
        }
        l.money = comp.money;
        l.seen = l.caught = 0;
        for (size_t n = 1; n < comp.seen.size(); n++) { l.seen += comp.seen[n] ? 1 : 0; l.caught += n < comp.caught.size() && comp.caught[n] ? 1 : 0; }
        l.dexTotal = comp.seen.size() > 1 ? (int)comp.seen.size() - 1 : 0;
        // (The map only when it is shown and you have moved to another place: it is made from the ROM.)
        const std::string pkey = std::to_string(comp.mapGroup) + "." + std::to_string(comp.mapNum);
        if (secondTab == 2 && pkey != secondPlaceKey)
        {
            secondPlaceKey = pkey;
            GbaDex::Data::RegionPicture region = dex.Region(comp.mapGroup, comp.mapNum);
            l.place = DexTitle(dex.PlaceOf(comp.mapGroup, comp.mapNum));
            l.map.clear(); l.mapW = l.mapH = 0; l.markerX = l.markerY = -1;
            if (region.ok) { l.map = std::move(region.px); l.mapW = region.w; l.mapH = region.h; l.markerX = region.markerX; l.markerY = region.markerY; }
        }
        l.battle.clear();
        if (comp.inBattle && !comp.foeParty.empty())
        {
            l.battle.push_back(MonCardOf(comp.foeParty[0], nullptr));
            if (!comp.party.empty()) l.battle.push_back(MonCardFor(0));
        }
        CompanionTabs::Battle(!l.battle.empty(), secondWasBattle, secondTab, secondTabBefore);
        const int w = 960, h = 720;
        second->Submit(GbaGlass::LiveDraw(l, w, h, secondTab, secondTabRects), w, h);
    }
#endif
    bool TypingNow() const
    {
#ifdef GBAW_EMBEDDED
        if (typing) return true;
#endif
        return dexTyping;
    }
#ifdef GBAW_CHEATS
    GbaCheats::Engine cheats;
    CheatBus cheatBus;
    std::string cheatsFile; // which are on: <cheats folder>/<game>-on.txt
    // Codes of your own (Action Replay, GameShark or CodeBreaker), as the DS games take them: a text file in
    // the cheats folder named after the ROM (My Hack.txt for My Hack.gba) or else after the game's code
    // (BPEE.txt for Emerald), a cheat's name on a line and its code under it. mGBA's own cheat device runs
    // them. Which are on: <cheats folder>/<game>-codes-on.txt, a name a line.
    struct UserCheat { std::string name; std::vector<std::string> lines; struct mCheatSet* set = nullptr; };
    std::vector<UserCheat> userCheats;
    std::string userCheatsFile;
    int UserCheatsOn() const { int n = 0; for (const UserCheat& u : userCheats) n += u.set && u.set->enabled; return n; }
    int CheatsOn() const { return cheats.OnCount() + UserCheatsOn(); }
    bool CheatsShown() const { return cheats.Active() || !userCheats.empty(); }
    static bool ReadText(const std::string& path, std::string& out)
    {
        FILE* f = fopen(path.c_str(), "rb");
        if (!f) return false;
        out.clear();
        char buf[4096];
        size_t got;
        while ((got = fread(buf, 1, sizeof buf, f)) > 0 && out.size() < (1u << 20)) out.append(buf, got);
        fclose(f);
        return true;
    }
    void LoadUserCheats(const std::string& folder, const std::string& romPath, const std::string& code)
    {
        userCheats.clear();
        std::string stem = romPath;
        const size_t slash = stem.find_last_of("/\\");
        if (slash != std::string::npos) stem = stem.substr(slash + 1);
        const size_t dot = stem.rfind('.');
        if (dot != std::string::npos) stem = stem.substr(0, dot);
        std::string text, from;
        // (Looked for beside the GBA saves (their cheats folder), then in the cheats folder the
        // player chose in FOLDERS, where the DS games' codes are.)
        std::vector<std::string> files = { folder + "/" + stem + ".txt", folder + "/" + code + ".txt" };
        if (!FolderSet::CheatsDir().empty() && FolderSet::CheatsDir() != folder)
            for (const std::string& name : { stem, code }) files.push_back(FolderSet::CheatsDir() + "/" + name + ".txt");
        for (const std::string& file : files)
            if (!code.empty() && ReadText(file, text)) { from = file; break; }
        if (from.empty()) return;
        fprintf(stderr, "[gba] codes of your own: %s\n", from.c_str());
        // (A code line: hex digits, with spaces or a colon between, 12 or more of them. Anything else
        // is a cheat's name; a line starting with # is a note.)
        auto isCode = [](const std::string& l) {
            int hex = 0;
            for (char c : l)
            {
                if (isxdigit((unsigned char)c)) hex++;
                else if (c != ' ' && c != ':' && c != '\t' && c != '-') return false;
            }
            return hex >= 12;
        };
        size_t at = 0;
        while (at <= text.size())
        {
            size_t end = text.find('\n', at);
            if (end == std::string::npos) end = text.size();
            std::string l = text.substr(at, end - at);
            at = end + 1;
            while (!l.empty() && (l.back() == '\r' || l.back() == ' ' || l.back() == '\t')) l.pop_back();
            size_t lead = 0;
            while (lead < l.size() && (l[lead] == ' ' || l[lead] == '\t')) lead++;
            l = l.substr(lead);
            if (l.empty() || l[0] == '#') continue;
            if (isCode(l))
            {
                if (userCheats.empty()) userCheats.push_back({ "CODE" });
                userCheats.back().lines.push_back(l);
            }
            else userCheats.push_back({ l });
        }
        userCheats.erase(std::remove_if(userCheats.begin(), userCheats.end(), [](const UserCheat& u) { return u.lines.empty(); }), userCheats.end());
        struct mCheatDevice* device = userCheats.empty() ? nullptr : core->cheatDevice(core);
        if (!device) { userCheats.clear(); return; }
        std::set<std::string> on;
        if (ReadText(userCheatsFile, text))
            for (size_t a = 0; a < text.size();)
            {
                size_t e = text.find('\n', a);
                if (e == std::string::npos) e = text.size();
                std::string n = text.substr(a, e - a);
                while (!n.empty() && n.back() == '\r') n.pop_back();
                if (!n.empty()) on.insert(n);
                a = e + 1;
            }
        for (UserCheat& u : userCheats)
        {
            u.set = device->createSet(device, u.name.c_str());
            bool ok = true;
            for (const std::string& l : u.lines) ok = mCheatAddLine(u.set, l.c_str(), GBA_CHEAT_AUTODETECT) && ok;
            u.set->enabled = on.count(u.name) > 0;
            mCheatAddSet(device, u.set);
            if (!ok) fprintf(stderr, "[gba] cheat %s: a line of its code was not understood\n", u.name.c_str());
        }
        fprintf(stderr, "[gba] codes of your own: %d from %s, %d on\n", (int)userCheats.size(), from.c_str(), UserCheatsOn());
    }
    bool SaveUserCheats() const
    {
        FILE* f = fopen(userCheatsFile.c_str(), "wb");
        if (!f) return false;
        for (const UserCheat& u : userCheats) if (u.set && u.set->enabled) fprintf(f, "%s\n", u.name.c_str());
        return fclose(f) == 0;
    }
#endif
    // After a menu closes, the game gets no keys until all are let go (Enter or A choosing in
    // the pause menu would otherwise press the game's START or A).
    bool holdKeys = false;

    // Sound
    SDL_AudioDeviceID audio = 0;
    SDL_AudioSpec have{};
    struct mAudioResampler resampler{};
    struct mAudioBuffer audioOut{};
    std::vector<int16_t> audioTmp;

    // Input
    Pads pads;
    bool key[SDL_NUM_SCANCODES] = {};

    // Messages and the FPS counter
    std::string toast;
    Uint32 toastUntil = 0;
    int fpsFrames = 0, fpsShown = 0;
    Uint32 fpsSince = 0;

    // Tests
    std::vector<ScriptLine> script;
    int frame = 0;
    bool quit = false;

    void Toast(const std::string& t, Uint32 ms = 2500)
    {
        toast = t;
        toastUntil = SDL_GetTicks() + ms;
        toastGen++;
        fprintf(stderr, "%s\n", t.c_str());
    }

    // -----------------------------------------------------------------------------------------
    // Folders

    void Folders(const std::string& dataArg)
    {
#if defined(__SWITCH__)
        data = "/switch/pokemon-gba-wide";
#elif defined(__ANDROID__)
        // The folder the player chose for their ROMs holds everything (saves, states,
        // settings); until one is chosen, the app's own folder.
        data = Android::RomFolder();
        needFolder = data.empty();
        if (needFolder)
        {
            const char* ext = SDL_AndroidGetExternalStoragePath();
            data = ext ? ext : ".";
        }
#else
        if (!dataArg.empty())
            data = dataArg;
        else if (getenv("APPIMAGE"))
        {
            // (An AppImage's own folder can't be written to.)
            char* pref = SDL_GetPrefPath("", "pokemon-gba-wide");
            data = pref ? pref : ".";
            SDL_free(pref);
        }
        else
        {
            char* base = SDL_GetBasePath();
            data = base ? base : ".";
            SDL_free(base);
        }
#endif
        if (!dataArg.empty()) data = dataArg;
        while (data.size() > 1 && (data.back() == '/' || data.back() == '\\')) data.pop_back();
        roms = data + "/roms";
#if defined(__ANDROID__)
        if (!needFolder) roms = data;
#endif
        saves = data + "/saves";
        states = data + "/states";
        Games::MakeDir(data);
        Games::MakeDir(roms);
        Games::MakeDir(saves);
        Games::MakeDir(states);
        set.Load(data + "/settings.ini");
        touchProfile.Load(data + "/touch-layout-gba.cfg");
        touchProfileGen++;
        listCache = saves + "/rom-list.txt";
    }

    // The launcher's folders (embed.h): its roms and saves, and this one's settings and save
    // states in data, named so as not to be taken for the launcher's own.
    void UseFolders(const std::string& romsDir, const std::string& savesDir, const std::string& dataDir)
    {
        data = dataDir;
        roms = romsDir;
        saves = savesDir;
        states = data + "/states";
        needFolder = false;
        Games::MakeDir(saves);
        Games::MakeDir(states);
        set.Load(data + "/gba-settings.ini");
        set.TakeAlias("aspect", "widescreen");
        touchProfile.Load(data + "/touch-layout-gba.cfg");
        touchProfileGen++;
        listCache = saves + "/gba-rom-list.txt";
    }

    // -----------------------------------------------------------------------------------------
    // The window

    // fullscreen: -1 as the settings say (or as the window size: none, the settings'), else as given.
    bool OpenWindow(int w, int h, int fullscreen = -1)
    {
        Uint32 flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI;
#if defined(__SWITCH__) || defined(GBAW_PHONE)
        flags |= SDL_WINDOW_FULLSCREEN;
        (void)fullscreen;
#else
        if (fullscreen > 0 || (fullscreen < 0 && !w && set.Int("fullscreen"))) flags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
#endif
        if (!w)
        {
            w = 1280;
            h = 720;
        }
        win = SDL_CreateWindow(embedded ? "Pokemon Widescreen" : "Pokemon GBA Widescreen", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, w, h, flags);
        if (!win) return false;
#if !defined(__SWITCH__) && !defined(GBAW_PHONE)
        if (SDL_Surface* icon = SDL_CreateRGBSurfaceWithFormat(0, 64, 64, 32, SDL_PIXELFORMAT_ARGB8888))
        {
            for (int y = 0; y < 64; y++)
                for (int x = 0; x < 64; x++) ((uint32_t*)((uint8_t*)icon->pixels + y * icon->pitch))[x] = IconPixel(x, y, 64);
            SDL_SetWindowIcon(win, icon);
            SDL_FreeSurface(icon);
        }
#endif
        if (!realTime)
            // (Tests draw in software, unless GBAW_TEST_GPU asks for the graphics card's path.)
            ren = SDL_CreateRenderer(win, -1, (getenv("GBAW_TEST_GPU") ? SDL_RENDERER_ACCELERATED : SDL_RENDERER_SOFTWARE) | SDL_RENDERER_TARGETTEXTURE);
        else
        {
            ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC | SDL_RENDERER_TARGETTEXTURE);
            if (!ren) ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_PRESENTVSYNC | SDL_RENDERER_TARGETTEXTURE);
            if (!ren) ren = SDL_CreateRenderer(win, -1, 0);
#if defined(__linux__) && !defined(__ANDROID__)
            // Linux on a screen at 120, 180 or 240 Hz (a Steam Deck docked at 120, #173): the driver
            // holds each picture for 2, 3 or 4 refreshes, so they come back 60 a second and Run()
            // settles on a frame each. Showing every refresh and running a frame every 2nd, the
            // pictures came back unevenly there, the rate check gave up and the clock ran it at 40.
            // A 60 Hz screen is as before. SSR_SWAP_PACE=0 keeps the old way.
            SDL_DisplayMode dm;
            const int hz = ren && !SDL_GetWindowDisplayMode(win, &dm) ? dm.refresh_rate : 0;
            const int n = (hz + 30) / 60;
            if (n > 1 && std::abs(hz - n * 60) <= 1 && !(getenv("SSR_SWAP_PACE") && getenv("SSR_SWAP_PACE")[0] == '0'))
            {
                const bool ok = SDL_GL_SetSwapInterval(n) == 0;
                if (ok) swapInterval = n;
                fprintf(stderr, "[gba] %d Hz: swap interval %d: %s\n", hz, n, ok ? "the driver paces the pictures" : SDL_GetError());
            }
#endif
        }
        if (!ren) return false;
        SDL_RendererInfo info;
        if (!SDL_GetRendererInfo(ren, &info) && info.max_texture_width > 0)
            maxTex = std::min(info.max_texture_width, info.max_texture_height);
        gameTex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, MaxW, GbaH);
        if (!gameTex) return false;
        SDL_SetTextureScaleMode(gameTex, SDL_ScaleModeNearest);
        SDL_ShowCursor(SDL_ENABLE);
        return true;
    }

    void ToggleFullscreen()
    {
#if !defined(__SWITCH__) && !defined(GBAW_PHONE)
        const bool full = SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN_DESKTOP;
        SDL_SetWindowFullscreen(win, full ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
        set.values["fullscreen"] = full ? "0" : "1";
        set.Refresh();
        set.Save();
#endif
    }

    // -----------------------------------------------------------------------------------------
    // Sound: the game's samples, made at 60 frames a second, resampled to the device's rate,
    // with the rate nudged to keep about four frames queued, or two of the device's own buffers
    // if those are bigger (the Switch plays sound in larger pieces than a PC: with only four
    // frames queued it ran dry between them, and anything over ten frames was thrown away,
    // both heard as crackling).

    void OpenAudio()
    {
        SDL_AudioSpec want{};
        want.freq = 48000;
        want.format = AUDIO_S16SYS;
        want.channels = 2;
#if defined(__SWITCH__)
        // (The Switch: with 512-sample buffers its sound thread ran dry between them and played
        // about 41,000 samples a second instead of 48,000, so sound piled up and was thrown away:
        // crackly and sped up. The DS games use 1024.)
        want.samples = 2048;
#else
        want.samples = 512;
#endif
        audio = SDL_OpenAudioDevice(nullptr, 0, &want, &have, SDL_AUDIO_ALLOW_FREQUENCY_CHANGE);
        if (!audio) return;
#if defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE
        // (SDL set its own audio session as it opened the device, one the silent switch mutes.)
        IosAudioPlaysWhenSilent();
#endif
        fprintf(stderr, "[gba] sound: %d Hz, %d samples a buffer\n", have.freq, (int)have.samples);
        mAudioBufferInit(&audioOut, 16384, 2);
        audioTmp.resize(16384 * 2);
    }

    bool ffWas = false;
    FastForwardAudio ffAudio; // sound made while fast forwarding, played at its own speed
    // FAST FORWARD MUSIC (ff_music_gba.h): each song recorded beforehand on a hidden copy of the game, played at its
    // own speed while the game fast forwards; ffKey is the song playing now, from ffKeyAt (SDL ticks).
    GbaFfMusic::Renderer ffMusic;
    int MusicPercent() const { const std::string m = set.Get("music"); return m.empty() ? 100 : std::max(0, std::min(100, atoi(m.c_str()))); }
    GbaFfMusic::Player ffPlayer;
    // MUSIC (music_gba.h): the game it was set up for.
    GameMusicVolume musicVolume;
    std::string musicFor;
    struct mCore* musicCore = nullptr;
    uint32_t ffKey = 0, ffKeyAt = 0;
    // (Keeping time: the frames of the song heard so far, the recording held on after fast forward until the game changes
    // song, and the racing game's own sound kept in order while its recording is made.)
    uint32_t songFramesKey = 0;
    size_t songFrames = 0;
    bool steadyHold = false;
    std::vector<int16_t> steady, mix, heard;
    size_t steadyAt = 0;
    void Sound(bool queue, bool ff = false)
    {
        if (!core) return;
        struct mAudioBuffer* buf = core->getAudioBuffer(core);
        if (!audio)
        {
            mAudioBufferClear(buf);
            return;
        }
        const double ratio = mCoreCalculateFramerateRatio(core, Fps); // (59.73 / 60)
        const double frameBytes = have.freq / Fps * 4;
        const double queued = SDL_GetQueuedAudioSize(audio);
        const double deviceBytes = have.samples * 4.0;
        const double target = std::max(frameBytes * 4, deviceBytes * 2);
        if (ff != ffWas)
        {
            // (Letting go drops what waited to be heard; the short device queue plays on.)
            ffAudio.Clear();
            if (ff && set.hot.ffMute) SDL_ClearQueuedAudio(audio);
            ffWas = ff;
        }
        // (FAST FORWARD SOUND off: silent also through a direction's quarter second at normal speed,
        // tapSlow. Heard there, every move through a menu played a burst of the game's sound.)
        if ((ff || tapSlow) && set.hot.ffMute) queue = false;
        double nudge = ff ? 0 : (target - queued) / target * 0.005;
        nudge = std::max(-0.005, std::min(0.005, nudge));
        mAudioResamplerSetSource(&resampler, buf, core->audioSampleRate(core) / ratio, true);
        mAudioResamplerSetDestination(&resampler, &audioOut, have.freq * (1 + nudge));
        mAudioResamplerProcess(&resampler);
        size_t n = mAudioBufferRead(&audioOut, audioTmp.data(), audioTmp.size() / 2);
        // (Where the song is: the frames of it heard since it started, counted as they are sent.)
        if (ffKey != songFramesKey) { songFramesKey = ffKey; songFrames = 0; steadyHold = false; steady.clear(); steadyAt = 0; heard.clear(); }
        const bool ffSound = queue && !set.hot.ffMute && ffMusic.Supported() && ffKey;
        std::shared_ptr<const GbaFfMusic::Clip> clip = ffSound && (ff || steadyHold) ? ffMusic.Get(ffKey) : nullptr;
        bool stretched = false;
        const int musicGain = std::max(0, std::min(256, set.hot.volume * MusicPercent() * 256 / 10000));
        if (clip)
        {
            // The song's own recording, from where it is in the song as heard: during fast forward, and after it until
            // the game changes song (the game's own music kept quiet meanwhile, its sounds heard over the recording).
            if (ffPlayer.key != ffKey || ffPlayer.clip != clip)
            {
                // (From the last quarter second heard, matched against the recording: exactly where it takes over.)
                double match = 0;
                const size_t counted = songFrames;
                if (heard.size() / 2 >= (size_t)have.freq / 4)
                    songFrames = GbaFfMusic::Player::Align(*clip, heard.data() + heard.size() - (size_t)have.freq / 4 * 2, (size_t)have.freq / 4, songFrames, have.freq, match);
                ffPlayer.Begin(clip, ffKey, songFrames);
                if (match > 0.5) ffPlayer.fadeIn = 0; // (the same sound carries on: nothing to fade)
                fprintf(stderr, "[gba] ff music: song %07x's recording from %zu frames in (counted %zu, match %.2f, %s)\n", (unsigned)(ffKey - 1), songFrames, counted, match, ff ? "fast forward" : "1x");
            }
            steady.clear();
            steadyAt = 0;
            steadyHold = true;
            if (ff)
            {
                const int want = (int)std::max(0.0, (target * 1.5 - queued) / 4);
                n = (size_t)std::min(want, (int)(audioTmp.size() / 2));
                ffPlayer.Fill(audioTmp.data(), (int)n, musicGain);
            }
            else
            {
                // (At 1x: as many frames as the game made, the recording with the game's sounds added.)
                mix.resize(n * 2);
                ffPlayer.Fill(mix.data(), (int)n, musicGain);
                for (size_t k = 0; k < n * 2; k++) audioTmp[k] = (int16_t)std::max(-32768, std::min(32767, (int)audioTmp[k] + mix[k]));
            }
            songFrames += n;
        }
        else if (ff && ffSound && ffMusic.WillHave(ffKey) && steady.size() - steadyAt < (size_t)have.freq * 2 * 30)
        {
            // Not recorded yet: everything the racing game makes, played in order at its own speed until it is.
            steady.insert(steady.end(), audioTmp.data(), audioTmp.data() + n * 2);
            const int want = (int)std::max(0.0, (target * 1.5 - queued) / 4);
            n = std::min({ (size_t)want, (steady.size() - steadyAt) / 2, audioTmp.size() / 2 });
            std::copy(steady.begin() + steadyAt, steady.begin() + steadyAt + n * 2, audioTmp.begin());
            steadyAt += n * 2;
            if (steadyAt > (size_t)have.freq * 2 * 4) { steady.erase(steady.begin(), steady.begin() + steadyAt); steadyAt = 0; }
            songFrames += n;
        }
        else if (ff)
        {
            // No recording for this song: the sound at its own speed and pitch, a stretch at a time, never more
            // than about two seconds behind the picture (FastForwardAudio). The device's queue is
            // kept topped up from it, so that queue is the clock.
            steadyHold = false;
            stretched = true;
            heard.clear();
            if (queue) ffAudio.Push(audioTmp.data(), (int)n, have.freq);
            const int want = (int)std::max(0.0, (target * 1.5 - queued) / 4);
            n = queue ? (size_t)ffAudio.PullFrames(audioTmp.data(), std::min(want, (int)(audioTmp.size() / 2)), have.freq) : 0;
        }
        else
        {
            // At 1x with no recording playing: the game as it is. (A song recorded since fast forward let go is
            // left to the game: its own music is where it is.)
            steadyHold = false;
            steady.clear();
            steadyAt = 0;
            songFrames += n;
        }
        // (What was heard of the song, its last half second, for the recording to take over from.)
        if (!clip && !stretched && n && songFrames)
        {
            heard.insert(heard.end(), audioTmp.data(), audioTmp.data() + n * 2);
            if (heard.size() > (size_t)have.freq) heard.erase(heard.begin(), heard.end() - (size_t)have.freq);
        }
        const double room = std::max(frameBytes * 10, target * 3);
        if (queue && n && queued < room)
        {
            SDL_QueueAudio(audio, audioTmp.data(), (Uint32)(n * 4));
            // (Tests: GBAW_AUDIO_DUMP=file, everything sent to the device, raw 16-bit stereo.)
            static FILE* dump = getenv("GBAW_AUDIO_DUMP") ? fopen(getenv("GBAW_AUDIO_DUMP"), "wb") : nullptr;
            if (dump) fwrite(audioTmp.data(), 4, n, dump);
        }
    }

    // -----------------------------------------------------------------------------------------
    // The game

    bool Start(const Games::Game& g)
    {
        std::vector<uint8_t> rom, sold;
        std::string error;
#ifdef GBAW_EMBEDDED
        bool wantRa = ra && ra->begin; // (not for a Game Boy game yet: below)
#else
        const bool wantRa = false;
        (void)sold;
#endif
        // (A hack whose widescreen patch doesn't fit: tried anyway, unless the GBA's own shape
        // was chosen, which is how to play it as it is when it glitches.)
        const std::string shape = set.Get("widescreen");
        const bool ownShape = shape == "off" || shape == "3:2" || shape == "4:3";
        // (sold: the ROM before the widescreen patch, also what ZOOM knows the game by.)
        if (!Games::Prepare(g, rom, error, &sold, !ownShape))
        {
            Toast(error, 5000);
            return false;
        }
        noPatch = g.patch.empty();
        expandOnly = false;
        // (The ROM as it runs, as a short mark: kept beside the automatic state. The game copies some of
        // its code into memory as it starts, so a state carries the code of the ROM it was made with: one
        // made without the widescreen patch (ASPECT RATIO 4:3 or 3:2 then) or with an older patch kept the
        // game at 240 columns, centred, ever after, as each quit saved it again: #303.)
        {
            uint64_t h = 1469598103934665603ull;
            for (uint8_t b : rom) { h ^= b; h *= 1099511628211ull; }
            char buf[24];
            snprintf(buf, sizeof buf, "%016llx", (unsigned long long)h);
            romMark = buf;
        }
        gb = Games::LooksLikeGb(rom);
        gbCart = gb ? (g.sha1.empty() ? Games::Sha1(rom) : g.sha1) : std::string();
#ifdef GBAW_EMBEDDED
        if (gb) wantRa = false;
#endif
        core = mCoreCreate(gb ? mPLATFORM_GB : mPLATFORM_GBA);
        if (!core || !core->init(core))
        {
            Toast("CAN'T START THE EMULATOR");
            core = nullptr;
            return false;
        }
        mCoreInitConfig(core, nullptr);
        struct mCoreOptions opts{};
        opts.useBios = false;
        opts.skipBios = true;
        opts.volume = 0x100;
        opts.sampleRate = 48000;
        opts.audioBuffers = 4096;
        mCoreConfigLoadDefaults(&core->config, &opts);
        mCoreConfigSetDefaultValue(&core->config, "idleOptimization", "detect");
        if (gb)
        {
            // As on a Game Boy Color: Yellow in colour, Red and Blue with the GBC's own palettes for
            // them (gb.colors 1: the CGB boot ROM's), no Super Game Boy border.
            for (const char* m : { "gb.model", "sgb.model", "cgb.model", "cgb.hybridModel", "cgb.sgbModel" })
                mCoreConfigSetDefaultValue(&core->config, m, "CGB");
            mCoreConfigSetDefaultIntValue(&core->config, "gb.colors", 1);
            mCoreConfigSetDefaultIntValue(&core->config, "sgb.borders", 0);
        }
        wideExtra = WantedExtra();
        {
            int ow = 0, oh = 0;
            if (ren) SDL_GetRendererOutputSize(ren, &ow, &oh);
            fprintf(stderr, "[gba] wide columns each side at the start: %d (ASPECT RATIO %s, window %dx%d, patch %s)\n", wideExtra, set.Get("widescreen").c_str(), ow, oh, noPatch ? "none" : "on");
        }
        mCoreConfigSetIntValue(&core->config, gb ? "gb.wideExtra" : "gba.wideExtra", wideExtra);
        mCoreLoadConfig(core);
        core->setVideoBuffer(core, video.data(), MaxW);
        core->setAudioBufferSize(core, 4096);
        // (A Game Boy game in widescreen: its people logic widened (wide-patches/<game>-wide.ips, made from
        // pret's source), so people beyond the 160 are there; chosen by the cartridge, before it changes.)
        const std::string& cartSha1 = gbCart;
        gbWidePatched = false;
        const std::vector<uint8_t> romCart = gb ? rom : std::vector<uint8_t>(); // (for FAST FORWARD MUSIC's copy)
        if (gb && wideExtra > 0 && !getenv("GBAW_GB_NOPATCH"))
            if (const char* pn = GbWide::PatchFor(cartSha1))
                for (const WidePatch& p : kWidePatches)
                    if (!strcmp(p.name, pn) && Games::ApplyIps(rom, p.ips, p.ipsSize))
                    {
                        gbWidePatched = true;
                        fprintf(stderr, "[gb wide] %s-wide.ips applied\n", pn);
                    }
        // (The game takes its width as it starts and keeps it: a state made from a game started at 4:3
        // stays at 240 columns, centred, when resumed wide. The width it started with goes in the mark.)
        // (A Game Boy game draws the same whatever the width: the renderer adds the columns, and its
        // widescreen IPS patch must be decided before recording the mark.)
        sessionMark = romMark + ":" + (gb ? std::string(gbWidePatched ? "w" : "0") : std::to_string(wideExtra));
        struct VFile* vf = VFileMemChunk(rom.data(), rom.size());
        if (!vf || !core->loadROM(core, vf))
        {
            Toast("CAN'T LOAD THE ROM");
            core->deinit(core);
            core = nullptr;
            return false;
        }
        // The save: saves/<game>.sav, or one put beside the ROM, copied in the first time.
        // (ONE FOLDER PER GAME: saves/<game>/save.sav, a save from before moved there first; game_folders.h.)
        const std::string save = getenv("SSR_NO_GAME_FOLDERS") ? saves + "/" + g.key + ".sav" : GameFolders::Use(saves, g.key + ".sav", GameFolders::GbaFolderFor(saves, g.key, g.name, g.fileName));
        ExploredLoad(saves + "/" + g.key + ".explored");
        if (!Games::Exists(save) && Games::Exists(Games::SaveBeside(g)))
        {
            std::vector<uint8_t> s;
            if (Games::ReadFile(Games::SaveBeside(g), s, 1 << 20)) Games::WriteFile(save, s);
        }
        if (struct VFile* sv = VFileOpen(save.c_str(), O_CREAT | O_RDWR)) core->loadSave(core, sv);
        core->reset(core);
        if (gb) gbWide.Attach(core, cartSha1);
#ifdef GBAW_CHEATS
        if (!gb) {
        cheatBus.core = core;
        cheatsFile = GbaCheats::FolderFor(saves) + "/" + g.key + "-on.txt";
        // (Test scripts play test builds of the games, which no one else has: taken as known.)
        if (cheats.Start(cheatBus, Games::Header(rom, 0xAC, 4), rom.size() > 0xBC ? rom[0xBC] : 0, g.known || testMode))
        {
            cheats.Load(cheatsFile);
            fprintf(stderr, "[gba] cheats: %s, %d on\n", cheats.GameName(), cheats.OnCount());
        }
        userCheatsFile = GbaCheats::FolderFor(saves) + "/" + g.key + "-codes-on.txt";
        LoadUserCheats(GbaCheats::FolderFor(saves), g.rom, Games::Header(rom, 0xAC, 4));
        } // (!gb)
        CheatsToHost();
#endif
        SetVolume();
        dexRom = sold.empty() ? rom : sold;
        objGfxTable = 0;
        objPalTable = 0;
        objPalCount = 0;
        iconTable = 0;
        {
            // (A known hack by its SHA-1 first: its RAM is its own. The ROM as sold, before the widescreen patch.)
            const std::vector<uint8_t>& id = sold.empty() ? rom : sold;
            compConfig = !gb && id.size() > 0xBD ? GbaCompanion::ConfigFor((const char*)id.data() + 0xAC, id[0xBC], g.sha1.empty() ? Games::Sha1(id) : g.sha1, id.data(), id.size()) : nullptr;
        }
        gameCode = gb ? std::string("DMG") : rom.size() > 0xB0 ? std::string((const char*)rom.data() + 0xAC, 4) : std::string();
        guideShown.assign(GbaGuides::For(gameCode.c_str()).size(), false);
        comp = GbaCompanion::Snapshot();
        dex = GbaDex::Data();
        dexTried = false;
        CompanionTypes::fairy = false;
        CompanionTypes::romChart.clear();
        dexPicFor = -1;
        pkWide = !gb && !getenv("GBAW_TEST_NOPKWIDE") && pk_wide_configure(doCrc32(sold.data(), sold.size())) != 0; // (tests: without its hooks)
        if (!pkWide && !g.patch.empty())
        {
            // (A hack whose patch is a known build's but whose CRC isn't, Monomyth made from another Emerald: Zoom and
            // the rest by that build's row, its RAM and tables being the hack's own.)
            static const struct { const char* patch; uint32_t crc; } kSameAs[] = {
                { "monomyth10", 0x8441c61b }, { "monomyth", 0x6ea29055 }, { "monomyth12", 0xc17b3cf0 } };
            const uint32_t crc = doCrc32(sold.data(), sold.size());
            for (const auto& k : kSameAs)
                if (g.patch == k.patch && pk_wide_add_same_as(crc, k.crc)) pkWide = !gb && pk_wide_configure(crc) != 0;
        }
        expandOnly = noPatch && pkWide && !ownShape;
        {
            // (GAMEPLAY: what this ROM's own code lets through; INSTANT TEXT and REUSABLE TMS written now.)
            const std::vector<uint8_t>& id = sold.empty() ? rom : sold;
            gpText = GbaGameplay::InstantText(rom);
            gpTms = GbaGameplay::ReusableTms(rom);
            gpExp = GbaGameplay::ExpShare(rom);
            gpCap = GbaGameplay::LevelCapSites(rom, gpExp.getexp);
            gpCapOn = 0;
            gpHm = GbaGameplay::HmFree(rom);
            gpWild = GbaGameplay::WildSwitch(rom);
            gpTextOn = gpTmsOn = gpExpFullOn = gpHmOn = false;
            shiny.Reset();
            gpState = 0;
            for (int c = 0; c < 3; c++) { tintNow[c] = 256; tintSent[c] = 256; }
            followSpecies = -1;
            followShown = false;
            followTick = 0;
            pk_follower_set(nullptr, nullptr);
            gpField = !gb && !getenv("GBAW_TEST_NOPKWIDE") && pk_field_configure(doCrc32(id.data(), id.size())) != 0;
            flyStage = 0;
            if (!gb)
            {
                fly.Find(core);
                FlightFind(sold.empty() ? rom : sold);
                boxes.Find(core, sold.empty() ? rom : sold, fly.Table());
                items.Find(core, sold.empty() ? rom : sold, fly.Table());
            }
            if (gpField) pk_field_wild(gpWild, WildKeep() == 0);
            ApplyGameplay();
            ffKey = 0;
            ffPlayer = GbaFfMusic::Player();
            if (audio)
            {
                char sub[24];
                snprintf(sub, sizeof sub, "/ffmusic/%08x", (unsigned)(gb ? doCrc32(romCart.data(), romCart.size()) : doCrc32(rom.data(), rom.size())));
                Games::MakeDir(data + "/ffmusic");
                Games::MakeDir(data + sub);
                ffMusic.Start(gb ? romCart : rom, have.freq, data + sub);
            }
            fprintf(stderr, "[gba] gameplay: text %zu, tms %zu, exp %08x/%zu, hm %zu, wild %08x, field %d\n", gpText.size(), gpTms.size(), gpExp.sentPokes, gpExp.full.size(), gpHm.size(), gpWild, (int)gpField);
            fprintf(stderr, "[gba] gameplay: level cap sites %zu\n", gpCap.size());
        }
        camera.Reset();
        camera.level = 0;
        zoomShown = false;
        zoomAsk = 0;
        videoGen++;
        zoomGen++;
        cableGen++;
        ResetTexCaches();
        shortcutWas[0] = shortcutWas[1] = shortcutWas[2] = false;
        zframes = 0;
#ifdef GBAW_EMBEDDED
        navLastOpen = false;
#endif
        fprintf(stderr, "[gba] zoom: %s\n", pkWide ? "this game is known" : "off for this game");
        game = g;
        screen = PLAY;
        paused = false;
        fastToggle = set.Get("fast_lock") == "1";
        holdKeys = true;
        mAudioResamplerInit(&resampler, mINTERPOLATOR_SINC);
        if (audio)
        {
            SDL_ClearQueuedAudio(audio);
            SDL_PauseAudioDevice(audio, 0);
        }
        if (noPatch) fprintf(stderr, "[gba] no widescreen patch: %s%s\n", g.why.c_str(), expandOnly ? " (the map in widescreen)" : "");
        if (expandOnly) Toast("WIDESCREEN ON THE MAP: BATTLES AND MENUS IN THE GBA'S SHAPE", 4000);
        else if (g.patch.empty() && !gb) Toast("NO WIDESCREEN FOR THIS ROM: " + g.why, 4000); // (a Game Boy game never has one)
        else if (g.forced && !ownShape) Toast("ROM HACK: GLITCHY SIDES? TRY ASPECT RATIO 3:2", 6000);
#ifdef GBAW_EMBEDDED
        // The ROM RetroAchievements knows is the one sold (sold), not the widescreen patch.
        autoStatePath = AutoState::Path(states + "/" + g.key + ".ss", doCrc32(rom.data(), rom.size()), rom.size());
        autoStateBlocked = false;
        autoStatePlayed = false;
        autoStateTimer = {};
        if (!ResumeAutomatic()) { Stop(); return false; }
        if (wantRa)
        {
            const std::vector<uint8_t>& id = sold.empty() ? rom : sold; // (the ROM as sold: before the widescreen patch)
            raReady = ra->begin(ra->ud, id.data(), id.size(), core, ReadRa);
        }
#endif
        return true;
    }

    void Stop()
    {
        if (!core) return;
        FinishSaveInProgress(3000); // (a save the game was still writing: finished first)
#ifdef GBAW_EMBEDDED
        SaveAutomatic();
        if (raReady && ra->end) ra->end(ra->ud);
        raReady = false;
        if (typing) SDL_StopTextInput();
        typing = false;
#endif
        if (audio)
        {
            SDL_PauseAudioDevice(audio, 1);
            SDL_ClearQueuedAudio(audio);
        }
        mAudioResamplerDeinit(&resampler);
        ffMusic.Stop();
        fly.Forget();
        boxes.Forget();
        items.Forget();
        ExploredSave();
        pk_flight_configure(nullptr, 0);
        pk_flight_reset();
        flightRec = nullptr;
        flyStage = 0;
        ffPlayer = GbaFfMusic::Player();
        if (followFind.joinable()) followFind.join(); // (the look for HeartGold: a second or so at most)
        cable.Stop(); // (LINK CABLE: the second game's save written too)
        if (gbWide.g2 || gbWide.g1) fprintf(stderr, "[gb wide] frames with the map either side: %u, without: %u\n", gbWide.framesOn, gbWide.framesOff);
        gbWide.Detach();
        pk_wide_extras_reset();
        pk_wide_reset();
        core->deinit(core); // (writes the save)
        core = nullptr;
        ResetTexCaches();
        if (embedded)
        {
            quit = true; // (back to the launcher's list)
            return;
        }
        screen = LIST;
        Rescan();
    }

    // A test script (--script, or GBAW_TEST_SCRIPT when built into the launcher): test mode.
    bool LoadScript(const std::string& path)
    {
        testMode = true;
        realTime = getenv("GBAW_TEST_REALTIME") != nullptr;
        std::vector<uint8_t> s;
        if (!Games::ReadFile(path, s, 1 << 20))
        {
            fprintf(stderr, "can't read %s\n", path.c_str());
            return false;
        }
        std::string text(s.begin(), s.end());
        size_t pos = 0;
        while (pos < text.size())
        {
            size_t end = text.find('\n', pos);
            if (end == std::string::npos) end = text.size();
            char what[16] = {}, arg[512] = {};
            int f = 0, hold = 2;
            const int got = sscanf(text.substr(pos, end - pos).c_str(), "%15s %d %511s %d", what, &f, arg, &hold);
            if (got >= 2 && what[0] != '#') script.push_back({ f, what, arg, got >= 4 ? hold : 2 });
            pos = end + 1;
        }
        return true;
    }

    // Everything SDL made for this, let go (embedded: the launcher's list comes next, and maybe
    // another game).
    void Close()
    {
        if (core) Stop();
        for (auto& kv : artTex)
            if (kv.second) SDL_DestroyTexture(kv.second);
        artTex.clear();
        for (SDL_Texture** t : { &uiTex, &glassTex, &bigTex, &gameTex, &hdTex, &lcdTex, &zoomTex, &zoomHdTex, &cableTex })
            if (*t)
            {
                SDL_DestroyTexture(*t);
                *t = nullptr;
            }
#ifdef GBAW_EMBEDDED
        if (navTex)
        {
            SDL_DestroyTexture(navTex);
            navTex = nullptr;
        }
        navTexW = navTexH = 0;
        navLastOpen = false;
#endif
        uiTexW = uiTexH = glassTexW = glassTexH = bigW = bigH = zoomHdW = zoomHdH = 0;
        lcdW = lcdH = lcdCols = lcdRows = 0;
        settingsScroll = 0;
        shortcutWas[0] = shortcutWas[1] = shortcutWas[2] = false;
        ResetTexCaches();
        if (ren) SDL_DestroyRenderer(ren);
        if (win) SDL_DestroyWindow(win);
        ren = nullptr;
        win = nullptr;
        if (audio) SDL_CloseAudioDevice(audio);
        audio = 0;
        pads.CloseAll();
    }

    // A controller's A is the button labelled A (CONTROLLER BUTTONS), always on the Switch.
    bool ByLabel() const
    {
#if defined(__SWITCH__)
        return true;
#else
        return !set.hot.buttonsPositions;
#endif
    }

    void SetVolume()
    {
        if (!core) return;
        mCoreConfigSetIntValue(&core->config, "volume", set.Int("volume") * 0x100 / 100);
        core->reloadConfigOption(core, "volume", nullptr);
    }

    // Ten states a game, as the DS games have (SAVE and LOAD in the pause menu each open the
    // slots). The first is the one state there was before: <game>.ss; the others <game>.2.ss ...
    static constexpr int StateSlots = 10;
#ifdef GBAW_EMBEDDED
    std::string autoStatePath;
    bool autoStateBlocked = false, autoStatePlayed = false;
    std::string romMark;            // (the ROM as it runs: see Load)
    std::string sessionMark;        // (that and the columns the game started with; a resumed state's own)
    unsigned long long narrowCheckUntil = 0; // (after a state is loaded: watched for a picture stuck at 240 columns)
    int bothBlackFrames = 0;
    AutoState::Timer autoStateTimer;
#endif
    std::vector<uint32_t> slotThumb[StateSlots]; // (the slots' pictures while SAVE or LOAD is open)
    int slotThumbW[StateSlots] = {}, slotThumbH[StateSlots] = {};
    std::string StatePath(int slot = 0) const { return states + "/" + game.key + (slot > 0 ? "." + std::to_string(slot + 1) : std::string()) + ".ss"; }
    // When the slot was saved ("12 NOV 21:05"); empty: nothing in it.
    std::string StateDate(int slot) const
    {
        struct stat st;
        if (stat(StatePath(slot).c_str(), &st) != 0) return "";
        char buf[32] = "";
        const time_t t = st.st_mtime;
#ifdef GBAW_EMBEDDED
        std::tm calendar {};
        if (StateCalendar::Local(t, calendar)) strftime(buf, sizeof(buf), "%d %b %H:%M", &calendar);
#else
        if (const tm* lt = localtime(&t)) strftime(buf, sizeof(buf), "%d %b %H:%M", lt);
#endif
        std::string out = buf;
        for (char& c : out) c = (char)toupper((unsigned char)c);
        return out;
    }
    // RETRY LAST BATTLE: the game as it was when the last battle began, in its own file.
    std::string BattleRetryPath() const { return states + "/" + game.key + ".battle.ss"; }
    void SaveBattleRetry()
    {
        const bool ok = GbaStateFile::Save(BattleRetryPath(), [&](const std::string& pending) {
            struct VFile* vf = VFileOpen(pending.c_str(), O_CREAT | O_TRUNC | O_RDWR);
            if (!vf) return false;
            const bool wrote = mCoreSaveStateNamed(core, vf, SAVESTATE_RTC);
            const bool closed = vf->close(vf);
            return wrote && closed;
        });
        fprintf(stderr, "[battle retry gba] %s\n", ok ? "kept the battle's start" : "could not keep the battle's start");
    }
    void SaveState(int slot = 0)
    {
        const bool ok = GbaStateFile::Save(StatePath(slot), [&](const std::string& pending) {
            struct VFile* vf = VFileOpen(pending.c_str(), O_CREAT | O_TRUNC | O_RDWR);
            if (!vf) return false;
            const bool wrote = mCoreSaveStateNamed(core, vf, SAVESTATE_RTC);
            const bool closed = vf->close(vf);
            return wrote && closed;
        });
        if (!ok) fprintf(stderr, "[state] could not replace %s; previous slot and pending file kept\n", StatePath(slot).c_str());
#ifdef GBAW_EMBEDDED
        // (Its picture for the slot's card: the game as it was on the screen when the menu opened.)
        if (ok && !glassShot.empty() && glassShotW > 0) GbaGlass::SaveSlotPicture(StatePath(slot), glassShot.data(), glassShotW, glassShotH);
#endif
        Toast(ok ? "STATE SAVED" : "STATE SAVE FAILED - PREVIOUS SLOT KEPT");
    }
    void LoadState(int slot = 0) { LoadStateFile(StatePath(slot)); }
    void LoadStateFile(const std::string& path)
    {
        struct VFile* vf = VFileOpen(path.c_str(), O_RDONLY);
        if (!vf)
        {
            Toast("NO SAVED STATE FOR THIS GAME YET");
            return;
        }
        const bool ok = mCoreLoadStateNamed(core, vf, SAVESTATE_RTC);
        vf->close(vf);
        if (ok) { videoGen++; zoomGen++; }
        if (ok && ZoomOn()) { camera.Reset(); pk_wide_jump(core, frame240.data()); zoomShown = false; }
        if (ok) { narrowCheckUntil = gameFrames + 600; bothBlackFrames = 0; }
        // (SHINY ODDS rolls again for a wild Pokemon the state already holds: a hunt by loading a state
        // before an encounter got one roll only, as the same Pokemon came back each time.)
        if (ok) shiny.Reset();
#ifdef GBAW_CHEATS
        if (ok) cheats.Reset();
#endif
        Toast(ok ? "STATE LOADED" : "COULDN'T LOAD THE STATE");
#ifdef GBAW_EMBEDDED
        if (ok && raReady && ra->reset) ra->reset(ra->ud);
#endif
    }

#ifdef GBAW_EMBEDDED
    // A save in progress finishes before the game stops (after PokeDaisy's pk_ndsm_finish_save, GPL-3.0): a GBA
    // Pokemon save writes its sectors over a few hundred frames, and stopping in the middle (QUIT, or a phone
    // closing the app in the background) keeps the save before it instead. While mGBA still counts the save as
    // being written (savedata.dirty, cleared a few frames after the last write), frames go on with no buttons held,
    // for at most maxMs; deinit then writes the save out.
    void FinishSaveInProgress(unsigned maxMs)
    {
        if (!core || core->platform(core) != mPLATFORM_GBA) return;
        struct GBA* gba = (struct GBA*)core->board;
        if (!gba->memory.savedata.dirty) return;
        const Uint32 start = SDL_GetTicks();
        core->setKeys(core, 0);
        int ran = 0;
        while (gba->memory.savedata.dirty && SDL_GetTicks() - start < maxMs)
        {
            core->runFrame(core);
            ran++;
        }
        fprintf(stderr, "[save] let the save in progress finish: %d frames%s\n", ran, gba->memory.savedata.dirty ? " (time up)" : "");
    }

    // (The in-game save as it is now, as a short mark: kept beside the automatic state, so a resume
    // never goes back over a save that changed since, on another device or from a backup.)
    std::string SaveMark() const
    {
        if (core && core->platform(core) == mPLATFORM_GB)
        {
            // (A Game Boy game: its cartridge RAM, through mGBA's own copy (the core's structs may be
            // laid out otherwise here), without the clock after it.)
            void* sram = nullptr;
            size_t n = core->savedataClone(core, &sram);
            static const size_t kRam[] = { 0, 2048, 8192, 32768, 131072, 65536 };
            const uint8_t ramCode = (uint8_t)core->rawRead8(core, 0x0149, 0);
            if (ramCode < 6 && kRam[ramCode] && kRam[ramCode] < n) n = kRam[ramCode];
            if (!sram || !n) { free(sram); return ""; }
            uint64_t h = 1469598103934665603ull;
            for (size_t i = 0; i < n; i++) { h ^= ((const uint8_t*)sram)[i]; h *= 1099511628211ull; }
            free(sram);
            char buf[24];
            snprintf(buf, sizeof buf, "%016llx", (unsigned long long)h);
            return buf;
        }
        if (!core || core->platform(core) != mPLATFORM_GBA) return "";
        const struct GBA* gba = (const struct GBA*)core->board;
        if (!gba->memory.savedata.data) return "";
        const size_t n = GBASavedataSize(&gba->memory.savedata);
        uint64_t h = 1469598103934665603ull;
        for (size_t i = 0; i < n; i++) { h ^= gba->memory.savedata.data[i]; h *= 1099511628211ull; }
        char buf[24];
        snprintf(buf, sizeof buf, "%016llx", (unsigned long long)h);
        return buf;
    }
    void SaveAutomatic()
    {
        if (!core || !autoStatePlayed || autoStateBlocked || autoStatePath.empty() || set.Get("auto_state") != "1") return;
        const bool saved = GbaStateFile::Save(autoStatePath, [&](const std::string& pending) {
            VFile* vf = VFileOpen(pending.c_str(), O_CREAT | O_TRUNC | O_RDWR);
            if (!vf) return false;
            const bool wrote = mCoreSaveStateNamed(core, vf, SAVESTATE_RTC);
            const bool closed = vf->close(vf);
            return wrote && closed;
        });
        autoStateTimer.Saved(SDL_GetTicks());
        fprintf(stderr, "[auto-state gba] %s frame=%llu\n", saved ? "saved" : "failed; previous state kept", gameFrames);
        if (saved)
        {
            const std::string mark = SaveMark();
            fprintf(stderr, "[auto-state gba] save mark %s\n", mark.c_str());
            if (FILE* f = fopen((autoStatePath + ".save").c_str(), "wb")) { fputs(mark.c_str(), f); fclose(f); }
            if (FILE* f = fopen((autoStatePath + ".rom").c_str(), "wb")) { fputs(sessionMark.c_str(), f); fclose(f); }
        }
        if (!saved) { autoStateBlocked = true; Toast("AUTO STATE FAILED - PREVIOUS STATE KEPT"); }
    }
    bool ResumeAutomatic()
    {
        if (set.Get("auto_resume") != "1" || !AutoState::Present(autoStatePath)) return true;
        {
            char kept[40] = "";
            if (FILE* f = fopen((autoStatePath + ".save").c_str(), "rb")) { const size_t r = fread(kept, 1, sizeof kept - 1, f); kept[r] = 0; fclose(f); }
            const std::string now = SaveMark();
            if (kept[0] && !now.empty() && now != kept)
            {
                fprintf(stderr, "[auto-state gba] the save changed since the automatic state (%s, now %s): started from the save\n", kept, now.c_str());
                Toast("SAVE CHANGED SINCE YOU LEFT - STARTED FROM THE SAVE");
                return true;
            }
        }
        {
            // (A state made with the ROM running another way (the widescreen patch on or off, or another
            // version of it): not resumed, as it would keep the game as it was then. From the save.)
            char made[64] = "";
            if (FILE* f = fopen((autoStatePath + ".rom").c_str(), "rb")) { const size_t r = fread(made, 1, sizeof made - 1, f); made[r] = 0; fclose(f); }
            if (made[0] && !sessionMark.empty() && sessionMark != made)
            {
                fprintf(stderr, "[auto-state gba] made with the game running another way (%s, now %s: its width or an update): started from the save\n", made, sessionMark.c_str());
                Toast("WIDESCREEN CHANGED SINCE YOU LEFT - STARTED FROM THE SAVE", 5000);
                return true;
            }
        }
        // Keep a recovery state before a loader can mutate the current console.
        VFile* before = VFileMemChunk(nullptr, 0);
        if (!before || !mCoreSaveStateNamed(core, before, SAVESTATE_RTC))
        {
            if (before) before->close(before);
            autoStateBlocked = true;
            Toast("AUTO RESUME SKIPPED - COULD NOT KEEP RECOVERY STATE");
            return true;
        }
        VFile* state = VFileOpen(autoStatePath.c_str(), O_RDONLY);
        // RTC only: leave the normal SRAM/flash save as it is, as manual LoadState does.
        const bool loaded = state && mCoreLoadStateNamed(core, state, SAVESTATE_RTC);
        if (state) state->close(state);
        if (!loaded)
        {
            autoStateBlocked = true;
            const bool recovered = before->seek(before, 0, SEEK_SET) == 0 && mCoreLoadStateNamed(core, before, SAVESTATE_RTC);
            before->close(before);
            fprintf(stderr, "[auto-state gba] invalid automatic state; recovery %s\n", recovered ? "succeeded" : "failed");
            Toast("INVALID AUTO STATE - STARTING NORMALLY; AUTO SAVE PAUSED");
            return recovered;
        }
        before->close(before);
        autoStatePlayed = true;
        narrowCheckUntil = gameFrames + 600; bothBlackFrames = 0;
        {
            // (The game is as the state had it: its mark goes on with it.)
            char made[64] = "";
            if (FILE* f = fopen((autoStatePath + ".rom").c_str(), "rb")) { const size_t r = fread(made, 1, sizeof made - 1, f); made[r] = 0; fclose(f); }
            if (made[0]) sessionMark = made;
        }
        shiny.Reset();
        camera.Reset();
        videoGen++;
        zoomGen++;
        if (ZoomOn()) { pk_wide_jump(core, frame240.data()); zoomShown = false; }
#ifdef GBAW_CHEATS
        cheats.Reset();
#endif
        fprintf(stderr, "[auto-state gba] resumed; normal save kept\n");
        Toast("AUTO STATE RESUMED - IN-GAME SAVE KEPT");
        return true;
    }
#endif

    // How many columns the picture gets on each side: the window's shape, or WIDESCREEN.
    int WantedExtra() const
    {
        if (gb) return GbWantedExtra();
        if (noPatch) return 0; // (no patch: the game draws its own 240; EXPAND, if any, fills the sides)
        const std::string& w = set.hot.widescreen;
        double aspect;
        if (w == "off" || w == "3:2" || w == "4:3") return 0;
        if (w == "auto")
        {
            int ow = 16, oh = 9;
            if (ren) SDL_GetRendererOutputSize(ren, &ow, &oh);
            aspect = oh > 0 ? (double)ow / oh : 16.0 / 9;
        }
        else
        {
            const size_t c = w.find(':');
            aspect = c == std::string::npos ? 16.0 / 9 : atof(w.c_str()) / atof(w.c_str() + c + 1);
        }
        const int e = (int)lround((GbaH * aspect - GbaW) / 2);
        return std::max(0, std::min(MaxExtra, e));
    }
    // A Game Boy game's: the same, from its 160 x 144, at most 48 each side, for the games the wide
    // layer knows (gb_wide.h: their map either side); any other keeps its 160 (a hack, another language).
    int GbWantedExtra() const
    {
        if (!GbWide::PatchFor(gbCart)) return 0;
        const std::string& w = set.hot.widescreen;
        if (w == "off" || w == "3:2" || w == "4:3") return 0;
        double aspect = 16.0 / 9;
        if (w == "auto")
        {
            int ow = 16, oh = 9;
            if (ren) SDL_GetRendererOutputSize(ren, &ow, &oh);
            if (oh > 0) aspect = (double)ow / oh;
        }
        else if (w.find(':') != std::string::npos)
            aspect = atof(w.c_str()) / atof(w.c_str() + w.find(':') + 1);
        const int e = (int)lround((GbH * aspect - GbW) / 2);
        return std::max(0, std::min(GbMaxExtra, e));
    }

    // Keys held for the game.
    // KEYS AND BUTTONS, the game list's (Controls, as the DS games read them): the GBA's buttons
    // follow a key or controller button changed there (FD-04: they kept the defaults). With none
    // changed the bindings are the usual buttons, as before.
    Controls::Bindings ctl;
    bool PadIn(int in) const
    {
        if (in < 0) return false;
        if (in == Controls::IN_LT) return pads.Axis(SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 16000;
        if (in == Controls::IN_RT) return pads.Axis(SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 16000;
        return in < Controls::IN_LT && pads.Button((SDL_GameControllerButton)in);
    }
    bool PadAct(int a) const { return PadIn(ctl.Pad(a, ByLabel())); }
    bool KeyAct(int a) const { return ctl.KeyCustom(a) && ctl.Key(a) > 0 && ctl.Key(a) < SDL_NUM_SCANCODES && key[ctl.Key(a)]; }
    // A default key (X for A, the arrows, W/S for R, Q/A for L...) held, unless KEYS AND BUTTONS gave that key to an
    // action of its own (#292): with W A S D made the directions, W also pressed R and A also pressed L, so in the
    // Pokemon and Bag menus up, down and B were taken with L or R held and did nothing.
    bool KeyOwnedByCustom(int sc) const
    {
        for (int a = 0; a < Controls::COUNT; a++)
            if (ctl.KeyCustom(a) && ctl.Key(a) == sc) return true;
        return false;
    }
    bool DefaultKey(int sc) const { return key[sc] && !KeyOwnedByCustom(sc); }
    uint32_t GameKeys() const
    {
        uint32_t k = 0;
        auto on = [&](GbaKey g) { k |= 1u << g; };
        {
            const std::pair<int, GbaKey> custom[] = { { Controls::A, K_A }, { Controls::B, K_B }, { Controls::L, K_L }, { Controls::R, K_R },
                { Controls::START, K_START }, { Controls::SELECT, K_SELECT }, { Controls::UP, K_UP }, { Controls::DOWN, K_DOWN },
                { Controls::LEFT, K_LEFT }, { Controls::RIGHT, K_RIGHT } };
            for (const auto& c : custom) if (KeyAct(c.first)) on(c.second);
        }
        if (DefaultKey(SDL_SCANCODE_X)) on(K_A);
        if (DefaultKey(SDL_SCANCODE_Z)) on(K_B);
        if (DefaultKey(SDL_SCANCODE_BACKSPACE) || DefaultKey(SDL_SCANCODE_RSHIFT)) on(K_SELECT);
        if (DefaultKey(SDL_SCANCODE_RETURN) || DefaultKey(SDL_SCANCODE_KP_ENTER)) on(K_START);
        if (DefaultKey(SDL_SCANCODE_RIGHT)) on(K_RIGHT);
        if (DefaultKey(SDL_SCANCODE_LEFT)) on(K_LEFT);
        if (DefaultKey(SDL_SCANCODE_UP)) on(K_UP);
        if (DefaultKey(SDL_SCANCODE_DOWN)) on(K_DOWN);
        if (DefaultKey(SDL_SCANCODE_W) || DefaultKey(SDL_SCANCODE_S)) on(K_R);
        if (DefaultKey(SDL_SCANCODE_Q) || DefaultKey(SDL_SCANCODE_A)) on(K_L);
        const bool byLabel = ByLabel();
        (void)byLabel;
        if (PadAct(Controls::A)) on(K_A);
        if (PadAct(Controls::B)) on(K_B);
        {
            // START BUTTON: PAUSE MENU (start) or GBA START. The other is START and SELECT together.
            const bool st = PadAct(Controls::START), sel = PadAct(Controls::SELECT);
            const Uint32 now = SDL_GetTicks();
            const bool stAlone = (st && !sel && !comboOn && now - plusAt >= 150) || (int32_t)(plusPulse - now) > 0;
            const bool selAlone = (sel && !st && !comboOn && now - minusAt >= 150) || (int32_t)(minusPulse - now) > 0;
            // A + B + START + SELECT, the games' own soft reset, goes to the game whole: START and SELECT
            // together were taken for the pause menu and never reached it (Discord: no soft reset from a
            // controller, for shiny hunting).
            if (st && sel && PadAct(Controls::A) && PadAct(Controls::B))
            {
                on(K_START);
                on(K_SELECT);
            }
            else if (set.hot.gbaStartIsStart)
            {
                if (stAlone) on(K_START);
                if (selAlone) on(K_SELECT);
            }
            else
            {
                if (st && sel) on(K_START);
                else if (selAlone) on(K_SELECT);
            }
        }
        if (PadAct(Controls::L)) on(K_L);
        if (PadAct(Controls::R)) on(K_R);
        if (ctl.PadCustom())
        {
            // (Directions given other buttons; the D-pad and the stick still move as well.)
            if (PadAct(Controls::UP)) on(K_UP);
            if (PadAct(Controls::DOWN)) on(K_DOWN);
            if (PadAct(Controls::LEFT)) on(K_LEFT);
            if (PadAct(Controls::RIGHT)) on(K_RIGHT);
        }
        k |= (touchHeld | touchTap) & 0x3FF;
        const int d = pads.Dirs();
        if (d & 1) on(K_UP);
        if (d & 2) on(K_DOWN);
        if (d & 4) on(K_LEFT);
        if (d & 8) on(K_RIGHT);
        return k;
    }
    bool FastDown() const
    {
        return DefaultKey(SDL_SCANCODE_LSHIFT) || KeyAct(Controls::FAST) || PadAct(Controls::FAST);
    }
    bool FastForward() const
    {
        return fastButton.Requested(set.hot.fastToggleBtn, FastDown(), fastToggle);
    }

    // Runs one GBA frame, with sound if `sound`.
    // ZOOM and the look-around, after a frame: the camera's window for it, drawn by WIDE where it goes past the
    // picture the widescreen patch draws (whose own pixels are laid over the middle); a frame not shown only notes
    // the game's memory for the next.
    double zoomCost = 0, zoomCostMax = 0, zoomDrawCost = 0;   // ms in pk_wide_view and DrawZoom (test log)
    bool ZoomIdleAt1x(bool flying) const
    {
        return camera.level == 0 && std::fabs(camera.stickX) < 0.2f && std::fabs(camera.stickY) < 0.2f &&
               camera.Plain() && !SceneWanted() && !flying && !expandOnly && zoomAsk == 0;
    }
    void ZoomSkipFinalHidden()
    {
        const bool flying = FlightView();
        if (!ZoomOn() && !flying)
        {
            if (pkWide && !SceneWanted()) pk_wide_lines(0);
            return;
        }
        sceneFresh = false;
        if (ZoomIdleAt1x(flying))
        {
            pk_wide_lines(0);
            return;
        }
        pk_wide_lines(1);
        pk_wide_skip(core, frame240.data());
    }
    void ZoomFrame(bool shown)
    {
        zoomShown = false;
        // (FREE FLIGHT: drawn through WIDE's view at any zoom, 1x too, as PokeDaisy's EXPAND does: its smooth camera moves
        // the map evenly, where the game steps it a tile at a time.)
        const bool flying = FlightView();
        if (!ZoomOn() && !flying)
        {
            if (pkWide && !SceneWanted()) pk_wide_lines(0);
            return;
        }
        if (!shown)
        {
            // (Hidden fast-forward frame: keep WIDE's RAM history without copying pixels or stepping the camera,
            // and skip snapshots altogether while WIDE is idle at 1x.)
            sceneFresh = false;
            if (ZoomIdleAt1x(flying))
            {
                pk_wide_lines(0);
                return;
            }
            pk_wide_lines(1);
            pk_wide_skip(core, frame240.data());
            return;
        }
        const int e = std::max(0, wideExtra);
        int ow = 0, oh = 0;
        if (ren) SDL_GetRendererOutputSize(ren, &ow, &oh);
        camera.viewW = ow;
        camera.viewH = oh;
        camera.zoomOnText = set.hot.zoomText;
        const int dirs = pads.Dirs();
        camera.walking = !paused && ((GameKeys() & 0xF0) != 0 || dirs);
        float sx = pads.Axis(SDL_CONTROLLER_AXIS_RIGHTX) / 32767.0f, sy = pads.Axis(SDL_CONTROLLER_AXIS_RIGHTY) / 32767.0f;
        if (key[SDL_SCANCODE_J]) sx = -1;
        if (key[SDL_SCANCODE_L]) sx = 1;
        if (key[SDL_SCANCODE_I]) sy = -1;
        if (key[SDL_SCANCODE_K]) sy = 1;
        camera.stickX = paused ? 0 : sx;
        camera.stickY = paused ? 0 : sy;
        // (Now in nanoseconds, without overflowing: the counter times a billion went past 64 bits 9 seconds after
        // a Linux machine started (its counter is already in nanoseconds), so the camera's clock jumped back every
        // 18 seconds or so and a zoomed-out view pulled in to 1x and out again on its own: #356, a Steam Deck.)
        const uint64_t counter = SDL_GetPerformanceCounter(), perSecond = SDL_GetPerformanceFrequency();
        const int64_t nowNanos = (int64_t)(counter / perSecond * 1000000000ULL + counter % perSecond * 1000000000ULL / perSecond);
        const PkWideCamera::Window w = camera.Frame(pk_wide_scene(), nowNanos);
        // (The plain 1x view on the player: the widescreen picture as it is, WIDE only noting the memory.)
        const bool inside = w.valid && w.x >= -e && w.y >= 0 && w.x + w.w <= GbaW + e && w.y + w.h <= GbaH;
        // (Tests: GBAW_ZOOM_LOG=file, the camera every 30 frames.)
        static FILE* zlog = getenv("GBAW_ZOOM_LOG") ? fopen(getenv("GBAW_ZOOM_LOG"), "w") : nullptr;
        if (zlog && ++zframes % 30 == 0)
        {
            fprintf(zlog, "frame %d scene %d score %d level %d view %dx%d win %d,%d %dx%d scale %.3f plain %d inside %d extra %d shown %d"
                    " dispcnt %04x bgcnt %04x %04x %04x %04x take %d ms %.2f max %.2f draw %.2f\n",
                    zframes, pk_wide_scene(), pk_wide_last_score(), camera.level, ow, oh, w.x, w.y, w.w, w.h, w.scale, (int)camera.Plain(), (int)inside, e, (int)shown,
                    core->busRead16(core, 0x04000000), core->busRead16(core, 0x04000008), core->busRead16(core, 0x0400000A),
                    core->busRead16(core, 0x0400000C), core->busRead16(core, 0x0400000E), pk_wide_take_fail, zoomCost, zoomCostMax, zoomDrawCost);
            zoomCostMax = 0;
            fflush(zlog);
        }
        // (WIDE's scene, which the camera goes by, comes only from a real view: at 1x with the stick still the skip will
        // do, as nothing past the picture is wanted; otherwise a view every frame shown, of one pixel when the window
        // is inside the picture.)
        const bool idle = camera.level == 0 && std::fabs(camera.stickX) < 0.2f && std::fabs(camera.stickY) < 0.2f;
        // (DAY AND NIGHT goes by the scene too: a one-pixel view then.)
        // (EXPAND, expandOnly: no patch draws the sides, so the plain 1x view is WIDE's too.)
        if (!shown || !w.valid || (idle && camera.Plain() && !SceneWanted() && !flying && !expandOnly && zoomAsk == 0))
        {
            pk_wide_lines(0);
            sceneFresh = false;
            pk_wide_skip(core, frame240.data());
            return;
        }
        pk_wide_lines(1);
        for (int y = 0; y < GbaH; y++)
            memcpy(frame240.data() + (size_t)y * GbaW, video.data() + (size_t)y * MaxW + e, GbaW * 4);
        if (zoomAsk > 0 && --zoomAsk == 0) ZoomCycle();   // (the scene from the frame before this one: fresh)
        sceneFresh = true;
        if (((camera.Plain() && !expandOnly) || inside) && !flying)
        {
            uint32_t px = 0;
            struct PkWideView one = { 0, 0, 1, 1 };
            pk_wide_view(core, frame240.data(), &px, one, nullptr);
            return;
        }
        struct PkWideView v = { w.x, w.y, w.w, w.h };
        const uint64_t zt0 = SDL_GetPerformanceCounter();
        pk_wide_view(core, frame240.data(), zoomBuf.data(), v, nullptr);
        zoomCost = (double)(SDL_GetPerformanceCounter() - zt0) * 1000.0 / (double)SDL_GetPerformanceFrequency();
        zoomCostMax = std::max(zoomCostMax, zoomCost);
        if (flying)
        {
            pk_flight_draw_wide(zoomBuf.data(), v.w, v.h, v.x, v.y);   // (its clouds over the whole picture)
            zoomWin = w;
            zoomShown = true;
            zoomGen++;
            return;
        }
        // The widescreen patch's own picture where the window covers it: the game's real pixels, its sides included,
        // all but the outermost 8 columns each side (a hack's patch can leave a strip of repeated tiles there,
        // Monomyth's left edge; WIDE's rebuild of the map is right there).
        const int trim = e > 0 ? std::min(8, e) : 0;
        const int x0 = std::max(w.x, -e + trim), x1 = std::min(w.x + w.w, GbaW + e - trim), y0 = std::max(w.y, 0), y1 = std::min(w.y + w.h, GbaH);
        if (x1 > x0)
            for (int y = y0; y < y1; y++)
                memcpy(zoomBuf.data() + (size_t)(y - w.y) * w.w + (x0 - w.x), video.data() + (size_t)y * MaxW + x0 + e, (size_t)(x1 - x0) * 4);
        zoomWin = w;
        zoomShown = true;
        zoomGen++;
    }

    bool FlightView() const { return flightRec && pkWide && pk_flight_state() != PK_FLIGHT_IDLE; }
    // ZOOM AND LOOK AROUND on, for a game WIDE knows.
    bool ZoomOn() const { return pkWide && (set.hot.zoom || expandOnly); }

    // ZOOM: the next step out (back to 1x after the last), said in a toast.
    void ZoomCycle()
    {
        if (!ZoomOn())
        {
            Toast(!pkWide ? "ZOOM ISN'T AVAILABLE FOR THIS GAME YET" : "ZOOM AND LOOK AROUND IS OFF (DISPLAY)");
            return;
        }
        // (Only on the map: in a battle, a menu or a text box the camera is held close, and a step chosen there showed
        // the battle drawn smaller between repeated strips on a phone (Discord, Beforedeth: "zoom in feature with
        // Monomyth bugs battles and loading scenes").)
        if (camera.level == 0 && !sceneFresh)
        {
            pk_wide_lines(1);
            zoomAsk = 2;
            return;
        }
        if (pk_wide_scene() != PkWideCamera::SCENE_FIELD)
        {
            Toast("ZOOM WORKS ON THE OVERWORLD", 1200);
            return;
        }
        const int l = camera.Cycle();
        char t[48];
        snprintf(t, sizeof t, "ZOOM %.1fX", camera.Factor(l));
        Toast(l == 0 ? "ZOOM 1X" : t, 1200);
    }

    void RunFrame(bool sound, bool ff = false, bool shown = true, bool skipWide = false)
    {
        gbWide.frame++;
        const int e = WantedExtra();
        if (e != wideExtra)
        {
            // (In game.log: how wide the picture is asked to be, and why, for reports like #303.)
            fprintf(stderr, "[gba] wide columns each side: %d (was %d; ASPECT RATIO %s, patch %s)\n", e, wideExtra, set.hot.widescreen.c_str(), noPatch ? "none" : "on");
            wideExtra = e;
            mCoreConfigSetIntValue(&core->config, gb ? "gb.wideExtra" : "gba.wideExtra", wideExtra);
            core->reloadConfigOption(core, gb ? "gb.wideExtra" : "gba.wideExtra", nullptr);
        }
        uint32_t keys = paused ? 0 : GameKeys();
#ifdef GBAW_EMBEDDED
        touchLayout.zoomOn = ZoomOn(); // (the touch controls' ZOOM button: Touch::Layout::zoomOn)
        if (!paused) keys = NavTick(keys); // (FULLDEX NAV open: the keys are the watch's)
#endif
        if (holdKeys)
        {
            if (keys == 0) holdKeys = false;
            keys = 0;
        }
        core->setKeys(core, keys);
        if (gpField && !paused) gpState = pk_field_state(core, set.hot.runIndoors, WildKeep());
        if (!paused) ShinyFrame();
        if (!paused) ExpShareFrame();
        if (!paused) ShinyAlertFrame();
        if (!paused) ItemPopupFrame();
        if (!paused) LevelCapFrame();
        if (testMode)
            if (const char* tl = getenv("GBAW_TEST_LINK"))
            {
                // (Tests: "frame,switch frame,part of a file name": that game joined by the cable at the frame, the
                // buttons to it at the second.)
                static long long at = -1, sw = -1;
                static char want[128] = {};
                if (at == -1) { at = -2; sscanf(tl, "%lld,%lld,%127[^\n]", &at, &sw, want); }
                if ((long long)gameFrames == at)
                {
                    if (games.empty()) games = Games::Scan(roms, saves, listCache);
                    for (const Games::Game& o : games)
                        if (o.key != game.key && o.fileName.find(want) != std::string::npos) { LinkTo(o); break; }
                }
                if ((long long)gameFrames == sw) cable.controlP2 = !cable.controlP2;
            }
        if (cable.on)
        {
            cable.RunFrame(keys); // (LINK CABLE: the second game beside it, the keys to the one being played)
            videoGen++;
            cableGen++;
        }
        else
        {
            // (Hidden fast-forward frames are immediately overwritten before Draw: skip PPU scanlines
            // while keeping registers, VRAM and OAM up to date for the shown frame (#352).)
            if (core->board)
            {
                if (core->platform(core) == mPLATFORM_GBA)
                    ((struct GBA*)core->board)->video.frameskipCounter = shown ? 0 : 1;
                else if (core->platform(core) == mPLATFORM_GB)
                    ((struct GB*)core->board)->video.frameskipCounter = shown ? 0 : 1;
            }
            core->runFrame(core);
            if (shown) videoGen++;
        }
        // (MUSIC: after each of the game's frames, fast forward's too.)
        if (musicFor != game.key || musicCore != core) { musicVolume.Start(core); musicFor = game.key; musicCore = core; }
        static const bool ffmDebug = getenv("GBAW_FFM_DEBUG") != nullptr;
        static unsigned ffmTick = 0;
        if (ffmDebug && !gb && ++ffmTick % 60 == 0)
            if (const uint32_t p = GbaFfMusic::BgmPlayer(core))
                fprintf(stderr, "[gba] ff music: game's player %08x song %07x tempo D %u U %u I %u\n", p, (unsigned)(GbaFfMusic::CurrentKey(core) ? GbaFfMusic::CurrentKey(core) - 1 : 0), core->busRead16(core, p + 0x1C), core->busRead16(core, p + 0x1E), core->busRead16(core, p + 0x20));
        if (ffmDebug && !gb && ffmTick % 120 == 0)
        {
            // (Tests: every music player in the engine's list: its song, status, tracks and the first track's volume.)
            const uint32_t info = core->busRead32(core, 0x03007FF0);
            uint32_t q = GbaFfMusic::InRam(info) ? core->busRead32(core, info + 0x24) : 0;
            for (int i = 0; q && GbaFfMusic::InRam(q) && i < 8; i++, q = core->busRead32(core, q + 0x3C))
            {
                const uint32_t t = core->busRead32(core, q + 0x2C);
                fprintf(stderr, "[gba] ff music: player %d %08x song %08x status %08x tracks %u vol %u\n", i, q, core->busRead32(core, q), core->busRead32(core, q + 4), core->busRead8(core, q + 8), GbaFfMusic::InRam(t) ? core->busRead8(core, t + 0x13) : 0);
            }
        }
        musicVolume.Frame(core, steadyHold && ffMusic.Supported() && ffMusic.Current(core) == songFramesKey ? 0 : MusicPercent());
        fly.FrameEnded();
        if (!paused) { FlyFrame(); TmFrame(); }
        FogUndo();
        FlightFrame();
        ExploredFrame();
        FlyTest();
#ifdef GBAW_CHEATS
        cheats.Frame(cheatBus, keys);
#endif
#ifdef GBAW_EMBEDDED
        if (raReady && ra->frame) ra->frame(ra->ud);
#endif
        if (touchTapFrames > 0 && --touchTapFrames == 0) touchTap = 0;
        if (!skipWide) ZoomFrame(shown);
        if (ffMusic.Supported())
        {
            const uint32_t k = ffMusic.Current(core);
            if (k != ffKey) { ffKey = k; ffKeyAt = SDL_GetTicks(); }
            if (k && !set.hot.ffMute) ffMusic.Request(k);
        }
        Sound(sound, ff);
        fpsFrames++;
        gameFrames++;
#ifdef GBAW_EMBEDDED
        autoStatePlayed = true;
#endif
    }

    // -----------------------------------------------------------------------------------------
    // Menus

    void Rescan()
    {
        games = Games::Scan(roms, saves, listCache);
        listSel = std::max(0, std::min(listSel, (int)games.size() - 1));
        listGen++;
    }

    // The pause menu's rows for the page that is open (the root, or RetroAchievements' pages).
    void BuildPause()
    {
        pause.items.clear();
#ifdef GBAW_EMBEDDED
        auto line = [&](bool (*fn)(void*, char*, size_t)) {
            char buf[96] = {};
            if (ra && fn) fn(ra->ud, buf, sizeof buf);
            return std::string(buf[0] ? buf : "-");
        };
        if (pausePage == P_LOGIN)
        {
            std::string u = raUser.size() > 18 ? raUser.substr(0, 15) + "..." : raUser;
            if (u.empty()) u = "...";
            const bool busy = ra && ra->busy && ra->busy(ra->ud);
            pause.items.push_back({ "USER NAME", u + (raField == 0 ? "_" : ""), true });
            pause.items.push_back({ "PASSWORD", std::to_string(raPass.size()) + " CHARACTERS" + (raField == 1 ? "_" : ""), true });
            pause.items.push_back({ busy ? "LOGGING IN..." : "LOG IN", "" });
            pause.items.push_back({ "CANCEL", "" });
            return;
        }
        if (pausePage == P_DEXKEYS)
        {
            // (POKEDEX's SEARCH: the DS games' keyboard, as their SEARCH has it: figures and capitals,
            // then SPACE, DELETE and SEARCH.)
            for (const char* row : DexKeyRows()) for (const char* k = row; *k; k++) pause.items.push_back({ std::string(1, *k), "" });
            for (const char* l : { "Space", "Delete", "Search" }) pause.items.push_back({ l, "" });
            return;
        }
        if (pausePage == P_DEX)
        {
            // (Every Pokemon the ROM has, in National Pokedex order.)
            dexRows.clear();
            pause.items.push_back({ "SEARCH", dexQuery, true });
            dexRows.push_back(0);
            std::string q;
            for (char c : dexQuery) q += (char)std::tolower((unsigned char)c);
            const bool qNum = !q.empty() && std::all_of(q.begin(), q.end(), [](char c) { return c >= '0' && c <= '9'; });
            const int last = dex.count;
            std::vector<int> byDex(last + 2, 0);
            for (int sp = 1; sp <= last; sp++) { const int n = dex.Dex(sp); if (n > 0 && n < (int)byDex.size() && !byDex[n]) byDex[n] = sp; }
            for (int n = 1; n < (int)byDex.size(); n++)
            {
                if (!byDex[n]) continue;
                char label[64];
                snprintf(label, sizeof label, "%03d  %s", n, DexTitle(dex.Name(byDex[n])).c_str());
                if (!q.empty())
                {
                    // (A number matches the Pokemon whose number starts with it; anything else, part of the name.)
                    if (qNum) { if (std::to_string(n).rfind(q, 0) != 0 && std::string(label, 3).rfind(q, 0) != 0) continue; }
                    else
                    {
                        std::string name;
                        for (char c : std::string(label + 5)) name += (char)std::tolower((unsigned char)c);
                        if (name.find(q) == std::string::npos) continue;
                    }
                }
                const bool caught = n < (int)comp.caught.size() && comp.caught[n], seen = n < (int)comp.seen.size() && comp.seen[n];
                pause.items.push_back({ label, caught ? "CAUGHT" : seen ? "SEEN" : "", true });
                dexRows.push_back(byDex[n]);
            }
            pause.items.push_back({ "BACK", "" });
            return;
        }
        if (pausePage == P_COMP)
        {
            for (const char* l : { "PARTY", "BAG", "LOCATION", "BATTLE INFO", "GUIDE" }) pause.items.push_back({ l, "" });
            if (boxes.Supported()) pause.items.push_back({ "BOXES", "" });
            if (fly.Supported()) pause.items.push_back({ "FLY", "" });
            pause.items.push_back({ "BACK", "" });
            return;
        }
        if (pausePage == P_FLY)
        {
            if (flightRec) { pause.items.push_back({ "FREE FLIGHT", "", false }); pause.items.push_back({ "FLY ON", "", false }); }
            for (int sec : flyT.towns) pause.items.push_back({ "TOWN " + std::to_string(sec), "", false });
            pause.items.push_back({ "BACK", "" });
            return;
        }
        if (pausePage == P_BOXES)
        {
            boxList = boxes.Read();
            for (int b = 0; b < (int)boxList.size(); b++)
            {
                if (boxList[b].mons.empty()) continue;
                pause.items.push_back({ "#BOX " + std::to_string(b), "", true });
                for (const auto& sl : boxList[b].mons) pause.items.push_back({ "B " + std::to_string(b) + " " + std::to_string(sl.slot), "", false });
            }
            if (pause.items.empty()) pause.items.push_back({ "Your boxes are empty", "", true });
            pause.items.push_back({ "BACK", "" });
            return;
        }
        if (pausePage == P_BOXMON)
        {
            if ((int)comp.party.size() < 6) pause.items.push_back({ "WITHDRAW", "", false });
            for (size_t i = 0; i < comp.party.size(); i++) pause.items.push_back({ "SWAP " + std::to_string(i), "", false });
            pause.items.push_back({ "BACK", "" });
            return;
        }
        if (pausePage == P_PARTYMON)
        {
            if (items.Supported() && partyPick >= 0 && partyPick < (int)comp.party.size() && comp.party[partyPick].item && !GbaItems::IsMail(comp.party[partyPick].item))
                pause.items.push_back({ "TAKE ITEM", "", false });
            if (set.Get("quick_hatch") == "1" && items.CanHatch() && partyPick >= 0 && partyPick < (int)comp.party.size() && comp.party[partyPick].egg)
                pause.items.push_back({ "HATCH", "", false });
            if (boxes.Supported()) pause.items.push_back({ "DEPOSIT", "", false });
            BuildAdvice(partyPick);
            for (size_t k = 0; k < adviceRows.size(); k++) pause.items.push_back({ "ADVICE " + std::to_string(k), "", true });
            pause.items.push_back({ "BACK", "" });
            return;
        }
        if (pausePage == P_ITEM)
        {
            if (items.CanTeach(itemPick)) pause.items.push_back({ "TEACH", "", false });
            if (items.CanUse(itemPick)) pause.items.push_back({ "USE", "", false });
            if (items.CanGive(itemPick)) pause.items.push_back({ "GIVE", "", false });
            pause.items.push_back({ "BACK", "" });
            return;
        }
        if (pausePage == P_ITEMMON)
        {
            for (size_t i = 0; i < itemTargets.size(); i++) pause.items.push_back({ "T " + std::to_string(i), "", false });
            pause.items.push_back({ "BACK", "" });
            return;
        }
        if (pausePage == P_ITEMMOVE)
        {
            for (int m = 0; m < 4; m++) pause.items.push_back({ "M " + std::to_string(m), "", false });
            pause.items.push_back({ "BACK", "" });
            return;
        }
        if (pausePage == P_FLYMON)
        {
            for (int n : FlyMonList()) pause.items.push_back({ "MON " + std::to_string(n), "", false });
            pause.items.push_back({ "BACK", "" });
            return;
        }
        if (pausePage == P_PARTY)
        {
            for (size_t i = 0; i < comp.party.size(); i++) pause.items.push_back({ "MON " + std::to_string(i), "", true });
            pause.items.push_back({ "BACK", "" });
            return;
        }
        if (pausePage == P_GUIDE)
        {
            const auto& g = GbaGuides::For(gameCode.c_str());
            for (size_t i = 0; i < g.size(); i++) pause.items.push_back({ g[i].title, i < guideShown.size() && guideShown[i] ? "SHOWN" : "", false });
            pause.items.push_back({ "BACK", "" });
            return;
        }
        if (pausePage == P_BAG || pausePage == P_PLACE || pausePage == P_BATTLE)
        {
            for (const auto& r : pausePage == P_BAG ? BagRows() : pausePage == P_PLACE ? PlaceRows() : BattleRows()) pause.items.push_back({ r.first, r.second, true });
            pause.items.push_back({ "BACK", "" });
            return;
        }
        if (pausePage == P_DEXENTRY)
        {
            for (const auto& r : DexEntryRows()) pause.items.push_back({ r.first, r.second, true });
            pause.items.push_back({ "BACK", "" });
            return;
        }
        if (pausePage == P_LIST)
        {
            achDesc.clear();
            const int n = ra && ra->count ? ra->count(ra->ud) : 0;
            if (n <= 0)
            {
                pause.items.push_back({ "NONE YET", "", true });
                return;
            }
            for (int i = 0; i < n; i++)
            {
                char title[80] = {}, desc[160] = {}, prog[32] = {};
                unsigned points = 0;
                int unlocked = 0;
                if (ra->at) ra->at(ra->ud, i, title, sizeof title, desc, sizeof desc, prog, sizeof prog, &points, &unlocked);
                std::string name = title[0] ? title : "ACHIEVEMENT";
                if (name.size() > 28) name = name.substr(0, 25) + "...";
                const std::string value = unlocked ? "DONE" : prog[0] ? std::string(prog) : std::to_string(points);
                pause.items.push_back({ name, value, true });
                std::string d = desc;
                if (d.size() > 52) d = d.substr(0, 49) + "...";
                achDesc.push_back(d);
            }
            return;
        }
#ifdef GBAW_CHEATS
        if (pausePage == P_CHEATS)
        {
            for (int i = 0; i < GbaCheats::COUNT; i++)
            {
                if (cheats.Has(i)) pause.items.push_back({ GbaCheats::About(i).name, cheats.On(i) ? "ON" : "OFF" });
                else pause.items.push_back({ GbaCheats::About(i).name, "-", true });
            }
            for (const UserCheat& u : userCheats) pause.items.push_back({ u.name, u.set && u.set->enabled ? "ON" : "OFF" });
            pause.items.push_back({ "BACK", "" });
            return;
        }
#endif
#ifdef GBAW_EMBEDDED
        if (pausePage == P_KEYS) { KeysRows(); return; }
#endif
        if (IsSettingsPage())
        {
            static const char* const display[] = { "widescreen", "fullscreen", "scaling", "hd_filter", "lcd", "colour", "zoom", "zoom_text", "day_night", "follower", "nav_style", "repel_prompt", "show_fps" };
            static const char* const sound[] = { "volume", "ff_mute" };
            static const char* const controls[] = { "gba_start", "buttons", "fast_lock", "ff_speed", "fast_button", "auto_state", "auto_resume" };
            static const char* const gameplay[] = { "instant_text", "reusable_tms", "no_hms", "exp_share", "shiny_alert", "item_popups", "move_advice", "egg_preview", "quick_hatch", "level_cap", "run_indoors", "wild_encounters", "shiny_odds", "battle_speed", "text_speed", "bike_speed", "surf_speed", "fly_on", "flight_clouds" };
            const char* const* keys = pausePage == P_DISPLAY ? display : pausePage == P_SOUND ? sound : pausePage == P_GAMEPLAY ? gameplay : controls;
            const int count = pausePage == P_DISPLAY ? sizeof(display) / sizeof(*display)
                            : pausePage == P_SOUND ? sizeof(sound) / sizeof(*sound)
                            : pausePage == P_GAMEPLAY ? sizeof(gameplay) / sizeof(*gameplay)
                            : sizeof(controls) / sizeof(*controls);
            pageSettings.clear();
            for (int i = 0; i < count; i++)
                for (const Setting& s : SettingsList())
                    if (!strcmp(s.key, keys[i]) && GameplayOffered(s.key))
                    {
                        pause.items.push_back({ s.name, set.Shown(s) });
                        pageSettings.push_back(&s);
                    }
#ifdef GBAW_PHONE
            if (pausePage == P_CONTROLS) pause.items.push_back({ "TOUCH CONTROLS", "EDIT LAYOUT" });
#endif
#ifdef GBAW_EMBEDDED
            if (pausePage == P_CONTROLS) pause.items.push_back({ "KEYS AND BUTTONS", "" });
#endif
            if (pausePage == P_GAMEPLAY && pageSettings.empty()) pause.items.push_back({ "NOT FOR THIS GAME", "", true });
            pause.items.push_back({ "BACK", "" });
            return;
        }
        if (pausePage == P_RA)
        {
            const bool on = ra && ra->on && ra->on(ra->ud);
            const bool in = ra && ra->loggedIn && ra->loggedIn(ra->ud);
            pause.items.push_back({ "RETROACHIEVEMENTS", on ? "ON" : "OFF" });
            pause.items.push_back({ "ACCOUNT", line(ra ? ra->account : nullptr), true });
            pause.items.push_back({ "THIS GAME", on ? line(ra ? ra->game : nullptr) : "-", true });
            if (on && ra->active && ra->active(ra->ud)) pause.items.push_back({ "ACHIEVEMENTS", "" });
            pause.items.push_back({ in ? "LOG OUT" : "LOG IN", "" });
            pause.items.push_back({ "BACK", "" });
            return;
        }
#endif
#ifdef GBAW_EMBEDDED
        if (pausePage == P_SAVE || pausePage == P_LOAD)
        {
            // (A slot with nothing in it cannot be loaded.)
            for (int i = 0; i < StateSlots; i++)
            {
                pause.items.push_back({ "SLOT " + std::to_string(i + 1), GbaGlass::SlotWhen(StatePath(i)), true });
                GbaGlass::LoadSlotPicture(StatePath(i), slotThumb[i], slotThumbW[i], slotThumbH[i]);
            }
            if (pausePage == P_LOAD && !GbaGlass::SlotWhen(BattleRetryPath()).empty())
                pause.items.push_back({ "RETRY LAST BATTLE", GbaGlass::SlotWhen(BattleRetryPath()) });
            pause.items.push_back({ "BACK", "" });
            return;
        }
        if (pausePage == P_SETTINGS)
        {
            for (const char* l : { "DISPLAY", "SOUND", "CONTROLS", "GAMEPLAY", "LINK CABLE", "RESET GAME", "BACK" }) pause.items.push_back({ l, "" });
            return;
        }
        if (pausePage == P_LINK)
        {
            // LINK CABLE: the games to join to this one; once joined, which one the buttons play and the cable out.
            if (cable.on)
            {
                pause.items.push_back({ "PLAYER 2", cable.name, true });
                pause.items.push_back({ "SWITCH PLAYER", cable.controlP2 ? "PLAYER 2" : "PLAYER 1" });
                pause.items.push_back({ "UNPLUG THE CABLE", "" });
            }
            else
            {
                if (games.empty()) games = Games::Scan(roms, saves, listCache);
                linkChoices.clear();
                for (size_t i = 0; i < games.size(); i++)
                    if (games[i].key != game.key) { linkChoices.push_back((int)i); pause.items.push_back({ CableName(games[i]), "CONNECT" }); }
                if (linkChoices.empty()) pause.items.push_back({ "NO OTHER GBA GAMES", "", true });
            }
            pause.items.push_back({ "BACK", "" });
            return;
        }
        if (pausePage == P_QUIT || pausePage == P_RESET)
        {
            // (Asked first: either loses what was played since the last save in the game.)
            pause.items.push_back({ pausePage == P_QUIT ? "QUIT GAME" : "RESET GAME", "" });
            pause.items.push_back({ "CANCEL", "" });
            return;
        }
        // (The first page as the DS games' pause menu has it: two rows of tiles. DISPLAY, SOUND, CONTROLS
        // and RESET GAME are in SETTINGS.)
        {
            pause.items.push_back({ "RESUME", "" });
            pause.items.push_back({ "SAVE STATE", "" });
            pause.items.push_back({ "LOAD STATE", "" });
            // (As the DS games' tiles: FAST FORWARD after LOAD, POKEDEX and COMPANION first in the
            // second row. FAST FORWARD's on and off is in CONTROLS too.)
            pause.items.push_back({ "FAST FORWARD", fastToggle ? "ON" : "OFF" });
#ifdef GBAW_CHEATS
            pause.items.push_back({ "CHEATS", CheatsShown() && CheatsOn() ? std::to_string(CheatsOn()) + " ON" : "" });
#else
            pause.items.push_back({ "CHEATS", "" });
#endif
            pause.items.push_back({ "POKEDEX", "" });
            pause.items.push_back({ "COMPANION", "" });
            pause.items.push_back({ "RETROACHIEVEMENTS", raReady && ra && ra->on && ra->on(ra->ud) ? "ON" : "" });
            pause.items.push_back({ "SETTINGS", "" });
            pause.items.push_back({ "QUIT", "" });
            return;
        }
#endif
        pause.items.push_back({ "RESUME", "" });
        pause.items.push_back({ "SAVE STATE", "" });
        pause.items.push_back({ "LOAD STATE", "" });
        pause.items.push_back({ "FAST FORWARD", fastToggle ? "ON" : "OFF" });
#ifdef GBAW_EMBEDDED
        // (As the DS games' pause menu: its settings by group, then CHEATS.)
        pause.items.push_back({ "DISPLAY", "" });
        pause.items.push_back({ "SOUND", "" });
        pause.items.push_back({ "CONTROLS", "" });
        pause.items.push_back({ "GAMEPLAY", "" });
#else
        pause.items.push_back({ "SETTINGS", "" });
#endif
#ifdef GBAW_CHEATS
        if (CheatsShown()) pause.items.push_back({ "CHEATS", CheatsOn() ? std::to_string(CheatsOn()) + " ON" : "" });
#endif
#if defined(GBAW_PHONE) && !defined(GBAW_EMBEDDED)
        pause.items.push_back({ "TOUCH CONTROLS", "" });
#endif
#ifdef GBAW_EMBEDDED
        if (raReady) pause.items.push_back({ "RETROACHIEVEMENTS", "" });
#endif
        pause.items.push_back({ "RESET GAME", "" });
#ifdef GBAW_EMBEDDED
        pause.items.push_back({ "QUIT", "" });
#else
        pause.items.push_back({ "QUIT GAME", "" });
#endif
    }

    void OpenPause()
    {
        paused = true;
        navReturn = -1;
#ifdef GBAW_EMBEDDED
        pausePage = P_ROOT;
#endif
        pause.selected = 0;
#ifdef GBAW_EMBEDDED
        glassSel = -1;
        glassShotW = glassShotH = 0;
        glassSlider = glassPick = -1;
#endif
        BuildPause();
        if (audio)
        {
            SDL_PauseAudioDevice(audio, 1);
            SDL_ClearQueuedAudio(audio);
        }
    }
    void Resume()
    {
#ifdef GBAW_EMBEDDED
        if (typing) SDL_StopTextInput();
        typing = false;
#endif
        paused = false;
        holdKeys = true;
        if (audio) SDL_PauseAudioDevice(audio, 0);
    }

#ifdef GBAW_EMBEDDED
    void PopChar(std::string& s)
    {
        if (s.empty()) return;
        s.pop_back();
        while (!s.empty() && ((unsigned char)s.back() & 0xC0) == 0x80) s.pop_back();
    }
    void ForgetPass()
    {
        std::fill(raPass.begin(), raPass.end(), '\0');
        raPass.clear();
    }
    void LoginInput(const MenuIn& in)
    {
        const int n = (int)pause.items.size();
        if (n <= 0) return;
        if (in.erase)
        {
            PopChar(raField == 0 ? raUser : raPass);
            return;
        }
        if (in.menu)
        {
            ForgetPass();
            Resume();
            return;
        }
        if (in.back)
        {
            ForgetPass();
            if (typing) SDL_StopTextInput();
            typing = false;
            pausePage = P_RA;
            pause.selected = 0;
            return;
        }
        if (in.up) pause.selected = (pause.selected + n - 1) % n;
        if (in.down) pause.selected = (pause.selected + 1) % n;
        if (pause.selected <= 1) raField = pause.selected;
        if (!in.accept) return;
        if (pause.selected <= 1) raField = pause.selected;
        else if (pause.selected == 3)
        {
            ForgetPass();
            if (typing) SDL_StopTextInput();
            typing = false;
            pausePage = P_RA;
            pause.selected = 0;
        }
        else if (ra && ra->login)
        {
            if (ra->busy && ra->busy(ra->ud)) return;
            if (raUser.empty())
            {
                raField = 0;
                pause.selected = 0;
                Toast("TYPE YOUR USER NAME");
                return;
            }
            if (raPass.empty())
            {
                raField = 1;
                pause.selected = 1;
                Toast("TYPE YOUR PASSWORD");
                return;
            }
            ra->login(ra->ud, raUser.c_str(), raPass.c_str());
            ForgetPass();
            if (typing) SDL_StopTextInput();
            typing = false;
            pausePage = P_RA;
            pause.selected = 0;
        }
    }
#endif

#ifdef GBAW_CHEATS
    // The achievements host is told whether any cheat is on (achievements pause while one is).
    void CheatsToHost()
    {
        if (ra && ra->cheats) ra->cheats(ra->ud, CheatsOn() > 0 ? 1 : 0);
    }
    // CHEATS: a row a cheat (A, or left and right, turns it on or off: kept at once), then BACK.
    void CheatsInput(const MenuIn& in)
    {
        const int n = (int)pause.items.size();
        if (n <= 0) return;
        if (in.up) pause.selected = (pause.selected + n - 1) % n;
        if (in.down) pause.selected = (pause.selected + 1) % n;
        if (in.menu)
        {
            Resume();
            return;
        }
        if (in.back || (in.accept && pause.selected == GbaCheats::COUNT + (int)userCheats.size()))
        {
            GoPage(P_ROOT, "CHEATS");
            return;
        }
        if (!in.accept && !in.left && !in.right) return;
        const int i = pause.selected;
        if (i >= GbaCheats::COUNT && i < GbaCheats::COUNT + (int)userCheats.size())
        {
            UserCheat& u = userCheats[i - GbaCheats::COUNT];
            if (!u.set) return;
            u.set->enabled = !u.set->enabled;
            if (!SaveUserCheats()) Toast("COULDN'T SAVE THE CHEATS");
            CheatsToHost();
            fprintf(stderr, "[gba] cheat %s %s\n", u.name.c_str(), u.set->enabled ? "on" : "off");
            return;
        }
        if (i < 0 || i >= GbaCheats::COUNT || !cheats.Has(i)) return;
        cheats.Set(i, !cheats.On(i));
        if (!cheats.Save(cheatsFile)) Toast("COULDN'T SAVE THE CHEATS");
        CheatsToHost();
        fprintf(stderr, "[gba] cheat %s %s\n", GbaCheats::About(i).name, cheats.On(i) ? "on" : "off");
    }
#endif

#ifdef GBAW_EMBEDDED
    // DISPLAY, SOUND and CONTROLS: a row a setting (left and right, or A, change it: kept at once,
    // in Fulldex's settings too), then BACK to the pause menu, on the row that opened the page.
    bool IsSettingsPage() const { return pausePage == P_DISPLAY || pausePage == P_SOUND || pausePage == P_CONTROLS || pausePage == P_GAMEPLAY; }
    const char* SettingsPageName() const
    {
        return pausePage == P_DISPLAY ? "DISPLAY" : pausePage == P_SOUND ? "SOUND" : pausePage == P_GAMEPLAY ? "GAMEPLAY" : "CONTROLS";
    }
    // (A GAMEPLAY row only where this game's code has what it changes.)
    bool GameplayOffered(const char* key) const
    {
        if (!strcmp(key, "instant_text")) return !gpText.empty();
        if (!strcmp(key, "reusable_tms")) return !gpTms.empty();
        if (!strcmp(key, "no_hms")) return !gpHm.empty();
        if (!strcmp(key, "level_cap")) return !gpCap.empty() && CapLevels() != nullptr;
        if (!strcmp(key, "exp_share")) return gpExp.sentPokes != 0 && compConfig && !(compConfig->sha1 && (compConfig->layout || compConfig->speciesMask != 0xFFFF));
        if (!strcmp(key, "run_indoors")) return gpField && gameCode.size() == 4 && gameCode[0] == 'B'; // (Emerald and FireRed's engines)
        if (!strcmp(key, "wild_encounters")) return gpField && gpWild;
        if (!strcmp(key, "shiny_odds") || !strcmp(key, "shiny_alert")) return EnemyParty() != 0;
        if (!strcmp(key, "day_night")) return pkWide && gpField;
        if (!strcmp(key, "fly_on") || !strcmp(key, "flight_clouds")) return flightRec != nullptr;
        if (!strcmp(key, "follower")) return pkWide && gpField && compConfig;
        if (!strcmp(key, "battle_speed") || !strcmp(key, "text_speed") || !strcmp(key, "bike_speed") || !strcmp(key, "surf_speed")) return gpField;
        return true;
    }
    // gEnemyParty, from the companion's gPlayerParty (where each engine keeps it); 0 for a game it doesn't know.
    uint32_t EnemyParty() const
    {
        if (!compConfig || gameCode.size() < 3) return 0;
        // (A hack's own: where it was found, and none where its Pokemon aren't these games' struct.)
        if (compConfig->sha1)
        {
            if (compConfig->layout || compConfig->speciesMask != 0xFFFF) return 0;
            if (compConfig->enemyParty) return compConfig->enemyParty;
        }
        const std::string f = gameCode.substr(0, 3);
        return f == "AXV" || f == "AXP" ? compConfig->party + 0x260 : f == "BPE" ? compConfig->party + 0x258 : f == "BPR" || f == "BPG" ? compConfig->party - 0x258 : 0;
    }
    // EXP SHARE's every frame: both flanks' bits in gSentPokesToOpponent set to the party slots that hold a Pokemon,
    // not an egg, with HP left (each record's flags byte and HP are plain, not encrypted).
    void ExpShareFrame()
    {
        if (!gpExp.sentPokes || !GameplayOffered("exp_share")) return;
        if (set.hot.expShare != 1 && set.hot.expShare != 2) return;
        uint8_t mask = 0;
        for (int i = 0; i < 6; i++)
        {
            const uint32_t m = compConfig->party + 100 * (uint32_t)i;
            const uint8_t f = (uint8_t)core->busRead8(core, m + 0x13);
            if ((f & 2) && !(f & 4) && core->busRead16(core, m + 0x56) != 0) mask |= (uint8_t)(1 << i);
        }
        if (!mask) return;
        for (uint32_t k = 0; k < 2; k++)
            if ((uint8_t)core->busRead8(core, gpExp.sentPokes + k) != mask) core->busWrite8(core, gpExp.sentPokes + k, mask);
    }
    // SHINY ALERT: once a battle, a message when the foe's first Pokemon is shiny (its personality and its trainer's ID,
    // both plain at the start of the record; read again while SHINY ODDS may still be changing it).
    // ITEM POPUPS (after PokeDaisy's item toast): the bag's totals by item, twice a second; a gain is announced. A bag
    // read empty, a stack over 999 or more than 6 items changed at once (a load, a box of items moved) is not a gain.
    std::map<int, int> itemSeen;
    bool itemSeenOk = false;
    int itemPopupTick = 0;
    void ItemPopupFrame()
    {
        if (!compConfig || !core || ++itemPopupTick % 30) return;
        if (!set.hot.itemPopups) { itemSeenOk = false; return; }
        const GbaCompanion::Snapshot s = GbaCompanion::Take(*compConfig, [&](uint32_t at, uint32_t n, uint8_t* out) {
            const bool ram = (at >= 0x02000000u && at + n <= 0x02040000u) || (at >= 0x03000000u && at + n <= 0x03008000u) ||
                             (at >= 0x08000000u && at + n <= 0x08000000u + dexRom.size());
            if (!ram) return false;
            for (uint32_t i = 0; i < n; i++) out[i] = (uint8_t)core->busRead8(core, at + i);
            return true;
        });
        std::map<int, int> now;
        bool big = false;
        for (const auto& p : s.pockets)
            for (const auto& it : p.second)
                if (it.id > 0 && it.quantity > 0) { now[it.id] += it.quantity; if (it.quantity > 999) big = true; }
        const bool ok = !now.empty() && !big;
        if (ok && itemSeenOk)
        {
            std::map<int, int> all = now;
            for (const auto& b : itemSeen) all[b.first] += 0;
            int changed = 0;
            std::string msg;
            for (const auto& a : all)
            {
                const auto was = itemSeen.find(a.first);
                const int before = was == itemSeen.end() ? 0 : was->second, after = now.count(a.first) ? now[a.first] : 0;
                if (before == after) continue;
                changed++;
                if (after > before && msg.empty()) LoadDex(); // (the item names; ReadCompanion loads them too)
                if (after > before)
                    msg += (msg.empty() ? "OBTAINED " : ", ") + ItemName(a.first) + (after - before > 1 ? " x" + std::to_string(after - before) : std::string());
            }
            if (changed <= 6 && !msg.empty()) Toast(msg, 3000);
        }
        itemSeen = now;
        itemSeenOk = ok;
    }
    // LEVEL CAP: the top level of each gym leader's team in badge order, then the Champion's (with all eight badges);
    // the original games' (FireRed and LeafGreen, Emerald, Ruby and Sapphire, any language), a known hack none.
    const int* CapLevels() const
    {
        static const int frlg[9] = { 14, 21, 24, 29, 43, 43, 47, 50, 63 }, em[9] = { 15, 19, 24, 29, 31, 33, 42, 46, 58 },
                         rs[9] = { 15, 18, 23, 28, 31, 34, 42, 43, 58 };
        if (!compConfig || compConfig->sha1 || gameCode.size() != 4) return nullptr;
        const std::string g = gameCode.substr(0, 3);
        return g == "BPR" || g == "BPG" ? frlg : g == "BPE" ? em : g == "AXV" || g == "AXP" ? rs : nullptr;
    }
    // Badges in the save: FLAG_BADGE01_GET to 08 in SaveBlock1's flags (-1: not readable now).
    int Badges() const
    {
        if (!compConfig || !core || gameCode.size() != 4) return -1;
        const std::string g = gameCode.substr(0, 3);
        const uint32_t flags = g == "BPE" ? 0x1270 : g == "AXV" || g == "AXP" ? 0x1220 : 0xEE0;
        const int first = g == "BPE" ? 0x867 : g == "AXV" || g == "AXP" ? 0x807 : 0x820;
        const uint32_t sb1 = compConfig->staticSaveBlocks ? compConfig->saveBlock1 : core->busRead32(core, compConfig->saveBlock1);
        if (sb1 < 0x02000000 || sb1 > 0x0203F000) return -1;
        int n = 0;
        for (int f = first; f < first + 8; f++) n += core->busRead8(core, sb1 + flags + f / 8) >> (f % 8) & 1;
        return n;
    }
    void LevelCapFrame()
    {
        if (gpCap.empty() || ++gpCapTick % 60) return;
        int want = 0;
        if (set.hot.levelCap && GameplayOffered("level_cap"))
        {
            const int b = Badges();
            if (b >= 0) want = CapLevels()[std::min(b, 8)];
        }
        if (want == gpCapOn) return;
        for (const auto& w : want ? GbaGameplay::LevelCapWrites(gpCap, want) : GbaGameplay::LevelCapWrites(gpCap, 100))
            for (size_t k = 0; k < w.value.size(); k++) core->rawWrite8(core, w.addr + (uint32_t)k, -1, want ? w.value[k] : w.orig[k]);
        fprintf(stderr, "[gba] level cap: %d (badges %d)\n", want, Badges());
        gpCapOn = want;
    }
    uint32_t shinyAlertPid = 0; bool shinyAlerted = false;
    void ShinyAlertFrame()
    {
        const uint32_t enemy = EnemyParty();
        if (!enemy || !set.hot.shinyAlert) return;
        if (!(core->busRead8(core, compConfig->gMain + compConfig->inBattleOff) & 2)) { shinyAlerted = false; shinyAlertPid = 0; return; }
        if (shinyAlerted) return;
        const uint32_t pid = core->busRead32(core, enemy), ot = core->busRead32(core, enemy + 4);
        if ((!pid && !ot) || pid == shinyAlertPid) return;
        shinyAlertPid = pid;
        if (((ot >> 16) ^ (ot & 0xFFFF) ^ (pid >> 16) ^ (pid & 0xFFFF)) < 8)
        {
            shinyAlerted = true;
            Toast("A SHINY POKEMON!", 4000);
            fprintf(stderr, "[gba] shiny alert: %08x\n", pid);
        }
    }
    void ShinyFrame()
    {
        const int odds = set.hot.shinyOdds;
        const uint32_t enemy = EnemyParty();
        if (!enemy || odds <= 0 || odds >= 8192) return;
        shiny.Tick(odds, enemy, compConfig->saveBlock2, compConfig->staticSaveBlocks, compConfig->gMain + compConfig->inBattleOff,
                   [&](uint32_t a, uint8_t* b, int n) { for (int i = 0; i < n; i++) b[i] = (uint8_t)core->busRead8(core, a + i); return true; },
                   [&](uint32_t a, const uint8_t* b, int n) { for (int i = 0; i < n; i++) core->busWrite8(core, a + i, b[i]); return true; });
    }
    // SCENE SPEEDS: the speed for what is on the screen (the field's state from pk_field_state), without fast forward.
    int SceneSpeed() const
    {
        if (!gpField || !(gpState & PK_FIELD_KNOWN)) return 1;
        const int sp = (gpState & PK_FIELD_BATTLE) ? set.hot.battleSpeed
            : (gpState & (PK_FIELD_TEXT | PK_FIELD_WINDOW)) ? set.hot.textSpeed
            : (gpState & PK_FIELD_BIKE) ? set.hot.bikeSpeed
            : (gpState & PK_FIELD_SURF) ? set.hot.surfSpeed : 1;
        return std::max(1, std::min(4, sp));
    }
    // DAY AND NIGHT: the tint for the hour (red, green, blue of 256), between the day's keys.
    static void DayNightAt(float hour, int out[3])
    {
        static const struct { float h; int c[3]; } keys[] = { { 0, { 135, 150, 225 } }, { 4.5f, { 135, 150, 225 } }, { 6, { 245, 220, 220 } },
                                                              { 7.5f, { 256, 256, 256 } }, { 16.5f, { 256, 256, 256 } }, { 18, { 255, 200, 165 } },
                                                              { 19.5f, { 135, 150, 225 } }, { 24, { 135, 150, 225 } } };
        int i = 0;
        while (i < 6 && keys[i + 1].h <= hour) i++;
        const float t = (hour - keys[i].h) / (keys[i + 1].h - keys[i].h);
        for (int c = 0; c < 3; c++) out[c] = (int)(keys[i].c[c] + (keys[i + 1].c[c] - keys[i].c[c]) * std::max(0.0f, std::min(1.0f, t)));
    }
    bool DayNightOn() const { return set.hot.dayNight && pkWide && gpField; }
    bool FollowerOn() const { return set.hot.follower && pkWide && gpField && compConfig; }
    // (WIDE's scene, for DAY AND NIGHT and the FOLLOWER: zoom notes it; without zoom a one-pixel view each frame shown.)
    bool SceneWanted() const { return DayNightOn() || FollowerOn() || FogWanted(); }
    void SceneFrame()
    {
        if (ZoomOn() || !SceneWanted() || zoomShown) return;
        pk_wide_lines(1);
        const int e = std::max(0, wideExtra);
        for (int y = 0; y < GbaH; y++) memcpy(frame240.data() + (size_t)y * GbaW, video.data() + (size_t)y * MaxW + e, GbaW * 4);
        uint32_t px = 0;
        struct PkWideView one = { 0, 0, 1, 1 };
        pk_wide_view(core, frame240.data(), &px, one, nullptr);
    }
    // FOLLOWING POKEMON: HeartGold or SoulSilver looked for once (on a thread), the lead's sprite handed to WIDE when it
    // changes, and shown on the field (not surfing, not in a battle).
    // FLY from the companion: the game's own Fly, started once the menu has closed (fly_gba.h).
    GbaFly::Fly fly;
    GbaFly::Targets flyT;
    int flySec = -1, flyStage = 0, flyWait = 0, flyHgssWait = 0;
    bool flyTesting = false;
    void FlyFrame()
    {
        if (flyStage == 1)
        {
            // (The first frame the game is at rest: the checks again, controls locked, the fade to black.)
            const GbaFly::Result r = fly.Start(flySec, flyT);
            if (r == GbaFly::OK) { flyStage = 2; flyWait = 0; }
            else if (r != GbaFly::NOT_NOW || ++flyWait > 120) { Toast(GbaFly::Why(r), 3000); flyStage = 0; }
        }
        else if (flyStage == 10)
        {
            // FREE FLIGHT: the checks again, then the take-off on the next frames.
            // (YOUR FLY POKEMON: HeartGold / SoulSilver looked for first, a second or so at most.)
            if ((set.Get("fly_on") == "pokemon" || set.Get("fly_on") == "any" || LegendNational(set.Get("fly_on"))) && followState <= 1 && ++flyHgssWait < 300) { if (followState == 0) FollowFind(); return; }
            const GbaFly::Targets t = fly.Now();
            if (t.result == GbaFly::OK)
            {
                FlightMount(t.slot);
                ExploredSeed();
                const int r = pk_flight_take_off(core);
                if (r == PK_FLIGHT_OK || r != PK_FLIGHT_NOT_NOW || ++flyWait > 120)
                {
                    if (r != PK_FLIGHT_OK && flyTesting)
                        if (FILE* l = fopen("fly-log.txt", "a"))
                        {
                            char info[256] = {};
                            pk_flight_info(core, info, sizeof info);
                            fprintf(l, "take-off %d rec %s cb2 %08x want %08x lock %d | %s\n", r, flightRec ? flightRec->name : "-",
                                    flightRec ? core->busRead32(core, flightRec->words[PK_FLIGHT_MAIN] + 4) : 0, flightRec ? flightRec->words[PK_FLIGHT_CB2_OVERWORLD] : 0,
                                    flightRec ? core->busRead8(core, flightRec->words[PK_FLIGHT_LOCK_BYTE]) : -1, info);
                            fclose(l);
                        }
                    if (r != PK_FLIGHT_OK) Toast(r == PK_FLIGHT_NOT_ON_FOOT ? "GET OFF THE WATER FIRST" : "FREE FLIGHT CAN'T START HERE", 3000);
                    flyStage = 0;
                }
            }
            else if (t.result != GbaFly::NOT_NOW || ++flyWait > 120) { Toast(GbaFly::Why(t.result), 3000); flyStage = 0; }
        }
        else if (flyStage == 2 && ++flyWait >= 30)
        {
            const auto step = fly.Finish(flySec, flyT);
            if (FILE* l = fopen("fly-log.txt", "r")) { fclose(l); if (FILE* a = fopen("fly-log.txt", "a")) { fprintf(a, "finish frame %d step %d\n", (int)gameFrames, (int)step); fclose(a); } }
            if (step != GbaFly::Fly::LATER || flyWait > 120) flyStage = 0;
        }
    }
    // TEACH a TM or HM: the game's own TM party menu, opened once TmStart's fade is black (GbaItems::Items::TmFinish).
    int tmItem = 0, tmWait = 0;
    void TmFrame()
    {
        if (!tmItem || ++tmWait < 30) return;
        const auto step = items.TmFinish(tmItem);
        if (step == GbaItems::Items::TM_LATER && tmWait < 120) return;
        if (step == GbaItems::Items::TM_BACK || step == GbaItems::Items::TM_LATER) Toast("THE TM SCREEN CAN'T OPEN HERE", 2500);
        if (FILE* l = fopen("fly-log.txt", "r")) { fclose(l); if (FILE* a = fopen("fly-log.txt", "a")) { fprintf(a, "tm frame %d step %d\n", (int)gameFrames, (int)step); fclose(a); } }
        tmItem = 0;
    }
    // FREE FLIGHT (PokeDaisy's pk_flight.c): the game's own Fly bird, steered over the field; set up when the game's
    // functions are where its record says (flight_records.h).
    const GbaFlight::Record* flightRec = nullptr;
    // (The record's functions checked in the ROM as it came: the widescreen patch rewrites some (Ruby's
    // CurrentMapDrawMetatileAt draws the wider view), and those are still the game's own to call.)
    void FlightFind(const std::vector<uint8_t>& clean)
    {
        flightRec = nullptr;
        pk_flight_configure(nullptr, 0);
        pk_flight_reset();
        if (!fly.Supported()) return;
        for (const auto& r : GbaFlight::kRecords)
        {
            bool ok = true;
            for (int i = 0; i < r.nfns && ok; i++)
            {
                uint8_t b[32];
                const size_t o = (r.fns[i] & ~1u) - 0x08000000u;
                if (o + 32 > clean.size()) { ok = false; break; }
                for (int k = 0; k < 32; k++) b[k] = clean[o + k];
                ok = (uint32_t)doCrc32(b, 32) == r.crcs[i];
            }
            if (!ok) continue;
            flightRec = &r;
            pk_flight_set_call(pk_game_call);
            pk_flight_configure(r.words, PK_FLIGHT_WORDS);
            return;
        }
    }
    // CLOUDS OVER UNEXPLORED: a bit per map (group << 8 | num) the player has stood on, kept beside the save
    // (saves/<game>.explored); while flying, clouds over every map not in it.
    std::vector<uint8_t> explored = std::vector<uint8_t>(8192);
    std::string exploredPath;
    bool exploredFile = false, exploredDirty = false;
    uint32_t exploredSavedAt = 0;
    void ExploredLoad(const std::string& path)
    {
        exploredPath = path;
        std::fill(explored.begin(), explored.end(), 0);
        std::vector<uint8_t> b;
        exploredFile = Games::ReadFile(path, b, 8192) && b.size() == 8192;
        if (exploredFile) explored = b;
        exploredDirty = false;
    }
    void ExploredSave()
    {
        if (!exploredDirty || exploredPath.empty()) return;
        Games::WriteFile(exploredPath, explored);
        exploredFile = true;
        exploredDirty = false;
        exploredSavedAt = SDL_GetTicks();
    }
    bool Explored(int group, int num) const { const int id = (group & 0xFF) << 8 | (num & 0xFF); return (explored[id >> 3] >> (id & 7)) & 1; }
    void Explore(int group, int num)
    {
        const int id = (group & 0xFF) << 8 | (num & 0xFF);
        if ((explored[id >> 3] >> (id & 7)) & 1) return;
        explored[id >> 3] |= (uint8_t)(1 << (id & 7));
        exploredDirty = true;
    }
    // Each frame on the field: the map the player is on (SaveBlock1's location); written out every ten seconds or so.
    void ExploredFrame()
    {
        if (!compConfig || !gpField || paused) return;
        const int sc = pk_wide_scene();
        if (sc != PK_WIDE_SCENE_FIELD && sc != PK_WIDE_SCENE_TEXT) return;
        const uint32_t sb1 = compConfig->staticSaveBlocks ? compConfig->saveBlock1 : core->busRead32(core, compConfig->saveBlock1);
        if (sb1 < 0x02000000 || sb1 >= 0x02040000) return;
        Explore(core->busRead8(core, sb1 + compConfig->locationOff), core->busRead8(core, sb1 + compConfig->locationOff + 1));
        if (exploredDirty && SDL_GetTicks() - exploredSavedAt > 10000) ExploredSave();
    }
    // A save from before the record: the towns the Fly map lists as visited, and the maps beside each, count as seen.
    void ExploredSeed()
    {
        if (exploredFile || !flightRec) return;
        const uint32_t groups = flightRec->words[PK_FLIGHT_MAP_GROUPS];
        auto header = [&](int g, int n) -> uint32_t {
            const uint32_t list = core->busRead32(core, groups + 4u * (uint32_t)g);
            if ((list >> 24) != 0x08) return 0;
            const uint32_t h = core->busRead32(core, list + 4u * (uint32_t)n);
            return (h >> 24) == 0x08 ? h : 0;
        };
        for (const auto& tm : fly.VisitedTownMaps())
        {
            Explore(tm.first, tm.second);
            const uint32_t h = header(tm.first, tm.second);
            const uint32_t conns = h ? core->busRead32(core, h + 0xC) : 0;
            if ((conns >> 24) != 0x08) continue;
            const int count = std::min(8, (int)core->busRead32(core, conns));
            const uint32_t arr = core->busRead32(core, conns + 4);
            for (int i = 0; i < count; i++)
            {
                const uint32_t c = arr + 12u * (uint32_t)i;
                const int dir = core->busRead8(core, c);
                if (dir >= 1 && dir <= 4) Explore(core->busRead8(core, c + 8), core->busRead8(core, c + 9));
            }
        }
        exploredDirty = true;
        ExploredSave();
    }
    // The clouds: drawn into the picture after each frame while flying (and taken out again before the next, where
    // the renderer left a line as it was), over every 8 px cell whose map isn't explored, soft at the edges.
    std::vector<uint32_t> fogBefore, fogAfter;
    std::vector<float> fogMask, fogTmp;
    bool fogDrawn = false;
    bool FogWanted() const { return flightRec && set.hot.flightClouds && pk_flight_state() != PK_FLIGHT_IDLE; }
    void FogUndo()
    {
        if (!fogDrawn) return;
        fogDrawn = false;
        for (size_t i = 0; i < fogAfter.size(); i++)
            if (video[i] == fogAfter[i]) video[i] = fogBefore[i];
    }
    static const float* FogNoiseLut()
    {
        static float lut[256 * 256];
        static bool ready = false;
        if (!ready)
        {
            auto h = [](int a, int b, uint32_t seed) {
                uint32_t v = (uint32_t)a * 374761393u + (uint32_t)b * 668265263u + seed;
                v = (v ^ (v >> 13)) * 1274126177u;
                return (float)((v ^ (v >> 16)) & 1023) / 1023.0f;
            };
            auto vn = [&](int px, int py, int sc, uint32_t seed) {
                const int cells = 256 / sc;
                const int gx = px / sc, gy = py / sc;
                const int gx1 = (gx + 1) % cells, gy1 = (gy + 1) % cells;
                const float fx = (float)(px - gx * sc) / (float)sc, fy = (float)(py - gy * sc) / (float)sc;
                const float sx = fx * fx * (3.0f - 2.0f * fx), sy = fy * fy * (3.0f - 2.0f * fy);
                const float a = h(gx, gy, seed), b = h(gx1, gy, seed), c = h(gx, gy1, seed), d = h(gx1, gy1, seed);
                return (a + (b - a) * sx) + ((c + (d - c) * sx) - (a + (b - a) * sx)) * sy;
            };
            for (int y = 0; y < 256; y++)
                for (int x = 0; x < 256; x++)
                    lut[(size_t)y * 256 + x] = 0.55f * vn(x, y, 32, 0u) + 0.30f * vn(x, y, 16, 1013904223u) + 0.15f * vn(x, y, 8, 2246822519u);
            ready = true;
        }
        return lut;
    }
    static float FogNoise(int x, int y)
    {
        const float* lut = FogNoiseLut();
        return lut[((size_t)(y & 255) << 8) | (size_t)(x & 255)];
    }
    void FogFrame()
    {
        if (!FogWanted()) return;
        int camX = 0, camY = 0;
        if (!pk_wide_map_cam(&camX, &camY)) return;
        const int e = std::max(0, wideExtra);
        if (zoomShown && zoomWin.valid)
        {
            // (Through WIDE's view: its window, moved by the flight's smooth camera as the view was.)
            int fdx = 0, fdy = 0;
            pk_wide_flight_offset(&fdx, &fdy);
            FogInto(zoomBuf.data(), zoomWin.w, zoomWin.h, zoomWin.w, zoomWin.x + fdx, zoomWin.y + fdy, camX, camY, false);
        }
        else FogInto(video.data(), GbaW + 2 * e, GbaH, MaxW, -e, 0, camX, camY, true);
    }
    // The clouds into [buf] (w x h, [stride] a row), its (0, 0) at the frame's (ox, oy); [undo]: kept to be taken out again.
    void FogInto(uint32_t* buf, int W, int Hh, int stride, int ox, int oy, int camX, int camY, bool undo)
    {
        // The cells' marks: 1 = a map not yet explored, every 8 px from 40 px left of and above the picture (so the
        // blur below reaches in from past its edges).
        const int M = 40, cw = (W + 2 * M) / 8 + 1, ch = (Hh + 2 * M) / 8 + 1;
        const size_t nCells = (size_t)cw * ch;
        fogMask.assign(nCells, 0.0f);
        fogTmp.resize(nCells);
        bool any = false;
        for (int j = 0; j < ch; j++)
            for (int i = 0; i < cw; i++)
            {
                int g, n;
                const int sx = ox - M + 4 + i * 8, sy = oy - M + 4 + j * 8;
                if (pk_wide_map_at(sx, sy, &g, &n) && !Explored(g, n)) { fogMask[(size_t)j * cw + i] = 1.0f; any = true; }
            }
        if (!any) return;
        // (Blurred four times over 3 x 3 cells using separable H+V 3-tap passes: identical edge slope, far less work.)
        constexpr float inv3 = 1.0f / 3.0f;
        for (int pass = 0; pass < 4; pass++)
        {
            for (int j = 0; j < ch; j++)
            {
                const float* srcRow = fogMask.data() + (size_t)j * cw;
                float* dstRow = fogTmp.data() + (size_t)j * cw;
                if (cw == 1)
                {
                    dstRow[0] = srcRow[0];
                    continue;
                }
                dstRow[0] = (srcRow[0] + srcRow[0] + srcRow[1]) * inv3;
                for (int i = 1; i < cw - 1; i++)
                    dstRow[i] = (srcRow[i - 1] + srcRow[i] + srcRow[i + 1]) * inv3;
                dstRow[cw - 1] = (srcRow[cw - 2] + srcRow[cw - 1] + srcRow[cw - 1]) * inv3;
            }
            for (int j = 0; j < ch; j++)
            {
                const float* r0 = fogTmp.data() + (size_t)(j > 0 ? j - 1 : 0) * cw;
                const float* r1 = fogTmp.data() + (size_t)j * cw;
                const float* r2 = fogTmp.data() + (size_t)(j + 1 < ch ? j + 1 : ch - 1) * cw;
                float* dstRow = fogMask.data() + (size_t)j * cw;
                for (int i = 0; i < cw; i++)
                    dstRow[i] = (r0[i] + r1[i] + r2[i]) * inv3;
            }
        }
        if (undo) fogBefore.assign(video.begin(), video.end());
        const float* const noiseLut = FogNoiseLut();
        auto smooth = [](float a, float b, float v) { v = std::min(1.0f, std::max(0.0f, (v - a) / (b - a))); return v * v * (3 - 2 * v); };
        for (int y = 0; y < Hh; y++)
            for (int x = 0; x < W; x++)
            {
                const float fx = (x + M - 4) / 8.0f, fy = (y + M - 4) / 8.0f;
                const int ix = std::min(cw - 2, (int)fx), iy = std::min(ch - 2, (int)fy);
                const float tx = fx - ix, ty = fy - iy;
                const float a = fogMask[(size_t)iy * cw + ix], b = fogMask[(size_t)iy * cw + ix + 1], c = fogMask[(size_t)(iy + 1) * cw + ix], d = fogMask[(size_t)(iy + 1) * cw + ix + 1];
                const float k = (a + (b - a) * tx) + ((c + (d - c) * tx) - (a + (b - a) * tx)) * ty;
                if (k <= 0.02f) continue;
                // (Billows: the slope pushed in and out by the noise, so the edge is a row of puffs; anchored to the map.)
                const int wx = camX + ox + x, wy = camY + oy + y;
                const float nz = noiseLut[((size_t)(wy & 255) << 8) | (size_t)(wx & 255)];
                const float alpha = 0.97f * smooth(0.28f, 0.52f, k + (nz - 0.5f) * 1.05f);
                if (alpha <= 0.01f) continue;
                // (Light from the top left: brighter where the noise rises that way, a cool grey in the hollows.)
                const float nz2 = noiseLut[((size_t)((wy + 4) & 255) << 8) | (size_t)((wx + 3) & 255)];
                const float lit = std::min(1.04f, std::max(0.88f, 0.97f + (nz - nz2) * 1.2f));
                const float cr = std::min(255.0f, 236 * lit), cg = std::min(255.0f, 241 * lit), cb = std::min(255.0f, 250 * lit);
                uint32_t& p = buf[(size_t)y * stride + x];
                const float r = (p & 0xFF) * (1 - alpha) + cr * alpha, gg = ((p >> 8) & 0xFF) * (1 - alpha) + cg * alpha, bb = ((p >> 16) & 0xFF) * (1 - alpha) + cb * alpha;
                p = (p & 0xFF000000u) | (uint32_t)bb << 16 | (uint32_t)gg << 8 | (uint32_t)r;
            }
        if (undo)
        {
            fogAfter.assign(video.begin(), video.end());
            fogDrawn = true;
            videoGen++;
        }
        else zoomGen++;
    }
    // FLY ON a legendary: Emerald's, FireRed's and LeafGreen's own object sprites (FireRed and LeafGreen: the three birds,
    // Navel Rock's Lugia and Ho-Oh, Birth Island's Deoxys); Emerald's (the ones its story shows: Southern Island's Latias and Latios,
    // Sky Pillar's Rayquaza, Navel Rock's Lugia and Ho-Oh, Birth Island's Deoxys), two of each one's frames taking turns.
    // Read from the ROM (gObjectEventGraphicsInfoPointers, and the sprite palettes found by their tags); retail Emerald only.
    bool LegendMount(const std::string& which)
    {
        std::vector<uint8_t> px;
        int w = 0, h = 0;
        uint32_t pal[16];
        if (!LegendFrames(which, px, w, h, pal)) return false;
        pk_flight_set_mount(px.data(), w, h, pal);
        return true;
    }
    // Two frames (palette indices, w x h each, one after the other) and the palette (ABGR) of an Emerald legendary.
    uint32_t objGfxTable = 0, objPalTable = 0, objPalCount = 0;   // (the ROM's object graphics and palette tables; 1: not found)
    bool LegendFrames(const std::string& which, std::vector<uint8_t>& px, int& outW, int& outH, uint32_t pal[16])
    {
        const bool emerald = gameCode.rfind("BPE", 0) == 0, kanto = gameCode.rfind("BPR", 0) == 0 || gameCode.rfind("BPG", 0) == 0;
        if (!emerald && !kanto) return false;
        const struct GBA* gba = (const struct GBA*)core->board;
        const uint8_t* rom = (const uint8_t*)gba->memory.rom;
        const size_t size = gba->memory.romSize;
        auto r32 = [&](uint32_t a) -> uint32_t { const size_t o = a - 0x08000000u; return o + 4 <= size ? rom[o] | rom[o + 1] << 8 | rom[o + 2] << 16 | (uint32_t)rom[o + 3] << 24 : 0; };
        auto r16 = [&](uint32_t a) -> uint32_t { const size_t o = a - 0x08000000u; return o + 2 <= size ? (uint32_t)(rom[o] | rom[o + 1] << 8) : 0; };
        auto isRom = [&](uint32_t v) { return v >= 0x08000000u && v - 0x08000000u < size; };
        struct L { const char* name; int gfx, f0, f1; };
        static const L hoenn[] = { { "latias", 187, 0, 4 }, { "latios", 188, 0, 4 }, { "rayquaza", 207, 5, 6 }, { "lugia", 237, 0, 4 }, { "hooh", 238, 0, 4 }, { "deoxys", 232, 0, 4 } };
        // (FireRed and LeafGreen: the Sevii and Seafoam / Power Plant / Mt. Ember birds have one picture each.)
        static const L kantoList[] = { { "zapdos", 136, 0, 0 }, { "moltres", 137, 0, 0 }, { "articuno", 138, 0, 0 }, { "lugia", 144, 0, 4 }, { "hooh", 145, 0, 4 }, { "deoxys", 148, 0, 4 } };
        const L* l = nullptr;
        for (const L& c : hoenn) if (emerald && which == c.name) l = &c;
        for (const L& c : kantoList) if (kanto && which == c.name) l = &c;
        if (!l) return false;
        // (gObjectEventGraphicsInfoPointers: the longest run of pointers to graphics infos, found once per ROM, so every
        // language and revision has its own.)
        auto infoOk = [&](uint32_t i) {
            if (!isRom(i) || r16(i) != 0xFFFF) return false;
            // (Any size in 8s, the ferry's 96 x 40 too; some hold two frames' worth of bytes.)
            const uint32_t w = r16(i + 8), h = r16(i + 0xA), b = r16(i + 6), one = w * h / 2;
            return w >= 8 && h >= 8 && w <= 128 && h <= 128 && !(w % 8) && !(h % 8) && b && !(b % one) && b / one <= 4;
        };
        if (!objGfxTable)
        {
            uint32_t bestN = 0;
            for (size_t o = 0; o + 4 <= size;)
            {
                uint32_t n = 0;
                while (o + 4 * (n + 1) <= size && infoOk(r32(0x08000000u + (uint32_t)(o + 4 * n)))) n++;
                if (n > bestN) { bestN = n; objGfxTable = 0x08000000u + (uint32_t)o; }
                o += 4 * (n ? n : 1);
            }
            if (bestN < 100) objGfxTable = 1;   // (none: don't look again)
        }
        if (objGfxTable < 0x08000000u) return false;
        const uint32_t info = r32(objGfxTable + 4u * (uint32_t)l->gfx);
        if (!isRom(info)) return false;
        const uint32_t tag = r16(info + 2), bytes = r16(info + 6), w = r16(info + 8), h = r16(info + 0xA), images = r32(info + 0x1C);
        if (w > 64 || h > 64 || bytes != w * h / 2 || !isRom(images)) return false;
        // (The palette: the table of {data, tag} pairs the object palettes are loaded from, the longest run of them, found
        // once; LeafGreen has other pairs with the same tags before it. Else the first pair with the tag.)
        if (!objPalTable)
        {
            uint32_t bestN = 0;
            auto pair = [&](size_t o) { const uint32_t a = 0x08000000u + (uint32_t)o; return o + 8 <= size && isRom(r32(a)) && r16(a + 4) >= 0x1100 && r16(a + 4) < 0x1200 && r16(a + 6) == 0; };
            for (size_t o = 0; o + 8 <= size;)
            {
                uint32_t n = 0;
                while (pair(o + 8 * n)) n++;
                if (n > bestN) { bestN = n; objPalTable = 0x08000000u + (uint32_t)o; objPalCount = n; }
                o += n ? 8 * n : 4;
            }
            if (bestN < 8) { objPalTable = 1; objPalCount = 0; }
        }
        uint32_t palData = 0;
        for (uint32_t k = 0; k < objPalCount && !palData; k++)
            if (r16(objPalTable + 8 * k + 4) == tag) palData = r32(objPalTable + 8 * k);
        for (size_t o = 0; o + 16 <= size && !palData; o += 4)
        {
            const uint32_t a = 0x08000000u + (uint32_t)o;
            if (r16(a + 4) == tag && isRom(r32(a)) && isRom(r32(a + 8)) && r16(a + 12) >= 0x1100 && r16(a + 12) < 0x1200) palData = r32(a);
        }
        if (!palData) return false;
        for (int i = 0; i < 16; i++)
        {
            const unsigned c = r16(palData + 2u * (uint32_t)i), rr = c & 31, gg = (c >> 5) & 31, bb = (c >> 10) & 31;
            pal[i] = 0xFF000000u | ((bb << 3 | bb >> 2) << 16) | ((gg << 3 | gg >> 2) << 8) | (rr << 3 | rr >> 2);
        }
        px.assign(2u * w * h, 0);
        const int frames[2] = { l->f0, l->f1 };
        for (int f = 0; f < 2; f++)
        {
            const uint32_t d = r32(images + 8u * (uint32_t)frames[f]);
            if (!isRom(d) || r16(images + 8u * (uint32_t)frames[f] + 4) != bytes) return false;
            for (uint32_t y = 0; y < h; y++)
                for (uint32_t x = 0; x < w; x++)
                {
                    const uint32_t t = (y / 8) * (w / 8) + x / 8;
                    const uint8_t b = rom[d - 0x08000000u + t * 32 + (y % 8) * 4 + (x % 8) / 2];
                    px[(size_t)f * w * h + y * w + x] = (x & 1) ? b >> 4 : b & 15;
                }
        }
        outW = (int)w;
        outH = (int)h;
        return true;
    }
    // BAG's USE, GIVE and TAKE (items_gba.h): the item picked, then the Pokemon (and move) it goes to.
    GbaItems::Items items;
    std::vector<int> bagRowIds;   // (each BAG row's item; 0: a heading)
    int itemPick = 0, itemTarget = -1;
    bool itemGive = false;
    std::vector<GbaItems::Target> itemTargets;
    std::string ItemName(int id) { const std::string n = dex.ItemName(id); return n.empty() ? "Item " + std::to_string(id) : DexTitle(n); }
    void ItemDone(GbaItems::Result r, const std::string& done)
    {
        itemSeenOk = false; // (FullDex's own bag change: no ITEM POPUPS card for it.)
        Toast(r == GbaItems::USED || r == GbaItems::GIVEN || r == GbaItems::TAKEN ? done : std::string(GbaItems::Why(r)), 2500);
        ReadCompanion();
    }
    bool ItemsInput(const MenuIn& in)
    {
        const bool sel = pause.selected >= 0 && pause.selected < (int)pause.items.size();
        const std::string l = sel ? pause.items[pause.selected].label : std::string();
        if (pausePage == P_BAG)
        {
            const int id = sel && pause.selected < (int)bagRowIds.size() ? bagRowIds[pause.selected] : 0;
            if (!id || !(items.CanUse(id) || items.CanGive(id) || items.CanTeach(id)) || comp.inBattle) return false;
            itemPick = id;
            GoPage(P_ITEM, items.CanTeach(id) ? "TEACH" : items.CanUse(id) ? "USE" : "GIVE");
            return true;
        }
        if (pausePage == P_PARTYMON && l == "HATCH")
        {
            if (partyPick < 0 || partyPick >= (int)comp.party.size()) return true;
            const GbaItems::Result r = items.Hatch(partyPick, comp.party[partyPick].personality);
            Toast(GbaItems::Why(r), 2500);
            if (r == GbaItems::HATCHING) { GoPage(P_PARTY, ""); if (partyPick < (int)pause.items.size()) pause.selected = partyPick; }
            return true;
        }
        if (pausePage == P_PARTYMON)   // TAKE ITEM
        {
            if (partyPick < 0 || partyPick >= (int)comp.party.size()) return true;
            int item = 0;
            const GbaItems::Result r = items.Take(items.Slot(partyPick, comp.party[partyPick].personality, comp.party[partyPick].item), item);
            ItemDone(r, ItemName(item) + " PUT IN THE BAG");
            GoPage(P_PARTY, "");
            if (partyPick < (int)pause.items.size()) pause.selected = partyPick;
            return true;
        }
        auto toBag = [&]() {
            GoPage(P_BAG, "");
            for (size_t i = 0; i < bagRowIds.size(); i++) if (bagRowIds[i] == itemPick) { pause.selected = (int)i; break; }
        };
        if (in.back || (in.accept && l == "BACK"))
        {
            if (pausePage == P_ITEMMOVE) GoPage(P_ITEMMON, "");
            else if (pausePage == P_ITEMMON) GoPage(P_ITEM, itemGive ? "GIVE" : "USE");
            else toBag();
            return true;
        }
        if (!in.accept || !sel) return true;
        if (pausePage == P_ITEM && l == "TEACH")
        {
            // (The game's own TM screen: the fade starts now, the party menu once it's black.)
            const GbaItems::Result r = items.TmStart(itemPick);
            if (r != GbaItems::USED) { Toast(GbaItems::Why(r), 2500); return true; }
            tmItem = itemPick;
            tmWait = 0;
            Resume();
            return true;
        }
        if (pausePage == P_ITEM)
        {
            itemGive = l == "GIVE";
            if (!itemGive && GbaItems::IsRepel(itemPick))
            {
                int steps = 0;
                const GbaItems::Result r = items.UseRepel(itemPick, steps);
                ItemDone(r, ItemName(itemPick) + ": " + std::to_string(steps) + " STEPS WITHOUT WILD POKEMON");
                toBag();
                return true;
            }
            GbaItems::Result why = GbaItems::USED;
            itemTargets = items.Targets(itemPick, itemGive, why);
            if (itemTargets.empty()) { Toast(GbaItems::Why(why == GbaItems::USED ? GbaItems::FAILED : why), 2500); return true; }
            GoPage(P_ITEMMON, "");
            return true;
        }
        if (pausePage == P_ITEMMON && l.rfind("T ", 0) == 0)
        {
            itemTarget = std::atoi(l.c_str() + 2);
            if (itemTarget < 0 || itemTarget >= (int)itemTargets.size()) return true;
            const GbaItems::Target& t = itemTargets[itemTarget];
            if (t.verdict != GbaItems::OK) { Toast(t.verdict == GbaItems::EGG ? "AN EGG CAN'T USE OR HOLD THAT" : t.verdict == GbaItems::HOLDS_MAIL ? "TAKE ITS MAIL FIRST" : t.verdict == GbaItems::HOLDS_IT ? "IT'S HOLDING ONE ALREADY" : "IT WON'T HAVE ANY EFFECT", 2500); return true; }
            if (!itemGive && items.PicksMove(itemPick)) { GoPage(P_ITEMMOVE, ""); return true; }
            if (itemGive)
            {
                int was = 0;
                const GbaItems::Result r = items.Give(itemPick, t, was);
                ItemDone(r, ItemName(itemPick) + " GIVEN" + (was ? ", " + ItemName(was) + " PUT IN THE BAG" : std::string()));
            }
            else ItemDone(items.UseOn(itemPick, t, 0), ItemName(itemPick) + " USED");
            toBag();
            return true;
        }
        if (pausePage == P_ITEMMOVE && l.rfind("M ", 0) == 0 && itemTarget >= 0 && itemTarget < (int)itemTargets.size())
        {
            const int m = std::atoi(l.c_str() + 2);
            if (!itemTargets[itemTarget].moves[m]) { Toast("IT WON'T HAVE ANY EFFECT", 2500); return true; }
            ItemDone(items.UseOn(itemPick, itemTargets[itemTarget], m), ItemName(itemPick) + " USED");
            toBag();
            return true;
        }
        return true;
    }
    template <class Page, class Put>
    void ItemsGlass(GbaGlass::Page& g, int n, Page page, Put put)
    {
        using namespace GbaGlass;
        const std::string name = ItemName(itemPick);
        page(pausePage == P_ITEM ? name.c_str() : itemGive ? "GIVE TO" : "USE ON", IC_LOAD);
        const int card = pausePage == P_ITEMMON ? (pause.selected >= 0 && pause.selected < (int)itemTargets.size() ? itemTargets[pause.selected].slot : -1)
                                                : pausePage == P_ITEMMOVE && itemTarget >= 0 && itemTarget < (int)itemTargets.size() ? itemTargets[itemTarget].slot : -1;
        if (card >= 0 && card < (int)comp.party.size()) g.mons.push_back(MonCardFor(card));
        for (int i = 0; i < n; i++)
        {
            const std::string& l = pause.items[i].label;
            if (l == "BACK") continue;
            Item it;
            it.kind = LINK;
            it.icon = IC_LOAD;
            if (l == "USE") { it.label = "Use"; it.desc = GbaItems::IsRepel(itemPick) ? "Wild Pok\xC3\xA9" "mon keep away for a while." : "Use it on a Pok\xC3\xA9" "mon in your party."; }
            else if (l == "GIVE") { it.label = "Give"; it.desc = "Give it to a Pok\xC3\xA9" "mon to hold. What it held goes back in the bag."; }
            else if (l.rfind("T ", 0) == 0)
            {
                const int k = std::atoi(l.c_str() + 2);
                if (k < 0 || k >= (int)itemTargets.size()) continue;
                const GbaItems::Target& t = itemTargets[k];
                it.label = t.slot < (int)comp.party.size() ? MonCardFor(t.slot).name : "Pok\xC3\xA9" "mon";
                it.value = t.verdict == GbaItems::OK ? (itemGive && t.held ? "HOLDS " + ItemName(t.held) : std::string()) :
                           t.verdict == GbaItems::EGG ? "EGG" : t.verdict == GbaItems::HOLDS_MAIL ? "HOLDS MAIL" : t.verdict == GbaItems::HOLDS_IT ? "HOLDS IT" : "NO EFFECT";
                it.disabled = t.verdict != GbaItems::OK;
                if (!g.mons.empty()) it.monCard = 0;
            }
            else if (l.rfind("M ", 0) == 0)
            {
                const int m = std::atoi(l.c_str() + 2);
                const GbaItems::Target* t = itemTarget >= 0 && itemTarget < (int)itemTargets.size() ? &itemTargets[itemTarget] : nullptr;
                const int slot = t ? t->slot : -1;
                const int mv = slot >= 0 && slot < (int)comp.party.size() ? comp.party[slot].moves[m] : 0;
                if (!mv) continue;
                it.label = DexTitle(dex.Move(mv));
                it.value = std::to_string(comp.party[slot].pp[m]) + " PP";
                it.disabled = !t->moves[m];
                if (!g.mons.empty()) it.monCard = 0;
            }
            else continue;
            put(it, i);
        }
    }
    // BOXES (boxes_gba.h): the PC read live; a box Pokemon's card with its level and stats worked out from its experience,
    // IVs, EVs and nature, as the game does when it comes out.
    GbaBoxes::Boxes boxes;
    std::vector<GbaBoxes::Box> boxList;
    int boxPick = -1, boxPickSlot = -1, partyPick = -1;
    std::map<int, GbaDex::Picture> boxPics;
    static int ExpFor(int n, int growth)
    {
        const long long n3 = (long long)n * n * n;
        switch (growth)
        {
        case 1: return (int)(n <= 50 ? n3 * (100 - n) / 50 : n <= 68 ? n3 * (150 - n) / 100 : n <= 98 ? n3 * ((1911 - 10 * n) / 3) / 500 : n3 * (160 - n) / 100);
        case 2: return (int)(n <= 15 ? n3 * ((n + 1) / 3 + 24) / 50 : n <= 36 ? n3 * (n + 14) / 50 : n3 * (n / 2 + 32) / 50);
        case 3: return (int)(6 * n3 / 5 - 15LL * n * n + 100 * n - 140);
        case 4: return (int)(4 * n3 / 5);
        case 5: return (int)(5 * n3 / 4);
        default: return (int)n3;
        }
    }
    GbaCompanion::Mon BoxFilled(GbaCompanion::Mon m)
    {
        const GbaDex::Stats st = dex.Get(m.species);
        int level = 1;
        while (level < 100 && ExpFor(level + 1, st.growth) <= (int)m.exp) level++;
        m.level = level;
        static const int baseOf[6] = { 0, 1, 2, 5, 3, 4 };   // (the card's order from gba_dex.h's)
        for (int k = 0; k < 6; k++)
        {
            const int c0 = (2 * st.base[baseOf[k]] + m.iv[k] + m.ev[k] / 4) * level / 100;
            if (k == 0) { m.stats[0] = dex.Dex(m.species) == 292 ? 1 : c0 + level + 10; continue; }   // (Shedinja: 1)
            int v = c0 + 5;
            const int nat = (int)(m.personality % 25), up = 1 + nat / 5, down = 1 + nat % 5;
            if (up != down) { if (k == up) v = v * 110 / 100; if (k == down) v = v * 90 / 100; }
            m.stats[k] = v;
        }
        m.maxHp = m.hp = m.stats[0];
        return m;
    }
    GbaGlass::MonCard BoxCard(const GbaCompanion::Mon& raw)
    {
        const GbaCompanion::Mon m = BoxFilled(raw);
        auto it = boxPics.find(m.species);
        if (it == boxPics.end()) it = boxPics.emplace(m.species, dex.Front(m.species, false)).first;
        return MonCardOf(m, it->second.Ready() ? &it->second : nullptr);
    }
    const GbaBoxes::Slot* BoxSlot(int b, int slot) const
    {
        if (b < 0 || b >= (int)boxList.size()) return nullptr;
        for (const auto& sl : boxList[b].mons) if (sl.slot == slot) return &sl;
        return nullptr;
    }
    std::string BoxName(int b) const
    {
        if (b < 0 || b >= (int)boxList.size()) return {};
        std::string n = GbaDex::Text((const uint8_t*)boxList[b].name.data(), boxList[b].name.size());
        while (!n.empty() && n.back() == ' ') n.pop_back();
        return n.empty() ? "Box " + std::to_string(b + 1) : DexTitle(n);
    }
    void BoxDone(GbaBoxes::Result r, const char* done)
    {
        Toast(r == GbaBoxes::DONE ? done : GbaBoxes::Why(r), 2500);
        ReadCompanion();
        boxList = boxes.Read();
    }
    // BOXES' pages: A on a box Pokemon for what to do with it; A on a party one (PARTY) to put it away.
    bool BoxesInput(const MenuIn& in)
    {
        const bool sel = pause.selected >= 0 && pause.selected < (int)pause.items.size();
        const std::string l = sel ? pause.items[pause.selected].label : std::string();
        if (pausePage == P_PARTY)
        {
            if (!sel || l == "BACK" || pause.selected >= (int)comp.party.size() || comp.inBattle) return false;
            partyPick = pause.selected;
            GoPage(P_PARTYMON, "TAKE ITEM");
            if (pause.items.size() <= 1) { GoPage(P_PARTY, ""); pause.selected = partyPick; }
            return true;
        }
        if (pausePage == P_BOXES)
        {
            if (in.accept && l.rfind("B ", 0) == 0)
            {
                std::sscanf(l.c_str(), "B %d %d", &boxPick, &boxPickSlot);
                GoPage(P_BOXMON, "");
                return true;
            }
            return false;   // (BACK and B: the companion's own)
        }
        if (in.back || (in.accept && l == "BACK"))
        {
            if (pausePage == P_BOXMON) GoPage(P_BOXES, ("B " + std::to_string(boxPick) + " " + std::to_string(boxPickSlot)).c_str());
            else GoPage(P_PARTY, "");
            if (pausePage == P_PARTY && partyPick >= 0 && partyPick < (int)pause.items.size()) pause.selected = partyPick;
            return true;
        }
        if (!in.accept || !sel) return true;
        if (pausePage == P_PARTYMON && l == "DEPOSIT" && partyPick >= 0 && partyPick < (int)comp.party.size())
        {
            if (boxList.empty()) boxList = boxes.Read();
            const int box = boxes.CurrentBox();
            BoxDone(boxes.Deposit(partyPick, comp.party[partyPick].personality, box), "PUT IN THE BOX");
            GoPage(P_PARTY, "");
            return true;
        }
        const GbaBoxes::Slot* bs = BoxSlot(boxPick, boxPickSlot);
        if (pausePage == P_BOXMON && bs)
        {
            const uint32_t pers = bs->mon.personality;
            if (l == "WITHDRAW") BoxDone(boxes.Withdraw(boxPick, boxPickSlot, pers), "TAKEN INTO YOUR PARTY");
            else if (l.rfind("SWAP ", 0) == 0)
            {
                const int ps = std::atoi(l.c_str() + 5);
                if (ps >= 0 && ps < (int)comp.party.size()) BoxDone(boxes.Swap(boxPick, boxPickSlot, pers, ps, comp.party[ps].personality), "SWAPPED");
            }
            GoPage(P_BOXES, "");
        }
        return true;
    }
    template <class Page, class Put>
    void BoxesGlass(GbaGlass::Page& g, int n, Page page, Put put)
    {
        using namespace GbaGlass;
        if (pausePage == P_BOXES)
        {
            page("BOXES", IC_LOAD);
            // (The chosen row's Pokemon in the preview, its card worked out as it would come out of the box.)
            for (int i = 0; i < n; i++)
            {
                const std::string& l = pause.items[i].label;
                Item it;
                if (l.rfind("#BOX ", 0) == 0)
                {
                    const int b = std::atoi(l.c_str() + 5);
                    it.label = BoxName(b);
                    it.kind = SECTION;
                    it.icon = IC_LOAD;
                    put(it, -1);
                    continue;
                }
                if (l.rfind("B ", 0) != 0) { if (l != "BACK") { it.label = l; it.info = true; put(it, i); } continue; }
                int b = 0, slot = 0;
                std::sscanf(l.c_str(), "B %d %d", &b, &slot);
                const GbaBoxes::Slot* bs = BoxSlot(b, slot);
                if (!bs) continue;
                const GbaCompanion::Mon m = BoxFilled(bs->mon);
                std::string nick = GbaDex::Text((const uint8_t*)m.nickname.data(), m.nickname.size());
                while (!nick.empty() && nick.back() == ' ') nick.pop_back();
                it.label = m.egg ? std::string("Egg") : DexTitle(nick.empty() ? dex.Name(m.species) : nick);
                it.value = m.egg ? "EGG" : "LV " + std::to_string(m.level);
                it.kind = LINK;
                if (i == pause.selected) { g.mons.push_back(BoxCard(bs->mon)); it.monCard = (int)g.mons.size() - 1; }
                put(it, i);
            }
            return;
        }
        const bool boxMon = pausePage == P_BOXMON;
        page(boxMon ? "BOX POKEMON" : "PARTY POKEMON", boxMon ? IC_LOAD : IC_PEOPLE);
        const GbaBoxes::Slot* bs = BoxSlot(boxPick, boxPickSlot);
        if (boxMon && bs) g.mons.push_back(BoxCard(bs->mon));
        else if (!boxMon && partyPick >= 0 && partyPick < (int)comp.party.size()) g.mons.push_back(MonCardFor(partyPick));
        for (int i = 0; i < n; i++)
        {
            const std::string& l = pause.items[i].label;
            if (l == "BACK") continue;
            Item it;
            it.kind = LINK;
            if (l == "WITHDRAW") { it.label = "Take into your party"; it.icon = IC_PEOPLE; }
            else if (l == "HATCH") { it.label = "Hatch on your next step"; it.icon = IC_POKEBALL; it.desc = "The game's own hatch, on the field: \"Huh?\", the hatch scene and its name."; }
            else if (l == "TAKE ITEM") { it.label = "Take its " + (partyPick >= 0 && partyPick < (int)comp.party.size() ? DexTitle(dex.ItemName(comp.party[partyPick].item)) : std::string("item")); it.icon = IC_LOAD; }
            else if (l == "DEPOSIT")
            {
                // (Into the box the PC is on; a box whose name can't be read, by its number.)
                if (boxList.empty()) boxList = boxes.Read();
                const int cur = boxes.CurrentBox();
                const std::string bn = BoxName(cur);
                it.label = "Put in " + (!bn.empty() ? bn : "Box " + std::to_string(std::max(cur, 0) + 1));
                it.icon = IC_LOAD;
            }
            else if (l.rfind("SWAP ", 0) == 0)
            {
                const int ps = std::atoi(l.c_str() + 5);
                it.label = "Swap with " + (ps < (int)comp.party.size() ? MonCardFor(ps).name : std::string("?"));
                it.icon = IC_FAST;
            }
            else if (l.rfind("ADVICE ", 0) == 0)
            {
                // (MOVE ADVICE: one of its next moves, or a TM in the bag, and whether to learn it.)
                const size_t k = (size_t)std::atoi(l.c_str() + 7);
                if (k >= adviceRows.size()) continue;
                it.label = adviceRows[k].label; it.value = adviceRows[k].value; it.sub = adviceRows[k].sub;
                it.kind = PLAIN; it.info = true; it.icon = IC_INFO;
                g.tall = true; // (a line under each: why)
            }
            else continue;
            // (Its card beside each row, headed by its name rather than the row's.)
            if (!g.mons.empty()) { it.monCard = 0; it.cardName = g.mons[0].name; }
            put(it, i);
        }
    }
    // FLY ON > ANY POKEMON: the National Pokedex number picked (Charizard to begin with).
    int FlyMonChosen() const { const int n = std::atoi(set.Get("fly_on_mon").c_str()); return n >= 1 && n <= 493 ? n : 6; }
    // A Pokemon's name by National Pokedex number: the game's own up to #386, then the Sinnoh ones'.
    // The Pokedex read from the ROM, once; a game with the Fairy type (a hack with the newer Pokemon) takes the type
    // chart that has it.
    void LoadDex()
    {
        if (dexTried) return;
        dexTried = true;
        dex.Load(dexRom);
        CompanionTypes::fairy = dex.Ready() && dex.Fairy();
        if (CompanionTypes::fairy) CompanionTypes::romChart = CompanionTypes::ModernChart();
        else CompanionTypes::romChart.clear();
    }
    std::string MonName(int national)
    {
        // (A hack's own Pokemon past Deoxys by its own names; these games' none, so the fourth generation's.)
        LoadDex();
        const std::string n = dex.Ready() ? dex.Name(dex.Species(national)) : std::string();
        if (n.empty() && national > 386) return SinnohNames::Name(national);
        return n.empty() ? std::string() : DexTitle(n);
    }
    // FLY ON's preview: the Pokemon as it will carry you (HeartGold's sprite facing you, or Emerald's own), ARGB; kept.
    struct MountPic { std::vector<uint32_t> px; int w = 0, h = 0; bool emerald = false; };
    std::map<int, MountPic> mountPics;
    const MountPic& MountPicture(int national)
    {
        auto it = mountPics.find(national);
        if (it != mountPics.end()) return it->second;
        MountPic m;
        uint8_t frames[6 * 512], pal[32];
        auto argb = [](unsigned c) { const unsigned r = c & 31, g = (c >> 5) & 31, b = (c >> 10) & 31; return 0xFF000000u | (r << 3 | r >> 2) << 16 | (g << 3 | g >> 2) << 8 | (b << 3 | b >> 2); };
        if (followState == 2 && follow && follow->Mon(national, false, frames, pal))
        {
            m.w = m.h = 32;
            m.px.assign(32 * 32, 0);
            for (int y = 0; y < 32; y++)
                for (int x = 0; x < 32; x++)
                {
                    const uint8_t b = frames[((y / 8) * 4 + x / 8) * 32 + (y % 8) * 4 + (x % 8) / 2], i = (x & 1) ? b >> 4 : b & 15;
                    if (i) m.px[y * 32 + x] = argb(pal[i * 2] | pal[i * 2 + 1] << 8);
                }
        }
        else
        {
            // (As the mount: Emerald's own legendary, else the party icon, else FireRed and LeafGreen's legendary.)
            const char* legend = LegendFor(national);
            const bool kanto = gameCode.rfind("BPR", 0) == 0 || gameCode.rfind("BPG", 0) == 0;
            std::vector<uint8_t> px;
            uint32_t abgr[16];
            bool got = legend && !kanto && LegendFrames(legend, px, m.w, m.h, abgr);
            if (!got && IconMount(national, &px, abgr)) { got = true; m.w = m.h = 32; px.resize(32 * 32); }
            if (!got && legend) got = LegendFrames(legend, px, m.w, m.h, abgr);
            if (got)
            {
                m.emerald = true;
                m.px.assign((size_t)m.w * m.h, 0);
                for (size_t i = 0; i < m.px.size(); i++)
                    if (px[i] & 15) { const uint32_t c = abgr[px[i] & 15]; m.px[i] = 0xFF000000u | (c & 0xFF) << 16 | (c & 0xFF00) | (c >> 16 & 0xFF); }
            }
        }
        if (followState != 1) return mountPics[national] = m;   // (not kept while HeartGold is still being looked for)
        static MountPic none;
        none = m;
        return none;
    }
    std::string FlyOnLabel()
    {
        const std::string on = set.Get("fly_on");
        if (on == "any")
        {
            const std::string name = MonName(FlyMonChosen());
            return name.empty() ? std::string("#") + std::to_string(FlyMonChosen()) : name;
        }
        for (const Setting& st : SettingsList())
            if (!strcmp(st.key, "fly_on"))
                for (const auto& o : st.values) if (o.first == on) return DexTitle(o.second);
        return "Bird";
    }
    // A Pokemon's party icon from the game's own ROM as a mount: 32 x 32, two frames, facing west as most Gen 3 icons do.
    // gMonIconTable, gMonIconPaletteIndices and gMonIconPaletteTable sit one after another in every GBA game: the palette
    // table found by its tags (56000 on), the indices just before it, the icon pointers before those. Found once per ROM.
    uint32_t iconTable = 0, iconIdx = 0, iconPals = 0;
    int iconCount = 0, iconPalCount = 0;
    bool IconMount(int national, std::vector<uint8_t>* outPx = nullptr, uint32_t* outPal = nullptr)
    {
        const struct GBA* gba = (const struct GBA*)core->board;
        const uint8_t* rom = (const uint8_t*)gba->memory.rom;
        const size_t size = gba->memory.romSize;
        auto r32 = [&](uint32_t a) -> uint32_t { const size_t o = a - 0x08000000u; return o + 4 <= size ? rom[o] | rom[o + 1] << 8 | rom[o + 2] << 16 | (uint32_t)rom[o + 3] << 24 : 0; };
        auto r16 = [&](uint32_t a) -> uint32_t { const size_t o = a - 0x08000000u; return o + 2 <= size ? (uint32_t)(rom[o] | rom[o + 1] << 8) : 0; };
        auto isRom = [&](uint32_t v) { return v >= 0x08000000u && v - 0x08000000u + 0x400 <= size; };
        if (!iconTable)
        {
            iconTable = 1;
            for (size_t o = 0; o + 24 <= size; o += 4)
            {
                const uint32_t a = 0x08000000u + (uint32_t)o;
                if (r16(a + 4) != 56000 || r16(a + 12) != 56001 || r16(a + 20) != 56002 || !isRom(r32(a)) || !isRom(r32(a + 8))) continue;
                int np = 0;
                while (np < 16 && r16(a + 8u * (uint32_t)np + 4) == 56000u + (uint32_t)np) np++;
                size_t k = o;
                while (k > 0 && rom[k - 1] < np) k--;
                size_t j = k & ~(size_t)3;
                int n = 0;
                while (j >= 4 && isRom(r32(0x08000000u + (uint32_t)(j - 4)))) { j -= 4; n++; }
                const int idx = (int)(o - k);
                if (n < 300 || idx < 300) continue;
                iconTable = 0x08000000u + (uint32_t)j; iconIdx = 0x08000000u + (uint32_t)k; iconPals = a;
                iconCount = std::min(n, idx); iconPalCount = np;
                break;
            }
        }
        if (iconTable < 0x08000000u || national <= 0) return false;
        // (The game's own species number for the National Pokedex one.)
        LoadDex();
        int sp = 0;
        if (dex.Ready()) { for (int i = 1; i < std::min(dex.count + 1, iconCount) && !sp; i++) if (dex.Dex(i) == national) sp = i; }
        else if (national <= 251) sp = national;
        if (sp <= 0 || sp >= iconCount) return false;
        const uint32_t gfx = r32(iconTable + 4u * (uint32_t)sp);
        const int p = rom[iconIdx - 0x08000000u + (uint32_t)sp];
        if (!isRom(gfx) || p >= iconPalCount) return false;
        const uint32_t palData = r32(iconPals + 8u * (uint32_t)p);
        if (!isRom(palData)) return false;
        uint32_t pal[16];
        for (int i = 0; i < 16; i++)
        {
            const unsigned c = r16(palData + 2u * (uint32_t)i), rr = c & 31, gg = (c >> 5) & 31, bb = (c >> 10) & 31;
            pal[i] = 0xFF000000u | ((bb << 3 | bb >> 2) << 16) | ((gg << 3 | gg >> 2) << 8) | (rr << 3 | rr >> 2);
        }
        std::vector<uint8_t> px(2 * 32 * 32, 0);
        bool any = false;
        for (int f = 0; f < 2; f++)
            for (int y = 0; y < 32; y++)
                for (int x = 0; x < 32; x++)
                {
                    const uint8_t b = rom[gfx - 0x08000000u + (uint32_t)(f * 0x200 + ((y / 8) * 4 + x / 8) * 32 + (y % 8) * 4 + (x % 8) / 2)];
                    px[(size_t)f * 1024 + y * 32 + x] = (x & 1) ? b >> 4 : b & 15;
                    any = any || px[(size_t)f * 1024 + y * 32 + x];
                }
        if (!any) return false;
        if (outPx) { *outPx = px; memcpy(outPal, pal, sizeof pal); return true; }   // (a preview: not the mount)
        pk_flight_set_mount(px.data(), 32, 32, pal);
        return true;
    }
    // FLY ON's named legendaries, by National Pokedex number (0: not one).
    static int LegendNational(const std::string& on)
    {
        static const std::pair<const char*, int> l[] = { { "latias", 380 }, { "latios", 381 }, { "rayquaza", 384 }, { "lugia", 249 }, { "hooh", 250 }, { "deoxys", 386 }, { "articuno", 144 }, { "zapdos", 145 }, { "moltres", 146 } };
        for (const auto& x : l) if (on == x.first) return x.second;
        return 0;
    }
    // Emerald's own sprite for the Pokemon HeartGold has none of (the very big ones), by National Pokedex number.
    static const char* LegendFor(int national)
    {
        switch (national) { case 249: return "lugia"; case 250: return "hooh"; case 384: return "rayquaza"; case 380: return "latias"; case 381: return "latios"; case 386: return "deoxys"; case 144: return "articuno"; case 145: return "zapdos"; case 146: return "moltres"; default: return nullptr; }
    }
    // The Pokemon the list offers: those with a sprite in HeartGold / SoulSilver (all of them while it's still being looked
    // for), and Emerald's legendaries.
    std::vector<char> hgssHas;
    std::vector<int> FlyMonList()
    {
        LoadDex();
        std::vector<int> out;
        if (followState == 2 && follow && hgssHas.empty())
        {
            hgssHas.assign(494, 0);
            uint8_t frames[6 * 512], pal[32];
            for (int nat = 1; nat <= 493; nat++) hgssHas[nat] = follow->Mon(nat, false, frames, pal) ? 1 : 0;
        }
        for (int nat = 1; nat <= 493; nat++)
            if ((hgssHas.empty() ? followState != 3 : hgssHas[nat] != 0) || nat <= 386) out.push_back(nat);   // (up to Deoxys: the game's own party icon at least)
        return out;
    }
    // A Pokemon to fly on, by National Pokedex number: HeartGold's sprite, else Emerald's own for its legendaries.
    bool MonMount(int national, bool shiny)
    {
        uint8_t frames[6 * 512], pal[32];
        if (followState == 2 && follow && national > 0 && follow->Mon(national, shiny, frames, pal))
        {
            // (The west-facing frames, 4 and 5, from 4bpp tiles in 1D order to a palette index a pixel.)
            uint8_t px[2][32 * 32];
            for (int f = 0; f < 2; f++)
                for (int y = 0; y < 32; y++)
                    for (int x = 0; x < 32; x++)
                    {
                        const uint8_t b = frames[(4 + f) * 512 + ((y / 8) * 4 + x / 8) * 32 + (y % 8) * 4 + (x % 8) / 2];
                        px[f][y * 32 + x] = (x & 1) ? b >> 4 : b & 15;
                    }
            uint32_t abgr[16];
            for (int i = 0; i < 16; i++)
            {
                const unsigned c = pal[i * 2] | pal[i * 2 + 1] << 8;
                const unsigned r = c & 31, g = (c >> 5) & 31, b = (c >> 10) & 31;
                abgr[i] = 0xFF000000u | ((b << 3 | b >> 2) << 16) | ((g << 3 | g >> 2) << 8) | (r << 3 | r >> 2);
            }
            pk_flight_set_mount(&px[0][0], 32, 32, abgr);
            return true;
        }
        // (Without HeartGold / SoulSilver: Emerald's own legendaries, which face sideways; then the game's party icon,
        // which faces west; FireRed and LeafGreen's legendaries face only the front, so they come last.)
        const char* legend = LegendFor(national);
        const bool kanto = gameCode.rfind("BPR", 0) == 0 || gameCode.rfind("BPG", 0) == 0;
        if (legend && !kanto && LegendMount(legend)) return true;
        if (IconMount(national)) return true;
        return legend && LegendMount(legend);
    }
    // FLY ON: the vehicle word (PokeDaisy's vehicles from 1, PK_FLIGHT_MOUNT a Pokemon), the Pokemon in party slot [slot]
    // from HeartGold / SoulSilver's sprites. Before each take-off.
    void FlightMount(int slot)
    {
        if (!flightRec) return;
        const std::string on = set.Get("fly_on");
        uint32_t v = on == "balloon" ? 1 : on == "helicopter" ? 2 : on == "zeppelin" ? 3 : on == "plane" ? 4 : 0;
        if (on == "pokemon" || on == "any")
        {
            if (followState == 0) FollowFind();
            int national = 0;
            bool shiny = false;
            if (on == "any") national = FlyMonChosen();
            else if (compConfig && slot >= 0)
            {
                uint8_t m[100];
                for (int i = 0; i < compConfig->monSize; i++) m[i] = (uint8_t)core->busRead8(core, compConfig->party + (uint32_t)(slot * compConfig->monSize + i));
                GbaCompanion::Mon mon;
                if (GbaCompanion::DecodeMon(m, mon, *compConfig) && !mon.egg && mon.species)
                {
                    LoadDex();
                    national = dex.Ready() ? dex.Dex(mon.species) : (mon.species <= 251 ? mon.species : 0);
                    shiny = ((mon.otId >> 16) ^ (mon.otId & 0xFFFF) ^ (mon.personality >> 16) ^ (mon.personality & 0xFFFF)) < 8;
                }
            }
            if (national > 0 && MonMount(national, shiny)) v = PK_FLIGHT_MOUNT;
            else
            {
                pk_flight_set_mount(nullptr, 0, 0, nullptr);
                Toast(followState == 3 && !LegendFor(national) ? "NO HEARTGOLD OR SOULSILVER IN THE ROMS FOLDER: FLYING ON THE BIRD" : "NO SPRITE FOR THIS POKEMON: FLYING ON THE BIRD", 3000);
            }
        }
        if (const int nat = LegendNational(on))
        {
            // (HeartGold / SoulSilver's sprite first, which faces the way it flies; else the game's own, which in FireRed
            // and LeafGreen only faces the front.)
            if (followState == 0) FollowFind();
            if (MonMount(nat, false)) v = PK_FLIGHT_MOUNT;
            else Toast("THIS ONE ISN'T IN THIS GAME: FLYING ON THE BIRD", 3000);
        }
        uint32_t w[PK_FLIGHT_WORDS];
        memcpy(w, flightRec->words, sizeof(w));
        w[PK_FLIGHT_VEHICLE] = v;
        pk_flight_configure(w, PK_FLIGHT_WORDS);
    }
    // After every frame: the flight's next step (the game's keys: the D-pad, A, B), then its shadow, clouds and bird
    // into the picture (the widescreen sides' clouds too).
    void FlightFrame()
    {
        if (!flightRec) return;
        pk_flight_tick(core);
        const int e = std::max(0, wideExtra);
        const bool view = FlightView();   // (ZoomFrame draws the picture through WIDE, its clouds over all of it)
        pk_flight_draw(video.data() + e, GbaW, GbaH, MaxW, view ? 0 : 1);
        if (e > 0 && !view)
        {
            PkFlightClouds c;
            pk_flight_clouds_plan(&c, -e, 0, GbaW, GbaH);
            pk_flight_clouds_margins(&c, video.data(), GbaW + 2 * e, GbaH);
        }
    }
    // (Tests: fly-test.txt beside the program, lines "go GAMEFRAME TOWN-INDEX" and "page GAMEFRAME"; what FLY offered
    // and did goes to fly-log.txt.)
    void FlyTest()
    {
        static int state = -1;
        static char itAct[8] = {};
        static int goAt = -1, goIndex = 0, pageAt = -1, freeAt = -1, monPageAt = -1, boxPageAt = -1, boxSwapAt = -1, depositAt = -1, itemAt = -1, bagPageAt = -1, itId = 0, itSlot = 0, bxB = 0, bxS = 0, bxP = 0, traceFrom = -1, traceTo = -1, foeAt = -1, foeDone = -1, legendAt = -1;
        if (state < 0)
        {
            state = 0;
            if (FILE* f = fopen("fly-test.txt", "r"))
            {
                flyTesting = true;
                char w[16]; int a = 0, b = 0;
                while (fscanf(f, "%15s %d", w, &a) == 2)
                {
                    if (!strcmp(w, "go") && fscanf(f, "%d", &b) == 1) { goAt = a; goIndex = b; }
                    else if (!strcmp(w, "page")) pageAt = a;
                    else if (!strcmp(w, "free")) freeAt = a;
                    else if (!strcmp(w, "monpage")) monPageAt = a;
                    else if (!strcmp(w, "boxpage")) boxPageAt = a;
                    else if (!strcmp(w, "item") && fscanf(f, "%7s %d %d", itAct, &itId, &itSlot) == 3) itemAt = a;
                    else if (!strcmp(w, "bagpage")) bagPageAt = a;
                    else if (!strcmp(w, "boxswap") && fscanf(f, "%d %d %d", &bxB, &bxS, &bxP) == 3) boxSwapAt = a;
                    else if (!strcmp(w, "deposit") && fscanf(f, "%d", &bxP) == 1) depositAt = a;
                    else if (!strcmp(w, "trace") && fscanf(f, "%d", &b) == 1) { traceFrom = a; traceTo = b; }
                    else if (!strcmp(w, "foecopy")) foeAt = a;
                    else if (!strcmp(w, "legends")) legendAt = a;
                }
                fclose(f);
            }
        }
        const long long gf = (long long)gameFrames;
        if (gf == freeAt) { flyStage = 10; flyWait = 0; flyHgssWait = 0; }
        // (legends F: every legendary mount this game has, its two frames side by side, written to legend-NAME.bmp.)
        if (gf == legendAt)
            for (const char* n : { "latias", "latios", "rayquaza", "lugia", "hooh", "deoxys", "articuno", "zapdos", "moltres" })
            {
                std::vector<uint8_t> px;
                int w = 0, h = 0;
                uint32_t pal[16];
                const bool ok = LegendFrames(n, px, w, h, pal);
                if (FILE* l = fopen("fly-log.txt", "a")) { fprintf(l, "legend %s %d %dx%d table %08x\n", n, (int)ok, w, h, objGfxTable); fclose(l); }
                if (!ok) continue;
                const int W = w * 2, rowBytes = (W * 3 + 3) & ~3;
                std::vector<uint8_t> bmp(54 + (size_t)rowBytes * h, 0);
                auto put32 = [&](size_t o, uint32_t v) { for (int k = 0; k < 4; k++) bmp[o + k] = (uint8_t)(v >> (8 * k)); };
                bmp[0] = 'B'; bmp[1] = 'M'; put32(2, (uint32_t)bmp.size()); put32(10, 54); put32(14, 40); put32(18, (uint32_t)W); put32(22, (uint32_t)h);
                bmp[26] = 1; bmp[28] = 24;
                for (int y = 0; y < h; y++)
                    for (int x = 0; x < W; x++)
                    {
                        const int f = x / w, i = px[(size_t)f * w * h + (size_t)y * w + (x % w)];
                        const uint32_t c = i ? pal[i] : 0xFF808080u;
                        uint8_t* d = &bmp[54 + (size_t)(h - 1 - y) * rowBytes + (size_t)x * 3];
                        d[0] = (uint8_t)(c >> 16); d[1] = (uint8_t)(c >> 8); d[2] = (uint8_t)c;
                    }
                if (FILE* b = fopen((std::string("legend-") + n + ".bmp").c_str(), "wb")) { fwrite(bmp.data(), 1, bmp.size(), b); fclose(b); }
            }
        // (foecopy F: from frame F, in the first wild battle, your first two Pokemon copied into the foe's party slots 2
        // and 3, the second at 1 HP, so its team reads as a trainer's; BATTLE INFO opened a second later, its rows logged.)
        if (foeAt >= 0 && foeDone < 0 && gf >= foeAt && gf % 30 == 0 && compConfig)
        {
            ReadCompanion();
            if (comp.inBattle && comp.foeParty.size() == 1 && comp.party.size() >= 2)
                for (int d : { 600, -600, 608 })
                {
                    const uint32_t at = compConfig->party + (uint32_t)d;
                    if (core->busRead32(core, at) != comp.foe.personality) continue;
                    for (int i = 0; i < 200; i++) core->busWrite8(core, at + 100 + (uint32_t)i, (uint8_t)core->busRead8(core, compConfig->party + (uint32_t)i));
                    core->busWrite16(core, at + 200 + 86, 1);
                    foeDone = (int)gf;
                    if (FILE* l = fopen("fly-log.txt", "a")) { fprintf(l, "foecopy frame %d at %08x (party %+d)\n", (int)gf, at, d); fclose(l); }
                    break;
                }
        }
        if (foeDone >= 0 && gf == foeDone + 60)
        {
            OpenPause();
            ReadCompanion();
            GoPage(P_BATTLE, "");
            pause.selected = std::max(0, (int)pause.items.size() - 2);   // (scrolled to the team, at the end)
            if (FILE* l = fopen("fly-log.txt", "a"))
            {
                for (const auto& r : BattleRows()) fprintf(l, "row %s | %s\n", r.first.c_str(), r.second.c_str());
                fclose(l);
            }
        }
        if (gf == itemAt || gf == bagPageAt)
        {
            ReadCompanion();
            if (FILE* l = fopen("fly-log.txt", "a"))
            {
                fprintf(l, "items frame %d supported %d party %d:", (int)gf, (int)items.Supported(), (int)comp.party.size());
                for (const auto& m : comp.party) fprintf(l, " %d(item %d hp %d/%d)", m.species, m.item, m.hp, m.maxHp);
                fprintf(l, "\n");
                if (gf == itemAt)
                {
                    int r = -1, extra = 0;
                    GbaItems::Result why = GbaItems::USED;
                    if (!strcmp(itAct, "repel")) r = (int)items.UseRepel(itId, extra);
                    else if (!strcmp(itAct, "teach")) { r = (int)items.TmStart(itId); if (r == (int)GbaItems::USED) { tmItem = itId; tmWait = 0; } }
                    else if (!strcmp(itAct, "take") && itSlot < (int)comp.party.size()) r = (int)items.Take(items.Slot(itSlot, comp.party[itSlot].personality, comp.party[itSlot].item), extra);
                    else
                    {
                        auto t = items.Targets(itId, !strcmp(itAct, "give"), why);
                        fprintf(l, "targets %d why %d:", (int)t.size(), (int)why);
                        for (const auto& x : t) fprintf(l, " [%d v%d held %d mv %d%d%d%d]", x.slot, (int)x.verdict, x.held, x.moves[0], x.moves[1], x.moves[2], x.moves[3]);
                        fprintf(l, "\n");
                        if (itSlot < (int)t.size()) r = !strcmp(itAct, "give") ? (int)items.Give(itId, t[itSlot], extra) : (int)items.UseOn(itId, t[itSlot], 0);
                    }
                    fprintf(l, "item %s %d slot %d: result %d extra %d\n", itAct, itId, itSlot, r, extra);
                    ReadCompanion();
                    fprintf(l, "after:");
                    for (const auto& m : comp.party) fprintf(l, " %d(item %d)", m.species, m.item);
                    fprintf(l, "\n");
                }
                fclose(l);
            }
            if (gf == bagPageAt) { OpenPause(); GoPage(P_BAG, ""); }
        }
        if (gf == boxPageAt || gf == boxSwapAt || gf == depositAt)
        {
            ReadCompanion();
            boxList = boxes.Read();
            if (FILE* l = fopen("fly-log.txt", "a"))
            {
                fprintf(l, "boxes frame %d supported %d current %d party %d:", (int)gf, (int)boxes.Supported(), boxes.CurrentBox(), (int)comp.party.size());
                for (int b = 0; b < (int)boxList.size(); b++) if (!boxList[b].mons.empty()) fprintf(l, " box%d=%d", b, (int)boxList[b].mons.size());
                fprintf(l, "\n");
                if (gf == boxSwapAt)
                {
                    const GbaBoxes::Slot* bs = BoxSlot(bxB, bxS);
                    const int r = bs && bxP < (int)comp.party.size() ? (int)boxes.Swap(bxB, bxS, bs->mon.personality, bxP, comp.party[bxP].personality) : -1;
                    fprintf(l, "swap box %d slot %d party %d: %d\n", bxB, bxS, bxP, r);
                }
                if (gf == depositAt)
                {
                    const int r = bxP < (int)comp.party.size() ? (int)boxes.Deposit(bxP, comp.party[bxP].personality, boxes.CurrentBox()) : -1;
                    fprintf(l, "deposit party %d: %d\n", bxP, r);
                }
                fclose(l);
            }
            if (gf == boxPageAt) { OpenPause(); GoPage(P_BOXES, ""); if (pause.items.size() > 2) pause.selected = 1; }
        }
        if (gf == monPageAt) { OpenPause(); if (followState == 0) FollowFind(); flyT = fly.Now(); GoPage(P_FLYMON, ("MON " + std::to_string(FlyMonChosen())).c_str()); }
        if (FILE* l = gf >= traceFrom && gf <= traceTo ? fopen("fly-log.txt", "a") : nullptr)
        {
            char g[256] = {}, info[256] = {};
            pk_wide_flight_debug(g, sizeof g);
            pk_flight_info(core, info, sizeof info);
            const char* at = strstr(info, " at ");
            fprintf(l, "trace %d | %s |%.12s\n", (int)gf, g, at ? at : "");
            fclose(l);
        }
        if (FILE* l = flightRec && pk_flight_state() != PK_FLIGHT_IDLE && gf % 30 == 0 ? fopen("fly-log.txt", "a") : nullptr)
        {
            char info[256] = {};
            pk_flight_info(core, info, sizeof info);
            fprintf(l, "flight frame %d state %d | %s\n", (int)gf, pk_flight_state(), info);
            fclose(l);
        }
        if (gf != goAt && gf != pageAt) return;
        LoadDex();
        flyT = fly.Now();
        if (FILE* l = fopen("fly-log.txt", "a"))
        {
            fprintf(l, "frame %d table %s flight %s result %d slot %d towns", (int)gf, fly.Name(), flightRec ? flightRec->name : "-", (int)flyT.result, flyT.slot);
            for (int t : flyT.towns) fprintf(l, " %d:%s", t, dex.MapsecName(t).c_str());
            fprintf(l, "\n");
            fclose(l);
        }
        if (gf == goAt && flyT.result == GbaFly::OK && goIndex < (int)flyT.towns.size())
        {
            flySec = flyT.towns[goIndex];
            flyStage = 1;
            flyWait = 0;
        }
        if (gf == pageAt && flyT.result == GbaFly::OK) { OpenPause(); GoPage(P_FLY, ""); }
    }
    std::unique_ptr<HgssFollow::Source> follow;
    std::thread followFind;
    std::atomic<int> followState{ 0 }; // 0 not looked for, 1 looking, 2 found, 3 none
    int followSpecies = -1, followTick = 0;
    bool followShiny = false, followShown = false, followToldNone = false;
    void FollowFind()
    {
        followState = 1;
        const std::string dir = roms;
        followFind = std::thread([this, dir] {
            namespace fs = std::filesystem;
            std::error_code ec;
            auto src = std::make_unique<HgssFollow::Source>();
            bool ok = false;
            // (The GBA games' folder, and the one it is in: the launcher keeps the DS games there.)
            for (const fs::path& top : { fs::path(dir), fs::path(dir).parent_path() })
            {
                ec.clear();
                for (auto it = fs::recursive_directory_iterator(top, fs::directory_options::skip_permission_denied, ec);
                     !ok && !ec && it != fs::recursive_directory_iterator(); it.increment(ec))
                {
                    if (it.depth() > 2) { it.disable_recursion_pending(); continue; }
                    std::string ext = it->path().extension().string();
                    for (char& c : ext) c = (char)tolower((unsigned char)c);
                    if (ext == ".nds" && it->is_regular_file(ec))
                    {
                        ok = src->Open(it->path().string());
                        if (getenv("GBAW_FOLLOW_LOG"))
                            if (FILE* flog = fopen(getenv("GBAW_FOLLOW_LOG"), "a")) { fprintf(flog, "  %s: %s\n", it->path().string().c_str(), ok ? "HeartGold or SoulSilver" : "no"); fclose(flog); }
                    }
                }
                if (getenv("GBAW_FOLLOW_LOG"))
                    if (FILE* flog = fopen(getenv("GBAW_FOLLOW_LOG"), "a")) { fprintf(flog, "  folder %s (%s)\n", top.string().c_str(), ec ? ec.message().c_str() : "ok"); fclose(flog); }
                if (ok) break;
            }
            if (ok) follow = std::move(src);
            followState = ok ? 2 : 3;
            if (getenv("GBAW_FOLLOW_LOG"))
                if (FILE* flog = fopen(getenv("GBAW_FOLLOW_LOG"), "a")) { fprintf(flog, "looked in %s: %s\n", dir.c_str(), ok ? "found" : "none"); fclose(flog); }
        });
    }
    void FollowerFrame()
    {
        const bool want = FollowerOn();
        if (want && followState == 0) FollowFind();
        if (want && followState == 3 && !followToldNone)
        {
            followToldNone = true;
            Toast("FOLLOWING POKEMON NEEDS HEARTGOLD OR SOULSILVER IN THE ROMS FOLDER", 4000);
        }
        bool show = false;
        if (want && followState == 2 && follow)
        {
            if (followTick++ % 30 == 0)
            {
                uint8_t m[100];
                for (int i = 0; i < compConfig->monSize; i++) m[i] = (uint8_t)core->busRead8(core, compConfig->party + (uint32_t)i);
                GbaCompanion::Mon lead;
                int national = 0;
                if (GbaCompanion::DecodeMon(m, lead, *compConfig) && !lead.egg && lead.species)
                {
                    LoadDex();
                    national = dex.Ready() ? dex.Dex(lead.species) : (lead.species <= 251 ? lead.species : 0);
                }
                const bool shiny = ((lead.otId >> 16) ^ (lead.otId & 0xFFFF) ^ (lead.personality >> 16) ^ (lead.personality & 0xFFFF)) < 8;
                if (national != followSpecies || shiny != followShiny)
                {
                    uint8_t frames[6 * 512], pal[32];
                    if (national > 0 && follow->Mon(national, shiny, frames, pal)) pk_follower_set(frames, pal);
                    else pk_follower_set(nullptr, nullptr);
                    followSpecies = national;
                    followShiny = shiny;
                }
            }
            const int scene = pk_wide_scene();
            show = followSpecies > 0 && (scene == PK_WIDE_SCENE_FIELD || scene == PK_WIDE_SCENE_TEXT) && !(gpState & (PK_FIELD_BATTLE | PK_FIELD_SURF));
        }
        // (Tests: GBAW_FOLLOW_LOG=file, the follower's state every second.)
        static int flogN = 0;
        if (getenv("GBAW_FOLLOW_LOG") && ++flogN % 60 == 1)
            if (FILE* flog = fopen(getenv("GBAW_FOLLOW_LOG"), "a"))
            {
                char info[256] = {};
                pk_follower_info(info, sizeof info);
                fprintf(flog, "want %d state %d species %d scene %d bits %x show %d | %s\n", (int)want, followState.load(), followSpecies, pk_wide_scene(), gpState, (int)show, info);
                fclose(flog);
            }
        if (show != followShown || (show && followTick % 60 == 0))
        {
            pk_follower_show(core, show);
            followShown = show;
        }
    }
    // Once a frame shown: eased toward the hour's tint on the field outdoors, toward none anywhere else.
    void DayNightFrame()
    {
        int want[3] = { 256, 256, 256 };
        if (DayNightOn())
        {
            const int scene = pk_wide_scene(), mt = pk_field_map_type(core);
            const bool field = (scene == PK_WIDE_SCENE_FIELD || scene == PK_WIDE_SCENE_TEXT) && !(gpState & PK_FIELD_BATTLE);
            const bool outdoors = mt < 0 || mt == 1 || mt == 2 || mt == 3 || mt == 6;

            if (field && outdoors)
            {
                const time_t now = time(nullptr);
                const struct tm* lt = localtime(&now);
                const char* fh = getenv("FULLDEX_HOUR"); // (tests: a fixed hour)
                if (fh) DayNightAt((float)atof(fh), want);
                else if (lt) DayNightAt(lt->tm_hour + lt->tm_min / 60.0f, want);
            }
        }
        bool changed = false;
        for (int c = 0; c < 3; c++)
        {
            const float d = want[c] - tintNow[c];
            tintNow[c] = std::fabs(d) < 8 ? (float)want[c] : tintNow[c] + (d > 0 ? 8 : -8);
            if ((int)tintNow[c] != tintSent[c]) { tintSent[c] = (int)tintNow[c]; changed = true; }
        }
        const bool tinted = tintSent[0] != 256 || tintSent[1] != 256 || tintSent[2] != 256;
        if (getenv("FULLDEX_HOUR") && ++dnLog % 120 == 1)
            if (FILE* f = fopen("daynight-log.txt", "a"))
            {
                fprintf(f, "on %d wide %d field %d scene %d maptype %d bits %x tint %d %d %d\n", set.Get("day_night") == "1", (int)pkWide, (int)gpField,
                        pkWide ? pk_wide_scene() : -1, gpField ? pk_field_map_type(core) : -2, gpState, tintSent[0], tintSent[1], tintSent[2]);
                fclose(f);
            }
        if (changed || (tinted && ++tintFrames % 60 == 0)) pk_tint_set(core, tintSent[0], tintSent[1], tintSent[2]);
    }
    int WildKeep() const { return gpWild ? std::max(0, std::min(100, set.hot.wildEncounters)) : 100; }
    // INSTANT TEXT and REUSABLE TMS into the running game, or the ROM's own bytes back.
    void ApplyGameplay()
    {
        if (!core) return;
        auto put = [&](const std::vector<GbaGameplay::Write>& w, bool on, bool& was) {
            if (on == was) return;
            for (const auto& x : w)
            {
                const auto& b = on ? x.value : x.orig;
                for (size_t k = 0; k < b.size(); k++) core->rawWrite8(core, x.addr + (uint32_t)k, -1, b[k]);
            }
            was = on;
        };
        put(gpText, set.Get("instant_text") == "1", gpTextOn);
        put(gpTms, set.Get("reusable_tms") == "1", gpTmsOn);
        put(gpExp.full, set.Get("exp_share") == "2", gpExpFullOn);
        put(gpHm, set.Get("no_hms") == "1", gpHmOn);
    }
#ifdef GBAW_EMBEDDED
    // KEYS AND BUTTONS: CHANGING (the keyboard's keys or a controller's buttons), then a row an action with
    // what does it now; A on one waits for the key or button pressed next (the event loop: KeysTake).
    static const std::vector<int>& KeysActions()
    {
        static const std::vector<int> a = { Controls::A, Controls::B, Controls::L, Controls::R, Controls::START, Controls::SELECT,
                                            Controls::UP, Controls::DOWN, Controls::LEFT, Controls::RIGHT,
                                            Controls::FAST, Controls::SAVE, Controls::LOAD, Controls::RESET };
        return a;
    }
    std::string KeysShown(int a) const
    {
        if (keysCapture == a) return keysPad ? "PRESS A BUTTON" : "PRESS A KEY";
        if (keysPad)
        {
            const int in = ctl.Pad(a, ByLabel());
            return in < 0 ? std::string("NONE") : std::string(Controls::InputName(in));
        }
        const int sc = ctl.Key(a);
        return sc <= 0 ? std::string("NONE") : Controls::KeyName(sc);
    }
    void KeysRows()
    {
        pause.items.push_back({ "CHANGING", keysPad ? "CONTROLLER" : "KEYBOARD" });
        for (int a : KeysActions()) pause.items.push_back({ Controls::ActionName(a), KeysShown(a) });
        pause.items.push_back({ "RESET ALL", keysResetAsk ? "PRESS AGAIN" : "" });
        pause.items.push_back({ "BACK", "" });
    }
    void KeysSave()
    {
        if (controlsPath.empty()) return;
        if (!ctl.SaveTo(controlsPath)) fprintf(stderr, "[gba] keys and buttons NOT saved in %s\n", controlsPath.c_str());
        else fprintf(stderr, "[gba] keys and buttons saved in %s\n", controlsPath.c_str());
    }
    void KeysTake(bool pad, int code)
    {
        const int a = keysCapture, sel = pause.selected;
        keysCapture = -1;
        if (pad) ctl.SetPad(a, code, ByLabel());
        else ctl.SetKey(a, code);
        KeysSave();
        BuildPause();
        pause.selected = sel;
    }
    void KeysInput(const MenuIn& in)
    {
        if (keysCapture >= 0)
        {
            if (in.back || in.menu) { keysCapture = -1; const int sel = pause.selected; BuildPause(); pause.selected = sel; }
            return; // (the key or button itself comes through the event loop)
        }
        const int n = (int)pause.items.size();
        if (n <= 0) return;
        if (in.up) pause.selected = (pause.selected + n - 1) % n;
        if (in.down) pause.selected = (pause.selected + 1) % n;
        if (in.menu) { Resume(); return; }
        const int i = pause.selected;
        const std::string item = i >= 0 && i < n ? pause.items[i].label : std::string();
        if (in.back || (in.accept && item == "BACK")) { GoPage(P_CONTROLS, "KEYS AND BUTTONS"); return; }
        if (item == "CHANGING" && (in.left || in.right || in.accept)) { keysPad = !keysPad; BuildPause(); pause.selected = i; return; }
        if (!in.accept) return;
        if (item == "RESET ALL")
        {
            // (Asks first, as the DS games' RESET ALL: chosen again, every key and button as Fulldex first had them.)
            if (keysResetAsk) { ctl.Reset(); KeysSave(); }
            keysResetAsk = !keysResetAsk;
            BuildPause();
            pause.selected = i;
            return;
        }
        keysResetAsk = false;
        if (i >= 1 && i <= (int)KeysActions().size())
        {
            keysCapture = KeysActions()[i - 1];
            keysAt = SDL_GetTicks();
            BuildPause();
            pause.selected = i;
        }
    }
#endif
    void SettingsPageInput(const MenuIn& in)
    {
        const int n = (int)pause.items.size();
        if (n <= 0) return;
        if (in.up) pause.selected = (pause.selected + n - 1) % n;
        if (in.down) pause.selected = (pause.selected + 1) % n;
        if (in.menu)
        {
            Resume();
            return;
        }
        const int i = pause.selected;
        if (in.back || (in.accept && pause.items[i].label == "BACK"))
        {
            const char* from = SettingsPageName();
            pausePage = P_SETTINGS;
            BuildPause();
            pause.selected = 0;
            for (size_t j = 0; j < pause.items.size(); j++)
                if (pause.items[j].label == from) pause.selected = (int)j;
            return;
        }
#ifdef GBAW_PHONE
        if (in.accept && pause.items[i].label == "TOUCH CONTROLS")
        {
            const bool saved = TouchLayout::Edit<Canvas>(ren, touchProfile, data + "/touch-layout-gba.cfg", Touch::Defaults);
            touchProfileGen++;
            fingers.clear(); touchHeld = touchTap = 0; touchTapFrames = 0;
            std::fill(std::begin(key), std::end(key), false);
            Toast(saved ? "TOUCH LAYOUT SAVED" : "TOUCH LAYOUT UNCHANGED");
            return;
        }
#endif
#ifdef GBAW_EMBEDDED
        if (in.accept && pause.items[i].label == "KEYS AND BUTTONS") { pausePage = P_KEYS; keysCapture = -1; BuildPause(); pause.selected = 1; return; }
#endif
        if (i < 0 || i >= (int)pageSettings.size()) return;
        const Setting& s = *pageSettings[i];
        int step = in.left ? -1 : 1;
        bool go = in.left || in.right || in.accept;
        // (A tap on the volume's bar, or on one of the preview's choices: straight to that value.)
        const int want = glassSlider >= 0 && !strcmp(s.key, "volume") ? glassSlider : glassPick;
        if (want >= 0 && want < (int)s.values.size())
        {
            int cur = 0;
            const std::string v = set.Get(s.key);
            for (size_t j = 0; j < s.values.size(); j++)
                if (s.values[j].first == v) cur = (int)j;
            step = want - cur;
            go = step != 0;
        }
        if (!go) return;
        set.Step(s, step);
        if (!strcmp(s.key, "fullscreen"))
        {
            const bool want = set.Int("fullscreen");
            const bool full = SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN_DESKTOP;
            if (want != full) SDL_SetWindowFullscreen(win, want ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
        }
        if (!strcmp(s.key, "volume")) SetVolume();
        if (!strcmp(s.key, "fast_lock")) fastToggle = set.Get("fast_lock") == "1";
        if (!strcmp(s.key, "instant_text") || !strcmp(s.key, "reusable_tms") || !strcmp(s.key, "exp_share") || !strcmp(s.key, "no_hms")) ApplyGameplay();
        pause.items[i].value = set.Shown(s);
    }
#endif

#ifdef GBAW_EMBEDDED
    // POKEDEX's words: the games' capitals as the menu writes names ("BULBASAUR": "Bulbasaur").
    static std::string DexTitle(const std::string& t)
    {
        std::string out = t;
        bool start = true;
        for (char& c : out)
        {
            if (c >= 'A' && c <= 'Z' && !start) c = (char)(c - 'A' + 'a');
            start = c == ' ' || c == '-' || c == '.' || c == '/';
        }
        return out;
    }
    static std::string TypeName(int t) { return CompanionTypes::Valid(t) ? DexTitle(CompanionTypes::Name(t)) : std::string(); }
    // The chosen Pokemon's card (gba_dex.h): its pictures decoded once while it stays chosen.
    GbaGlass::DexCard DexCardFor(int species)
    {
        GbaGlass::DexCard c;
        const GbaDex::Stats st = dex.Get(species);
        c.id = dex.Dex(species);
        if (!comp.seen.empty() && c.id > 0 && c.id < (int)comp.seen.size()) c.state = comp.caught[c.id] ? 2 : comp.seen[c.id] ? 1 : 0;
        c.name = DexTitle(dex.Name(species));
        c.type1 = st.type1; c.type2 = st.type2;
        static const int order[6] = { 0, 1, 2, 5, 3, 4 }; // (the card's: HP, Atk, Def, Speed, SpA, SpD)
        for (int i = 0; i < 6; i++) c.base[i] = st.base[order[i]];
        for (int a : { st.ability1, st.ability2 }) if (a && dex.Readable(dex.Ability(a))) c.abilities.push_back(DexTitle(dex.Ability(a)));
        if (st.hidden) c.abilities.push_back(DexTitle(dex.Ability(st.hidden)) + " (hidden)");
        if (dexPicFor != species)
        {
            dexPicFor = species;
            dexPic = dex.Front(species, false);
            dexShiny = dex.Front(species, true);
        }
        if (dexPic.Ready()) { c.pic = dexPic.pixels; c.picW = dexPic.width; c.picH = dexPic.height; if (dexShiny.Ready()) c.shinyPic = dexShiny.pixels; }
        return c;
    }
    // The entry page's rows, label and value; a label starting "#" heads a section (its value says
    // which icon).
    std::vector<std::pair<std::string, std::string>> DexEntryRows()
    {
        std::vector<std::pair<std::string, std::string>> rows;
        const GbaDex::Stats st = dex.Get(dexSpecies);
        if (!st.ok) return rows;
        rows.push_back({ "#ENTRY", "entry" });
        rows.push_back({ DexTitle(dex.Name(dexSpecies)), "" });
        std::string types = TypeName(st.type1);
        if (st.type2 != st.type1 && CompanionTypes::Valid(st.type2)) types += " / " + TypeName(st.type2);
        if (!types.empty()) rows.push_back({ "Type", types });
        rows.push_back({ "#BASE STATS", "stats" });
        static const char* const shown[6] = { "HP", "Attack", "Defence", "Speed", "Sp. Atk", "Sp. Def" }; // (as the DS page)
        static const int order[6] = { 0, 1, 2, 5, 3, 4 }; // (gba_dex.h's: HP, Atk, Def, SpA, SpD, Speed)
        for (int i = 0; i < 6; i++) rows.push_back({ shown[i], std::to_string(st.base[order[i]]) });
        rows.push_back({ "#ABILITIES", "abilities" });
        for (int a : { st.ability1, st.ability2 }) if (a && dex.Readable(dex.Ability(a))) rows.push_back({ DexTitle(dex.Ability(a)), "" });
        if (st.hidden) rows.push_back({ DexTitle(dex.Ability(st.hidden)), "Hidden" });
        {
            // (Where to find: one row a place, how and the levels; as the DS games' page.)
            struct Place { std::string name; std::vector<std::string> ways; int low = 0, high = 0; };
            std::vector<Place> places;
            for (const auto& f : dex.WhereToFind(dexSpecies))
            {
                auto at = std::find_if(places.begin(), places.end(), [&](const Place& p) { return p.name == f.place; });
                if (at == places.end()) { places.push_back({ f.place }); at = places.end() - 1; }
                if (std::find(at->ways.begin(), at->ways.end(), f.method) == at->ways.end()) at->ways.push_back(f.method);
                at->low = at->low ? std::min(at->low, f.low) : f.low; at->high = std::max(at->high, f.high);
            }
            if (dex.wildHeaders != std::string::npos)
            {
                rows.push_back({ "#WHERE TO FIND", "where" });
                if (places.empty()) rows.push_back({ "Not in the wild", "" });
                for (size_t i = 0; i < places.size() && i < 40; i++)
                {
                    std::string how;
                    for (const auto& w : places[i].ways) how += (how.empty() ? "" : ", ") + DexTitle(w);
                    rows.push_back({ DexTitle(places[i].name) + "  \xC2\xB7  " + how,
                                     places[i].high != places[i].low ? "Lv " + std::to_string(places[i].low) + "-" + std::to_string(places[i].high) : "Lv " + std::to_string(places[i].low) });
                }
                if (places.size() > 40) rows.push_back({ "And " + std::to_string(places.size() - 40) + " more places", "" });
            }
        }
        rows.push_back({ "#DETAILS", "details" });
        rows.push_back({ "Catch rate", std::to_string(st.catchRate) });
        char b[64];
        if (st.gender == 255) rows.push_back({ "Gender", "Unknown" });
        else if (st.gender == 0) rows.push_back({ "Gender", "Always male" });
        else if (st.gender == 254) rows.push_back({ "Gender", "Always female" });
        else { snprintf(b, sizeof b, "%.1f%% female", st.gender * 100.0 / 254); std::string g = b; if (g.find(".0%") != std::string::npos) g.erase(g.find(".0%"), 2); rows.push_back({ "Gender", g }); }
        static const char* const eggNames[] = { "", "Monster", "Water 1", "Bug", "Flying", "Field", "Fairy", "Grass", "Human-Like", "Water 3", "Mineral", "Amorphous", "Water 2", "Ditto", "Dragon", "Undiscovered" };
        auto egg = [&](int g) { return g >= 1 && g <= 15 ? std::string(eggNames[g]) : std::to_string(g); };
        rows.push_back({ "Egg groups", egg(st.eggGroup1) + (st.eggGroup2 != st.eggGroup1 ? " / " + egg(st.eggGroup2) : std::string()) });
        snprintf(b, sizeof b, "%d steps", (st.hatchCycles + 1) * 256);
        rows.push_back({ "Hatches in", b });
        static const char* const evNames[] = { "HP", "Attack", "Defence", "Sp. Atk", "Sp. Def", "Speed" };
        std::string evs;
        for (int i = 0; i < 6; i++) if (st.ev[i]) evs += (evs.empty() ? "" : ", ") + std::to_string(st.ev[i]) + " " + evNames[i];
        if (!evs.empty()) rows.push_back({ "EV yield", evs });
        static const char* const growth[] = { "Medium Fast", "Erratic", "Fluctuating", "Medium Slow", "Fast", "Slow" };
        if (st.growth >= 0 && st.growth < 6) rows.push_back({ "Growth", growth[st.growth] });
        rows.push_back({ "Base friendship", std::to_string(st.friendship) });
        if (CompanionTypes::Valid(st.type1))
        {
            rows.push_back({ "#TAKES FROM ATTACKS", "attacks" });
            for (int pct : { 400, 200, 50, 25, 0 })
            {
                std::string types;
                for (int t = 0; t < 18; t++)
                    if (CompanionTypes::Valid(t) && CompanionTypes::Multiplier(t, st.type1, CompanionTypes::Valid(st.type2) ? st.type2 : st.type1) == pct)
                        types += (types.empty() ? "" : ", ") + TypeName(t);
                if (!types.empty())
                    rows.push_back({ pct == 400 ? "4x damage" : pct == 200 ? "2x damage" : pct == 50 ? "Half damage" : pct == 25 ? "Quarter damage" : "No damage", types });
            }
        }
        const auto level = dex.LevelMoves(dexSpecies);
        if (!level.empty())
        {
            rows.push_back({ "#LEARNS BY LEVEL", "level" });
            // (Level 0: a hack's move learned on evolving, as the newer games show it.)
            for (const auto& l : level) rows.push_back({ DexTitle(dex.Move(l.move)), l.level == 0 ? std::string("Evo") : "Lv " + std::to_string(l.level) });
        }
        const auto machines = dex.Machines(dexSpecies);
        if (!machines.empty())
        {
            rows.push_back({ "#TMS AND HMS", "machines" });
            for (const auto& m : machines) rows.push_back({ DexTitle(dex.Move(m.second)), m.first });
        }
        const auto eggs = dex.EggMoves(dexSpecies);
        if (!eggs.empty())
        {
            rows.push_back({ "#EGG MOVES", "egg" });
            for (int m : eggs) rows.push_back({ DexTitle(dex.Move(m)), "" });
        }
        return rows;
    }
    // Read the current game data through the core's bus.
    GbaCompanion::Snapshot CompanionSnapshot() const
    {
        if (!compConfig || !core) return {};
        return GbaCompanion::Take(*compConfig, [&](uint32_t at, uint32_t n, uint8_t* out) {
            const bool ram = (at >= 0x02000000u && at + n <= 0x02040000u) || (at >= 0x03000000u && at + n <= 0x03008000u) ||
                             (at >= 0x08000000u && at + n <= 0x08000000u + dexRom.size());
            if (!ram) return false;
            for (uint32_t i = 0; i < n; i++) out[i] = (uint8_t)core->busRead8(core, at + i);
            return true;
        });
    }
    // Companion pages also need Pokédex data and the party pictures from the ROM.
    void ReadCompanion()
    {
        LoadDex();
        comp = CompanionSnapshot();
        compPics.clear();
        if (!compConfig || !core) return;
        for (const auto& m : comp.party) compPics.push_back(dex.Front(m.species, false));
        foePic = comp.inBattle ? dex.Front(comp.foe.species, false) : GbaDex::Picture();
        foeTeamPics.clear();
        for (const auto& m : comp.foeParty) foeTeamPics.push_back(dex.Front(m.species, false));
        // (The foe's team: which of it has been out. A new team is a new battle.)
        if (!comp.inBattle || comp.foeParty.empty()) foeSeen.clear();
        else
        {
            if (!foeSeen.empty() && std::none_of(comp.foeParty.begin(), comp.foeParty.end(), [&](const GbaCompanion::Mon& m) { return m.personality == foeSeen[0]; })) foeSeen.clear();
            if (std::find(foeSeen.begin(), foeSeen.end(), comp.foe.personality) == foeSeen.end()) foeSeen.push_back(comp.foe.personality);
        }
        fprintf(stderr, "[gba] companion: %d in party, map %d.%d, %d pockets\n", (int)comp.party.size(), comp.mapGroup, comp.mapNum, (int)comp.pockets.size());
    }
    std::vector<uint32_t> foeSeen;
    std::vector<int> battleRowTeam;              // (BATTLE INFO's rows: the foe's team slot of each, -2 unseen, -1 not a team row)
    std::vector<GbaDex::Picture> foeTeamPics;   // (personalities of the foe's team seen out this battle; the first one out first)
    // MOVE ADVICE (after PokeDaisy's): a party Pokemon's next level-up moves (at most 4, its own level's too) and the
    // TMs and HMs in the bag it can learn, each with the advice (move_advice.h). Only where the game keeps the
    // original games' move data (MoveBattle).
    struct AdviceRow { std::string label, value, sub; };
    std::vector<AdviceRow> adviceRows;
    std::string adviceKey; // (what the rows were worked out for: the page is built again every frame)
    void BuildAdvice(int slot)
    {
        if (set.Get("move_advice") == "0" || slot < 0 || slot >= (int)comp.party.size()) { adviceRows.clear(); adviceKey.clear(); return; }
        {
            const GbaCompanion::Mon& k = comp.party[slot];
            std::string key = std::to_string(slot) + "|" + std::to_string(k.species) + "|" + std::to_string(k.level) + "|" + std::to_string((int)k.egg) + "|" + std::to_string(k.stats[1]) + "|" + std::to_string(k.stats[4]);
            for (int j = 0; j < 4; j++) key += "|" + std::to_string(k.moves[j]);
            for (const auto& p : comp.pockets) for (const auto& it : p.second) if (it.id >= 289 && it.id <= 346) key += "," + std::to_string(it.id);
            if (key == adviceKey) return;
            adviceKey = key;
        }
        adviceRows.clear();
        LoadDex();
        const GbaCompanion::Mon& m = comp.party[slot];
        if (m.egg || !m.species || !dex.MoveBattle(1).ok) { fprintf(stderr, "[gba] move advice: none (egg %d, species %d, move data %d)\n", (int)m.egg, m.species, (int)dex.MoveBattle(1).ok); return; }
        MoveAdvice::Advisor a;
        a.data = [this](int id) {
            const auto b = dex.MoveBattle(id);
            MoveAdvice::MoveData o;
            o.ok = b.ok; o.effect = b.effect; o.power = b.power; o.type = b.type; o.accuracy = b.accuracy; o.chance = b.chance; o.priority = b.priority;
            return o;
        };
        const GbaDex::Stats st = dex.Get(m.species);
        MoveAdvice::Mon am;
        am.types.push_back(st.type1);
        if (st.type2 != st.type1) am.types.push_back(st.type2);
        am.attack = m.stats[1]; am.spAttack = m.stats[4]; am.level = m.level;
        for (int k = 0; k < 4; k++) if (m.moves[k]) am.moves.push_back(m.moves[k]);
        std::vector<std::pair<int, std::string>> moves; // (the move, and where it comes from)
        auto listed = [&](int mv) { return std::find(am.moves.begin(), am.moves.end(), mv) != am.moves.end() ||
                                           std::any_of(moves.begin(), moves.end(), [&](const std::pair<int, std::string>& p) { return p.first == mv; }); };
        int upcoming = 0;
        for (const auto& l : dex.LevelMoves(m.species))
            if (l.level >= m.level && l.move && !listed(l.move) && upcoming < 4) { moves.push_back({ l.move, "Lv " + std::to_string(l.level) }); upcoming++; }
        std::set<std::string> tms;
        for (const auto& p : comp.pockets)
            for (const auto& it : p.second)
                if (it.id >= 289 && it.id <= 346)
                {
                    char label[8];
                    snprintf(label, sizeof label, it.id - 289 < 50 ? "TM%02d" : "HM%02d", it.id - 289 < 50 ? it.id - 288 : it.id - 338);
                    tms.insert(label);
                }
        for (const auto& t : dex.Machines(m.species))
            if (tms.count(t.first) && !listed(t.second)) moves.push_back({ t.second, t.first });
        fprintf(stderr, "[gba] move advice: %zu moves to look at (level %d, %zu known)\n", moves.size(), m.level, am.moves.size());
        for (const auto& mv : moves)
        {
            const MoveAdvice::Advice adv = a.Advise(am, mv.first);
            if (adv.verdict == MoveAdvice::UNKNOWN || adv.verdict == MoveAdvice::KNOWN) continue;
            AdviceRow r;
            r.label = DexTitle(dex.Move(mv.first)) + "  \xC2\xB7  " + mv.second;
            r.value = adv.verdict == MoveAdvice::REPLACE ? UiLang::F("FORGET {0}", { DexTitle(dex.Move(adv.forget)) })
                                                         : UiLang::Tr(adv.verdict == MoveAdvice::SKIP ? "SKIP" : "LEARN");
            r.sub = adv.why;
            adviceRows.push_back(r);
            fprintf(stderr, "[gba] move advice: %s %s (%s)\n", r.label.c_str(), r.value.c_str(), r.sub.c_str());
        }
    }
    GbaGlass::MonCard MonCardFor(int i)
    {
        return MonCardOf(comp.party[i], i < (int)compPics.size() && compPics[i].Ready() ? &compPics[i] : nullptr);
    }
    GbaGlass::MonCard MonCardOf(const GbaCompanion::Mon& m, const GbaDex::Picture* pic)
    {
        GbaGlass::MonCard c;
        const GbaDex::Stats st = dex.Get(m.species);
        std::string nick = GbaDex::Text((const uint8_t*)m.nickname.data(), m.nickname.size());
        while (!nick.empty() && nick.back() == ' ') nick.pop_back();
        // (EGG PREVIEW, after PokeDaisy's: an egg's card shows what will hatch, its stats and moves as the game keeps them.)
        const bool preview = m.egg && m.species && set.Get("egg_preview") != "0";
        c.name = preview ? UiLang::F("Egg: {0}", { DexTitle(dex.Name(m.species)) }) : m.egg ? std::string("Egg") : DexTitle(nick.empty() ? dex.Name(m.species) : nick);
        c.item = m.item ? DexTitle(dex.ItemName(m.item)) : std::string();
        static const char* const natures[25] = { "Hardy", "Lonely", "Brave", "Adamant", "Naughty", "Bold", "Docile", "Relaxed", "Impish", "Lax", "Timid", "Hasty", "Serious", "Jolly",
                                                 "Naive", "Modest", "Mild", "Quiet", "Bashful", "Rash", "Calm", "Gentle", "Sassy", "Careful", "Quirky" };
        c.nature = natures[m.personality % 25];
        const int ability = m.abilityBit && st.ability2 ? st.ability2 : st.ability1;
        if (ability && dex.Readable(dex.Ability(ability))) c.ability = DexTitle(dex.Ability(ability));
        c.level = m.level; c.hp = m.hp; c.maxHp = m.maxHp; c.egg = m.egg && !preview;
        c.pokerus = m.egg ? 0 : (m.pokerus & 0x0F) ? 1 : (m.pokerus & 0xF0) ? 2 : 0;
        // (Status as the DS cards take it: sleep turns in the low bits, then poison, burn, freeze,
        // paralysis, bad poison, as Generation 3 keeps it too.)
        c.status = (int)m.status;
        c.type1 = st.type1; c.type2 = st.type2;
        for (int k = 0; k < 6; k++) { c.stats[k] = m.stats[k]; c.iv[k] = m.iv[k]; c.ev[k] = m.ev[k]; }
        for (int k = 0; k < 4; k++)
        {
            if (!m.moves[k]) continue;
            const int base = dex.MovePp(m.moves[k]), bonus = m.ppBonuses >> (k * 2) & 3;
            c.moves.push_back({ DexTitle(dex.Move(m.moves[k])), dex.MoveType(m.moves[k]), m.pp[k], base + base * bonus / 5 });
        }
        if (pic && (!m.egg || preview)) { c.icon = pic->pixels; c.iconW = pic->width; c.iconH = pic->height; }
        return c;
    }
    std::vector<std::pair<std::string, std::string>> BagRows()
    {
        std::vector<std::pair<std::string, std::string>> rows;
        bagRowIds.clear();
        for (const auto& p : comp.pockets)
        {
            if (p.second.empty()) continue;
            rows.push_back({ std::string("#") + p.first, "" });
            bagRowIds.push_back(0);
            for (const auto& it : p.second)
            {
                const std::string name = dex.ItemName(it.id);
                rows.push_back({ name.empty() ? "ITEM " + std::to_string(it.id) : DexTitle(name), "x" + std::to_string(it.quantity) });
                bagRowIds.push_back(it.id);
            }
        }
        if (rows.empty()) { rows.push_back({ "Your bag is empty", "" }); bagRowIds.push_back(0); }
        return rows;
    }
    std::vector<std::pair<std::string, std::string>> PlaceRows()
    {
        std::vector<std::pair<std::string, std::string>> rows;
        const std::string place = dex.PlaceOf(comp.mapGroup, comp.mapNum);
        rows.push_back({ "#WHERE YOU ARE", "" });
        rows.push_back({ place.empty() ? std::string("Not known") : DexTitle(place), "" });
        const auto wild = dex.WildAt(comp.mapGroup, comp.mapNum);
        rows.push_back({ "#WILD POKEMON HERE", "" });
        if (wild.empty()) rows.push_back({ "None", "" });
        for (const auto& w : wild)
        {
            const int n = dex.Dex(w.species);
            const bool caught = n > 0 && n < (int)comp.caught.size() && comp.caught[n], seen = n > 0 && n < (int)comp.seen.size() && comp.seen[n];
            // (One not yet seen keeps its name to itself, as the DS games' list.)
            const std::string name = seen || comp.seen.empty() ? DexTitle(dex.Name(w.species)) : std::string("???");
            rows.push_back({ name + "  \xC2\xB7  " + DexTitle(w.method) + (caught ? "  \xC2\xB7  Caught" : ""),
                             w.high != w.low ? "Lv " + std::to_string(w.low) + "-" + std::to_string(w.high) : "Lv " + std::to_string(w.low) });
        }
        return rows;
    }
    // BATTLE INFO: the foe's card, as a party card (its stats are its battle stats; no IVs or EVs).
    GbaGlass::MonCard FoeCard()
    {
        GbaGlass::MonCard c;
        const auto& f = comp.foe;
        std::string nick = GbaDex::Text((const uint8_t*)f.nickname.data(), f.nickname.size());
        while (!nick.empty() && nick.back() == ' ') nick.pop_back();
        c.name = DexTitle(nick.empty() ? dex.Name(f.species) : nick);
        c.level = f.level; c.hp = f.hp; c.maxHp = f.maxHp; c.status = (int)f.status;
        c.type1 = f.type1; c.type2 = f.type2;
        if (f.ability && dex.Readable(dex.Ability(f.ability))) c.ability = DexTitle(dex.Ability(f.ability));
        if (f.item) c.item = DexTitle(dex.ItemName(f.item));
        static const char* const natures[25] = { "Hardy", "Lonely", "Brave", "Adamant", "Naughty", "Bold", "Docile", "Relaxed", "Impish", "Lax", "Timid", "Hasty", "Serious", "Jolly",
                                                 "Naive", "Modest", "Mild", "Quiet", "Bashful", "Rash", "Calm", "Gentle", "Sassy", "Careful", "Quirky" };
        c.nature = natures[f.personality % 25];
        c.stats[0] = f.maxHp;
        for (int i = 0; i < 5; i++) c.stats[i + 1] = f.stats[i];
        for (int i = 0; i < 6; i++) c.iv[i] = f.iv[i];
        for (int k = 0; k < 4; k++)
            if (f.moves[k]) c.moves.push_back({ DexTitle(dex.Move(f.moves[k])), dex.MoveType(f.moves[k]), f.pp[k], dex.MovePp(f.moves[k]) });
        if (foePic.Ready()) { c.icon = foePic.pixels; c.iconW = foePic.width; c.iconH = foePic.height; }
        return c;
    }
    std::vector<std::pair<std::string, std::string>> BattleRows()
    {
        std::vector<std::pair<std::string, std::string>> rows;
        battleRowTeam.clear();
        if (!comp.inBattle) { rows.push_back({ "Not in a battle", "" }); return rows; }
        const auto& f = comp.foe;
        rows.push_back({ "#THE FOE", "" });
        rows.push_back({ DexTitle(dex.Name(f.species)), "Lv " + std::to_string(f.level) });
        std::string types = TypeName(f.type1);
        if (f.type2 != f.type1 && CompanionTypes::Valid(f.type2)) types += " / " + TypeName(f.type2);
        rows.push_back({ "Type", types });
        rows.push_back({ "HP", std::to_string(f.maxHp ? f.hp * 100 / f.maxHp : 0) + "%" });
        if (f.ability && dex.Readable(dex.Ability(f.ability))) rows.push_back({ "Ability", DexTitle(dex.Ability(f.ability)) });
        // (Your Pokemon out: each of its moves against the foe's types.)
        const auto& m = comp.mine;
        if (m.species)
        {
            rows.push_back({ "#YOUR " + dex.Name(m.species) + "'S MOVES", "" });
            for (int k = 0; k < 4; k++)
            {
                if (!m.moves[k]) continue;
                const int type = dex.MoveType(m.moves[k]);
                const int pct = CompanionTypes::Valid(type) ? CompanionTypes::Multiplier(type, f.type1, CompanionTypes::Valid(f.type2) ? f.type2 : f.type1) : 100;
                rows.push_back({ DexTitle(dex.Move(m.moves[k])) + "  \xC2\xB7  " + TypeName(type), DexTitle(CompanionTypes::Label(pct)) });
            }
        }
        // (What hits the foe hard: its weaknesses, as the Pokedex page's.)
        rows.push_back({ "#THE FOE TAKES", "" });
        for (int pct : { 400, 200, 50, 25, 0 })
        {
            std::string list;
            for (int t = 0; t < 18; t++)
                if (CompanionTypes::Valid(t) && CompanionTypes::Multiplier(t, f.type1, CompanionTypes::Valid(f.type2) ? f.type2 : f.type1) == pct) list += (list.empty() ? "" : ", ") + TypeName(t);
            if (!list.empty()) rows.push_back({ pct == 400 ? "4x damage" : pct == 200 ? "2x damage" : pct == 50 ? "Half damage" : pct == 25 ? "Quarter damage" : "No damage", list });
        }
        // (A trainer's whole team, in order, as PokeDaisy's FOE TEAM: the ones seen out, fainted or hurt by name, the
        // rest hidden until they come out.)
        if (comp.foeParty.size() > 1)
        {
            int left = 0;
            for (const auto& t : comp.foeParty) left += t.hp > 0;
            rows.push_back({ "#THE FOE'S TEAM: " + std::to_string(left) + " OF " + std::to_string(comp.foeParty.size()) + " LEFT", "" });
            for (size_t k = 0; k < comp.foeParty.size(); k++)
            {
                const auto& t = comp.foeParty[k];
                const bool out = t.personality == f.personality;
                const bool seen = out || t.hp < t.maxHp || std::find(foeSeen.begin(), foeSeen.end(), t.personality) != foeSeen.end();
                battleRowTeam.resize(rows.size(), -1);
                battleRowTeam.push_back(!seen ? -2 : out ? -1 : (int)k);   // (its own card beside it; none while unseen)
                if (!seen) { rows.push_back({ "? ? ?", "Not seen yet" }); continue; }
                const int hp = out ? f.hp : t.hp, maxHp = out ? f.maxHp : t.maxHp;
                rows.push_back({ DexTitle(dex.Name(t.species)) + "  Lv " + std::to_string(out ? f.level : t.level),
                                 hp <= 0 ? std::string("Fainted") : (out ? "Out now, " : "") + std::to_string(maxHp ? std::max(1, hp * 100 / maxHp) : 0) + "%" });
            }
        }
        return rows;
    }
    // COMPANION's pages: A on a link opens it; B goes back a page.
    void CompanionInput(const MenuIn& in)
    {
        if (in.menu) { Resume(); return; }
        if (pausePage == P_GUIDE && in.accept && pause.selected >= 0 && pause.selected < (int)guideShown.size())
        {
            guideShown[pause.selected] = !guideShown[pause.selected];
            const int sel = pause.selected;
            BuildPause();
            pause.selected = sel;
            return;
        }
        if (pausePage == P_FLY && in.accept && pause.selected >= 0 && pause.selected < (int)pause.items.size() && pause.items[pause.selected].label == "FREE FLIGHT")
        {
            flyStage = 10;
            flyWait = 0;
            flyHgssWait = 0;
            Resume();
            return;
        }
        if (pausePage == P_ITEM || pausePage == P_ITEMMON || pausePage == P_ITEMMOVE || (pausePage == P_BAG && in.accept && items.Supported()) ||
            (pausePage == P_PARTYMON && in.accept && pause.selected >= 0 && pause.selected < (int)pause.items.size() && (pause.items[pause.selected].label == "TAKE ITEM" || pause.items[pause.selected].label == "HATCH")))
        {
            if (ItemsInput(in)) return;
        }
        if (pausePage == P_BOXES || pausePage == P_BOXMON || pausePage == P_PARTYMON || (pausePage == P_PARTY && in.accept && (boxes.Supported() || items.Supported() || set.Get("move_advice") != "0")))
        {
            if (BoxesInput(in)) return;
        }
        if (pausePage == P_FLY && in.accept && pause.selected >= 0 && pause.selected < (int)pause.items.size() && pause.items[pause.selected].label == "FLY ON")
        {
            if (followState == 0) FollowFind();
            GoPage(P_FLYMON, ("MON " + std::to_string(FlyMonChosen())).c_str());
            return;
        }
        if (pausePage == P_FLYMON)
        {
            if (in.back) { GoPage(P_FLY, "FLY ON"); return; }
            if (in.accept && pause.selected >= 0 && pause.selected < (int)pause.items.size())
            {
                const std::string& l = pause.items[pause.selected].label;
                if (l == "BACK") { GoPage(P_FLY, "FLY ON"); return; }
                if (l.rfind("MON ", 0) == 0)
                {
                    set.values["fly_on"] = "any";
                    set.values["fly_on_mon"] = l.substr(4);
                    set.Refresh();
                    set.Save();
                    GoPage(P_FLY, "FLY ON");
                }
            }
            return;
        }
        if (pausePage == P_FLY && in.accept && pause.selected >= 0 && pause.selected - (flightRec ? 2 : 0) < (int)flyT.towns.size() && pause.selected - (flightRec ? 2 : 0) >= 0)
        {
            flySec = flyT.towns[pause.selected - (flightRec ? 2 : 0)];
            flyStage = 1;
            flyWait = 0;
            Resume();
            return;
        }
        if (pausePage != P_COMP)
        {
            if (in.back || (in.accept && pause.selected >= 0 && pause.selected < (int)pause.items.size() && pause.items[pause.selected].label == "BACK"))
                GoPage(P_COMP, pausePage == P_PARTY ? "PARTY" : pausePage == P_BAG ? "BAG" : pausePage == P_PLACE ? "LOCATION" : pausePage == P_BATTLE ? "BATTLE INFO" : pausePage == P_FLY ? "FLY" : pausePage == P_BOXES ? "BOXES" : "GUIDE");
            return;
        }
        if (in.back) { GoPage(P_ROOT, "COMPANION"); return; }
        if (!in.accept || pause.selected < 0 || pause.selected >= (int)pause.items.size()) return;
        const std::string item = pause.items[pause.selected].label;
        if (item == "PARTY") GoPage(P_PARTY, "");
        else if (item == "BOXES") { ReadCompanion(); GoPage(P_BOXES, ""); }
        else if (item == "BAG") GoPage(P_BAG, "");
        else if (item == "LOCATION") GoPage(P_PLACE, "");
        else if (item == "BATTLE INFO") { if (comp.inBattle) GoPage(P_BATTLE, ""); }
        else if (item == "GUIDE") { if (!guideShown.empty()) GoPage(P_GUIDE, ""); }
        else if (item == "FLY")
        {
            LoadDex();
            flyT = fly.Now();
            if (set.Get("fly_on") == "pokemon" && followState == 0) FollowFind();
            if (flyT.result != GbaFly::OK) Toast(GbaFly::Why(flyT.result), 3000);
            else if (flyT.towns.empty()) Toast("NO TOWNS TO FLY TO YET", 3000);
            else GoPage(P_FLY, "");
        }
        else if (item == "BACK") GoPage(P_ROOT, "COMPANION");
    }
    void DexTypingOff()
    {
        if (!dexTyping) return;
        dexTyping = false;
        SDL_StopTextInput();
        BuildPause();
    }
    void PopDexChar()
    {
        if (dexQuery.empty()) return;
        dexQuery.pop_back();
        while (!dexQuery.empty() && ((unsigned char)dexQuery.back() & 0xC0) == 0x80) dexQuery.pop_back();
        BuildPause();
    }
    static const std::vector<const char*>& DexKeyRows()
    {
        static const std::vector<const char*> rows = { "1234567890", "QWERTYUIOP", "ASDFGHJKL", "ZXCVBNM" };
        return rows;
    }
    // POKEDEX's SEARCH keyboard: a key typed, SPACE, DELETE, or SEARCH (the list, on its first match).
    // A keyboard's own keys type too; Enter on it is SEARCH, Backspace DELETE.
    void DexKeysInput(const MenuIn& in)
    {
        auto done = [&]() {
            DexTypingOff();
            pausePage = P_DEX;
            BuildPause();
            pause.selected = dexRows.size() > 1 ? 1 : 0;
        };
        if (in.erase) { PopDexChar(); return; }
        if (in.submit) { done(); return; }
        if (in.back) { DexTypingOff(); pausePage = P_DEX; BuildPause(); pause.selected = 0; return; }
        if (!in.accept || pause.selected < 0 || pause.selected >= (int)pause.items.size()) return;
        const std::string l = pause.items[pause.selected].label;
        if (l == "Search") { done(); return; }
        if (l == "Delete") { PopDexChar(); return; }
        if (dexQuery.size() < 24) dexQuery += l == "Space" ? std::string(" ") : l;
        BuildPause();
    }
    // POKEDEX's pages: A on a row opens its entry; B goes back (the entry to the list, on its row).
    void DexInput(const MenuIn& in)
    {
        if (in.menu) { DexTypingOff(); Resume(); return; }
        if (pausePage == P_DEXKEYS) { DexKeysInput(in); return; }
        if (pausePage == P_DEXENTRY)
        {
            if (in.back)
            {
                pausePage = P_DEX;
                BuildPause();
                for (size_t i = 0; i < dexRows.size(); i++) if (dexRows[i] == dexSpecies) pause.selected = (int)i;
            }
            return;
        }
        if (in.back)
        {
            // (B first clears a search, then goes back.)
            if (!dexQuery.empty()) { dexQuery.clear(); BuildPause(); pause.selected = 0; return; }
            GoPage(P_ROOT, "POKEDEX");
            return;
        }
        if (in.accept && pause.selected == 0)
        {
            // (SEARCH: the keyboard page, on its first key; a keyboard's own keys type there too. Not
            // Android's own keyboard, which would cover it.)
            dexTyping = true;
#if defined(SSR_IOS)
            if (IosHardwareKeyboard()) SDL_StartTextInput(); // (an iPhone's: only with a keyboard; iOS's own would cover it)
#elif !defined(__ANDROID__)
            SDL_StartTextInput();
#endif
            pausePage = P_DEXKEYS;
            BuildPause();
            pause.selected = 0;
            return;
        }
        if (!in.accept || pause.selected <= 0 || pause.selected >= (int)dexRows.size()) return;
        dexSpecies = dexRows[pause.selected];
        GoPage(P_DEXENTRY, "");
    }
    // Another page of the pause menu, on the row named.
    void GoPage(PausePage page, const char* row)
    {
        pausePage = page;
        BuildPause();
        pause.selected = 0;
        for (size_t j = 0; j < pause.items.size(); j++)
            if (pause.items[j].label == row) pause.selected = (int)j;
    }
    void ResetGame()
    {
        core->reset(core);
        videoGen++;
        zoomGen++;
        shiny.Reset();
        pk_wide_reset();
        camera.Reset();
#ifdef GBAW_CHEATS
        cheats.Reset();
#endif
        if (raReady && ra && ra->reset) ra->reset(ra->ud);
        Resume();
    }
    // LINK CABLE: another of the games started beside this one, joined to it (its ROM as the GBA had it, with no
    // widescreen patch; its own save, copied in from beside its ROM the first time as this one's is).
    // A game's name as the game list shows it: FireRed, Monomyth (not POKEMON FIRERED, MONOMYTH_V1_0).
    static std::string CableName(const Games::Game& o)
    {
        const HackNames::Hack* hack = HackNames::ForPatch(o.patch);
        if (hack && HackNames::IsThatHack(*hack, o.sha1, o.fileName, o.name)) return hack->name;
        static const char* const own[][2] = { { "firered", "FireRed" }, { "leafgreen", "LeafGreen" }, { "emerald", "Emerald" }, { "ruby", "Ruby" }, { "sapphire", "Sapphire" } };
        if (o.known)
            for (const auto& k : own)
                if (o.key.rfind(k[0], 0) == 0) return k[1];
        std::string n = o.name;
        for (const char* p : { "POKEMON ", "Pokemon ", "POKEMON_" })
            if (n.rfind(p, 0) == 0) { n = n.substr(strlen(p)); break; }
        bool start = true;
        for (char& ch : n)
        {
            if (ch == '_') ch = ' ';
            ch = (char)(start ? toupper((unsigned char)ch) : tolower((unsigned char)ch));
            start = ch == ' ' || ch == '-';
        }
        return n;
    }
    void LinkTo(const Games::Game& o)
    {
        std::vector<uint8_t> wide, plain;
        std::string error;
        if (!Games::Prepare(o, wide, error, &plain, false)) { Toast(error); return; }
        const std::string sv = getenv("SSR_NO_GAME_FOLDERS") ? saves + "/" + o.key + ".sav" : saves + "/" + GameFolders::GbaFolderFor(saves, o.key, o.name, o.fileName) + "/" + GameFolders::kSave;
        if (!Games::Exists(sv) && Games::Exists(Games::SaveBeside(o)))
        {
            std::vector<uint8_t> s;
            if (Games::ReadFile(Games::SaveBeside(o), s, 1 << 20)) Games::WriteFile(sv, s);
        }
        if (!cable.Start(core, plain.empty() ? wide : plain, sv, CableName(o), error)) { Toast(error); return; }
        Toast(UiLang::F("{0} IS JOINED BY THE CABLE", { CableName(o) }));
        Resume();
    }
    // SETTINGS (links to DISPLAY, SOUND, CONTROLS, and RESET GAME) and the two questions.
    void HubPageInput(const MenuIn& in)
    {
        if (in.menu)
        {
            Resume();
            return;
        }
        const int n = (int)pause.items.size();
        const std::string item = pause.selected >= 0 && pause.selected < n ? pause.items[pause.selected].label : std::string();
        if (pausePage == P_LINK)
        {
            if (in.back || (in.accept && item == "BACK")) { GoPage(P_SETTINGS, "LINK CABLE"); return; }
            if (!in.accept) return;
            if (item == "SWITCH PLAYER") { cable.controlP2 = !cable.controlP2; holdKeys = true; Resume(); }
            else if (item == "UNPLUG THE CABLE") { cable.Stop(); Toast("THE CABLE IS UNPLUGGED"); BuildPause(); pause.selected = 0; }
            else if (!cable.on && pause.selected >= 0 && pause.selected < (int)linkChoices.size()) LinkTo(games[linkChoices[pause.selected]]);
            return;
        }
        if (pausePage == P_SAVE || pausePage == P_LOAD)
        {
            const bool saving = pausePage == P_SAVE;
            if (in.accept && cable.on && item != "BACK") { Toast("UNPLUG THE LINK CABLE FIRST"); return; } // (a state would leave the two games out of step)
            if (in.back || (in.accept && item == "BACK")) GoPage(P_ROOT, saving ? "SAVE STATE" : "LOAD STATE");
            else if (in.accept && !saving && item == "RETRY LAST BATTLE")
            {
                LoadStateFile(BattleRetryPath());
                Resume();
            }
            else if (in.accept && pause.selected < StateSlots)
            {
                if (!saving && StateDate(pause.selected).empty()) return;
                if (saving) SaveState(pause.selected);
                else LoadState(pause.selected);
                Resume();
            }
            return;
        }
        if (pausePage == P_SETTINGS)
        {
            if (in.back || (in.accept && item == "BACK")) GoPage(P_ROOT, "SETTINGS");
            else if (!in.accept) return;
            else if (item == "DISPLAY" || item == "SOUND" || item == "CONTROLS" || item == "GAMEPLAY")
            {
                pausePage = item == "DISPLAY" ? P_DISPLAY : item == "SOUND" ? P_SOUND : item == "GAMEPLAY" ? P_GAMEPLAY : P_CONTROLS;
                BuildPause();
                pause.selected = 0;
            }
            else if (item == "RESET GAME") GoPage(P_RESET, "CANCEL");
            else if (item == "LINK CABLE")
            {
                pausePage = P_LINK;
                BuildPause();
                pause.selected = 0;
            }
            return;
        }
        const bool quitting = pausePage == P_QUIT;
        if (in.back || (in.accept && item == "CANCEL"))
        {
            if (quitting) GoPage(P_ROOT, "QUIT");
            else GoPage(P_SETTINGS, "RESET GAME");
            return;
        }
        if (!in.accept) return;
        if (quitting) Stop();
        else ResetGame();
    }

    static const char* SettingIcon(const char* key, int& icon)
    {
        using namespace GbaGlass;
        static const struct { const char* key; int icon; } icons[] = {
            { "widescreen", IC_RATIO }, { "fullscreen", IC_FULLSCREEN }, { "scaling", IC_EXPAND }, { "hd_filter", IC_SPARKLE },
            { "lcd", IC_GRID }, { "colour", IC_MONITOR }, { "zoom", IC_EXPAND }, { "zoom_text", IC_EXPAND }, { "repel_prompt", IC_INFO }, { "show_fps", IC_GAUGE }, { "volume", IC_SPEAKER }, { "ff_mute", IC_FAST },
            { "gba_start", IC_PAD }, { "buttons", IC_PAD }, { "ff_speed", IC_FAST }, { "fast_button", IC_FAST }, { "fast_lock", IC_FAST },
            { "auto_state", IC_SAVE }, { "auto_resume", IC_LOAD },
            { "instant_text", IC_INFO }, { "reusable_tms", IC_CHIP }, { "no_hms", IC_CHIP }, { "exp_share", IC_POKEBALL }, { "shiny_alert", IC_SPARKLE }, { "item_popups", IC_INFO }, { "move_advice", IC_INFO }, { "egg_preview", IC_POKEBALL }, { "quick_hatch", IC_POKEBALL }, { "level_cap", IC_CHIP }, { "run_indoors", IC_FAST }, { "wild_encounters", IC_GLOBE }, { "shiny_odds", IC_SPARKLE }, { "battle_speed", IC_FAST }, { "text_speed", IC_FAST }, { "bike_speed", IC_FAST }, { "surf_speed", IC_FAST }, { "day_night", IC_SPARKLE }, { "follower", IC_POKEBALL }, { "nav_style", IC_GRID } };
        icon = IC_GEAR;
        for (const auto& i : icons)
            if (!strcmp(i.key, key)) icon = i.icon;
        return key;
    }
    std::string ShownOf(const char* key) const
    {
        for (const Setting& s : SettingsList())
            if (!strcmp(s.key, key)) return set.Shown(s);
        return std::string();
    }

    // The page of the pause menu that is open, as the DS games' menu draws it (gba_glass.h): the
    // first page as tiles, the others as settings pages with a preview, the questions as cards.
    void BuildGlass()
    {
        using namespace GbaGlass;
        Page& g = glass;
        g.items.clear();
        g.dex.clear();
        g.mons.clear();
        g.place.clear(); g.map.clear(); g.mapW = g.mapH = 0; g.markerX = g.markerY = -1;
        glassRow.clear();
        g.style = PAGE;
        g.icon = -1;
        g.tall = false;
        g.slotGrid = false;
        g.keyGrid = false; // (SEARCH POKEDEX's keyboard: only on its own page, not left on the next one)
        g.title.clear();
        g.note.clear();
        g.headerNote.clear();
#ifdef GBAW_PHONE
        g.touchRows = 1.5f; // (rows big enough for a finger)
#endif
        auto put = [&](const Item& it, int row) {
            g.items.push_back(it);
            glassRow.push_back(row);
        };
        auto page = [&](const char* title, int icon) {
            g.title = title;
            g.icon = icon;
            Item b;
            b.label = "BACK";
            b.kind = BACK;
            put(b, -1);
        };
        auto link = [&](int row, const char* label, int icon, const std::string& value, const char* sub, const char* desc) {
            Item it;
            it.label = label;
            it.kind = LINK;
            it.icon = icon;
            it.value = value;
            it.info = true;
            it.sub = sub;
            it.desc = desc;
            put(it, row);
        };
        const int n = (int)pause.items.size();
        g.hint = Hint("ENTER: SELECT   ESC: BACK", "A: SELECT   B: BACK", "TAP: CHOOSE   OUTSIDE: BACK");
        if (pausePage == P_ROOT)
        {
            g.style = TILES;
            g.title = game.name;
            g.hint = Hint("ENTER: SELECT   ESC: RESUME", "A: SELECT   B: RESUME", "TAP: CHOOSE   OUTSIDE: RESUME");
            for (int i = 0; i < n; i++)
            {
                const std::string& l = pause.items[i].label;
                Item t;
                t.label = l;
                t.value = pause.items[i].value;
                if (l == "RESUME") t.icon = IC_PLAY;
                else if (l == "SAVE STATE") t.label = "SAVE", t.icon = IC_SAVE;
                else if (l == "LOAD STATE") t.label = "LOAD", t.icon = IC_LOAD;
                else if (l == "CHEATS")
                {
                    t.icon = IC_CHEATS;
#ifdef GBAW_CHEATS
                    t.disabled = !cheats.Active();
#else
                    t.disabled = true;
#endif
                }
                else if (l == "FAST FORWARD") t.icon = IC_FAST;
                else if (l == "RETROACHIEVEMENTS") t.label = "ACHIEVEMENTS", t.icon = IC_TROPHY, t.disabled = !raReady;
                else if (l == "POKEDEX") t.icon = IC_POKEBALL, t.disabled = gb; // (Gen 1 and 2: no Pokedex yet)
                else if (l == "COMPANION") t.icon = IC_PEOPLE, t.disabled = !compConfig;
                else if (l == "SETTINGS") t.icon = IC_GEAR;
                else if (l == "QUIT") t.label = "QUIT GAME", t.icon = IC_POWER;
                put(t, i);
            }
        }
        else if (pausePage == P_SETTINGS)
        {
            page("SETTINGS", IC_GEAR);
            g.tall = true;
            for (int i = 0; i < n; i++)
            {
                const std::string& l = pause.items[i].label;
                if (l == "DISPLAY")
                    link(i, "DISPLAY", IC_MONITOR, ShownOf("widescreen"), "Aspect ratio, scaling, filters",
                         "The shape of the picture, how the GBA's small picture is enlarged, the HD filter, the LCD effect, colour correction and the FPS counter.");
                else if (l == "SOUND")
                    link(i, "SOUND", IC_SPEAKER, ShownOf("volume"), "Volume, fast forward sound", "The game's volume, and whether its sound carries on while fast forwarding.");
                else if (l == "CONTROLS")
                    link(i, "CONTROLS", IC_PAD, ShownOf("ff_speed"), "START button, fast forward",
                         "What a controller's START does, how the buttons are named, and fast forward's speed and button.");
                else if (l == "GAMEPLAY")
                    link(i, "GAMEPLAY", IC_SPARKLE, "", "Instant text, reusable TMs, wild encounters",
                         "Changes to how the game plays, made in the running game only: instant text, TMs kept after use, running indoors and how many wild Pok\xC3\xA9" "mon turn up.");
                else if (l == "LINK CABLE")
                    link(i, "LINK CABLE", IC_PEOPLE, cable.on ? cable.name : "", "Trade and battle with another of your games",
                         "Runs another of your GBA games beside this one, joined by a link cable, so the two can trade or battle at a Pok\xC3\xA9mon Center's Cable Club. Each keeps its own save.");
                else if (l == "RESET GAME")
                    link(i, "RESET GAME", IC_REWIND, "", "Start again from the title screen", "Restarts the game. Progress since your last save in the game will be lost.");
            }
        }
        else if (pausePage == P_LINK)
        {
            page("LINK CABLE", IC_PEOPLE);
            for (int i = 0; i < n; i++)
            {
                const std::string& l = pause.items[i].label;
                if (l == "BACK") continue;
                if (l == "SWITCH PLAYER")
                    link(i, "SWITCH PLAYER", IC_PAD, pause.items[i].value, "Which game your buttons play",
                         "Your buttons play one game at a time: switch to move in the other. The one you play fills the screen; the other shows in the corner.");
                else if (l == "UNPLUG THE CABLE")
                    link(i, "UNPLUG THE CABLE", IC_POWER, "", "Stop the second game", "Stops the second game. Save in it first: what it did since its last save is lost.");
                else if (l == "PLAYER 2" || l == "NO OTHER GBA GAMES")
                {
                    Item it;
                    it.label = l;
                    it.kind = PLAIN;
                    it.value = pause.items[i].value;
                    put(it, i);
                }
                else
                    link(i, l.c_str(), IC_PEOPLE, UiLang::Tr("CONNECT"), "Join it by the cable",
                         "Starts this game beside yours, joined by a link cable. Go upstairs in a Pok\xC3\xA9mon Center in both to trade or battle.");
            }
        }
        else if (pausePage == P_SAVE || pausePage == P_LOAD)
        {
            const bool saving = pausePage == P_SAVE;
            // (As the DS games' SAVE and LOAD: the ten slots as cards, each its picture and when it was saved.)
            page(saving ? "SAVE" : "LOAD", saving ? IC_SAVE : IC_LOAD);
            g.slotGrid = true;
            for (int i = 0; i < n && i < StateSlots; i++)
            {
                Item it;
                it.label = pause.items[i].label;
                it.value = pause.items[i].value;
                it.kind = SLOT;
                it.disabled = !saving && it.value.empty();
                it.thumb = slotThumb[i];
                it.thumbW = slotThumbW[i];
                it.thumbH = slotThumbH[i];
                put(it, i);
            }
            for (int i = StateSlots; i < n; i++)
                if (pause.items[i].label == "RETRY LAST BATTLE")
                {
                    // (As the DS games' LOAD: a pill over the slots.)
                    Item it;
                    it.label = pause.items[i].label;
                    it.value = pause.items[i].value;
                    it.kind = LINK;
                    it.icon = IC_REWIND;
                    it.desc = "Back to the start of the last battle, to try it again. Your in-game save stays as it is.";
                    put(it, i);
                }
        }
        else if (pausePage == P_QUIT || pausePage == P_RESET)
        {
            const bool quitting = pausePage == P_QUIT;
            g.style = DIALOG;
            g.icon = quitting ? IC_POWER : IC_REWIND;
            g.title = quitting ? "QUIT GAME?" : "RESET GAME?";
            g.note = "Progress since your last save in the game will be lost.";
            for (int i = 0; i < n; i++)
            {
                Item it;
                it.label = pause.items[i].label;
                put(it, i);
            }
        }
#ifdef GBAW_EMBEDDED
        else if (pausePage == P_KEYS)
        {
            page("KEYS AND BUTTONS", IC_PAD);
            for (int i = 0; i < n; i++)
            {
                if (pause.items[i].label == "BACK") continue;
                Item it;
                it.label = pause.items[i].label;
                it.value = pause.items[i].value;
                it.icon = IC_PAD;
                if (i == 0)
                {
                    it.kind = PICKER;
                    it.choices = { "KEYBOARD", "CONTROLLER" };
                    it.choice = keysPad ? 1 : 0;
                    it.desc = "Which to change below: the keyboard's keys or a controller's buttons.";
                }
                else
                {
                    it.kind = LINK;
                    it.desc = it.label == "RESET ALL" ? (keysResetAsk ? "Choose it again to put every key and button back as Fulldex first had them. Anything else leaves them as they are."
                                                                      : "Put every key and button back as Fulldex first had them. Asks first.")
                            : keysPad ? "Choose it, then press the button to use. Wait 5 seconds to leave it as it was."
                                      : "Choose it, then press the key to use. Esc leaves it as it was.";
                }
                put(it, i);
            }
        }
#endif
        else if (IsSettingsPage())
        {
            page(SettingsPageName(),
                 pausePage == P_DISPLAY ? IC_MONITOR : pausePage == P_SOUND ? IC_SPEAKER : pausePage == P_GAMEPLAY ? IC_SPARKLE : IC_PAD);
            for (int i = 0; i < n; i++)
            {
                if (pause.items[i].label == "BACK") continue;
                Item it;
                it.label = pause.items[i].label;
                it.value = pause.items[i].value;
                if (i < (int)pageSettings.size())
                {
                    const Setting& s = *pageSettings[i];
                    SettingIcon(s.key, it.icon);
                    it.desc = s.text;
                    for (size_t j = 0; j < s.values.size(); j++)
                    {
                        it.choices.push_back(s.values[j].second);
                        if (s.values[j].second == it.value) it.choice = (int)j;
                    }
                    const bool onOff = s.values.size() == 2 &&
                        ((s.values[0].second == "OFF" && s.values[1].second == "ON") || (s.values[0].second == "ON" && s.values[1].second == "OFF"));
                    if (onOff)
                    {
                        // (Off is the left pill and On the right, whichever the setting keeps first.)
                        it.kind = TOGGLE;
                        it.choices = { "OFF", "ON" };
                        it.choice = it.value == "ON" ? 1 : 0;
                    }
                    else
                    {
                        it.kind = PICKER;
                        if (!strcmp(s.key, "volume")) it.slider = std::max(0, it.choice);
                    }
                }
                else
                {
                    // (TOUCH CONTROLS, on a phone: opens the layout's editor. KEYS AND BUTTONS: its page.)
                    it.kind = LINK;
                    it.icon = IC_PAD;
                    it.info = true;
                    it.desc = it.label == "KEYS AND BUTTONS" ? "Change which key or button does what: the DS's buttons, and Fulldex's own (pause menu, fast forward, swap screens, save and load state)." : "Move and resize the buttons on the screen.";
                }
                put(it, i);
            }
        }
        else if (pausePage == P_COMP)
        {
            // (A settings page of links, as the DS games' COMPANION: each with what the game holds now.)
            page("COMPANION", IC_PEOPLE);
            g.tall = true;
            std::string place = dex.PlaceOf(comp.mapGroup, comp.mapNum);
            int itemCount = 0;
            for (const auto& p : comp.pockets) itemCount += (int)p.second.size();
            for (int i = 0; i < n; i++)
            {
                const std::string& l = pause.items[i].label;
                if (l == "PARTY") link(i, "PARTY", IC_PEOPLE, std::to_string(comp.party.size()), "Your team as it is now", "Your team as it is now. Choose one for its stats, nature, ability and moves.");
                else if (l == "BAG") link(i, "BAG", IC_LOAD, std::to_string(itemCount) + " KINDS", "Every pocket of your bag", "Every pocket of your bag and how many of each item. Choose one to use it, or to give it to a Pok\xC3\xA9" "mon to hold.");
                else if (l == "LOCATION") link(i, "LOCATION", IC_GLOBE, place.empty() ? std::string("-") : DexTitle(place), "Where you are and what lives there", "Where you are, and the wild Pok\xC3\xA9" "mon of this place: how you find each and its levels.");
                else if (l == "BATTLE INFO")
                {
                    link(i, "BATTLE INFO", IC_FAST, comp.inBattle ? std::string("IN BATTLE") : std::string("-"), "The foe and your moves against it",
                         "In a battle: the foe's types, ability and HP, and how hard each of your Pok\xC3\xA9" "mon's moves hits it.");
                    g.items.back().disabled = !comp.inBattle;
                    if (!comp.inBattle) g.items.back().tip = "Open it from the pause menu during a battle.";
                }
                else if (l == "BOXES")
                    link(i, "BOXES", IC_LOAD, "", "Your PC's boxes, live", "Every box in your PC as it is now. Choose a Pok\xC3\xA9" "mon to take it into your party or swap it with one there; in PARTY, choose one to put it in a box. As the game's own PC does it, on the field.");
                else if (l == "FLY")
                    link(i, "FLY", IC_GLOBE, "", "Fly to a town you have been to", "Fly to a town you have been to, as the move does: the game plays its own Fly. A Pok\xC3\xA9" "mon in your party must know Fly, and you need its badge.");
                else if (l == "GUIDE")
                {
                    const size_t pages = GbaGuides::For(gameCode.c_str()).size();
                    link(i, "GUIDE", IC_INFO, std::to_string(pages) + " PAGES", "Where things are and how things work",
                         "Answers to common questions: where the key items and HMs are, which badge unlocks which HM, and how the game works. Each answer stays hidden until you choose it.");
                    g.items.back().disabled = !pages;
                }
            }
        }
        else if (pausePage == P_PARTY)
        {
            // (Each one a tall row with its picture; its card beside the list, as the DS games' PARTY.)
            page("PARTY", IC_PEOPLE);
            g.tall = true;
            for (size_t i = 0; i < comp.party.size(); i++) g.mons.push_back(MonCardFor((int)i));
            for (int i = 0; i < n; i++)
            {
                if (pause.items[i].label == "BACK" || i >= (int)g.mons.size()) continue;
                Item it;
                it.label = g.mons[i].name;
                it.value = g.mons[i].egg ? "EGG" : "LV " + std::to_string(g.mons[i].level);
                it.sub = g.mons[i].egg ? "" : std::to_string(g.mons[i].hp) + " / " + std::to_string(g.mons[i].maxHp) + " HP";
                it.info = true;
                it.kind = LINK; // (A opens its page: a plain row takes no A, so only a tap did)
                it.monCard = i;
                put(it, i);
            }
        }
        else if (pausePage == P_BOXES || pausePage == P_BOXMON || pausePage == P_PARTYMON)
        {
            BoxesGlass(g, n, page, put);
        }
        else if (pausePage == P_ITEM || pausePage == P_ITEMMON || pausePage == P_ITEMMOVE)
        {
            ItemsGlass(g, n, page, put);
        }
        else if (pausePage == P_FLY)
        {
            // (The towns the game's own Fly map would list now.)
            page("FLY", IC_GLOBE);
            const int first = flightRec ? 2 : 0;
            if (flightRec && n > 1)
            {
                Item it;
                it.label = "Free Flight";
                it.kind = LINK;
                it.icon = IC_SPARKLE;
                it.desc = "Fly over the map yourself: the D-pad steers, A held goes faster, B lands on the nearest place you can stand.";
                put(it, 0);
                Item on;
                on.label = "Fly On";
                on.value = FlyOnLabel();
                on.kind = LINK;
                on.icon = IC_POKEBALL;
                on.desc = "Choose any Pok\xC3\xA9" "mon to carry you in Free Flight. Its sprite comes from your HeartGold or SoulSilver; Emerald's own for Lugia, Ho-Oh, Rayquaza and the rest of its legendaries.";
                put(on, 1);
            }
            for (int i = first; i < n && i - first < (int)flyT.towns.size(); i++)
            {
                Item it;
                const int sec = flyT.towns[i - first];
                const std::string name = dex.Ready() ? dex.MapsecName(sec) : std::string();
                it.label = name.empty() ? "TOWN " + std::to_string(sec) : DexTitle(name);
                it.kind = LINK;
                it.icon = IC_GLOBE;
                it.desc = "Fly here.";
                put(it, i);
            }
        }
        else if (pausePage == P_FLYMON)
        {
            page("FLY ON", IC_POKEBALL);
            const int chosen = FlyMonChosen();
            const bool any = set.Get("fly_on") == "any";
            // (The row's Pokemon in the preview, as it will carry you.)
            if (pause.selected >= 0 && pause.selected < n && pause.items[pause.selected].label.rfind("MON ", 0) == 0)
            {
                const int nat = std::atoi(pause.items[pause.selected].label.c_str() + 4);
                const MountPic& mp = MountPicture(nat);
                GbaGlass::DexCard d;
                d.id = nat;
                d.name = MonName(nat);
                d.desc = mp.px.empty() ? (followState == 1 ? "Looking for HeartGold or SoulSilver..." : "No sprite for this one: you would fly on the bird.")
                                       : mp.emerald ? "Fly on this one. Its sprite is this game's own." : "Fly on this one. Its sprite is HeartGold's.";
                d.pic = mp.px; d.picW = mp.w; d.picH = mp.h;
                g.dex.push_back(std::move(d));
            }
            for (int i = 0; i < n; i++)
            {
                const std::string& l = pause.items[i].label;
                if (l.rfind("MON ", 0) != 0) continue;
                const int nat = std::atoi(l.c_str() + 4);
                Item it;
                const std::string name = MonName(nat);
                it.label = std::to_string(nat) + "  " + (name.empty() ? std::string("?") : name);
                it.value = any && nat == chosen ? "CHOSEN" : "";
                it.kind = LINK;
                it.icon = IC_POKEBALL;
                it.desc = "Fly on this one.";
                if (i == pause.selected && !g.dex.empty()) { it.dexCard = 0; it.desc.clear(); }
                put(it, i);
            }
        }
        else if (pausePage == P_GUIDE)
        {
            // (Each question a row; its hint in the preview until it is chosen, then its answer.)
            page("GUIDE", IC_INFO);
            const auto& gd = GbaGuides::For(gameCode.c_str());
            for (int i = 0; i < n && i < (int)gd.size(); i++)
            {
                Item it;
                it.label = gd[i].title;
                const bool shown = i < (int)guideShown.size() && guideShown[i];
                it.value = shown ? "SHOWN" : "";
                it.kind = LINK;
                it.icon = IC_INFO;
                it.desc = shown ? gd[i].answer : (gd[i].hint[0] ? std::string("Hint: ") + gd[i].hint : std::string("A to show the answer."));
                if (!shown) it.tip = "A to show the answer.";
                put(it, i);
            }
        }
        else if (pausePage == P_BAG || pausePage == P_PLACE || pausePage == P_BATTLE)
        {
            page(pausePage == P_BAG ? "BAG" : pausePage == P_PLACE ? "LOCATION" : "BATTLE INFO", pausePage == P_BAG ? IC_LOAD : pausePage == P_PLACE ? IC_GLOBE : IC_FAST);
            std::vector<int> teamCard(comp.foeParty.size(), -1);
            if (pausePage == P_BATTLE && comp.inBattle)
            {
                g.mons.push_back(FoeCard());
                for (int v : battleRowTeam)
                    if (v >= 0 && v < (int)comp.foeParty.size())
                    {
                        g.mons.push_back(MonCardOf(comp.foeParty[v], v < (int)foeTeamPics.size() && foeTeamPics[v].Ready() ? &foeTeamPics[v] : nullptr));
                        teamCard[v] = (int)g.mons.size() - 1;
                    }
            }
            // (LOCATION: the place and the region's map with you on it beside every row.)
            GbaDex::Data::RegionPicture region;
            if (pausePage == P_PLACE)
            {
                region = dex.Region(comp.mapGroup, comp.mapNum);
                g.place = DexTitle(dex.PlaceOf(comp.mapGroup, comp.mapNum));
                if (region.ok) { g.map = std::move(region.px); g.mapW = region.w; g.mapH = region.h; g.markerX = region.markerX; g.markerY = region.markerY; }
            }
            if (pausePage == P_BAG && comp.money >= 0) g.headerNote = "MONEY " + std::to_string(comp.money);
            for (int i = 0; i < n; i++)
            {
                const std::string& l = pause.items[i].label;
                if (l == "BACK") continue;
                Item it;
                if (!l.empty() && l[0] == '#') { it.label = l.substr(1); it.kind = SECTION; it.icon = pausePage == P_BAG ? IC_LOAD : pausePage == P_PLACE ? IC_GLOBE : IC_FAST; put(it, -1); continue; }
                it.label = l;
                it.value = pause.items[i].value;
                it.info = true;
                if (pausePage == P_BAG && i < (int)bagRowIds.size() && bagRowIds[i] && items.Supported() && (items.CanUse(bagRowIds[i]) || items.CanGive(bagRowIds[i]) || items.CanTeach(bagRowIds[i])))
                {
                    const int id = bagRowIds[i];
                    it.kind = LINK;
                    it.info = false;
                    it.desc = items.CanTeach(id) ? "Teach it to a Pok\xC3\xA9" "mon, on the game's own TM screen." : items.CanUse(id) && items.CanGive(id) ? "Use it, or give it to a Pok\xC3\xA9" "mon to hold." : items.CanUse(id) ? "Use it." : "Give it to a Pok\xC3\xA9" "mon to hold.";
                }
                if (!g.mons.empty()) it.monCard = 0; // (BATTLE INFO: the foe's card beside every row)
                if (pausePage == P_BATTLE && i < (int)battleRowTeam.size() && battleRowTeam[i] != -1)
                    it.monCard = battleRowTeam[i] >= 0 ? teamCard[battleRowTeam[i]] : -1;   // (the foe's team: each its own; unseen none)
                if (pausePage == P_PLACE) it.placeCard = true;
                put(it, i);
            }
        }
        else if (pausePage == P_DEXKEYS)
        {
            page("SEARCH POKEDEX", IC_SEARCH);
            g.keyGrid = true;
            g.keyText = dexQuery;
            g.keyPrompt = "A Pok\xC3\xA9" "mon's name or number";
            int i = 0;
            for (int r = 0; r < (int)DexKeyRows().size(); r++)
            {
                const int m = (int)strlen(DexKeyRows()[r]);
                for (int c = 0; c < m && i < n; c++, i++)
                {
                    Item it;
                    it.label = pause.items[i].label;
                    it.kind = KEY;
                    it.keyRow = r; it.keyCol = 10 - m + c * 2; it.keySpan = 2;
                    put(it, i);
                }
            }
            const int cols[3][2] = { { 0, 8 }, { 8, 6 }, { 14, 6 } };
            for (int k = 0; k < 3 && i < n; k++, i++)
            {
                Item it;
                it.label = pause.items[i].label;
                it.kind = KEY;
                it.keyRow = 4; it.keyCol = cols[k][0]; it.keySpan = cols[k][1];
                put(it, i);
            }
        }
        else if (pausePage == P_DEX || pausePage == P_DEXENTRY)
        {
            // (A settings page: the rows, and the chosen Pokemon's card beside them, as the DS
            // games' POKEDEX.)
            const bool entry = pausePage == P_DEXENTRY;
            page(entry ? "POKEDEX ENTRY" : "POKEDEX", IC_INFO);
            const int chosen = entry ? dexSpecies : (pause.selected >= 0 && pause.selected < (int)dexRows.size() ? dexRows[pause.selected] : 0);
            if (chosen > 0)
            {
                g.dex.push_back(DexCardFor(chosen));
                if (entry) { char n[16]; snprintf(n, sizeof n, "#%03d", dex.Dex(chosen)); g.headerNote = n; }
            }
            std::string section;
            for (int i = 0; i < n; i++)
            {
                const std::string& l = pause.items[i].label;
                if (l == "BACK") continue;
                Item it;
                it.label = l;
                it.value = pause.items[i].value;
                it.info = entry;
                it.kind = entry ? PLAIN : LINK;
                if (!entry && i == 0)
                {
                    it.icon = IC_SEARCH;
                    it.desc = "Type a Pok\xC3\xA9mon's name or number.";
                    if (!it.value.empty() && !dexTyping) it.tip = "B clears the search.";
                }
                // (The entry's sections: rows whose label starts with "#" head one.)
                if (entry && !l.empty() && l[0] == '#')
                {
                    Item h;
                    h.label = l.substr(1);
                    h.kind = SECTION;
                    h.icon = it.value == "stats" ? IC_GAUGE : it.value == "abilities" ? IC_SPARKLE : it.value == "details" ? IC_NOTE : it.value == "attacks" ? IC_FAST :
                             it.value == "where" ? IC_GLOBE : it.value == "level" ? IC_PLAY : it.value == "machines" ? IC_CHIP : it.value == "egg" ? IC_POKEBALL : IC_INFO;
                    put(h, -1);
                    continue;
                }
                if (!g.dex.empty() && (entry || (i < (int)dexRows.size() && dexRows[i] == chosen))) it.dexCard = 0;
                put(it, i);
            }
        }
#ifdef GBAW_CHEATS
        else if (pausePage == P_CHEATS)
        {
            page("CHEATS", IC_CHEATS);
            if (CheatsOn()) g.headerNote = std::to_string(CheatsOn()) + " ON";
            for (int i = 0; i < n && i < GbaCheats::COUNT; i++)
            {
                Item it;
                it.label = pause.items[i].label;
                it.kind = TOGGLE;
                it.icon = IC_CHEATS;
                it.choices = { "OFF", "ON" };
                it.choice = cheats.Has(i) && cheats.On(i) ? 1 : 0;
                it.value = it.choice ? "ON" : "OFF";
                it.disabled = !cheats.Has(i);
                it.desc = cheats.Has(i) ? GbaCheats::About(i).note : "NOT FOR THIS VERSION OF THE GAME.";
                it.tip = "Achievements pause while any cheat is on.";
                put(it, i);
            }
            for (int i = GbaCheats::COUNT; i < n && i < GbaCheats::COUNT + (int)userCheats.size(); i++)
            {
                const UserCheat& u = userCheats[i - GbaCheats::COUNT];
                Item it;
                it.label = u.name;
                it.kind = TOGGLE;
                it.icon = IC_CHEATS;
                it.choices = { "OFF", "ON" };
                it.choice = u.set && u.set->enabled ? 1 : 0;
                it.value = it.choice ? "ON" : "OFF";
                it.tip = "Achievements pause while any cheat is on.";
                put(it, i);
            }
        }
#endif
        else
        {
            // RetroAchievements' pages: the account, the list, the log in.
            page(pausePage == P_RA ? "RETROACHIEVEMENTS" : pausePage == P_LIST ? "ACHIEVEMENTS" : "LOG IN", IC_TROPHY);
            if (pausePage == P_RA)
            {
                char detail[80] = {};
                if (ra && ra->detail && ra->detail(ra->ud, detail, sizeof detail) && detail[0]) g.headerNote = detail;
            }
            for (int i = 0; i < n; i++)
            {
                const std::string& l = pause.items[i].label;
                if (l == "BACK") continue;
                Item it;
                it.label = l;
                it.value = pause.items[i].value;
                it.info = true;
                it.icon = IC_TROPHY;
                if (pausePage == P_LIST)
                {
                    it.icon = it.value == "DONE" ? IC_TROPHY : IC_INFO;
                    if (i < (int)achDesc.size()) it.desc = achDesc[i];
                }
                else if (pausePage == P_LOGIN)
                {
                    it.icon = i < 2 ? IC_INFO : IC_TROPHY;
                    if (i >= 2) it.kind = LINK;
                    it.desc = i < 2 ? "Type with the keyboard." : i == 2 ? "Log in to RetroAchievements with the name and password typed." : "Back without logging in.";
                    if (i == 1) it.tip = "The password goes to RetroAchievements once and is then forgotten.";
                }
                else if (l == "RETROACHIEVEMENTS")
                {
                    it.kind = TOGGLE;
                    it.info = false;
                    it.choices = { "OFF", "ON" };
                    it.choice = it.value == "ON" ? 1 : 0;
                    it.desc = "Earn RetroAchievements while you play this game.";
                    it.tip = "Achievements pause while any cheat is on.";
                }
                else if (pause.items[i].fixed) it.icon = IC_INFO;
                else it.kind = LINK;
                put(it, i);
            }
        }
        // The item chosen: as it was left on this page, or the one for pause's row.
        if (glassPage != pausePage)
        {
            glassPage = pausePage;
            glassSel = -1;
        }
        const int count = (int)g.items.size();
        if (glassSel < 0 || glassSel >= count)
        {
            glassSel = -1;
            for (int i = 0; i < count && glassSel < 0; i++)
                if (glassRow[i] == pause.selected) glassSel = i;
            for (int i = 0; i < count && glassSel < 0; i++)
                if (g.items[i].kind != BACK && g.items[i].kind != SECTION) glassSel = i;
            if (glassSel < 0) glassSel = 0;
        }
        g.selected = glassSel;
    }

    // FULLDEX NAV. Its apps, in fulldex_nav.h's order.
    enum { NAV_FLY, NAV_PARTY, NAV_PC, NAV_REPEL, NAV_COUNT, NAV_RESET, NAV_MAP, NAV_DEX, NAV_BAG, NAV_APPS };
    std::string NavCountFile() const { return states + "/" + game.key + ".counter"; }
    void NavLoadCount()
    {
        navCountLoaded = true;
        navCount = 0;
        navCountShown = false;
        if (FILE* f = fopen(NavCountFile().c_str(), "r")) { int c = 0, s = 0; if (fscanf(f, "%d %d", &c, &s) >= 1) { navCount = std::max(0, c); navCountShown = s != 0; } fclose(f); }
    }
    void NavSaveCount() const
    {
        const std::string tmp = NavCountFile() + ".tmp";
        if (FILE* f = fopen(tmp.c_str(), "w")) { fprintf(f, "%d %d\n", navCount, navCountShown ? 1 : 0); fclose(f); std::remove(NavCountFile().c_str()); std::rename(tmp.c_str(), NavCountFile().c_str()); }
    }
    // (The strongest Repel in the Bag, as the DS games' Nav takes: Max Repel, Super Repel, Repel; 0 none.)
    int NavRepel() const
    {
        if (!items.Supported()) return 0;
        const auto snapshot = CompanionSnapshot();
        for (int id : { 84, 83, 86 })
            for (const auto& p : snapshot.pockets)
                for (const auto& it : p.second)
                    if (it.id == id && it.quantity > 0) return id;
        return 0;
    }
    bool NavDim(int app) const
    {
        switch (app)
        {
        case NAV_FLY: return !fly.Supported();
        case NAV_REPEL: return !navRepelAvailable;
        case NAV_PARTY: case NAV_PC: case NAV_MAP: case NAV_BAG: return !compConfig;
        default: return false;
        }
    }
    // Each frame the game runs: the watch opened and closed, its keys (the game gets none while it is open), the
    // test's (GBAW_TEST_NAV=<frame>,<app>[,1]: opened at that frame on that app, used 10 frames on), and the count.
    uint32_t NavTick(uint32_t keys)
    {
        if (!navCountLoaded) NavLoadCount();
        static long long testAt = -2;
        static int testSel = 0, testUse = 0;
        if (testAt == -2) { testAt = -1; if (const char* t = getenv("GBAW_TEST_NAV")) { int a = -1; sscanf(t, "%d,%d,%d", &a, &testSel, &testUse); testAt = a; } }
        if (testAt >= 0 && (long long)gameFrames == testAt && !navOpen) { navToggle = true; navSel = std::clamp(testSel, 0, NAV_APPS - 1); }
        // (ENCOUNTERS: a battle starting counts, a moment in, unless its foe has a team, a trainer's.)
        if (compConfig && compConfig->gMain)
        {
            const bool inBattle = (core->busRead8(core, compConfig->gMain + compConfig->inBattleOff) & 2) != 0;
            if (inBattle && !navBattleWas) { navBattleAt = gameFrames + 90; if (!testMode || getenv("GBAW_TEST_RETRY")) SaveBattleRetry(); }
            navBattleWas = inBattle;
            if (navBattleAt && gameFrames >= navBattleAt)
            {
                navBattleAt = 0;
                ReadCompanion();
                if (comp.foeParty.size() <= 1) { navCount++; NavSaveCount(); }
            }
        }
        // (REPEL PROMPT: a Repel wearing off (its steps down to 0) opens the watch on REPEL when the Bag has another.)
        if (!navOpen) navRepelAsk = false;
        static long long testRepelAt = -2; static int testRepelSteps = 0;
        if (testRepelAt == -2) { testRepelAt = -1; if (const char* e = getenv("GBAW_TEST_REPEL")) { int a = -1; sscanf(e, "%d,%d", &a, &testRepelSteps); testRepelAt = a; } }
        if (testRepelAt >= 0 && (long long)gameFrames >= testRepelAt && items.SetRepelSteps(testRepelSteps))
        { fprintf(stderr, "[test] repel steps %d at frame %lld, read back %d\n", testRepelSteps, (long long)gameFrames, items.RepelSteps()); testRepelAt = -1; navRepelWas = testRepelSteps; }
        if (gameFrames % 4 == 0 && items.Supported() && set.hot.repelPrompt && !set.hot.navOff)
        {
            const int now = items.RepelSteps();
            if (now >= 0)
            {
                if (navRepelWas > 0 && navRepelWas <= 4 && now == 0) navRepelDue = true;
                if (now > 0) navRepelDue = false;
                navRepelWas = now;
            }
            // (Due: once its text is closed and the field is free, with another Repel in the Bag.)
            if (navRepelDue && !navOpen && items.FieldFree())
            {
                navRepelDue = false;
                navRepelAvailable = NavRepel() != 0;
                if (navRepelAvailable) { navOpen = true; navSel = NAV_REPEL; navResetAsk = 0; navKeysWas = keys; navRepelAsk = true; }
            }
        }
        if (navToggle)
        {
            navToggle = false;
            navOpen = !navOpen;
            navResetAsk = 0;
            navKeysWas = keys;
            // The watch only needs to know if the player has a Repel. Load the
            // Pokédex and portraits when a companion page is actually chosen.
            if (navOpen) navRepelAvailable = NavRepel() != 0;
            else { holdKeys = true; return 0; }
        }
        if (!navOpen) return keys;
        const uint32_t down = keys & ~navKeysWas;
        navKeysWas = keys;
        auto pressed = [&](GbaKey k) { return ((down >> k) & 1) != 0; };
        int& sel = navSel;
        if (pressed(K_LEFT)) sel = sel % 3 == 0 ? sel + 2 : sel - 1;
        if (pressed(K_RIGHT)) sel = sel % 3 == 2 ? sel - 2 : sel + 1;
        if (pressed(K_UP)) sel = (sel + 6) % NAV_APPS;
        if (pressed(K_DOWN)) sel = (sel + 3) % NAV_APPS;
        if (pressed(K_SELECT) && sel == NAV_COUNT) { navCount = 0; NavSaveCount(); Toast("ENCOUNTERS SET TO 0", 1500); }
        if (pressed(K_B)) { navOpen = false; holdKeys = true; return 0; }
        if (pressed(K_A) || (testUse && testAt >= 0 && (long long)gameFrames == testAt + 10)) NavUse(sel);
        return 0;
    }
    // An app chosen: the page of the pause menu it is (the game paused there), or done at once (REPEL, RESET, ENCOUNTERS).
    void NavUse(int app)
    {
        auto open = [&](PausePage p) { LoadDex(); navOpen = false; OpenPause(); GoPage(p, ""); navReturn = p; };
        auto needCompanion = [&]() { if (!compConfig) Toast("COMPANION ISN'T AVAILABLE FOR THIS GAME"); else ReadCompanion(); return compConfig != nullptr; };
        switch (app)
        {
        case NAV_FLY: // (the Fly page: the towns, and Free Flight)
            if (!fly.Supported()) { Toast("FLY ISN'T AVAILABLE FOR THIS GAME YET"); return; }
            LoadDex();
            flyT = fly.Now();
            if (set.Get("fly_on") == "pokemon" && followState == 0) FollowFind();
            if (flyT.result != GbaFly::OK) { Toast(GbaFly::Why(flyT.result), 3000); return; }
            if (flyT.towns.empty()) { Toast("NO TOWNS TO FLY TO YET", 3000); return; }
            open(P_FLY);
            return;
        case NAV_PARTY: if (needCompanion()) open(P_PARTY); return;
        case NAV_PC: if (needCompanion()) open(P_BOXES); return; // (the boxes, as the PC has them)
        case NAV_MAP: if (needCompanion()) open(P_PLACE); return;
        case NAV_BAG: if (needCompanion()) open(P_BAG); return;
        case NAV_DEX:
            LoadDex();
            if (!dex.Ready() || !dex.count) { Toast("THE POKEDEX ISN'T AVAILABLE FOR THIS GAME"); return; }
            ReadCompanion();
            open(P_DEX);
            return;
        case NAV_REPEL:
        {
            if (!items.Supported()) { Toast("REPEL ISN'T AVAILABLE FOR THIS GAME YET"); return; }
            const int id = NavRepel();
            if (!id) { Toast("NO REPEL IN YOUR BAG"); return; }
            int steps = 0;
            const GbaItems::Result r = items.UseRepel(id, steps);
            if (r != GbaItems::USED) { Toast(GbaItems::Why(r), 2500); return; }
            Toast(ItemName(id) + ": " + std::to_string(steps) + " STEPS WITHOUT WILD POKEMON", 2500);
            navOpen = false;
            holdKeys = true;
            ReadCompanion();
            return;
        }
        case NAV_COUNT: navCountShown = !navCountShown; NavSaveCount(); return; // (ENCOUNTERS on the picture, or not)
        case NAV_RESET: // (A twice within 3 seconds)
            if (navResetAsk && SDL_GetTicks() - navResetAsk < 3000) { navOpen = false; navResetAsk = 0; ResetGame(); }
            else navResetAsk = SDL_GetTicks();
            return;
        }
    }
    // NAV STYLE (Display), as the DS games have it (GBAW_TEST_NAVLOOK=<style>: a test's).
    void NavLook(GbaGlass::Nav& n) const
    {
        const std::string v = set.Get("nav_style");
        n.style = v == "classic" ? 1 : v == "simple" ? 2 : v == "wheel" ? 3 : 0;
        if (const char* t = getenv("GBAW_TEST_NAVLOOK")) n.style = std::clamp(atoi(t), 0, 3);
    }
    // The watch over the game (or ENCOUNTERS on the picture), at the window's size.
    void DrawNav()
    {
        if (!navOpen && !navCountShown) return;
        int ow, oh;
        SDL_GetRendererOutputSize(ren, &ow, &oh);
        bool changed = false;
        const uint32_t* px = nullptr;
        if (navOpen)
        {
            GbaGlass::Nav n;
            n.centre = touchUi; // (in the middle while the touch controls are up, clear of A and B)
            NavLook(n);
            n.sel = navSel;
            n.count = navCount;
            for (int i = 0; i < NAV_APPS; i++) n.dim[i] = NavDim(i);
            if (navResetAsk && SDL_GetTicks() - navResetAsk < 3000) n.label[NAV_RESET] = "A again";
            n.hint = navSel == NAV_COUNT ? std::string("A: ") + (navCountShown ? "HIDE" : "SHOW") + " ON SCREEN   SELECT: SET TO 0   B: CLOSE"
                   : navSel == NAV_RESET ? "A TWICE: RESET THE GAME   B: CLOSE"
                   : navSel == NAV_REPEL && navRepelAsk ? "REPEL WORE OFF   A: USE ANOTHER   B: CLOSE" : "A: USE   B: CLOSE";
            px = GbaGlass::NavDraw(n, ow, oh, changed);
        }
        else px = GbaGlass::NavCount(navCount, ow, oh, changed);
        if (!navTex || navTexW != ow || navTexH != oh)
        {
            if (navTex) SDL_DestroyTexture(navTex);
            navTex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, ow, oh);
            navTexW = ow;
            navTexH = oh;
            if (navTex) SDL_SetTextureBlendMode(navTex, SDL_BLENDMODE_BLEND);
            changed = true;
        }
        if (!navTex || !px) return;
        if (changed || navLastOpen != navOpen) SDL_UpdateTexture(navTex, nullptr, px, ow * 4);
        navLastOpen = navOpen;
        SDL_RenderCopy(ren, navTex, nullptr, nullptr);
    }

    // The glass menu over the game: the game as just drawn is read back once (blurred under the
    // menu), the page drawn at the window's size and shown whole.
    void DrawGlass(int ow, int oh)
    {
        BuildGlass();
        if (glassShotW != ow || glassShotH != oh)
        {
            glassShotW = ow;
            glassShotH = oh;
            glassShot.assign((size_t)ow * oh, 0);
            if (!SDL_RenderReadPixels(ren, nullptr, SDL_PIXELFORMAT_ARGB8888, glassShot.data(), ow * 4)) GbaGlass::Frame(glassShot.data(), ow, oh);
            else GbaGlass::Frame(nullptr, 0, 0); // (a renderer that cannot be read: the menu over the darkened game)
        }
        bool changed = false;
        const uint32_t* px = GbaGlass::Draw(glass, ow, oh, changed);
        if (!glassTex || glassTexW != ow || glassTexH != oh)
        {
            if (glassTex) SDL_DestroyTexture(glassTex);
            glassTex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, ow, oh);
            glassTexW = ow;
            glassTexH = oh;
            if (glassTex) SDL_SetTextureBlendMode(glassTex, SDL_BLENDMODE_BLEND);
            changed = true;
        }
        if (!glassTex) return;
        if (changed) SDL_UpdateTexture(glassTex, nullptr, px, ow * 4);
        SDL_RenderCopy(ren, glassTex, nullptr, nullptr);
    }

    // The highlight moves as in the DS games' menu (tiles in a grid, rows of a page, a question's
    // two buttons); what is chosen is then acted on by PauseAct, as a press on its row.
    void PauseInput(const MenuIn& raw)
    {
        BuildGlass();
        GbaGlass::Input gi;
        gi.up = raw.up; gi.down = raw.down; gi.left = raw.left; gi.right = raw.right; gi.accept = raw.accept;
        int dir = 0;
        const int hit = GbaGlass::Update(glass, gi, dir);
        glassSel = glass.selected;
        if (glassSel >= 0 && glassSel < (int)glassRow.size() && glassRow[glassSel] >= 0) pause.selected = glassRow[glassSel];
        MenuIn in = raw;
        in.up = in.down = in.left = in.right = in.accept = false;
        if (hit >= 0 && hit < (int)glass.items.size())
        {
            if (glass.items[hit].kind == GbaGlass::BACK) in.back = true;
            else if (glassRow[hit] >= 0)
            {
                pause.selected = glassRow[hit];
                (dir < 0 ? in.left : dir > 0 ? in.right : in.accept) = true;
            }
        }
        if (pausePage == P_LOGIN && pause.selected <= 1) raField = pause.selected;
        const int selWas = pause.selected;
        const PausePage pageWas = pausePage;
        PauseAct(in);
        // (Back from a page FULLDEX NAV opened: the game again, with the watch open.)
        if (navReturn >= 0 && pageWas == navReturn && (pausePage == P_COMP || pausePage == P_ROOT))
        {
            navReturn = -1;
            if (paused)
            {
                Resume();
                navRepelAvailable = NavRepel() != 0;
                navOpen = true;
            }
        }
        if (pausePage != pageWas || pause.selected != selWas) glassSel = -1; // (the row the action chose)
        glassSlider = glassPick = -1;
    }
#endif

#ifdef GBAW_EMBEDDED
    void PauseAct(const MenuIn& in)
#else
    void PauseInput(const MenuIn& in)
#endif
    {
#ifdef GBAW_EMBEDDED
        if (pausePage == P_SETTINGS || pausePage == P_QUIT || pausePage == P_RESET || pausePage == P_SAVE || pausePage == P_LOAD || pausePage == P_LINK)
        {
            HubPageInput(in);
            return;
        }
        if (pausePage == P_DEX || pausePage == P_DEXENTRY || pausePage == P_DEXKEYS)
        {
            DexInput(in);
            return;
        }
        if (pausePage == P_COMP || pausePage == P_PARTY || pausePage == P_BAG || pausePage == P_PLACE || pausePage == P_BATTLE || pausePage == P_GUIDE || pausePage == P_FLY || pausePage == P_FLYMON || pausePage == P_BOXES || pausePage == P_BOXMON || pausePage == P_PARTYMON || pausePage == P_ITEM || pausePage == P_ITEMMON || pausePage == P_ITEMMOVE)
        {
            CompanionInput(in);
            return;
        }
        if (pausePage == P_LOGIN)
        {
            LoginInput(in);
            return;
        }
#ifdef GBAW_CHEATS
        if (pausePage == P_CHEATS)
        {
            CheatsInput(in);
            return;
        }
#endif
#ifdef GBAW_EMBEDDED
        if (pausePage == P_KEYS) { KeysInput(in); return; }
#endif
        if (IsSettingsPage())
        {
            SettingsPageInput(in);
            return;
        }
        if (pausePage != P_ROOT)
        {
            const int n = (int)pause.items.size();
            if (n <= 0) return;
            if (in.up) pause.selected = (pause.selected + n - 1) % n;
            if (in.down) pause.selected = (pause.selected + 1) % n;
            if (in.menu)
            {
                Resume();
                return;
            }
            if (in.back)
            {
                if (pausePage == P_LIST) GoPage(P_RA, "ACHIEVEMENTS");
                else GoPage(P_ROOT, "RETROACHIEVEMENTS");
                return;
            }
            const bool turn = pausePage == P_RA && (in.left || in.right);
            if (!in.accept && !turn) return;
            if (pause.selected < 0 || pause.selected >= n) return;
            const std::string item = pause.items[pause.selected].label;
            if (turn && item == "RETROACHIEVEMENTS" && ra && ra->setOn && ra->on)
            {
                ra->setOn(ra->ud, ra->on(ra->ud) ? 0 : 1);
                return;
            }
            if (!in.accept) return;
            if (item == "RETROACHIEVEMENTS" && ra && ra->setOn && ra->on)
                ra->setOn(ra->ud, ra->on(ra->ud) ? 0 : 1);
            else if (item == "ACHIEVEMENTS")
            {
                pausePage = P_LIST;
                pause.selected = 0;
            }
            else if (item == "LOG IN")
            {
                pausePage = P_LOGIN;
                pause.selected = raUser.empty() ? 0 : 1;
                raField = pause.selected;
                ForgetPass();
                typing = true;
                SDL_StartTextInput();
            }
            else if (item == "LOG OUT")
            {
                if (ra && ra->logout) ra->logout(ra->ud);
            }
            else if (item == "BACK")
                GoPage(P_ROOT, "RETROACHIEVEMENTS");
            return;
        }
#endif
        const int n = (int)pause.items.size();
        if (n <= 0) return;
        if (in.up) pause.selected = (pause.selected + n - 1) % n;
        if (in.down) pause.selected = (pause.selected + 1) % n;
        if (in.back || in.menu)
        {
            Resume();
            return;
        }
        if (pause.selected < 0 || pause.selected >= n) return;
        const std::string& item = pause.items[pause.selected].label;
        if (item == "FAST FORWARD" && (in.left || in.right || in.accept))
        {
            fastToggle = !fastToggle;
            set.values["fast_lock"] = fastToggle ? "1" : "0";
            set.Refresh();
            set.Save();
            set.ToHost("fast_lock");
            pause.items[pause.selected].value = fastToggle ? "ON" : "OFF";
            return;
        }
        if (!in.accept) return;
#ifdef GBAW_EMBEDDED
        if (item == "SETTINGS")
        {
            GoPage(P_SETTINGS, "DISPLAY");
            return;
        }
        // (SAVE and LOAD: the slots, on the one saved last.)
        if (item == "SAVE STATE" || item == "LOAD STATE")
        {
            int newest = 0;
            time_t when = 0;
            for (int i = 0; i < StateSlots; i++)
            {
                struct stat st;
                if (stat(StatePath(i).c_str(), &st) == 0 && st.st_mtime > when) { when = st.st_mtime; newest = i; }
            }
            GoPage(item == "SAVE STATE" ? P_SAVE : P_LOAD, ("SLOT " + std::to_string(newest + 1)).c_str());
            return;
        }
        if (item == "QUIT")
        {
            GoPage(P_QUIT, "CANCEL");
            return;
        }
        if (item == "COMPANION")
        {
            if (!compConfig) { Toast("COMPANION ISN'T AVAILABLE FOR THIS GAME"); return; }
            ReadCompanion();
            GoPage(P_COMP, "PARTY");
            return;
        }
        if (item == "POKEDEX")
        {
            // (Read from the ROM the first time; a game whose tables aren't found has none.)
            if (!dexTried) { LoadDex(); fprintf(stderr, "[gba] pokedex: %d species%s\n", dex.count, dex.Ready() ? "" : " (not found)"); }
            if (!dex.Ready() || !dex.count) { Toast("THE POKEDEX ISN'T AVAILABLE FOR THIS GAME"); return; }
            ReadCompanion(); // (seen and caught)
            GoPage(P_DEX, "");
            return;
        }
        if (item == "RETROACHIEVEMENTS" && !raReady) return;
#ifdef GBAW_CHEATS
        if (item == "CHEATS" && !CheatsShown()) return;
#endif
#endif
        if (item == "RESUME") Resume();
        else if (item == "SAVE STATE")
        {
            SaveState();
            Resume();
        }
        else if (item == "LOAD STATE")
        {
            LoadState();
            Resume();
        }
        else if (item == "TOUCH CONTROLS")
        {
            const bool saved = TouchLayout::Edit<Canvas>(ren, touchProfile, data + "/touch-layout-gba.cfg", Touch::Defaults);
            touchProfileGen++;
            fingers.clear(); touchHeld = touchTap = 0; touchTapFrames = 0;
            std::fill(std::begin(key), std::end(key), false);
            Toast(saved ? "TOUCH LAYOUT SAVED" : "TOUCH LAYOUT UNCHANGED");
        }
        else if (item == "SETTINGS")
        {
            settingsBack = PLAY;
            screen = SETTINGS;
            settingsSel = 0;
        }
#ifdef GBAW_EMBEDDED
        else if (item == "DISPLAY" || item == "SOUND" || item == "CONTROLS" || item == "GAMEPLAY")
        {
            pausePage = item == "DISPLAY" ? P_DISPLAY : item == "SOUND" ? P_SOUND : item == "GAMEPLAY" ? P_GAMEPLAY : P_CONTROLS;
            BuildPause();
            pause.selected = 0;
        }
#endif
#ifdef GBAW_EMBEDDED
        else if (item == "RETROACHIEVEMENTS")
        {
            pausePage = P_RA;
            pause.selected = 0;
        }
#endif
#ifdef GBAW_CHEATS
        else if (item == "CHEATS")
        {
            pausePage = P_CHEATS;
            pause.selected = 0;
        }
#endif
        else if (item == "RESET GAME")
        {
            core->reset(core);
            videoGen++;
            zoomGen++;
            shiny.Reset();
            pk_wide_reset();
            camera.Reset();
#ifdef GBAW_CHEATS
            cheats.Reset();
#endif
#ifdef GBAW_EMBEDDED
            if (raReady && ra && ra->reset) ra->reset(ra->ud);
#endif
            Resume();
        }
        else if (item == "QUIT GAME" || item == "QUIT")
            Stop();
    }

    void ListInput(const MenuIn& in)
    {
        const int n = (int)games.size(), cols = std::max(1, listCols);
#if defined(__ANDROID__)
        if ((needFolder || !n) && in.accept)
        {
            // Android's folder picker (after asking for access to files the first time).
            pickingFolder = true;
            Android::ChooseFolder();
            return;
        }
#endif
        if (n)
        {
            if (in.left && listSel > 0) listSel--;
            if (in.right && listSel < n - 1) listSel++;
            if (in.up && listSel >= cols) listSel -= cols;
            if (in.down && listSel + cols < n) listSel += cols;
            if (in.accept) Start(games[listSel]);
        }
        if (in.settings)
        {
            settingsBack = LIST;
            screen = SETTINGS;
            settingsSel = 0;
        }
        if (in.folder) OpenFolder();
        if (in.escape) quit = true;
    }

    void OpenFolder()
    {
#if !defined(__SWITCH__) && !defined(__ANDROID__)
        std::string url = "file://";
#ifdef _WIN32
        url += "/";
#endif
        url += roms;
        SDL_OpenURL(url.c_str());
#endif
    }

    void SettingsInput(const MenuIn& in)
    {
        const auto& l = SettingsList();
        const int n = (int)l.size();
        if (in.up) settingsSel = (settingsSel + n - 1) % n;
        if (in.down) settingsSel = (settingsSel + 1) % n;
        if (in.left || in.right || in.accept)
        {
            const Setting& s = l[settingsSel];
            set.Step(s, in.left ? -1 : 1);
            if (!strcmp(s.key, "fullscreen"))
            {
                const bool want = set.Int("fullscreen");
                const bool full = SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN_DESKTOP;
                if (want != full) SDL_SetWindowFullscreen(win, want ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
            }
            if (!strcmp(s.key, "volume")) SetVolume();
        }
        if (in.back || in.menu || in.settings) screen = settingsBack;
    }

    // -----------------------------------------------------------------------------------------
    // Drawing

    // COLOUR CORRECTION: each of the GBA's 32768 colours as a GBA's screen showed it (its dark,
    // washed-out screen, which the games' bright colours were made for): the mix of the GBA colour
    // shaders by Pokefan531, in linear light. In and out as the picture's own ABGR.
    void BuildColourLut()
    {
        colourLut.resize(32768);
        for (int i = 0; i < 32768; i++)
        {
            const double r = std::pow((i & 31) / 31.0, 2.2), g = std::pow(((i >> 5) & 31) / 31.0, 2.2),
                         b = std::pow(((i >> 10) & 31) / 31.0, 2.2);
            const double R = 0.82 * r + 0.24 * g - 0.06 * b, G = 0.125 * r + 0.665 * g + 0.21 * b, B = 0.195 * r + 0.075 * g + 0.73 * b;
            auto out = [](double v) { return (uint32_t)std::lround(std::pow(std::min(1.0, std::max(0.0, v * 0.94)), 1 / 2.2) * 255); };
            colourLut[i] = 0xFF000000u | out(B) << 16 | out(G) << 8 | out(R);
        }
    }

    // LCD EFFECT: a grid along the edges of the GBA's pixels, at the size the picture is drawn
    // (so its lines fall exactly between them), laid over the picture to darken.
    void DrawLcd(const SDL_Rect& dst, int w, int h = GbaH)
    {
        const double sx = (double)dst.w / w, sy = (double)dst.h / h;
        if (std::min(sx, sy) < 2) return; // (too small for a grid)
        if (!lcdTex || lcdW != dst.w || lcdH != dst.h || lcdCols != w || lcdRows != h)
        {
            if (lcdTex) SDL_DestroyTexture(lcdTex);
            lcdW = dst.w;
            lcdH = dst.h;
            lcdCols = w;
            lcdRows = h;
            const int t = std::max(1, (int)std::lround(std::min(sx, sy) / 5));
            std::vector<uint8_t> colEdge(lcdW), rowEdge(lcdH);
            for (int x = 0; x < lcdW; x++) colEdge[x] = (int)((int)(x / sx + 1e-9) * sx + sx) - x <= t;
            for (int y = 0; y < lcdH; y++) rowEdge[y] = (int)((int)(y / sy + 1e-9) * sy + sy) - y <= t;
            std::vector<uint32_t> px((size_t)lcdW * lcdH);
            for (int y = 0; y < lcdH; y++)
                for (int x = 0; x < lcdW; x++)
                {
                    const uint32_t v = rowEdge[y] || colEdge[x] ? 0xD4 : 0xFF;
                    px[(size_t)y * lcdW + x] = 0xFF000000u | v << 16 | v << 8 | v;
                }
            lcdTex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, lcdW, lcdH);
            if (!lcdTex) return;
            SDL_UpdateTexture(lcdTex, nullptr, px.data(), lcdW * 4);
            SDL_SetTextureBlendMode(lcdTex, SDL_BLENDMODE_MOD);
            SDL_SetTextureScaleMode(lcdTex, SDL_ScaleModeNearest);
        }
        SDL_RenderCopy(ren, lcdTex, nullptr, &dst);
    }

    // The game's picture, as large as fits (SMOOTH SCALING, HD FILTER, LCD EFFECT and COLOUR
    // CORRECTION decide how).
#if defined(__SWITCH__)
    static constexpr int HdFactor = 3; // (720p or 1080p: 3 is plenty, and a third quicker)
#else
    static constexpr int HdFactor = 4;
#endif
    // ZOOM and the look-around: the window WIDE drew, over the whole screen at the camera's scale, with the same
    // SCALING, COLOUR CORRECTION, HD FILTER and LCD EFFECT as at 1x. (The HD filter scales by no more than the screen
    // needs - 2x when fully zoomed out - so zooming out costs it about what 1x does.)
    void DrawZoom()
    {
        const PkWideCamera::Window& w = zoomWin;
        const bool hd = set.hot.hdFilter, colour = set.hot.colour, lcd = set.hot.lcd;
        const SDL_Rect src = { 0, 0, w.w, w.h };
        const SDL_Rect dst = { (int)std::floor(w.offX), (int)std::floor(w.offY), (int)std::ceil(w.w * w.scale), (int)std::ceil(w.h * w.scale) };
        if (hd)
        {
            const int f = std::max(2, std::min(HdFactor, (int)std::ceil(w.scale - 0.01)));
            const int ow = w.w * f, oh = w.h * f;
            const SDL_Rect r = { 0, 0, ow, oh };
            const bool hdDirty = !zoomHdTex || zoomHdW < ow || zoomHdH < oh ||
                                 zoomHdTexGen != zoomGen || zoomHdTexW != w.w || zoomHdTexH != w.h ||
                                 zoomHdTexF != f || zoomHdTexColour != colour;
            if (hdDirty)
            {
                if (colour && colourLut.empty()) BuildColourLut();
                fxSrc.resize((size_t)w.w * w.h);
                for (size_t i = 0; i < fxSrc.size(); i++)
                {
                    uint32_t p = zoomBuf[i]; // (ABGR: R in the low byte)
                    if (colour) p = colourLut[((p >> 3) & 31) | (((p >> 11) & 31) << 5) | (((p >> 19) & 31) << 10)];
                    p = (p & 0xFF00FF00u) | (p & 0xFF) << 16 | ((p >> 16) & 0xFF);
                    fxSrc[i] = p;
                }
                if (!workersStarted)
                {
                    workersStarted = true;
#if defined(__SWITCH__)
                    workers.Start(2);
#else
                    const unsigned cores = std::thread::hardware_concurrency();
                    workers.Start((int)std::min(3u, cores > 1 ? cores - 1 : 0u));
#endif
                }
                fxOut.resize((size_t)ow * oh);
                const int slices = 8;
                workers.Run(slices, [&](int i) {
                    xbrz::scale(f, fxSrc.data(), fxOut.data(), w.w, w.h, xbrz::ColorFormat::RGB, xbrz::ScalerCfg(), w.h * i / slices, w.h * (i + 1) / slices);
                });
                if (!zoomHdTex || zoomHdW < ow || zoomHdH < oh)
                {
                    if (zoomHdTex) SDL_DestroyTexture(zoomHdTex);
                    zoomHdW = std::max(zoomHdW, ow);
                    zoomHdH = std::max(zoomHdH, oh);
                    zoomHdTex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, zoomHdW, zoomHdH);
                    if (zoomHdTex) SDL_SetTextureScaleMode(zoomHdTex, SDL_ScaleModeLinear);
                }
                if (zoomHdTex)
                {
                    SDL_UpdateTexture(zoomHdTex, &r, fxOut.data(), ow * 4);
                    zoomHdTexGen = zoomGen;
                    zoomHdTexW = w.w;
                    zoomHdTexH = w.h;
                    zoomHdTexF = f;
                    zoomHdTexColour = colour;
                }
            }
            if (zoomHdTex)
            {
                SDL_RenderCopy(ren, zoomHdTex, &r, &dst);
                if (lcd) DrawLcd(dst, w.w, w.h);
                return;
            }
        }
        if (!zoomTex)
        {
            zoomTex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, PkWideCamera::Camera::MaxW, PkWideCamera::Camera::MaxH);
            zoomTexGen = 0;
            if (!zoomTex) return;
        }
        if (zoomTexGen != zoomGen || zoomTexW != w.w || zoomTexH != w.h || zoomTexColour != colour)
        {
            if (colour)
            {
                if (colourLut.empty()) BuildColourLut();
                fxSrc.resize((size_t)w.w * w.h);
                for (size_t i = 0; i < fxSrc.size(); i++)
                {
                    const uint32_t p = zoomBuf[i]; // (ABGR: R in the low byte)
                    fxSrc[i] = colourLut[((p >> 3) & 31) | (((p >> 11) & 31) << 5) | (((p >> 19) & 31) << 10)];
                }
            }
            SDL_UpdateTexture(zoomTex, &src, colour ? fxSrc.data() : zoomBuf.data(), w.w * 4);
            zoomTexGen = zoomGen;
            zoomTexW = w.w;
            zoomTexH = w.h;
            zoomTexColour = colour;
        }
        SDL_SetTextureScaleMode(zoomTex, set.hot.scaling == "smooth" ? SDL_ScaleModeLinear : SDL_ScaleModeNearest);
        SDL_RenderCopy(ren, zoomTex, &src, &dst);
        if (lcd) DrawLcd(dst, w.w, w.h);
    }

    void DrawGame()
    {
        if (zoomShown && zoomWin.valid)
        {
            const uint64_t t0 = SDL_GetPerformanceCounter();
            DrawZoom();
            zoomDrawCost = (double)(SDL_GetPerformanceCounter() - t0) * 1000.0 / (double)SDL_GetPerformanceFrequency();
            return;
        }
        // mGBA centers native-width frames and fades the sides in its wide output.
        // Keep that canvas width even when a wide room has a dark strip beside it.
        // Retain the check for older save states created without the widescreen patch.
        if (wideExtra > 0 && !gb && narrowCheckUntil && gameFrames < narrowCheckUntil)
        {
            // (Centred: the outer columns on both sides black, the 240 between them not.)
            bool outerBlack = true, middleLit = false;
            for (int y = 0; y < GbaH && outerBlack; y += 4)
                for (int x = 0; x < wideExtra && outerBlack; x += 2)
                    if ((video[(size_t)y * MaxW + x] & 0xFFFFFF) || (video[(size_t)y * MaxW + GbaW + wideExtra + x] & 0xFFFFFF)) outerBlack = false;
            for (int y = 0; y < GbaH && !middleLit; y += 8)
                for (int x = wideExtra; x < wideExtra + GbaW && !middleLit; x += 8)
                    if (video[(size_t)y * MaxW + x] & 0xFFFFFF) middleLit = true;
            bothBlackFrames = outerBlack && middleLit ? bothBlackFrames + 1 : 0;
            if (bothBlackFrames == 120)
            {
                narrowCheckUntil = 0;
                fprintf(stderr, "[gba] the state loaded draws 240 columns: made without widescreen; not kept as the automatic state\n");
                if (autoStatePlayed && !autoStatePath.empty())
                {
                    autoStateBlocked = true;
                    std::remove(autoStatePath.c_str());
                    std::remove((autoStatePath + ".save").c_str());
                    std::remove((autoStatePath + ".rom").c_str());
                }
                Toast("THIS STATE WAS MADE WITHOUT WIDESCREEN. SAVE IN THE GAME, THEN START IT AGAIN FOR WIDESCREEN", 8000);
            }
        }
        else narrowCheckUntil = 0;
        const int w = (gb ? GbW : GbaW) + 2 * wideExtra;
        const int H = gb ? GbH : GbaH;
        int ow, oh;
        SDL_GetRendererOutputSize(ren, &ow, &oh);
        const std::string& scaling = set.hot.scaling;
        const bool hd = set.hot.hdFilter, colour = set.hot.colour, lcd = set.hot.lcd;
        double scale = std::min((double)ow / w, (double)oh / H);
        if (scaling == "whole") scale = std::max(1.0, std::floor(scale));
        const int dw = (int)lround(w * scale), dh = (int)lround(H * scale);
        const SDL_Rect dst = { (ow - dw) / 2, (oh - dh) / 2, dw, dh };
        const SDL_Rect src = { 0, 0, w, H };
        if (hd)
        {
            const SDL_Rect r = { 0, 0, w * HdFactor, H * HdFactor };
            const bool hdDirty = !hdTex || hdTexGen != videoGen || hdTexW != w || hdTexH != H || hdTexColour != colour;
            if (hdDirty)
            {
                // The picture's w columns, colour corrected; for xBRZ as ARGB (it weighs the channels).
                if (colour && colourLut.empty()) BuildColourLut();
                fxSrc.resize((size_t)w * H);
                for (int y = 0; y < H; y++)
                    for (int x = 0; x < w; x++)
                    {
                        uint32_t p = video[(size_t)y * MaxW + x];
                        if (colour) p = colourLut[((p >> 3) & 31) | (((p >> 11) & 31) << 5) | (((p >> 19) & 31) << 10)];
                        p = (p & 0xFF00FF00u) | (p & 0xFF) << 16 | ((p >> 16) & 0xFF);
                        fxSrc[(size_t)y * w + x] = p;
                    }
                if (!workersStarted)
                {
                    workersStarted = true;
#if defined(__SWITCH__)
                    workers.Start(2); // (on cores 1 and 2: see Loop)
#else
                    const unsigned cores = std::thread::hardware_concurrency();
                    workers.Start((int)std::min(3u, cores > 1 ? cores - 1 : 0u));
#endif
                }
                fxOut.resize((size_t)w * HdFactor * H * HdFactor);
                const int slices = 8;
                workers.Run(slices, [&](int i) {
                    xbrz::scale(HdFactor, fxSrc.data(), fxOut.data(), w, H, xbrz::ColorFormat::RGB, xbrz::ScalerCfg(),
                                H * i / slices, H * (i + 1) / slices);
                });
                if (!hdTex)
                {
                    hdTex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, MaxW * HdFactor, GbaH * HdFactor);
                    if (hdTex) SDL_SetTextureScaleMode(hdTex, SDL_ScaleModeLinear);
                }
                if (hdTex)
                {
                    SDL_UpdateTexture(hdTex, &r, fxOut.data(), w * HdFactor * 4);
                    hdTexGen = videoGen;
                    hdTexW = w;
                    hdTexH = H;
                    hdTexColour = colour;
                }
            }
            if (hdTex)
            {
                SDL_RenderCopy(ren, hdTex, &r, &dst);
                if (lcd) DrawLcd(dst, w, H);
                return;
            }
        }
        if (gameTexGen != videoGen || gameTexW != w || gameTexH != H || gameTexColour != colour)
        {
            if (colour)
            {
                if (colourLut.empty()) BuildColourLut();
                fxSrc.resize((size_t)w * H);
                for (int y = 0; y < H; y++)
                    for (int x = 0; x < w; x++)
                    {
                        const uint32_t p = video[(size_t)y * MaxW + x];
                        fxSrc[(size_t)y * w + x] = colourLut[((p >> 3) & 31) | (((p >> 11) & 31) << 5) | (((p >> 19) & 31) << 10)];
                    }
                SDL_UpdateTexture(gameTex, &src, fxSrc.data(), w * 4);
            }
            else SDL_UpdateTexture(gameTex, &src, video.data(), MaxW * 4);
            gameTexGen = videoGen;
            gameTexW = w;
            gameTexH = H;
            gameTexColour = colour;
        }
        if (scaling == "sharp" && scale > 1)
        {
            // Sharp: first a whole-number zoom with square pixels, then smoothly to the screen,
            // so every pixel is the same size and the edges stay crisp.
            int n = (int)std::ceil(scale);
            while (n > 1 && MaxW * n > maxTex) n--;
            if (!bigTex || bigW != MaxW * n || bigH != GbaH * n)
            {
                if (bigTex) SDL_DestroyTexture(bigTex);
                bigW = MaxW * n;
                bigH = GbaH * n;
                bigTex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, bigW, bigH);
                if (bigTex) SDL_SetTextureScaleMode(bigTex, SDL_ScaleModeLinear);
                bigTexGen = 0;
            }
            if (bigTex)
            {
                const SDL_Rect bd = { 0, 0, w * n, H * n };
                if (bigTexGen != videoGen || bigTexSrcW != w || bigTexSrcH != H || bigTexN != n || bigTexColour != colour)
                {
                    SDL_SetTextureScaleMode(gameTex, SDL_ScaleModeNearest);
                    SDL_SetRenderTarget(ren, bigTex);
                    SDL_RenderCopy(ren, gameTex, &src, &bd);
                    SDL_SetRenderTarget(ren, nullptr);
                    bigTexGen = videoGen;
                    bigTexSrcW = w;
                    bigTexSrcH = H;
                    bigTexN = n;
                    bigTexColour = colour;
                }
                SDL_RenderCopy(ren, bigTex, &bd, &dst);
                if (lcd) DrawLcd(dst, w, H);
                return;
            }
        }
        SDL_SetTextureScaleMode(gameTex, scaling == "smooth" ? SDL_ScaleModeLinear : SDL_ScaleModeNearest);
        SDL_RenderCopy(ren, gameTex, &src, &dst);
        if (lcd) DrawLcd(dst, w, H);
    }

    std::string Hint(const char* keys, const char* pad, const char* touch = nullptr) const
    {
        if (touchUi && !padLast && touch) return touch;
        return padLast ? pad : keys;
    }

    void DrawList(Canvas& c)
    {
        c.Fill(0, 0, c.w, c.h, Colour::Back);
        c.Fill(0, 0, c.w, 26, Colour::Band);
        c.Fill(0, 26, c.w, 1, Colour::BandLine);
        c.TextCentred(c.w / 2, 6, "POKEMON GBA WIDESCREEN", 2, Colour::Title);
        if (needFolder)
        {
            // (Android, the first time.)
            const std::vector<std::string> lines = {
                "WHERE ARE YOUR ROMS?",
                "",
                "TAP HERE (OR PRESS A) AND CHOOSE THE FOLDER WITH YOUR ROMS.",
                "ANDROID ASKS FIRST TO LET THE APP USE YOUR FILES: ALLOW IT,",
                "THEN COME BACK. YOUR SAVES GO IN A SAVES FOLDER INSIDE IT.",
                "",
                "IT PLAYS POKEMON EMERALD, FIRERED AND LEAFGREEN (US, 1.0 OR 1.1)",
                "AND ULTRA VIOLET 1.22 (ITS .GBA, OR ITS .IPS WITH FIRERED 1.0 BESIDE IT).",
            };
            int y = 60;
            for (const std::string& l : lines)
            {
                c.Text(40, y, l, 1, l == "WHERE ARE YOUR ROMS?" ? Colour::Bright : Colour::Text);
                y += 12;
            }
        }
        else if (games.empty())
        {
            const std::vector<std::string> lines = {
                "NO GAMES YET",
                "",
                "PUT YOUR ROMS IN THE ROMS FOLDER (ANY NAMES):",
                "  POKEMON EMERALD (US)",
                "  POKEMON FIRERED OR LEAFGREEN (US, VERSION 1.0 OR 1.1)",
                "  POKEMON ULTRA VIOLET 1.22: ITS .GBA, OR ITS .IPS",
                "  WITH FIRERED 1.0 BESIDE IT",
                "",
#if defined(__ANDROID__)
                "THEN TAP HERE (OR PRESS A) TO CHOOSE THE FOLDER AGAIN.",
#else
                "THEN PRESS R (OR A CONTROLLER'S X) TO LOOK AGAIN.",
#endif
            };
            int y = 60;
            for (const std::string& l : lines)
            {
                c.Text(40, y, l, 1, l == "NO GAMES YET" ? Colour::Bright : Colour::Text);
                y += 12;
            }
            c.Text(40, y + 8, roms.size() > 90 ? "..." + roms.substr(roms.size() - 87) : roms, 1, Colour::Hint);
        }
        else
        {
            // (Square art, as the DS launcher's; as many across as fit: four on a 16:9 screen.)
            const int tileW = 140, artH = 140, tileH = artH + 52, gap = 12;
            const int cols = std::max(1, std::min((int)games.size(), (c.w - 4 + gap) / (tileW + gap)));
            listCols = cols;
            const int rowsFit = std::max(1, (c.h - 80) / (tileH + gap));
            const int row = listSel / cols;
            const int firstRow = std::max(0, row - rowsFit + 1);
            const int shownCols = std::min(cols, (int)games.size());
            const int x0 = (c.w - (shownCols * tileW + (shownCols - 1) * gap)) / 2;
            // (In the middle of the page when they all fit.)
            const int rows = std::min(rowsFit, ((int)games.size() + cols - 1) / cols);
            const int y0 = std::max(40, 27 + (c.h - 27 - 40 - (rows * tileH + (rows - 1) * gap)) / 2);
            for (int i = firstRow * cols; i < (int)games.size() && i / cols < firstRow + rowsFit; i++)
            {
                const Games::Game& g = games[i];
                const int x = x0 + (i % cols) * (tileW + gap), y = y0 + (i / cols - firstRow) * (tileH + gap);
                const bool sel = i == listSel;
                if (sel) c.Frame(x, y, tileW, tileH, 2, Colour::Bright);
                tapRects.push_back({ { x, y, tileW, tileH }, i });
                c.Fill(x, y, tileW, tileH, sel ? 0xFF22304C : 0xFF141C2C);
                // The game's art (art/, drawn over the canvas at the screen's resolution), or its
                // colour with a gem in it.
                const std::string art = g.patch.empty() ? "" : Games::ArtCode(g.sha1);
                if (!art.empty() && Art(art))
                    artSpots.push_back({ { x, y, tileW, artH }, art, sel });
                else
                {
                    const uint32_t col = g.patch.empty() ? 0xFF505A70 : g.colour;
                    c.Fill(x, y, tileW, artH, col);
                    for (int r = 0; r < 14; r++)
                    {
                        const int half = r < 7 ? r + 1 : 14 - r;
                        c.Fill(x + tileW / 2 - half * 4, y + artH / 2 - 28 + r * 4, half * 8, 4, r < 7 ? 0xC0FFFFFF : 0x80FFFFFF);
                    }
                }
                std::vector<std::string> name = Wrap(g.name, (tileW - 12) / 6);
                if (name.size() > 1) name.resize(1);
                int ty = y + artH + 8;
                for (const std::string& l : name)
                {
                    c.TextCentred(x + tileW / 2, ty, l, 1, sel ? Colour::Bright : Colour::Text);
                    ty += 10;
                }
                std::string status = g.patch.empty() ? "NO WIDESCREEN" : g.forced ? "WIDESCREEN UNTESTED" : g.hasSave ? "SAVE FOUND" : "NEW GAME";
                c.TextCentred(x + tileW / 2, y + tileH - 30, status, 1, g.patch.empty() || g.forced ? Colour::Warn : g.hasSave ? 0xFF7EE08A : Colour::Hint);
                std::string file = g.fileName;
                if ((int)file.size() * 6 > tileW - 8) file = file.substr(0, (tileW - 8) / 6 - 3) + "...";
                c.TextCentred(x + tileW / 2, y + tileH - 16, file, 1, 0xFF5E6C88);
            }
            // (More games above or below the ones shown.)
            const int allRows = ((int)games.size() + cols - 1) / cols;
            if (firstRow > 0) c.TextCentred(c.w / 2, y0 - 12, "MORE ABOVE", 1, Colour::Hint);
            if (firstRow + rowsFit < allRows) c.TextCentred(c.w / 2, y0 + rows * (tileH + gap) - gap + 4, "MORE BELOW", 1, Colour::Hint);
            if (games[listSel].patch.empty() && !games[listSel].why.empty())
                c.TextCentred(c.w / 2, c.h - 30, "NO WIDESCREEN: " + games[listSel].why, 1, Colour::Warn);
            else if (games[listSel].forced)
                c.TextCentred(c.w / 2, c.h - 30, "ROM HACK: WIDESCREEN TRIED ANYWAY (" + games[listSel].why + ")", 1, Colour::Warn);
        }
        c.TextCentred(c.w / 2, c.h - 14,
                      Hint("ENTER: PLAY   H: SETTINGS   O: ROMS FOLDER   R: LOOK AGAIN   F11: WINDOW   ESC: QUIT",
#if defined(__SWITCH__)
                           "A: PLAY   Y: SETTINGS   X: LOOK AGAIN   +: QUIT",
#else
                           "A: PLAY   Y: SETTINGS   X: LOOK AGAIN",
#endif
                           "TAP A GAME TO PLAY IT"),
                      1, Colour::Hint);
        if (touchUi)
        {
            // (The settings for fingers.)
            settingsRect = { c.w - 76, 3, 72, 20 };
            c.Fill(settingsRect.x, settingsRect.y, settingsRect.w, settingsRect.h, 0xFF22304C);
            c.TextCentred(settingsRect.x + settingsRect.w / 2, settingsRect.y + 6, "SETTINGS", 1, Colour::Bright);
        }
    }

    void DrawSettings(Canvas& c)
    {
        c.Fill(0, 0, c.w, c.h, settingsBack == PLAY ? 0xE00B0F18 : Colour::Back);
        c.Fill(0, 0, c.w, 26, Colour::Band);
        c.Fill(0, 26, c.w, 1, Colour::BandLine);
        c.TextCentred(c.w / 2, 6, "SETTINGS", 2, Colour::Title);
        if (touchUi)
        {
            // (A way back for fingers.)
            backRect = { 4, 3, 60, 20 };
            c.Fill(backRect.x, backRect.y, backRect.w, backRect.h, 0xFF22304C);
            c.TextCentred(backRect.x + backRect.w / 2, backRect.y + 6, "< BACK", 1, Colour::Bright);
        }
        const int width = std::min(c.w - 40, 560), x = (c.w - width) / 2;
        const auto& l = SettingsList();
        // (The chosen option and the lines under it are kept on the page.)
        struct Line { std::string text, value; int item; bool name; };
        std::vector<Line> out;
        int selFirst = 0, selLast = 0;
        for (int i = 0; i < (int)l.size(); i++)
        {
            if (i == settingsSel) selFirst = (int)out.size();
            out.push_back({ l[i].name, set.Shown(l[i]), i, true });
            for (const std::string& t : Wrap(l[i].text, width / 6 - 4)) out.push_back({ t, "", i, false });
            if (i == settingsSel) selLast = (int)out.size() - 1;
            out.push_back({ "", "", -1, false });
        }
        const int top = 36, bottom = c.h - 22, lineH = 10;
        const int fit = std::max(1, (bottom - top) / lineH);
        int& scroll = settingsScroll;
        if (selFirst < scroll) scroll = selFirst;
        if (selLast >= scroll + fit) scroll = selLast - fit + 1;
        scroll = std::max(0, std::min(scroll, (int)out.size() - fit));
        int y = top;
        for (int i = scroll; i < (int)out.size() && y + lineH <= bottom; i++, y += lineH)
        {
            const Line& ln = out[i];
            const bool sel = ln.item == settingsSel;
            if (ln.item >= 0) tapRects.push_back({ { x - 4, y - 2, width + 8, lineH }, ln.item });
            if (ln.name)
            {
                if (sel) c.Fill(x - 4, y - 2, width + 8, lineH, Colour::Chosen);
                c.Text(x, y, ln.text, 1, sel ? Colour::Bright : Colour::Text);
                const std::string v = sel ? "< " + ln.value + " >" : ln.value;
                c.Text(x + width - Canvas::TextWidth(v, 1), y, v, 1, sel ? Colour::Bright : Colour::Title);
            }
            else if (!ln.text.empty())
                c.Text(x + 12, y, ln.text, 1, sel ? Colour::Text : Colour::Hint);
        }
        c.TextCentred(c.w / 2, c.h - 14, Hint("UP/DOWN: CHOOSE   LEFT/RIGHT: CHANGE   ESC: BACK", "D-PAD: CHOOSE AND CHANGE   B: BACK", "TAP TO CHOOSE, AGAIN TO CHANGE"), 1, Colour::Hint);
    }

    // LINK CABLE: the second game's picture, in the corner, or filling the screen while the buttons play it.
    void DrawCable()
    {
        int ow, oh;
        SDL_GetRendererOutputSize(ren, &ow, &oh);
        if (!cableTex)
        {
            cableTex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, 240, 160);
            if (cableTex) SDL_SetTextureScaleMode(cableTex, SDL_ScaleModeNearest);
            cableTexGen = 0;
        }
        if (!cableTex || cable.video.size() < 240 * 160) return;
        if (cableTexGen != cableGen)
        {
            SDL_UpdateTexture(cableTex, nullptr, cable.video.data(), 240 * 4);
            cableTexGen = cableGen;
        }
        SDL_Rect dst;
        if (cable.controlP2)
        {
            const int w = std::min(ow, oh * 3 / 2), h = w * 2 / 3;
            dst = { (ow - w) / 2, (oh - h) / 2, w, h };
            SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
            SDL_RenderClear(ren);
        }
        else
        {
            const int w = std::max(120, ow / 4), h = w * 2 / 3, m = std::max(8, ow / 80);
            dst = { ow - w - m, m, w, h };
            const SDL_Rect edge = { dst.x - 2, dst.y - 2, dst.w + 4, dst.h + 4 };
            SDL_SetRenderDrawColor(ren, 255, 255, 255, 255);
            SDL_RenderFillRect(ren, &edge);
        }
        SDL_RenderCopy(ren, cableTex, nullptr, &dst);
    }
    void Draw()
    {
        SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
        SDL_RenderClear(ren);
        if (core) DrawGame();
        if (core && cable.on) DrawCable();
#ifdef GBAW_EMBEDDED
        if (core && screen == PLAY && !paused) DrawNav();
#endif

        // The menus, at about 360 lines whatever the window's size (and at least 600 wide, for
        // the game list); on a phone about 300, so they are bigger under a finger.
        int ow, oh;
        SDL_GetRendererOutputSize(ren, &ow, &oh);
#if defined(GBAW_PHONE)
        int lines = 300;
#else
        int lines = 360;
#endif
        if (testMode && getenv("GBAW_TEST_LINES")) lines = std::max(100, atoi(getenv("GBAW_TEST_LINES"))); // (a phone's, on a PC)
        const int k = std::max(1, std::min(oh / lines, ow / 600));
        const int uiW = std::max(1, ow / k), uiH = std::max(1, oh / k);
        uiScale = k;
        uiOffX = (ow - uiW * k) / 2;
        uiOffY = (oh - uiH * k) / 2;
        const bool zoomOn = ZoomOn();
        if (touchLayoutW != uiW || touchLayoutH != uiH || touchLayoutProfGen != touchProfileGen || touchLayout.zoomOn != zoomOn)
        {
            touchLayout = Touch::Make(uiW, uiH);
            Touch::Apply(touchLayout, touchProfile, uiW, uiH);
            touchLayout.zoomOn = zoomOn;
            touchLayoutW = uiW;
            touchLayoutH = uiH;
            touchLayoutProfGen = touchProfileGen;
        }
#ifdef GBAW_EMBEDDED
        if (screen == PLAY && paused && core) DrawGlass(ow, oh); // (shown here, under the messages)
#endif
        const Uint32 now = SDL_GetTicks();
        const bool showFps = set.hot.showFps && screen == PLAY && !paused;
        if (showFps && now - fpsSince >= 1000)
        {
            fpsShown = (int)lround(fpsFrames * 1000.0 / std::max<Uint32>(1, now - fpsSince));
            fpsFrames = 0;
            fpsSince = now;
        }
        const bool toastActive = !toast.empty() && now < toastUntil;

        UiStateKey key;
        key.uiW = uiW;
        key.uiH = uiH;
        key.screen = (int)screen;
        key.paused = paused;
        key.hasCore = core != nullptr;
        key.touchUi = touchUi;
        key.padLast = padLast;
        key.touchHeld = touchHeld;
        key.fastToggle = fastToggle;
#ifdef GBAW_EMBEDDED
        key.navOpen = navOpen;
#endif
        key.zoomOn = zoomOn;
        key.touchProfileGen = touchProfileGen;
        key.showFps = showFps;
        key.fpsShown = showFps ? fpsShown : -1;
        key.toastActive = toastActive;
        key.toastGen = toastActive ? toastGen : 0;
        if (screen == LIST)
        {
            key.needFolder = needFolder;
            key.listGen = listGen;
            key.listSel = listSel;
        }
        else if (screen == SETTINGS)
        {
            key.settingsBack = (int)settingsBack;
            key.settingsSel = settingsSel;
            key.setGen = set.gen;
        }
        else if (paused)
        {
#ifdef GBAW_EMBEDDED
            if (!core)
            {
                key.pausePage = (int)pausePage;
                key.pauseSel = pause.selected;
            }
#else
            key.pauseSel = pause.selected;
            uint64_t h = 1469598103934665603ull;
            auto mix = [&](const std::string& s) {
                for (unsigned char ch : s) { h ^= ch; h *= 1099511628211ull; }
                h ^= 0xFFu; h *= 1099511628211ull;
            };
            for (const auto& it : pause.items) { mix(it.label); mix(it.value); }
            key.pauseHash = h;
#endif
        }

        const bool uiDirty = uiForceRedraw || key != lastUiKey || (uiHasContent && (!uiTex || uiTexW != uiW || uiTexH != uiH));
        if (uiDirty)
        {
            ui.Resize(uiW, uiH);
            ui.Clear();
            tapRects.clear();
            artSpots.clear();
            backRect = UiRect();
            settingsRect = UiRect();
            bool any = true;
            if (screen == LIST) DrawList(ui);
            else if (screen == SETTINGS) DrawSettings(ui);
#ifdef GBAW_EMBEDDED
            else if (paused && core) any = false;
#endif
            else if (paused)
            {
                std::string title = game.name;
                std::string hint = Hint("ENTER: CHOOSE   ESC: BACK TO THE GAME", "A: CHOOSE   B: BACK TO THE GAME", "TAP TO CHOOSE, OUTSIDE TO GO BACK");
#ifdef GBAW_EMBEDDED
                if (pausePage == P_RA)
                {
                    title = "RETROACHIEVEMENTS";
                    char detail[80] = {};
                    if (ra && ra->detail && ra->detail(ra->ud, detail, sizeof detail) && detail[0]) hint = detail;
                    else hint = Hint("LEFT/RIGHT: ON OR OFF   ESC: BACK", "LEFT/RIGHT: ON OR OFF   B: BACK", "TAP TO CHANGE");
                }
                else if (pausePage == P_LIST)
                {
                    title = "ACHIEVEMENTS";
                    if (pause.selected >= 0 && pause.selected < (int)achDesc.size() && !achDesc[pause.selected].empty())
                        hint = achDesc[pause.selected];
                }
#ifdef GBAW_CHEATS
                else if (pausePage == P_CHEATS)
                {
                    title = "CHEATS";
                    const int i = pause.selected;
                    if (i >= 0 && i < GbaCheats::COUNT)
                        hint = cheats.Has(i) ? GbaCheats::About(i).note : "NOT FOR THIS VERSION OF THE GAME";
                }
#endif
                else if (IsSettingsPage())
                {
                    title = SettingsPageName();
                    hint = Hint("ARROWS: CHANGE   ESC: BACK", "D-PAD: CHOOSE AND CHANGE   B: BACK", "TAP TO CHANGE");
                }
                else if (pausePage == P_LOGIN)
                {
                    title = "LOG IN";
                    hint = Hint("TYPE, THEN ENTER   ESC: CANCEL", "TYPE WITH THE KEYBOARD   B: CANCEL", "TYPE, THEN TAP LOG IN");
                }
#endif
                pause.Draw(ui, title, hint, touchUi && !padLast);
#ifdef GBAW_EMBEDDED
                // The chosen setting's explanation, under the menu (as the settings screen has it).
                const int sel = pause.selected;
                if ((IsSettingsPage()) && sel >= 0 && sel < (int)pageSettings.size())
                {
                    const UiRect& b = pause.box;
                    const std::vector<std::string> lines = Wrap(pageSettings[sel]->text, std::max(10, (b.w - 12) / 6));
                    const int h = (int)lines.size() * 10 + 6;
                    const int y = std::min(b.y + b.h + 4, ui.h - h - 2);
                    ui.Frame(b.x, y, b.w, h, 1, Colour::BoxEdge);
                    ui.Fill(b.x, y, b.w, h, Colour::Box);
                    for (size_t l = 0; l < lines.size(); l++) ui.TextCentred(b.x + b.w / 2, y + 4 + (int)l * 10, lines[l], 1, Colour::Hint);
                }
#endif
            }
#ifdef GBAW_EMBEDDED
            else if (touchUi) Touch::Draw(ui, touchLayout, touchHeld, fastToggle, navOpen);
#else
            else if (touchUi) Touch::Draw(ui, touchLayout, touchHeld, fastToggle);
#endif
            else any = false;
            if (showFps)
            {
                const std::string f = std::to_string(fpsShown) + " FPS";
                int fpsX = 2, fpsY = 2;
#if defined(__ANDROID__) || defined(SSR_IOS)
                fpsX = std::max(2, ui.w / 20);
                fpsY = std::max(2, ui.h / 20);
#endif
                ui.Fill(fpsX, fpsY, Canvas::TextWidth(f, 1) + 6, 11, 0xA0000000);
                ui.Text(fpsX + 3, fpsY + 2, f, 1, Colour::Bright);
                any = true;
            }
            if (toastActive)
            {
                const std::vector<std::string> lines = Wrap(toast, std::max(10, (ui.w - 40) / 6));
                int tw = 0;
                for (const std::string& l : lines) tw = std::max(tw, Canvas::TextWidth(l, 1));
                const int th = (int)lines.size() * 10 + 8, ty = ui.h - th - 28;
                ui.Fill((ui.w - tw) / 2 - 6, ty, tw + 12, th, 0xE0101828);
                int y = ty + 5;
                for (const std::string& l : lines)
                {
                    ui.TextCentred(ui.w / 2, y, l, 1, Colour::Bright);
                    y += 10;
                }
                any = true;
            }
            uiHasContent = any;
            lastUiKey = key;
            uiForceRedraw = false;
            if (uiHasContent)
            {
                if (!uiTex || uiTexW != ui.w || uiTexH != ui.h)
                {
                    if (uiTex) SDL_DestroyTexture(uiTex);
                    uiTex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, ui.w, ui.h);
                    uiTexW = ui.w;
                    uiTexH = ui.h;
                    if (uiTex)
                    {
                        SDL_SetTextureBlendMode(uiTex, SDL_BLENDMODE_BLEND);
                        SDL_SetTextureScaleMode(uiTex, SDL_ScaleModeNearest);
                    }
                }
                if (uiTex) SDL_UpdateTexture(uiTex, nullptr, ui.px.data(), ui.w * 4);
            }
        }
        if (uiHasContent)
        {
            if (uiTex)
            {
                const SDL_Rect dst = { (ow - uiW * k) / 2, (oh - uiH * k) / 2, uiW * k, uiH * k };
                SDL_RenderCopy(ren, uiTex, nullptr, &dst);
            }
            for (const ArtSpot& a : artSpots)
                if (SDL_Texture* t = Art(a.code))
                {
                    // (The chosen game's at full brightness, the others a little dimmer.)
                    const Uint8 m = a.chosen ? 255 : 170;
                    SDL_SetTextureColorMod(t, m, m, m);
                    const SDL_Rect dst = { uiOffX + a.at.x * k, uiOffY + a.at.y * k, a.at.w * k, a.at.h * k };
                    SDL_RenderCopy(ren, t, nullptr, &dst);
                }
        }
    }

    // A game's art as a texture, read from the built-in JPEG the first time (nullptr if none).
    SDL_Texture* Art(const std::string& code)
    {
        if (code.empty()) return nullptr;
        auto it = artTex.find(code);
        if (it != artTex.end()) return it->second;
        SDL_Texture* t = nullptr;
        for (const WideArt& a : kWideArt)
            if (a.jpg && code == a.code)
            {
                int w = 0, h = 0, n = 0;
                if (unsigned char* px = stbi_load_from_memory(a.jpg, (int)a.size, &w, &h, &n, 4))
                {
                    t = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, w, h);
                    if (t)
                    {
                        SDL_UpdateTexture(t, nullptr, px, w * 4);
                        SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear);
                    }
                    stbi_image_free(px);
                }
            }
        artTex[code] = t;
        return t;
    }

    void Shot(const std::string& file)
    {
        int ow, oh;
        SDL_GetRendererOutputSize(ren, &ow, &oh);
        SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, ow, oh, 32, SDL_PIXELFORMAT_ARGB8888);
        if (!s) return;
        if (!SDL_RenderReadPixels(ren, nullptr, SDL_PIXELFORMAT_ARGB8888, s->pixels, s->pitch)) SDL_SaveBMP(s, file.c_str());
        SDL_FreeSurface(s);
        printf("shot %lld %s %dx%d extra %d\n", ScriptClock(), file.c_str(), ow, oh, wideExtra);
    }

    // -----------------------------------------------------------------------------------------
    // Events

    void Events(MenuIn& in)
    {
        SDL_Event e;
        while (SDL_PollEvent(&e))
        {
            switch (e.type)
            {
#ifdef GBAW_EMBEDDED
            case SDL_APP_WILLENTERBACKGROUND:
            case SDL_APP_TERMINATING:
                FinishSaveInProgress(1500);
                SaveAutomatic();
                break;
#endif
            case SDL_QUIT:
                quit = true;
                break;
            case SDL_RENDER_TARGETS_RESET:
            case SDL_RENDER_DEVICE_RESET:
                ResetTexCaches();
                break;
            case SDL_KEYDOWN:
            case SDL_KEYUP:
            {
                const bool down = e.type == SDL_KEYDOWN;
                const SDL_Scancode sc = e.key.keysym.scancode;
                if (sc < SDL_NUM_SCANCODES) key[sc] = down;
                if (!down) break;
#ifdef GBAW_EMBEDDED
                // (KEYS AND BUTTONS waiting for a key: this one, Esc cancelling.)
                if (keysCapture >= 0 && !keysPad && !e.key.repeat && SDL_GetTicks() - keysAt > 200)
                {
                    if (sc == SDL_SCANCODE_ESCAPE) { keysCapture = -1; const int sel = pause.selected; BuildPause(); pause.selected = sel; }
                    else KeysTake(false, sc);
                    break;
                }
#endif
                padLast = false;
                switch (sc)
                {
                case SDL_SCANCODE_AC_BACK: // (Android's back button or gesture)
                    if (!e.key.repeat) (screen == LIST ? in.escape : screen == PLAY && !paused ? in.menu : in.back) = true;
                    break;
#ifdef GBAW_EMBEDDED
                case SDL_SCANCODE_N: // (FULLDEX NAV, as in the DS games)
                    if (!e.key.repeat && screen == PLAY && !paused && core) navToggle = true;
                    break;
#endif
                case SDL_SCANCODE_UP: in.up = true; break;
                case SDL_SCANCODE_DOWN: in.down = true; break;
                case SDL_SCANCODE_LEFT: in.left = true; break;
                case SDL_SCANCODE_RIGHT: in.right = true; break;
                case SDL_SCANCODE_RETURN:
                case SDL_SCANCODE_KP_ENTER:
                case SDL_SCANCODE_X:
                    if (e.key.repeat || (sc == SDL_SCANCODE_X && TypingNow())) break;
                    if (dexTyping && sc != SDL_SCANCODE_X) in.submit = true; // (the keyboard's Enter: SEARCH)
                    else in.accept = true;
                    break;
                case SDL_SCANCODE_Z:
                    if (!e.key.repeat && !TypingNow()) in.back = true;
                    break;
                case SDL_SCANCODE_BACKSPACE:
                    if (!e.key.repeat)
                    {
                        if (dexTyping) in.erase = true;
                        else
#ifdef GBAW_EMBEDDED
                        if (typing) in.erase = true;
                        else
#endif
                            in.back = true;
                    }
                    break;
                case SDL_SCANCODE_ESCAPE:
#ifdef GBAW_EMBEDDED
                    // (As the DS games' menu: ESC goes back a page, and from the first page to the game.)
                    if (!e.key.repeat) (screen == LIST ? in.escape : paused ? in.back : in.menu) = true;
#else
                    if (!e.key.repeat) (screen == LIST ? in.escape : in.menu) = true;
#endif
                    break;
                case SDL_SCANCODE_H: if (!TypingNow()) in.settings = true; break;
                case SDL_SCANCODE_O: if (!TypingNow()) in.folder = true; break;
                case SDL_SCANCODE_R:
                    if (screen == LIST && !TypingNow()) Rescan();
                    break;
                case SDL_SCANCODE_F11: ToggleFullscreen(); break;
                case SDL_SCANCODE_C:
                    if (!e.key.repeat && screen == PLAY && !paused) ZoomCycle();
                    break;
                default: break;
                }
                break;
            }
            case SDL_TEXTINPUT:
#ifdef GBAW_EMBEDDED
                if (dexTyping && pausePage == P_DEXKEYS)
                {
                    // (Capitals, as the keyboard's keys type.)
                    for (const char* t = e.text.text; *t; t++) if (dexQuery.size() < 24) dexQuery += (char)std::toupper((unsigned char)*t);
                    BuildPause();
                    break;
                }
#endif
#ifdef GBAW_EMBEDDED
                if (typing)
                {
                    std::string& field = raField == 0 ? raUser : raPass;
                    field += e.text.text;
                    if (field.size() > 128) field.resize(128);
                }
#endif
                break;
            case SDL_CONTROLLERDEVICEADDED:
                pads.Open(e.cdevice.which);
                break;
            case SDL_CONTROLLERDEVICEREMOVED:
                pads.Close(e.cdevice.which);
                break;
            case SDL_JOYDEVICEADDED:
                pads.Open(e.jdevice.which);
                break;
            case SDL_JOYDEVICEREMOVED:
                pads.Close(e.jdevice.which);
                break;
            case SDL_FINGERDOWN:
            case SDL_FINGERMOTION:
            case SDL_FINGERUP:
                Finger(e.tfinger, in);
                break;
            case SDL_MOUSEBUTTONDOWN:
                if (e.button.button == SDL_BUTTON_LEFT && e.button.which != SDL_TOUCH_MOUSEID &&
                    (screen != PLAY || paused))
                {
                    int ww = 0, wh = 0;
                    SDL_GetWindowSize(win, &ww, &wh);
                    if (ww > 0 && wh > 0)
                    {
                        // A trackpad reports mouse positions in window points. Finger() maps
                        // normalised positions onto the output pixels, including HiDPI windows.
                        SDL_TouchFingerEvent tap{};
                        tap.type = SDL_FINGERDOWN;
                        tap.x = float(e.button.x) / ww;
                        tap.y = float(e.button.y) / wh;
                        Finger(tap, in, false);
                    }
                }
                break;
            case SDL_JOYBUTTONDOWN:
            case SDL_CONTROLLERBUTTONDOWN:
            {
                int rawBtn = e.type == SDL_CONTROLLERBUTTONDOWN ? (int)e.cbutton.button : -1;
                if (e.type == SDL_JOYBUTTONDOWN)
                {
                    if (!pads.HasJoystick(e.jbutton.which)) break;
                    rawBtn = Pads::JoyButtonToController(e.jbutton.button);
                    if (rawBtn < 0) break;
                }
                padLast = true;
                touchUi = false;
#ifdef GBAW_EMBEDDED
                // (KEYS AND BUTTONS waiting for a controller button: this one.)
                if (keysCapture >= 0 && keysPad && SDL_GetTicks() - keysAt > 200)
                {
                    if (SDL_GetTicks() - keysAt > 5000) { keysCapture = -1; const int sel = pause.selected; BuildPause(); pause.selected = sel; }
                    else KeysTake(true, rawBtn);
                    break;
                }
#endif
                const bool byLabel = ByLabel();
                const int b = e.type == SDL_CONTROLLERBUTTONDOWN ? Labelled(rawBtn) : rawBtn;
                if (b == (byLabel ? SDL_CONTROLLER_BUTTON_A : SDL_CONTROLLER_BUTTON_B)) in.accept = true;
                if (b == (byLabel ? SDL_CONTROLLER_BUTTON_B : SDL_CONTROLLER_BUTTON_A)) in.back = true;
                if (b == SDL_CONTROLLER_BUTTON_Y && screen == LIST) in.settings = true;
                if (b == SDL_CONTROLLER_BUTTON_X && screen == LIST) Rescan();
#if defined(__SWITCH__)
                // (+ leaves the program from the game list, as Switch homebrew does.)
                if (b == SDL_CONTROLLER_BUTTON_START && screen == LIST) in.escape = true;
#endif
                // The pause menu: START (+), as in the DS games, as it is let go (pressed with
                // SELECT (-) it is the GBA's START instead); START BUTTON GBA START: the other way
                // round. The Guide (Home, PS) button and a stick click open it too.
                // (ZOOM AND LOOK AROUND: in a game it knows, a click of the right stick zooms instead.)
                if (b == SDL_CONTROLLER_BUTTON_RIGHTSTICK && screen == PLAY && !paused && ZoomOn()) ZoomCycle();
#ifdef GBAW_EMBEDDED
                // (FULLDEX NAV: a click of the left stick in a game, as in the DS games.)
                else if (b == SDL_CONTROLLER_BUTTON_LEFTSTICK && screen == PLAY && !paused && core && !set.hot.navOff) navToggle = true;
#endif
                else if (b == SDL_CONTROLLER_BUTTON_GUIDE || b == SDL_CONTROLLER_BUTTON_LEFTSTICK || b == SDL_CONTROLLER_BUTTON_RIGHTSTICK)
                    in.menu = true;
                if (screen == PLAY)
                {
                    const bool startIsGba = set.hot.gbaStartIsStart;
                    const Uint32 now = SDL_GetTicks();
                    if (b == SDL_CONTROLLER_BUTTON_START)
                    {
                        plusHeld = true;
                        plusAt = now;
                    }
                    if (b == SDL_CONTROLLER_BUTTON_BACK) minusAt = now;
                    if ((b == SDL_CONTROLLER_BUTTON_START || b == SDL_CONTROLLER_BUTTON_BACK) && !comboOn &&
                        pads.Button(SDL_CONTROLLER_BUTTON_START) && pads.Button(SDL_CONTROLLER_BUTTON_BACK))
                    {
                        comboOn = plusCombo = true;
                        // (Not with A and B held too: that is the games' soft reset, above.)
                        if (startIsGba && !(pads.Button(SDL_CONTROLLER_BUTTON_A) && pads.Button(SDL_CONTROLLER_BUTTON_B))) in.menu = true;
                    }
                }
                break;
            }
            case SDL_JOYBUTTONUP:
            case SDL_CONTROLLERBUTTONUP:
            {
                int b = e.type == SDL_CONTROLLERBUTTONUP ? Labelled(e.cbutton.button) : -1;
                if (e.type == SDL_JOYBUTTONUP)
                {
                    if (!pads.HasJoystick(e.jbutton.which)) break;
                    b = Pads::JoyButtonToController(e.jbutton.button);
                    if (b < 0) break;
                }
                const Uint32 now = SDL_GetTicks();
                if (b == SDL_CONTROLLER_BUTTON_START && plusHeld)
                {
                    if (screen == PLAY && !plusCombo && !set.hot.gbaStartIsStart) in.menu = true;
                    if (!comboOn && now - plusAt < 150) plusPulse = now + 150;
                    plusHeld = plusCombo = false;
                }
                if (b == SDL_CONTROLLER_BUTTON_BACK && !comboOn && now - minusAt < 150) minusPulse = now + 150;
                if ((b == SDL_CONTROLLER_BUTTON_START || b == SDL_CONTROLLER_BUTTON_BACK) &&
                    !pads.Button(SDL_CONTROLLER_BUTTON_START) && !pads.Button(SDL_CONTROLLER_BUTTON_BACK))
                    comboOn = false;
                break;
            }
            case SDL_CONTROLLERAXISMOTION:
                // The left trigger opens the pause menu too (it has nothing else to do).
                if (e.caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERLEFT)
                {
                    const bool held = e.caxis.value > 16000;
                    if (held && !leftTrigger)
                    {
                        padLast = true;
                        in.menu = true;
                    }
                    leftTrigger = held;
                }
                break;
            case SDL_WINDOWEVENT:
                if (e.window.event == SDL_WINDOWEVENT_FOCUS_LOST)
                {
                    std::fill(std::begin(key), std::end(key), false); fastInputFocused = false; fastButton.Block(); fingers.clear(); touchHeld = 0;
#ifdef GBAW_EMBEDDED
                    GbaGlass::CancelTouch();
#endif
                }
                else if (e.window.event == SDL_WINDOWEVENT_FOCUS_GAINED) fastInputFocused = true;
                break;
            default:
                break;
            }
        }
        pads.MenuDirs(in);
    }

    // A finger on the screen: the on-screen controls while playing, taps in the menus.
    void Finger(const SDL_TouchFingerEvent& f, MenuIn& in, bool fromFinger = true)
    {
        int ow, oh;
        SDL_GetRendererOutputSize(ren, &ow, &oh);
        const float x = (f.x * ow - uiOffX) / uiScale, y = (f.y * oh - uiOffY) / uiScale;
        if (fromFinger) touchUi = true;
        padLast = false;
        if (screen == PLAY && !paused)
        {
            if (f.type == SDL_FINGERUP)
                fingers.erase(f.fingerId);
            else
            {
                touchLayout.zoomOn = ZoomOn();
                const uint32_t m = Touch::Hit(touchLayout, x, y);
                if (f.type == SDL_FINGERDOWN)
                {
                    if (m & (1u << Touch::MENU)) in.menu = true;
                    // (The >> button on the screen: a tap turns fast forward on, another off.)
                    if (m & (1u << Touch::FAST)) fastToggle = !fastToggle;
                    // (ZOOM: zooms out a step, as a click of the right stick does; phones have no right stick.)
                    if ((m & (1u << Touch::ZOOM)) && ZoomOn()) ZoomCycle();
#ifdef GBAW_EMBEDDED
                    // (FULLDEX NAV: its button opens and closes the watch; a tap on an app uses it, one off the
                    // watch and the controls closes it.)
                    if (m & (1u << Touch::NAV)) navToggle = true;
                    else if (navOpen && core)
                    {
                        GbaGlass::Nav at;
                        at.centre = touchUi;
                        NavLook(at);
                        const int hit = GbaGlass::NavHit(at, ow, oh, (int)(f.x * ow), (int)(f.y * oh));
                        if (hit >= 0) { navSel = hit; NavUse(hit); return; }
                        if (hit == -2) return;
                        if (!(m & 0x3FF)) { navOpen = false; holdKeys = true; return; }
                    }
#endif
                    if (m & 0x3FF)
                    {
                        touchTap |= m & 0x3FF;
                        touchTapFrames = 3;
                    }
                }
                fingers[f.fingerId] = m & 0x3FF;
            }
            touchHeld = 0;
            for (const auto& kv : fingers) touchHeld |= kv.second;
            return;
        }
        fingers.clear();
        touchHeld = 0;
#ifdef GBAW_EMBEDDED
        if (screen == PLAY && paused && fromFinger)
        {
            GbaGlass::Input gi;
            const auto phase = f.type == SDL_FINGERDOWN ? GbaGlass::TOUCH_DOWN :
                               f.type == SDL_FINGERUP ? GbaGlass::TOUCH_UP : GbaGlass::TOUCH_MOVE;
            GbaGlass::Touch(glass, phase, f.fingerId, (int)(f.x * ow), (int)(f.y * oh), gi, glassSlider, glassPick);
            glassSel = glass.selected;
            in.left |= gi.left; in.right |= gi.right; in.accept |= gi.accept; in.back |= gi.back;
            return;
        }
#endif
        if (f.type != SDL_FINGERDOWN) return;
        if (backRect.Has(x, y))
        {
            in.back = true;
            return;
        }
        if (settingsRect.Has(x, y))
        {
            in.settings = true;
            return;
        }
#ifdef GBAW_EMBEDDED
        if (screen == PLAY && paused)
        {
            // (The glass menu is the window's size: the tap in its pixels.)
            GbaGlass::Input gi;
            GbaGlass::Tap(glass, (int)(f.x * ow), (int)(f.y * oh), gi, glassSlider, glassPick);
            glassSel = glass.selected;
            if (gi.left) in.left = true;
            if (gi.right) in.right = true;
            if (gi.accept) in.accept = true;
            if (gi.back) in.back = true;
            return;
        }
#endif
        if (screen == PLAY && paused)
        {
            for (int i = 0; i < (int)pause.rows.size(); i++)
                if (pause.rows[i].Has(x, y))
                {
                    pause.selected = i < (int)pause.rowItem.size() ? pause.rowItem[i] : i;
                    in.accept = true;
                    return;
                }
            if (!pause.box.Has(x, y)) in.back = true;
            return;
        }
        for (const auto& r : tapRects)
            if (r.first.Has(x, y))
            {
                if (screen == LIST)
                {
                    listSel = r.second;
                    in.accept = true;
                }
                else if (screen == SETTINGS)
                {
                    if (settingsSel == r.second) in.right = true;
                    settingsSel = r.second;
                }
                return;
            }
        // (The list with no games, or no folder yet: a tap anywhere chooses the folder.)
        if (screen == LIST && (games.empty() || needFolder)) in.accept = true;
    }

    // Test scripts push their key presses as events, so they go the same way as real ones.
    long long ScriptClock() const { return realTime ? (long long)gameFrames : frame; }
    void Script()
    {
        const long long now = ScriptClock();
        for (ScriptLine& l : script)
        {
            const bool down = l.done == 0 && now >= l.frame, up = l.done == 1 && now >= l.frame + l.hold;
            if (l.what == "key" && (down || up))
            {
                SDL_Event e{};
                e.type = down ? SDL_KEYDOWN : SDL_KEYUP;
                e.key.state = down ? SDL_PRESSED : SDL_RELEASED;
                e.key.keysym.scancode = SDL_GetScancodeFromName(l.arg.c_str());
                e.key.keysym.sym = SDL_GetKeyFromScancode(e.key.keysym.scancode);
                SDL_PushEvent(&e);
                l.done++;
            }
            if (l.what == "click" && (down || up))
            {
                // "click FRAME X,Y [HOLD]": a mouse click, without synthetic finger events.
                int ww = 0, wh = 0;
                float x = 0, y = 0;
                SDL_GetWindowSize(win, &ww, &wh);
                sscanf(l.arg.c_str(), "%f,%f", &x, &y);
                SDL_Event e{};
                e.type = down ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;
                e.button.button = SDL_BUTTON_LEFT;
                e.button.state = down ? SDL_PRESSED : SDL_RELEASED;
                e.button.x = int(x * ww);
                e.button.y = int(y * wh);
                SDL_PushEvent(&e);
                l.done++;
            }
            if (l.what == "touch" && (down || up))
            {
                // "touch FRAME X,Y [HOLD]": a finger at X, Y (0 to 1 across the window)
                SDL_Event e{};
                e.type = down ? SDL_FINGERDOWN : SDL_FINGERUP;
                e.tfinger.fingerId = 1;
                sscanf(l.arg.c_str(), "%f,%f", &e.tfinger.x, &e.tfinger.y);
                SDL_PushEvent(&e);
                l.done++;
            }
#ifdef GBAW_CHEATS
            if (l.what == "cheat" && down && core)
            {
                std::string name = l.arg;
                for (char& c : name) if (c == '_') c = ' ';
                for (int i = 0; i < GbaCheats::COUNT; i++)
                    if (name == GbaCheats::About(i).name) cheats.Set(i, !cheats.On(i));
                for (UserCheat& u : userCheats)
                    if (name == u.name && u.set) u.set->enabled = !u.set->enabled;
                fprintf(stderr, "[gba] test: cheat %s, %d on\n", name.c_str(), cheats.OnCount());
                l.done = 2;
            }
            if (l.what == "give" && down && core)
            {
                unsigned item = 0, qty = 0;
                if (sscanf(l.arg.c_str(), "%u:%u", &item, &qty) == 2) cheats.Give(cheatBus, (uint16_t)item, (uint16_t)qty);
                l.done = 2;
            }
            if (l.what == "cheatreport" && down && core)
            {
                fprintf(stderr, "[gba] report %lld: %s\n", now, cheats.Report(cheatBus).c_str());
                l.done = 2;
            }
#endif
            // (Tests: what a game keeps in the RAM the widescreen patches use, 0x0203FF00-0x0203FFF0,
            // played without one: a hack that uses it can't take a patch there.)
            // (Test: EWRAM, IWRAM, I/O and VRAM, raw, into the file the line names: where the player is and what the
            // map holds, read by a script.)
            if (l.what == "memdump" && down && core && l.arg != "x")
            {
                if (FILE* f = fopen(l.arg.c_str(), "wb"))
                {
                    for (uint32_t a = 0x02000000; a < 0x02040000; a++) fputc((int)core->rawRead8(core, a, -1) & 0xFF, f);
                    for (uint32_t a = 0x03000000; a < 0x03008000; a++) fputc((int)core->rawRead8(core, a, -1) & 0xFF, f);
                    // (then the I/O registers and video memory: which layers use which tiles)
                    for (uint32_t a = 0x04000000; a < 0x04000400; a++) fputc((int)core->rawRead8(core, a, -1) & 0xFF, f);
                    for (uint32_t a = 0x06000000; a < 0x06018000; a++) fputc((int)core->rawRead8(core, a, -1) & 0xFF, f);
                    fclose(f);
                }
                l.done = 2;
            }
            if (l.what == "ramcheck" && down && core)
            {
                int used = 0;
                std::string first;
                for (uint32_t a = 0x0203FF00; a < 0x0203FFF0; a++)
                {
                    const unsigned v = (unsigned)core->rawRead8(core, a, -1) & 0xFF;
                    if (v && v != 0xFF && used++ < 8)
                    {
                        char b[24];
                        snprintf(b, sizeof b, " %X=%02X", (unsigned)a, v);
                        first += b;
                    }
                }
                fprintf(stderr, "[gba] ramcheck %lld: %d bytes used%s\n", now, used, first.c_str());
                // (and to the file the line names: a Windows build has no console)
                if (l.arg != "x")
                    if (FILE* f = fopen(l.arg.c_str(), "a"))
                    {
                        fprintf(f, "ramcheck %lld: %d bytes used%s\n", now, used, first.c_str());
                        fclose(f);
                    }
                l.done = 2;
            }
            if (l.what == "quit" && down)
            {
                quit = true;
                l.done = 2;
            }
            // ("set FRAME key=value": a setting changed as the menu would, for the tests.)
            if (l.what == "set" && down)
            {
                const size_t eq = l.arg.find('=');
                if (eq != std::string::npos)
                {
                    set.values[l.arg.substr(0, eq)] = l.arg.substr(eq + 1);
                    set.Refresh();
                    if (l.arg.substr(0, eq) == "fast_lock") fastToggle = set.Get("fast_lock") == "1";
                }
                l.done = 2;
            }
            if (l.what == "page" && down && core)
            {
                // (Tests: "page <frame> <number>": the pause menu opened on that page (its place in PausePage), for pictures.)
                if (!paused) OpenPause();
                if (compConfig) ReadCompanion();   // (as a player's way there would: the party and bag as they are now)
                pausePage = (PausePage)atoi(l.arg.c_str());
                BuildPause();
                pause.selected = 0;
                l.done = 2;
            }
        }
    }
    void ScriptShots()
    {
        const long long now = ScriptClock();
        for (ScriptLine& l : script)
            if (l.what == "shot" && l.done == 0 && now >= l.frame)
            {
                Shot(l.arg);
                l.done = 2;
                shotTaken = true;
            }
    }

    // -----------------------------------------------------------------------------------------

    // The sound queued against Sound()'s target: -1 running low (under 3/8 of twice the target), 1 near full (over
    // 7/10 of it), else 0.
    int AudioGuard()
    {
        if (!audio || have.freq <= 0) return 0;
        const double frameBytes = have.freq / Fps * 4;
        const double target = std::max(frameBytes * 4, have.samples * 4.0 * 2);
        const double queued = SDL_GetQueuedAudioSize(audio);
        return queued < target * 0.75 ? -1 : queued > target * 1.4 ? 1 : 0;
    }

    int Run()
    {
        fpsSince = SDL_GetTicks();
        // Frame pacing: when the pictures come 60, 120, 180 or 240 times a second (vsync on a
        // screen at that rate), one GBA frame every 1, 2, 3 or 4 of them, so each is shown for the
        // same time; otherwise (144 Hz, no vsync, or the game not keeping up) by the clock, 60 a
        // second. The rate is measured every 120 pictures rather than taken from the screen's
        // mode: Android can hold an app to 60 on a 120 Hz screen, and vsync may not really be on.
        // A rate counts when it is within 2% of one of those twice running (pictures that only
        // happen to take about a 60th of a second each, with no vsync, wander more than that),
        // and holds until it is 10% off. By the clock until then.
        int refresh = 0;
        SDL_DisplayMode mode;
        if (!SDL_GetWindowDisplayMode(win, &mode)) refresh = mode.refresh_rate;
        int perFrame = 1; // pictures for each GBA frame
        const bool canLock = realTime && !getenv("GBAW_TEST_CLOCK");
        bool lockToVsync = false;
        int catchUps = 0; // (frames run at once in a row for the sound, below)
        PresentClock presentClock;
        FastForwardPace ffPace;
        int vsyncCount = 0, lastEven = 0;
        if (realTime) Note("screen %d Hz", refresh);
        Uint64 vsyncCheckStart = SDL_GetPerformanceCounter();
        int vsyncCheckFrames = 0;
        const Uint64 freq = SDL_GetPerformanceFrequency();
        Uint64 last = SDL_GetPerformanceCounter();
        double due = 0;
        // (For GBAW_TEST_REALTIME: how steady the pictures came, from the game's start to the
        // first screenshot, which takes long enough to show as a gap itself.)
        // (Also how evenly the game's frames were spaced: each one should come 1/60 s after the
        // one before; an uneven one shows as a judder.)
        Uint64 playStart = 0, playEnd = 0, lastGameFrameAt = 0;
        unsigned long long playFrames0 = 0, playFrames1 = 0;
        int pictures = 0, gaps = 0, spaced = 0, uneven = 0;
        double longest = 0;
#if defined(__SWITCH__) && defined(GBAW_EMBEDDED)
        int clockCheck = 0;
#endif
        shortcutWas[0] = shortcutWas[1] = shortcutWas[2] = false;
        while (!quit)
        {
            if (testMode) Script();
#if defined(__ANDROID__)
            // Back from Android's folder picker: the chosen folder's games.
            if (pickingFolder && !Android::Picking())
            {
                pickingFolder = false;
                Folders("");
                Rescan();
            }
#endif
            MenuIn in;
            Events(in);
            if (screen == LIST) ListInput(in);
            else if (screen == SETTINGS) SettingsInput(in);
            else if (paused)
            {
                BuildPause();
                if (pause.items.empty()) pause.selected = 0;
                else if (pause.selected < 0 || pause.selected >= (int)pause.items.size())
                    pause.selected = std::max(0, std::min(pause.selected, (int)pause.items.size() - 1));
                PauseInput(in);
                BuildPause();
                if (!pause.items.empty() && (pause.selected < 0 || pause.selected >= (int)pause.items.size()))
                    pause.selected = (int)pause.items.size() - 1;
            }
            else if (in.menu) OpenPause();

            if (fastButton.Update(set.hot.fastToggleBtn, FastDown(), fastInputFocused && screen == PLAY && !paused, fastToggle))
            {
                set.values["fast_lock"] = fastToggle ? "1" : "0";
                set.Refresh();
                set.Save(); set.ToHost("fast_lock");
            }
            const Uint64 now = SDL_GetPerformanceCounter();
            const double dt = (double)(now - last) / freq;
            last = now;
            const unsigned long long framesBefore = gameFrames;
#if defined(__SWITCH__) && defined(GBAW_EMBEDDED)
            // (#352: boost Switch clocks while fast forwarding, as the DS player does (#227),
            // returning to standard clocks during normal play and pause.)
            const bool wantBoost = core && screen == PLAY && !paused && FastForward();
            SwitchPlatform::FastClock(wantBoost);
            if (wantBoost)
            {
                if (++clockCheck >= 600) { clockCheck = 0; SwitchPlatform::FastClockCheck(); }
            }
#endif
            int ranSpeed = 0;
            double shownFrameDur = -1.0;
            if (core && screen == PLAY && !paused)
            {
                int run = 1;
                if (lockToVsync)
                    run = ++vsyncCount >= perFrame ? 1 : 0;
                if (run && lockToVsync) vsyncCount = 0;
                // The sound guards the pace (PokeDaisy's vsyncPace, GitHub #80 there): with a refresh missed its frame
                // never ran and the sound buffer runs low, so the next frame runs at once (two in a row at most) rather
                // than the buffer running dry, which was the crackle; a buffer near full waits for the next refresh.
                // The small rate nudge in Sound() keeps it near its target in between.
                if (lockToVsync && audio && !FastForward() && SceneSpeed() <= 1)
                {
                    const int g = AudioGuard();
                    if (g < 0 && catchUps < 2) { run += 1; catchUps++; }
                    else if (g > 0 && run) { run = 0; vsyncCount = perFrame - 1; }
                    if (g >= 0) catchUps = 0;
                }
                if (realTime && !lockToVsync)
                {
                    due += dt * Fps;
                    run = (int)due;
                    due -= run;
                    if (run > 4)
                    {
                        run = 4; // (after a stall: carry on rather than racing to catch up)
                        due = 0;
                    }
                    // #271, #296: paced by the clock (a phone's 120 Hz screen whose vsync returns at once, the
                    // Switch), the sound guards the pace too, as with vsync above. The clock's 60 a second and
                    // the sound device's own clock drift apart by more than the small rate nudge in Sound()
                    // can make up, and a picture that blocks now and then loses frames the clock never gives
                    // back: the buffer ran dry, heard as slow, crackly sound at normal speed while fast
                    // forward (its own clock: the queue) sounded right.
                    if (audio && !FastForward() && SceneSpeed() <= 1)
                    {
                        const int g = AudioGuard();
                        if (g < 0 && catchUps < 2) { run += 1; catchUps++; }
                        else if (g > 0 && run > 0) { run -= 1; due = 0; }
                        if (g >= 0) catchUps = 0;
                    }
                }
                // SAVE STATE, LOAD STATE and RESET GAME as KEYS AND BUTTONS sets them, as in the DS games (a
                // quick restart without the menu): once as each goes down, not while paused.
                {
                    const int acts[3] = { Controls::SAVE, Controls::LOAD, Controls::RESET };
                    for (int i = 0; i < 3; i++)
                    {
                        const int sc = ctl.Key(acts[i]);
                        const bool down = !paused && ((sc > 0 && sc < SDL_NUM_SCANCODES && key[sc]) || PadAct(acts[i]));
                        if (down && !shortcutWas[i])
                        {
                            fprintf(stderr, "[gba] shortcut: %s\n", i == 0 ? "save state" : i == 1 ? "load state" : "reset");
                            if (i == 0) SaveState();
                            else if (i == 1) LoadState();
                            else { ResetGame(); Toast("GAME RESET"); }
                        }
                        shortcutWas[i] = down;
                    }
                }
                int speed = FastForward() ? std::max(2, set.hot.ffSpeed) : SceneSpeed();
                {
                    const uint32_t dirMask = (1u << K_UP) | (1u << K_DOWN) | (1u << K_LEFT) | (1u << K_RIGHT);
                    const uint32_t dirs = GameKeys() & dirMask;
                    if (dirs & ~tapDirs) tapSince = SDL_GetTicks();
                    tapDirs = dirs;
                    // (Fast forward switched on, by the Toggle button or the menu, stays on whatever
                    // is pressed, as in the DS games (#111, #156): the quarter second at normal speed is
                    // for fast forward held on its button, where a quick tap in a menu moved twice.)
                    // (Walking in the overworld with nothing open: the games don't repeat a direction
                    // there, so fast forward stays on, as in the DS games (Discord: it dropped out for a
                    // moment at every turn). Menus, text, battles and games it can't read keep the rule.)
                    const bool freeWalk = gpField && (gpState & PK_FIELD_KNOWN) &&
                        !(gpState & (PK_FIELD_LOCKED | PK_FIELD_BATTLE | PK_FIELD_TEXT | PK_FIELD_WINDOW)) && fly.OnField();
                    tapSlow = speed > 1 && dirs && !fastToggle && !freeWalk && SDL_GetTicks() - tapSince < 250;
                    if (tapSlow) speed = 1;
                }
                if (realTime && !lockToVsync) run = FastForwardPace::ClampRun(run, speed, due);
                if (run > 0) ranSpeed = speed;
                if (realTime && run > 0 && speed > 1)
                {
                    // (#352: run hidden fast-forward frames only while they fit inside one display refresh,
                    // then run the shown frame so pictures present smoothly instead of stuttering.)
                    const double refreshSec = lockToVsync ? 1.0 / (60.0 * perFrame) : 1.0 / 60.0;
                    int hidden = 0;
                    while (ffPace.AnotherHidden(hidden, speed, (double)(SDL_GetPerformanceCounter() - now) / freq, refreshSec))
                    {
                        const Uint64 h0 = SDL_GetPerformanceCounter();
                        RunFrame(true, true, false, true);
                        ffPace.NoteHidden((double)(SDL_GetPerformanceCounter() - h0) / freq);
                        hidden++;
                    }
                    if (hidden > 0) ZoomSkipFinalHidden();
                    const Uint64 s0 = SDL_GetPerformanceCounter();
                    RunFrame(true, true, true);
                    SceneFrame(); FogFrame(); DayNightFrame(); FollowerFrame();
                    shownFrameDur = (double)(SDL_GetPerformanceCounter() - s0) / freq;
                }
                else
                {
                    const int total = run * speed;
                    for (int i = 0; i < total; i++)
                    {
                        const bool isShown = i == total - 1;
                        const bool skipWide = !isShown && i < total - 2;
                        RunFrame(true, speed > 1, isShown, skipWide);
                    }
                    if (run > 0) { SceneFrame(); FogFrame(); DayNightFrame(); FollowerFrame(); }
                }
            }
            else
                due = 0;
#ifdef GBAW_EMBEDDED
            if (raReady && ra && ra->pump) ra->pump(ra->ud, paused || screen != PLAY);
            if (autoStateTimer.Due(SDL_GetTicks(), core && screen == PLAY && !autoStateBlocked && set.hot.autoState, paused)) SaveAutomatic();
            if (raReady && ra && ra->pop)
            {
                char msg[128] = {};
                if (ra->pop(ra->ud, msg, sizeof msg) && msg[0]) Toast(msg, 4000);
            }
#endif
            const Uint64 draw0 = SDL_GetPerformanceCounter();
            Draw();
#ifdef GBAW_EMBEDDED
            SecondFrame();
#endif
            if (shownFrameDur >= 0.0)
                ffPace.NoteShown(shownFrameDur + (double)(SDL_GetPerformanceCounter() - draw0) / freq);
            if (testMode) ScriptShots();
            const Uint64 beforePresent = SDL_GetPerformanceCounter();
            SDL_RenderPresent(ren);
            const Uint64 afterPresent = SDL_GetPerformanceCounter();
            const bool ffActive = core && screen == PLAY && !paused && (ranSpeed > 1 || FastForward());
            const bool wasUnpaced = presentClock.unpaced;
            if (realTime && !ffActive && presentClock.Observe((double)(afterPresent - beforePresent) / freq, (double)(afterPresent - now) / freq))
            {
                lockToVsync = false;
                if (!wasUnpaced) Note("vsync returned immediately; pacing pictures at 60 a second");
            }
            if (ffActive)
            {
                // (Fast forward's multi-frame batches don't reflect the screen's refresh rate.)
                vsyncCheckStart = afterPresent;
                vsyncCheckFrames = 0;
                lastEven = 0;
            }
            else if (canLock && !presentClock.unpaced && ++vsyncCheckFrames == 120)
            {
                const double secs = (double)(SDL_GetPerformanceCounter() - vsyncCheckStart) / SDL_GetPerformanceFrequency();
                const double rate = 120 / std::max(secs, 0.001);
                const int m = (int)lround(rate / 60);
                const bool even = m >= 1 && m <= 6 && std::fabs(rate - 60.0 * m) < 1.2 * m;
                const bool twice = even && m == lastEven;
                if (swapInterval > 1 && rate < 48)
                {
                    // (#250: a variable refresh screen (G-Sync, FreeSync) lasts a refresh as long as it waits
                    // for a picture, so 4 of them at 240 Hz held each one about 30 ms or more: one refresh a
                    // picture again, and the clock paces them.)
                    SDL_GL_SetSwapInterval(1);
                    swapInterval = 1;
                    Note("pictures at %.1f a second with the swap interval: a variable refresh screen? one refresh a picture", rate);
                    lockToVsync = false;
                    due = 0;
                }
                lastEven = even ? m : 0;
                if (twice && (!lockToVsync || m != perFrame))
                {
                    Note("pictures at %.1f a second: a frame every %d of them", rate, m);
                    lockToVsync = true;
                    perFrame = m;
                    vsyncCount = 0;
                }
                else if (lockToVsync && std::fabs(rate - 60.0 * perFrame) > 6.0 * perFrame)
                {
                    // (Off by more than 10%: not a one-off slow picture but the screen's rate
                    // changing, or the game not keeping up.)
                    Note("pictures at %.1f a second: pacing by the clock", rate);
                    lockToVsync = false;
                    due = 0;
                }
                vsyncCheckStart = SDL_GetPerformanceCounter();
                vsyncCheckFrames = 0;
            }
            if (testMode && realTime && core && screen == PLAY && !shotTaken)
            {
                if (!playStart)
                {
                    playStart = now;
                    playFrames0 = gameFrames;
                }
                else
                {
                    pictures++;
                    longest = std::max(longest, dt);
                    if (dt > 0.025) gaps++;
                }
                if (gameFrames != framesBefore)
                {
                    if (lastGameFrameAt)
                    {
                        spaced++;
                        if (std::fabs((double)(now - lastGameFrameAt) / freq * Fps - 1) > 0.15) uneven++;
                    }
                    lastGameFrameAt = now;
                }
                playEnd = now;
                playFrames1 = gameFrames;
            }
            if (realTime && !lockToVsync)
            {
                // (No vsync, or not at 60 Hz: don't spin faster than needed.)
                const Uint64 at = SDL_GetPerformanceCounter();
                const double spent = (double)(at - now) / freq;
                const double wait = presentClock.Until((double)at / freq);
                if (wait > 0)
                {
                    const Uint64 until = at + (Uint64)(wait * freq);
#if defined(__linux__) || defined(__ANDROID__)
                    if (wait > 0.00035)
                    {
                        struct timespec ts{};
                        clock_gettime(CLOCK_MONOTONIC, &ts);
                        const long long sleepNs = (long long)((wait - 0.00025) * 1e9);
                        if (sleepNs > 0)
                        {
                            const long long totalNs = (long long)ts.tv_nsec + sleepNs;
                            ts.tv_sec += (time_t)(totalNs / 1000000000LL);
                            ts.tv_nsec = (long)(totalNs % 1000000000LL);
                            while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &ts, nullptr) == EINTR) {}
                        }
                    }
#elif defined(__APPLE__)
                    if (wait > 0.00035)
                    {
                        const long long sleepNs = (long long)((wait - 0.00025) * 1e9);
                        if (sleepNs > 0)
                        {
                            struct timespec req{}, rem{};
                            req.tv_sec = (time_t)(sleepNs / 1000000000LL);
                            req.tv_nsec = (long)(sleepNs % 1000000000LL);
                            while (nanosleep(&req, &rem) == -1 && errno == EINTR) req = rem;
                        }
                    }
#else
                    // (Most of it asleep, the last 3 ms watching the clock: a sleep can overshoot.)
                    if (wait > 0.004) SDL_Delay((Uint32)((wait - 0.003) * 1000));
#endif
                    while (SDL_GetPerformanceCounter() < until) std::this_thread::yield();
                }
                else if (spent < 0.002) SDL_Delay(1);
            }
            frame++;
        }
        if (testMode && realTime && playStart)
        {
            SDL_RendererInfo info{};
            SDL_GetRendererInfo(ren, &info);
            int ww = 0, wh = 0;
            SDL_GetRendererOutputSize(ren, &ww, &wh);
            const double secs = (double)(playEnd - playStart) / freq;
            const unsigned long long n = playFrames1 - playFrames0;
            char how[64];
            if (lockToVsync) snprintf(how, sizeof how, "a frame every %d vsync%s", perFrame, perFrame > 1 ? "s" : "");
            else snprintf(how, sizeof how, "by the clock");
            printf("realtime: %s, %dx%d, screen %d Hz, %s: %llu game frames in %.2f s (%.2f a second), "
                   "%d pictures, %d gaps over 25 ms, longest %.1f ms, %d of %d frames unevenly spaced (%.1f%%)\n",
                   info.name ? info.name : "?", ww, wh, refresh, how, n, secs, secs > 0 ? n / secs : 0.0, pictures, gaps,
                   longest * 1000, uneven, spaced, spaced ? 100.0 * uneven / spaced : 0.0);
            fflush(stdout);
        }
#if defined(__SWITCH__) && defined(GBAW_EMBEDDED)
        SwitchPlatform::FastClock(false);
#endif
        if (core) Stop();
        return 0;
    }
};

// SDL started as the player wants it (the launcher's list sets some of these its own way).
bool InitSdl()
{
    mLogSetDefaultLogger(&gQuiet);
    // (Controllers keep working while another window has the focus, as in the DS project.)
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
#if defined(GBAW_PHONE)
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
    // Fingers are read one by one (the on-screen controls), not as a mouse; tilting the phone
    // must not move the player.
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
    SDL_SetHint(SDL_HINT_ACCELEROMETER_AS_JOYSTICK, "0");
#if defined(__ANDROID__)
    // (Controllers come through Android's own input, as in the DS project: with SDL's HIDAPI
    // drivers some pads go missing.)
    SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1");
    SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI, "0");
#elif defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE
    SDL_SetHint(SDL_HINT_IOS_HIDE_HOME_INDICATOR, "2");
#endif
#endif
#ifdef _WIN32
    // The program's own icon (resource 1) for its window.
    SDL_SetHint(SDL_HINT_WINDOWS_INTRESOURCE_ICON, "1");
    SDL_SetHint(SDL_HINT_WINDOWS_INTRESOURCE_ICON_SMALL, "1");
#endif
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER) != 0)
    {
        fprintf(stderr, "SDL: %s\n", SDL_GetError());
        return false;
    }
    return true;
}

} // namespace

#ifdef GBAW_EMBEDDED
namespace GbaWide
{

// A ROM's header (its title at 0xA0, its game code at 0xAC): a Pokemon game, or a hack that kept
// the title or code of one. (Read from the file: the list's cache does not keep the header.)
static bool LooksLikePokemon(const std::string& file)
{
    FILE* f = fopen(file.c_str(), "rb");
    if (!f) return true;
    unsigned char h[0x150] = {};
    const size_t n = fread(h, 1, sizeof h, f);
    fclose(f);
    if (n < 0xB0) return true;
    // (A Game Boy hack, Crystal Legacy or Polished Crystal: its title is in the Game Boy's header, at
    // 0x134. Read as a GBA header it was nothing, and the hack was left off the list.)
    if (Games::IsGbFileName(Games::Lower(file)) && n >= 0x143)
    {
        std::string gbTitle;
        for (int i = 0x134; i < 0x143 && h[i]; i++) gbTitle += (char)toupper(h[i]);
        return gbTitle.find("POKEMON") != std::string::npos || gbTitle.rfind("PM_", 0) == 0 || gbTitle.find("POCKET") != std::string::npos;
    }
    std::string title, code;
    for (int i = 0xA0; i < 0xAC && h[i]; i++) title += (char)toupper(h[i]);
    for (int i = 0xAC; i < 0xB0; i++) code += (char)h[i];
    if (title.find("POKEMON") != std::string::npos || title.find("POCKET") != std::string::npos) return true;
    if (Games::PatchForCode(code)) return true;
    // Other GBA Pokemon games and their hacks: Pinball (BPP), Mystery Dungeon (B24), Ultra Violet (PUV).
    static const char* const kOther[] = {"BPP", "B24", "PUV"};
    for (const char* o : kOther)
        if (!code.compare(0, 3, o)) return true;
    return false;
}

std::vector<ListGame> Find(const std::string& roms, const std::string& saves)
{
    std::vector<ListGame> out;
    Games::MakeDir(saves);
    // One cache per roms folder. The launcher looks at roms and at the app folder in turn;
    // a single shared cache would drop the first folder's results when the second was saved.
    unsigned long h = 2166136261u;
    for (unsigned char c : roms) h = (h ^ c) * 16777619u;
    char cache[64];
    snprintf(cache, sizeof cache, "/gba-rom-list-%08lx.txt", h);
    for (const Games::Game& g : Games::Scan(roms, saves, saves + cache))
    {
        // FullDex lists Pokemon games only (#152): a GBA ROM that is none of ours, takes no
        // widescreen patch, has no Pokemon game code and no POKEMON in its title (Wario Land 4)
        // is left out of the list.
        if (!g.known && g.patch.empty() && g.ips.empty() && !LooksLikePokemon(g.rom)) continue;
        ListGame l;
        l.key = g.key;
        l.name = g.name;
        l.file = g.ips.empty() ? g.rom : g.ips;
        // A ROM hack with a widescreen patch of its own (Radical Red, Unbound, ...) has its own picture
        // (art/radicalred.jpg) and name, but only that hack (hack_names.h): another hack on the same
        // engine can fit the same patch, and keeps its own name and widescreen.
        const HackNames::Hack* hack = HackNames::ForPatch(g.patch);
        const bool thatHack = hack && HackNames::IsThatHack(*hack, g.sha1, g.fileName, g.name);
        const unsigned char* own = nullptr;
        size_t ownSize = 0;
        l.art = g.patch.empty() ? std::string() : (!hack || thatHack) && Art(g.patch, own, ownSize) ? g.patch : Games::ArtCode(g.sha1);
        if (l.art.empty() && g.known && Games::IsGbFileName(g.fileName))
            for (const char* gb : { "red", "blue", "yellow", "gold", "silver", "crystal" })
                if (g.key.rfind(gb, 0) == 0 && Art(gb, own, ownSize)) { l.art = gb; break; }
        if (thatHack) l.name = hack->name; // (its name rather than the file's: RadicalRed.gba reads RADICALRED)
        l.hasSave = g.hasSave;
        l.widescreen = !g.patch.empty();
        l.hack = !g.known;
        out.push_back(l);
    }
    return out;
}

bool Art(const std::string& name, const unsigned char*& jpeg, size_t& size)
{
    for (const WideArt& a : kWideArt)
        if (a.jpg && name == a.code)
        {
            jpeg = a.jpg;
            size = a.size;
            return true;
        }
    return false;
}

// On a computer the game list closed SDL before the game and starts it again after: SDL is closed
// here too, as the list left it. Left running, the list's own start would be a second one that
// finds nothing new, and SDL tells of the controllers only when it starts: the list then had none.
// (Not on a phone or the Switch: SDL stays up there between the list and the game.)
static void LeaveSdl()
{
#if !defined(GBAW_PHONE) && !defined(__SWITCH__) && !defined(__ANDROID__) && !(defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE)
    SDL_Quit();
#endif
}
bool Play(const std::string& file, const Options& o)
{
    if (!InitSdl()) return false;
    std::unique_ptr<App> app(new App());
    app->embedded = true;
    app->ra = o.achievements;
    app->UseFolders(o.roms, o.saves, o.data);
    if (!o.controls.empty())
    {
        app->ctl.Load(o.controls);
        app->controlsPath = o.controls; // (KEYS AND BUTTONS writes its changes here)
        int keys = 0;
        for (int a = 0; a < Controls::COUNT; a++) keys += app->ctl.KeyCustom(a);
        fprintf(stderr, "[gba] keys and buttons: %d keys changed, controller %s\n", keys, app->ctl.PadCustom() ? "changed" : "as it comes");
    }
    if (const char* script = getenv("GBAW_TEST_SCRIPT"))
        if (*script) app->LoadScript(script);
    if (!app->OpenWindow(o.fullscreen ? 0 : o.w, o.fullscreen ? 0 : o.h, o.fullscreen ? 1 : 0))
    {
        fprintf(stderr, "[gba] can't open a window: %s\n", SDL_GetError());
        app->Close();
        LeaveSdl();
        return false;
    }
    app->OpenAudio();
    for (int i = 0; i < SDL_NumJoysticks(); i++) app->pads.Open(i);
    app->Rescan();
    bool started = false;
    for (const Games::Game& g : app->games)
        if (g.rom == file || g.ips == file)
        {
            fprintf(stderr, "[gba] %s (%s, widescreen patch %s)\n", file.c_str(), g.key.c_str(), g.patch.empty() ? "none" : g.patch.c_str());
            started = app->Start(g);
            break;
        }
    if (started) app->Run();
    else fprintf(stderr, "[gba] %s: not a GBA game in %s\n", file.c_str(), o.roms.c_str());
    app->Close();
    LeaveSdl();
    return started;
}

}
#else
int main(int argc, char** argv)
{
    std::string dataDir, romArg, gameArg, scriptArg;
    int winW = 0, winH = 0;
    for (int i = 1; i < argc; i++)
    {
        const std::string a = argv[i];
        auto next = [&]() { return i + 1 < argc ? std::string(argv[++i]) : std::string(); };
        if (a == "--data") dataDir = next();
        else if (a == "--rom") romArg = next();
        else if (a == "--game") gameArg = next();
        else if (a == "--script") scriptArg = next();
        else if (a == "--window")
        {
            const std::string s = next();
            sscanf(s.c_str(), "%dx%d", &winW, &winH);
        }
        else
        {
            fprintf(stderr, "usage: %s [--game emerald|ultraviolet|firered|leafgreen] [--rom FILE] [--data DIR] [--window WxH] [--script FILE]\n", argv[0]);
            return 1;
        }
    }
    if (!InitSdl()) return 1;
    static App app;
    app.Folders(dataDir);
    if (!scriptArg.empty() && !app.LoadScript(scriptArg)) return 1;
    if (!app.OpenWindow(winW, winH))
    {
        fprintf(stderr, "Can't open a window: %s\n", SDL_GetError());
        return 1;
    }
    app.OpenAudio();
    for (int i = 0; i < SDL_NumJoysticks(); i++) app.pads.Open(i);
    app.Rescan();
    if (!romArg.empty())
    {
        Games::Game g;
        g.rom = romArg;
        g.fileName = romArg.substr(romArg.find_last_of("/\\") + 1);
        std::vector<uint8_t> rom;
        if (Games::ReadFile(romArg, rom) && Games::LooksLikeGba(rom))
        {
            Games::Identify(g, rom);
            g.hasSave = true;
            app.Start(g);
        }
        else
            app.Toast("NOT A GBA ROM: " + romArg);
    }
    else if (!gameArg.empty())
    {
        bool found = false;
        for (const Games::Game& g : app.games)
            if (g.key == gameArg && !found)
            {
                found = true;
                app.Start(g);
            }
        if (!found) app.Toast("NOT IN THE ROMS FOLDER: " + gameArg);
    }
    const int rc = app.Run();
    SDL_Quit();
    return rc;
}
#endif
