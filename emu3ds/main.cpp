// FullDex 3DS Emulator: Play (Emulator) for the 3DS games.
// A small libretro host for Azahar's core (azahar_libretro), started by FullDex the way the native 3DS
// games are: its own window, the player's save kept in step with FullDex's saves folder, and FullDex's
// own game features (fdmenu.h): the glass pause menu, the screens, save states with pictures, cheats,
// the shared settings, the auto save state; FullDex's controls (+ or - the menu, ZR held fast forward,
// L3 the touch cursor, ZL touches, the right stick the free camera, R3 puts it back).
// GPL v3, as FullDex and Azahar.
#include <SDL.h>
#include <ctime>
#include <SDL_opengl.h>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <algorithm>
#include <functional>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>
#include "libretro.h"
#ifdef _WIN32
#include <windows.h>
#define DLOPEN(p) (void*)LoadLibraryW(std::filesystem::u8path(p).wstring().c_str())
#define DLSYM(h, n) (void*)GetProcAddress((HMODULE)(h), n)
#else
#include <dlfcn.h>
#define DLOPEN(p) dlopen((p), RTLD_NOW)
#define DLSYM(h, n) dlsym((h), n)
#endif

namespace fs = std::filesystem;

// ---- the core's entry points
static struct
{
    void (*init)();
    void (*deinit)();
    void (*set_environment)(retro_environment_t);
    void (*set_video_refresh)(retro_video_refresh_t);
    void (*set_audio_sample)(retro_audio_sample_t);
    void (*set_audio_sample_batch)(retro_audio_sample_batch_t);
    void (*set_input_poll)(retro_input_poll_t);
    void (*set_input_state)(retro_input_state_t);
    void (*get_system_av_info)(retro_system_av_info*);
    bool (*load_game)(const retro_game_info*);
    void (*unload_game)();
    void (*run)();
    size_t (*serialize_size)();
    bool (*serialize)(void*, size_t);
    bool (*unserialize)(const void*, size_t);
    void (*cheat_set)(unsigned, bool, const char*);
    void (*cheat_reset)();
    void (*reset)();
    void (*fulldex_freecam)(const float*, int); // (FullDex's own core build: Azahar's free camera transform)
    void (*fulldex_watch)(const uint64_t*, const uint32_t*, int); // (and the textures the game draws with: battle.h)
    uint64_t (*fulldex_seen)(uint64_t*, uint32_t*, int);
    uint64_t (*fulldex_tick)();
    uint32_t (*fulldex_bottom_count)();
    uint32_t (*fulldex_draw_count)(); // (draws with a texture in the last frame; an older core has none)
    void (*fulldex_set_wide)(float, float);
    bool (*fulldex_read)(uint32_t, void*, uint32_t);
    bool (*fulldex_write)(uint32_t, const void*, uint32_t);
    void (*fulldex_set_battle)(int);
} core;

// ---- settings from the command line
static std::string g_rom, g_data, g_save, g_title = "FullDex", g_states, g_cheats;
static bool g_mute = false, g_fullscreen = false;
static std::string g_shot;       // (tests: a picture of the window, taken at g_shotAt seconds)
static double g_shotAt = 0, g_quitAt = 0;
static std::string g_shot2; static double g_shot2At = 0;           // (a second picture)
struct ShotAt { double at; std::string file; };
static std::vector<ShotAt> g_shots;                                  // (tests: "30:a.bmp,35:b.bmp")
static double g_camAt = 0; static float g_camYaw = 0, g_camPitch = 0; // (tests: the free camera turned at a time)
struct CamTest { double at; float yaw, pitch, pivot, pivotY, fov, rot; std::string shot; bool done; };
static std::vector<CamTest> g_camTests;                              // (tests: "at:yaw:pitch:pivot:pivotY:fov:rot:picture;...")
struct Press { double at; unsigned id; double len = 0.2; };
static std::vector<Press> g_presses;                                 // (tests: buttons pressed at times, 0.2 s each)
static int g_winW0 = 1280, g_winH0 = 720; // (the window's size at the start: 16:9, as FullDex's WIDESCREEN WORLD fills it)
static double g_now = 0;                                             // (seconds since the first frame)
static int g_scale = 3;          // (3x, 1200x720, unless FullDex says otherwise)

// ---- the core's options: their defaults, then FullDex's own choices on top
static std::map<std::string, std::string> g_opts;
static std::map<std::string, std::string> g_force;
static bool g_optsChanged = true;

// ---- video
static SDL_Window* g_win = nullptr;
static SDL_GLContext g_gl = nullptr;
static retro_hw_render_callback g_hw {};
// (the core draws with Vulkan, read back into g_tex each frame: on a Mac always (Azahar has no OpenGL there), elsewhere
// with --vulkan or FULLDEX_EMU3DS_VULKAN=1)
#ifdef __APPLE__
static bool g_vulkan = true;
#else
static bool g_vulkan = false;
#endif
static std::vector<uint32_t> g_vkFrame; // (the last frame read back, top row first)
static int g_vkW = 0, g_vkH = 0;
static bool g_vkNew = false;
static std::string g_here; // (this program's folder: MoltenVK beside it on a Mac)
static GLuint g_fbo = 0, g_tex = 0, g_rb = 0;
static int g_fbW = 0, g_fbH = 0;      // (the framebuffer made for the core: its largest size)
static int g_lastW = 400, g_lastH = 240; // (the last frame's size)
static bool g_frameValid = false;
static SDL_Rect g_view {};            // (where the frame is in the window, for the mouse)

// ---- audio
static SDL_AudioDeviceID g_audio = 0;
static int g_rate = 32728;

// ---- input
static SDL_GameController* g_pad = nullptr;
static bool g_fast = false;
static bool g_quit = false;
static bool g_fastLock = false; // (FAST FORWARD on the menu: on until turned off)
static SDL_GLContext g_present = nullptr; // (the window's own context, sharing the core's textures: the core's GL state is left alone)
static std::vector<std::string> g_cheatLists; // (--cheat-list: FullDex's 3DS program's list for the game)
static std::string g_fullDexCfg, g_lang, g_menuKeys, g_textures; // (--textures: the game's HD texture pack, FullDex's)
static bool g_scaleGiven = false;
static int g_testLoad = -1, g_testSaveSlot = 9; static double g_testSaveAt = 0; // (tests: a state played from at the start, one saved at a time)

// ---- free camera (FullDex's spec: low behind, right stick turns and tilts, R3 resets, no swing)
static bool g_camOn = false;
static float g_yaw = 0, g_pitch = 0, g_dist = 0;
static float g_fov = 60.0f, g_near = 1.0f, g_far = 2000.0f, g_pivot = 30.0f; // (per game, below)
static float g_rot = 1.0f;   // (the 3DS draws its screens turned a quarter: clip x and y swapped, this way round)
static float g_pivotY = -0.3f; // (where the player stands on the screen, -1 bottom to 1 top: the camera turns about them)

// GL entry points used here (SDL gives them)
typedef void (APIENTRY* PFN_GenFramebuffers)(GLsizei, GLuint*);
typedef void (APIENTRY* PFN_BindFramebuffer)(GLenum, GLuint);
typedef void (APIENTRY* PFN_FramebufferTexture2D)(GLenum, GLenum, GLenum, GLuint, GLint);
typedef void (APIENTRY* PFN_GenRenderbuffers)(GLsizei, GLuint*);
typedef void (APIENTRY* PFN_BindRenderbuffer)(GLenum, GLuint);
typedef void (APIENTRY* PFN_RenderbufferStorage)(GLenum, GLenum, GLsizei, GLsizei);
typedef void (APIENTRY* PFN_FramebufferRenderbuffer)(GLenum, GLenum, GLenum, GLuint);
typedef void (APIENTRY* PFN_BlitFramebuffer)(GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum);
typedef GLenum (APIENTRY* PFN_CheckFramebufferStatus)(GLenum);
static PFN_GenFramebuffers pGenFramebuffers;
static PFN_BindFramebuffer pBindFramebuffer;
static PFN_FramebufferTexture2D pFramebufferTexture2D;
static PFN_GenRenderbuffers pGenRenderbuffers;
static PFN_BindRenderbuffer pBindRenderbuffer;
static PFN_RenderbufferStorage pRenderbufferStorage;
static PFN_FramebufferRenderbuffer pFramebufferRenderbuffer;
static PFN_BlitFramebuffer pBlitFramebuffer;
static PFN_CheckFramebufferStatus pCheckFramebufferStatus;
#ifndef GL_FRAMEBUFFER
#define GL_FRAMEBUFFER 0x8D40
#define GL_READ_FRAMEBUFFER 0x8CA8
#define GL_DRAW_FRAMEBUFFER 0x8CA9
#define GL_RENDERBUFFER 0x8D41
#define GL_COLOR_ATTACHMENT0 0x8CE0
#define GL_DEPTH_STENCIL_ATTACHMENT 0x821A
#define GL_DEPTH24_STENCIL8 0x88F0
#define GL_FRAMEBUFFER_COMPLETE 0x8CD5
#endif
#ifndef GL_SYNC_GPU_COMMANDS_COMPLETE
#define GL_SYNC_GPU_COMMANDS_COMPLETE 0x9117
#endif
typedef struct __GLsync* GLsyncX;
typedef GLsyncX (APIENTRY* PFN_FenceSync)(GLenum, GLbitfield);
typedef void (APIENTRY* PFN_WaitSync)(GLsyncX, GLbitfield, GLuint64);
typedef void (APIENTRY* PFN_DeleteSync)(GLsyncX);
static PFN_FenceSync pFenceSync;
static PFN_WaitSync pWaitSync;
static PFN_DeleteSync pDeleteSync;

#include "fdmenu.h"
#include "battle.h"
#include "xmenu3ds.h"
#include "menus3ds.h"
#include "battle_gl.h"
#include "scene3ds.h"
extern "C" {
#include "hw_vk.h" // (Vulkan for the core, read back into FullDex's frame texture: PokeDaisy's hw_vk.c)
}

static FILE* g_log = nullptr; // (--log: a file, as FullDex keeps game.log; else stderr)
static FILE* LogFile() { return g_log ? g_log : stderr; }
static void Log(const char* fmt, ...)
{
    va_list a;
    va_start(a, fmt);
    vfprintf(LogFile(), fmt, a);
    va_end(a);
    fflush(LogFile());
}

static void RETRO_CALLCONV CoreLog(enum retro_log_level level, const char* fmt, ...)
{
    if (level < RETRO_LOG_INFO) return;
    static const char* names[] = { "debug", "info", "warn", "error" };
    fprintf(LogFile(), "[azahar %s] ", names[level & 3]);
    va_list a;
    va_start(a, fmt);
    vfprintf(LogFile(), fmt, a);
    va_end(a);
    fflush(LogFile());
}

// ---- framebuffer for the core (its largest size, so a layout or resolution change needs no new one)
static void MakeFramebuffer(int w, int h)
{
    if (g_fbo && w <= g_fbW && h <= g_fbH) return;
    g_fbW = w; g_fbH = h;
    if (!g_fbo) pGenFramebuffers(1, &g_fbo);
    if (!g_tex) glGenTextures(1, &g_tex);
    if (!g_rb) pGenRenderbuffers(1, &g_rb);
    glBindTexture(GL_TEXTURE_2D, g_tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    pBindRenderbuffer(GL_RENDERBUFFER, g_rb);
    pRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, w, h);
    pBindFramebuffer(GL_FRAMEBUFFER, g_fbo);
    pFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_tex, 0);
    pFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, g_rb);
    if (pCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) Log("[emu3ds] framebuffer %dx%d not complete\n", w, h);
    pBindFramebuffer(GL_FRAMEBUFFER, 0);
    Log("[emu3ds] framebuffer %dx%d\n", w, h);
}

static uintptr_t RETRO_CALLCONV CurrentFramebuffer() { return g_fbo; }
static retro_proc_address_t RETRO_CALLCONV ProcAddress(const char* sym) { return (retro_proc_address_t)SDL_GL_GetProcAddress(sym); }

// ---- the environment
static bool RETRO_CALLCONV Environment(unsigned cmd, void* data)
{
    switch (cmd & ~RETRO_ENVIRONMENT_EXPERIMENTAL)
    {
    case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
        ((retro_log_callback*)data)->log = CoreLog;
        return true;
    case RETRO_ENVIRONMENT_GET_CAN_DUPE:
        *(bool*)data = true;
        return true;
    case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:
        return *(retro_pixel_format*)data == RETRO_PIXEL_FORMAT_XRGB8888;
    case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
    case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:
    {
        static std::string dir;
        dir = g_data;
        *(const char**)data = dir.c_str();
        return true;
    }
    case RETRO_ENVIRONMENT_GET_PREFERRED_HW_RENDER:
        *(unsigned*)data = g_vulkan ? RETRO_HW_CONTEXT_VULKAN : RETRO_HW_CONTEXT_OPENGL_CORE;
        return true;
    case RETRO_ENVIRONMENT_SET_HW_RENDER_CONTEXT_NEGOTIATION_INTERFACE & ~RETRO_ENVIRONMENT_EXPERIMENTAL:
        if (!g_vulkan) return false;
        hwvk_set_negotiation(data);
        return true;
    case RETRO_ENVIRONMENT_GET_HW_RENDER_INTERFACE & ~RETRO_ENVIRONMENT_EXPERIMENTAL:
        if (!g_vulkan || !hwvk_on()) return false;
        *(const void**)data = hwvk_interface();
        return true;
    case RETRO_ENVIRONMENT_SET_HW_SHARED_CONTEXT:
        return true;
    case RETRO_ENVIRONMENT_SET_HW_RENDER:
    {
        retro_hw_render_callback* cb = (retro_hw_render_callback*)data;
        if (cb->context_type == RETRO_HW_CONTEXT_VULKAN)
        {
            if (!g_vulkan || !hwvk_set_render(cb, g_here.c_str())) return false;
            g_hw = *cb;
            return true;
        }
        if (cb->context_type != RETRO_HW_CONTEXT_OPENGL_CORE && cb->context_type != RETRO_HW_CONTEXT_OPENGL) return false;
        cb->get_current_framebuffer = CurrentFramebuffer;
        cb->get_proc_address = ProcAddress;
        g_hw = *cb;
        return true;
    }
    case RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION:
        *(unsigned*)data = 2;
        return true;
    case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2:
    {
        const retro_core_options_v2* o = (const retro_core_options_v2*)data;
        for (const retro_core_option_v2_definition* d = o ? o->definitions : nullptr; d && d->key; d++)
            g_opts[d->key] = d->default_value ? d->default_value : (d->values[0].value ? d->values[0].value : "");
        for (auto& f : g_force) g_opts[f.first] = f.second;
        return true;
    }
    case RETRO_ENVIRONMENT_SET_CORE_OPTIONS:
    {
        for (const retro_core_option_definition* d = (const retro_core_option_definition*)data; d && d->key; d++)
            g_opts[d->key] = d->default_value ? d->default_value : (d->values[0].value ? d->values[0].value : "");
        for (auto& f : g_force) g_opts[f.first] = f.second;
        return true;
    }
    case RETRO_ENVIRONMENT_SET_VARIABLES:
    {
        for (const retro_variable* v = (const retro_variable*)data; v && v->key; v++)
        {
            // ("Name; first|second|...": the first is the default)
            std::string s = v->value ? v->value : "";
            const size_t semi = s.find("; ");
            if (semi != std::string::npos) s = s.substr(semi + 2);
            const size_t bar = s.find('|');
            g_opts[v->key] = bar == std::string::npos ? s : s.substr(0, bar);
        }
        for (auto& f : g_force) g_opts[f.first] = f.second;
        return true;
    }
    case RETRO_ENVIRONMENT_GET_VARIABLE:
    {
        retro_variable* v = (retro_variable*)data;
        const auto it = g_opts.find(v->key ? v->key : "");
        v->value = it == g_opts.end() ? nullptr : it->second.c_str();
        return it != g_opts.end();
    }
    case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE:
        *(bool*)data = g_optsChanged;
        g_optsChanged = false;
        return true;
    case RETRO_ENVIRONMENT_SET_GEOMETRY:
    case RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO:
        return true;
    case RETRO_ENVIRONMENT_SET_MESSAGE:
        Log("[emu3ds] message: %s\n", ((const retro_message*)data)->msg);
        return true;
    case RETRO_ENVIRONMENT_SHUTDOWN:
        g_quit = true;
        return true;
    case RETRO_ENVIRONMENT_GET_INPUT_BITMASKS:
        return true;
    case RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS:
    case RETRO_ENVIRONMENT_SET_CONTROLLER_INFO:
    case RETRO_ENVIRONMENT_SET_MEMORY_MAPS:
    case RETRO_ENVIRONMENT_SET_SERIALIZATION_QUIRKS:
    case RETRO_ENVIRONMENT_SET_SUPPORT_ACHIEVEMENTS:
    case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_DISPLAY:
    case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_UPDATE_DISPLAY_CALLBACK:
        return true;
    default:
        return false;
    }
}

// ---- video out: the frame drawn into the window, whole, centred, its aspect kept
static void RETRO_CALLCONV VideoRefresh(const void* data, unsigned w, unsigned h, size_t)
{
    if (data == RETRO_HW_FRAME_BUFFER_VALID && g_vulkan)
    {
        // (Vulkan: the core's image read back now, uploaded into g_tex when the window is drawn)
        static bool firstVk = true;
        if (firstVk) { firstVk = false; Log("[emu3ds] Vulkan: first frame %ux%u\n", w, h); }
        if (const uint32_t* px = hwvk_frame(w, h))
        {
            g_vkFrame.assign(px, px + (size_t)w * h);
            g_vkW = (int)w; g_vkH = (int)h; g_vkNew = true;
            g_lastW = (int)w; g_lastH = (int)h; g_frameValid = true;
        }
    }
    else if (data == RETRO_HW_FRAME_BUFFER_VALID) { g_lastW = (int)w; g_lastH = (int)h; g_frameValid = true; }
    else if (data) { g_lastW = (int)w; g_lastH = (int)h; } // (a duplicate is drawn again as it was)
}

static void Shot(const std::string& path);
static void SendCamera();
// (the single-screen battle buttons, battle.h: the menu up, its pieces and buttons as last laid out, a tap held on one)
static bool g_battleOn = false;
static Battle::Tracker g_bt; // (the menu up and what the corner shows)
static std::vector<Battle::Piece> g_bPieces;
static std::vector<Battle::Button> g_bButtons;
// (the game's own X menu on the one screen, its buttons cut out: xmenu3ds.h. Its textures are watched after the battle's,
// from g_xmAt; g_watchN all watched; the module its menu needs loaded; the game's D-pad key sent for a move along its column)
static XMenu3ds::State g_xm;
static int g_watchN = 0, g_xmAt = 0;
static bool g_xmModule = false;
static XMenu3ds::Key g_xmKey = XMenu3ds::K_NONE;
// (the other in-game menus on the one screen, menus3ds.h: Omega Ruby, Alpha Sapphire, X and Y. Their textures are watched
// after the X menu's, from g_mAt; the modules the game has loaded; the menu up and when each mark was last seen)
static bool g_mOn = false;
static int g_mAt = 0;
static std::vector<std::string> g_modules;
static Menus3ds::Screen g_mScreen = Menus3ds::NONE;
static Menus3ds::Marks g_marks;
static std::vector<Menus3ds::Piece> g_mPieces;
static std::vector<Menus3ds::Button> g_mButtons;
// (walking around on the one screen with MENU LAYOUTS on, X and Y's and Omega Ruby and Alpha Sapphire's field: g_field;
// the touch screen left out after a second and a half with no button but the D-pad (g_bottomHidden); the X menu's column
// worked by the D-pad (g_xmPad, the X menu cut out); the game's keys the PlayNav takes, by their ids' bits (g_navTake); the
// bottom screen touched for it (g_navTouching))
static bool g_field = false, g_bottomHidden = false, g_xmPad = false, g_navTouching = false;
static uint32_t g_navTake = 0;
// (Ultra Sun and Moon fade to black between menus, drawing nothing for a moment: frames in a row with no draw, and the
// panel left black while there are two or more, so no layout's frames or panels stand alone over the black)
static int g_quietFrames = 0;
static bool g_blank = false;
static int g_quiet = 0;
static bool g_bTap = false;
static int g_tapRegion = -1; // (a laid-out menu's piece touched where the touch falls on it, held: the drag follows it across that piece)
struct ButtonTap { double at; int index; bool done; };
static std::vector<ButtonTap> g_buttonTaps; // (tests: "t:i,...", button i tapped at t)
static double g_tapUp = 0;
struct TouchAt { double at; float x, y; bool done; };
static std::vector<TouchAt> g_touches; // (tests: the bottom screen touched at a time)
// (tests: a party Pokemon's HP set at a time, on the field, as a fight would leave it: NUZLOCKE's fainted list tried)
struct HpAt { double at; int slot, hp; bool done; };
static std::vector<HpAt> g_testHp;
static bool g_testShiny = false;
static int g_testMenu = -1; // (tests: --test-menu n, menus3ds.h's screen n laid out whatever is up, to look at a layout) // (tests: --test-shiny-foe, every wild foe made shiny as its battle starts)
static Fd::Screens g_screens;            // (where the screens were last drawn, drawable pixels)
static int g_drawW = 0, g_drawH = 0, g_winW = 1, g_winH = 1;
static int g_fpsShown = 0;
// The window: the two screens where FullDex's SCREEN LAYOUT puts them (cut from the core's frame, which has
// the 3DS's two screens one over the other as the 3DS holds them: 400 x 480 at 1x, the touch screen centred
// under the top), the touch cursor, the FPS counter, and the glass menu over it all.
static void Present()
{
    int ww = 0, wh = 0;
    SDL_GL_GetDrawableSize(g_win, &ww, &wh);
    SDL_GetWindowSize(g_win, &g_winW, &g_winH);
    g_drawW = ww; g_drawH = wh;
    Overlay::G().BindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    glViewport(0, 0, ww, wh);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    g_screens = Fd::Place(ww, wh);
    if (g_vkNew && g_vkW > 0 && g_vkW <= g_fbW && g_vkH <= g_fbH)
    {
        // (the Vulkan frame into g_tex as the OpenGL one would be: bottom row first)
        g_vkNew = false;
        glBindTexture(GL_TEXTURE_2D, g_tex);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        for (int y = 0; y < g_vkH; y++)
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, y, g_vkW, 1, GL_BGRA, GL_UNSIGNED_BYTE, &g_vkFrame[(size_t)(g_vkH - 1 - y) * g_vkW]);
    }
    if (g_frameValid && g_fbW > 0 && g_lastW > 0 && !(g_blank && !Fd::M().open))
    {
        const float k = g_lastW / 400.0f;
        const float top[4] = { 0, 480 * k / g_fbH, 400 * k / g_fbW, 240 * k / g_fbH };
        const float bot[4] = { 40 * k / g_fbW, 240 * k / g_fbH, 360 * k / g_fbW, 0 };
        const bool smooth = Fd::S().smooth;
        auto screen = [&](const Fd::Rect& r, const float* uv, bool framed)
        {
            if (!r.shown) return;
            if (framed) Overlay::Fill(ww, wh, r.x - 3, r.y - 3, r.w + 6, r.h + 6, 0, 0, 0, 0.55f); // (a dark edge round the one over the other)
            Overlay::Quad(ww, wh, r.x, r.y, r.w, r.h, g_tex, uv, 1, 1, 1, 1, smooth);
        };
        // (in a battle, the one-screen layout: the menu's own buttons over the top screen, not the whole bottom screen,
        // drawn as FullDex's built games draw them: battle.h, battle_gl.h)
        g_bPieces.clear();
        g_bButtons.clear();
        const bool merged = g_battleOn && Fd::S().battleButtons && g_screens.overlap && !Fd::S().swap && g_screens.top.shown && !Fd::M().open;
        const int kk = (int)(k + 0.5f);
        const BattleGL::Source live { g_tex, 40 * kk, 240 * kk, 320 * kk, 240 * kk };
        if (merged && BattleGL::Init(Log))
        {
            // Ultra Sun and Moon: the screen read from the bottom screen's pixels, once a frame
            if (g_bt.game == Battle::G_USUM)
            {
                static uint64_t readAt = ~0ull;
                if (g_bt.sceneOn && readAt != g_bt.now)
                {
                    readAt = g_bt.now;
                    const UsScene::State was = g_bt.scene.state;
                    bool save = false;
                    g_bt.SceneFrom(BattleGL::ReadBack(live), save);
                    if (save) BattleGL::SaveBottom(live);
                    if (g_bt.scene.state != was) Log("[emu3ds] battle: Ultra Sun and Moon's %s (frame %llu)\n", UsScene::Name(g_bt.scene.state), (unsigned long long)g_bt.now);
                }
                else if (!g_bt.sceneOn) g_bt.show = Battle::WHOLE;
            }
            if (g_bt.show == Battle::BUTTONS)
            {
                const float area[4] = { g_screens.top.x, g_screens.top.y, g_screens.top.w, g_screens.top.h };
                Battle::Layout(g_bt, area, 100, g_bPieces, g_bButtons);
            }
        }
        // (the game's X menu on the one screen: its buttons cut out over the world, xmenu3ds.h)
        const bool xcut = g_xm.up && Fd::S().menuLayouts && g_screens.overlap && !Fd::S().swap && g_screens.top.shown && !Fd::M().open && g_bPieces.empty() && BattleGL::Init(Log);
        g_xmPad = xcut && g_xm.TakesPad();
        if (xcut)
        {
            const float area[4] = { g_screens.top.x, g_screens.top.y, g_screens.top.w, g_screens.top.h };
            XMenu3ds::Layout(g_xm, area, g_bPieces, g_bButtons);
        }
        // (the other in-game menus on the one screen: their pieces in place of both screens, menus3ds.h)
        g_mPieces.clear(); g_mButtons.clear();
        const bool mcut = g_mScreen != Menus3ds::NONE && Fd::S().menuLayouts && !xcut && g_screens.overlap && !Fd::S().swap && g_screens.top.shown && !Fd::M().open && MenuGL::Init(Log);
        if (mcut)
        {
            const float area[4] = { g_screens.top.x, g_screens.top.y, g_screens.top.w, g_screens.top.h };
            // (the party's choices: where the game draws them this time, read from the bottom screen a few times a second)
            static float choiceLeft = 220; static int choiceRows = 6; static Uint32 choiceAt = 0;
            if (g_mScreen == Menus3ds::CHOICES_UP && SDL_GetTicks() - choiceAt >= 200 && BattleGL::Init(Log))
            {
                choiceAt = SDL_GetTicks();
                // (a new reading taken once read twice alike, as the buttons come up)
                static float seenLeft = -1; static int seenRows = -1;
                const float wl = choiceLeft; const int wr = choiceRows;
                const uint8_t* rb = BattleGL::ReadBack(live);
                float nl = wl; int nr = wr;
                const bool read = Menus3ds::MeasureChoices(rb, nl, nr);
                if (read && nl == seenLeft && nr == seenRows) { choiceLeft = nl; choiceRows = nr; }
                if (read) { seenLeft = nl; seenRows = nr; }
                if (wl != choiceLeft || wr != choiceRows)
                    Log("[emu3ds] menu: the party's choices from x %.1f, %d of them\n", choiceLeft, choiceRows);
            }
            // (the party: where the cursor's corners are, read a few times a second, the chosen slot cut there)
            static Uint32 cursorAt = 0;
            if (g_mScreen == Menus3ds::PARTY && SDL_GetTicks() - cursorAt >= 120 && BattleGL::Init(Log))
            {
                cursorAt = SDL_GetTicks();
                Menus3ds::Cursor& cu = Menus3ds::PartyCursor();
                float b[4] = {};
                const bool ok = Menus3ds::MeasureCursor(BattleGL::ReadBack(live), Menus3ds::PARTY_SLOTS, 6, b);
                if (ok != cu.ok || (ok && (b[0] != cu.b[0] || b[1] != cu.b[1])))
                    Log("[emu3ds] menu: the party's cursor %s %.0f,%.0f to %.0f,%.0f\n", ok ? "at" : "not read", b[0], b[1], b[2], b[3]);
                cu.ok = ok;
                if (ok) std::copy(b, b + 4, cu.b);
            }
            else if (g_mScreen != Menus3ds::PARTY) Menus3ds::PartyCursor().ok = false;
            Menus3ds::Layout(g_mScreen, area, g_bt.game == Battle::G_XY, g_marks.Recent(Menus3ds::CHOICES_XY0), choiceLeft, choiceRows, g_mPieces, g_mButtons);
        }
        const bool hideBottom = merged && (g_bt.show == Battle::HIDE || (g_bt.show == Battle::BUTTONS && g_bPieces.empty()));
        // (one screen: the touch screen over the corner is left out while it is blank (black), as while an Egg hatches
        // or a battle opens, so it hides none of the top screen's own words, such as a YES / NO; read 7 times a second,
        // left out after two blank readings, back at once)
        static bool bottomBlank = false;
        static int blankRuns = 0;
        static Uint32 blankCheck = 0;
        if (g_screens.overlap && !Fd::S().swap && !Fd::M().open && SDL_GetTicks() - blankCheck >= 150 && BattleGL::Init(Log))
        {
            blankCheck = SDL_GetTicks();
            const uint8_t* px = BattleGL::ReadBack(live);
            bool blank = px != nullptr;
            if (px) for (int i = 0; i < 320 * 240 * 3; i += 3 * 7) if (px[i] > 16 || px[i + 1] > 16 || px[i + 2] > 16) { blank = false; break; }
            blankRuns = blank ? blankRuns + 1 : 0;
            if (bottomBlank != (blankRuns >= 2)) { bottomBlank = blankRuns >= 2; Log("[emu3ds] the touch screen %s\n", bottomBlank ? "blank: left out" : "shown again"); }
        }
        if (mcut && !g_mPieces.empty())
        {
            const MenuGL::Screen mt { g_tex, 0, 480 * kk, 400 * kk, 240 * kk }, mb { g_tex, 40 * kk, 240 * kk, 320 * kk, 240 * kk };
            MenuGL::Draw(ww, wh, g_mPieces, mt, mb, (float)kk, Fd::S().smooth);
        }
        else if (hideBottom) screen(g_screens.top, top, false);
        else if ((merged || xcut) && !g_bPieces.empty())
        {
            // (X and Y's and Omega Ruby and Alpha Sapphire's X menu: the world without the top screen's "look down" bar, its
            // top 202 rows at their own shape over the whole area, as omega-nx's world(202))
            if (xcut && g_xm.kind == XMenu3ds::XY)
            {
                const float rows = 202, wide = rows * 400 / 240;
                const float crop[4] = { (400 - wide) / 2 * k / g_fbW, top[1], (400 + wide) / 2 * k / g_fbW, top[1] - rows * k / g_fbH }; // (corners: the frame bottom row first)
                screen(g_screens.top, crop, false);
            }
            else screen(g_screens.top, top, false);
            BattleGL::Draw(ww, wh, g_bPieces, live);
            // (Ultra Sun and Moon's X menu: the letters on its L and R plates, dark)
            if (xcut && XMenu3ds::LrPlates().ok)
                for (int i = 0; i < 2; i++)
                {
                    const float* r = XMenu3ds::LrPlates().r[i];
                    const float lw = r[3] * 0.38f, lh = r[3] * 0.54f;
                    for (const auto& b : XMenu3ds::LetterBlocks(i ? 'R' : 'L', r[0] + (r[2] - lw) / 2, r[1] + (r[3] - lh) / 2, lw, lh))
                        Overlay::Fill(ww, wh, b[0], b[1], b[2], b[3], 0.16f, 0.17f, 0.2f, 1);
                }
        }
        else if (!Fd::S().swap) { screen(g_screens.top, top, false); if (!(g_screens.overlap && (bottomBlank || g_bottomHidden))) screen(g_screens.bottom, bot, g_screens.overlap); }
        else { screen(g_screens.bottom, bot, false); screen(g_screens.top, top, g_screens.overlap); }
        // (the touch cursor on the stick: a dot, gold while it touches)
        const Fd::Touch& t = Fd::T();
        if (t.cursor && g_screens.bottom.shown && !Fd::M().open)
        {
            const float d = std::max(10.0f, g_screens.bottom.h / 22), cx = g_screens.bottom.x + t.cu * g_screens.bottom.w, cy = g_screens.bottom.y + t.cv * g_screens.bottom.h;
            Overlay::Fill(ww, wh, cx - d / 2 - 2, cy - d / 2 - 2, d + 4, d + 4, 0, 0, 0, 0.6f);
            Overlay::Fill(ww, wh, cx - d / 2, cy - d / 2, d, d, 1, t.down ? 0.78f : 1, t.down ? 0.2f : 1, 0.95f);
        }
    }
    Fd::MenuState& m = Fd::M();
    // (FPS COUNTER: the number in its corner, drawn by FullDex as the DS games' encounter count)
    if (Fd::S().fps && !m.open)
    {
        bool changed = false;
        const uint32_t* px = GbaGlass::NavCount(g_fpsShown, ww, wh, changed, "FPS");
        if (px && (changed || !m.fpsPic.tex || m.fpsPic.w != ww || m.fpsPic.h != wh)) m.fpsPic.Upload(px, ww, wh);
        if (m.fpsPic.tex) Overlay::Draw(ww, wh, 0, 0, (float)ww, (float)wh, m.fpsPic);
    }
    if (m.open)
    {
        // (the game as it is when the menu opens: blurred under it, and the picture of a state saved now)
        if (m.shot.empty())
        {
            std::vector<uint32_t> px((size_t)ww * wh);
            glReadBuffer(GL_BACK);
            glPixelStorei(GL_PACK_ALIGNMENT, 4);
            glReadPixels(0, 0, ww, wh, GL_BGRA, GL_UNSIGNED_BYTE, px.data());
            m.shot.resize(px.size());
            for (int y = 0; y < wh; y++) memcpy(&m.shot[(size_t)y * ww], &px[(size_t)(wh - 1 - y) * ww], (size_t)ww * 4);
            for (uint32_t& p : m.shot) p |= 0xFF000000u;
            m.shotW = ww; m.shotH = wh;
            GbaGlass::Frame(m.shot.data(), ww, wh);
            m.dirty = true;
        }
        bool changed = false;
        const uint32_t* px = GbaGlass::Draw(m.glass, ww, wh, changed);
        if (px && (changed || m.dirty || m.pic.w != ww || m.pic.h != wh)) m.pic.Upload(px, ww, wh);
        m.dirty = false;
        if (m.pic.tex) Overlay::Draw(ww, wh, 0, 0, (float)ww, (float)wh, m.pic);
    }
    static const Uint32 start = SDL_GetTicks();
    const double t = (SDL_GetTicks() - start) / 1000.0;
    g_now = t;
    if (!g_shot.empty() && g_shotAt > 0 && t >= g_shotAt) { Shot(g_shot); g_shotAt = 0; }
    if (!g_shot2.empty() && g_shot2At > 0 && t >= g_shot2At) { Shot(g_shot2); g_shot2At = 0; }
    for (ShotAt& sa : g_shots) if (!sa.file.empty() && t >= sa.at) { Shot(sa.file); sa.file.clear(); }
    for (CamTest& c : g_camTests)
        if (!c.done && t >= c.at)
        {
            c.done = true;
            g_camOn = true; g_yaw = c.yaw; g_pitch = c.pitch;
            if (c.pivot > 0) g_pivot = c.pivot;
            g_pivotY = c.pivotY;
            if (c.fov > 0) g_fov = c.fov;
            if (c.rot != 0) g_rot = c.rot;
            SendCamera();
            Log("[emu3ds] free camera %.2f %.2f, the player %.0f ahead, %.2f on the screen\n", g_yaw, g_pitch, g_pivot, g_pivotY);
        }
        else if (c.done && !c.shot.empty() && t >= c.at + 1.0) { Shot(c.shot); c.shot.clear(); }
    if (g_camAt > 0 && t >= g_camAt) { g_camOn = true; g_yaw = g_camYaw; g_pitch = g_camPitch; SendCamera(); g_camAt = 0; Log("[emu3ds] free camera turned %.2f, tilted %.2f\n", g_yaw, g_pitch); }
    if (g_quitAt > 0 && t >= g_quitAt) g_quit = true;
    SDL_GL_SwapWindow(g_win);
}

// ---- audio: queued, a little ahead; dropped while fast forwarding or muted
static size_t RETRO_CALLCONV AudioBatch(const int16_t* data, size_t frames)
{
    if (!g_audio || g_mute || g_fast || Fd::M().open || Fd::S().volume <= 0) return frames;
    if (SDL_GetQueuedAudioSize(g_audio) >= (Uint32)(g_rate * 4 / 5)) return frames;
    if (Fd::S().volume >= 100) { SDL_QueueAudio(g_audio, data, (Uint32)(frames * 4)); return frames; }
    // (VOLUME, FullDex's)
    static std::vector<int16_t> buf;
    buf.assign(data, data + frames * 2);
    for (int16_t& v : buf) v = (int16_t)(v * Fd::S().volume / 100);
    SDL_QueueAudio(g_audio, buf.data(), (Uint32)(frames * 4));
    return frames;
}
static void RETRO_CALLCONV AudioSample(int16_t, int16_t) {}

// ---- input
static const Uint8* g_keys = nullptr;
static bool Pad(SDL_GameControllerButton b) { return g_pad && SDL_GameControllerGetButton(g_pad, b); }
static int Axis(SDL_GameControllerAxis a) { return g_pad ? SDL_GameControllerGetAxis(g_pad, a) : 0; }
static bool Key(SDL_Scancode s) { return g_keys && g_keys[s]; }

static int16_t Joypad(unsigned id)
{
    for (const Press& p : g_presses) if (p.id == id && g_now >= p.at && g_now < p.at + p.len) return 1;
    if (Fd::M().open) return 0; // (the menu has the buttons)
    // (the buttons by their names: a Nintendo controller's A is A, an Xbox one's A is A too. + and - open
    // FullDex's menu; Start and Select are Enter and right Shift on the keyboard.)
    switch (id)
    {
    case RETRO_DEVICE_ID_JOYPAD_A: return Pad(SDL_CONTROLLER_BUTTON_A) || Key(SDL_SCANCODE_X);
    case RETRO_DEVICE_ID_JOYPAD_B: return Pad(SDL_CONTROLLER_BUTTON_B) || Key(SDL_SCANCODE_Z);
    case RETRO_DEVICE_ID_JOYPAD_X: return Pad(SDL_CONTROLLER_BUTTON_X) || Key(SDL_SCANCODE_S);
    case RETRO_DEVICE_ID_JOYPAD_Y: return Pad(SDL_CONTROLLER_BUTTON_Y) || Key(SDL_SCANCODE_A);
    case RETRO_DEVICE_ID_JOYPAD_UP: return Pad(SDL_CONTROLLER_BUTTON_DPAD_UP) || Key(SDL_SCANCODE_UP);
    case RETRO_DEVICE_ID_JOYPAD_DOWN: return Pad(SDL_CONTROLLER_BUTTON_DPAD_DOWN) || Key(SDL_SCANCODE_DOWN);
    case RETRO_DEVICE_ID_JOYPAD_LEFT: return Pad(SDL_CONTROLLER_BUTTON_DPAD_LEFT) || Key(SDL_SCANCODE_LEFT);
    case RETRO_DEVICE_ID_JOYPAD_RIGHT: return Pad(SDL_CONTROLLER_BUTTON_DPAD_RIGHT) || Key(SDL_SCANCODE_RIGHT);
    case RETRO_DEVICE_ID_JOYPAD_L: return Pad(SDL_CONTROLLER_BUTTON_LEFTSHOULDER) || Key(SDL_SCANCODE_Q);
    case RETRO_DEVICE_ID_JOYPAD_R: return Pad(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER) || Key(SDL_SCANCODE_W);
    case RETRO_DEVICE_ID_JOYPAD_L2: return !Fd::T().cursor && (Axis(SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 16000 || Key(SDL_SCANCODE_1)); // (ZL touches while the cursor is up)
    case RETRO_DEVICE_ID_JOYPAD_R2: return 0; // (ZR held: fast forward, as in FullDex's DS games)
    case RETRO_DEVICE_ID_JOYPAD_START: return Key(SDL_SCANCODE_RETURN);
    case RETRO_DEVICE_ID_JOYPAD_SELECT: return Key(SDL_SCANCODE_RSHIFT);
    default: return 0; // (L3 and R3 are FullDex's: the touch cursor and the free camera)
    }
}

static int16_t RETRO_CALLCONV InputState(unsigned port, unsigned device, unsigned index, unsigned id)
{
    if (port != 0) return 0;
    switch (device)
    {
    case RETRO_DEVICE_JOYPAD:
    {
        // (with the X menu's column up, the game's D-pad is the presses a move along the column sends: xmenu3ds.h)
        auto pad = [](unsigned i) -> int16_t
        {
            if (i == RETRO_DEVICE_ID_JOYPAD_L3 || i == RETRO_DEVICE_ID_JOYPAD_R3) return 0;
            if ((g_navTake >> i) & 1) return 0;
            if (g_xmPad && !Fd::M().open && (i == RETRO_DEVICE_ID_JOYPAD_UP || i == RETRO_DEVICE_ID_JOYPAD_DOWN || i == RETRO_DEVICE_ID_JOYPAD_LEFT || i == RETRO_DEVICE_ID_JOYPAD_RIGHT))
                return (i == RETRO_DEVICE_ID_JOYPAD_UP && g_xmKey == XMenu3ds::K_UP) || (i == RETRO_DEVICE_ID_JOYPAD_DOWN && g_xmKey == XMenu3ds::K_DOWN) ||
                       (i == RETRO_DEVICE_ID_JOYPAD_LEFT && g_xmKey == XMenu3ds::K_LEFT) || (i == RETRO_DEVICE_ID_JOYPAD_RIGHT && g_xmKey == XMenu3ds::K_RIGHT);
            return Joypad(i);
        };
        if (id == RETRO_DEVICE_ID_JOYPAD_MASK)
        {
            int16_t m = 0;
            for (unsigned i = 0; i < 16; i++) if (pad(i)) m |= (int16_t)(1 << i);
            return m;
        }
        return pad(id);
    }
    case RETRO_DEVICE_ANALOG:
        if (Fd::M().open) return 0;
        if (index == RETRO_DEVICE_INDEX_ANALOG_LEFT)
        {
            int v = Axis(id == RETRO_DEVICE_ID_ANALOG_X ? SDL_CONTROLLER_AXIS_LEFTX : SDL_CONTROLLER_AXIS_LEFTY);
            // (tests: the circle pad pushed by --press PADUP and the like)
            for (const Press& p : g_presses)
                if (p.id >= 100 && p.id <= 103 && g_now >= p.at && g_now < p.at + p.len)
                {
                    if (id == RETRO_DEVICE_ID_ANALOG_X && (p.id == 102 || p.id == 103)) v = p.id == 102 ? -32767 : 32767;
                    if (id == RETRO_DEVICE_ID_ANALOG_Y && (p.id == 100 || p.id == 101)) v = p.id == 100 ? -32767 : 32767;
                }
            if (!v)
            {
                // (no pad: I J K L for the circle pad)
                if (id == RETRO_DEVICE_ID_ANALOG_X) v = (Key(SDL_SCANCODE_L) - Key(SDL_SCANCODE_J)) * 32767;
                else v = (Key(SDL_SCANCODE_K) - Key(SDL_SCANCODE_I)) * 32767;
            }
            return (int16_t)std::max(-32767, std::min(32767, v));
        }
        // (the C-stick, when neither the free camera nor the touch cursor has the right stick)
        if (index == RETRO_DEVICE_INDEX_ANALOG_RIGHT && !Fd::T().cursor && !Menus3ds::N().up && !(Fd::S().freeCam && Fd::M().hasFreeCam))
            return (int16_t)std::max(-32767, Axis(id == RETRO_DEVICE_ID_ANALOG_X ? SDL_CONTROLLER_AXIS_RIGHTX : SDL_CONTROLLER_AXIS_RIGHTY));
        return 0;
    case RETRO_DEVICE_POINTER:
    case RETRO_DEVICE_MOUSE:
    {
        // (the touch screen as the core has it: its place in the frame of both screens, 400 x 480, -0x7fff to 0x7fff)
        const Fd::Touch& t = Fd::T();
        if (id == RETRO_DEVICE_ID_POINTER_PRESSED) return t.down && !Fd::M().open ? 1 : 0;
        if (id == RETRO_DEVICE_ID_POINTER_X) return (int16_t)std::clamp((int)((40 + t.u * 320) / 400.0f * 0xfffe) - 0x7fff, -0x7fff, 0x7fff);
        if (id == RETRO_DEVICE_ID_POINTER_Y) return (int16_t)std::clamp((int)((240 + t.v * 240) / 480.0f * 0xfffe) - 0x7fff, -0x7fff, 0x7fff);
        return 0;
    }
    default:
        return 0;
    }
}
static void RETRO_CALLCONV InputPoll() {}

// ---- the free camera: the matrix in clip space is P * C^-1 * P^-1 (Azahar's azahar_freecam.py),
// C an orbit about a point ahead of the game's camera (where the player is, low behind them)
typedef float M4[16]; // (row-major here, sent column-major)
static void Mul(const M4 a, const M4 b, M4 o)
{
    M4 t;
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 4; c++)
        {
            float s = 0;
            for (int k = 0; k < 4; k++) s += a[r * 4 + k] * b[k * 4 + c];
            t[r * 4 + c] = s;
        }
    memcpy(o, t, sizeof t);
}
static void Ident(M4 m) { memset(m, 0, sizeof(M4)); m[0] = m[5] = m[10] = m[15] = 1; }
static void Trans(M4 m, float x, float y, float z) { Ident(m); m[3] = x; m[7] = y; m[11] = z; }
static void RotX(M4 m, float a) { Ident(m); m[5] = cosf(a); m[6] = -sinf(a); m[9] = sinf(a); m[10] = cosf(a); }
static void RotY(M4 m, float a) { Ident(m); m[0] = cosf(a); m[2] = sinf(a); m[8] = -sinf(a); m[10] = cosf(a); }
static void Proj(M4 p, M4 inv, float fovDeg, float n, float f)
{
    // (the game's projection as guessed: right-handed, the top screen's 5:3, depth 0 to 1 once Azahar
    // has turned the 3DS's z round (gl_Position's -z))
    const float t = 1.0f / tanf(fovDeg * 3.14159265f / 360.0f), asp = 400.0f / 240.0f;
    const float a = f / (n - f), b = n * f / (n - f);
    memset(p, 0, sizeof(M4));
    p[0] = t / asp; p[5] = t; p[10] = a; p[11] = b; p[14] = -1;
    memset(inv, 0, sizeof(M4));
    inv[0] = asp / t; inv[5] = 1 / t; inv[11] = -1; inv[14] = 1 / b; inv[15] = a / b;
}
static void SendCamera()
{
    if (!core.fulldex_freecam) return;
    M4 out;
    if (!g_camOn || (g_yaw == 0 && g_pitch == 0 && g_dist == 0)) Ident(out);
    else
    {
        M4 p, pi, t1, ry, rx, t2, c;
        Proj(p, pi, g_fov, g_near, g_far);
        // (view space: the player g_pivot units ahead, g_pivotY down the screen; turn about them, tilt, step back by g_dist)
        const float py = g_pivotY * g_pivot * tanf(g_fov * 3.14159265f / 360.0f);
        Trans(t1, 0, py, -g_pivot);
        RotY(ry, g_yaw);
        RotX(rx, g_pitch);
        Trans(t2, 0, -py, g_pivot - g_dist);
        Mul(t1, ry, c); Mul(c, rx, c); Mul(c, t2, c);
        // (c moves the scene, the inverse of moving the camera: as turning the camera right turns the scene left)
        Mul(p, c, out); Mul(out, pi, out);
        // (the 3DS's screens are drawn turned a quarter, so its clip space has x and y swapped: turned to the
        // screen's way round first, then back)
        M4 q, qi;
        Ident(q); q[0] = 0; q[1] = g_rot; q[4] = -g_rot; q[5] = 0;
        Ident(qi); qi[0] = 0; qi[1] = -g_rot; qi[4] = g_rot; qi[5] = 0;
        Mul(qi, out, out); Mul(out, q, out);
    }
    float col[16];
    for (int r = 0; r < 4; r++) for (int k = 0; k < 4; k++) col[k * 4 + r] = out[r * 4 + k];
    core.fulldex_freecam(col, 1);
}

// ---- per-game: the free camera's guesses and the core's choices
static void GameSettings(const std::string& id)
{
    // (the game's camera as guessed for the free camera: its field of view and how far ahead the player stands.
    // Checked on Sun (the Pokemon League gate): the player stays where they are as the camera turns. X, Y, Omega
    // Ruby and Alpha Sapphire take the same until checked on their own.)
    g_fov = 45.0f; g_near = 10.0f; g_far = 5000.0f; g_pivot = 250.0f; g_pivotY = -0.3f;
    (void)id;
}

// ---- the player's save: FullDex's copy and the one the emulator keeps (Azahar's SD card), the newer one wins
static std::string TitleId(const std::string& rom)
{
    // (an NCSD (.3ds/.cci): the program id at 0x108; an NCCH (.cxi): at 0x118. As 16 hex digits.)
    std::ifstream f(fs::u8path(rom), std::ios::binary);
    unsigned char h[0x200] {};
    if (!f.read((char*)h, sizeof h)) return "";
    unsigned long long id = 0;
    if (!memcmp(h + 0x100, "NCSD", 4)) memcpy(&id, h + 0x108, 8);
    else if (!memcmp(h + 0x100, "NCCH", 4)) memcpy(&id, h + 0x118, 8);
    if (!id) return "";
    char s[17];
    snprintf(s, sizeof s, "%016llX", id);
    return s;
}
static std::string EmuSaveDir(const std::string& id)
{
    std::string low = id.substr(8);
    for (char& c : low) c = (char)tolower((unsigned char)c);
    std::string high = id.substr(0, 8);
    for (char& c : high) c = (char)tolower((unsigned char)c);
    return g_data + "/Azahar/sdmc/Nintendo 3DS/00000000000000000000000000000000/00000000000000000000000000000000/title/" +
           high + "/" + low + "/data/";
}
static bool ReadAll(const std::string& p, std::vector<char>& d)
{
    std::ifstream f(fs::u8path(p), std::ios::binary);
    if (!f) return false;
    d.assign(std::istreambuf_iterator<char>(f), {});
    return !d.empty();
}
static bool WriteAll(const std::string& p, const std::vector<char>& d)
{
    std::error_code ec;
    fs::create_directories(fs::u8path(p).parent_path(), ec);
    const std::string tmp = p + ".tmp";
    {
        std::ofstream f(fs::u8path(tmp), std::ios::binary | std::ios::trunc);
        if (!f.write(d.data(), (std::streamsize)d.size())) return false;
    }
    fs::rename(fs::u8path(tmp), fs::u8path(p), ec);
    return !ec;
}
static void SyncSave(const std::string& id, bool before)
{
    if (g_save.empty() || id.empty()) return;
    const std::string dir = EmuSaveDir(id), main = dir + "00000001/main", meta = dir + "00000001.metadata";
    std::vector<char> a, b;
    const bool hasEmu = ReadAll(main, a), hasCopy = ReadAll(g_save, b);
    if ((!hasEmu && !hasCopy) || (hasEmu && hasCopy && a == b)) return;
    std::error_code ec;
    const auto te = hasEmu ? fs::last_write_time(fs::u8path(main), ec) : fs::file_time_type::min();
    const auto tc = hasCopy ? fs::last_write_time(fs::u8path(g_save), ec) : fs::file_time_type::min();
    if (hasCopy && (!hasEmu || (before && tc > te)))
    {
        // (into the emulator: its save archive made as the game's would be, the first time)
        if (!fs::exists(fs::u8path(meta), ec))
        {
            static const char kFormat[16] = { 0, 0, 4, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0 };
            WriteAll(meta, std::vector<char>(kFormat, kFormat + 16));
        }
        const bool ok = WriteAll(main, b);
        Log("[emu3ds] save copied into the emulator%s\n", ok ? "" : " (FAILED)");
    }
    else if (hasEmu && (!hasCopy || te > tc))
    {
        if (hasCopy) WriteAll(g_save + ".before-emulator", b);
        const bool ok = WriteAll(g_save, a);
        Log("[emu3ds] save copied to %s%s\n", g_save.c_str(), ok ? "" : " (FAILED)");
    }
}

// ---- save states: FullDex's slots folder, one file per slot
static std::string g_id; // (the game's title id, read once)
// (slot 0: the auto save state, kept as the 3DS program keeps its own; -1: the game as it was before the
// last load, for UNDO LAST LOAD; -2: a slot as it was before the last save over it, for UNDO LAST SAVE)
static std::string StatePath(int slot)
{
    const std::string name = slot == -1 ? "undo-load" : slot == -2 ? "undo-save" : slot == -3 ? "battle-start" : slot == -4 ? "boss" : slot ? std::to_string(slot) : "auto";
    return g_states + "/" + g_id + "-emu-" + name + ".state";
}
// (the 3DS model the core plays this game as: a state made on the other can't be loaded)
static std::string StateMode() { auto it = g_force.find("citra_is_new_3ds"); return it == g_force.end() ? std::string() : it->second; }
static std::string GuardPath() { return g_states + "/" + g_id + "-emu-loading.txt"; }
static int g_guardFrames = 0;
// (UNDO LAST SAVE's note: which slot was saved over, "<slot> empty" when it had nothing)
static std::string UndoSaveMark() { return StatePath(-2) + ".slot"; }
// (a copy that keeps the file's time, so a slot put back shows when it was really saved)
static bool CopyKeepingTime(const std::string& from, const std::string& to)
{
    std::error_code ec;
    fs::copy_file(fs::u8path(from), fs::u8path(to + ".tmp"), fs::copy_options::overwrite_existing, ec);
    if (ec) return false;
    const auto t = fs::last_write_time(fs::u8path(from), ec);
    fs::rename(fs::u8path(to + ".tmp"), fs::u8path(to), ec);
    if (ec) return false;
    std::error_code ignore;
    fs::last_write_time(fs::u8path(to), t, ignore);
    return true;
}
// (before a slot is saved over: as it was, for UNDO LAST SAVE)
static bool KeepSlotForUndo(int slot)
{
    std::error_code ec;
    const std::string from = StatePath(slot), to = StatePath(-2);
    const bool had = fs::exists(fs::u8path(from), ec);
    if (had && !CopyKeepingTime(from, to)) return false;
    fs::remove(fs::u8path(to + ".bmp"), ec);
    if (had && fs::exists(fs::u8path(from + ".bmp"), ec)) CopyKeepingTime(from + ".bmp", to + ".bmp");
    fs::remove(fs::u8path(to + ".mode"), ec);
    if (had && fs::exists(fs::u8path(from + ".mode"), ec)) CopyKeepingTime(from + ".mode", to + ".mode");
    const std::string mark = std::to_string(slot) + (had ? "" : " empty");
    return WriteAll(UndoSaveMark(), std::vector<char>(mark.begin(), mark.end()));
}
static bool UndoSave()
{
    std::vector<char> mark;
    if (!ReadAll(UndoSaveMark(), mark)) return false;
    const std::string m(mark.begin(), mark.end());
    const int slot = atoi(m.c_str());
    if (slot < 1) return false;
    std::error_code ec;
    const std::string to = StatePath(slot), from = StatePath(-2);
    if (m.find("empty") != std::string::npos)
    {
        fs::remove(fs::u8path(to), ec);
        fs::remove(fs::u8path(to + ".bmp"), ec);
    }
    else
    {
        if (!CopyKeepingTime(from, to)) return false;
        fs::remove(fs::u8path(to + ".bmp"), ec);
        if (fs::exists(fs::u8path(from + ".bmp"), ec)) CopyKeepingTime(from + ".bmp", to + ".bmp");
        fs::remove(fs::u8path(to + ".mode"), ec);
        if (fs::exists(fs::u8path(from + ".mode"), ec)) CopyKeepingTime(from + ".mode", to + ".mode");
    }
    fs::remove(fs::u8path(from), ec);
    fs::remove(fs::u8path(from + ".bmp"), ec);
    fs::remove(fs::u8path(UndoSaveMark()), ec);
    Log("[emu3ds] slot %d put back as it was before the last save\n", slot);
    return true;
}
static bool SaveState(int slot)
{
    if (g_states.empty() || !core.serialize_size) return false;
    if (slot >= 1 && !KeepSlotForUndo(slot)) { Log("[emu3ds] state %d NOT SAVED (its old state could not be kept for UNDO LAST SAVE)\n", slot); return false; }
    std::vector<char> d(core.serialize_size());
    const bool ok = !d.empty() && core.serialize(d.data(), d.size()) && WriteAll(StatePath(slot), d);
    if (ok) { const std::string m = StateMode(); WriteAll(StatePath(slot) + ".mode", std::vector<char>(m.begin(), m.end())); }
    Log("[emu3ds] state %d %s\n", slot, ok ? "saved" : "NOT SAVED");
    // (its picture beside it, as the DS games' slots: the game as it was when the menu opened)
    const Fd::MenuState& m = Fd::M();
    if (ok && !m.shot.empty()) GbaGlass::SaveSlotPicture(StatePath(slot), m.shot.data(), m.shotW, m.shotH);
    return ok;
}
// (before a load: the game as it is, for UNDO LAST LOAD)
static bool KeepBeforeLoad()
{
    if (g_states.empty() || !core.serialize_size) return false;
    std::vector<char> d(core.serialize_size());
    const bool ok = !d.empty() && core.serialize(d.data(), d.size()) && WriteAll(StatePath(-1), d);
    if (ok) { const std::string md = StateMode(); WriteAll(StatePath(-1) + ".mode", std::vector<char>(md.begin(), md.end())); }
    const Fd::MenuState& m = Fd::M();
    if (ok && !m.shot.empty()) GbaGlass::SaveSlotPicture(StatePath(-1), m.shot.data(), m.shotW, m.shotH);
    Log("[emu3ds] the game as it was kept for UNDO LAST LOAD%s\n", ok ? "" : " (FAILED)");
    return ok;
}
// ---- save copies: the last few saves that differ, in a backups folder beside the save
// (backups/<save>-YYYYMMDD-HHMMSS.sav, as the DS games' are, so RESTORE BACKUP lists them)
static void BackupSave(const std::string& path)
{
    std::vector<char> data;
    if (path.empty() || !ReadAll(path, data) || data.empty()) return;
    const fs::path p = fs::u8path(path);
    const fs::path dir = (p.has_parent_path() ? p.parent_path() : fs::path(".")) / "backups";
    const std::string stem = p.stem().u8string();
    std::error_code ec;
    fs::create_directories(dir, ec);
    if (ec) { Log("[emu3ds] cannot make the save backups folder\n"); return; }
    std::vector<fs::path> kept;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
    {
        const std::string n = it->path().filename().u8string();
        if (n.size() == stem.size() + 20 && n.compare(0, stem.size() + 1, stem + "-") == 0 && it->path().extension() == ".sav")
            kept.push_back(it->path());
    }
    std::sort(kept.begin(), kept.end());
    std::vector<char> last;
    if (!kept.empty() && ReadAll(kept.back().u8string(), last) && last == data) return;
    char when[32];
    const time_t now = time(nullptr);
    strftime(when, sizeof when, "%Y%m%d-%H%M%S", localtime(&now));
    const fs::path out = dir / fs::u8path(stem + "-" + when + ".sav");
    if (!WriteAll(out.u8string(), data)) { Log("[emu3ds] cannot write the save backup\n"); return; }
    Log("[emu3ds] save backup %s\n", out.filename().u8string().c_str());
    kept.push_back(out);
    const size_t keep = 8;
    for (size_t i = 0; i + keep < kept.size(); i++) fs::remove(kept[i], ec);
}
static bool LoadState(int slot);
// ---- the challenges (challenge3ds.h): a battle as it starts (its start kept; the foe read once it's there: a wild one
// counted for SHINY HUNT and NUZLOCKE's area, a trainer's start kept for BOSS RETRY) and as it ends (who fainted)
static int g_foeWait = -1, g_lastZone = -1;
// (a save state just loaded: a battle it was already in is not a new one, nor its end the end of one played)
static int g_justLoaded = 0; // (scene checks left, about 0.5 s)
// (the zone the player is in, kept while on the field)
static void WatchZone()
{
    Fd::MenuState& m = Fd::M();
    uint16_t z = 0;
    if (m.fieldCfg && m.fieldCfg->zone && !m.inBattle && m.fieldRead(m.fieldCfg->zone, &z, 2) && z < 2000 && z != g_lastZone) { g_lastZone = z; Log("[emu3ds] zone %d\n", z); }
}
static std::string ChallengePath() { return g_states + "/" + g_id + "-emu-challenges.txt"; }
static void OnBattle(bool battle)
{
    Fd::MenuState& m = Fd::M();
    if (!m.fieldCfg) return;
    if (Challenge3ds::N().path.empty()) Challenge3ds::N().Load(ChallengePath());
    // (loaded into, or out of, a battle: not counted again for SHINY HUNT or NUZLOCKE, nor kept over BOSS RETRY's start)
    if (g_justLoaded > 0) { g_foeWait = -1; Log("[emu3ds] %s a save state: not counted\n", battle ? "a battle from" : "the field from"); return; }
    if (battle) { g_foeWait = 0; return; }
    g_foeWait = -1;
    // (who fainted in it: NUZLOCKE counts them as gone)
    Field3ds::State st;
    if (!Field3ds::Read(m.fieldCfg, m.fieldRead, st)) return;
    bool changed = false;
    for (int i = 0; i < (int)st.order.size(); i++)
    {
        Field3ds::Raw p;
        if (!st.mon(i, p) || Field3ds::IsEgg(p) || Field3ds::U16(p.data(), Field3ds::O_HP) != 0) continue;
        const uint32_t pid = Field3ds::U32(p.data(), 0x18);
        if (Challenge3ds::N().IsGone(pid)) continue;
        const std::string name = Field3ds::Nickname(p).empty() ? Field3ds::Species(Field3ds::U16(p.data(), Field3ds::O_SPECIES)) : Field3ds::Nickname(p);
        Challenge3ds::N().gone.push_back({ pid, name });
        Challenge3ds::N().goneSpecies[pid] = Field3ds::U16(p.data(), Field3ds::O_SPECIES);
        changed = true;
    }
    if (changed) Challenge3ds::N().Save();
}
// (every tenth frame in a battle until its foe reads: up to about forty seconds, as a trainer's foe comes out only after the trainer's own lines)
static void WatchFoe()
{
    Fd::MenuState& m = Fd::M();
    if (g_foeWait < 0 || !m.fieldCfg) return;
    if (++g_foeWait > 240) { g_foeWait = -1; return; }
    Challenge3ds::Foe f;
    if (!Challenge3ds::ReadFoe(m.fieldCfg, m.fieldRead, f, g_testShiny ? core.fulldex_write : nullptr)) return;
    g_foeWait = -1;
    Challenge3ds::Notes& n = Challenge3ds::N();
    Log("[emu3ds] foe: species %d, %s%s\n", f.species, f.wild ? "wild" : "a trainer's", f.shiny ? ", shiny" : "");
    if (!f.wild)
    {
        // (BOSS RETRY: from the battle's first frames read, as the battle started)
        m.bossReady = SaveState(-4) || m.bossReady;
        return;
    }
    n.encounters++;
    if (f.shiny) { n.shinies++; n.lastShiny = f.species; Fd::Note("SHINY HUNT: " + Field3ds::Species(f.species)); }
    // (the place: the zone the field had last, read before the battle)
    if (g_lastZone >= 0 && !n.HasArea(g_lastZone)) n.areas.push_back({ g_lastZone, f.species });
    n.Save();
}
static bool LoadState(int slot)
{
    std::vector<char> d, mode;
    const std::string path = StatePath(slot);
    if (g_states.empty() || !ReadAll(path, d)) return false;
    if (ReadAll(path + ".mode", mode) && std::string(mode.begin(), mode.end()) != StateMode())
    {
        Log("[emu3ds] state %d NOT LOADED: made as %s, the game plays as %s\n", slot, std::string(mode.begin(), mode.end()).c_str(), StateMode().c_str());
        return false;
    }
    // (a note while it loads: if the core closes on it, the next start sets this state aside)
    WriteAll(GuardPath(), std::vector<char>(path.begin(), path.end()));
    const bool ok = core.unserialize(d.data(), d.size());
    g_guardFrames = 120;
    if (ok) { g_justLoaded = 3; g_foeWait = -1; }
    Log("[emu3ds] state %d %s\n", slot, ok ? "loaded" : "NOT LOADED");
    return ok;
}
// (at the start: a state the last run closed on, set aside)
static void SetAsideBrokenState()
{
    std::vector<char> was;
    if (g_states.empty() || !ReadAll(GuardPath(), was)) return;
    const std::string path(was.begin(), was.end());
    std::error_code ec;
    fs::rename(fs::u8path(path), fs::u8path(path + ".broken"), ec);
    fs::remove(fs::u8path(path + ".bmp"), ec);
    fs::remove(fs::u8path(GuardPath()), ec);
    Log("[emu3ds] %s closed the emulator last time: set aside as .broken%s\n", path.c_str(), ec ? " (FAILED)" : "");
}

// ---- tests: the window as a .bmp (what the player sees)
static void Shot(const std::string& path)
{
    int w = 0, h = 0;
    SDL_GL_GetDrawableSize(g_win, &w, &h);
    std::vector<unsigned char> px((size_t)w * h * 4), flip((size_t)w * h * 4);
    pBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    glReadBuffer(GL_BACK);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    for (int y = 0; y < h; y++) memcpy(&flip[(size_t)y * w * 4], &px[(size_t)(h - 1 - y) * w * 4], (size_t)w * 4);
    SDL_Surface* s = SDL_CreateRGBSurfaceWithFormatFrom(flip.data(), w, h, 32, w * 4, SDL_PIXELFORMAT_ABGR8888);
    if (s) { SDL_SaveBMP(s, path.c_str()); SDL_FreeSurface(s); Log("[emu3ds] picture %s\n", path.c_str()); }
}

static bool Load(void*& lib, const char* path)
{
    lib = DLOPEN(path);
    if (!lib) return false;
#define SYM(f, n) *(void**)&core.f = DLSYM(lib, n)
    SYM(init, "retro_init"); SYM(deinit, "retro_deinit"); SYM(set_environment, "retro_set_environment");
    SYM(set_video_refresh, "retro_set_video_refresh"); SYM(set_audio_sample, "retro_set_audio_sample");
    SYM(set_audio_sample_batch, "retro_set_audio_sample_batch"); SYM(set_input_poll, "retro_set_input_poll");
    SYM(set_input_state, "retro_set_input_state"); SYM(get_system_av_info, "retro_get_system_av_info");
    SYM(load_game, "retro_load_game"); SYM(unload_game, "retro_unload_game"); SYM(run, "retro_run");
    SYM(serialize_size, "retro_serialize_size"); SYM(serialize, "retro_serialize"); SYM(unserialize, "retro_unserialize");
    SYM(cheat_set, "retro_cheat_set"); SYM(cheat_reset, "retro_cheat_reset"); SYM(reset, "retro_reset"); SYM(fulldex_freecam, "fulldex_set_freecam");
    SYM(fulldex_watch, "fulldex_watch"); SYM(fulldex_seen, "fulldex_seen"); SYM(fulldex_tick, "fulldex_tick"); SYM(fulldex_bottom_count, "fulldex_bottom_count"); SYM(fulldex_draw_count, "fulldex_draw_count"); SYM(fulldex_set_wide, "fulldex_set_wide"); SYM(fulldex_read, "fulldex_read"); SYM(fulldex_write, "fulldex_write"); SYM(fulldex_set_battle, "fulldex_set_battle");
#undef SYM
    return core.init && core.run && core.load_game;
}

static void Usage()
{
    Log("FullDex 3DS Emulator\n"
        "  --rom <file>      the game (.3ds, .cci, .cxi, decrypted)\n"
        "  --core <file>     azahar_libretro (default: beside this program)\n"
        "  --data <folder>   where the emulator keeps its files (default: emu3ds beside this program)\n"
        "  --save <file>     FullDex's copy of the player's save, kept the same\n"
        "  --states <folder> --cheats <file> --cheat-list <file> --title <name> --scale <1-6>\n"
        "  --settings <FullDex's settings.cfg> --lang <code> --textures <the game's HD texture pack>\n"
        "  --option key=value  --fullscreen  --mute  --window <w>x<h>\n");
}

int main(int argc, char** argv)
{
    std::string corePath;
    // (the command line, then FULLDEX_EMU3DS_TEST's words: tests through FullDex add theirs there)
    std::vector<std::string> words(argv + 1, argv + argc);
    if (const char* t = getenv("FULLDEX_EMU3DS_TEST"))
    {
        std::string w;
        for (const char* q = t;; q++)
        {
            if (*q == ' ' || !*q) { if (!w.empty()) words.push_back(w); w.clear(); if (!*q) break; }
            else w += *q;
        }
    }
    const int n = (int)words.size();
    for (int i = 0; i < n; i++)
    {
        const std::string a = words[i];
        auto next = [&]() { return i + 1 < n ? words[++i] : std::string(); };
        if (a == "--rom") g_rom = next();
        else if (a == "--core") corePath = next();
        else if (a == "--data") g_data = next();
        else if (a == "--save") g_save = next();
        else if (a == "--states") g_states = next();
        else if (a == "--cheats") g_cheats = next();
        else if (a == "--cheat-list") g_cheatLists.push_back(next());
        else if (a == "--settings") g_fullDexCfg = next();
        else if (a == "--lang") g_lang = next();
        else if (a == "--textures") g_textures = next();
        else if (a == "--load-state") g_testLoad = atoi(next().c_str());
        else if (a == "--save-state-at") { const std::string v = next(); sscanf(v.c_str(), "%lf:%d", &g_testSaveAt, &g_testSaveSlot); }
        else if (a == "--menu-keys") g_menuKeys = next();
        else if (a == "--title") g_title = next();
        else if (a == "--scale") { g_scale = std::max(1, std::min(6, atoi(next().c_str()))); g_scaleGiven = true; }
        else if (a == "--fullscreen") g_fullscreen = true;
        else if (a == "--vulkan") g_vulkan = true;
        else if (a == "--opengl") g_vulkan = false;
        else if (a == "--shot") g_shot = next();
        else if (a == "--log")
        {
            const std::string p = next();
#ifdef _WIN32
            g_log = _wfopen(fs::u8path(p).wstring().c_str(), L"w"); // (a folder with letters outside ASCII too)
#else
            g_log = fopen(p.c_str(), "w");
#endif
        }
        else if (a == "--shot-at") g_shotAt = atof(next().c_str());
        else if (a == "--quit-at") g_quitAt = atof(next().c_str());
        else if (a == "--shot2") g_shot2 = next();
        else if (a == "--shots")
        {
            std::string v = next() + ",";
            for (size_t p = 0, c; (c = v.find(',', p)) != std::string::npos; p = c + 1)
            {
                const std::string one = v.substr(p, c - p);
                const size_t colon = one.find(':');
                if (colon != std::string::npos) g_shots.push_back({ atof(one.c_str()), one.substr(colon + 1) });
            }
        }
        else if (a == "--shot2-at") g_shot2At = atof(next().c_str());
        else if (a == "--cams")
        {
            std::string v = next() + ";";
            for (size_t p = 0, c; (c = v.find(';', p)) != std::string::npos; p = c + 1)
            {
                CamTest t {};
                char shot[1024] = "";
                if (sscanf(v.substr(p, c - p).c_str(), "%lf:%f:%f:%f:%f:%f:%f:%1023[^;]", &t.at, &t.yaw, &t.pitch, &t.pivot, &t.pivotY, &t.fov, &t.rot, shot) >= 7)
                {
                    t.shot = shot;
                    g_camTests.push_back(t);
                }
            }
        }
        else if (a == "--tap-button")
        {
            std::string v = next() + ",";
            for (size_t p = 0, c; (c = v.find(',', p)) != std::string::npos; p = c + 1)
            {
                const std::string one = v.substr(p, c - p);
                const size_t colon = one.find(':');
                if (colon != std::string::npos) g_buttonTaps.push_back({ atof(one.c_str()), atoi(one.c_str() + colon + 1), false });
            }
        }
        else if (a == "--touch")
        {
            // ("t:x:y,...": the bottom screen touched at (x, y) of its 320 x 240 at time t, for a quarter of a second)
            std::string v = next() + ",";
            for (size_t p = 0, c; (c = v.find(',', p)) != std::string::npos; p = c + 1)
            {
                double at = 0; float x = 0, y = 0;
                if (sscanf(v.substr(p, c - p).c_str(), "%lf:%f:%f", &at, &x, &y) == 3) g_touches.push_back({ at, x, y, false });
            }
        }
        else if (a == "--test-shiny-foe") g_testShiny = true;
        else if (a == "--test-menu") g_testMenu = atoi(next().c_str());
        else if (a == "--test-hp")
        {
            // ("t:slot:hp,...": tests only)
            std::string v = next() + ",";
            for (size_t p = 0, c; (c = v.find(',', p)) != std::string::npos; p = c + 1)
            {
                double at = 0; int slot = 0, hp = 0;
                if (sscanf(v.substr(p, c - p).c_str(), "%lf:%d:%d", &at, &slot, &hp) == 3) g_testHp.push_back({ at, slot, hp, false });
            }
        }
        else if (a == "--cam-dist") g_dist = (float)atof(next().c_str());
        else if (a == "--cam") { const std::string v = next(); sscanf(v.c_str(), "%f,%f,%lf", &g_camYaw, &g_camPitch, &g_camAt); }
        else if (a == "--press")
        {
            // ("12:A,13:A,20:START": a button at each time)
            std::string v = next() + ",";
            static const std::map<std::string, unsigned> ids = { {"A", RETRO_DEVICE_ID_JOYPAD_A}, {"B", RETRO_DEVICE_ID_JOYPAD_B},
                {"X", RETRO_DEVICE_ID_JOYPAD_X}, {"Y", RETRO_DEVICE_ID_JOYPAD_Y}, {"START", RETRO_DEVICE_ID_JOYPAD_START},
                {"SELECT", RETRO_DEVICE_ID_JOYPAD_SELECT}, {"UP", RETRO_DEVICE_ID_JOYPAD_UP}, {"DOWN", RETRO_DEVICE_ID_JOYPAD_DOWN},
                {"LEFT", RETRO_DEVICE_ID_JOYPAD_LEFT}, {"RIGHT", RETRO_DEVICE_ID_JOYPAD_RIGHT}, {"L", RETRO_DEVICE_ID_JOYPAD_L}, {"R", RETRO_DEVICE_ID_JOYPAD_R},
                {"L3", RETRO_DEVICE_ID_JOYPAD_L3}, {"PADUP", 100}, {"PADDOWN", 101}, {"PADLEFT", 102}, {"PADRIGHT", 103} }; // (the circle pad: Sun and Moon walk only with it)
            for (size_t p = 0, c; (c = v.find(',', p)) != std::string::npos; p = c + 1)
            {
                const std::string one = v.substr(p, c - p);
                const size_t colon = one.find(':');
                if (colon == std::string::npos) continue;
                // ("12:DOWN/1.5": held 1.5 s)
                std::string name = one.substr(colon + 1);
                double len = 0.2;
                const size_t slash = name.find('/');
                if (slash != std::string::npos) { len = atof(name.c_str() + slash + 1); name = name.substr(0, slash); }
                const auto it = ids.find(name);
                if (it != ids.end()) g_presses.push_back({ atof(one.c_str()), it->second, len });
            }
        }
        else if (a == "--mute") g_mute = true;
        else if (a == "--window") sscanf(next().c_str(), "%dx%d", &g_winW0, &g_winH0); // (tests: the window's size)
        else if (a == "--option-sp") { std::string kv = next(); for (char& c : kv) if (c == '_' && kv.find('=') < (size_t)(&c - &kv[0])) c = ' '; const size_t eq = kv.find('='); if (eq != std::string::npos) g_force[kv.substr(0, eq)] = kv.substr(eq + 1); } // (tests: underscores in the value are spaces)
        else if (a == "--option") { const std::string kv = next(); const size_t eq = kv.find('='); if (eq != std::string::npos) g_force[kv.substr(0, eq)] = kv.substr(eq + 1); }
        else if (a == "--help" || a == "-h") { Usage(); return 0; }
        else if (g_rom.empty()) g_rom = a;
    }
    if (g_rom.empty()) { Usage(); return 2; }
    char* base = SDL_GetBasePath();
    const std::string here = base ? base : "./";
    g_here = here;
    SDL_free(base);
#ifdef _WIN32
    if (corePath.empty()) corePath = here + "azahar_libretro.dll";
#elif defined(__APPLE__)
    if (corePath.empty()) corePath = here + "azahar_libretro.dylib";
#else
    if (corePath.empty()) corePath = here + "azahar_libretro.so";
#endif
    if (g_data.empty()) g_data = here + "emu3ds";
    std::error_code ec;
    fs::create_directories(fs::u8path(g_data), ec);

    if (g_states.empty()) g_states = g_data + "/states";
    fs::create_directories(fs::u8path(g_states), ec);
    Fd::OwnCfg() = g_data + "/emulator.cfg";
    Fd::Title() = g_title;
    Fd::FullDexCfg() = g_fullDexCfg;
    Fd::LoadSettings();
    if (g_lang.empty()) if (const char* l = getenv("FULLDEX_LANG")) g_lang = l; // (as FullDex tells the 3DS program)
    if (!g_lang.empty()) Emu3dsLang::Set(g_lang);

    // (FullDex's choices: OpenGL, the JIT, both screens one over the other (FullDex places them itself),
    // the 3D RESOLUTION, the shader cache, the New 3DS)
    if (const char* v = getenv("FULLDEX_EMU3DS_VULKAN")) g_vulkan = v[0] == '1';
    g_force["citra_graphics_api"] = g_vulkan ? "Vulkan" : "OpenGL";
    g_force["citra_use_cpu_jit"] = "enabled";
    g_force["citra_layout_option"] = "default";
    g_force["citra_swap_screen"] = "Top";
    if (g_scaleGiven) Fd::S().res = g_scale; // (--scale from a test wins)
    g_force["citra_resolution_factor"] = std::to_string(Fd::S().res);
    g_force["citra_use_disk_shader_cache"] = "enabled";
    g_force["citra_use_hw_shader"] = "enabled";
    g_force["citra_is_new_3ds"] = "New 3DS";
    g_force["citra_use_libretro_save_path"] = "LibRetro Default";
    g_force["citra_analog_function"] = "c_stick";
    g_force["citra_render_touchscreen"] = "disabled";
    // (the game's HD texture pack, where FullDex keeps it: FullDex's core reads FULLDEX_TEXTURES)
    if (!g_textures.empty() && fs::is_directory(fs::u8path(g_textures), ec))
    {
#ifdef _WIN32
        _putenv_s("FULLDEX_TEXTURES", g_textures.c_str());
#else
        setenv("FULLDEX_TEXTURES", g_textures.c_str(), 1);
#endif
        g_force["citra_custom_textures"] = "enabled";
        Log("[emu3ds] HD textures from %s\n", g_textures.c_str());
    }

    g_id = TitleId(g_rom);
    // (Sun, Moon, Ultra Sun and Ultra Moon as an old 3DS: as a New 3DS the screen went black and stayed so at
    // their cutscenes and map changes (Ultra Moon: Mom at home, flying to the Battle Tree), 17 Dec)
    {
        static const char* alola[] = { "0004000000164800", "0004000000175E00", "00040000001B5000", "00040000001B5100" };
        for (const char* a : alola) if (g_id == a) g_force["citra_is_new_3ds"] = "Old 3DS";
    }
    const std::string& id = g_id;
    GameSettings(id);
    Log("[emu3ds] %s (%s)\n", g_rom.c_str(), id.empty() ? "no title id" : id.c_str());

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER) != 0) { Log("[emu3ds] SDL: %s\n", SDL_GetError()); return 1; }
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    g_fullscreen = g_fullscreen || Fd::S().fullscreen;
    g_win = SDL_CreateWindow(g_title.c_str(), SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, g_winW0, g_winH0,
                             SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI | (g_fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0));
    if (!g_win) { Log("[emu3ds] window: %s\n", SDL_GetError()); return 1; }
    // (two contexts sharing their textures: the core's, whose state it keeps track of itself, and the
    // window's, which draws the screens and FullDex's menu from the core's picture)
    g_gl = SDL_GL_CreateContext(g_win);
    if (!g_gl) { Log("[emu3ds] OpenGL 4.3: %s\n", SDL_GetError()); return 1; }
    SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT, 1);
    g_present = SDL_GL_CreateContext(g_win);
    if (!g_present) { Log("[emu3ds] the window's context: %s\n", SDL_GetError()); return 1; }
    SDL_GL_SetSwapInterval(0); // (paced by the clock below, at 60, whatever the screen's rate)
    if (!Overlay::Init()) { Log("[emu3ds] the overlay's shaders didn't build\n"); return 1; }
    SDL_GL_MakeCurrent(g_win, g_gl);
#define GLP(v, n) v = (decltype(v))SDL_GL_GetProcAddress(n)
    GLP(pGenFramebuffers, "glGenFramebuffers"); GLP(pBindFramebuffer, "glBindFramebuffer");
    GLP(pFramebufferTexture2D, "glFramebufferTexture2D"); GLP(pGenRenderbuffers, "glGenRenderbuffers");
    GLP(pBindRenderbuffer, "glBindRenderbuffer"); GLP(pRenderbufferStorage, "glRenderbufferStorage");
    GLP(pFramebufferRenderbuffer, "glFramebufferRenderbuffer"); GLP(pBlitFramebuffer, "glBlitFramebuffer");
    GLP(pCheckFramebufferStatus, "glCheckFramebufferStatus");
    GLP(pFenceSync, "glFenceSync"); GLP(pWaitSync, "glWaitSync"); GLP(pDeleteSync, "glDeleteSync");
#undef GLP
    Log("[emu3ds] OpenGL %s on %s\n", (const char*)glGetString(GL_VERSION), (const char*)glGetString(GL_RENDERER));

    void* lib = nullptr;
    if (!Load(lib, corePath.c_str())) { Log("[emu3ds] couldn't load the core %s\n", corePath.c_str()); return 1; }
    Fd::M().hasFreeCam = core.fulldex_freecam != nullptr;
    // (POKEMON's field tools: the game's party and bag, where FullDex knows them and the core can change them)
    if (core.fulldex_read && core.fulldex_write) { Fd::M().fieldCfg = Field3ds::ConfigFor(strtoull(g_id.c_str(), nullptr, 16)); Fd::M().fieldRead = core.fulldex_read; }
    if (!g_lang.empty()) Field3ds::LangCode() = g_lang;
    Fd::M().fieldRom = g_rom; Fd::M().fieldTitle = strtoull(g_id.c_str(), nullptr, 16);
    if (!g_lang.empty()) Fd::M().lang = g_lang;
    { std::error_code ec; Fd::M().bossReady = !g_states.empty() && std::filesystem::exists(std::filesystem::u8path(StatePath(-4)), ec); }
    if (Fd::M().fieldCfg && !g_states.empty()) Challenge3ds::N().Load(ChallengePath());
    Log("[emu3ds] core %s%s\n", corePath.c_str(), core.fulldex_freecam ? " (free camera)" : "");

    SyncSave(id, true);
    BackupSave(g_save);
    // (the auto save state is played on from only when it is newer than the save: else the game was saved
    // since, in the emulator or in the game's own program)
    bool resume = false;
    if (Fd::S().autoState && !id.empty())
    {
        std::error_code e1, e2;
        const auto ta = fs::last_write_time(fs::u8path(StatePath(0)), e1);
        const auto ts = fs::last_write_time(fs::u8path(EmuSaveDir(id) + "00000001/main"), e2);
        resume = !e1 && (e2 || ta >= ts);
    }

    core.set_environment(Environment);
    core.set_video_refresh(VideoRefresh);
    core.set_audio_sample(AudioSample);
    core.set_audio_sample_batch(AudioBatch);
    core.set_input_poll(InputPoll);
    core.set_input_state(InputState);
    core.init();

    retro_game_info info {};
    info.path = g_rom.c_str();
    if (!core.load_game(&info)) { Log("[emu3ds] the core couldn't load %s\n", g_rom.c_str()); return 3; }
    // (the battle buttons: the textures that tell a battle's menus apart, watched for in the games battle.h knows)
    g_battleOn = Battle::Knows(g_id) && core.fulldex_watch && core.fulldex_seen && core.fulldex_tick;
    g_bt.game = Battle::GameOf(g_id);
    Fd::M().hasDexNav = g_bt.game == Battle::G_ORAS;
    g_bt.sm = g_id == "0004000000164800" || g_id == "0004000000175E00";
    UsScene::Sm() = g_bt.sm;
    // (and the X menu's, in the games xmenu3ds.h knows: X and Y, Omega Ruby and Alpha Sapphire, Ultra Sun and Ultra Moon; Sun and
    // Moon's own X menu is laid out otherwise and drawn with other textures, so it stays the touch screen in the corner)
    {
        g_xm.kind = g_bt.game == Battle::G_XY || g_bt.game == Battle::G_ORAS ? XMenu3ds::XY : g_bt.game == Battle::G_USUM ? XMenu3ds::US : XMenu3ds::NONE;
        // (Sun and Moon: their menus as the built games lay them out, X menu included, menus3ds.h's; no battle buttons yet)
        if (g_id == "0004000000164800" || g_id == "0004000000175E00") g_xm.kind = XMenu3ds::SM;
        if (!(core.fulldex_watch && core.fulldex_seen && core.fulldex_tick)) g_xm.kind = XMenu3ds::NONE;
    }
    if (g_battleOn || g_xm.kind != XMenu3ds::NONE)
    {
        std::vector<uint64_t> hashes;
        std::vector<uint32_t> sizes;
        if (g_battleOn) for (int i = 0; i < Battle::M_COUNT; i++) { hashes.push_back(Battle::Markers()[i].hash); sizes.push_back(Battle::Markers()[i].w); sizes.push_back(Battle::Markers()[i].h); }
        g_xmAt = (int)hashes.size();
        if (g_xm.kind != XMenu3ds::NONE)
        {
            hashes.push_back(XMenu3ds::X_MENU); sizes.push_back(64); sizes.push_back(32);
            for (uint64_t h : XMenu3ds::X_ICONS) { hashes.push_back(h); sizes.push_back(32); sizes.push_back(32); }
            hashes.push_back(XMenu3ds::XMENU_US); sizes.push_back(32); sizes.push_back(64);
        }
        g_mAt = (int)hashes.size();
        g_mOn = g_xm.kind != XMenu3ds::NONE;
        if (g_mOn) for (const Menus3ds::Watch& w : g_xm.kind == XMenu3ds::SM ? Menus3ds::WatchedSm() : Menus3ds::Watched()) { hashes.push_back(w.hash); sizes.push_back(w.w); sizes.push_back(w.h); }
        g_watchN = std::min((int)hashes.size(), 256); // (the frame loop reads up to 256)
        core.fulldex_watch(hashes.data(), sizes.data(), g_watchN);
        Log("[emu3ds] battle buttons and X menu: watching %d textures\n", g_watchN);
    }
    retro_system_av_info av {};
    core.get_system_av_info(&av);
    g_rate = av.timing.sample_rate > 0 ? (int)av.timing.sample_rate : 32728;
    // (big enough for both screens at the highest 3D RESOLUTION, so it never has to change)
    MakeFramebuffer(400 * 6, 480 * 6);
    if (g_vulkan)
    {
        hwvk_log_file = g_log;
        Log("[emu3ds] Vulkan: starting\n");
        if (!hwvk_start()) { Log("[emu3ds] Vulkan couldn't start for the core\n"); return 3; }
        Log("[emu3ds] the core draws with Vulkan\n");
    }
    else if (g_hw.context_reset) g_hw.context_reset();

    SDL_AudioSpec want {}, got {};
    want.freq = g_rate; want.format = AUDIO_S16SYS; want.channels = 2; want.samples = 1024;
    g_audio = SDL_OpenAudioDevice(nullptr, 0, &want, &got, 0);
    if (g_audio) SDL_PauseAudioDevice(g_audio, 0);

    // (the game's cheats: FullDex's 3DS program's list, the player's own, and which were on)
    {
        std::vector<std::string> lists = g_cheatLists;
        if (!g_cheats.empty()) lists.push_back(g_cheats);
        fs::create_directories(fs::u8path(g_data + "/cheats"), ec);
        lists.push_back(g_data + "/cheats/" + id + ".txt");
        Fd::LoadCheatList(lists, g_data + "/cheats/" + id + ".on");
        Log("[emu3ds] %zu cheats, %d on\n", Fd::M().cheats.size(), Fd::CheatsOn());
    }
    for (int i = 0; i < SDL_NumJoysticks() && !g_pad; i++) if (SDL_IsGameController(i)) g_pad = SDL_GameControllerOpen(i);

    Fd::MenuState& menu = Fd::M();
    auto slotPath = [](int slot) { return StatePath(slot); };
    auto openMenu = [&](bool open)
    {
        menu.open = open;
        menu.shot.clear();
        menu.page = Fd::P_ROOT;
        if (open) { Fd::Build(slotPath); if (g_audio) SDL_ClearQueuedAudio(g_audio); }
        else GbaGlass::Frame(nullptr, 0, 0);
    };
    auto quitGame = [&]()
    {
        // (AUTO SAVE STATE: where the game was, to play on from at the next start)
        if (Fd::S().autoState)
        {
            SDL_GL_MakeCurrent(g_win, g_gl);
            SaveState(0);
        }
        g_quit = true;
    };
    // (a setting changed on the menu: kept, and put into effect)
    auto applySettings = [&](bool resolution, bool fullscreen)
    {
        Fd::SaveSettings();
        if (resolution) { g_opts["citra_resolution_factor"] = std::to_string(Fd::S().res); g_optsChanged = true; }
        if (fullscreen) SDL_SetWindowFullscreen(g_win, Fd::S().fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
        if (!Fd::S().freeCam && g_camOn) { g_camOn = false; g_yaw = g_pitch = g_dist = 0; SDL_GL_MakeCurrent(g_win, g_gl); SendCamera(); }
    };
    // (the item chosen on the menu, dir -1 or 1 for left or right on it, 0 to press it)
    std::function<void(int, int)> act = [&](int hit, int dir)
    {
        if (hit < 0 || hit >= (int)menu.glass.items.size()) return;
        const GbaGlass::Item it = menu.glass.items[hit];
        if (it.disabled || it.kind == GbaGlass::SECTION) return;
        menu.sel[menu.page] = hit;
        Fd::Settings& st = Fd::S();
        auto step = [&](int v, int lo, int hi) { int d = dir ? dir : 1; v += d; if (v > hi) v = lo; if (v < lo) v = hi; return v; };
        if (it.kind == GbaGlass::BACK) { menu.page = Fd::ParentOf(menu.page); Fd::Build(slotPath); return; }
        // (POKEMON's pages: field3ds.h's changes, then the page again with the game as it is now)
        auto fieldDo = [&](Field3ds::Result r, const std::vector<Field3ds::Write>& w, const char* done, Fd::PageId then)
        {
            bool ok = r == Field3ds::R_OK && Field3ds::Commit(core.fulldex_write, core.fulldex_read, w);
            if (r == Field3ds::R_OK && !ok) r = Field3ds::R_FAILED;
            Log("[emu3ds] POKEMON: %s (%d writes)\n", ok ? done : Field3ds::Words(r), (int)w.size());
            Fd::Note(ok ? done : Field3ds::Words(r));
            menu.page = then;
            Fd::Build(slotPath);
        };
        auto pickedIndex = [&]() { return it.keyCol >= 1000 ? it.keyCol - 1000 : -1; };
        if (menu.page >= Fd::P_FIELD)
        {
            if (dir) return;
            const Field3ds::State& st = menu.fs;
            std::vector<Field3ds::Write> w;
            switch (menu.page)
            {
            case Fd::P_FIELD:
                if (it.label == "POKEMON CENTER") fieldDo(Field3ds::Heal(st, w), w, "PARTY HEALED", Fd::P_FIELD);
                else if (it.label == "PARTY") { menu.sel[Fd::P_PARTY] = 1; menu.page = Fd::P_PARTY; Fd::Build(slotPath); }
                else if (it.label == "BAG") { menu.sel[Fd::P_BAG] = 1; menu.page = Fd::P_BAG; Fd::Build(slotPath); }
                else if (it.label == "QUICK HATCH") fieldDo(Field3ds::Hatch(st, Field3ds::FirstEgg(st), w), w, "IT HATCHES ON YOUR NEXT STEP", Fd::P_FIELD);
                else if (it.label == "SHINY HUNT") { menu.sel[Fd::P_HUNT] = 1; menu.page = Fd::P_HUNT; Fd::Build(slotPath); }
                else if (it.label == "NUZLOCKE TRACKER") { menu.sel[Fd::P_NUZLOCKE] = 1; menu.page = Fd::P_NUZLOCKE; Fd::Build(slotPath); }
                else if (it.label == "BOSS RETRY")
                {
                    // (back to the trainer battle's start; UNDO LAST LOAD keeps where the game was)
                    SDL_GL_MakeCurrent(g_win, g_gl);
                    const bool ok = KeepBeforeLoad() && LoadState(-4);
                    SDL_GL_MakeCurrent(g_win, g_present);
                    Fd::Note(ok ? "LOADED" : "NOT LOADED");
                    if (ok) openMenu(false); else Fd::Build(slotPath);
                }
                break;
            case Fd::P_PARTY:
                if (pickedIndex() >= 0) { menu.fSlot = pickedIndex(); menu.sel[Fd::P_MON] = 1; menu.page = Fd::P_MON; Fd::Build(slotPath); }
                break;
            case Fd::P_MON:
                if (it.label == "MOVE UP" || it.label == "MOVE DOWN")
                {
                    const int to = menu.fSlot + (it.label == "MOVE UP" ? -1 : 1);
                    const Field3ds::Result r = Field3ds::Swap(st, menu.fSlot, to, w);
                    if (r == Field3ds::R_OK) menu.fSlot = to;
                    fieldDo(r, w, "DONE", Fd::P_MON);
                }
                else if (it.label == "MOVES") { menu.sel[Fd::P_MOVES] = 1; menu.page = Fd::P_MOVES; Fd::Build(slotPath); }
                else if (it.label == "NICKNAME")
                {
                    Field3ds::Raw p;
                    menu.fNick = st.mon(menu.fSlot, p) ? Field3ds::Nickname(p) : std::string();
                    menu.fNickLayer = 0;
                    menu.sel[Fd::P_NICK] = 1; menu.page = Fd::P_NICK; Fd::Build(slotPath);
                }
                else if (it.label == "RELEARN") { menu.sel[Fd::P_RELEARN] = 1; menu.page = Fd::P_RELEARN; Fd::Build(slotPath); }
                else if (it.label == "TAKE") fieldDo(Field3ds::Take(st, menu.fSlot, w), w, "DONE", Fd::P_MON);
                else if (it.label == "QUICK HATCH") fieldDo(Field3ds::Hatch(st, menu.fSlot, w), w, "IT HATCHES ON YOUR NEXT STEP", Fd::P_MON);
                break;
            case Fd::P_MOVES:
                if (pickedIndex() >= 0) { menu.fMove = pickedIndex(); menu.sel[Fd::P_MOVE] = 1; menu.page = Fd::P_MOVE; Fd::Build(slotPath); }
                break;
            case Fd::P_MOVE:
                if (it.label == "MOVE UP" || it.label == "MOVE DOWN")
                {
                    const int to = menu.fMove + (it.label == "MOVE UP" ? -1 : 1);
                    const Field3ds::Result r = Field3ds::MoveOrder(st, menu.fSlot, menu.fMove, to, w);
                    if (r == Field3ds::R_OK) menu.fMove = to;
                    fieldDo(r, w, "DONE", Fd::P_MOVE);
                }
                else if (it.label == "FORGET") fieldDo(Field3ds::Forget(st, menu.fSlot, menu.fMove, w), w, "DONE", Fd::P_MOVES);
                break;
            case Fd::P_BAG:
                if (pickedIndex() >= 0) { menu.fKind = pickedIndex(); menu.sel[Fd::P_POCKET] = 1; menu.page = Fd::P_POCKET; Fd::Build(slotPath); }
                break;
            case Fd::P_POCKET:
                if (pickedIndex() > 0) { menu.fItem = pickedIndex(); menu.sel[Fd::P_ITEM] = 1; menu.page = Fd::P_ITEM; Fd::Build(slotPath); }
                break;
            case Fd::P_ITEM:
                if (it.label == "USE" || it.label == "GIVE") { menu.fGive = it.label == "GIVE"; menu.sel[Fd::P_TARGET] = 1; menu.page = Fd::P_TARGET; Fd::Build(slotPath); }
                break;
            case Fd::P_TARGET:
                if (pickedIndex() < 0) break;
                menu.fSlot = pickedIndex();
                if (menu.fKind == Field3ds::K_TM)
                {
                    // (a machine: taught at once into an empty place, else P_FORGETFOR picks what goes)
                    const Cart3ds::Data& cd = Cart3ds::Load(menu.fieldRom, menu.fieldTitle);
                    const int mi = Cart3ds::MachineOfItem(menu.fItem, cd.family);
                    menu.fTeach = mi >= 0 && mi < (int)cd.machines.size() ? cd.machines[mi] : 0;
                    menu.fTm = true;
                    Field3ds::Raw p;
                    if (!menu.fTeach || !st.mon(menu.fSlot, p)) { fieldDo(Field3ds::R_CHANGED, w, "DONE", Fd::P_TARGET); break; }
                    if (Field3ds::Known(p) >= 4) { menu.sel[Fd::P_FORGETFOR] = 1; menu.page = Fd::P_FORGETFOR; Fd::Build(slotPath); break; }
                    fieldDo(Field3ds::Teach(st, menu.fSlot, menu.fTeach, -1, true, [&](int mv) { return Cart3ds::IsHm(cd.family, mv); }, w), w, "DONE", Fd::P_TARGET);
                    break;
                }
                if (menu.fGive) fieldDo(Field3ds::Give(st, menu.fItem, menu.fSlot, w), w, "DONE", Fd::P_ITEM);
                else if (Field3ds::PicksMove(Field3ds::EffectOf(menu.fItem, st.c->gen7))) { menu.sel[Fd::P_TMOVE] = 1; menu.page = Fd::P_TMOVE; Fd::Build(slotPath); }
                else fieldDo(Field3ds::Use(st, menu.fItem, menu.fSlot, -1, w), w, "DONE", Fd::P_TARGET);
                break;
            case Fd::P_RELEARN:
            {
                if (pickedIndex() <= 0) break;
                menu.fTeach = pickedIndex();
                menu.fTm = false;
                Field3ds::Raw p;
                if (!st.mon(menu.fSlot, p)) { fieldDo(Field3ds::R_CHANGED, w, "DONE", Fd::P_MON); break; }
                if (Field3ds::Known(p) >= 4) { menu.sel[Fd::P_FORGETFOR] = 1; menu.page = Fd::P_FORGETFOR; Fd::Build(slotPath); break; }
                fieldDo(Field3ds::Teach(st, menu.fSlot, menu.fTeach, -1, false, [&](int mv) { return Cart3ds::IsHm(Cart3ds::Get().family, mv); }, w), w, "DONE", Fd::P_RELEARN);
                break;
            }
            case Fd::P_HUNT:
            case Fd::P_NUZLOCKE:
                if (it.label == "RESET COUNT") { Challenge3ds::N().encounters = 0; Challenge3ds::N().shinies = 0; Challenge3ds::N().lastShiny = 0; Challenge3ds::N().Save(); }
                else if (it.label == "RESET") { Challenge3ds::N().areas.clear(); Challenge3ds::N().gone.clear(); Challenge3ds::N().goneSpecies.clear(); Challenge3ds::N().Save(); }
                Fd::Build(slotPath);
                break;
            case Fd::P_NICK:
            {
                // (a key: its letter at the end, or what it does)
                auto chars = [](const std::string& u) { int n = 0; for (unsigned char c : u) n += (c & 0xC0) != 0x80; return n; };
                Field3ds::Raw p;
                const int most = st.mon(menu.fSlot, p) ? Field3ds::NameMax(p) : 12;
                if (it.label == "OK") { fieldDo(Field3ds::SetNickname(st, menu.fieldRead, menu.fSlot, menu.fNick, w), w, "DONE", Fd::P_MON); break; }
                if (it.label == "abc" || it.label == "ABC") menu.fNickLayer ^= 1;
                else if (it.label == "DELETE") { while (!menu.fNick.empty() && ((unsigned char)menu.fNick.back() & 0xC0) == 0x80) menu.fNick.pop_back(); if (!menu.fNick.empty()) menu.fNick.pop_back(); }
                else if (chars(menu.fNick) < most) menu.fNick += it.label == "SPACE" ? std::string(" ") : it.label;
                Fd::Build(slotPath);
                break;
            }
            case Fd::P_FORGETFOR:
                if (pickedIndex() < 0) break;
                fieldDo(Field3ds::Teach(st, menu.fSlot, menu.fTeach, pickedIndex(), menu.fTm, [&](int mv) { return Cart3ds::IsHm(Cart3ds::Get().family, mv); }, w), w, "DONE",
                        menu.fTm ? Fd::P_TARGET : Fd::P_RELEARN);
                break;
            case Fd::P_TMOVE:
                if (pickedIndex() >= 0) fieldDo(Field3ds::Use(st, menu.fItem, menu.fSlot, pickedIndex(), w), w, "DONE", Fd::P_TARGET);
                break;
            default: break;
            }
            return;
        }
        switch (menu.page)
        {
        case Fd::P_ROOT:
            if (dir && it.kind != GbaGlass::TOGGLE) return;
            if (it.label == "RESUME") openMenu(false);
            else if (it.label == "SAVE / LOAD") { menu.page = Fd::P_SAVE; Fd::Build(slotPath); }
            else if (it.label == "FAST FORWARD") { g_fastLock = !g_fastLock; Fd::Build(slotPath); }
            else if (it.label == "CHEATS") { menu.page = Fd::P_CHEATS; Fd::Build(slotPath); }
            else if (it.label == "FREE CAMERA") { st.freeCam = !st.freeCam; applySettings(false, false); Fd::Build(slotPath); }
            else if (it.label == "SETTINGS") { menu.page = Fd::P_SETTINGS; Fd::Build(slotPath); }
            else if (it.label == "POKEMON") { menu.page = Fd::P_FIELD; Fd::Build(slotPath); }
            else if (it.label == "RESET GAME") { menu.page = Fd::P_RESET; Fd::Build(slotPath); }
            else if (it.label == "QUIT") { menu.page = Fd::P_QUIT; Fd::Build(slotPath); }
            break;
        case Fd::P_SAVE:
        case Fd::P_LOAD:
        {
            if (dir) return;
            // (the pill over the slots: SAVE STATE and LOAD STATE, one to the other)
            if (it.label == "LOAD" || it.label == "SAVE") { menu.page = it.label == "LOAD" ? Fd::P_LOAD : Fd::P_SAVE; Fd::Build(slotPath); break; }
            if (it.label == "UNDO LAST SAVE")
            {
                const bool ok = UndoSave();
                Fd::Note(ok ? "SAVE UNDONE" : "COULD NOT UNDO THE SAVE");
                Fd::Build(slotPath);
                break;
            }
            const bool undoLoad = it.label == "UNDO LAST LOAD";
            const int slot = undoLoad ? -1 : it.label == "AUTO SAVE STATE" ? 0 : atoi(it.label.c_str() + 5);
            const bool saving = menu.page == Fd::P_SAVE;
            SDL_GL_MakeCurrent(g_win, g_gl);
            // (a load keeps the game as it was first, for UNDO LAST LOAD; none if it cannot be kept)
            if (!saving && !undoLoad && !KeepBeforeLoad())
            {
                SDL_GL_MakeCurrent(g_win, g_present);
                Fd::Note("LOAD CANCELLED - COULD NOT KEEP UNDO STATE");
                menu.page = Fd::P_ROOT;
                Fd::Build(slotPath);
                break;
            }
            const bool ok = saving ? SaveState(slot) : LoadState(slot);
            SDL_GL_MakeCurrent(g_win, g_present);
            Fd::Note(ok ? (saving ? "SAVED" : "LOADED") : (saving ? "NOT SAVED" : "NOT LOADED"));
            if (ok) openMenu(false); else { menu.page = Fd::P_ROOT; Fd::Build(slotPath); }
            break;
        }
        case Fd::P_CHEATS:
        {
            const int i = hit - 1;
            if (i < 0 || i >= (int)menu.cheats.size()) return;
            menu.cheats[i].on = !menu.cheats[i].on;
            SDL_GL_MakeCurrent(g_win, g_gl);
            Fd::ApplyCheats(core.cheat_reset, core.cheat_set);
            SDL_GL_MakeCurrent(g_win, g_present);
            Fd::Build(slotPath);
            break;
        }
        case Fd::P_SETTINGS:
        {
            bool res = false, full = false;
            if (it.label == "SCREEN LAYOUT") st.layout = step(st.layout, 0, 3);
            else if (it.label == "SWAP SCREENS") st.swap = !st.swap;
            else if (it.label == "SMALL SCREEN SIZE") st.small = step(st.small, 0, 2);
            else if (it.label == "3D RESOLUTION") { st.res = step(st.res, 1, 6); res = true; }
            else if (it.label == "SMOOTH SCALING") st.smooth = !st.smooth;
            else if (it.label == "FPS COUNTER") st.fps = !st.fps;
            else if (it.label == "BORDERLESS FULLSCREEN") { st.fullscreen = !st.fullscreen; full = true; }
            else if (it.label == "TOUCH SCREEN") Fd::T().cursor = !Fd::T().cursor;
            else if (it.label == "BATTLE BUTTONS") st.battleButtons = !st.battleButtons;
            else if (it.label == "MENU LAYOUTS") st.menuLayouts = !st.menuLayouts;
            else if (it.label == "SHOW DexNav SEARCH") st.navInSearch = !st.navInSearch;
            else if (it.label == "WIDESCREEN WORLD") st.wide = !st.wide;
            else if (it.label == "BATTLE ZOOM") st.battleZoom = step(st.battleZoom, 0, 2);
            else if (it.label == "VOLUME") st.volume = step(st.volume / 10, 0, 10) * 10;
            else if (it.label == "FAST FORWARD SPEED") st.fastSpeed = step(st.fastSpeed, 2, 8);
            else if (it.label == "AUTO SAVE STATE") st.autoState = !st.autoState;
            applySettings(res, full);
            SDL_GL_MakeCurrent(g_win, g_present);
            Fd::Build(slotPath);
            break;
        }
        case Fd::P_RESET:
        case Fd::P_QUIT:
            if (dir) return;
            if (hit == 0 && menu.page == Fd::P_QUIT) { quitGame(); break; }
            if (hit == 0 && core.reset)
            {
                SDL_GL_MakeCurrent(g_win, g_gl);
                core.reset();
                Fd::ApplyCheats(core.cheat_reset, core.cheat_set);
                SDL_GL_MakeCurrent(g_win, g_present);
                openMenu(false);
                break;
            }
            menu.page = Fd::P_ROOT;
            Fd::Build(slotPath);
            break;
        }
    };
    auto menuInput = [&](bool up, bool down, bool left, bool right, bool accept, bool back)
    {
        if (back)
        {
            if (menu.page == Fd::P_ROOT) openMenu(false);
            else { menu.page = Fd::ParentOf(menu.page); Fd::Build(slotPath); }
            return;
        }
        GbaGlass::Input in;
        in.up = up; in.down = down; in.left = left; in.right = right; in.accept = accept;
        int dir = 0;
        const int hit = GbaGlass::Update(menu.glass, in, dir);
        menu.sel[menu.page] = menu.glass.selected;
        menu.dirty = true;
        if (hit >= 0) act(hit, dir);
    };
    // (tests: menu keys at times, "10:menu,11:right,12:a": menu opens or closes it, a accepts, b goes back)
    struct MenuKey { double at; std::string k; bool done; };
    std::vector<MenuKey> menuKeys;
    if (!g_menuKeys.empty())
    {
        std::string v = g_menuKeys + ",";
        for (size_t p = 0, c; (c = v.find(',', p)) != std::string::npos; p = c + 1)
        {
            const std::string one = v.substr(p, c - p);
            const size_t colon = one.find(':');
            if (colon != std::string::npos) menuKeys.push_back({ atof(one.c_str()), one.substr(colon + 1), false });
        }
    }

    const double frame = 1.0 / (av.timing.fps > 0 ? av.timing.fps : 60.0);
    const Uint64 freq = SDL_GetPerformanceFrequency();
    Uint64 next = SDL_GetPerformanceCounter();
    Uint32 lastCam = SDL_GetTicks(), fpsAt = SDL_GetTicks();
    int fpsCount = 0, framesRun = 0;
    bool r3Was = false, l3Was = false, zlWas = false;
    Uint32 stickAt = 0; // (the menu moved by a stick: again after a pause)
    while (!g_quit)
    {
        SDL_GL_MakeCurrent(g_win, g_present);
        for (MenuKey& mk : menuKeys)
            if (!mk.done && g_now >= mk.at)
            {
                mk.done = true;
                if (mk.k == "menu") openMenu(!menu.open);
                else if (menu.open) menuInput(mk.k == "up", mk.k == "down", mk.k == "left", mk.k == "right", mk.k == "a", mk.k == "b");
                else if (mk.k == "cursor") Fd::T().cursor = !Fd::T().cursor;
            }
        SDL_Event e;
        while (SDL_PollEvent(&e))
        {
            const bool menuWas = menu.open;
            if (e.type == SDL_QUIT) quitGame();
            else if (e.type == SDL_CONTROLLERDEVICEADDED && !g_pad) g_pad = SDL_GameControllerOpen(e.cdevice.which);
            else if (e.type == SDL_CONTROLLERBUTTONDOWN)
            {
                const int b = e.cbutton.button;
                // (+, - or the Home button: FullDex's menu, as the DS and 3DS games have it)
                if (b == SDL_CONTROLLER_BUTTON_START || b == SDL_CONTROLLER_BUTTON_BACK || b == SDL_CONTROLLER_BUTTON_GUIDE) openMenu(!menu.open);
                else if (menuWas)
                    menuInput(b == SDL_CONTROLLER_BUTTON_DPAD_UP, b == SDL_CONTROLLER_BUTTON_DPAD_DOWN, b == SDL_CONTROLLER_BUTTON_DPAD_LEFT,
                              b == SDL_CONTROLLER_BUTTON_DPAD_RIGHT, b == SDL_CONTROLLER_BUTTON_A, b == SDL_CONTROLLER_BUTTON_B);
            }
            else if (e.type == SDL_KEYDOWN)
            {
                const SDL_Keycode k = e.key.keysym.sym;
                if (k == SDLK_ESCAPE && !e.key.repeat && !menuWas) openMenu(true);
                else if (menuWas)
                    menuInput(k == SDLK_UP, k == SDLK_DOWN, k == SDLK_LEFT, k == SDLK_RIGHT, k == SDLK_RETURN || k == SDLK_x || k == SDLK_SPACE,
                              k == SDLK_ESCAPE || k == SDLK_BACKSPACE || k == SDLK_z);
                else if (e.key.repeat) continue;
                else if (k == SDLK_F11 || (k == SDLK_RETURN && (e.key.keysym.mod & KMOD_ALT)))
                {
                    Fd::S().fullscreen = !Fd::S().fullscreen;
                    applySettings(false, true);
                }
                else if (k == SDLK_F12) Shot(g_data + "/screenshot.bmp");
                else if (k == SDLK_c) { Fd::S().freeCam = !Fd::S().freeCam; applySettings(false, false); }
                else if (k == SDLK_TAB) Fd::T().cursor = !Fd::T().cursor;
            }
            else if (e.type == SDL_MOUSEBUTTONDOWN || e.type == SDL_MOUSEBUTTONUP || e.type == SDL_MOUSEMOTION)
            {
                const float kx = g_winW > 0 ? (float)g_drawW / g_winW : 1, ky = g_winH > 0 ? (float)g_drawH / g_winH : 1;
                const float px = (e.type == SDL_MOUSEMOTION ? e.motion.x : e.button.x) * kx, py = (e.type == SDL_MOUSEMOTION ? e.motion.y : e.button.y) * ky;
                if (menuWas)
                {
                    if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT)
                    {
                        GbaGlass::Input in;
                        int slider = -1, pick = -1;
                        GbaGlass::Tap(menu.glass, (int)px, (int)py, in, slider, pick);
                        menu.dirty = true;
                        if (in.back) menuInput(false, false, false, false, false, true);
                        else if (in.accept || in.left || in.right) act(menu.glass.selected, in.left ? -1 : in.right ? 1 : 0);
                    }
                    else if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_RIGHT) menuInput(false, false, false, false, false, true);
                    continue;
                }
                // (the touch screen under the mouse or a finger)
                Fd::Touch& t = Fd::T();
                // (a battle button: the bottom screen touched where that button is, held until let go)
                if (e.type == SDL_MOUSEBUTTONUP && e.button.button == SDL_BUTTON_LEFT && g_bTap) { t.down = false; g_bTap = false; g_tapRegion = -1; continue; }
                // (dragging on a piece that is a part of the bottom screen, as a page in the corner: the touch moves with it, kept on
                // that piece, so stroking and dragging work as with a finger)
                if (e.type == SDL_MOUSEMOTION && g_bTap && g_tapRegion >= 0 && g_tapRegion < (int)g_mButtons.size())
                {
                    const Menus3ds::Button& b = g_mButtons[g_tapRegion];
                    const float fx = std::clamp((px - b.area[0]) / std::max(1, b.area[2]), 0.0f, 0.999f), fy = std::clamp((py - b.area[1]) / std::max(1, b.area[3]), 0.0f, 0.999f);
                    t.u = (b.r[0] + fx * b.r[2]) / 320; t.v = (b.r[1] + fy * b.r[3]) / 240;
                    continue;
                }
                if (e.type == SDL_MOUSEMOTION && g_bTap) continue;
                float bx = 0, by = 0;
                if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT && !g_mButtons.empty() && Menus3ds::Touched(g_mButtons, px, py, bx, by))
                {
                    t.down = true; t.u = bx / 320; t.v = by / 240; g_bTap = true;
                    g_tapRegion = -1;
                    for (size_t i = 0; i < g_mButtons.size(); i++)
                    {
                        const Menus3ds::Button& b = g_mButtons[i];
                        if (px >= b.area[0] && py >= b.area[1] && px < b.area[0] + b.area[2] && py < b.area[1] + b.area[3]) { if (b.region) g_tapRegion = (int)i; break; }
                    }
                    continue;
                }
                if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT && Battle::Touched(g_bButtons, px, py, bx, by))
                {
                    t.down = true; t.u = bx / 320; t.v = by / 240; g_bTap = true;
                    if (g_xm.up) g_xm.Touched(bx, by);
                    continue;
                }
                if (e.type == SDL_MOUSEBUTTONDOWN) g_quiet = 0;
                if (g_bottomHidden && e.type != SDL_MOUSEBUTTONUP) continue;
                const Fd::Rect& r = g_screens.bottom;
                const bool held = e.type == SDL_MOUSEMOTION ? (e.motion.state & SDL_BUTTON_LMASK) != 0 : (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT);
                if (e.type == SDL_MOUSEBUTTONUP && e.button.button == SDL_BUTTON_LEFT) t.down = false;
                else if (held && r.w > 0 && (r.In(px, py) || (t.down && e.type == SDL_MOUSEMOTION)))
                {
                    t.down = true;
                    t.u = std::clamp((px - r.x) / r.w, 0.0f, 1.0f);
                    t.v = std::clamp((py - r.y) / r.h, 0.0f, 1.0f);
                }
            }
        }
        g_keys = SDL_GetKeyboardState(nullptr);

        // (the menu moved by the left stick too, as the D-pad)
        if (menu.open && g_pad)
        {
            const int lx = Axis(SDL_CONTROLLER_AXIS_LEFTX), ly = Axis(SDL_CONTROLLER_AXIS_LEFTY);
            const bool any = abs(lx) > 20000 || abs(ly) > 20000;
            if (any && SDL_GetTicks() >= stickAt)
            {
                const bool horiz = abs(lx) > abs(ly);
                menuInput(!horiz && ly < 0, !horiz && ly > 0, horiz && lx < 0, horiz && lx > 0, false, false);
                stickAt = SDL_GetTicks() + (stickAt ? 140 : 300);
            }
            else if (!any) stickAt = 0;
        }

        const Uint32 now = SDL_GetTicks();
        const float dt = std::min(0.1f, (now - lastCam) / 1000.0f);
        lastCam = now;
        Fd::Touch& touch = Fd::T();
        if (!menu.open && g_pad)
        {
            const float rx = Axis(SDL_CONTROLLER_AXIS_RIGHTX) / 32767.0f, ry = Axis(SDL_CONTROLLER_AXIS_RIGHTY) / 32767.0f;
            const bool l3 = Pad(SDL_CONTROLLER_BUTTON_LEFTSTICK), r3 = Pad(SDL_CONTROLLER_BUTTON_RIGHTSTICK);
            if (touch.cursor)
            {
                // (the right stick moves it over the touch screen; ZL, or a click of the right stick, touches where it is)
                if (fabsf(rx) > 0.15f) touch.cu = std::clamp(touch.cu + rx * 0.9f * dt, 0.0f, 1.0f);
                if (fabsf(ry) > 0.15f) touch.cv = std::clamp(touch.cv + ry * 0.9f * dt, 0.0f, 1.0f);
                const bool zl = Axis(SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 16000 || r3;
                if (zl) { touch.down = true; touch.u = touch.cu; touch.v = touch.cv; }
                else if (zlWas) touch.down = false;
                zlWas = zl;
            }
            else if (core.fulldex_freecam && Fd::S().freeCam && !Menus3ds::N().up)
            {
                // (the free camera: FullDex's spec, low behind the player, the right stick turns and tilts, R3 puts it back)
                bool moved = false;
                if (fabsf(rx) > 0.2f || fabsf(ry) > 0.2f)
                {
                    g_camOn = true;
                    g_yaw += (fabsf(rx) > 0.2f ? rx : 0) * 2.0f * dt;
                    g_pitch = std::max(-0.6f, std::min(0.9f, g_pitch + (fabsf(ry) > 0.2f ? ry : 0) * 1.2f * dt));
                    moved = true;
                }
                if (r3 && !r3Was) { g_yaw = g_pitch = g_dist = 0; moved = true; }
                if (moved) { SDL_GL_MakeCurrent(g_win, g_gl); SendCamera(); SDL_GL_MakeCurrent(g_win, g_present); }
            }
            r3Was = r3;
        }
        // (L3: the touch cursor up or away; walking around on the one screen with MENU LAYOUTS on, the PlayNav instead, as
        // the built games: menus3ds.h's Nav)
        {
            Menus3ds::Nav& nv = Menus3ds::N();
            const bool navHere = g_field && Fd::S().menuLayouts && g_screens.overlap && !Fd::S().swap && g_screens.top.shown && !menu.open;
            const bool l3 = !menu.open && (Pad(SDL_CONTROLLER_BUTTON_LEFTSTICK) || Joypad(RETRO_DEVICE_ID_JOYPAD_L3));
            if (l3 && !l3Was)
            {
                if (navHere && !touch.cursor)
                {
                    nv.up = !nv.up; nv.at = 0; nv.since = g_marks.now;
                    Log("[emu3ds] PlayNav: %s\n", nv.up ? "brought up" : "put away");
                }
                else touch.cursor = !touch.cursor;
            }
            l3Was = l3;
            if (!navHere && nv.up) { nv.up = false; Log("[emu3ds] PlayNav: put away (no longer walking around)\n"); }
            // (a DexNav search brings it up by itself, and puts it away after if it brought it up)
            const bool searching = navHere && g_marks.Recent(Menus3ds::DEX_SEARCH, 45);
            if (searching && nv.search == 0) { const bool raise = !nv.up && Fd::S().navInSearch; if (raise) { nv.up = true; nv.at = 0; nv.since = g_marks.now; } nv.search = raise ? 2 : 1; }
            else if (!searching && nv.search != 0) { if (nv.search == 2) nv.up = false; nv.search = 0; }
            const bool page = nv.up && (g_mScreen == Menus3ds::NAV_PAGE);
            const bool keys = nv.up && !searching;
            static const unsigned ids[6] = { RETRO_DEVICE_ID_JOYPAD_UP, RETRO_DEVICE_ID_JOYPAD_DOWN, RETRO_DEVICE_ID_JOYPAD_LEFT, RETRO_DEVICE_ID_JOYPAD_RIGHT, RETRO_DEVICE_ID_JOYPAD_A, RETRO_DEVICE_ID_JOYPAD_B };
            static bool was[6] = {};
            static uint32_t sticky = 0;
            bool down[6], pressed[6];
            for (int i = 0; i < 6; i++) { down[i] = !menu.open && Joypad(ids[i]); pressed[i] = down[i] && !was[i]; was[i] = down[i]; }
            if (keys && !page) for (int i = 0; i < 6; i++) if (pressed[i]) Menus3ds::NavPress((Menus3ds::NavKey)i);
            if (keys && page)
            {
                // (a page: the D-pad and the right stick move the pointer, A touches where it is, B its back button)
                if (pressed[5]) nv.back = 8;
                const float rx = Axis(SDL_CONTROLLER_AXIS_RIGHTX) / 32767.0f, ry = Axis(SDL_CONTROLLER_AXIS_RIGHTY) / 32767.0f;
                const float ax = std::clamp((down[3] - down[2]) + (fabsf(rx) > 0.15f ? rx : 0), -1.0f, 1.0f), ay = std::clamp((down[1] - down[0]) + (fabsf(ry) > 0.15f ? ry : 0), -1.0f, 1.0f);
                nv.px = std::clamp(nv.px + ax * 4.0f, 0.0f, 319.0f); nv.py = std::clamp(nv.py + ay * 4.0f, 0.0f, 239.0f);
            }
            uint32_t take = 0;
            for (int i = 0; i < 6; i++)
            {
                const uint32_t bit = 1u << ids[i];
                if (keys && down[i]) sticky |= bit; // (a key taken stays taken until let go: the B that put it away too)
                if (!down[i]) sticky &= ~bit;
                if (keys) take |= bit;
            }
            g_navTake = take | sticky;
            // (the bottom screen touched for it: A on the chosen app or shortcut, B on a page's back button, A held on a page)
            float tx = 0, ty = 0;
            const bool navTouch = Menus3ds::NavTouch(page, tx, ty);
            if (!navTouch && keys && page && down[4]) { tx = nv.px; ty = nv.py; }
            if (navTouch || (keys && page && down[4])) { touch.down = true; touch.u = tx / 320; touch.v = ty / 240; g_navTouching = true; }
            else if (g_navTouching) { touch.down = false; g_navTouching = false; }
            // (the touch screen left out while walking with nothing of it up, after a second and a half with no button but
            // the D-pad; any other button, or a touch, brings it back)
            bool other = touch.down;
            for (unsigned id : { RETRO_DEVICE_ID_JOYPAD_A, RETRO_DEVICE_ID_JOYPAD_B, RETRO_DEVICE_ID_JOYPAD_X, RETRO_DEVICE_ID_JOYPAD_Y, RETRO_DEVICE_ID_JOYPAD_L, RETRO_DEVICE_ID_JOYPAD_R,
                                 RETRO_DEVICE_ID_JOYPAD_L2, RETRO_DEVICE_ID_JOYPAD_START, RETRO_DEVICE_ID_JOYPAD_SELECT })
                other = other || Joypad(id);
            g_quiet = other || menu.open ? 0 : std::min(g_quiet + 1, 100000);
            const bool hidden = navHere && !nv.up && !touch.cursor && g_quiet > 90;
            if (hidden != g_bottomHidden) Log("[emu3ds] the touch screen %s while walking\n", hidden ? "left out" : "shown again");
            g_bottomHidden = hidden;
        }
        g_fast = !menu.open && (g_fastLock || Axis(SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 16000 || Key(SDL_SCANCODE_SPACE));

        // (the game: paused while the menu is open; FAST FORWARD SPEED's frames a step while fast)
        SDL_GL_MakeCurrent(g_win, g_gl);
        if (!menu.open && !g_quit)
        {
            const int runs = g_fast ? Fd::S().fastSpeed : 1;
            // (WIDESCREEN WORLD: the core draws the top screen's 3D as wide as FullDex shows the top screen)
            if (core.fulldex_set_wide)
            {
                static float sentWide = -1, sentZoom = -1;
                const Fd::Rect& tr = g_screens.top;
                const bool topWide = Fd::S().layout == Fd::L_MERGED && Fd::S().wide && !Fd::S().swap && tr.shown && tr.h > 0;
                // (BATTLE ZOOM: the battle's 3D further back while a battle's module is loaded, read every 10 frames)
                static Scene3ds::Watch scene;
                static bool sceneSet = false;
                static int sceneWait = 0;
                if (!sceneSet) { scene.game = Scene3ds::GameOf(strtoull(g_id.c_str(), nullptr, 16)); sceneSet = true; }
                if (core.fulldex_read && --sceneWait <= 0)
                {
                    sceneWait = 10;
                    WatchFoe();
                    WatchZone();
                    const bool wasKnown = scene.known;
                    if (scene.Update(core.fulldex_read))
                    {
                        Log("[emu3ds] scene: %s\n", scene.battle ? "battle" : "not a battle");
                        Fd::M().inBattle = scene.battle;
                        OnBattle(scene.battle);
                        if (core.fulldex_set_battle) core.fulldex_set_battle(scene.battle ? 1 : 0);
                    }
                    if (g_justLoaded > 0) g_justLoaded--; // (the scene after a load settled: what changes next is played)
                    // (the X menu's module: X and Y's and Omega Ruby and Alpha Sapphire's field, Sun and Moon's field menu)
                    {
                        const char* want = g_xm.kind == XMenu3ds::XY ? "DllField" : "FieldMenu";
                        g_xmModule = std::find(scene.names.begin(), scene.names.end(), want) != scene.names.end();
                        g_modules = scene.names;
                    }
                    if (scene.known && !wasKnown)
                    {
                        std::string list;
                        for (const std::string& n : scene.names) list += n + " ";
                        Log("[emu3ds] modules: %s\n", list.c_str());
                    }
                }
                static const float steps[] = { 1.0f, 1.25f, 1.5f };
                const float widen = topWide ? std::max(1.0f, (tr.w / tr.h) / (400.0f / 240)) : 1.0f;
                const float zoom = scene.battle ? steps[std::clamp(Fd::S().battleZoom, 0, 2)] : 1.0f;
                if (std::fabs(widen - sentWide) > 0.001f || zoom != sentZoom)
                {
                    core.fulldex_set_wide(widen, zoom);
                    if (std::fabs(widen - sentWide) > 0.01f) Log("[emu3ds] widescreen world: %.3fx\n", widen);
                    sentWide = widen; sentZoom = zoom;
                }
            }
            for (int i = 0; i < runs && !g_quit; i++)
            {
                // (the X menu's column: Up and Down pressed turned into the game's own moves, sent a frame at a time)
                {
                    static bool upWas = false, downWas = false;
                    const bool u = Joypad(RETRO_DEVICE_ID_JOYPAD_UP), dn = Joypad(RETRO_DEVICE_ID_JOYPAD_DOWN);
                    if (g_xmPad && !Fd::M().open) { if (u && !upWas) g_xm.Press(XMenu3ds::K_UP); if (dn && !downWas) g_xm.Press(XMenu3ds::K_DOWN); }
                    upWas = u; downWas = dn;
                    g_xmKey = g_xmPad ? g_xm.Send() : XMenu3ds::K_NONE;
                }
                core.run();
                framesRun++;
                uint64_t last[256] = {};
                uint32_t times[256] = {};
                uint64_t now = 0;
                if (g_watchN > 0)
                {
                    now = core.fulldex_seen(last, times, g_watchN);
                    if (core.fulldex_draw_count) g_quietFrames = core.fulldex_draw_count() == 0 ? g_quietFrames + 1 : 0;
                    core.fulldex_tick();
                    if (g_xm.kind != XMenu3ds::NONE)
                    {
                        const bool was = g_xm.up;
                        g_xm.Update(now, last + g_xmAt, g_xmModule, Fd::M().inBattle);
                        if (g_mOn)
                        {
                            // (the other menus: the marks seen in the last few frames, and the menu the modules and marks say is up)
                            g_marks = Menus3ds::Marks();
                            g_marks.now = now;
                            const auto& w = g_xm.kind == XMenu3ds::SM ? Menus3ds::WatchedSm() : Menus3ds::Watched();
                            for (size_t j = 0; j < w.size() && g_mAt + (int)j < g_watchN; j++)
                                if (last[g_mAt + j] > g_marks.last[w[j].mark]) { g_marks.last[w[j].mark] = last[g_mAt + j]; g_marks.times[w[j].mark] = times[g_mAt + j]; }
                            const Menus3ds::Screen ws = g_mScreen;
                            auto has = [](const char* n) { return std::find(g_modules.begin(), g_modules.end(), n) != g_modules.end(); };
                            // (a battle facility's team choice: its module loaded since the field, or its list's pictures drawn)
                            static bool picking = false;
                            if (has("DllBattlePartySelect")) picking = true;
                            else if (has("DllField") || has("DllBattle")) picking = false;
                            const bool pick = picking || g_marks.Recent(Menus3ds::TEAM_PICK0) || g_marks.Recent(Menus3ds::TEAM_PICK1) || g_marks.Recent(Menus3ds::TEAM_PICK2);
                            g_mScreen = Fd::M().inBattle || g_xm.up ? Menus3ds::NONE : g_xm.kind != XMenu3ds::XY ? Menus3ds::PickUs(has, g_marks, g_xm.kind == XMenu3ds::SM) : Menus3ds::Pick(has, g_marks, g_bt.game == Battle::G_XY, pick);
                            // (Ultra Sun and Moon in a battle: the party, a Pokemon picked from it, the bag)
                            if (Fd::M().inBattle && (g_xm.kind == XMenu3ds::US || g_xm.kind == XMenu3ds::SM))
                                g_mScreen = Menus3ds::PickUsBattle(g_marks, g_bt.scene.state == UsScene::MOVES || g_bt.scene.state == UsScene::ZMOVE || g_bt.scene.state == UsScene::TARGETS, g_xm.kind == XMenu3ds::SM);
                            if (g_testMenu > 0) g_mScreen = (Menus3ds::Screen)g_testMenu;
                            // (walking around: the world alone, or the PlayNav brought up; X and Y's is the PSS's page)
                            g_field = g_mScreen == Menus3ds::NONE && !Fd::M().inBattle && !g_xm.up && g_xm.kind == XMenu3ds::XY && has("DllField");
                            const Menus3ds::Nav& nv = Menus3ds::N();
                            if (g_field && nv.up)
                            {
                                const bool page = g_bt.game == Battle::G_XY || g_marks.Recent(Menus3ds::NAV_BACK, now - nv.since < 45 ? 45 : 6);
                                g_mScreen = g_marks.Recent(Menus3ds::DEX_SEARCH, 45) ? Menus3ds::NAV_SEARCH : page ? Menus3ds::NAV_PAGE : Menus3ds::NAV_AREA;
                            }
                            {
                                const bool blank = (g_xm.kind == XMenu3ds::US || g_xm.kind == XMenu3ds::SM) && Fd::S().menuLayouts && g_screens.overlap && !Fd::S().swap && !has("MovieLib") && g_quietFrames >= 2;
                                if (blank != g_blank) Log("[emu3ds] menu: %s (frame %llu)\n", blank ? "a fade to black: the panel black" : "the fade over", (unsigned long long)now);
                                g_blank = blank;
                            }
                            if (g_mScreen != ws) Log("[emu3ds] menu: %s (frame %llu)\n", Menus3ds::Name(g_mScreen), (unsigned long long)now);
                        }
                        if (g_xm.up != was) Log("[emu3ds] X menu: %s (%d buttons, frame %llu)\n", g_xm.up ? "up, its buttons cut out" : "gone", g_xm.kind == XMenu3ds::XY ? g_xm.Count() : 8, (unsigned long long)now);
                    }
                }
                if (g_battleOn)
                {
                    const Battle::Menu was = g_bt.menu;
                    const Battle::Show shown = g_bt.show;
                    // (A held or the screen touched, a new press counted once; B pressed)
                    static bool chooseWas = false, backWas = false;
                    const bool choose = Joypad(RETRO_DEVICE_ID_JOYPAD_A) || Fd::T().down, back = Joypad(RETRO_DEVICE_ID_JOYPAD_B);
                    const Battle::Frame fr { now, last, times, core.fulldex_bottom_count ? core.fulldex_bottom_count() : 99, choose && !chooseWas, back && !backWas };
                    chooseWas = choose; backWas = back;
                    g_bt.inBattle = Fd::M().inBattle;
                    g_bt.Update(fr);
                    if (g_bt.game != Battle::G_USUM && (g_bt.menu != was || g_bt.show != shown))
                        Log("[emu3ds] battle: %s, %s (%u textures, frame %llu)\n", Battle::Name(g_bt.menu), g_bt.show == Battle::BUTTONS ? "its buttons" : g_bt.show == Battle::HIDE ? "nothing shown" : "the whole bottom screen", g_bt.count, (unsigned long long)now);
                }
                // (once it is running: the auto save state played on from, and the cheats that were on)
                if (framesRun == 3)
                {
                    SetAsideBrokenState();
                    if (g_testLoad >= 0) LoadState(g_testLoad);
                    else if (resume && LoadState(0)) Log("[emu3ds] played on from the auto save state\n");
                    if (Fd::CheatsOn()) Fd::ApplyCheats(core.cheat_reset, core.cheat_set);
                }
            }
        }
        if (g_guardFrames > 0 && --g_guardFrames == 0) { std::error_code ec; fs::remove(fs::u8path(GuardPath()), ec); }
        if (g_testSaveAt > 0 && g_now >= g_testSaveAt) { SaveState(g_testSaveSlot); g_testSaveAt = 0; }
        if (g_quit) break;
        GLsyncX fence = pFenceSync ? pFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0) : nullptr;
        glFlush();
        SDL_GL_MakeCurrent(g_win, g_present);
        if (fence) { pWaitSync(fence, 0, ~0ull); pDeleteSync(fence); }
        if (menu.noteAt && SDL_GetTicks() - menu.noteAt > 2500) { menu.note.clear(); menu.noteAt = 0; if (menu.open) Fd::Build(slotPath); }
        for (ButtonTap& bt : g_buttonTaps)
            if (!bt.done && g_now >= bt.at)
            {
                bt.done = true;
                if (bt.index >= 0 && bt.index < (int)g_bButtons.size())
                {
                    Fd::Touch& t = Fd::T();
                    t.down = true; t.u = g_bButtons[bt.index].at[0] / 320; t.v = g_bButtons[bt.index].at[1] / 240;
                    g_tapUp = g_now + 0.25;
                    Log("[emu3ds] battle button %d tapped: the bottom screen at %.0f, %.0f\n", bt.index, g_bButtons[bt.index].at[0], g_bButtons[bt.index].at[1]);
                }
                else Log("[emu3ds] battle button %d: not there (%d buttons)\n", bt.index, (int)g_bButtons.size());
            }
        for (TouchAt& ta : g_touches)
            if (!ta.done && g_now >= ta.at)
            {
                ta.done = true;
                Fd::Touch& t = Fd::T();
                t.down = true; t.u = ta.x / 320; t.v = ta.y / 240;
                g_tapUp = g_now + 0.25;
                Log("[emu3ds] the bottom screen touched at %.0f, %.0f\n", ta.x, ta.y);
            }
        if (g_tapUp > 0 && g_now >= g_tapUp) { Fd::T().down = false; g_tapUp = 0; }
        for (HpAt& h : g_testHp)
            if (!h.done && g_now >= h.at)
            {
                h.done = true;
                Fd::MenuState& fm = Fd::M();
                Field3ds::State fs; Field3ds::Raw p;
                bool ok = fm.fieldCfg && !fm.inBattle && Field3ds::Read(fm.fieldCfg, fm.fieldRead, fs) && fs.mon(h.slot, p);
                if (ok)
                {
                    Field3ds::Put16(p.data(), Field3ds::O_HP, (uint16_t)h.hp);
                    std::vector<Field3ds::Write> w;
                    Field3ds::MonWrites(fs, h.slot, p, w);
                    ok = Field3ds::Commit(core.fulldex_write, core.fulldex_read, w);
                }
                Log("[emu3ds] test: party %d HP %d %s\n", h.slot, h.hp, ok ? "set" : "not set");
            }
        Present();
        fpsCount++;
        if (SDL_GetTicks() - fpsAt >= 1000) { g_fpsShown = fpsCount; fpsCount = 0; fpsAt = SDL_GetTicks(); }
        static Uint32 beat = SDL_GetTicks();
        static unsigned frames = 0;
        frames++;
        if (SDL_GetTicks() - beat >= 5000) { Log("[emu3ds] %u frames in %.1f s, %dx%d\n", frames, (SDL_GetTicks() - beat) / 1000.0, g_lastW, g_lastH); beat = SDL_GetTicks(); frames = 0; }

        // (paced to the game's rate)
        next += (Uint64)(frame * freq);
        const Uint64 t = SDL_GetPerformanceCounter();
        if (t < next)
        {
            const double wait = (double)(next - t) / freq;
            if (wait > 0.002) SDL_Delay((Uint32)((wait - 0.0015) * 1000));
            while (SDL_GetPerformanceCounter() < next) {}
        }
        else if (t - next > (Uint64)(freq / 10)) next = t; // (fell well behind: start again from now)
    }

    SDL_GL_MakeCurrent(g_win, g_gl);
    // (closing as asked is not closing on the state just loaded: its note goes, so a quit within two seconds of a load no
    // longer sets that state aside as broken at the next start)
    if (g_guardFrames > 0) { std::error_code ec; fs::remove(fs::u8path(GuardPath()), ec); g_guardFrames = 0; }
    core.unload_game();
    core.deinit();
    SyncSave(id, false);
    BackupSave(g_save);
    if (g_audio) SDL_CloseAudioDevice(g_audio);
    SDL_GL_DeleteContext(g_present);
    SDL_GL_DeleteContext(g_gl);
    SDL_DestroyWindow(g_win);
    SDL_Quit();
    return 0;
}
