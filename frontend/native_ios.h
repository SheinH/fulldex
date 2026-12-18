// FullDex for iPhone and iPad: the DS games played natively (Put On My iPhone, native DS), as Put On This PC
// does on Windows. The player's PC builds the game's code from their own ROM into a framework of this app
// (Frameworks/fulldex-native-black.framework: n3ds_setup.h's NativeFolder names), which the sideloading tool
// signs with the rest. The host that plays it (eidos's, for Black and White: SSR_IOS_DS_KIT) is part of this
// program, and an app can start no other: the game plays here, in a window of its own, and the list comes
// back when it ends. A ROM the framework was not made from plays in the emulator, as before.
// Platinum, HeartGold and SoulSilver (an iPhone's): the framework is the whole game, libntr with it (built on the
// player's PC with the iPhone kit); this program calls its ntr_main, and quitting it from its pause menu ends the app.
// FullDex for Mac (SSR_MAC_NATIVE_DS) the same way: the game's code is a bundle the Mac built from the player's
// ROM (Put On This Mac), ds/native/<name>/<name>.bundle with <name>.roms.txt beside it, played in a window.
// FullDex for Android (SSR_ANDROID_NATIVE_DS) plays Platinum, HeartGold and SoulSilver as an iPhone does: Put On My
// Phone's library (fulldex-native-<game>/<it>.so, beside the ROM), copied into the app's own storage and loaded.
#pragma once
#if defined(SSR_IOS_NATIVE_DS) || defined(SSR_MAC_NATIVE_DS) || defined(SSR_ANDROID_NATIVE_DS)

#include <SDL.h>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>
#if defined(SSR_IOS_NATIVE_DS) || defined(SSR_ANDROID_NATIVE_DS)
#include <cstdlib>
#include <dlfcn.h>
#include <unistd.h>
#endif
#if defined(SSR_IOS_NATIVE_DS)
#include <objc/message.h>
#include <objc/runtime.h>
#endif

#include "launcher.h"
#include "native_firmware.h"

extern "C" int eidos_fulldex_start(void* window, const char* game_lib, const char* dir, const char* rom, const char* save,
                                   const char* lang, const char* log);

#if defined(SSR_IOS_NATIVE_DS) || defined(SSR_ANDROID_NATIVE_BW)
// (the native DS kit's host: FullDex's pause menu for libntr's games; weak, for a kit without it)
extern "C" int fdx_ntr_pause(int, int, const void*, void* (*)(const char*)) __attribute__((weak));
extern "C" int fdx_ntr_setting(const char*) __attribute__((weak));
extern "C" int fdx_fast_lock(int) __attribute__((weak));
extern "C" void fdx_ntr_states(void*, void*) __attribute__((weak));
#endif
namespace NativeIos
{
// (n3ds_setup.h's, which is the PC's: one framework per game, whatever the ROM's language)
inline std::string Folder(const std::string& code)
{
    const std::string c = code.substr(0, 3);
    return c == "IPK" ? "fulldex-native-heartgold" : c == "IPG" ? "fulldex-native-soulsilver" : c == "CPU" ? "fulldex-native-platinum"
         : c == "IRA" ? "fulldex-native-white" : "fulldex-native-black";
}

// The game's library as it can be loaded: on Android a copy in the app's own internal storage (Android loads code
// only from there), elsewhere where it is.
inline std::string LoadPath(const std::string& lib)
{
#ifdef SSR_ANDROID_NATIVE_DS
    std::error_code ec;
    if (const char* in = SDL_AndroidGetInternalStoragePath())
    {
        const std::filesystem::path to = std::filesystem::path(in) / "native" / std::filesystem::path(lib).filename();
        std::filesystem::create_directories(to.parent_path(), ec);
        if (std::filesystem::copy_file(lib, to, std::filesystem::copy_options::overwrite_existing, ec)) return to.string();
    }
#endif
    return lib;
}

// Platinum, HeartGold, SoulSilver: libntr's games, played through ntr_main (an iPhone's)
inline bool Ntr(const std::string& code)
{
    const std::string c = code.substr(0, 3);
    return c == "CPU" || c == "IPK" || c == "IPG";
}

// The ROM's code, as the PC's NativePcFingerprint and the Switch's NativeDsFingerprint: FNV-1a over ARM9, ARM7,
// the overlay tables and every overlay. 0 when it can't be read.
inline uint64_t Fingerprint(const std::string& rom)
{
    FILE* f = fopen(rom.c_str(), "rb");
    if (!f) return 0;
    uint64_t h = 0xcbf29ce484222325ull;
    std::vector<uint8_t> buf;
    auto part = [&](uint32_t off, uint32_t size) {
        if (size > 64u * 1024 * 1024) return false;
        buf.resize(size);
        if (fseeko(f, (off_t)off, SEEK_SET) != 0 || fread(buf.data(), 1, size, f) != size) return false;
        for (uint8_t b : buf) { h ^= b; h *= 0x100000001b3ull; }
        return true;
    };
    uint8_t hd[0x60];
    bool ok = fread(hd, 1, sizeof hd, f) == sizeof hd;
    auto u32 = [&](int o) { return (uint32_t)hd[o] | (uint32_t)hd[o + 1] << 8 | (uint32_t)hd[o + 2] << 16 | (uint32_t)hd[o + 3] << 24; };
    ok = ok && part(u32(0x20), u32(0x2C)) && part(u32(0x30), u32(0x3C));
    const uint32_t fat = ok ? u32(0x48) : 0;
    for (int tab = 0x50; ok && tab <= 0x58; tab += 8)
    {
        const uint32_t o = u32(tab), sz = u32(tab + 4);
        if (!part(o, sz)) { ok = false; break; }
        std::vector<uint8_t> table(buf);
        for (uint32_t i = 0; ok && i + 32 <= sz; i += 32)
        {
            const uint32_t id = table[i + 0x18] | table[i + 0x19] << 8 | table[i + 0x1A] << 16 | (uint32_t)table[i + 0x1B] << 24;
            uint8_t e[8];
            ok = fseeko(f, (off_t)fat + (off_t)id * 8, SEEK_SET) == 0 && fread(e, 1, 8, f) == 8;
            if (!ok) break;
            const uint32_t fs = e[0] | e[1] << 8 | e[2] << 16 | (uint32_t)e[3] << 24, fe = e[4] | e[5] << 8 | e[6] << 16 | (uint32_t)e[7] << 24;
            ok = fe >= fs && part(fs, fe - fs);
        }
    }
    fclose(f);
    return ok ? h : 0;
}

// The game's framework in this app, when it was made from this ROM's code (roms.txt in it, as the PC's
// <program>.roms.txt). "" otherwise.
inline std::string Lib(const std::string& appDir, const Launcher::Game& g)
{
    // (Black and White: eidos's host is the one in this program; an iPhone's Platinum, HeartGold and SoulSilver too:
    // their frameworks hold all of the game. A Mac's run as programs of their own, native_pc_mac.h)
    if (g.platform != Launcher::DS || g.code.size() != 4) return "";
#if defined(SSR_ANDROID_NATIVE_DS) && defined(SSR_ANDROID_NATIVE_BW)
    if (g.code.compare(0, 3, "IRB") && g.code.compare(0, 3, "IRA") && !Ntr(g.code)) return "";
#elif defined(SSR_ANDROID_NATIVE_DS)
    if (!Ntr(g.code)) return "";   // (Black and White: eidos's host not in this FullDex for Android)
#elif defined(SSR_IOS_NATIVE_DS)
    if (g.code.compare(0, 3, "IRB") && g.code.compare(0, 3, "IRA") && !Ntr(g.code)) return "";
#else
    if (g.code.compare(0, 3, "IRB") && g.code.compare(0, 3, "IRA")) return "";
#endif
#if defined(SSR_ANDROID_NATIVE_DS)
    // (Put On My Phone's folder, fulldex-native-<game>, beside the ROM or a folder up, else in FullDex's ds/native)
    const std::string name = Folder(g.code);
    std::string dir = appDir + "/ds/native/" + name;
    const std::filesystem::path rd = std::filesystem::path(g.rom).parent_path();
    for (const std::filesystem::path& d : { rd / name, rd.parent_path() / name })
    {
        std::error_code e2;
        if (std::filesystem::is_regular_file(d / (name + ".so"), e2)) { dir = d.string(); break; }
    }
    const std::string lib = dir + "/" + name + ".so", roms = dir + "/roms.txt";
#elif defined(SSR_MAC_NATIVE_DS)
    const std::string name = Folder(g.code), dir = appDir + "/ds/native/" + name;
    const std::string lib = dir + "/" + name + ".bundle", roms = dir + "/" + name + ".roms.txt";
#else
    (void)appDir;
    char* base = SDL_GetBasePath();
    const std::string name = Folder(g.code), fw = std::string(base ? base : "./") + "Frameworks/" + name + ".framework";
    if (base) SDL_free(base);
    const std::string lib = fw + "/" + name, roms = fw + "/roms.txt";
#endif
    std::error_code ec;
    if (!std::filesystem::is_regular_file(lib, ec)) return "";
    const uint64_t fp = Fingerprint(g.rom);
    fprintf(stderr, "[native] %s: code fingerprint %016llx\n", g.rom.c_str(), (unsigned long long)fp);
    if (!fp) return "";
    if (FILE* rf = fopen(roms.c_str(), "r"))
    {
        char line[128], cc[16];
        unsigned long long v = 0;
        while (fgets(line, sizeof line, rf))
            if (sscanf(line, "%15s %llx", cc, &v) == 2 && v == fp) { fclose(rf); return lib; }
        fclose(rf);
    }
    fprintf(stderr, "[native] %s: %s was made from another ROM: the emulator plays it\n", g.name.c_str(), name.c_str());
    return "";
}

#if defined(SSR_IOS_NATIVE_DS)
// Whether this iPhone or iPad can make the OpenGL ES 3.0 context the native games draw with (an EAGLContext made and
// let go, no window). Not every iOS can (a virtual iPhone with no OpenGL ES): there the game would start with no
// context and stop at its first drawing call, so the emulator plays it instead.
inline bool EsContextAvailable()
{
    Class cls = objc_getClass("EAGLContext");
    if (!cls) return false;
    id o = ((id (*)(Class, SEL))objc_msgSend)(cls, sel_registerName("alloc"));
    if (o) o = ((id (*)(id, SEL, unsigned long))objc_msgSend)(o, sel_registerName("initWithAPI:"), 3ul);   // (kEAGLRenderingAPIOpenGLES3)
    if (!o) return false;
    ((void (*)(id, SEL))objc_msgSend)(o, sel_registerName("release"));
    return true;
}

// ANGLE (OpenGL ES on Metal) in this app's Frameworks: the native games' frameworks draw through it when iOS's own
// OpenGL ES can't make a context (fd_angle.c in the game's framework)
inline bool AngleInApp()
{
    char* base = SDL_GetBasePath();
    if (!base) return false;
    std::error_code ec;
    const bool ok = std::filesystem::is_regular_file(std::string(base) + "Frameworks/libGLESv2.framework/libGLESv2", ec)
                 && std::filesystem::is_regular_file(std::string(base) + "Frameworks/libEGL.framework/libEGL", ec);
    SDL_free(base);
    return ok;
}
#endif

#if defined(SSR_IOS_NATIVE_DS) || defined(SSR_ANDROID_NATIVE_DS)
// An iPhone's (or an Android's) Platinum, HeartGold or SoulSilver: the framework loaded into this program and its ntr_main called, in
// the game's folder (dir: the files beside the framework copied in, its log native.log) with FullDex's ROM, save and
// language, as the PC's FullDex starts the game's program. The game makes its own full-screen window; quitting it
// from its pause menu ends the app (as the Switch's ends the program). false when the framework can't be loaded.
inline bool PlayNtr(const std::string& dir, const std::string& lib, const Launcher::Game& g, const std::string& save, const char* lang)
{
    std::error_code ec;
    const std::filesystem::path fw = std::filesystem::path(lib).parent_path();
    for (const char* f : { "header.bin", "language.csv" })   // (the game's own: new with each framework)
        if (std::filesystem::exists(fw / f, ec))
            std::filesystem::copy_file(fw / f, std::filesystem::path(dir) / f, std::filesystem::copy_options::overwrite_existing, ec);
    if (!std::filesystem::exists(std::filesystem::path(dir) / "firmware.bin", ec) && std::filesystem::exists(fw / "firmware.bin", ec))
        std::filesystem::copy_file(fw / "firmware.bin", std::filesystem::path(dir) / "firmware.bin", ec);   // (then the game's, kept)
    NativeFirmware::Ensure(dir); // (none beside the framework either: the default, native_firmware.h)
    std::string load = lib;
#ifdef SSR_ANDROID_NATIVE_DS
    // (Android loads code only from the app's own internal storage: the library copied there first)
    if (const char* in = SDL_AndroidGetInternalStoragePath())
    {
        const std::filesystem::path to = std::filesystem::path(in) / "native" / std::filesystem::path(lib).filename();
        std::filesystem::create_directories(to.parent_path(), ec);
        if (std::filesystem::copy_file(lib, to, std::filesystem::copy_options::overwrite_existing, ec)) load = to.string();
    }
#endif
    void* h = dlopen(load.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!h) { fprintf(stderr, "[native] %s: could not load %s: %s\n", g.name.c_str(), load.c_str(), dlerror()); return false; }
    auto ntrMain = (int (*)(int, char**))dlsym(h, "ntr_main");
    if (!ntrMain) { fprintf(stderr, "[native] %s: no ntr_main in %s\n", g.name.c_str(), lib.c_str()); dlclose(h); return false; }
    setenv("FULLDEX_ROM", g.rom.c_str(), 1);
    setenv("FULLDEX_SAVE", save.c_str(), 1);
    setenv("FULLDEX_LANG", lang, 1);
    setenv("FULLDEX_TITLE", g.name.c_str(), 1);
#if defined(SSR_IOS_NATIVE_DS) || defined(SSR_ANDROID_NATIVE_BW)
    // FullDex's own pause menu for the game (the native DS kit's host: libntr's sim_gui.cpp takes these addresses,
    // as an Android app's library's names are not seen from the game's)
    if (&fdx_ntr_pause && &fdx_ntr_setting && &fdx_fast_lock)
    {
        char fns[96];
        snprintf(fns, sizeof fns, "%llx,%llx,%llx,%llx", (unsigned long long)(uintptr_t)&fdx_ntr_pause,
                 (unsigned long long)(uintptr_t)&fdx_ntr_setting, (unsigned long long)(uintptr_t)&fdx_fast_lock,
                 (unsigned long long)(uintptr_t)(&fdx_ntr_states ? &fdx_ntr_states : nullptr));
        setenv("FULLDEX_NTR_PAUSE", fns, 1);
    }
#endif
    if (chdir(dir.c_str()) != 0) { fprintf(stderr, "[native] %s: no folder %s\n", g.name.c_str(), dir.c_str()); return false; }
    fprintf(stderr, "[native] %s: playing with %s\n", g.name.c_str(), lib.c_str());
    fflush(stderr);
    freopen((dir + "/native.log").c_str(), "w", stderr);
    setvbuf(stderr, nullptr, _IONBF, 0);   // (as a terminal's: every line in the log at once)
    static char a0[] = "fulldex-native";
    char* argv[] = { a0, nullptr };
    const int code = ntrMain(1, argv);   // (only when the game returns: its pause menu's Quit ends the app)
    fprintf(stderr, "[native] %s ended (%d)\n", g.name.c_str(), code);
    exit(code);
}
#endif

// Plays it in a full-screen window of its own (the list's is closed by then), its folder ds/native/<name> in
// FullDex's (the game data, its profile, native.log), with FullDex's ROM, save and language. false when the
// window can't be made (the emulator plays it then).
inline bool Play(const std::string& appDir, const std::string& lib, const Launcher::Game& g, const std::string& save, const char* lang)
{
    const std::string dir = appDir + "/ds/native/" + Folder(g.code);
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
#if defined(SSR_IOS_NATIVE_DS)
    // (the native games here draw with OpenGL ES: Platinum, HeartGold, SoulSilver, Black and White)
    if (!EsContextAvailable() && !(Ntr(g.code) && AngleInApp()))
    {
        fprintf(stderr, "[native] %s: no OpenGL ES 3.0 on this device: the emulator plays it\n", g.name.c_str());
        return false;
    }
#endif
#if defined(SSR_IOS_NATIVE_DS) || defined(SSR_ANDROID_NATIVE_DS)
    if (Ntr(g.code)) return PlayNtr(dir, lib, g, save, lang);
#endif
#if defined(SSR_ANDROID_NATIVE_DS) && !defined(SSR_ANDROID_NATIVE_BW)
    return false;   // (Black and White: eidos's host is not in this FullDex for Android)
#else
#ifdef SSR_MAC_NATIVE_DS
    // (a Mac: a window as the emulator's, which the green button makes full screen; OpenGL 3.3 core, as the game asks)
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG);
    SDL_Window* w = SDL_CreateWindow(g.name.c_str(), SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 1280, 720,
        SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI | SDL_WINDOW_OPENGL | SDL_WINDOW_SHOWN);
#else
    SDL_Window* w = SDL_CreateWindow(g.name.c_str(), SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, 0, 0,
        SDL_WINDOW_FULLSCREEN_DESKTOP | SDL_WINDOW_ALLOW_HIGHDPI | SDL_WINDOW_OPENGL | SDL_WINDOW_SHOWN);
#endif
    if (!w) { fprintf(stderr, "[native] no window for %s: %s\n", g.name.c_str(), SDL_GetError()); return false; }
    fprintf(stderr, "[native] %s: playing with %s\n", g.name.c_str(), lib.c_str());
    const int code = eidos_fulldex_start(w, LoadPath(lib).c_str(), dir.c_str(), g.rom.c_str(), save.c_str(), lang, (dir + "/native.log").c_str());
    SDL_DestroyWindow(w);
    fprintf(stderr, "[native] %s ended (%d)%s\n", g.name.c_str(), code, code ? ": see ds/native/.../native.log" : "");
    return true;
#endif
}
} // namespace NativeIos

#endif
