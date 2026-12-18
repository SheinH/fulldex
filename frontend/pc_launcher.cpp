#include <chrono>
#include "folders.h"
#include "picture_browser.h"
#include "linux_folder_picker.h"
// The PC all-games program's game list. See pc_launcher.h.
#ifdef SSR_PC_LAUNCHER
#include "pc_launcher.h"

#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <atomic>
#include <map>
#include <set>
#include <filesystem>
#include <memory>
#include <thread>
#include <string>
#include <vector>
#include <sys/stat.h>

#ifdef __APPLE__
#include <SDL.h>
#else
#include <SDL2/SDL.h>
#endif
#ifdef _WIN32
#include <direct.h>
#include <windows.h>
#else
#include <unistd.h>
#endif
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#ifdef __ANDROID__
#include <jni.h>
#endif

// (stb_image's code here, for the list's pictures: only JPEG and PNG.)
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#include "thirdparty/stb_image.h"
#undef STB_IMAGE_IMPLEMENTATION
#include "launcher.h"
static Uint32& SecondInputTicks() { static Uint32 t = 0; return t; }
#include "diagnostics.h" // (REPORT A BUG: the version, the device and the end of game.log)
#include "crash_note.h" // (crash.txt beside game.log when FullDex stops unexpectedly)
#include "n3ds.h" // (Omega Ruby and Alpha Sapphire: listed and started)
#include "native_ios.h" // (FullDex for iPhone: the DS games the player's PC made native, Put On My iPhone)
#include "now_playing.h" // (the music bar on the home screen)
#include "discord_presence.h" // (Discord shows "In the launcher" or the game being played; needs an Application ID)
#include "cloud_autosync.h"
#include "library_history.h"
#include "android_second_screen.h"
#include "ui_lang_sdl.h"
#include "controls.h"
#include "rom_library.h"
#include "direct_rom.h"
#include "grid_scroll.h"
#include "achievements.h"
#include "cover_art.h"
#include "ssr_os.h"
#ifdef SSR_IOS
#include "ios_orient.h"
#include "ios_import.h"
#endif
#include "mobile_orientation.h"
#ifdef SSR_IOS
// The list is drawn inside the screen's safe area (#153): its tabs were under the Dynamic Island.
// Insets in window points; taps are moved by them as they arrive, and the list's own window size
// is the safe area's.
static int g_safeL = 0, g_safeT = 0, g_safeR = 0, g_safeB = 0;
static int SafeAreaFilter(void*, SDL_Event* e)
{
    if (e->type == SDL_MOUSEBUTTONDOWN || e->type == SDL_MOUSEBUTTONUP) { e->button.x -= g_safeL; e->button.y -= g_safeT; }
    else if (e->type == SDL_MOUSEMOTION) { e->motion.x -= g_safeL; e->motion.y -= g_safeT; }
    return 1;
}
static void ListWindowSize(SDL_Window* w, int* ww, int* wh)
{
    SDL_GetWindowSize(w, ww, wh);
    *ww = std::max(1, *ww - g_safeL - g_safeR);
    *wh = std::max(1, *wh - g_safeT - g_safeB);
}
// The list's own keyboard (dialog 3): typed text from a hardware keyboard too, but on iOS no
// system keyboard over it (ios_orient.h, IosHardwareKeyboard).
static void StartListKeyboard() { if (IosHardwareKeyboard()) SDL_StartTextInput(); }
#else
static void ListWindowSize(SDL_Window* w, int* ww, int* wh) { SDL_GetWindowSize(w, ww, wh); }
static void StartListKeyboard() { SDL_StartTextInput(); }
#endif
#if !defined(SSR_PHONE) && !defined(__SWITCH__)
#include "shortcuts.h"
#include "steam_shortcuts.h"
#endif
#ifdef SSR_UPDATER
#include "updater.h"
#endif
#ifdef SSR_GBA
#include "gba_games.h" // Pokemon GBA Widescreen, built in: its GBA games (CMakeLists.txt, SSR_GBA_DIR)
#include "gba_ra.h"    // RetroAchievements for those games, the same account as the DS games
#endif

// How many chunks the program's SoulSilver tables have (none in a build without them).
extern const uint32_t rc_num_chunks;
bool rc_portable_knows(const char code[4]); // (runtime/recomp_api.h)

namespace PcLauncher
{
#ifdef SSR_PC_ART
// The game list's pictures built into the program (pc_art.cpp, made by CMakeLists.txt from the
// builder's SSR_PC_ART folder): the JPEG or PNG for a game code, or null.
const unsigned char* BuiltInArt(const char* code, size_t& size);
#endif
namespace
{
std::vector<std::string> g_args;
std::vector<char*> g_argv;
bool g_canChange = false, g_change = false, g_direct = false; // (g_direct: started for one game, #196)
std::string g_name;
bool g_back = false; // (iOS: QUIT GAME, the list again: BackToList)

bool Exists(const std::string& path)
{
    struct stat st;
    return stat(path.c_str(), &st) == 0;
}

void MakeDir(const std::string& path)
{
#ifdef _WIN32
    _mkdir(path.c_str());
#else
    mkdir(path.c_str(), 0777);
#endif
}

// The program's own folder, without the slash at its end. (On Windows the program is built
// with a manifest that makes the C library's file names UTF-8, so that folders with any
// letters in their names work.)
std::string ProgramDir()
{
    std::string dir = ".";
    if (char* base = SDL_GetBasePath())
    {
        dir = base;
        SDL_free(base);
    }
    while (dir.size() > 1 && (dir.back() == '/' || dir.back() == '\\')) dir.pop_back();
    return dir;
}

// The settings file's fullscreen and window lines, so that the list opens as the game last was.
bool ConfigFullscreen(const std::string& cfg, int& w, int& h)
{
    bool on = true; // (borderless fullscreen unless the settings say otherwise, as the game)
    if (FILE* f = fopen(cfg.c_str(), "r"))
    {
        char line[256];
        while (fgets(line, sizeof line, f))
        {
            if (!strncmp(line, "fullscreen=", 11)) on = line[11] == '1';
            int ww = 0, wh = 0;
            if (sscanf(line, "window=%dx%d", &ww, &wh) == 2 && ww >= 320 && wh >= 240 && ww <= 16384 && wh <= 16384)
            {
                w = ww;
                h = wh;
            }
        }
        fclose(f);
    }
    // (Test: SSR_LIST_SIZE=1280x720 opens in a window of that size, for the test pictures.)
    if (const char* ts = getenv("SSR_LIST_SIZE")) { int tw = 0, th = 0; if (sscanf(ts, "%dx%d", &tw, &th) == 2 && tw >= 320 && th >= 240) { w = tw; h = th; on = false; } }
    return on;
}

// F11 in the list: the game then starts the same way (the settings file says so).

void SetConfigFullscreen(const std::string& cfg, bool on)
{
    std::vector<std::string> lines;
    bool found = false;
    if (FILE* f = fopen(cfg.c_str(), "r"))
    {
        char line[1024];
        while (fgets(line, sizeof line, f))
        {
            std::string l = line;
            if (!strncmp(line, "fullscreen=", 11))
            {
                l = std::string("fullscreen=") + (on ? "1" : "0") + "\n";
                found = true;
            }
            lines.push_back(l);
        }
        fclose(f);
    }
    if (!found) lines.push_back(std::string("fullscreen=") + (on ? "1" : "0") + "\n");
    if (FILE* f = fopen(cfg.c_str(), "w"))
    {
        for (const std::string& l : lines) fputs(l.c_str(), f);
        fclose(f);
    }
}

struct Folders;
void ResolveFolders(Folders& fo, bool atStart);
bool OwnSavesFolder(const Folders& fo);
std::string FoldersShown(const Folders& fo);
std::string SwitchFolders(Folders& fo, const std::vector<Launcher::Game>& games);
std::string& PendingPick();
std::string OwnFolderShown(const Folders& fo, const char* key);
std::string UseOwnFolder(Folders& fo, const std::string& kind, const std::string& dir, const std::vector<Launcher::Game>& games);
std::string PickAnyFolder(SDL_Window* window, const std::string& kind);
struct Folders
{
    std::string dir, roms, saves, funcs, cfg;
    // FOLDERS (folders.h): the save states ("": beside each save), the cheats ("": beside the saves
    // folder), FullDex's own settings files (the saves folder, as before, in the classic layout).
    std::string states, cheats, settings;
    std::string art; // where the list's own pictures are (icons/IREO.jpg ...)
    // Linux AppImage: the folder the AppImage itself is in. ROMs put there, or in a roms folder
    // beside it (as the download's own folder is used on Windows), are found too (#150).
    std::string besideApp;
    // MORE ROM FOLDERS (settings.cfg more_roms, separated by |): looked in as the roms folder is.
    std::vector<std::string> moreRoms;
};

#ifdef __ANDROID__
// The Android app's activity (tools/android/allgames/.../GameActivity.java): its static
// methods, called through JNI.
jclass ActivityClass(JNIEnv* env)
{
    jobject activity = (jobject)SDL_AndroidGetActivity();
    if (!activity) return nullptr;
    jclass c = env->GetObjectClass(activity);
    env->DeleteLocalRef(activity);
    return c;
}

template <class F>
void CallActivity(const char* method, const char* signature, F call)
{
    JNIEnv* env = (JNIEnv*)SDL_AndroidGetJNIEnv();
    if (!env) return;
    jclass c = ActivityClass(env);
    if (!c) return;
    jmethodID m = env->GetStaticMethodID(c, method, signature);
    if (m) call(env, c, m);
    if (env->ExceptionCheck())
    {
        env->ExceptionDescribe();
        env->ExceptionClear();
    }
    env->DeleteLocalRef(c);
}

std::string JavaString(const char* method)
{
    std::string out;
    CallActivity(method, "()Ljava/lang/String;", [&](JNIEnv* env, jclass c, jmethodID m) {
        if (jstring str = (jstring)env->CallStaticObjectMethod(c, m))
        {
            const char* utf = env->GetStringUTFChars(str, nullptr);
            if (utf) out = utf;
            env->ReleaseStringUTFChars(str, utf);
            env->DeleteLocalRef(str);
        }
    });
    return out;
}

bool JavaBool(const char* method)
{
    bool out = false;
    CallActivity(method, "()Z", [&](JNIEnv* env, jclass c, jmethodID m) { out = env->CallStaticBooleanMethod(c, m); });
    return out;
}

void JavaVoid(const char* method)
{
    CallActivity(method, "()V", [&](JNIEnv* env, jclass c, jmethodID m) { env->CallStaticVoidMethod(c, m); });
}

void JavaBoolArg(const char* method, bool value)
{
    CallActivity(method, "(Z)V", [&](JNIEnv* env, jclass c, jmethodID m) { env->CallStaticVoidMethod(c, m, value ? JNI_TRUE : JNI_FALSE); });
}

void JavaStringArg(const char* method, const std::string& value)
{
    CallActivity(method, "(Ljava/lang/String;)V", [&](JNIEnv* env, jclass c, jmethodID m) {
        jstring s = env->NewStringUTF(value.c_str());
        env->CallStaticVoidMethod(c, m, s);
        env->DeleteLocalRef(s);
    });
}

// Native English Emerald, Put On My Phone's code (N3ds::EmeraldPhoneCode): GameActivity.emeraldPlay copies it
// in and starts the game's own screen, the list behind it. The save is the one the emulator uses.
static void EmeraldPhonePlay(const Launcher::Game& g, const std::string& save)
{
    JavaStringArg("emeraldPlay", N3ds::EmeraldPhoneCode() + "\n" + save + "\n" + g.rom + "\n" + N3ds::MenuLanguage() + "\n" + Launcher::TitleCase(g.name));
}

// The game folder of a 3DS game whose first Play is copying it in: it starts when that is done.
std::string& N3dsAutoPlay() { static std::string folder; return folder; }
// (Android: what to do once a game's copy into the app is done: "build:<its folder>" builds it on the phone.)
std::string& N3dsAfterAdd() { static std::string a; return a; }

bool JavaBoolStringArg(const char* method, const std::string& value)
{
    bool out = false;
    CallActivity(method, "(Ljava/lang/String;)Z", [&](JNIEnv* env, jclass c, jmethodID m) {
        jstring s = env->NewStringUTF(value.c_str());
        out = env->CallStaticBooleanMethod(c, m, s);
        env->DeleteLocalRef(s);
    });
    return out;
}
// (A static method taking a string and giving one, or giving nothing.)
std::string JavaStringStringArg(const char* method, const std::string& value)
{
    std::string out;
    CallActivity(method, "(Ljava/lang/String;)Ljava/lang/String;", [&](JNIEnv* env, jclass c, jmethodID m) {
        jstring s = env->NewStringUTF(value.c_str());
        jstring res = (jstring)env->CallStaticObjectMethod(c, m, s);
        env->DeleteLocalRef(s);
        if (res) { if (const char* t = env->GetStringUTFChars(res, nullptr)) { out = t; env->ReleaseStringUTFChars(res, t); } env->DeleteLocalRef(res); }
    });
    return out;
}
void JavaVoidStringArg(const char* method, const std::string& value)
{
    CallActivity(method, "(Ljava/lang/String;)V", [&](JNIEnv* env, jclass c, jmethodID m) {
        jstring s = env->NewStringUTF(value.c_str());
        env->CallStaticVoidMethod(c, m, s);
        env->DeleteLocalRef(s);
    });
}

// The ROM folder the player chose (GameActivity.romFolder), with the saves in a folder inside
// it; until one is chosen, the app's own folder.
void SetRomFolder(Folders& fo)
{
    fo.roms = JavaString("romFolder");
    fo.saves = Launcher::ConfigValue(fo.cfg, "saves_folder");
    if (fo.saves.empty()) fo.saves = (fo.roms.empty() ? fo.dir : fo.roms) + "/saves";
    fo.art = fo.roms.empty() ? fo.dir : fo.roms;
}

// The function tables, packed in the APK (assets/funcs), copied out to the app's folder for
// the emulator, which reads them by file name.
void ExtractFuncs(const Folders& fo)
{
    std::vector<const char*> codes = { "IREO", "IRDO", "IRBO", "IRAO", "CPUE", "ADAE", "IRAS", "CPUS", "ADAS", "APAE", "APAF", "APAS", "APAD", "ADAD", "ADAI", "IREF", "IRDF", "CPUF", "IRBF", "IRAF", "IRBS", "IRES", "IRDS" };
    for (const auto& p : RegionalProfiles::profiles) if (p.functions) codes.push_back(p.code);
    for (const char* code : codes)
    {
        SDL_RWops* rw = SDL_RWFromFile((std::string("funcs/") + code + ".txt").c_str(), "rb");
        if (!rw) continue;
        std::string data;
        char buf[65536];
        size_t n;
        while ((n = SDL_RWread(rw, buf, 1, sizeof buf)) > 0) data.append(buf, n);
        SDL_RWclose(rw);
        const std::string out = fo.funcs + "/" + code + ".txt";
        struct stat st;
        if (stat(out.c_str(), &st) == 0 && (size_t)st.st_size == data.size()) continue;
        if (FILE* f = fopen(out.c_str(), "wb"))
        {
            fwrite(data.data(), 1, data.size(), f);
            fclose(f);
        }
    }
}
#endif

#if defined(SSR_N3DS_PC) || defined(SSR_N3DS_IOS)
std::string& N3dsPrepRom() { static std::string rom; return rom; } // (the game being prepared, for the card and the start)
// (More 3DS games chosen while one is being built (Discord: set them all up at once): built one after the other, each
// when the one before is done; then the list says they are ready, and none starts by itself.)
std::vector<std::string>& N3dsQueue() { static std::vector<std::string> q; return q; }
bool& N3dsQueued() { static bool b = false; return b; }
#endif

// Whether this program plays a game: SoulSilver and HeartGold need the program's own tables,
// the others their function table in data/funcs.
bool Playable(const Folders& fo, const Launcher::Game& g)
{
    if (g.platform == Launcher::GBA) return true; // (any GBA game plays, with widescreen or without)
    if (g.platform == Launcher::N3DS) return g.known && !g.comingSoon; // (n3ds.h: listed only where it plays)
    if (!g.known || !g.problem.empty() || g.encryptedDump) return false;
    if (IsGame(g.code, "IPGE") || IsGame(g.code, "IPKE")) return rc_num_chunks > 0 && rc_portable_knows(g.code.c_str());
    return Exists(fo.funcs + "/" + FuncsCode(g.code) + ".txt");
}

std::string PrepareLaunch(const Launcher::Game& game)
{
    FILE* rom = fopen(game.rom.c_str(), "rb");
    if (!rom) return "ROM IS MISSING OR CANNOT BE READ";
    fclose(rom);
    if (game.saveName.empty()) return "THIS GAME HAS NO SAVE FILE NAME";
    std::error_code ec;
    std::filesystem::create_directories(game.folder, ec);
    if (ec) return "CANNOT CREATE THE SAVES FOLDER";
    const std::string save = game.folder + "/" + game.saveName;
    // (One folder per game: a game not saved yet has its folder made here, saves/<game>/, before the checks.)
    std::filesystem::create_directories(std::filesystem::path(save).parent_path(), ec);
    if (ec) return "CANNOT CREATE THE SAVES FOLDER";
    if (std::filesystem::exists(save, ec))
    {
        const std::string backup = save + ".prelaunch.bak";
        std::filesystem::copy_file(save, backup + ".tmp", std::filesystem::copy_options::overwrite_existing, ec);
        if (!ec) std::filesystem::rename(backup + ".tmp", backup, ec);
        if (ec) return "CANNOT BACK UP SAVE: CHECK FREE SPACE AND ACCESS";
    }
    const std::string probe = save + ".write-check";
    // Not "wbx": the Windows C runtime rejects the "x" flag, which blocked every launch there.
    remove(probe.c_str());
    FILE* f = fopen(probe.c_str(), "wb");
    if (!f) return "SAVES FOLDER IS NOT WRITABLE";
    const bool ok = fclose(f) == 0;
    remove(probe.c_str());
    return ok ? "" : "CANNOT WRITE IN THE SAVES FOLDER";
}

bool EndsWithCi(const std::string& name, const char* ext)
{
    const size_t n = std::strlen(ext);
    if (name.size() < n) return false;
    for (size_t i = 0; i < n; i++)
        if (std::tolower((unsigned char)name[name.size() - n + i]) != std::tolower((unsigned char)ext[i]))
            return false;
    return true;
}

// A GBA ROM or Ultra Violet's patch, whatever the letter case of the extension.
bool IsGbaRomName(const std::string& name)
{
    const std::string base = name.substr(name.find_last_of("/\\") + 1);
    return EndsWithCi(base, ".gba") || EndsWithCi(base, ".agb") || EndsWithCi(base, ".ips") || EndsWithCi(base, ".gb") || EndsWithCi(base, ".gbc");
}

bool SameContents(const std::filesystem::path& a, const std::filesystem::path& b)
{
    std::error_code ec;
    if (std::filesystem::file_size(a, ec) != std::filesystem::file_size(b, ec) || ec) return false;
    FILE* fa = fopen(a.string().c_str(), "rb");
    FILE* fb = fopen(b.string().c_str(), "rb");
    bool same = fa && fb;
    char x[4096], y[4096];
    while (same)
    {
        const size_t n = fread(x, 1, sizeof x, fa);
        if (fread(y, 1, n, fb) != n || memcmp(x, y, n)) same = false;
        else if (n == 0) break;
    }
    if (fa && ferror(fa)) same = false;
    if (fb && ferror(fb)) same = false;
    if (fa) fclose(fa);
    if (fb) fclose(fb);
    return same;
}

// Copies a ROM or save into the app. Different ROMs sharing a filename are never overwritten;
// an explicitly imported save is backed up before replacement.
bool ImportFile(const Folders& fo, const std::string& path)
{
    std::string from = path;
    if (from.compare(0, 7, "file://") == 0)
    {
        // A URI: its %20 and the like are the characters themselves.
        std::string plain;
        for (size_t i = 7; i < from.size(); i++)
        {
            if (from[i] == '%' && i + 2 < from.size() && isxdigit((unsigned char)from[i + 1]) && isxdigit((unsigned char)from[i + 2]))
            {
                plain += (char)std::stoi(from.substr(i + 1, 2), nullptr, 16);
                i += 2;
            }
            else plain += from[i];
        }
        from = plain;
    }
    const std::string base = from.substr(from.find_last_of("/\\") + 1);
    if (base.empty() || base[0] == '.') return false;
    std::string destDir;
    if (EndsWithCi(base, ".zip"))
    {
        // (A FullDex theme, opened with FullDex or chosen in Add ROMs: to the themes, not the ROMs.)
        std::map<std::string, std::vector<unsigned char>> files;
        if (ThemePack::ZipRead(from, files, 48u << 20, "theme.txt") && files.count("theme.txt")) return Launcher::ThemeImport(from);
    }
    if (Launcher::EndsWithNds(base) || IsGbaRomName(base) || EndsWithCi(base, ".zip")) destDir = fo.roms; // (a zip: the list unpacks its ROMs)
    else if (EndsWithCi(base, ".sav")) destDir = fo.saves;
    else return false;
    MakeDir(destDir);
    const std::filesystem::path src(from), dst = std::filesystem::path(destDir) / base;
    std::error_code ec;
    if (std::filesystem::exists(src, ec) && std::filesystem::exists(dst, ec) && std::filesystem::equivalent(src, dst, ec))
        return true;
    if (!EndsWithCi(base, ".sav") && std::filesystem::exists(dst, ec))
    {
        if (SameContents(src, dst)) return true;
        fprintf(stderr, "[launcher] not imported: %s already names a different ROM; rename the incoming file or choose its folder\n", dst.string().c_str());
        return false;
    }
    // A save already there is the player's progress: keep it beside the new one.
    if (EndsWithCi(base, ".sav") && std::filesystem::exists(dst, ec) && !SameContents(src, dst))
    {
        std::filesystem::copy_file(dst, dst.string() + ".before-import.bak", std::filesystem::copy_options::overwrite_existing, ec);
        if (ec)
        {
            fprintf(stderr, "[launcher] could not back up %s: %s\n", dst.string().c_str(), ec.message().c_str());
            return false;
        }
    }
    std::filesystem::copy_file(src, dst, std::filesystem::copy_options::overwrite_existing, ec);
    if (ec)
    {
        fprintf(stderr, "[launcher] could not import %s: %s\n", from.c_str(), ec.message().c_str());
        return false;
    }
    fprintf(stderr, "[launcher] imported %s\n", dst.string().c_str());
    return true;
}

// iOS puts a ROM opened from the Files app in Documents/Inbox, and may delete that folder
// later. Move those files into roms and saves, where the list keeps looking.
void TakeInbox(const Folders& fo)
{
    const std::string inbox = fo.dir + "/Inbox";
    DIR* d = opendir(inbox.c_str());
    if (!d) return;
    std::vector<std::string> names;
    while (dirent* e = readdir(d)) names.push_back(e->d_name);
    closedir(d);
    for (const std::string& n : names)
    {
        const std::string from = inbox + "/" + n;
        struct stat st;
        if (stat(from.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) continue;
        if (ImportFile(fo, from)) remove(from.c_str());
    }
}

// Where the ROM hacks made from patch files go: hacks/ in the program's folder (not saves/, which
// cloud saves copy, nor the ROM folder, which a phone may not let it write in).
std::string HacksFolder(const Folders& fo)
{
    return (fo.dir.empty() ? std::string(".") : fo.dir) + "/hacks";
}

// AppImage only: the folder the AppImage is in and a roms folder there (the ones that exist).
std::vector<std::string> BesideAppFolders(const Folders& fo)
{
    std::vector<std::string> out;
    if (fo.besideApp.empty()) return out;
    std::error_code ec;
    for (const std::string& d : {fo.besideApp + "/roms", fo.besideApp + "/ROMs", fo.besideApp})
        if (std::filesystem::is_directory(std::filesystem::u8path(d), ec) &&
            std::find(out.begin(), out.end(), d) == out.end())
            out.push_back(d);
    return out;
}

// Lightweight directory mtime stamp used to gate periodic 5-second ROM rescans.
uint64_t RomFoldersStamp(const Folders& fo)
{
    namespace fs = std::filesystem;
    std::error_code ec;
    uint64_t h = 0xcbf29ce484222325ull;
    auto mixBytes = [&](const void* data, size_t len) {
        const auto* p = static_cast<const uint8_t*>(data);
        for (size_t i = 0; i < len; i++) { h ^= p[i]; h *= 0x100000001b3ull; }
    };
    auto mixU64 = [&](uint64_t v) { mixBytes(&v, sizeof v); };
    auto mixDir = [&](const std::string& dir, bool walkChildren) {
        if (dir.empty()) return;
        const fs::path p = fs::u8path(dir);
        mixBytes(dir.data(), dir.size());
        const auto t = fs::last_write_time(p, ec);
        if (ec) { ec.clear(); mixU64(0); return; }
        mixU64((uint64_t)t.time_since_epoch().count());
        if (!walkChildren) return;
        std::vector<std::pair<std::string, uint64_t>> subs;
        for (const auto& entry : fs::directory_iterator(p, ec))
        {
            if (ec) break;
            std::error_code ec2;
            if (!entry.is_directory(ec2)) continue;
            const auto st = fs::last_write_time(entry.path(), ec2);
            subs.push_back({ entry.path().filename().u8string(), ec2 ? 0ull : (uint64_t)st.time_since_epoch().count() });
        }
        ec.clear();
        std::sort(subs.begin(), subs.end());
        for (const auto& s : subs) { mixBytes(s.first.data(), s.first.size()); mixU64(s.second); }
    };
    mixDir(fo.roms, true);
    mixDir(fo.saves, false);
    if (fo.art != fo.roms) mixDir(fo.art, false);
    for (const std::string& d : fo.moreRoms) mixDir(d, true);
    for (const std::string& d : BesideAppFolders(fo)) mixDir(d, false);
    return h;
}

// The ROMs in the roms folder (and any left beside the program), their saves in saves/.
std::vector<Launcher::Game> FindGames(const Folders& fo, std::map<std::string, std::vector<uint32_t>>& artCache)
{
    static std::map<std::string, Launcher::Game::SharedArt> sharedArtCache;
    if (artCache.empty()) sharedArtCache.clear();
    std::vector<Launcher::Game> games;
    std::set<std::string> seen;
    // (Each DS ROM checked against the clean releases, in the background the first time: a hack
    // gets a save of its own. romhacks.h)
    Launcher::BeginScan(fo.settings);
    // A picture of the player's own (icons/IREO.jpg, or Black 2.jpg beside Black 2.nds), read once.
    auto artFor = [&](Launcher::Game& g) {
        const std::string cacheKey = fo.art + "|" + g.rom;
        auto it = sharedArtCache.find(cacheKey);
        if (it == sharedArtCache.end())
        {
            Launcher::FindArt(g, fo.art);
#ifdef SSR_PC_ART
            // Without one, the picture built into the program (SSR_PC_ART), if any (a hack: its game's).
            size_t size = 0;
            if (g.art.empty())
                if (const unsigned char* data = BuiltInArt(g.code.c_str(), size)) Launcher::LoadArt(data, size, g.art);
#endif
            it = sharedArtCache.emplace(cacheKey, g.art).first;
        }
        g.art = it->second;
    };
    // (Walked once: the GBA pass below uses the same folders.)
    std::vector<std::string> libraryDirs = RomLibrary::Folders(fo.roms, HacksFolder(fo));
    for (const std::string& more : fo.moreRoms)
        for (const std::string& f : RomLibrary::Folders(more, HacksFolder(fo)))
            if (std::find(libraryDirs.begin(), libraryDirs.end(), f) == libraryDirs.end()) libraryDirs.push_back(f);
    // (ROMs kept in .zip files: each unpacked beside its zip once, then listed as any other. A zip that
    // could not be is tried again only after a restart.)
    {
        static std::set<std::string> zipsTried;
        std::error_code zec;
        const std::string doneFile = (std::filesystem::u8path(fo.cfg).parent_path() / "zips-unpacked.txt").u8string();
        std::set<std::string> zipsDone;
        if (FILE* df = fopen(doneFile.c_str(), "rb"))
        {
            char line[4096];
            while (fgets(line, sizeof line, df))
            {
                std::string l = line;
                while (!l.empty() && (l.back() == '\n' || l.back() == '\r')) l.pop_back();
                if (!l.empty()) zipsDone.insert(l);
            }
            fclose(df);
        }
        for (const std::string& d : libraryDirs)
            for (const auto& e : std::filesystem::directory_iterator(std::filesystem::u8path(d), std::filesystem::directory_options::skip_permission_denied, zec))
            {
                std::string n = e.path().filename().u8string(), low = n;
                for (char& c : low) c = (char)std::tolower((unsigned char)c);
                if (low.size() < 5 || low.compare(low.size() - 4, 4, ".zip") != 0) continue;
                const std::string zp = e.path().u8string();
                if (!zipsTried.insert(zp).second) continue;
                // (Once ever: a zip whose ROMs were all unpacked is noted with its size beside the settings, so a
                // ROM the player deletes from the list stays deleted while the zip is kept.)
                std::error_code sec;
                const std::string mark = zp + "\t" + std::to_string((unsigned long long)std::filesystem::file_size(std::filesystem::u8path(zp), sec));
                if (!zipsDone.count(mark))
                {
                std::string made, why;
                if (ThemePack::ZipRomUnpack(zp, made, why)) fprintf(stderr, "[launcher] zip %s: %s%s%s\n", n.c_str(), made.c_str(), why.empty() ? "" : "; not all: ", why.c_str());
                else if (why != "no .nds or .gba in it") fprintf(stderr, "[launcher] zip %s: not unpacked: %s\n", n.c_str(), why.c_str());
                if (why.empty() || why == "no .nds or .gba in it")
                {
                    zipsDone.insert(mark);
                    if (FILE* df = fopen(doneFile.c_str(), "ab")) { fprintf(df, "%s\n", mark.c_str()); fclose(df); }
                }
                }
            }
    }
    std::vector<std::string> romDirs = libraryDirs;
    if (std::find(romDirs.begin(), romDirs.end(), fo.dir) == romDirs.end()) romDirs.push_back(fo.dir);
    // (AppImage: the ROMs beside it and in a roms folder beside it, #150.)
    for (const std::string& extra : BesideAppFolders(fo))
        if (std::find(romDirs.begin(), romDirs.end(), extra) == romDirs.end()) romDirs.push_back(extra);
    for (const std::string& dir : romDirs)
    {
        if (dir.empty()) continue;
        DIR* d = opendir(dir.c_str());
        if (!d) continue;
        std::vector<std::string> names;
        while (dirent* e = readdir(d))
            if (Launcher::EndsWithNds(e->d_name)) names.push_back(e->d_name);
        closedir(d);
        std::sort(names.begin(), names.end());
        for (const std::string& n : names)
        {
            std::error_code canonicalError;
            const std::string canonical = std::filesystem::weakly_canonical(dir + "/" + n, canonicalError).string();
            if (canonicalError || !seen.insert(canonical).second) continue;
            Launcher::Game g;
            if (!Launcher::ReadGame(dir + "/" + n, fo.saves, g)) continue;
            artFor(g);
            games.push_back(std::move(g));
        }
    }
    // ROM hacks as patch files (.xdelta, .bps, .ups) beside the ROMs: each made once into hacks/.
    {
        const size_t before = games.size();
        Launcher::AddPatchedHacks(romDirs, HacksFolder(fo), fo.saves, games, false);
        for (size_t i = before; i < games.size(); i++) artFor(games[i]);
        Launcher::SplitSharedSaves(games, [&fo](const Launcher::Game&, const std::string& name) { return fo.saves + "/" + name; });
        Launcher::AdoptHackSaves(games, [&fo](const Launcher::Game&, const std::string& name) { return fo.saves + "/" + name; });
    }
    Launcher::EndScan();
#ifdef SSR_GBA
    // The GBA games in the roms folder (saves in saves/: emerald.sav ...), in a GBA folder inside
    // it, and loose in the app folder. On iPhone the Files app shows that folder, and a ROM
    // opened from Files arrives in Inbox; TakeInbox moves those into roms.
    TakeInbox(fo);
    const size_t ds = games.size();
    GbaGames::AddWithGbaFolder(fo.roms, fo.saves, games, artCache);
    for (const std::string& sub : libraryDirs)
    {
        if (sub == fo.roms) continue;
        const auto path = std::filesystem::u8path(sub);
        std::string leaf = path.filename().u8string();
        for (char& c : leaf) c = (char)std::tolower((unsigned char)c);
        if (path.parent_path() == std::filesystem::u8path(fo.roms) && leaf == "gba") continue;
        GbaGames::Add(sub, fo.saves, games, artCache);
    }
    if (!fo.dir.empty() && fo.dir != fo.roms) GbaGames::AddWithGbaFolder(fo.dir, fo.saves, games, artCache);
    for (const std::string& extra : BesideAppFolders(fo))
        if (extra != fo.roms && extra != fo.dir) GbaGames::AddWithGbaFolder(extra, fo.saves, games, artCache);
    {
        std::set<std::string> seenRom;
        std::vector<Launcher::Game> gba;
        for (size_t i = ds; i < games.size(); i++)
        {
            std::error_code ec;
            const std::string key = std::filesystem::weakly_canonical(games[i].rom, ec).string();
            if (!seenRom.insert(ec ? games[i].rom : key).second) continue;
            gba.push_back(std::move(games[i]));
        }
        games.resize(ds);
        for (auto& g : gba) games.push_back(std::move(g));
    }
    static size_t gbaSeen = (size_t)-1; // (said when the number changes: the folder is looked at again while the list is open)
    if (games.size() - ds != gbaSeen)
    {
        gbaSeen = games.size() - ds;
        if (!fo.dir.empty() && fo.dir != fo.roms)
            fprintf(stderr, "[launcher] GBA games: %zu in %s and %s\n", gbaSeen, fo.roms.c_str(), fo.dir.c_str());
        else
            fprintf(stderr, "[launcher] GBA games: %zu in %s\n", gbaSeen, fo.roms.c_str());
    }
#endif
#if defined(SSR_N3DS_PC) || defined(SSR_N3DS_IOS)
    // Omega Ruby and Alpha Sapphire: a dump (.3ds) with the ROMs, played by the 3ds folder's program.
    N3ds::AddPc(romDirs, fo.dir, games);
    for (Launcher::Game& g : games)
        if (g.platform == Launcher::N3DS) g.built = N3ds::Prepared(g);
#elif defined(__ANDROID__)
    // (Android: with the Omega Ruby kit in the app, its own folder and the ROM folders.)
    if (JavaBool("threeDsAvailable")) N3ds::AddAndroid(romDirs, fo.dir, games);
    N3ds::FindEmeraldPhoneCode(romDirs); // (native Emerald, Put On My Phone)
    for (Launcher::Game& g : games)
        if (g.platform == Launcher::N3DS) g.built = JavaBoolStringArg("threeDsBuilt", N3ds::IdOf(g));
#endif
    // (Their saves: the copy in the saves folder and the game's own kept the same, n3ds.h.)
    for (Launcher::Game& g : games)
        if (g.platform == Launcher::N3DS)
        {
            g.saveName = N3ds::SaveName(g); // (a ROM hack: its own, hack-....sav)
            N3ds::SyncSave(g, fo.saves + "/" + g.saveName);
            g.hasSave = N3ds::IsFile(fo.saves + "/" + g.saveName);
        }
    Launcher::AddComingSoon(games);
    Launcher::ShowMissingGames() = Launcher::ConfigValue(fo.cfg, "list_show_missing") == "1"; // (read here: the first list is made before the list's look is)
    N3ds::DropPlaceholders(games);
    Launcher::AddMissingDs(games);
    for (Launcher::Game& g : games)
    {
        // (Games on their way, and the 3DS games: their art by their code, as for any game when the
        // player has one, else the box art built into the program.)
        if (!g.comingSoon && g.platform != Launcher::N3DS) continue;
        const std::string cacheKey = fo.art + "|coming-soon:" + g.code;
        auto it = sharedArtCache.find(cacheKey);
        if (it == sharedArtCache.end())
        {
            Launcher::FindArt(g, fo.art);
#ifdef SSR_PC_ART
            size_t size = 0;
            if (g.art.empty())
                if (const unsigned char* data = BuiltInArt(g.code.c_str(), size)) Launcher::LoadArt(data, size, g.art);
#endif
            it = sharedArtCache.emplace(cacheKey, g.art).first;
        }
        g.art = it->second;
    }
    Launcher::Sort(games);
    return games;
}

void OpenFolder(const std::string& path)
{
#ifdef SSR_IOS
    // (iOS: the Files app, opened at the folder; the app's folder shows there as On My iPhone >
    // Pokémon Fulldex, the app's name.)
    std::string url = "shareddocuments://";
#else
    std::string url = "file://";
#endif
    if (path.empty() || path[0] != '/') url += "/"; // (C:/... on Windows)
    // (Escaped as a URL: a Mac opens none with a space in it, as in "Application Support".)
    static const char hex[] = "0123456789ABCDEF";
    for (char ch : path)
    {
        const unsigned char c = (unsigned char)(ch == '\\' ? '/' : ch);
        if (isalnum(c) || strchr("/-._~:", c) || c >= 0x80) url += (char)c;
        else { url += '%'; url += hex[c >> 4]; url += hex[c & 15]; }
    }
#if SDL_VERSION_ATLEAST(2, 0, 14)
    if (SDL_OpenURL(url.c_str()) != 0) fprintf(stderr, "[launcher] could not open %s: %s\n", url.c_str(), SDL_GetError());
#endif
}

// The list in its own window until a game is chosen: its index in games (which is updated as
// ROMs come and go), or -1 when the window is closed.
#ifdef _WIN32
#include <commdlg.h>
#include <SDL2/SDL_syswm.h>
// Change Picture's Import A Picture on Windows: the system's own file picker (comdlg32, loaded when
// it is needed, so the program links nothing more), over the launcher's window. Empty: none chosen.
static std::string PickPictureFile(SDL_Window* window)
{
    typedef BOOL(WINAPI * OpenFn)(LPOPENFILENAMEW);
    static HMODULE dll = LoadLibraryW(L"comdlg32.dll");
    OpenFn open = dll ? (OpenFn)GetProcAddress(dll, "GetOpenFileNameW") : nullptr;
    if (!open) return std::string();
    wchar_t file[1024] = L"";
    OPENFILENAMEW o = {};
    o.lStructSize = sizeof o;
    SDL_SysWMinfo info;
    SDL_VERSION(&info.version);
    if (SDL_GetWindowWMInfo(window, &info)) o.hwndOwner = info.info.win.window;
    o.lpstrFilter = L"Pictures (PNG, JPG)\0*.png;*.jpg;*.jpeg\0\0";
    o.lpstrFile = file;
    o.nMaxFile = 1024;
    o.lpstrTitle = L"Choose a picture for the game";
    o.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!open(&o)) return std::string();
    const int n = WideCharToMultiByte(CP_UTF8, 0, file, -1, nullptr, 0, nullptr, nullptr);
    std::string out(n > 0 ? n : 1, '\0');
    WideCharToMultiByte(CP_UTF8, 0, file, -1, &out[0], n, nullptr, nullptr);
    if (!out.empty() && out.back() == '\0') out.pop_back();
    return out;
}
#endif

#ifdef _WIN32
// My Themes' Import A Theme on Windows: the system's file picker for a .zip.
static std::string PickZipFile(SDL_Window* window)
{
    typedef BOOL(WINAPI * OpenFn)(LPOPENFILENAMEW);
    static HMODULE dll = LoadLibraryW(L"comdlg32.dll");
    OpenFn open = dll ? (OpenFn)GetProcAddress(dll, "GetOpenFileNameW") : nullptr;
    if (!open) return std::string();
    wchar_t file[1024] = L"";
    OPENFILENAMEW o = {};
    o.lStructSize = sizeof o;
    SDL_SysWMinfo info;
    SDL_VERSION(&info.version);
    if (SDL_GetWindowWMInfo(window, &info)) o.hwndOwner = info.info.win.window;
    o.lpstrFilter = L"Fulldex themes (ZIP)\0*.zip\0\0";
    o.lpstrFile = file;
    o.nMaxFile = 1024;
    o.lpstrTitle = L"Choose a Fulldex theme";
    o.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!open(&o)) return std::string();
    const int n = WideCharToMultiByte(CP_UTF8, 0, file, -1, nullptr, 0, nullptr, nullptr);
    std::string out(n > 0 ? n : 1, '\0');
    WideCharToMultiByte(CP_UTF8, 0, file, -1, &out[0], n, nullptr, nullptr);
    if (!out.empty() && out.back() == '\0') out.pop_back();
    return out;
}
#endif

#ifdef _WIN32
// Manage Saves' Import Save on Windows: the system's file picker for a save.
static std::string PickSaveFile(SDL_Window* window)
{
    typedef BOOL(WINAPI * OpenFn)(LPOPENFILENAMEW);
    static HMODULE dll = LoadLibraryW(L"comdlg32.dll");
    OpenFn open = dll ? (OpenFn)GetProcAddress(dll, "GetOpenFileNameW") : nullptr;
    if (!open) return std::string();
    wchar_t file[1024] = L"";
    OPENFILENAMEW o = {};
    o.lStructSize = sizeof o;
    SDL_SysWMinfo info;
    SDL_VERSION(&info.version);
    if (SDL_GetWindowWMInfo(window, &info)) o.hwndOwner = info.info.win.window;
    o.lpstrFilter = L"Saves (SAV, DSV)\0*.sav;*.dsv\0All files\0*.*\0\0";
    o.lpstrFile = file;
    o.nMaxFile = 1024;
    o.lpstrTitle = L"Choose a save to import";
    o.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!open(&o)) return std::string();
    const int n = WideCharToMultiByte(CP_UTF8, 0, file, -1, nullptr, 0, nullptr, nullptr);
    std::string out(n > 0 ? n : 1, '\0');
    WideCharToMultiByte(CP_UTF8, 0, file, -1, &out[0], n, nullptr, nullptr);
    if (!out.empty() && out.back() == '\0') out.pop_back();
    return out;
}
#endif

#ifdef _WIN32
// SAVES FOLDER on Windows: the system's folder picker.
#include <shlobj.h>
static std::string PickFolder(SDL_Window* window, const wchar_t* title = L"Choose the folder for your saves (they are copied there)")
{
    typedef PIDLIST_ABSOLUTE(WINAPI * BrowseFn)(LPBROWSEINFOW);
    typedef BOOL(WINAPI * PathFn)(PCIDLIST_ABSOLUTE, LPWSTR);
    typedef HRESULT(WINAPI * InitFn)(LPVOID, DWORD);
    typedef void(WINAPI * FreeFn)(LPVOID);
    static HMODULE shell = LoadLibraryW(L"shell32.dll"), ole = LoadLibraryW(L"ole32.dll");
    BrowseFn browse = shell ? (BrowseFn)GetProcAddress(shell, "SHBrowseForFolderW") : nullptr;
    PathFn path = shell ? (PathFn)GetProcAddress(shell, "SHGetPathFromIDListW") : nullptr;
    InitFn init = ole ? (InitFn)GetProcAddress(ole, "CoInitializeEx") : nullptr;
    FreeFn freeMem = ole ? (FreeFn)GetProcAddress(ole, "CoTaskMemFree") : nullptr;
    if (!browse || !path) return std::string();
    if (init) init(nullptr, COINIT_APARTMENTTHREADED);
    BROWSEINFOW bi = {};
    SDL_SysWMinfo info;
    SDL_VERSION(&info.version);
    if (SDL_GetWindowWMInfo(window, &info)) bi.hwndOwner = info.info.win.window;
    bi.lpszTitle = title;
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    PIDLIST_ABSOLUTE id = browse(&bi);
    if (!id) return std::string();
    wchar_t dir[MAX_PATH * 2] = L"";
    const bool ok = path(id, dir);
    if (freeMem) freeMem(id);
    if (!ok) return std::string();
    const int n = WideCharToMultiByte(CP_UTF8, 0, dir, -1, nullptr, 0, nullptr, nullptr);
    std::string out(n > 0 ? n : 1, '\0');
    WideCharToMultiByte(CP_UTF8, 0, dir, -1, &out[0], n, nullptr, nullptr);
    if (!out.empty() && out.back() == '\0') out.pop_back();
    return out;
}
#endif

#include "save_backups.h"

// The Updates page: the updater's state, as the list draws it (Android: its own, in Java).
static void FillUpdateStatus()
{
#if defined(SSR_UPDATER) && !defined(__ANDROID__)
    const Updater::Status st = Updater::Get();
    Launcher::GlassFocus& F = Launcher::Focus();
    F.upState = (int)st.state; F.upCan = st.canInstall; F.upText = st.text; F.upNotes = st.notes;
    F.upHave = st.currentBuild ? Updater::BuildLabel(st.currentBuild) : std::string();
    F.upNew = st.availableBuild ? Updater::BuildLabel(st.availableBuild) : std::string();
#endif
    // (SSR_LIST_NOTES=file: a new version with these notes, for the test picture.)
    if (const char* tn = getenv("SSR_LIST_NOTES"))
    {
        Launcher::GlassFocus& T = Launcher::Focus();
        std::vector<unsigned char> d;
        if (Launcher::ReadFile(tn, d)) T.upNotes.assign(d.begin(), d.end());
        T.upState = 3; T.upCan = true; T.upHave = "2026-11-05 18:20 UTC"; T.upNew = "2026-11-07 10:00 UTC";
        if (const char* ns = getenv("SSR_LIST_NSCROLL")) T.nScroll = atoi(ns);
    }
}

// The game list's D-pad, when one press comes as both a controller's direction and an arrow key
// (Steam Input on a Steam Deck can send both): the one seen first moves, the other is let go
// for 150 ms, and the list moved two games a press.
static Uint32 g_padDirAt = 0, g_keyDirAt = 0;
static bool KeyDirMove()
{
    const Uint32 t = SDL_GetTicks();
    if (g_padDirAt && t - g_padDirAt < 150) return false;
    g_keyDirAt = t;
    return true;
}
#if !defined(SSR_PHONE) && !defined(__SWITCH__)
// One press on a Steam Deck under Steam Input can come twice: as the controller's button and as a
// key (A as Return, B as Escape, the D-pad as the arrows), or from two controllers (Steam's own and
// the Deck's). The list, its menus and the QUIT question took both (#328: every button acted more
// than once; #324: B opened QUIT and its Escape closed it again). While the list is up, the first
// of a press acts and the same press from another source within 150 ms is dropped.
static int LauncherPressOf(const SDL_Event& e, long& source)
{
    enum { P_A, P_B, P_X, P_Y, P_L, P_R, P_UP, P_DOWN, P_LEFT, P_RIGHT, P_START, P_BACK };
    if (e.type == SDL_KEYDOWN)
    {
        if (e.key.repeat) return -1;
        source = -1;
        switch (e.key.keysym.sym)
        {
        case SDLK_RETURN: case SDLK_KP_ENTER: return P_A;
        case SDLK_ESCAPE: return P_B;
        case SDLK_UP: return P_UP;
        case SDLK_DOWN: return P_DOWN;
        case SDLK_LEFT: return P_LEFT;
        case SDLK_RIGHT: return P_RIGHT;
        case SDLK_PAGEUP: return P_L;
        case SDLK_PAGEDOWN: return P_R;
        default: return -1;
        }
    }
    if (e.type == SDL_CONTROLLERBUTTONDOWN)
    {
        source = (long)e.cbutton.which;
        switch (e.cbutton.button)
        {
        case SDL_CONTROLLER_BUTTON_A: return P_A;
        case SDL_CONTROLLER_BUTTON_B: return P_B;
        case SDL_CONTROLLER_BUTTON_X: return P_X;
        case SDL_CONTROLLER_BUTTON_Y: return P_Y;
        case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: return P_L;
        case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return P_R;
        case SDL_CONTROLLER_BUTTON_DPAD_UP: return P_UP;
        case SDL_CONTROLLER_BUTTON_DPAD_DOWN: return P_DOWN;
        case SDL_CONTROLLER_BUTTON_DPAD_LEFT: return P_LEFT;
        case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return P_RIGHT;
        case SDL_CONTROLLER_BUTTON_START: return P_START;
        case SDL_CONTROLLER_BUTTON_BACK: return P_BACK;
        default: return -1;
        }
    }
    return -1;
}
static int SDLCALL LauncherPressFilter(void*, SDL_Event* e)
{
    long source = 0;
    const int p = LauncherPressOf(*e, source);
    if (p < 0) return 1;
    static Uint32 at[16] = {};
    static long from[16] = {};
    const Uint32 t = SDL_GetTicks();
    if (at[p] && t - at[p] < 150 && from[p] != source)
    {
        static unsigned dropped = 0;
        if (dropped++ < 5) fprintf(stderr, "[launcher] a press that came twice (a key and a controller, or two controllers): the second dropped\n");
        return 0;
    }
    at[p] = t;
    from[p] = source;
    return 1;
}
// (Put back as it was when the list closes: a game reads its own input.)
struct LauncherPressFilterScope
{
    SDL_EventFilter was = nullptr;
    void* wasData = nullptr;
    LauncherPressFilterScope()
    {
        if (!SDL_GetEventFilter(&was, &wasData)) { was = nullptr; wasData = nullptr; }
        SDL_SetEventFilter(LauncherPressFilter, nullptr);
    }
    ~LauncherPressFilterScope() { SDL_SetEventFilter(was, wasData); }
};
#endif
#ifdef SSR_IOS
static std::string iosArtRom; // (the game a picture from Photos is for: IOS_PICK_GAME_ART)
#endif
int PickGame(Folders& fo, std::vector<Launcher::Game>& games, int selected, bool& fullscreen, int winW, int winH)
{
    Launcher::SnowReset();
#if !defined(SSR_PHONE) && !defined(__SWITCH__)
    LauncherPressFilterScope pressFilter; // (#328, #324)
#endif // (CHRISTMAS SNOW: the pile starts again each time the list opens, after a game too)
#if !defined(SSR_PHONE) && !defined(__SWITCH__)
    // The Steam account/shortcuts path is found once at load and kept in settings.cfg; the
    // game menu's label is drawn every frame and must not touch Steam's folders there.
    SteamShortcuts::Initialize(fo.cfg);
    Launcher::PlatformEntryLabel() = [dir = fo.dir](const Launcher::Game& g) { return SteamShortcuts::PlatformEntryLabel(dir, g); };
    Launcher::PlatformLauncherState() = [] { return SteamShortcuts::HasLauncher() ? "IN STEAM" : "NOT IN STEAM"; };
#endif
#ifdef __ANDROID__
    JavaVoid("showLauncherOrientation");
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight Portrait PortraitUpsideDown");
    SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1");
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "1"); // (taps come as clicks here; the game takes fingers one by one)
    SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI, "0");
    fullscreen = true;
    // No ROM folder yet, or no access to files: the list asks for them (GameActivity).
    bool needFolder = (fo.roms.empty() || !JavaBool("canUseFiles")) && !getenv("SSR_ANDROID_ROMS");
    bool wasPicking = false;
    Uint32 lastFolderCheck = 0;
#elif defined(SSR_IOS)
    // Upright, on an iPhone or an iPad. The plist allows sideways too; a game asks for that.
    IosOrientLauncher();
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "1"); // (taps come as clicks here; the game takes fingers one by one)
    SDL_SetHint(SDL_HINT_ACCELEROMETER_AS_JOYSTICK, "0");
    SDL_SetHint(SDL_HINT_IOS_HIDE_HOME_INDICATOR, "2");
    fullscreen = true;
#endif
    #ifdef _WIN32
    // The program's own icon (resource 1, when it was built with one) for its windows.
    SDL_SetHint(SDL_HINT_WINDOWS_INTRESOURCE_ICON, "1");
    SDL_SetHint(SDL_HINT_WINDOWS_INTRESOURCE_ICON_SMALL, "1");
    // Windows' own screen scaling (150% on a 4K screen) otherwise draws the window small and stretches it, soft:
    // asked for as it is, per monitor, the launcher draws at the screen's real pixels. (A hint older SDL ignores.)
    SDL_SetHint("SDL_WINDOWS_DPI_AWARENESS", "permonitorv2");
    #endif
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) != 0)
    {
        fprintf(stderr, "[launcher] SDL_Init: %s\n", SDL_GetError());
        return -1;
    }
    UiLang::DetectSystem();
#ifdef _WIN32
    // (Real pixels now, so a window of 1280 x 720 would show smaller on a scaled screen: as big as it was.)
    if (!fullscreen)
    {
        float ddpi = 96.0f;
        if (SDL_GetDisplayDPI(0, &ddpi, nullptr, nullptr) == 0 && ddpi > 96.0f) { winW = (int)(winW * ddpi / 96.0f); winH = (int)(winH * ddpi / 96.0f); }
    }
#endif
    SDL_Window* window = SDL_CreateWindow("Pokémon Fulldex", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, winW, winH,
        SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI | (fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0));
    if (!window)
    {
        fprintf(stderr, "[launcher] window creation failed: %s\n", SDL_GetError());
        SDL_Quit();
        return -1;
    }
    // Back from a game, the list is a new window: take the focus (as the game's window does),
    // so that the keyboard and controllers work without a click first.
    SDL_RaiseWindow(window);
#ifdef SSR_IOS
    // The window exists now: ask iOS to turn, in case the device was already sideways.
    IosOrientLauncher();
#endif
    SDL_Renderer* renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!renderer)
    {
#ifdef SSR_IOS
        fprintf(stderr, "[launcher] accelerated renderer failed: %s; trying software\n", SDL_GetError());
#endif
        renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
    }
    if (!renderer)
    {
        fprintf(stderr, "[launcher] renderer initialisation failed: %s\n", SDL_GetError());
        if (window) SDL_DestroyWindow(window);
        SDL_Quit();
        return -1;
    }
    SDL_RendererInfo renderInfo = {};
    if (SDL_GetRendererInfo(renderer, &renderInfo) == 0)
        fprintf(stderr, "[launcher] renderer %s, max texture %dx%d\n", renderInfo.name, renderInfo.max_texture_width, renderInfo.max_texture_height);
#ifdef SSR_IOS
    fprintf(stderr, "[launcher] iOS window=%u renderer-window=%u association=%s\n",
        SDL_GetWindowID(window), SDL_GetWindowID(SDL_RenderGetWindow(renderer)),
        SDL_RenderGetWindow(renderer) == window ? "correct" : "WRONG");
    int loggedDrawableW = -1, loggedDrawableH = -1;
    bool loggedPresent = false, loggedDrawableError = false;
#endif
    SDL_Texture* texture = nullptr;
    Canvas canvas;
    std::unique_ptr<AndroidSecondScreen> libraryDisplay;
    Uint32 libraryDisplayCheck=0;
    Canvas libraryCard;libraryCard.Resize(640,480);
    std::string libraryCardKey;
    std::map<std::string, std::vector<uint32_t>> artCache;
    std::vector<SDL_GameController*> pads;
    std::vector<SDL_Joystick*> joys; // (gamepads SDL has no layout for)
    // The tab shown (Launcher::TABS: ALL first, the list opens on it; back from a GBA game, the
    // tab it was chosen on) and how far down it is scrolled. selected: a game in that tab, or -1
    // when it has none.
    Launcher::LoadTabs(fo.settings);
    static int lastTab = std::max(0, std::min(Launcher::TabCount() - 1, atoi(Launcher::ConfigValue(fo.cfg, "launcher_tab2").c_str())));
    int tab = lastTab, scroll = 0, result = -1;
    // false while the list is where a finger (or the mouse, held) dragged it, rather than where
    // the chosen game is; a key, button or tap that chooses a game makes it follow again.
    bool follow = true;
    std::string note;
    bool noteKeep = false; // (a menu action's message survives the pointer-up that follows it)
    // (About > REPORT A BUG: the diagnostics on the clipboard, and in diagnostics.txt beside game.log.)
    auto copyDiagnostics = [&]() -> std::string {
        char system[160] = {};
        std::snprintf(system, sizeof system, "%s, %d cores, %d MB RAM", SDL_GetPlatform(), SDL_GetCPUCount(), SDL_GetSystemRAM());
        std::vector<std::pair<std::string, std::string>> fields = {
            { "version", FULLDEX_VERSION },
            { "platform", Launcher::PlatformLabel() },
            { "system", system },
            { "folder", fo.dir },
            { "games", std::to_string(games.size()) },
            { "language", UiLang::Codes[UiLang::lang] },
        };
        bool copied = false;
        std::fflush(stderr);
        const std::string saved = Diagnostics::Report(Diagnostics::FindLog(fo.dir), fields,
            +[](const std::string& text) { return SDL_SetClipboardText(text.c_str()) == 0; }, copied);
        Launcher::DiagnosticsResult() = copied ? Launcher::DIAG_COPIED : !saved.empty() ? Launcher::DIAG_SAVED : Launcher::DIAG_FAILED;
        Launcher::DiagnosticsDoneAt() = std::chrono::steady_clock::now();
        fprintf(stderr, "[diagnostics] copied=%d saved=%s\n", copied ? 1 : 0, saved.c_str());
        noteKeep = true;
        return copied ? std::string("DIAGNOSTICS COPIED")
             : !saved.empty() ? std::string("SAVED TO diagnostics.txt")
                              : std::string("COULD NOT SAVE DIAGNOSTICS");
    };
    if (Launcher::ConfigValue(fo.cfg, "folders_moved") == "1")
    {
        note = "FOLDERS TIDIED: SAVES, STATES, CHEATS AND SETTINGS EACH HAVE ONE. SETTINGS TO UNDO.";
        SetConfigValues(fo.cfg, { { "folders_moved", "shown" } });
    }
    // (FullDex stopped unexpectedly last time: said once; REPORT A BUG includes crash.txt.)
    if (note.empty() && CrashNote::TakeNote(fo.dir + "/crash.txt")) { note = "FULLDEX CLOSED UNEXPECTEDLY LAST TIME. REPORT A BUG IN SUPPORT HAS THE DETAILS"; }
    // (WHAT'S NEW: the first start of a new version says it was updated and where the changes are.
    // A first start ever says nothing; another note first leaves it for the next start.)
    {
        const std::string seen = Launcher::ConfigValue(fo.cfg, "seen_version");
        if (seen != FULLDEX_VERSION)
        {
            const bool fresh = seen.empty() && Launcher::ConfigValue(fo.cfg, "view").empty();
            if (!fresh && note.empty()) note = "FULLDEX WAS UPDATED. SEE WHAT'S NEW: SETTINGS, UPDATES, RELEASE PAGE";
            if (fresh || note == "FULLDEX WAS UPDATED. SEE WHAT'S NEW: SETTINGS, UPDATES, RELEASE PAGE") SetConfigValues(fo.cfg, { { "seen_version", FULLDEX_VERSION } });
        }
    }
    // (A 3DS file with the ROMs that is not listed: why, #155.)
    if (note.empty() && !N3ds::SkipNote().empty()) note = N3ds::SkipNote();
    if (getenv("SSR_TEST_FOLDERS_SWITCH")) note = SwitchFolders(fo, games); // (tests: the FOLDERS option chosen once)
    if (const char* own = getenv("SSR_TEST_OWN_FOLDER")) // (tests: "kind|folder", as if chosen in the picker)
    {
        const std::string v = own; const size_t bar = v.find('|');
        if (bar != std::string::npos) note = UseOwnFolder(fo, v.substr(0, bar), v.substr(bar + 1), games);
    }
#ifdef __ANDROID__
    auto chooseRomFolder = [&]() {
        // Pin an established save location before an import can fill storage or change the ROM root.
        std::error_code error;
        if (Launcher::ConfigValue(fo.cfg, "saves_folder").empty() && !fo.saves.empty() &&
            (!fo.roms.empty() || std::filesystem::is_directory(std::filesystem::u8path(fo.saves), error))) {
            SetConfigValues(fo.cfg, {{"saves_folder", fo.saves}});
            if (Launcher::ConfigValue(fo.cfg, "saves_folder") != fo.saves) {
                note = "COULD NOT KEEP THE SAVE FOLDER"; return;
            }
        }
        JavaVoid("chooseFolder");
    };
#endif

#ifdef SSR_UPDATER
    unsigned updateSeen = 0;
    bool updateAsked = false;
    Menu updateMenu;
#endif
    LibraryHistory library;
    auto reorderLibrary=[&]() {
        const std::string keep=selected>=0 && selected<(int)games.size()?games[selected].rom:"";
        library.Load(fo.settings+"/fulldex-library.txt");
        Launcher::ApplyLocal(games, fo.settings); // (the player's names; the games taken off the list left out)
        Launcher::ApplyArt(games, fo.settings); // (the pictures chosen with Change Picture)
        Launcher::SortKey() = Launcher::ConfigValue(fo.cfg, "list_sort");
        Launcher::LoadTabs(fo.settings);
        Launcher::Sort(games);
        library.Apply(games,Launcher::ConfigValue(fo.cfg,"list_sort"));
        for(size_t i=0;i<games.size();i++)if(games[i].rom==keep)selected=(int)i;
        scroll=0;follow=true;
    };
#ifdef SSR_N3DS_PC
    N3ds::EmuAppDir() = fo.dir; // (Play (Emulator) for the 3DS games: n3ds.h EmuHere)
#endif
#if defined(SSR_N3DS_PC) && (defined(_WIN32) || defined(FULLDEX_NATIVE_PC_LINUX))
    // (Game Options: Play (Native), Play (Emulator) and Delete Native Build for a DS game built for this PC)
    Launcher::NativeBuiltHere() = [dir = fo.dir](const Launcher::Game& g) {
        // (asked as the menu is drawn: the ROM's fingerprint worked out again only when the native program changes)
        static std::map<std::string, std::pair<long long, bool>> seen;
#ifdef _WIN32
        const std::string exe = N3ds::NativePcDir(dir, g.code) + "/" + N3ds::NativeFolder(g.code) + ".exe";
#else
        const std::string exe = N3ds::NativePcDir(dir, g.code) + "/" + N3ds::NativeFolder(g.code);
#endif
        std::error_code ec;
        const auto t = std::filesystem::last_write_time(std::filesystem::u8path(exe), ec);
        if (ec || !Launcher::NativeDsBuildable(g)) return false;
        auto& e = seen[g.rom];
        if (e.first != (long long)t.time_since_epoch().count()) e = { (long long)t.time_since_epoch().count(), !N3ds::NativePcProgram(dir, g).empty() };
        return e.second;
    };
#elif defined(FULLDEX_NATIVE_PC_MAC) || defined(SSR_MAC_NATIVE_DS) || defined(SSR_ANDROID_NATIVE_DS) || defined(SSR_IOS_NATIVE_DS)
    // (Game Options: Play (Native), Play (Emulator), and Delete Native Build where writable, for native DS builds)
    Launcher::NativeBuiltHere() = [dir = fo.dir](const Launcher::Game& g) {
        if (g.platform != Launcher::DS) return false;
        static std::map<std::string, std::pair<long long, bool>> seen;
        std::error_code ec;
        long long stamp = 0;
        bool exists = false;
#if defined(SSR_N3DS_PC) && defined(FULLDEX_NATIVE_PC_MAC)
        {
            const std::string exe = N3ds::NativePcDir(dir, g.code) + "/" + N3ds::NativeFolder(g.code);
            const auto t = std::filesystem::last_write_time(std::filesystem::u8path(exe), ec);
            if (!ec) { exists = true; stamp ^= (long long)t.time_since_epoch().count(); }
            ec.clear();
        }
#endif
#if defined(SSR_MAC_NATIVE_DS)
        {
            const std::string name = NativeIos::Folder(g.code);
            const std::string bundle = dir + "/ds/native/" + name + "/" + name + ".bundle";
            const auto t = std::filesystem::last_write_time(std::filesystem::u8path(bundle), ec);
            if (!ec) { exists = true; stamp ^= (long long)t.time_since_epoch().count() * 3 + 1; }
            ec.clear();
        }
#elif defined(SSR_ANDROID_NATIVE_DS)
        {
            const std::string name = NativeIos::Folder(g.code);
            const std::filesystem::path rd = std::filesystem::u8path(g.rom).parent_path();
            for (const std::filesystem::path& p : { rd / name / (name + ".so"), rd.parent_path() / name / (name + ".so"), std::filesystem::u8path(dir) / "ds/native" / name / (name + ".so") })
            {
                const auto t = std::filesystem::last_write_time(p, ec);
                if (!ec) { exists = true; stamp = (long long)t.time_since_epoch().count(); break; }
                ec.clear();
            }
        }
#elif defined(SSR_IOS_NATIVE_DS)
        exists = true;
        stamp = 1;
#endif
        if (!exists) { seen.erase(g.rom); return false; }
        auto& e = seen[g.rom];
        if (e.first != stamp)
        {
            bool ok = false;
#if defined(SSR_N3DS_PC) && defined(FULLDEX_NATIVE_PC_MAC)
            ok = !N3ds::NativePcProgram(dir, g).empty();
#endif
#if defined(SSR_MAC_NATIVE_DS) || defined(SSR_ANDROID_NATIVE_DS) || defined(SSR_IOS_NATIVE_DS)
            if (!ok) ok = !NativeIos::Lib(dir, g).empty();
#endif
            e = { stamp, ok };
        }
        return e.second;
    };
#endif
    Launcher::BuildRomList(games, fo.settings); // (the ROMs page: before those taken off the list are left out)
    // (Twenty hours played: the one Support message. SSR_LIST_BEER: shown at once, for the test picture.)
    if (PlayTime::AskNow(fo.settings) || getenv("SSR_LIST_BEER")) Launcher::OpenBeer();
    reorderLibrary();
    auto useRomFolder = [&](const std::string& dir) {
        std::error_code ec;
        if (dir.empty() || !std::filesystem::is_directory(std::filesystem::u8path(dir), ec)) { note = "ROM FOLDER IS NOT AVAILABLE"; return; }
        DIR* readable = opendir(dir.c_str());
        if (!readable) { note = "ROM FOLDER CANNOT BE READ"; return; }
        closedir(readable);
        SetConfigValues(fo.cfg, {{"roms_folder", dir}});
        if (Launcher::ConfigValue(fo.cfg, "roms_folder") != dir) { note = "COULD NOT SAVE THE ROM FOLDER"; return; }
        fo.roms = dir;
        artCache.clear();
        games = FindGames(fo, artCache);
        selected = -1;
        Launcher::BuildRomList(games, fo.settings);
        reorderLibrary();
        selected = Launcher::FirstIn(Launcher::MakeView(canvas, games, tab));
        Launcher::Focus().prow = 0;
        note = "ROM FOLDER CHANGED";
    };
    std::string folderBrowse;
    int folderFirst = 0, folderStep = 1;
    auto showRomFolder = [&]() {
        auto& F = Launcher::Focus();
        F.dialog = 19; F.dTitle = "Choose ROMs Folder"; F.dMsg = folderBrowse;
        F.dItems = {"Use This Folder", "Parent Folder", "Cancel"};
        F.dPaths = {"#use", "#parent", "#close"}; F.drow = 0;
        std::vector<std::string> dirs;
        std::error_code ec;
        for (std::filesystem::directory_iterator it(std::filesystem::u8path(folderBrowse), std::filesystem::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec))
            if (it->is_directory(ec)) dirs.push_back(it->path().u8string());
        std::sort(dirs.begin(), dirs.end());
        const int pageSize = std::clamp((canvas.h - 120) / 56 - 5, 1, 5);
        folderStep = pageSize;
        const int first = folderFirst;
        for (int i = first; i < (int)dirs.size() && i < first + pageSize; ++i) {
            F.dItems.push_back(std::filesystem::u8path(dirs[i]).filename().u8string()); F.dPaths.push_back(dirs[i]);
        }
        if (folderFirst > 0) { F.dItems.push_back("Previous Folders"); F.dPaths.push_back("#previous"); }
        if (first + pageSize < (int)dirs.size()) { F.dItems.push_back("More Folders"); F.dPaths.push_back("#next"); }
    };
    // Choose ROMs Folder: the ROMs page and Settings > ROMS FOLDER (#232: hard to find on the ROMs page alone).
    auto pickRomFolder = [&]() {
#ifdef __ANDROID__
                // Keep saves at their current location when changing the shared ROM library.
                SetConfigValues(fo.cfg, {{"saves_folder", fo.saves}});
                chooseRomFolder();
#elif defined(_WIN32)
                const std::string dir = PickFolder(window, L"Choose the folder containing your ROMs");
                if (!dir.empty()) useRomFolder(dir);
#elif defined(__linux__)
                const auto picked = LinuxFolderPicker::Choose(fo.roms, "Choose the folder containing your ROMs");
                if (picked.available)
                {
                    if (!picked.path.empty()) useRomFolder(picked.path);
                }
                else { folderBrowse = fo.roms; folderFirst = 0; showRomFolder(); }
#else
                folderBrowse = fo.roms; folderFirst = 0; showRomFolder();
#endif
    };
#if (defined(_WIN32) || defined(__linux__)) && !defined(__ANDROID__)
    // MORE ROM FOLDERS: a folder chosen is added, or taken out if it is in the list already; saved, then the list looked at again.
    auto pickMoreRoms = [&]() {
#ifdef _WIN32
        const std::string dir = PickFolder(window, L"Choose another folder with ROMs");
#else
        const auto picked = LinuxFolderPicker::Choose(fo.roms, "Choose another folder with ROMs");
        const std::string dir = picked.available ? picked.path : std::string();
        if (!picked.available) { note = "ROM FOLDER IS NOT AVAILABLE"; return; }
#endif
        if (dir.empty()) return;
        std::error_code ec;
        if (!std::filesystem::is_directory(std::filesystem::u8path(dir), ec)) { note = "ROM FOLDER IS NOT AVAILABLE"; return; }
        auto at = std::find(fo.moreRoms.begin(), fo.moreRoms.end(), dir);
        if (at != fo.moreRoms.end()) { fo.moreRoms.erase(at); note = "ROM FOLDER TAKEN OUT"; }
        else if (dir == fo.roms) return;
        else { fo.moreRoms.push_back(dir); note = "ROM FOLDER ADDED"; }
        std::string joined;
        for (const std::string& d : fo.moreRoms) joined += (joined.empty() ? "" : "|") + d;
        SetConfigValues(fo.cfg, {{"more_roms", joined}});
        artCache.clear();
        games = FindGames(fo, artCache);
        selected = -1;
        Launcher::BuildRomList(games, fo.settings);
        reorderLibrary();
        selected = Launcher::FirstIn(Launcher::MakeView(canvas, games, tab));
    };
#endif
    std::string pictureBrowse, pictureRom;
    int pictureFirst = 0, pictureStep = 1;
    auto showPictureFolder = [&]() {
        auto& F = Launcher::Focus();
        F.dialog = 20; F.dTitle = "Choose A Picture"; F.dMsg = pictureBrowse;
        F.dItems = {"Parent Folder", "Cancel"}; F.dPaths = {"#parent", "#close"}; F.drow = 0;
        const auto entries = PictureBrowser::Entries(pictureBrowse);
        const int pageSize = std::clamp((canvas.h - 120) / 56 - 5, 1, 5);
        pictureStep = pageSize;
        const int first = pictureFirst;
        for (int i = first; i < (int)entries.size() && i < first + pageSize; ++i) {
            F.dItems.push_back(entries[i].label); F.dPaths.push_back(entries[i].path);
        }
        if (pictureFirst > 0) { F.dItems.push_back("Previous Files"); F.dPaths.push_back("#previous"); }
        if (first + pageSize < (int)entries.size()) { F.dItems.push_back("More Files"); F.dPaths.push_back("#next"); }
    };
    auto toggleFavourite=[&]() {
        if(selected<0||selected>=(int)games.size()||games[selected].comingSoon)return;
        bool saved=library.Toggle(games[selected].rom);
        note=saved?(library.Favourite(games[selected].rom)?"ADDED TO HOME":"REMOVED FROM HOME"):"COULD NOT SAVE HOME";
        reorderLibrary();
    };
    auto view = [&]() { return Launcher::MakeView(canvas, games, tab); };
    // Tests, without anyone there: SSR_LIST_TAB=n opens on tab n; SSR_LIST_PICK=a game code chooses
    // that game the first time the list is shown; SSR_LIST_SHOT=file.bmp keeps the list as drawn
    // (after the pick, the next time) in that picture and closes it.
    static int listsShown = 0;
    listsShown++;
#if defined(__ANDROID__) || defined(SSR_IOS)
    Launcher::PhoneUi() = true; // (a phone: bigger text and buttons, the Tiles layout)
#endif
    if (getenv("SSR_LIST_PHONE")) Launcher::PhoneUi() = true; // (test)
    // UI SIZE (ui.h): the factor, on every device. Above 100% (a handheld's small screen, by
    // default) on one that is not a phone or the Switch: the phone's layouts, which fit a short
    // screen with larger writing, at that size; those two have them already.
    {
        SDL_DisplayMode dm{};
        const int screenH = SDL_GetDesktopDisplayMode(0, &dm) == 0 && dm.h > 0 ? dm.h : canvas.h;
        UiScale() = UiScaleFor(Launcher::ConfigValue(fo.cfg, "ui_size"), screenH);
#if !defined(SSR_PHONE) && !defined(__SWITCH__)
        Launcher::LargeUi() = UiScale() > 1.0f;
        if (Launcher::LargeUi()) Launcher::PhoneUi() = true;
        else if (!getenv("SSR_LIST_PHONE")) Launcher::PhoneUi() = false; // (UI SIZE set back to 100%)
#endif
    }
#ifdef __SWITCH__
    Launcher::PhoneUi() = true; // (the Switch: the same bigger text and buttons as a phone, so the menus read in handheld)
#endif
    const char* testShot = getenv("SSR_LIST_SHOT");
    Launcher::PlatformCopy() = [](const std::string& t) { return SDL_SetClipboardText(t.c_str()) == 0; };
    Launcher::PlatformPaste() = []() { std::string s; if (char* t = SDL_GetClipboardText()) { s = t; SDL_free(t); } return s; };
    const char* testPick = listsShown == 1 ? getenv("SSR_LIST_PICK") : nullptr;
    if (const char* t = getenv("SSR_LIST_TAB")) tab = std::max(0, std::min(Launcher::TabCount() - 1, atoi(t)));
    // (SSR_LIST_SEARCH=words: the list searched, for the test picture.)
    if (const char* sq = getenv("SSR_LIST_SEARCH")) Launcher::SearchText() = sq;
    // (SSR_LIST_FAKE=n: n games from the first, the middle one chosen, for the test picture.)
    if (const char* fk = getenv("SSR_LIST_FAKE")) { const int nf = atoi(fk); if (!games.empty() && nf > 1) { const Launcher::Game b0 = games[0]; for (int i = 1; i < nf; i++) { Launcher::Game g = b0; g.rom += "#" + std::to_string(i); g.customName = "Test Game " + std::to_string(i + 1); games.push_back(g); } selected = nf / 2; } }
    // (SSR_LIST_POPUP=n: the chosen game's menu open on row n, for the test picture.)
    if (const char* pp = getenv("SSR_LIST_POPUP")) Launcher::Focus().popup = atoi(pp);
    // (SSR_LIST_PAGE=side,row: a page of the sidebar open on that row, for the test picture.)
    if (const char* pg = getenv("SSR_LIST_PAGE")) { Launcher::Focus().page = atoi(pg); if (const char* r = strchr(pg, ',')) Launcher::Focus().prow = atoi(r + 1); }
    // (SSR_LIST_HUB=code: the Hub signing in with its code shown; sync: every save synced at once (with
    // conflict: the first then shown as changed on both), for the test pictures.)
    // (Test: an accent shown, not kept.)
    // (Test: SSR_LIST_LOOK=key=value;key=value as in fulldex-look.txt, shown, not kept; SSR_LIST_LOOKEDIT: a wheel or the slider open.)
    if (const char* lo = getenv("SSR_LIST_LOOK"))
    {
        Launcher::LookLoad();
        std::map<std::string, std::string> pairs;
        std::string v = lo;
        for (size_t at = 0; at <= v.size();)
        {
            size_t end = v.find(';', at);
            if (end == std::string::npos) end = v.size();
            const std::string kv = v.substr(at, end - at);
            const size_t eq = kv.find('=');
            if (eq != std::string::npos) pairs[kv.substr(0, eq)] = kv.substr(eq + 1);
            at = end + 1;
        }
        Launcher::LookFrom(pairs);
    }
    // (Test: the Launcher page's sub-page; a theme saved as the list is first drawn.)
    if (const char* lg = getenv("SSR_LIST_LANG")) UiLang::Set(lg); // (test: the launcher in a language)
    if (const char* lm = getenv("SSR_LIST_LAUNCHER")) { Launcher::LauncherMode() = atoi(lm); Launcher::ThemesRefresh(); }
    // (Test: SSR_LIST_GALLERY_CODE=a code: typed in at Enter A Theme Code; SSR_LIST_GALLERY_SHARE=a theme of My Themes: shared.)
    if (const char* gc = getenv("SSR_LIST_GALLERY_CODE")) Launcher::GalleryEnterCode(gc);
    if (const char* gs = getenv("SSR_LIST_GALLERY_SHARE")) Launcher::GalleryShare(gs);
    if (const char* ts = getenv("SSR_LIST_THEMESAVE")) { Launcher::LookLoad(); Launcher::ThemeSaveStart(ts); }
    if (const char* ta = getenv("SSR_LIST_THEMEAPPLY")) { Launcher::LookLoad(); Launcher::ThemesRefresh(); Launcher::LookApplyTheme(ta); }
    if (const char* le = getenv("SSR_LIST_LOOKEDIT")) { Launcher::LookLoad(); Launcher::Look().edit = atoi(le); Launcher::Look().field = 1; Launcher::LookSyncHsv(); }
    if (const char* hb = getenv("SSR_LIST_HUB"))
    {
        Launcher::HubLoad();
        Launcher::HubState& H = Launcher::Hub();
        Launcher::HubMode() = !strncmp(hb, "trade", 5) ? 2 : !strncmp(hb, "move", 4) || !strcmp(hb, "top") || !strcmp(hb, "dextop") ? 0 : 1;
        // (dex[:row]: COMBINED POKEDEX open on a region; dextop: the Hub's first page on its row.)
        if (!strncmp(hb, "dex", 3)) { Launcher::HubMode() = strcmp(hb, "dextop") ? 4 : 0; Launcher::Focus().prow = strcmp(hb, "dextop") ? (strchr(hb, ':') ? atoi(strchr(hb, ':') + 1) : 0) : 4; }
#ifdef SSR_POKEMON_HUB
        // (dex:row:page:item: that row's page opened (SAVES, REGIONS, a region) on its item; SSR_LIST_DEXLOOK=show,view:
        // SHOW and VIEW as given, not kept.)
        if (!strncmp(hb, "dex:", 4))
        {
            if (const char* dl = getenv("SSR_LIST_DEXLOOK")) { Launcher::DexChosen().show = atoi(dl); if (strchr(dl, ',')) Launcher::DexChosen().view = atoi(strchr(dl, ',') + 1); }
            if (const char* sub = strchr(hb + 4, ':')) { Launcher::DexOpen(); Launcher::DexEnter(Launcher::Focus().prow); Launcher::Focus().prow = atoi(sub + 1); }
        }
#endif
        // (tools: the Hub's Game Tools page; top:n: its first page on row n.)
        if (!strcmp(hb, "tools")) { Launcher::HubMode() = 0; Launcher::HubEnter(5); }
        if (!strncmp(hb, "top:", 4)) { Launcher::HubMode() = 0; Launcher::Focus().prow = atoi(hb + 4); }
        if (!strcmp(hb, "tradehost")) Launcher::TradeDo(2, 0);
        if (!strcmp(hb, "tradejoin")) Launcher::TradeDo(2, 1);
        if (!strcmp(hb, "tradeguide")) Launcher::TradeDo(2, 4);
        if (!strncmp(hb, "trade", 5) || !strcmp(hb, "top") || !strncmp(hb, "dex", 3) || !strcmp(hb, "tools") || !strncmp(hb, "top:", 4)) {}
        else if (!strncmp(hb, "move", 4))
        {
            // (move:from,to opens Move Pokemon; moved:from,to also moves the box's first Pokemon, for real, in the test folder's save copies.)
            Launcher::MoverShow(true);
            { const auto gl = Launcher::MoverGames(); for (size_t k = 0; k < gl.size(); k++) fprintf(stderr, "test: game %zu %s%s\n", k, gl[k].name.c_str(), gl[k].hack ? " (read only)" : ""); }
            // (movescan: every listed save opened as the Hub opens it, and what it reads there.)
#ifdef SSR_POKEMON_HUB
            if (!strncmp(hb, "movescan", 8))
            {
                const auto gl = Launcher::MoverGames();
                for (size_t k = 0; k < gl.size(); k++)
                {
                    std::string err;
                    auto sv = PokemonHub::Save::Open(gl[k].path, err, gl[k].hack);
                    if (!sv) { fprintf(stderr, "test: scan %zu %s: %s\n", k, gl[k].name.c_str(), err.c_str()); continue; }
                    int count = 0;
                    std::string first;
                    for (int b = 0; b < sv->Boxes(); b++)
                        for (const auto& m : sv->Box(b)) { if (count < 12) first += (first.empty() ? "" : ", ") + m.speciesName + " " + std::to_string(m.level) + " #" + std::to_string(m.species) + "/" + std::to_string(m.form); count++; }
                    fprintf(stderr, "test: scan %zu %s: gen %d, %s, trainer %s, %d boxes, %d pokemon%s; %s\n", k, gl[k].name.c_str(), sv->Generation(),
                            sv->GameName().c_str(), sv->Trainer().c_str(), sv->Boxes(), count, sv->ReadOnly() ? ", read only" : "", first.c_str());
                }
            }
#endif
            if (const char* q = strchr(hb, ':')) { Launcher::Mover().from = atoi(q + 1); if (const char* r = strchr(q, ',')) Launcher::Mover().to = atoi(r + 1); }
            if (!strncmp(hb, "moved", 5))
            {
                const auto ml = Launcher::MoverList();
                const int ln = Launcher::MoverLeftN();
                int pick = -1, put = -1;
                for (int k = 0; k < ln && k < (int)ml.size(); k++) if (ml[k].species || ml[k].pid) { pick = k; break; }
                for (int k = ln; k < (int)ml.size(); k++) if (!ml[k].species && !ml[k].pid) { put = k; break; }
                if (pick >= 0 && put >= 0)
                {
                    Launcher::MoverDo(Launcher::MOVER_FIRST + pick, 0);
                    Launcher::MoverDo(Launcher::MOVER_FIRST + put, 0);
                }
                fprintf(stderr, "test: moved %d to %d: %s\n", pick, put - ln, Launcher::Mover().msg.c_str());
            }
            if (!strncmp(hb, "moveparty", 9)) Launcher::Mover().box = -1;
            if (!strncmp(hb, "movedex", 7))
            {
                // (Living Dex Autopilot on the left game, the Bank: SSR_EDIT_DO "ask" stops at the question.)
                Launcher::MoverOpenSaves();
                Launcher::HubEditingSet(true);
                Launcher::Focus().prow = 1;
                auto act = [&](const std::string& want) {
                    const auto acts = Launcher::MoverActions(1);
                    for (size_t k = 0; k < acts.size(); k++) if (acts[k] == want) { Launcher::MoverDo(1, (int)k); return true; }
                    fprintf(stderr, "[hub] test: no action %s\n", want.c_str()); return false; };
                const char* dd = getenv("SSR_EDIT_DO");
                if (act("Lay Out A Living Dex") && !(dd && !strcmp(dd, "ask"))) act("Yes, Lay It Out");
                fprintf(stderr, "[hub] test: edit: %s\n", Launcher::Mover().msg.c_str());
                if (Launcher::Mover().a)
                    for (int b = 0; b < Launcher::Mover().a->Boxes(); b++)
                        for (const PokemonHub::Mon& mo : Launcher::Mover().a->Box(b))
                            fprintf(stderr, "[hub] test: box %d (%s) slot %d: #%d\n", b + 1, Launcher::Mover().a->BoxName(b).c_str(), mo.slot + 1, mo.species);
            }
            if (!strncmp(hb, "movebag", 7))
            {
                // (The Bag: SSR_EDIT_DO a path of choices by number, "1,3" (a pocket, an item...), or by name; then
                // SSR_EDIT_QUERY typed if a keyboard opened. Prints the pockets after.)
                Launcher::MoverOpenSaves();
                Launcher::HubEditingSet(true);
                Launcher::Focus().prow = 1;
                auto acts = Launcher::MoverActions(1);
                for (size_t k = 0; k < acts.size(); k++) if (acts[k] == "Open The Bag") { Launcher::MoverDo(1, (int)k); break; }
                std::string path = getenv("SSR_EDIT_DO") ? getenv("SSR_EDIT_DO") : "";
                for (size_t at = 0; at < path.size();)
                {
                    size_t end = path.find(',', at); if (end == std::string::npos) end = path.size();
                    const std::string step = path.substr(at, end - at); at = end + 1;
                    acts = Launcher::MoverActions(1);
                    int k = -1;
                    if (!step.empty() && isdigit((unsigned char)step[0])) k = atoi(step.c_str());
                    else for (size_t j = 0; j < acts.size(); j++) if (acts[j] == step) k = (int)j;
                    fprintf(stderr, "[hub] test: bag step %s -> %s\n", step.c_str(), k >= 0 && k < (int)acts.size() ? acts[k].c_str() : "-");
                    if (k >= 0) Launcher::MoverDo(1, k);
                    const int kb = Launcher::Focus().kbFor;
                    if ((kb == 22 || kb == 23) && getenv("SSR_EDIT_QUERY")) { Launcher::MoverBagTyped(getenv("SSR_EDIT_QUERY"), kb); Launcher::Focus().kbFor = 0; Launcher::Focus().dialog = 0; }
                }
                if (getenv("SSR_BAG_PACT")) Launcher::Focus().pact = atoi(getenv("SSR_BAG_PACT"));
                fprintf(stderr, "[hub] test: edit: %s\n", Launcher::Mover().msg.c_str());
                for (const auto& a : Launcher::MoverActions(1)) fprintf(stderr, "[hub] test: row %s\n", a.c_str());
            }
            if (!strncmp(hb, "movefind", 8))
            {
                // (Find A Pokemon: SSR_EDIT_QUERY the words; SSR_EDIT_NOPICK keeps the list, else the first is chosen.)
                Launcher::MoverOpenSaves();
                Launcher::Focus().prow = 1;
                const char* q = getenv("SSR_EDIT_QUERY");
                Launcher::MoverFind(q ? q : "");
                for (const auto& f : Launcher::Mover().found) fprintf(stderr, "[hub] test: found %s\n", f.label.c_str());
                if (!getenv("SSR_EDIT_NOPICK") && !Launcher::Mover().found.empty())
                {
                    Launcher::MoverDo(1, 0);
                    fprintf(stderr, "[hub] test: now game %d box %d row %d: %s\n", Launcher::Mover().from, Launcher::Mover().box, Launcher::Focus().prow, Launcher::Mover().msg.c_str());
                }
            }
            if (!strncmp(hb, "movectr", 7))
            {
                // (SSR_GEN3_TEST="rom|national|level|m1,m2,m3,m4;...": the 3DS move check on the ROM alone, no save.)
                std::string all = getenv("SSR_GEN3_TEST") ? getenv("SSR_GEN3_TEST") : "";
                Launcher::CtrMoves t;
                std::string loaded;
                for (size_t at = 0; at < all.size();)
                {
                    size_t end = all.find(';', at); if (end == std::string::npos) end = all.size();
                    const std::string one = all.substr(at, end - at); at = end + 1;
                    std::vector<std::string> f; size_t q0 = 0;
                    for (size_t q = 0; q <= one.size(); q++) if (q == one.size() || one[q] == '|') { f.push_back(one.substr(q0, q - q0)); q0 = q + 1; }
                    if (f.size() < 4) continue;
                    if (f[0] != loaded) { t.Load(f[0]); loaded = f[0]; }
                    int mv[4] = {}; int k = 0;
                    for (size_t q = 0, p0 = 0; q <= f[3].size() && k < 4; q++) if (q == f[3].size() || f[3][q] == ',') { mv[k++] = atoi(f[3].substr(p0, q - p0).c_str()); p0 = q + 1; }
                    std::string bad;
                    if (t.ok) for (int b : Launcher::CtrUnexplained(t, atoi(f[1].c_str()), atoi(f[2].c_str()), mv)) bad += std::to_string(mv[b]) + " ";
                    fprintf(stderr, "[hub] 3ds test: #%s Lv %s [%s]: %s\n", f[1].c_str(), f[2].c_str(), f[3].c_str(), !t.ok ? "NO TABLES" : bad.empty() ? "all found" : ("not found " + bad).c_str());
                }
            }
            if (!strncmp(hb, "movegen3", 8))
            {
                // (SSR_GEN3_TEST="rom|national|level|m1,m2,m3,m4;...": the GBA move check on the ROM alone, no save.)
                std::string all = getenv("SSR_GEN3_TEST") ? getenv("SSR_GEN3_TEST") : "";
                Launcher::Gen3Moves t;
                std::string loaded;
                for (size_t at = 0; at < all.size();)
                {
                    size_t end = all.find(';', at); if (end == std::string::npos) end = all.size();
                    const std::string one = all.substr(at, end - at); at = end + 1;
                    std::vector<std::string> f; size_t q0 = 0;
                    for (size_t q = 0; q <= one.size(); q++) if (q == one.size() || one[q] == '|') { f.push_back(one.substr(q0, q - q0)); q0 = q + 1; }
                    if (f.size() < 4) continue;
                    if (f[0] != loaded) { t.Load(f[0]); loaded = f[0]; }
                    int mv[4] = {}; int k = 0;
                    for (size_t q = 0, p0 = 0; q <= f[3].size() && k < 4; q++) if (q == f[3].size() || f[3][q] == ',') { mv[k++] = atoi(f[3].substr(p0, q - p0).c_str()); p0 = q + 1; }
                    std::string bad;
                    if (t.ok) for (int b : Launcher::Gen3Unexplained(t, atoi(f[1].c_str()), atoi(f[2].c_str()), mv)) bad += std::to_string(mv[b]) + " ";
                    fprintf(stderr, "[hub] gen3 test: #%s Lv %s [%s]: %s\n", f[1].c_str(), f[2].c_str(), f[3].c_str(), !t.ok ? "NO TABLES" : bad.empty() ? "all found" : ("not found " + bad).c_str());
                }
            }
            if (!strncmp(hb, "movebatch", 9))
            {
                // (Change Many on the game's first box: SSR_EDIT_DO the change, SSR_EDIT_QUERY a level.)
                Launcher::MoverOpenSaves();
                Launcher::HubEditingSet(true);
                Launcher::Mover().box = 0;
                Launcher::Focus().prow = 1; // (the box's row, for the picture)
                auto act = [&](const std::string& want) {
                    const auto acts = Launcher::MoverActions(1);
                    for (size_t k = 0; k < acts.size(); k++) if (acts[k] == want) { Launcher::MoverDo(1, (int)k); return true; }
                    fprintf(stderr, "[hub] test: no action %s\n", want.c_str()); return false; };
                const char* dd = getenv("SSR_EDIT_DO");
                const char* q = getenv("SSR_EDIT_QUERY");
                if (act("Change Many") && dd && act(dd) && Launcher::Focus().kbFor == 20) Launcher::MoverBatch(dd, q ? q : "");
                fprintf(stderr, "[hub] test: edit: %s\n", Launcher::Mover().msg.c_str());
                Launcher::Focus().kbFor = 0; Launcher::Focus().dialog = 0;
                if (Launcher::Mover().a)
                    for (const PokemonHub::Mon& mo : Launcher::Mover().a->Box(0))
                    {
                        const PokemonHub::MonDetails d = PokemonHub::Details(*Launcher::Mover().a, mo.box, mo.slot, "en");
                        fprintf(stderr, "[hub] test: %s Lv %d IVs %d %d %d EVs %d friend %d, %zu problems\n", d.species.c_str(), d.level, d.ivs[0], d.ivs[1], d.ivs[5], d.evs[0], d.friendship, d.problems.size());
                    }
            }
            if (!strncmp(hb, "movelegal", 9))
            {
                // (Every Pokemon of one game: how many the table check flags, by problem, for false alarms.)
                Launcher::MoverOpenSaves();
                std::map<std::string, int> count;
                std::map<std::string, std::string> example;
                int all = 0;
                if (Launcher::Mover().a)
                    for (int b = 0; b < Launcher::Mover().a->Boxes(); b++)
                        for (const PokemonHub::Mon& mo : Launcher::Mover().a->Box(b))
                        {
                            all++;
                            const PokemonHub::MonDetails d = PokemonHub::Details(*Launcher::Mover().a, mo.box, mo.slot, "en");
                            if (getenv("SSR_LEGAL_FIX") && !d.problems.empty())
                            {
                                // (Fix It on the copy in memory only: nothing is written to the save.)
                                int fixed = 0; std::string err;
                                const bool ok = PokemonHub::FixLegal(*Launcher::Mover().a, mo.box, mo.slot, fixed, err);
                                const PokemonHub::MonDetails after = PokemonHub::Details(*Launcher::Mover().a, mo.box, mo.slot, "en");
                                fprintf(stderr, "[hub] legal fix: %s: %zu problems, fix %d (%d) %s, after %zu: %s, %s, %s\n", d.species.c_str(), d.problems.size(), (int)ok, fixed, err.c_str(),
                                        after.problems.size(), after.problems.empty() ? "-" : after.problems[0].c_str(), after.ability.c_str(), after.nature.c_str());
                            }
                            for (const std::string& p : d.problems) { count[p]++; if (!example.count(p)) example[p] = d.species + " (box " + std::to_string(b + 1) + ", " + d.ball + ", " + d.met + ", " + d.ability + ", OT " + d.trainer + ")"; }
                        }
                fprintf(stderr, "[hub] legal sweep: %d Pokemon\n", all);
                for (const auto& c : count) fprintf(stderr, "[hub] legal sweep: %d x %s, e.g. %s\n", c.second, c.first.c_str(), example[c.first].c_str());
            }
            // (movesum: the first Pokemon's SUMMARY; movesort: the box sorted by level; moveshowdown: its Showdown text.)
            if (!strncmp(hb, "movesum", 7) || !strncmp(hb, "moveshowdown", 12)) { Launcher::Mover().summary = true; Launcher::Focus().prow = Launcher::MOVER_FIRST; }
            // (movepk*:from,to (move, item, level): editing on, the first Pokemon's editor; then a move (SSR_EDIT_QUERY, the first found, into
            // move 2), the held item (the same) or the level (SSR_EDIT_QUERY as the level).)
            if (!strncmp(hb, "movepkmove", 10) || !strncmp(hb, "movepkitem", 10) || !strncmp(hb, "movepklevel", 11) || !strncmp(hb, "movepkivs", 9) || !strncmp(hb, "movepkevs", 9) || !strncmp(hb, "movepkmore", 10) || !strncmp(hb, "movepkcheck", 11) || !strncmp(hb, "movepksheet", 11))
            {
                Launcher::HubEditingSet(true);
                Launcher::MoverOpenSaves();
                Launcher::Mover().summary = true;
                int row = Launcher::MOVER_FIRST;
                { const auto ms = Launcher::MoverList(); for (size_t k = 0; k < ms.size(); k++) if (ms[k].species) { row = Launcher::MOVER_FIRST + (int)k; break; } }
                if (const char* er = getenv("SSR_EDIT_ROW")) row = Launcher::MOVER_FIRST + atoi(er); // (a chosen place in the box)
                Launcher::Focus().prow = row;
                auto doAct = [&](const std::string& want) {
                    const auto acts = Launcher::MoverActions(row);
                    for (size_t k = 0; k < acts.size(); k++) if (Launcher::EditKey(acts[k]) == want) { Launcher::MoverDo(row, (int)k); return true; }
                    fprintf(stderr, "[hub] test: no action %s\n", want.c_str());
                    return false;
                };
                const char* q = getenv("SSR_EDIT_QUERY");
                bool keepKb = false;
                if (!strncmp(hb, "movepkcheck", 11)) doAct("Check Its Moves");
                else if (!strncmp(hb, "movepksheet", 11)) { doAct("Check Its Moves"); doAct("Edit"); if (const char* pa = getenv("SSR_EDIT_QUERY")) Launcher::Focus().pact = atoi(pa); }
                else doAct("Edit");
                if (!strncmp(hb, "movepkmove", 10))
                {
                    // (The sheet's Move 2 field: its search, then the first found.)
                    const auto all = Launcher::MoverActions(row);
                    for (size_t k = 0; k < all.size(); k++) if (all[k].rfind("Move 2: ", 0) == 0) { Launcher::MoverDo(row, (int)k); break; }
                    Launcher::MoverPickSearch(q ? q : "");
                    const auto acts = Launcher::MoverActions(row);
                    fprintf(stderr, "[hub] test: %zu found, first %s\n", Launcher::Mover().pickList.size(), acts.empty() ? "-" : acts[0].c_str());
                    if (!Launcher::Mover().pickList.empty() && !getenv("SSR_EDIT_NOPICK")) Launcher::MoverDo(row, 0);
                }
                if (!strncmp(hb, "movepkitem", 10) && doAct("Held Item"))
                {
                    Launcher::MoverPickSearch(q ? q : "");
                    fprintf(stderr, "[hub] test: %zu found\n", Launcher::Mover().pickList.size());
                    if (!Launcher::Mover().pickList.empty()) Launcher::MoverDo(row, 1);
                }
                if (!strncmp(hb, "movepklevel", 11) && doAct("Set Level")) Launcher::MoverLevelTyped(q ? q : "");
                if (!strncmp(hb, "movepkmore", 10))
                {
                    const char* dd = getenv("SSR_EDIT_DO");
                    if (dd && doAct(dd))
                    {
                        const int kb = Launcher::Focus().kbFor;
                        if (kb == 18)
                        {
                            Launcher::MoverPickSearch(q ? q : "");
                            const auto acts = Launcher::MoverActions(row);
                            fprintf(stderr, "[hub] test: %zu places, first %s\n", Launcher::Mover().pickList.size(), acts.empty() ? "-" : acts[0].c_str());
                            if (!Launcher::Mover().pickList.empty() && !getenv("SSR_EDIT_NOPICK")) Launcher::MoverDo(row, 0);
                        }
                        if (kb == 16 || kb == 17 || kb == 19) { fprintf(stderr, "[hub] test: typed in %s\n", Launcher::Focus().text.c_str()); if (getenv("SSR_EDIT_NOPICK")) keepKb = true; else Launcher::MoverDetailTyped(q ? q : "", kb); }
                    }
                }
                if (!strncmp(hb, "movepkivs", 9) && doAct("Set IVs")) { fprintf(stderr, "[hub] test: typed in %s\n", Launcher::Focus().text.c_str()); if (getenv("SSR_EDIT_NOPICK")) keepKb = true; else Launcher::MoverStatsTyped(q ? q : "", false); }
                if (!strncmp(hb, "movepkevs", 9) && doAct("Set EVs")) { fprintf(stderr, "[hub] test: typed in %s\n", Launcher::Focus().text.c_str()); if (getenv("SSR_EDIT_NOPICK")) keepKb = true; else Launcher::MoverStatsTyped(q ? q : "", true); }
                fprintf(stderr, "[hub] test: edit: %s\n", Launcher::Mover().msg.c_str());
                if (!keepKb) { Launcher::Focus().kbFor = 0; Launcher::Focus().dialog = 0; }
                if (Launcher::Mover().a)
                {
                    const auto mons = Launcher::MoverList();
                    if (row - Launcher::MOVER_FIRST < (int)mons.size())
                    {
                        const PokemonHub::Mon& mo = mons[row - Launcher::MOVER_FIRST];
                        const PokemonHub::MonDetails d = PokemonHub::Details(*Launcher::Mover().a, mo.box, mo.slot, "en");
                        fprintf(stderr, "[hub] test: now %s Lv %d @ %s: %s / %s / %s / %s\n", d.species.c_str(), d.level, d.item.c_str(), d.moves[0].c_str(), d.moves[1].c_str(), d.moves[2].c_str(), d.moves[3].c_str());
                        fprintf(stderr, "[hub] test: shiny %d, ball %s, pokerus %d, OT %s, met %s on %s Lv %d, %s, %s\n", (int)d.shiny, d.ball.c_str(), (int)d.pokerus, d.trainer.c_str(), d.met.c_str(), PokemonHub::MetDateText(*Launcher::Mover().a, mo.box, mo.slot).c_str(), d.metLevel, d.nature.c_str(), d.ability.c_str());
                        fprintf(stderr, "[hub] test: IVs %d %d %d %d %d %d, EVs %d %d %d %d %d %d\n", d.ivs[0], d.ivs[1], d.ivs[2], d.ivs[3], d.ivs[4], d.ivs[5], d.evs[0], d.evs[1], d.evs[2], d.evs[3], d.evs[4], d.evs[5]);
                    }
                }
            }
            if (!strncmp(hb, "moveimport", 10))
            {
                Launcher::HubEditingSet(true);
                Launcher::MoverOpenSaves();
                Launcher::Mover().importMenu = true;
                const auto acts = Launcher::MoverActions(1);
                const char* want = getenv("SSR_IMPORT_PICK");
                int pick = -1;
                for (size_t k = 0; k < acts.size(); k++) if (want && acts[k].find(want) != std::string::npos) pick = (int)k;
                fprintf(stderr, "[hub] test: import list %zu, pick %d\n", acts.size(), pick);
                if (pick >= 0) Launcher::MoverDo(1, pick);
                fprintf(stderr, "[hub] test: import: %s\n", Launcher::Mover().msg.c_str());
            }
            if (!strncmp(hb, "moveshowdown", 12)) Launcher::MoverDo(Launcher::MOVER_FIRST, 0);
            // (moveedit: the summary's EDIT open; moveeditivs: editing on and Max IVs done, in the test folder's copies.)
            if (!strncmp(hb, "moveedit", 8)) { Launcher::Mover().summary = true; Launcher::Focus().prow = Launcher::MOVER_FIRST; Launcher::MoverDo(Launcher::MOVER_FIRST, 1); }
            if (!strncmp(hb, "moveeditivs", 11)) { if (!Launcher::HubEditing()) Launcher::MoverDo(Launcher::MOVER_FIRST, 0); Launcher::MoverDo(Launcher::MOVER_FIRST, 0); }
            // (movebankname: the Bank's first box named "Favourites", as the keyboard does.)
#ifdef SSR_POKEMON_HUB
            // (movenick: the first Pokemon named "Sparky", editing on, as the keyboard does.)
            if (!strncmp(hb, "movenick", 8)) { Launcher::MoverOpenSaves(); Launcher::HubEditingSet(true); const auto mons = Launcher::MoverList(); if (!mons.empty()) { Launcher::Mover().nickBox = mons[0].box; Launcher::Mover().nickSlot = mons[0].slot; Launcher::MoverNicknamed("Sparky"); } Launcher::Focus().prow = Launcher::MOVER_FIRST; Launcher::Mover().summary = true; }
            if (!strncmp(hb, "movebankname", 12)) { Launcher::MoverOpenSaves(); Launcher::MoverBoxNamed("Favourites"); Launcher::Focus().prow = 1; }
#endif
#ifdef SSR_POKEMON_HUB
            // (movegrab: the left box's first Pokemon picked up, the right box's first place chosen; movegrabput: and put there.)
            if (!strncmp(hb, "movegrab", 8))
            {
                const auto mons = Launcher::MoverList();
                const int ln = Launcher::MoverLeftN();
                for (int k = 0; k < ln; k++) if (mons[k].species) { Launcher::MoverGridEnter(Launcher::MOVER_FIRST + k); break; }
                int to = Launcher::MOVER_FIRST + ln;
                for (int k = ln; k < (int)mons.size(); k++) if (!mons[k].species) { to = Launcher::MOVER_FIRST + k; break; }
                Launcher::Focus().prow = to;
                if (!strncmp(hb, "movegrabput", 11)) Launcher::MoverGridEnter(to);
                // (movegrabhere: put down in the left box's first free place instead, within one game.)
                if (!strncmp(hb, "movegrabhere", 12)) { int k2 = Launcher::MOVER_FIRST; for (int k = 0; k < ln; k++) if (!mons[k].species) { k2 = Launcher::MOVER_FIRST + k; break; } Launcher::Focus().prow = k2; Launcher::MoverGridEnter(k2); }
                fprintf(stderr, "test: boxes: %s\n", Launcher::Mover().msg.c_str());
            }
            // (movecell:n: the place n chosen.)
            if (!strncmp(hb, "movecell", 8)) { const char* q = strchr(hb + 8, '='); if (q) Launcher::Focus().prow = Launcher::MOVER_FIRST + atoi(q + 1); }
#endif
            // (movepick: the box's first three chosen; movepickdo: and moved together.)
            if (!strncmp(hb, "movepick", 8))
            {
                for (int r = 0; r < 3; r++) { const auto acts = Launcher::MoverActions(Launcher::MOVER_FIRST + r); for (size_t k = 0; k < acts.size(); k++) if (acts[k] == "Select") { Launcher::MoverDo(Launcher::MOVER_FIRST + r, (int)k); break; } }
                Launcher::Focus().prow = Launcher::MOVER_FIRST + 1;
                if (!strncmp(hb, "movepickrelease", 15))
                {
                    for (int step = 0; step < (strncmp(hb, "movepickreleaseask", 18) ? 2 : 1); step++)
                    {
                        const auto acts = Launcher::MoverActions(Launcher::MOVER_FIRST);
                        for (size_t k = 0; k < acts.size(); k++)
                            if ((step == 0 && acts[k].rfind("Release ", 0) == 0) || (step == 1 && acts[k].rfind("Yes, Release ", 0) == 0)) { Launcher::MoverDo(Launcher::MOVER_FIRST, (int)k); break; }
                    }
                    Launcher::Focus().prow = Launcher::MOVER_FIRST; Launcher::Focus().pact = 0;
                }
                if (!strncmp(hb, "movepickmenu", 12)) { Launcher::Focus().prow = Launcher::MOVER_FIRST; Launcher::Focus().pact = 0; } // (the first's actions shown)
                if (!strncmp(hb, "movepickcopy", 12)) { const auto acts = Launcher::MoverActions(Launcher::MOVER_FIRST); for (size_t k = 0; k < acts.size(); k++) if (acts[k].rfind("Copy ", 0) == 0) { Launcher::MoverDo(Launcher::MOVER_FIRST, (int)k); break; } }
                if (!strncmp(hb, "movepickdo", 10)) { const auto acts = Launcher::MoverActions(Launcher::MOVER_FIRST); for (size_t k = 0; k < acts.size(); k++) if (acts[k].find(" Selected To ") != std::string::npos) { Launcher::MoverDo(Launcher::MOVER_FIRST, (int)k); break; } }
            }
            if (!strncmp(hb, "movewall", 8))
            {
                const auto acts = Launcher::MoverActions(1);
                for (size_t k = 0; k < acts.size(); k++) if (acts[k] == (!strncmp(hb, "movewallprev", 12) ? "Previous Wallpaper" : "Next Wallpaper")) { Launcher::MoverDo(1, (int)k); break; }
            }
            if (!strncmp(hb, "movelock", 8) || !strncmp(hb, "moveunlock", 10))
            {
                const auto acts = Launcher::MoverActions(1);
                for (size_t k = 0; k < acts.size(); k++) if (acts[k] == (hb[4] == 'l' ? "Lock This Box" : "Unlock This Box")) { Launcher::MoverDo(1, (int)k); break; }
            }
            if (!strncmp(hb, "movesort", 8)) { Launcher::Mover().sortMenu = true; const auto acts = Launcher::MoverActions(1); for (size_t k = 0; k < acts.size(); k++) if (acts[k] == "Sort By Level") Launcher::MoverDo(1, (int)k); Launcher::Focus().prow = 1; if (!strncmp(hb, "movesortmenu", 12)) Launcher::Mover().sortMenu = true; }
            if (!strncmp(hb, "movepartymoved", 14)) { Launcher::Mover().box = -1; Launcher::MoverDo(Launcher::MOVER_FIRST, 0); }
            if (!strncmp(hb, "moveswapdo", 10)) Launcher::Mover().box = 0;
            if (!strncmp(hb, "moveswap", 8)) { const auto acts = Launcher::MoverActions(Launcher::MOVER_FIRST); for (size_t k = 0; k < acts.size(); k++) if (acts[k].rfind("Swap With", 0) == 0) Launcher::MoverDo(Launcher::MOVER_FIRST, (int)k); if (!strncmp(hb, "moveswapdo", 10)) Launcher::MoverDo(Launcher::MOVER_FIRST, 0); }
        }
        else if (!strcmp(hb, "code")) { std::lock_guard<std::mutex> l(H.m); H.busy = 1; H.code = "BQXW-KTRM"; H.url = "https://www.google.com/device"; }
        else
        {
            std::vector<std::string> paths;
            for (const Launcher::HubGame& g : Launcher::HubGames()) paths.push_back(g.path);
            Launcher::HubSyncJob(paths, -1);
            if (!strcmp(hb, "conflict") && !paths.empty())
            {
                std::lock_guard<std::mutex> l(H.m);
                CloudSaves::Result& r = H.results[paths[0]];
                r.outcome = CloudSaves::Outcome::Conflict;
                r.local.savedAt = (int64_t)time(nullptr) - 3600; r.local.device = "Windows PC";
                r.cloud.savedAt = (int64_t)time(nullptr) - 600; r.cloud.device = "Nintendo Switch";
                H.msg = "Synced. 1 changed on both: choose which to keep.";
            }
        }
    }
    // (SSR_LIST_DIALOG=n: a dialog open, for the test picture: 1 Remove Game, 2 Delete, 3 Rename.)
    int testBrowseDialog = 0;
    if (const char* dd = getenv("SSR_LIST_DIALOG")) { Launcher::Focus().dialog = atoi(dd); Launcher::Focus().text = "My HeartGold Run"; if (Launcher::Focus().dialog == 16) Launcher::OpenSortMenu(""); if (Launcher::Focus().dialog == 19 || Launcher::Focus().dialog == 20) testBrowseDialog = Launcher::Focus().dialog; }
    if (Launcher::Focus().dialog == 9) Launcher::OpenTabMenu(tab); // (test: 9 the shown tab's menu)
    if (const char* nt = getenv("SSR_LIST_NOTE")) note = nt; // (test: a message showing)
    if (const char* cs = getenv("SSR_TEST_COPYSAVES")) { std::string said; const int n = Launcher::CopySavesTo(fo.saves, cs, said); fprintf(stderr, "test: copysaves %d %s\n", n, said.c_str()); } // (test: SAVES FOLDER's copy)
    // (Tests: SSR_LIST_SAVES=game[,slot]: Manage Saves open on it; SSR_LIST_SAVESDO=row:n or slot:n, that done.)
    if (const char* sv = getenv("SSR_LIST_SAVES"))
    {
        const int gi = atoi(sv);
        if (gi >= 0 && gi < (int)games.size())
        {
            Launcher::ConfirmHack(games, (size_t)gi, fo.settings,
                                  [&fo](const Launcher::Game&, const std::string& name) { return fo.saves + "/" + name; });
            Launcher::OpenSaves(games[gi], fo.saves + "/" + games[gi].saveName);
            fprintf(stderr, "test: saves page for %s\n", Launcher::Saves().name.c_str());
            if (const char* k = strchr(sv, ',')) Launcher::Focus().pact = atoi(k + 1);
            if (const char* all = getenv("SSR_LIST_SAVESDO"))
            {
                // (Several, between |: row:n, slot:n, pick:<what a dialog row does>.)
                std::string rest = all;
                while (!rest.empty())
                {
                    const size_t bar = rest.find('|');
                    const std::string d = rest.substr(0, bar);
                    rest = bar == std::string::npos ? std::string() : rest.substr(bar + 1);
                    if (!d.compare(0, 4, "row:")) { Launcher::Focus().prow = atoi(d.c_str() + 4); Launcher::SavesEnter(atoi(d.c_str() + 4)); }
                    else if (!d.compare(0, 5, "slot:")) { Launcher::Focus().pact = atoi(d.c_str() + 5); Launcher::SavesSlotDo(atoi(d.c_str() + 5)); }
                    else if (!d.compare(0, 5, "pick:")) Launcher::SavesPick(d.substr(5));
                    fprintf(stderr, "test: saves %s: %s (request %s)\n", d.c_str(), Launcher::Saves().msg.c_str(), Launcher::Saves().request.c_str());
                    Launcher::Saves().request.clear();
                }
            }
        }
    }
    // (SSR_LIST_ITEM=n: the chosen game's menu row n chosen at once, for test pictures of its dialogs.)
    const char* testItem = listsShown == 1 ? getenv("SSR_LIST_ITEM") : nullptr;
    // (The game chosen last, if it is in that tab; else the tab's first. The games are in the
    // view's order.)
    if (selected < 0 || selected >= (int)games.size() || !Launcher::InTab(games, selected, tab))
    {
        selected = -1;
        for (size_t i = 0; i < games.size() && selected < 0; i++)
            if (Launcher::InTab(games, (int)i, tab)) selected = (int)i;
    }
    // L and R (Q and E, or a controller's shoulder buttons; a tap on a tab): the next tab, keeping
    // the chosen game if it is in it.
    // (why: said in game.log, with the tab.)
    bool onTabs = false; // the tabs chosen by the arrows (up from the first row of games)
    auto setTab = [&](int t, const char* why) {
        tab = (t + Launcher::TabCount()) % Launcher::TabCount();
        fprintf(stderr, "[launcher] tab %s (%s)\n", Launcher::TabName(tab), why);
        scroll = 0;
        follow = true;
        const Launcher::View v = view();
        if (v.SpotOf(selected) < 0) selected = Launcher::FirstIn(v);
        // (A tab without games: the arrows stay on the tabs, to go on to the next.)
        if (Launcher::FirstIn(v) < 0) onTabs = true;
        note.clear();
    };
    // Held directions repeat, as on the Switch.
    int held = 0, heldDir = 0;
    Uint32 lastScan = SDL_GetTicks();
    uint64_t lastFoldersStamp = RomFoldersStamp(fo);
    bool forceRescan = false;
    std::string glassKey;
    bool forceRedraw = true, needPresent = true, prevBgTask = false, wasGuide = false;
    bool settingsLabelsDirty = true, displayCfgDirty = true;
    int lastSettingsGroup = -999;
    size_t lastSettingsItems = 0;
    std::string lastSettingsQuery;
    uint64_t gamesEpoch = 0, lookEpoch = 0;
    bool quit = false, appBackgrounded = false;
    // The settings page (Launcher::SettingsPage): H, F1 or a controller's Y; Esc or B back.
    // (Touch: a finger pressed at downY, dragged far enough to scroll the page.)
    int downY = 0, downScroll = 0;
    GridScrollMotion gridMotion;
    bool pressed = false, dragging = false;
    int tapPlay = -1; // (the game a finger is on that was already chosen: played when it lifts)
    bool guide = false;
    Launcher::SettingsPage page;
    Menu setMenu;             // (the glass launcher: the page as the pause menu's settings pages)
    std::vector<int> setMap;
    // The keys and buttons changed in a game's CONTROLS (controls.h): A plays, B goes back, Y opens
    // the settings, the directions move, as they do in the game. Keys and buttons not changed
    // keep doing what they always did here.
    Controls::Bindings ctl;
    ctl.Load(fo.cfg);
    float trig[2] = {}; // (the triggers as last seen: one pushed past half way is a press)
    // The title band's SETTINGS (and BACK on the settings page) can be chosen like a game: up
    // from the top row (the first option), then A.
    bool onSettings = false, onBack = false; // (the title band's SETTINGS / BACK: by the D-pad)
    auto toggleGuide = [&]() {
        guide = !guide;
        onBack = false;
        if (guide) { page.Open(fo.cfg); settingsLabelsDirty = true; }
        forceRedraw = true;
    };
    // (SSR_LIST_GUIDE=n: the settings open, on group n (-1: the list of groups), for the test picture.)
    if (const char* gd = getenv("SSR_LIST_GUIDE")) { guide = true; page.Open(fo.cfg); if (atoi(gd) >= 0) page.Enter(atoi(gd)); }
    // (Tests: SSR_TEST_SETTINGS_IO=export or import, as if chosen.)
    if (const char* io = getenv("SSR_TEST_SETTINGS_IO")) fprintf(stderr, "[test] settings %s: %s\n", io, (io[0] == 'i' ? ImportSettings(fo.cfg) : ExportSettings(fo.cfg)).c_str());
    // (SSR_LIST_SETSEARCH=words: SEARCH SETTINGS' results for them; "#kb": its keyboard open, for the test pictures.)
    if (const char* ss = getenv("SSR_LIST_SETSEARCH"))
    {
        if (!strcmp(ss, "#kb")) { guide = false; Launcher::Focus().kbFor = 7; Launcher::Focus().text = "turbo"; Launcher::Focus().dialog = 3; Launcher::Focus().drow = 0; }
        else { guide = true; page.Open(fo.cfg); Launcher::SettingsQuery() = ss; page.Search(ss); }
    }
    // KEYS AND BUTTONS (the settings page's CONTROLS): each action's key or controller button,
    // changed as in the pause menu (main.cpp): choose one, then press what it should be (ESC or 5
    // seconds: as it was). Kept in the settings file's map_ lines (Controls::Bindings::SaveTo).
    bool keysOpen = false, keysKeyboard = false;
    int keysCapture = -1;
    Uint32 keysUntil = 0;
    Menu keysMenu;
    const int keysFirst = 1, keysReset = keysFirst + Controls::COUNT, keysBack = keysReset + 1;
    auto keysStyle = [&]() { return Controls::StyleOf(pads.empty() ? nullptr : pads[0]); };
    auto keysBuild = [&]() {
        keysMenu.items.clear();
        keysMenu.items.push_back({ "CHANGING", keysKeyboard ? "KEYBOARD" : "CONTROLLER" });
        for (int a = 0; a < Controls::COUNT; a++)
            keysMenu.items.push_back({ Controls::ActionName(a),
                keysCapture == a ? std::string("PRESS A KEY OR BUTTON")
                : keysKeyboard ? Controls::KeyName(ctl.Key(a)) : Controls::InputName(ctl.Pad(a, ctl.byLabel), keysStyle()) });
        keysMenu.items.push_back({ "RESET ALL", "" });
        keysMenu.items.push_back({ "BACK", "" });
    };
    auto keysSaved = [&]() {
        ctl.SaveTo(fo.cfg);
        page.Open(fo.cfg, true); // (the settings page's copy of the file, so it keeps these)
        keysBuild();
    };
    auto keysActivate = [&](int row) {
        if (row == 0) keysKeyboard = !keysKeyboard;
        else if (row >= keysFirst && row < keysReset)
        {
            keysCapture = row - keysFirst;
            keysUntil = SDL_GetTicks() + 5000;
        }
        else if (row == keysReset)
        {
            ctl.Reset();
            keysSaved();
        }
        else if (row == keysBack) keysOpen = false;
        keysBuild();
    };
    // What is pressed while KEYS AND BUTTONS is up: a key or button to give (in = Controls::IN_*,
    // or -1 for a key), else moving through it. True if it was taken.
    auto keysInput = [&](int sc, int in) {
        if (!keysOpen) return false;
        if (keysCapture >= 0)
        {
            // (Waiting for a controller button: Android handhelds (Ayn Thor, Retroid Pocket) send their
            // SELECT as the system's Back key; it is SELECT here rather than "leave it as it was" (#276).)
            if (sc == SDL_SCANCODE_AC_BACK && !keysKeyboard) { ctl.SetPad(keysCapture, Controls::IN_BACK, ctl.byLabel); keysCapture = -1; keysSaved(); }
            else if (sc == SDL_SCANCODE_ESCAPE || sc == SDL_SCANCODE_AC_BACK) keysCapture = -1;
            // (Whichever is pressed: a key changes the keyboard's, a button the controller's. With a controller
            // in, CHANGING starts on CONTROLLER, and a key pressed for an action did nothing (Discord, 4 Dec).)
            else if (sc > 0) { keysKeyboard = true; ctl.SetKey(keysCapture, sc); keysCapture = -1; keysSaved(); }
            else if (in >= 0) { keysKeyboard = false; ctl.SetPad(keysCapture, in, ctl.byLabel); keysCapture = -1; keysSaved(); }
            keysBuild();
            return true;
        }
        MenuInput nav;
        const int act = in >= 0 ? (ctl.PadCustom() ? ctl.ActionOfPad(in, ctl.byLabel)
                                   : in == Controls::IN_A ? Controls::A : in == Controls::IN_B ? Controls::B
                                   : in == Controls::IN_UP ? Controls::UP : in == Controls::IN_DOWN ? Controls::DOWN
                                   : in == Controls::IN_LEFT ? Controls::LEFT : in == Controls::IN_RIGHT ? Controls::RIGHT : -1)
                      : -1;
        nav.up = sc == SDL_SCANCODE_UP || act == Controls::UP;
        nav.down = sc == SDL_SCANCODE_DOWN || act == Controls::DOWN;
        nav.left = sc == SDL_SCANCODE_LEFT || act == Controls::LEFT;
        nav.right = sc == SDL_SCANCODE_RIGHT || act == Controls::RIGHT;
        nav.accept = sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_KP_ENTER || act == Controls::A || act == Controls::START;
        nav.back = sc == SDL_SCANCODE_ESCAPE || sc == SDL_SCANCODE_AC_BACK || act == Controls::B || act == Controls::SELECT;
        if (nav.back) { keysOpen = false; return true; }
        int dir = 0;
        const int hit = keysMenu.Update(nav, dir);
        if (hit >= 0) keysActivate(hit);
        return true;
    };
    // RETROACHIEVEMENTS' ACCOUNT (the settings page): LOG IN typed here as in the pause menu (the
    // user name, then the password, shown only as a count), sent on a thread of its own
    // (Achievements::LoginForToken); the name and token kept in the settings file as the pause
    // menu keeps them (ra_user=, ra_token=), with ra=1. Chosen when logged in: LOG OUT.
    struct RaLogin
    {
        std::atomic<bool> busy { false }, done { false };
        bool ok = false;
        std::string user, token, error;
    };
    std::shared_ptr<RaLogin> raState = std::make_shared<RaLogin>();
    bool raOpen = false;
    int raField = 0; // 0 the user name, 1 the password
    std::string raUser, raPass, raNote;
    Menu raMenu;
    auto raBuild = [&]() {
        raMenu.items.clear();
        std::string u = raUser.size() > 18 ? raUser.substr(0, 18) : raUser;
        raMenu.items.push_back({ "USER NAME", (u.empty() ? std::string("...") : u) + (raField == 0 ? "_" : ""), true });
        raMenu.items.push_back({ "PASSWORD", std::to_string(raPass.size()) + " CHARACTERS" + (raField == 1 ? "_" : ""), true });
        raMenu.items.push_back({ raState->busy ? "LOGGING IN..." : "LOG IN", "" });
        raMenu.items.push_back({ "CANCEL", "" });
        if (!raState->busy) raMenu.selected = std::min(raMenu.selected, 3);
    };
    auto raAccountShown = [&]() -> std::string {
        if (raState->busy) return "LOGGING IN...";
        const std::string user = Launcher::ConfigValue(fo.cfg, "ra_user");
        if (!Launcher::ConfigValue(fo.cfg, "ra_token").empty())
        {
            std::string u = user.size() > 14 ? user.substr(0, 14) : user;
            for (char& c : u) c = (char)toupper((unsigned char)c);
            return "LOG OUT " + u;
        }
        return "LOG IN";
    };
    auto raClose = [&]() {
        raOpen = false;
        std::fill(raPass.begin(), raPass.end(), '\0');
        raPass.clear();
        SDL_StopTextInput();
    };
    auto raSubmit = [&]() {
        if (raState->busy) return;
        if (raUser.empty()) { raField = 0; raNote = "TYPE YOUR USER NAME"; return; }
        if (raPass.empty()) { raField = 1; raNote = "TYPE YOUR PASSWORD"; return; }
        raNote = "LOGGING IN...";
        raState = std::make_shared<RaLogin>();
        raState->busy = true;
        std::shared_ptr<RaLogin> st = raState;
        const std::string user = raUser, pass = raPass;
        std::fill(raPass.begin(), raPass.end(), '\0');
        raPass.clear();
        std::thread([st, user, pass]() {
            std::string error;
            st->ok = Achievements::LoginForToken(user, pass, std::string("PokemonDSWidescreen/") + SSR_RA_VERSION, st->user, st->token, st->error);
            st->busy = false;
            st->done = true;
        }).detach();
        raBuild();
    };
    // The login's answer, looked at each pass.
    auto raPoll = [&]() {
        if (!raState->done) return;
        raState->done = false;
        if (raState->ok)
        {
            SetConfigValues(fo.cfg, { { "ra", "1" }, { "ra_user", raState->user }, { "ra_token", raState->token } });
            page.Open(fo.cfg, true);
            raNote.clear();
            raClose();
        }
        else
        {
            std::string err = raState->error;
            for (char& c : err) c = (char)toupper((unsigned char)c);
            raNote = "LOGIN FAILED: " + err;
            raField = 1;
            raBuild();
        }
    };
    auto raActivate = [&](int row) {
        if (row == 0 || row == 1) raField = row;
        else if (row == 2) raSubmit();
        else if (row == 3) raClose();
        if (raOpen) raBuild();
    };
    // The list's look (GAME LIST on the settings page: COLOUR, BACKGROUND), read again when one
    // of them changes or the ROM folder (where a phone's picture is) does.
    Launcher::Theme theme;
    Launcher::Background background;
    Launcher::LoadLook(fo.cfg, fo.art, theme, background);
    auto change = [&](int d) {
        const char* key = page.Change(d);
        settingsLabelsDirty = true;
        displayCfgDirty = true;
        forceRedraw = true;
        if (key && !strncmp(key, "list_", 5)) { Launcher::LoadLook(fo.cfg, fo.art, theme, background); lookEpoch++; }
        if(key && !strcmp(key,"list_sort"))reorderLibrary();
        if(key && !strcmp(key,"!favourite"))toggleFavourite();
        if (key && (!strcmp(key, "!settings_export") || !strcmp(key, "!settings_import")))
        {
            const bool imp = key[10] == 'i';
            const int g = page.group, sel = page.selected;
            const std::string said = imp ? ImportSettings(fo.cfg) : ExportSettings(fo.cfg);
            if (imp)
            {
                page.Open(fo.cfg, true);
                if (g == Launcher::SettingsPage::kSearchGroup) page.Search(Launcher::SettingsQuery()); else page.Enter(g);
                page.selected = std::max(0, std::min(sel, (int)page.items.size() - 1));
                Launcher::LoadLook(fo.cfg, fo.art, theme, background); lookEpoch++; reorderLibrary();
            }
            if (page.selected < (int)page.items.size() && !page.items[page.selected].values.empty()) page.items[page.selected].values[0].second = said;
            return;
        }
        if (key && !strcmp(key, "!roms_folder") && Launcher::CanChooseRomFolder()) { pickRomFolder(); return; }
#if (defined(_WIN32) || defined(__linux__)) && !defined(__ANDROID__)
        if (key && !strcmp(key, "!more_roms")) { pickMoreRoms(); return; }
#endif
        if (key && !strcmp(key, "!cover_key")) { guide = false; Launcher::GlassFocus& K = Launcher::Focus(); K.kbFor = 8; K.text = Launcher::ConfigValue(fo.cfg, "sgdb_key"); K.dialog = 3; K.drow = 0; StartListKeyboard(); return; }
        if (key && !strcmp(key, "!search")) { guide = false; Launcher::GlassFocus& K = Launcher::Focus(); K.kbFor = 7; K.text = Launcher::SettingsQuery(); K.dialog = 3; K.drow = 0; StartListKeyboard(); return; }
        if (key && !strcmp(key, "!setup")) { if (guide) toggleGuide(); Launcher::Focus().page = -1; Launcher::Focus().side = -1; Launcher::OpenSetup(0); return; }
        if (key && !strcmp(key, "!ra_login"))
        {
            if (raState->busy) return;
            if (!Launcher::ConfigValue(fo.cfg, "ra_token").empty())
            {
                // LOG OUT: the token forgotten here (the pause menu's LOG OUT does the same).
                SetConfigValues(fo.cfg, { { "ra_token", "" } });
                page.Open(fo.cfg, true);
                return;
            }
            raOpen = true;
            raField = 0;
            raUser = Launcher::ConfigValue(fo.cfg, "ra_user");
            raPass.clear();
            raNote.clear();
            raMenu.selected = raUser.empty() ? 0 : 1;
            if (!raUser.empty()) raField = 1;
            SDL_StartTextInput();
            raBuild();
            return;
        }
        if (key && !strcmp(key, "!keys"))
        {
            ctl.Load(fo.cfg);
            keysOpen = true;
            keysCapture = -1;
            keysKeyboard = pads.empty() && joys.empty();
            keysMenu.selected = keysFirst;
            keysMenu.open = true;
            keysBuild();
            return;
        }
#if !defined(SSR_PHONE) && !defined(__SWITCH__)
        // DESKTOP SHORTCUTS: made at once; what came of it shown as the option's value.
        if (key && !strcmp(key, "!shortcuts"))
        {
            std::string where;
            const int made = Shortcuts::Make(fo.dir, games, where);
            page.items[page.selected].values[0].second =
                games.empty() ? "NO GAMES YET" : made > 0 ? std::to_string(made) + " MADE " + where : "FAILED: " + where;
            return;
        }
#endif
#if !defined(SSR_PHONE) && !defined(__SWITCH__) && !defined(__APPLE__)
        // STEAM LAUNCHER: add or take out Fulldex itself; the value says what happened.
        if (key && !strcmp(key, "!steam_launcher"))
        {
            page.items[page.selected].values[0].second = SteamShortcuts::LauncherDo();
            return;
        }
        if (key && !strcmp(key, "!steam_refresh"))
        {
            page.items[page.selected].values[0].second = SteamShortcuts::RefreshAccount(fo.cfg);
            return;
        }
#endif
#if !defined(__ANDROID__) && !defined(SSR_IOS)
        // SAVES FOLDER: a folder of the player's own (copied into, nothing replaced), used from the next start; again: back beside the ROMs.
        if (key && !strcmp(key, "!saves_folder"))
        {
            std::string& shown = page.items[page.selected].values[0].second;
            if (!Launcher::ConfigValue(fo.cfg, "saves_folder").empty()) { SetConfigValues(fo.cfg, { { "saves_folder", "" } }); shown = "BESIDE THE ROMS FROM THE NEXT START"; return; }
#ifdef _WIN32
            const std::string dir = PickFolder(window);
            if (dir.empty()) return;
            std::string said;
            const int copied = Launcher::CopySavesTo(fo.saves, dir, said);
            if (copied < 0) { shown = said; return; }
            SetConfigValues(fo.cfg, { { "saves_folder", dir } });
            fprintf(stderr, "[launcher] saves folder: %s (%d files copied from %s)\n", dir.c_str(), copied, fo.saves.c_str());
            shown = std::to_string(copied) + " FILES COPIED: USED FROM THE NEXT START";
#else
            shown = "SET SAVES_FOLDER= IN SETTINGS.CFG";
#endif
            return;
        }
#endif
        // FOLDERS of the player's own: SAVE STATES, CHEATS, SETTINGS (and SAVES on a phone): chosen, or
        // chosen again to go back to FullDex's own.
        if (key && (!strcmp(key, "!states_folder") || !strcmp(key, "!cheats_folder") || !strcmp(key, "!settings_folder")
#if defined(__ANDROID__) || defined(SSR_IOS)
                    || !strcmp(key, "!saves_folder")
#endif
                   ))
        {
            const std::string kind(key + 1, strlen(key) - 8), cfgKey = kind + "_folder";
            std::string& shown = page.items[page.selected].values[0].second;
            if (kind == "saves" ? OwnSavesFolder(fo) : !Launcher::ConfigValue(fo.cfg, cfgKey.c_str()).empty())
            {
                SetConfigValues(fo.cfg, { { cfgKey, "" } });
#ifdef SSR_IOS
                IosForgetFolder(kind.c_str());
#endif
                ResolveFolders(fo, false);
                Launcher::LoadTabs(fo.settings);
                Launcher::BuildRomList(games, fo.settings);
                shown = "FULLDEX'S AGAIN (YOUR FOLDER'S FILES STAY THERE)";
                return;
            }
#ifdef __ANDROID__
            PendingPick() = kind;
            JavaVoidStringArg("chooseFolderFor", kind);
            shown = "CHOOSE THE FOLDER...";
#elif defined(SSR_IOS)
            // (iOS's Files picker answers later: IosPickEvent)
            IosPick(kind == "states" ? IOS_PICK_STATES_FOLDER : kind == "cheats" ? IOS_PICK_CHEATS_FOLDER : kind == "saves" ? IOS_PICK_SAVES_FOLDER : IOS_PICK_SETTINGS_FOLDER);
#else
            const std::string dir = PickAnyFolder(window, kind);
            shown = dir.empty() ? "NO FOLDER CHOSEN (NO PICKER? SET " + cfgKey + "= IN SETTINGS.CFG)" : UseOwnFolder(fo, kind, dir, games);
#endif
            return;
        }
        // FOLDERS: TIDY or AS BEFORE (folders.h), the files moved at once, carefully.
        if (key && !strcmp(key, "!folders"))
        {
            page.items[page.selected].values[0].second = SwitchFolders(fo, games);
            return;
        }
#if SDL_VERSION_ATLEAST(2, 0, 14)
        if (key && !strcmp(key, "!releases"))
        {
            if (SDL_OpenURL(Launcher::kReleasesUrl) != 0) fprintf(stderr, "[launcher] could not open the release page: %s\n", SDL_GetError());
            return;
        }
#endif
#ifdef __ANDROID__
        if (key && !strcmp(key, "!updates")) { JavaVoid("checkUpdates"); return; }
#elif defined(SSR_UPDATER)
        // CHECK FOR UPDATES: checks, then installs (Windows, Linux) or opens the release's page.
        if (key && !strcmp(key, "!updates"))
        {
            const std::string url = Updater::Choose();
#if SDL_VERSION_ATLEAST(2, 0, 14)
            if (!url.empty() && SDL_OpenURL(url.c_str()) != 0) fprintf(stderr, "[launcher] could not open %s: %s\n", url.c_str(), SDL_GetError());
#endif
            return;
        }
#endif
        // (BORDERLESS FULLSCREEN applies to this window too, as F11 does.)
        if (key && !strcmp(key, "fullscreen"))
        {
            int w = 0, h = 0;
            fullscreen = ConfigFullscreen(fo.cfg, w, h);
            SDL_SetWindowFullscreen(window, fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
        }
    };
    std::function<void()> savesRequestFn; // (savesRequest, below: what Manage Saves leaves to do)
    auto launchSelected = [&]() {
        if (games.empty() || selected < 0 || selected >= (int)games.size()) return;
#if defined(SSR_N3DS_PC) || defined(SSR_N3DS_IOS)
        // Omega Ruby and Alpha Sapphire: their code is made once from the dump (n3ds.h), the list
        // staying open and saying how it goes; then they play.
        if (games[selected].platform == Launcher::N3DS && !games[selected].comingSoon)
        {
#ifdef SSR_N3DS_PC
            // (Play (Emulator): FullDex's 3DS emulator plays it, built or not, another game building or not.)
            if (Launcher::PlayWithEmulatorOnce() && N3ds::EmuHere() && !games[selected].hack) { result = selected; quit = true; return; }
            Launcher::PlayWithEmulatorOnce() = false;
#endif
            if (N3ds::Busy())
            {
                const std::string rom = games[selected].rom;
                if (!N3ds::Prepared(games[selected]) && rom != N3dsPrepRom())
                {
                    if (std::find(N3dsQueue().begin(), N3dsQueue().end(), rom) == N3dsQueue().end()) N3dsQueue().push_back(rom);
                    N3dsQueued() = true;
                    note = "QUEUED: IT BUILDS WHEN THE ONE BEFORE IS DONE";
                    return;
                }
                note = N3ds::Status(); if (note.empty()) note = "ONE GAME IS BEING PREPARED: WAIT FOR IT TO FINISH"; return;
            }
            if (!N3ds::Prepared(games[selected]))
            {
#ifdef SSR_N3DS_PC
                // (Not built yet, the emulator here: get it ready now, or play now in the emulator.)
                if (N3ds::EmuHere() && !games[selected].hack)
                {
                    Launcher::GlassFocus& F = Launcher::Focus();
                    F.dialog = 23; F.drow = 0;
                    F.dTitle = "Get " + N3ds::SetupName(games[selected].name) + " Ready";
                    F.dMsg = "A one-time step so it runs at full speed.  This PC does it in 5 to 10 minutes.  Until then it can play through the emulator, without widescreen or 60 fps.";
                    F.dItems = { "Get It Ready Now (5 To 10 Minutes)", "Play Now With The Emulator" };
                    F.dPaths = { "#build", "#emu" };
                    return;
                }
#endif
                N3dsPrepRom() = games[selected].rom; N3ds::StartPrepare(fo.dir, games[selected]); note.clear(); return;
            }
            result = selected;
            quit = true;
            return;
        }
#elif defined(__ANDROID__)
        // English Emerald with the code Put On My Phone made (BPEE.so in a ROM folder): played natively, in
        // its own screen (EmeraldActivity), with the same save the emulator uses.
        if (Launcher::NativeGbaBuildable(games[selected]) && !N3ds::EmeraldPhoneCode().empty())
        {
            const Launcher::Game& g = games[selected];
            EmeraldPhonePlay(g, !g.folder.empty() ? g.folder + "/" + g.saveName : fo.saves + "/" + g.saveName);
            std::string name = Launcher::TitleCase(g.name);
            for (char& c : name) c = (char)toupper((unsigned char)c);
            note = "STARTING " + name;
            return;
        }
        // Omega Ruby and Alpha Sapphire, inside the app (the Omega Ruby kit): the dump copied into the
        // app once, then each time the game's own screen, the list waiting behind it.
        if (games[selected].platform == Launcher::N3DS && !games[selected].comingSoon)
        {
            const Launcher::Game& g = games[selected];
            std::string name = Launcher::TitleCase(g.name);
            for (char& c : name) c = (char)toupper((unsigned char)c);
            if (JavaBool("threeDsBusy")) { note = JavaString("threeDsNote"); if (note.empty()) note = "WAIT FOR " + name + " TO FINISH"; return; }
            // (Not built yet, no game code from a PC in the ROM folders and never asked: how to get it
            // ready, or play now with the emulator.)
            if (!g.built && !N3ds::PhoneCodes().count(N3ds::IdOf(g)) && !Launcher::ReadPairs(fo.settings + "/fulldex-3ds-asked.txt").count(N3ds::IdOf(g)))
            {
                Launcher::GlassFocus& F = Launcher::Focus();
                const std::string nm = N3ds::SetupName(g.name);
                F.dialog = 22; F.drow = 0;
                F.dTitle = "Get " + nm + " Ready";
                F.dMsg = "A one-time step so it runs at full speed.  A Windows PC does it in 5 to 10 minutes; this phone in about 25 (keep it plugged in, it gets warm).  Until then it plays through an emulator: slower, and busy scenes can stutter.";
                F.dItems = { "With A Windows PC (Recommended)", "On This Phone (About 25 Minutes)", "Play Now With The Emulator" };
                F.dPaths = { "#pc", "#phone", "#play" };
                return;
            }
            if (!N3ds::Added(g))
            {
                double needGb = 0;
                char gb[16];
                if (!N3ds::RoomFor(g, fo.dir, needGb)) { snprintf(gb, sizeof gb, "%.1f", needGb); note = "NOT ENOUGH SPACE: " + name + " NEEDS " + gb + " GB FREE ON THE PHONE"; return; }
                // (Copied in once; it starts by itself when the copy is done.)
                JavaStringArg("threeDsAdd", g.rom);
                N3dsAutoPlay() = g.folder;
                note = "ADDING " + name + " TO FULLDEX (ONE TIME, ABOUT " + N3ds::DumpGb(g) + " GB): IT STARTS WHEN READY";
                return;
            }
            N3ds::SyncSave(g, fo.saves + "/" + g.saveName, true); // (a save brought in since the list was made)
            JavaStringArg("threeDsPlay", N3ds::IdOf(g));
            note = "STARTING " + name;
            return;
        }
#endif
        if (Playable(fo, games[selected]))
        {
            // (A ROM not yet checked is, now: a hack plays with a save of its own.)
            Launcher::ConfirmHack(games, (size_t)selected, fo.settings,
                                  [&fo](const Launcher::Game&, const std::string& name) { return fo.saves + "/" + name; });
            if (Launcher::SavesPlayCheck(games[selected], fo.saves + "/" + games[selected].saveName)) return; // (a save with a problem: says so first)
            note = PrepareLaunch(games[selected]);
            if (!note.empty()) { fprintf(stderr, "[launcher] launch blocked: %s: %s\n", games[selected].rom.c_str(), note.c_str()); return; }
            result = selected;
            quit = true;
        }
        else
            note = games[selected].comingSoon ? games[selected].name + (games[selected].addRom ? (games[selected].platform == Launcher::DS ? ": ADD YOUR DS ROM TO YOUR ROMS FOLDER" : ": ADD YOUR .3DS DUMP TO YOUR ROMS FOLDER") : ": COMING SOON")
                 : !games[selected].problem.empty() ? "PATCH: " + games[selected].problem
                 : games[selected].encryptedDump ? std::string("THIS COPY OF THE GAME IS STILL ENCRYPTED, SO IT CAN'T START: USE A DECRYPTED COPY OF YOUR DUMP")
                 : games[selected].known ? "THIS DOWNLOAD DOES NOT HAVE THIS GAME" : "THIS GAME IS NOT ONE THAT THIS PLAYS";
    };
    auto choose = [&]() {
        gridMotion.Stop();
        if (guide && onBack)
        {
            // (BACK: from a group to the groups, from the groups to the list.)
            if (page.Back()) onBack = false;
            else toggleGuide();
            return;
        }
        if (guide)
        {
            // (A opens a link/page. Toggles and pickers have no select step: their shown value is
            // the selection, changed with Left/Right.)
            if (!page.items.empty())
            {
                const int sel = std::max(0, std::min(page.selected, (int)page.items.size() - 1));
                const Launcher::Setting& s = page.items[sel];
                (void)s; change(1); // (A still turns a toggle over and steps a picker on, as players are used to)
            }
            return;
        }
        // The glass launcher: A on a section of the sidebar, or on the banner's buttons.
        if (Launcher::Glassy(canvas))
        {
            Launcher::GlassFocus& F = Launcher::Focus();
            // (A page open (ROMs, Hub, Settings...): the tab bar under it isn't what A is on. A tab chosen before the page
            // opened left onTabs set, so a tap on ROMs' Choose ROMs Folder opened that tab's menu.)
            if (F.page >= 0 && F.side < 0) onTabs = false;
            if (onTabs && F.onSort && F.tool == 4) { Launcher::ToggleSnowFalling(); return; } // (SNOW_TOGGLE: the snowflake)
            if (onTabs && F.onSort && F.tool == 1 && !Launcher::TabHidden().empty()) { Launcher::OpenPlusMenu(); return; } // (+: new, or one hidden shown)
            if (onTabs && F.onSort && F.tool != 3)
            {
                // (The tab bar's + and Search: the keyboard, for a new tab or the search.)
                F.kbFor = F.tool == 1 ? 1 : 2;
                F.kbRom.clear();
                F.text = F.tool == 2 ? Launcher::SearchText() : std::string();
                F.dialog = 3; F.drow = 0; StartListKeyboard();
                return;
            }
#ifdef SSR_IOS
            if (onTabs && !F.onSort && Launcher::AddRomsShown() && std::none_of(games.begin(), games.end(), [](const Launcher::Game& g) { return !g.comingSoon; })) { if (!IosPickRoms()) Launcher::OpenSetup(5); return; }
#else
            if (onTabs && !F.onSort && Launcher::AddRomsShown() && std::none_of(games.begin(), games.end(), [](const Launcher::Game& g) { return !g.comingSoon; })) { Launcher::OpenSetup(5); return; }
#endif
            if (onTabs && !F.onSort) { Launcher::OpenTabMenu(tab); return; } // (a tab: move, hide; one of your own also rename, delete)
            if (onTabs && F.onSort)
            {
                // (Sort on the tab bar: a menu of the orders; what is chosen is kept in the settings as SORT is.)
                Launcher::OpenSortMenu(Launcher::ConfigValue(fo.cfg, "list_sort"));
                return;
            }
            // (A in a page's list: Report A Bug and Website open in the browser.)
            if (F.page >= 0 && F.side < 0)
            {
                if (F.page == Launcher::SIDE_ROMS)
                {
                    // (The ROMs page: A on the list goes to the chosen ROM's actions; on those, does it.)
                    const std::vector<Launcher::Game>& roms = Launcher::RomList();
                    if (F.pact < 0) { if (Launcher::RomActions() > 0) F.pact = 0; return; }
                    if (Launcher::CanChooseRomFolder() && F.pact == 0)
                    {
                        pickRomFolder();
                        return;
                    }
                    if (F.prow < 0 || F.prow >= (int)roms.size()) return;
                    const std::string rom = roms[F.prow].rom;
                    const bool was = roms[F.prow].hidden;
                    if (F.pact == (Launcher::CanChooseRomFolder() ? 1 : 0))
                    {
                        const bool ok = Launcher::SetPair(fo.settings + "/fulldex-hidden.txt", rom, was ? "" : "1");
                        games = FindGames(fo, artCache);
                        Launcher::BuildRomList(games, fo.settings);
                        reorderLibrary();
                        note = !ok ? "COULD NOT SAVE THE LIST" : was ? "BACK IN THE LIST" : "HIDDEN FROM THE LIST";
                    }
                    else if (F.pact == (Launcher::CanChooseRomFolder() ? 2 : 1))
                    {
                        // (SAVE FOLDER: the next game folder, the list read again so the save is found there.)
                        note = Launcher::RomSaveFolderNext(roms[F.prow]);
                        games = FindGames(fo, artCache);
                        Launcher::BuildRomList(games, fo.settings);
                        reorderLibrary();
                    }
                    else
                    {
                        std::string url = "file:///" + rom.substr(0, rom.find_last_of("/\\"));
                        for (char& ch : url) if (ch == '\\') ch = '/';
                        if (SDL_OpenURL(url.c_str()) != 0) fprintf(stderr, "[launcher] could not open %s: %s\n", url.c_str(), SDL_GetError());
                    }
                    return;
                }
                if (F.page == Launcher::SIDE_LAUNCHER)
                {
                    // (Your Picture just chosen: the system's picker for it.)
                    const int ld = Launcher::LookDo(F.prow, 1);
                    if (ld == 2) StartListKeyboard(); // (My Themes: the theme's name)
#ifdef _WIN32
                    if (ld == 4) { const std::string zip = PickZipFile(window); if (!zip.empty()) Launcher::ThemeImport(zip); }
#endif
#ifdef SSR_IOS
                    if (ld == 4) IosPick(IOS_PICK_THEME); // (iOS's Files picker: ios_import.mm)
#endif
                    if (ld == 3)
                    {
#ifdef _WIN32
                        const std::string path = PickPictureFile(window);
                        if (!path.empty() && !Launcher::LookAddPicture(path)) note = "COULD NOT USE THAT PICTURE";
#endif
#ifdef SSR_IOS
                        IosPick(IOS_PICK_LOOK); // (Photos: ios_import.mm)
#endif
                    }
                    return;
                }
                if (F.page == Launcher::SIDE_HUB)
                {
                    // (The Hub: A on the list goes to the chosen row's actions; on those, does it.)
                    if (F.pact < 0)
                    {
                        if (Launcher::HubEnter(F.prow)) { if (savesRequestFn) savesRequestFn(); return; }
                        if (!Launcher::HubActions(F.prow).empty()) F.pact = 0;
                        else if (Launcher::HubTop() && F.prow == 3 && SDL_OpenURL(Launcher::kDiscordUrl) != 0) fprintf(stderr, "[launcher] could not open Discord: %s\n", SDL_GetError());
                        return;
                    }
                    const std::string said = Launcher::HubDo(F.prow, F.pact);
                    if (!said.empty()) note = said;
                    if (F.dialog == 3) StartListKeyboard(); // (the Trade page's code)
                    return;
                }
                if (F.page == Launcher::SIDE_ABOUT && F.prow == 0) { Launcher::OpenSupportAsk(); return; } // (Buy Me A Coffee or PayPal)
                const std::string url = Launcher::PageUrl(F.page, F.prow);
                if (url == Launcher::kDiagnosticsUrl) { note = copyDiagnostics(); return; }
                if (!url.empty() && SDL_OpenURL(url.c_str()) != 0) fprintf(stderr, "[launcher] could not open %s: %s\n", url.c_str(), SDL_GetError());
                return;
            }
            if (F.side >= 0)
            {
                if (F.side == Launcher::SIDE_SETTINGS) toggleGuide();
                else if (Launcher::OpenSide(F.side)) {}
                else note = std::string(Launcher::SideName(F.side)) + ": COMING SOON";
                return;
            }
            if (F.banner == 2 && F.popup < 0)
            {
                // (Game Options: the selected game's menu, keeping the Game Options focus. The
                // pointer, the grid selection, and the keyboard/gamepad all land here.)
                // (nothing chosen in the list, as on an empty Home: the game the banner shows, else the first one)
                if (selected < 0 || selected >= (int)games.size()) { const int cg = Launcher::ContinueGame(games, selected, tab); selected = cg >= 0 ? cg : Launcher::FirstIn(view()); }
                if (selected >= 0 && selected < (int)games.size())
                {
                    F.banner = 2;
                    F.popup = 0;
                    if (selected >= 0 && selected < (int)games.size()) Launcher::SetPopupFlags(games[selected]);
#if defined(_WIN32) || defined(FULLDEX_NATIVE_PC_LINUX)
                    Launcher::PopupEmu3ds() = Launcher::Popup3ds() && N3ds::EmuHere(); // (Play (Emulator), item 15)
#endif
#ifdef __ANDROID__
                    Launcher::PopupGl() = games[selected].platform == Launcher::N3DS && !games[selected].comingSoon && JavaBool("threeDsCanForceOpenGl");
#endif
                    follow = true;
                }
                return;
            }
            bool direct = false; // (Continue, or Play in the game's menu: played at once)
            if (F.banner == 1)
            {
                F.banner = 0;
                direct = true;
                const int cg = Launcher::ContinueGame(games, selected, tab);
                if (cg >= 0) selected = cg;
            }
            if (F.popup >= 0)
            {
                const int item = Launcher::PopupItem(F.popup); // (the row shown -> what it does)
                F.popup = -1;
                if (item == 1) { toggleFavourite(); return; }
                const bool valid = selected >= 0 && selected < (int)games.size();
#if defined(SSR_N3DS_PC) && defined(FULLDEX_NATIVE_PC_LINUX)
                // (Put On My Switch on Linux: the native Switch program built from the player's ROM, the same dialog as Windows'; 1.9.1)
                if (item == 8 && valid && Launcher::NativeDsBuildable(games[selected]))
                {
                    N3ds::SetupOpenAndGo(fo.dir, games[selected], 4);
                    F.dialog = 21; F.drow = 0;
                    N3ds::SetupFill(F);
                    return;
                }
                // (Delete Native Build: the game built for this PC taken away, after a question; it plays in the emulator as before)
                if (item == 9 && valid && Launcher::PopupNativeBuilt() && games[selected].platform == Launcher::DS)
                {
                    N3ds::SetupOpenDeleteNative(fo.dir, games[selected]);
                    F.dialog = 21; F.drow = 0;
                    N3ds::SetupFill(F);
                    return;
                }
                // (Put On This PC on Linux: the native Linux program built from the player's ROM, the same dialog; native_pc_linux.h, PC_NATIVE)
                if (item == 9 && valid && Launcher::NativeDsBuildable(games[selected]))
                {
                    N3ds::SetupOpenAndGo(fo.dir, games[selected], 6);
                    F.dialog = 21; F.drow = 0;
                    N3ds::SetupFill(F);
                    return;
                }
                // (A native DS game: Put On My iPhone and Put On My Phone, as on Windows; 1.9.1)
                if (item == 10 && valid && Launcher::NativeDsIosBuildable(games[selected]))
                {
                    N3ds::SetupOpenAndGo(fo.dir, games[selected], 7);
                    F.dialog = 21; F.drow = 0;
                    N3ds::SetupFill(F);
                    return;
                }
                if (item == 11 && valid && games[selected].platform == Launcher::DS && Launcher::NativeDsPhoneBuildable(games[selected]))
                {
                    N3ds::SetupOpenAndGo(fo.dir, games[selected], 8);
                    F.dialog = 21; F.drow = 0;
                    N3ds::SetupFill(F);
                    return;
                }
                // (A 3DS game: Put On My Switch, Put On My Phone, Put On My iPhone, as on Windows; 1.9.1)
                if ((item == 8 || item == 9 || item == 10) && valid && games[selected].platform == Launcher::N3DS && !games[selected].hack)
                {
                    N3ds::SetupOpenAndGo(fo.dir, games[selected], item == 8 ? 1 : item == 9 ? 2 : 3);
                    F.dialog = 21; F.drow = 0;
                    N3ds::SetupFill(F);
                    return;
                }
                // (A 3DS game: HD Texture Pack, the same dialog as Windows': a pack for playing it here, kind 5; #266)
                if (item == 11 && valid && games[selected].platform == Launcher::N3DS && !games[selected].hack)
                {
                    N3ds::SetupOpen(fo.dir, games[selected], 5);
                    F.dialog = 21; F.drow = 0;
                    N3ds::SetupFill(F);
                    return;
                }
#endif
#if defined(SSR_N3DS_PC) && defined(_WIN32)
                // (A 3DS game: Put On My Switch, Put On My Phone, the dialog that walks through it.)
                if ((item == 8 || item == 9 || item == 10) && valid && games[selected].platform == Launcher::N3DS && !games[selected].hack)
                {
                    N3ds::SetupOpenAndGo(fo.dir, games[selected], item == 8 ? 1 : item == 9 ? 2 : 3);
                    F.dialog = 21; F.drow = 0;
                    N3ds::SetupFill(F);
                    return;
                }
                // (A 3DS game: HD Texture Pack, the same dialog: a pack for playing it here, kind 5.)
                if (item == 11 && valid && games[selected].platform == Launcher::N3DS && !games[selected].hack)
                {
                    N3ds::SetupOpen(fo.dir, games[selected], 5);
                    F.dialog = 21; F.drow = 0;
                    N3ds::SetupFill(F);
                    return;
                }
                // (English Black: Put On My Switch builds the native Switch program from the player's ROM, the same dialog.)
                // (English Emerald too: the Emerald kit's Switch program with its 3D world)
                if (item == 8 && valid && (Launcher::NativeDsBuildable(games[selected]) || Launcher::NativeGbaBuildable(games[selected])))
                {
                    N3ds::SetupOpenAndGo(fo.dir, games[selected], 4);
                    F.dialog = 21; F.drow = 0;
                    N3ds::SetupFill(F);
                    return;
                }
                // (Delete Native Build: the game built for this PC taken away, after a question; it plays in the emulator as before)
                if (item == 9 && valid && Launcher::PopupNativeBuilt() && games[selected].platform == Launcher::DS)
                {
                    N3ds::SetupOpenDeleteNative(fo.dir, games[selected]);
                    F.dialog = 21; F.drow = 0;
                    N3ds::SetupFill(F);
                    return;
                }
                // (Put On This PC: the native Windows program built from the player's ROM, the same dialog; PC_NATIVE)
                // (English Emerald too: its native program, widescreen and Emerald 3DS's 3D world)
                if (item == 9 && valid && (Launcher::NativeDsBuildable(games[selected]) || Launcher::NativeGbaBuildable(games[selected])))
                {
                    N3ds::SetupOpenAndGo(fo.dir, games[selected], 6);
                    F.dialog = 21; F.drow = 0;
                    N3ds::SetupFill(F);
                    return;
                }
                // (Put On My Phone, English Emerald: its Android game code, BPEE.so, made here from the player's ROM, kind 9)
                if (item == 16 && valid && Launcher::NativeGbaBuildable(games[selected]))
                {
                    N3ds::SetupOpenAndGo(fo.dir, games[selected], 9);
                    F.dialog = 21; F.drow = 0;
                    N3ds::SetupFill(F);
                    return;
                }
                // (Black and White: Put On My iPhone builds the game's code for FullDex for iPhone, the same dialog, kind 7)
                // (Platinum, HeartGold, SoulSilver: Put On My Phone builds the game for FullDex for Android, kind 8)
                if (item == 11 && valid && games[selected].platform == Launcher::DS && Launcher::NativeDsPhoneBuildable(games[selected]))
                {
                    N3ds::SetupOpenAndGo(fo.dir, games[selected], 8);
                    F.dialog = 21; F.drow = 0;
                    N3ds::SetupFill(F);
                    return;
                }
                if (item == 10 && valid && Launcher::NativeDsIosBuildable(games[selected]))
                {
                    N3ds::SetupOpenAndGo(fo.dir, games[selected], 7);
                    F.dialog = 21; F.drow = 0;
                    N3ds::SetupFill(F);
                    return;
                }
#endif
#if defined(SSR_N3DS_PC) && defined(FULLDEX_NATIVE_PC_MAC)
                // (Delete Native Build on Mac: removes the native build folder after a question; it plays in the emulator again)
                if (item == 9 && valid && Launcher::PopupNativeBuilt() && games[selected].platform == Launcher::DS)
                {
                    N3ds::SetupOpenDeleteNative(fo.dir, games[selected]);
                    F.dialog = 21; F.drow = 0;
                    N3ds::SetupFill(F);
                    return;
                }
                // (Put On This Mac: builds the native Mac game from the player's ROM, the same dialog; native_pc_mac.h)
                if (item == 9 && valid && Launcher::PopupNativeDs())
                {
                    N3ds::SetupOpenAndGo(fo.dir, games[selected], 6);
                    F.dialog = 21; F.drow = 0;
                    N3ds::SetupFill(F);
                    return;
                }
#endif
#if defined(SSR_ANDROID_NATIVE_DS)
                if (item == 14 && valid && Launcher::PopupNativeDeletable() && games[selected].platform == Launcher::DS)
                {
                    const std::string name = Launcher::TitleCase(games[selected].name);
                    F.dTitle = "Delete Native Build";
                    F.dMsg = "This removes the native build of " + name + ". Your ROM and saves stay, and " + name + " plays in the emulator again.";
                    F.dItems = { "Delete Native Build", "Cancel" };
                    F.dPaths = { "#delete-native", "#close" };
                    F.dialog = 31;
                    F.drow = 0;
                    return;
                }
#endif
                if (item == 2 && valid) { F.kbFor = 0; F.dialog = 3; F.drow = 0; F.text = Launcher::ShortName(games[selected]); StartListKeyboard(); return; }
                if (item == 5 && valid) { Launcher::OpenAddToTab(games[selected].rom); return; }
                if (item == 6 && valid) { F.dialog = 1; F.drow = 0; return; }
#ifdef __ANDROID__
                // (Android's 3DS games: Launch With OpenGL (#323): this launch only, the Graphics setting
                // left as it is; the same save sync as Play: the save brought in first, and copied back
                // after by the poll that does it for Play.)
                if (item == 12 && valid && games[selected].platform == Launcher::N3DS && !games[selected].comingSoon)
                {
                    const Launcher::Game& g = games[selected];
                    std::string name = Launcher::TitleCase(g.name);
                    for (char& c : name) c = (char)toupper((unsigned char)c);
                    if (JavaBool("threeDsBusy")) { note = JavaString("threeDsNote"); if (note.empty()) note = "WAIT FOR THE GAME TO FINISH"; return; }
                    if (!JavaBool("threeDsCanForceOpenGl")) { note = "THIS VERSION OF THE 3DS GAMES CANNOT LAUNCH WITH OPENGL"; return; }
                    if (!N3ds::Added(g)) { note = "CHOOSE THE GAME ONCE FIRST: THAT ADDS IT TO FULLDEX"; return; }
                    N3ds::SyncSave(g, fo.saves + "/" + g.saveName, true); // (a save brought in since the list was made, as Play)
                    JavaStringArg("threeDsPlayOpenGl", N3ds::IdOf(g));
                    note = name + ": STARTING WITH OPENGL"; // (the name kept, the rest in the menus' language)
                    return;
                }
                // (Android's 3DS games: Use Game Code From PC (the FullDex Builder's .so) and Build Game Code.)
                if ((item == 3 || item == 4) && valid && games[selected].platform == Launcher::N3DS)
                {
                    const Launcher::Game& g = games[selected];
                    if (JavaBool("threeDsBusy")) { note = JavaString("threeDsNote"); if (note.empty()) note = "WAIT FOR THE GAME TO FINISH"; return; }
                    if (!N3ds::Added(g)) { note = "CHOOSE THE GAME ONCE FIRST: THAT ADDS IT TO FULLDEX"; return; }
                    if (item == 3) JavaStringArg("threeDsImport", N3ds::IdOf(g));
                    else if (g.built || JavaBoolStringArg("threeDsBuilt", N3ds::IdOf(g))) {} // (Game Code Built: nothing to do)
                    else JavaStringArg("threeDsBuild", N3ds::IdOf(g));
                    return;
                }
#endif
#ifdef SSR_IOS
                // ADD TO PHONE HOME SCREEN on an iPhone: the game's link copied, the Shortcuts app makes the icon.
                if (item == 7 && valid)
                {
                    const std::string link = "fulldex://game/" + games[selected].code;
                    SDL_SetClipboardText(link.c_str());
                    Launcher::OpenHomeScreenHelp();
                    return;
                }
#endif
#ifdef __ANDROID__
                // ADD TO PHONE HOME SCREEN: a shortcut that starts this game (GameActivity.pinShortcut),
                // with the list's picture of it as the icon.
                if (item == 7 && valid)
                {
                    const Launcher::Game& g = games[selected];
                    const std::string icon = fo.dir + "/shortcut-icon.argb";
                    if (FILE* f = fopen(icon.c_str(), "wb"))
                    {
                        const int32_t side = g.art.size() == (size_t)Launcher::Art * Launcher::Art ? Launcher::Art : 0;
                        fwrite(&side, 4, 1, f); fwrite(&side, 4, 1, f);
                        if (side) fwrite(g.art.data(), 4, g.art.size(), f);
                        fclose(f);
                    }
                    bool ok = false;
                    CallActivity("pinShortcut", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)Z", [&](JNIEnv* env, jclass c, jmethodID m) {
                        jstring a = env->NewStringUTF(g.code.c_str()), b = env->NewStringUTF(Launcher::ShortName(g).c_str()), p = env->NewStringUTF(icon.c_str());
                        ok = env->CallStaticBooleanMethod(c, m, a, b, p);
                        env->DeleteLocalRef(a); env->DeleteLocalRef(b); env->DeleteLocalRef(p);
                    });
                    note = ok ? "CONFIRM ON YOUR PHONE TO ADD THE SHORTCUT" : "THIS PHONE'S HOME SCREEN DOES NOT TAKE SHORTCUTS";
                    return;
                }
#endif
#if !defined(SSR_PHONE) && !defined(__SWITCH__)
                // The platform-launcher entry: Add To Steam, or Add To Desktop when Steam is
                // not found (Android's phone home shortcut is above).
                if (item == 7 && valid)
                {
                    note = SteamShortcuts::PlatformEntryDo(fo.dir, games[selected]);
                    noteKeep = true;
                    return;
                }
#endif
                if (item == 3 && valid) { F.dialog = 4; F.drow = 0; return; }
                if (item == 4 && valid && games[selected].platform == Launcher::N3DS)
                {
                    // (Its save as the game last left it, then the page.)
                    N3ds::SyncSave(games[selected], fo.saves + "/" + games[selected].saveName);
                    Launcher::OpenSaves(games[selected], fo.saves + "/" + games[selected].saveName);
                    return;
                }
                if (item == 4 && valid)
                {
                    // Manage Saves: the game's saves on a page of their own (saves_page.h). A DS ROM not yet
                    // checked is, first, so that a hack shows its own save, not its game's.
                    Launcher::ConfirmHack(games, (size_t)selected, fo.settings,
                                          [&fo](const Launcher::Game&, const std::string& name) { return fo.saves + "/" + name; });
                    Launcher::OpenSaves(games[selected], fo.saves + "/" + games[selected].saveName);
                    return;
                }
                // (Play (Emulator): played as Play is, but in the emulator this once, not its native build)
                if ((item == 13 || item == 15) && valid) Launcher::PlayWithEmulatorOnce() = true; // (15: a 3DS game, FullDex's 3DS emulator)
                else if (item >= 2) { if (valid) note = Launcher::PopupLabel(games[selected], item) + ": COMING SOON"; return; }
                direct = true;
            }
            else if (!direct && !onTabs && !onSettings && selected >= 0 && selected < (int)games.size() && games[selected].known && !games[selected].comingSoon)
            {
                F.popup = 0; // (A on a game: its menu, Play first)
                if (selected >= 0 && selected < (int)games.size()) Launcher::SetPopupFlags(games[selected]);
#if defined(_WIN32) || defined(FULLDEX_NATIVE_PC_LINUX)
                    Launcher::PopupEmu3ds() = Launcher::Popup3ds() && N3ds::EmuHere(); // (Play (Emulator), item 15)
#endif
#ifdef __ANDROID__
                Launcher::PopupGl() = games[selected].platform == Launcher::N3DS && !games[selected].comingSoon && JavaBool("threeDsCanForceOpenGl");
#endif
                note.clear();
                return;
            }
        }
        if (onSettings)
        {
            toggleGuide();
            return;
        }
        if (onTabs)
        {
            // (A on a tab: down into its games.)
            if (Launcher::FirstIn(view()) >= 0)
            {
                onTabs = false;
                if (view().SpotOf(selected) < 0) selected = Launcher::FirstIn(view());
            }
            return;
        }
#ifdef __ANDROID__
        // (Only with no game to play. With a ROM in the app's own folder and no ROMs folder
        // chosen yet, Play asked for the folder instead of starting the game.)
        if (games.empty())
        {
            chooseRomFolder();
            return;
        }
#endif
        launchSelected();
    };
    auto move = [&](int dir) { // 1 left, 2 right, 3 up, 4 down
        gridMotion.Stop();
        if (guide)
        {
            if (onBack)
            {
                if (dir == 4) onBack = false;
                return;
            }
            if (dir == 1 || dir == 2) change(dir == 1 ? -1 : 1);
            else
            {
                const int before = page.selected;
                page.Move(dir == 3 ? -1 : 1);
                if (dir == 3 && page.selected == before) onBack = true; // (up from the first option)
            }
            return;
        }
        // The glass launcher: the sidebar on the left (left from the first column, the first tab or
        // Continue), the banner's Continue and Game Options above the games, the tabs above them.
        if (Launcher::Glassy(canvas))
        {
            Launcher::GlassFocus& F = Launcher::Focus();
            note.clear();
            if (!onTabs) F.onSort = false;
            if (F.popup >= 0)
            {
                if (dir == 3) F.popup = std::max(0, F.popup - 1);
                else if (dir == 4) F.popup = std::min(Launcher::PopupCount() - 1, F.popup + 1);
                return;
            }
            if (Launcher::PageMove(dir)) return;
            const bool banner = Launcher::ContinueGame(games, selected, tab) >= 0;
            const bool panel = Launcher::PanelHome(); const bool tiles = Launcher::TilesHome(); const bool alt = panel || tiles;
            auto intoGames = [&]() {
                const Launcher::View v = view();
                if (Launcher::FirstIn(v) < 0) { if (banner) F.banner = 1; else onTabs = true; return; }
                if (v.SpotOf(selected) < 0) selected = Launcher::FirstIn(v);
                follow = true;
            };
            if (F.side >= 0)
            {
                if (panel || tiles)
                {
                    // (The Panel home's sections along the top: left and right along them, down to the tabs.)
                    if (dir == 1) F.side = std::max(0, F.side - 1);
                    else if (dir == 2) F.side = std::min((int)Launcher::SIDES - 1, F.side + 1);
                    else if (dir == 4 && panel) { F.side = -1; onTabs = true; }
                    else if (dir == 3 && tiles) { F.side = -1; if (banner) F.banner = 1; else intoGames(); }
                }
                else if (dir == 3) F.side = std::max(0, F.side - 1);
                else if (dir == 4) F.side = std::min((int)Launcher::SIDES - 1, F.side + 1);
                else if (dir == 2) { F.side = -1; intoGames(); }
                return;
            }
            if (onTabs)
            {
                if (F.onSort)
                {
                    // (Sort: left back to the tabs, down to the games.)
                    if (panel && dir == 3) { F.onSort = false; onTabs = false; F.side = Launcher::SIDE_HOME; }
                    else if (dir == 1) { if (F.tool > 1) F.tool = Launcher::ToolStep(F.tool, -1); else F.onSort = false; }
                    else if (dir == 2) F.tool = Launcher::ToolStep(F.tool, 1);
                    else if (dir == 4) { F.onSort = false; onTabs = false; if (banner && !alt) F.banner = 1; else intoGames(); }
                    return;
                }
                if (panel && dir == 3) { onTabs = false; F.side = Launcher::SIDE_HOME; }
                else if (dir == 1 && tab == Launcher::FirstTab()) { if (!alt) { onTabs = false; F.side = Launcher::SIDE_HOME; } }
                else if (dir == 2 && tab == Launcher::LastTab()) { F.onSort = true; F.tool = 1; }
                else if (dir == 1 || dir == 2) setTab(Launcher::TabStep(tab, dir == 2 ? 1 : -1), "the arrows");
                else if (dir == 4) { onTabs = false; if (banner && !alt) F.banner = 1; else intoGames(); }
                return;
            }
            if (F.banner)
            {
                if (dir == 1) { if (F.banner == 2) F.banner = 1; else { F.banner = 0; if (alt) intoGames(); else F.side = Launcher::SIDE_HOME; } }
                else if (dir == 2) F.banner = 2;
                else if (dir == 3) { F.banner = 0; if (tiles) intoGames(); else onTabs = true; }
                else if (tiles && dir == 4) { F.banner = 0; F.side = Launcher::SIDE_HOME; }
                else if (dir == 4 && Launcher::FirstIn(view()) >= 0) { F.banner = 0; intoGames(); }
                return;
            }
            follow = true;
            const Launcher::View v = view();
            const int k = v.SpotOf(selected);
            if (tiles && Launcher::HandOn())
            {
                // (Handheld: the arrows over its grid; up from the top row to the tabs (All Games), down from the last to the round buttons.)
                const int r = Launcher::HandStep(v, selected, dir);
                if (r == 1) onTabs = true; else if (r == 2) F.side = Launcher::SIDE_HOME;
                return;
            }
            if (tiles)
            {
                if (dir == 3) { onTabs = true; return; }
                if (dir == 4) { if (banner) F.banner = 1; else F.side = Launcher::SIDE_HOME; return; }
                const int to2 = v.spots.empty() ? -1 : Launcher::Step(v, selected, dir == 1 ? 3 : 4);
                if (to2 >= 0) selected = to2;
                return;
            }
            if (panel && dir == 1) return;
            if (panel && dir == 2 && banner) { F.banner = 1; return; }
            if (dir == 1 && (k < 0 || v.spots[k].x == v.g.gx)) { F.side = Launcher::SIDE_HOME; return; }
            const int to = v.spots.empty() ? -1 : Launcher::Step(v, selected, dir);
            if (to < 0) { if (dir == 3) { if (banner && !alt) F.banner = 1; else onTabs = true; } return; }
            selected = to;
            return;
        }
        if (onSettings)
        {
            if (dir == 4)
            {
                onSettings = false;
                onTabs = true;
            }
            return;
        }
        // The tabs: left and right change the tab, down goes into its games, up to SETTINGS.
        if (onTabs)
        {
            if (dir == 1 || dir == 2) setTab(Launcher::TabStep(tab, dir == 2 ? 1 : -1), "the arrows");
            else if (dir == 3)
            {
                onTabs = false;
                onSettings = true;
            }
            else if (dir == 4 && Launcher::FirstIn(view()) >= 0)
            {
                onTabs = false;
                if (view().SpotOf(selected) < 0) selected = Launcher::FirstIn(view());
            }
            return;
        }
        // Through the tab's games, across its headings (Launcher::Step); up from the top row: the
        // tabs (and up again, the title band's SETTINGS).
        follow = true;
        const Launcher::View v = view();
        const int to = v.spots.empty() ? -1 : Launcher::Step(v, selected, dir);
        if (to < 0)
        {
            if (dir == 3) onTabs = true;
            return;
        }
        if (to != selected)
        {
            selected = to;
            note.clear();
        }
    };
    // The glass launcher's dialogs (Remove Game, Delete ROM File, Rename): what their rows do.
    // (Rename: the pause menu's keyboard page; kbLayer capitals, small letters or signs.)
    Menu kb;
    std::vector<int> kbIds;
    int kbLayer = 0;
    auto kbBuild = [&]() { Launcher::BuildKeyboard(kb, kbIds, Launcher::Focus().text, kbLayer, Launcher::KbPrompt(), Launcher::KbDone()); };
    auto dialogClose = [&]() {
        Launcher::Focus().dialog = 0; kb.open = false; SDL_StopTextInput();
        // (SEARCH SETTINGS' keyboard, done or not: back to the settings, on what was found.)
        if (Launcher::Focus().kbFor == 7 || Launcher::Focus().kbFor == 8)
        {
            const bool searching = Launcher::Focus().kbFor == 7;
            Launcher::Focus().kbFor = 0;
            guide = true; onBack = false;
            page.Open(fo.cfg);
            if (searching && !Launcher::SettingsQuery().empty()) page.Search(Launcher::SettingsQuery());
        }
    };
    auto importPicture = [&](const std::string& rom, const std::string& path) {
        std::string error;
        const bool ok = Launcher::ImportArt(rom, fo.settings, path, error);
        fprintf(stderr, "[launcher] picture for %s: %s (%s)\n", rom.c_str(), path.c_str(), ok ? "kept" : error.c_str());
        if (ok) { dialogClose(); reorderLibrary(); note = "PICTURE CHANGED"; }
        else { note = error; Launcher::Focus().dMsg = error; }
    };
    // What Manage Saves leaves for the platform (saves_page.h): a folder opened, or the game
    // started from a state (Play From Slot, Play Anyway).
    auto savesRequest = [&]() {
        std::string q;
        std::swap(q, Launcher::Saves().request);
        if (q.rfind("#folder:", 0) == 0)
        {
#ifdef __ANDROID__
            note = "SAVES ARE IN " + q.substr(8);
#else
            OpenFolder(q.substr(8));
#endif
        }
        else if (q.rfind("#play:", 0) == 0 || q == "#replay")
        {
            int idx = -1;
            for (size_t i = 0; i < games.size(); i++) if (games[i].rom == Launcher::Saves().rom) idx = (int)i;
            if (idx < 0) { note = "THAT GAME IS NOT IN THE LIST ANY MORE"; return; }
            if (q != "#replay") Launcher::PlayState() = q.substr(6);
            Launcher::GlassFocus& G = Launcher::Focus();
            Launcher::HubMode() = 0; G.page = -1; G.side = -1; G.banner = 0; G.pact = -1;
            selected = idx; follow = true;
            G.popup = 0; // (Play, as the game's menu does it)
            choose();
            if (!quit) Launcher::PlayState().clear(); // (not started: no state left over for the next game)
        }
    };
    savesRequestFn = savesRequest;
    auto dialogAct = [&]() {
        Launcher::GlassFocus& F = Launcher::Focus();
        const bool noGame = selected < 0 || selected >= (int)games.size();
        // (A tab's menu, and the keyboard for a tab's name, a new tab or the search, need no game: a tab with none in it is where they are wanted.)
#ifdef __ANDROID__
        if (F.dialog == 22)
        {
            // (A 3DS game's first Play: with a PC, on this phone, or now with the emulator.)
            const std::string pick = F.drow >= 0 && F.drow < (int)F.dPaths.size() ? F.dPaths[F.drow] : std::string("#close");
            if (selected < 0 || selected >= (int)games.size() || pick == "#close") { dialogClose(); return; }
            const Launcher::Game& g = games[selected];
            const std::string id = N3ds::IdOf(g), nm = N3ds::SetupName(g.name);
            std::string up = nm;
            for (char& c : up) c = (char)toupper((unsigned char)c);
            if (pick == "#pc")
            {
                F.dTitle = "Get " + nm + " Ready On A Windows PC";
                F.dMsg = "1. In FullDex on your PC, open " + nm + "'s Game Options and choose Put On My Phone.  2. Copy the file it makes into your ROMs folder here.  3. FullDex finds it by itself and " + nm + " runs at full speed.";
                F.dItems = { "OK", "Play Now With The Emulator" };
                F.dPaths = { "#close", "#play" };
                F.drow = 0;
                return;
            }
            dialogClose();
            Launcher::SetPair(fo.settings + "/fulldex-3ds-asked.txt", id, "1");
            if (pick == "#phone")
            {
                if (!N3ds::Added(g)) { JavaStringArg("threeDsAdd", g.rom); N3dsAfterAdd() = "build:" + g.folder; note = "ADDING " + up + " TO FULLDEX (ONE TIME, ABOUT " + N3ds::DumpGb(g) + " GB): THEN IT BUILDS"; }
                else JavaStringArg("threeDsBuild", id);
                return;
            }
            launchSelected(); // (Play Now With The Emulator: as Play does, the card not shown again)
            return;
        }
#endif
#ifdef SSR_N3DS_PC
        if (F.dialog == 23)
        {
            // (A 3DS game not built yet: built now, or played now in FullDex's 3DS emulator.)
            const std::string pick = F.drow >= 0 && F.drow < (int)F.dPaths.size() ? F.dPaths[F.drow] : std::string("#close");
            dialogClose();
            if (selected < 0 || selected >= (int)games.size() || pick == "#close") return;
            if (pick == "#build")
            {
                if (N3ds::Busy()) { note = N3ds::Status(); if (note.empty()) note = "ONE GAME IS BEING PREPARED: WAIT FOR IT TO FINISH"; return; }
                N3dsPrepRom() = games[selected].rom; N3ds::StartPrepare(fo.dir, games[selected]); note.clear();
                return;
            }
            Launcher::PlayWithEmulatorOnce() = true;
            launchSelected();
            return;
        }
#endif
        if (F.dialog == 21)
        {
            // (The 3DS setup: n3ds_setup.h does it; closed when it says so.)
            const std::string pick = F.drow >= 0 && F.drow < (int)F.dPaths.size() ? F.dPaths[F.drow] : std::string("#close");
#if defined(SSR_N3DS_PC) && (defined(_WIN32) || defined(FULLDEX_NATIVE_PC_LINUX) || defined(FULLDEX_NATIVE_PC_MAC))
            if (N3ds::SetupPick(pick)) { F.drow = 0; N3ds::SetupFill(F); }
            else dialogClose();
#else
            (void)pick;
            dialogClose();
#endif
            return;
        }
        // (FIRST START, 30, needs no game either: it comes when there are none, and closed at any answer
        // its questions were never asked and Choose ROMs Folder never opened the picker.)
        const bool tabOnly = F.dialog == 19 || F.dialog == 8 || F.dialog == 9 || F.dialog == 13 || F.dialog == 14 || F.dialog == 16 || F.dialog == 30 || (F.dialog == 3 && F.kbFor);
        if (noGame && !tabOnly) { dialogClose(); return; }
        if (F.dialog == 19)
        {
            const std::string pick = F.drow >= 0 && F.drow < (int)F.dPaths.size() ? F.dPaths[F.drow] : "#close";
            if (pick == "#close") { dialogClose(); return; }
            if (pick == "#use") { dialogClose(); useRomFolder(folderBrowse); return; }
            if (pick == "#next") folderFirst += folderStep;
            else if (pick == "#previous") folderFirst = std::max(0, folderFirst - folderStep);
            else { folderBrowse = pick == "#parent" ? std::filesystem::u8path(folderBrowse).parent_path().u8string() : pick; if (folderBrowse.empty()) folderBrowse = "/"; folderFirst = 0; }
            showRomFolder(); return;
        }
        if (F.dialog == 20)
        {
            const std::string pick = F.drow >= 0 && F.drow < (int)F.dPaths.size() ? F.dPaths[F.drow] : "#close";
            if (pick == "#close") { dialogClose(); return; }
            if (pick == "#next") pictureFirst += pictureStep;
            else if (pick == "#previous") pictureFirst = std::max(0, pictureFirst - pictureStep);
            else
            {
                std::error_code ec;
                if (pick != "#parent" && !std::filesystem::is_directory(std::filesystem::u8path(pick), ec))
                { importPicture(pictureRom, pick); return; }
                pictureBrowse = pick == "#parent" ? std::filesystem::u8path(pictureBrowse).parent_path().u8string() : pick;
                if (pictureBrowse.empty()) pictureBrowse = "/";
                pictureFirst = 0;
            }
            showPictureFolder(); return;
        }
        const std::string rom = noGame ? std::string() : games[selected].rom;
        auto settle = [&]() { const Launcher::View v = view(); if (v.SpotOf(selected) < 0) selected = Launcher::FirstIn(v); };
        if (F.dialog == 1)
        {
            if (F.drow == 0)
            {
                dialogClose();
                const bool ok = Launcher::SetPair(fo.settings + "/fulldex-hidden.txt", rom, "1");
                fprintf(stderr, "[launcher] taken off the list: %s (%s)\n", rom.c_str(), ok ? "saved" : "not saved");
                reorderLibrary();
                settle();
                note = ok ? "REMOVED FROM THE LIST. THE ROM IS STILL IN YOUR FOLDER" : "COULD NOT SAVE THE LIST";
            }
            else if (F.drow == 1) { F.dialog = 2; F.drow = 1; } // (Delete: sure? Cancel chosen first)
            else dialogClose();
            return;
        }
        if (F.dialog == 2)
        {
            dialogClose();
            if (F.drow != 0) return;
            std::error_code ec;
            std::filesystem::remove(std::filesystem::u8path(rom), ec);
            fprintf(stderr, "[launcher] delete %s: %s\n", rom.c_str(), ec ? ec.message().c_str() : "deleted");
            if (ec) { note = "COULD NOT DELETE THE ROM FILE"; return; }
            games.erase(games.begin() + selected);
            selected = -1;
            reorderLibrary();
            settle();
            note = "ROM FILE DELETED. ITS SAVES ARE KEPT";
            return;
        }
        if (F.dialog == 16)
        {
            // (Sort Games By: the order picked.)
            const std::string pick = F.drow >= 0 && F.drow < (int)F.dPaths.size() ? F.dPaths[F.drow] : std::string("#close");
            dialogClose();
            if (pick.rfind("#sort:", 0) == 0)
            {
                SetConfigValues(fo.cfg, { { "list_sort", pick.substr(6) } });
                reorderLibrary();
                if (guide) page.Open(fo.cfg, true);
            }
            return;
        }
        if (F.dialog == 15)
        {
            // (A theme of My Themes: Apply, Show In Folder, Delete.)
            const std::string pick = F.drow >= 0 && F.drow < (int)F.dPaths.size() ? F.dPaths[F.drow] : std::string("#close");
            if (pick == "#folder")
            {
                std::string url = "file:///" + Launcher::ThemesDir();
                for (char& ch : url) if (ch == '\\') ch = '/';
                if (SDL_OpenURL(url.c_str()) != 0) fprintf(stderr, "[launcher] could not open %s: %s\n", url.c_str(), SDL_GetError());
            }
            if (Launcher::ThemePick(pick) == 1) return;
            dialogClose();
            return;
        }
        if (F.dialog >= 10 && F.dialog <= 12)
        {
            // (The beer message: the page in the browser, or later.)
            const std::string pick = F.drow >= 0 && F.drow < (int)F.dPaths.size() ? F.dPaths[F.drow] : std::string("#close");
            if (pick == "#beer" && SDL_OpenURL("https://buymeacoffee.com/mamesj") != 0) fprintf(stderr, "[launcher] could not open the support page: %s\n", SDL_GetError());
            if (pick.rfind("#open:", 0) == 0 && SDL_OpenURL(pick.c_str() + 6) != 0) fprintf(stderr, "[launcher] could not open %s: %s\n", pick.c_str() + 6, SDL_GetError());
            dialogClose();
            if (pick == "#quit") quit = true; // (Quit Fulldex?: yes)
            return;
        }
        if (F.dialog == 17 || F.dialog == 18)
        {
            // (Manage Saves' dialogs: saves_page.h does them, then the platform's part.)
            const std::string pick = F.drow >= 0 && F.drow < (int)F.dPaths.size() ? F.dPaths[F.drow] : std::string("#close");
            if (pick == "#pick")
            {
                dialogClose();
#ifdef _WIN32
                const std::string path = PickSaveFile(window);
                if (!path.empty()) Launcher::SavesPick("#import:" + path);
#endif
#ifdef SSR_IOS
                IosPick(IOS_PICK_SAVE_FILE); // (the save comes back as an IosPickEvent)
#endif
            }
            else Launcher::SavesPick(pick);
            savesRequest();
            return;
        }
        if (F.dialog == 31)
        {
            const bool doDel = F.drow == 0 && selected >= 0 && selected < (int)games.size();
            dialogClose();
#if defined(SSR_ANDROID_NATIVE_DS)
            if (doDel)
            {
                const std::string lib = NativeIos::Lib(fo.dir, games[selected]);
                std::error_code ec;
                if (!lib.empty())
                {
                    const std::filesystem::path p = std::filesystem::u8path(lib);
                    std::filesystem::remove_all(p.parent_path(), ec);
                    if (const char* in = SDL_AndroidGetInternalStoragePath())
                    {
                        std::error_code ec2;
                        std::filesystem::remove(std::filesystem::path(in) / "native" / p.filename(), ec2);
                    }
                    fprintf(stderr, "[native] delete %s: %s\n", p.parent_path().u8string().c_str(), ec ? ec.message().c_str() : "deleted");
                    note = ec ? "COULD NOT DELETE NATIVE BUILD" : "NATIVE BUILD DELETED";
                }
            }
#else
            (void)doDel;
#endif
            return;
        }
        if (F.dialog == 30)
        {
            // (FIRST START's questions.)
            const std::string pick = F.drow >= 0 && F.drow < (int)F.dPaths.size() ? F.dPaths[F.drow] : std::string("#done");
            const int r = Launcher::SetupPick(pick);
            if (r == 2 && Launcher::CanChooseRomFolder()) pickRomFolder();
#ifdef SSR_IOS
            if (r == 2) IosPickRoms(); // (Choose ROMs: iOS's file picker)
#endif
#ifdef __ANDROID__
            if (r == 3) JavaVoidStringArg("setSecondScreenModeText", "2");
#endif
            fprintf(stderr, "[launcher] setup: %s\n", pick.c_str());
            return;
        }
        if (F.dialog >= 5)
        {
            const std::string pick = F.drow >= 0 && F.drow < (int)F.dPaths.size() ? F.dPaths[F.drow] : std::string("#close");
            const std::string save = noGame ? std::string() : fo.saves + "/" + games[selected].saveName;
            if (pick == "#close" || pick.empty()) { dialogClose(); return; }
            if (F.dialog == 8 || F.dialog == 9 || F.dialog == 13 || F.dialog == 14)
            {
                // (Add To Tab, or a tab of your own's menu.)
                const int r = Launcher::TabDialogPick(pick, tab, note);
                if (r == 2) { kb.open = false; StartListKeyboard(); }
                if (r != 1) { scroll = 0; settle(); }
                return;
            }
            if (pick == "#folder")
            {
                const std::string url = "file:///" + fo.saves;
                if (SDL_OpenURL(url.c_str()) != 0) fprintf(stderr, "[launcher] could not open %s: %s\n", url.c_str(), SDL_GetError());
                note = "SAVES FOLDER OPENED";
                return;
            }
            if (F.dialog == 5)
            {
                // (Sure? Cancel chosen first.)
                F.dTitle = "Go Back To This Backup?";
                F.dMsg = F.dItems[F.drow].substr(8) + ". Your save as it is now is kept beside it as a .before-restore copy.";
                F.dItems = { "Restore Backup", "Cancel" };
                F.dPaths = { pick, "#close" };
                F.dialog = 6;
                F.drow = 1;
                return;
            }
            std::error_code ec;
            const auto now = std::filesystem::file_size(std::filesystem::u8path(save), ec);
            const auto was = std::filesystem::file_size(std::filesystem::u8path(pick), ec);
            std::vector<unsigned char> restored;
            std::string error;
            const bool ok = SaveBackups::Restore(save, pick, now > 0 ? (size_t)now : (size_t)was, restored, error);
            fprintf(stderr, "[launcher] restore %s from %s: %s\n", save.c_str(), pick.c_str(), ok ? "done" : error.c_str());
            dialogClose();
            note = ok ? "SAVE RESTORED. THE ONE BEFORE IS KEPT AS A .BEFORE-RESTORE COPY" : error;
            return;
        }
        if (F.dialog == 4)
        {
            const std::string artList = fo.settings + "/fulldex-art.txt";
            if (F.drow == 0)
            {
#ifdef _WIN32
                const std::string path = PickPictureFile(window);
                if (path.empty()) return;
                importPicture(rom, path);
#elif defined(SSR_IOS)
                iosArtRom = rom; // (Photos: the picture comes back as an IosPickEvent)
                if (!IosPick(IOS_PICK_GAME_ART)) { pictureBrowse = fo.roms.empty() ? fo.dir : fo.roms; pictureRom = rom; pictureFirst = 0; showPictureFolder(); }
#else
                pictureBrowse = fo.roms.empty() ? fo.dir : fo.roms;
                pictureRom = rom; pictureFirst = 0; showPictureFolder();
#endif
                return;
            }
            if (F.drow == 1)
            {
                // (With a COVER ART KEY: the cover from SteamGridDB, brought in by itself; again for the next one.)
                const std::string ckey = CoverArt::Key(Launcher::ConfigValue(fo.cfg, "sgdb_key"), fo.dir);
                if (!ckey.empty())
                {
                    CoverArt::Start(rom, Launcher::ShortName(games[selected]), ckey);
                    dialogClose();
                    note = "LOOKING ON STEAMGRIDDB";
                    return;
                }
                // (The browser, with a search for the game's box art: the player saves one, then imports it.)
                std::string q = Launcher::ShortName(games[selected]) + " Pokemon box art", url = "https://www.google.com/search?tbm=isch&q=";
                for (unsigned char ch : q)
                    if (isalnum(ch)) url += (char)ch;
                    else if (ch == ' ') url += '+';
                    else { char hex[4]; snprintf(hex, sizeof hex, "%%%02X", ch); url += hex; }
                if (SDL_OpenURL(url.c_str()) != 0) fprintf(stderr, "[launcher] could not open %s: %s\n", url.c_str(), SDL_GetError());
                note = "OPENED IN YOUR BROWSER: SAVE A PICTURE, THEN IMPORT IT HERE";
                return;
            }
            if (F.drow == 2 || F.drow == 3)
            {
                const bool ok = Launcher::SetPair(artList, rom, F.drow == 2 ? "placeholder" : "");
                dialogClose();
                reorderLibrary();
                note = !ok ? "COULD NOT SAVE THE PICTURE" : F.drow == 2 ? "PLAIN CARD" : "ORIGINAL PICTURE BACK";
                return;
            }
            dialogClose();
            return;
        }
        if (F.dialog == 3 && F.kbFor == 8)
        {
            // (COVER ART KEY: kept in the settings, never in an export.)
            if (F.drow == 0)
            {
                const std::string k = CoverArt::Trim(F.text);
                SetConfigValues(fo.cfg, { { "sgdb_key", k } });
                note = k.empty() ? "COVER ART KEY REMOVED" : "COVER ART KEY SAVED";
            }
            dialogClose();
            return;
        }
        if (F.dialog == 3 && F.kbFor == 7)
        {
            if (F.drow == 0)
            {
                std::string q = F.text;
                while (!q.empty() && q.back() == ' ') q.pop_back();
                while (!q.empty() && q.front() == ' ') q.erase(0, 1);
                Launcher::SettingsQuery() = q;
            }
            dialogClose();
            return;
        }
        if (F.dialog == 3 && F.kbFor)
        {
            // (The keyboard for a new tab, the search or a tab's name.)
            const bool done = F.drow == 0;
            dialogClose();
            if (!done) { F.kbFor = 0; return; }
            Launcher::KeyboardDone(tab, note);
            reorderLibrary();
            settle();
            return;
        }
        if (F.dialog == 3)
        {
            std::string name = F.text;
            dialogClose();
            if (F.drow != 0) return;
            while (!name.empty() && name.back() == ' ') name.pop_back();
            while (!name.empty() && name.front() == ' ') name.erase(0, 1);
            Launcher::Game own = games[selected];
            own.customName.clear();
            if (name == Launcher::ShortName(own)) name.clear();
            const bool ok = Launcher::SetPair(fo.settings + "/fulldex-names.txt", rom, name);
            reorderLibrary();
            note = !ok ? "COULD NOT SAVE THE NAME" : name.empty() ? "NAME RESET" : "RENAMED";
        }
    };
    auto modalMenuOpen = [&]() {
        bool open = raOpen || keysOpen || (Launcher::Focus().dialog > 0 && !guide);
#ifdef SSR_UPDATER
        open |= updateMenu.open;
#endif
        return open;
    };
    while (!quit)
    {
#ifdef SSR_N3DS_PC
        N3ds::StatusInfo n3dsPrep; // (filled below; the card after the list draws it)
#endif
        bool hadModalMenu = modalMenuOpen();
        // Steam Input can deliver one press as both a keyboard shortcut and a controller
        // button. Apply each menu action once while draining this batch, even if the first
        // event opened a different page or dialog before its duplicate arrives.
        std::set<int> menuPresses;
        auto firstMenuPress = [&](int action) {
            if (action == Controls::START) action = Controls::A;
            if (action == Controls::SELECT || action == Controls::MENU) action = Controls::B;
            return action < 0 || menuPresses.insert(action).second;
        };
        SDL_Event e;
        // Idle waits must not cap an animated grid at 20 Hz. Vsync paces accelerated
        // renderers; the software fallback gets a short wait to avoid a busy loop.
        const int inputWait = gridMotion.Active() || dragging || (Launcher::TilesHome() && (Launcher::Carousel().active || Launcher::Carousel().drag != 0)) ?
            ((renderInfo.flags & SDL_RENDERER_PRESENTVSYNC) ? 0 : 8) : 50;
        bool any = SDL_WaitEventTimeout(&e, inputWait);
        while (any)
        {
#ifdef SSR_IOS
            // (Back from iOS's pickers: a theme, Your Picture, a game's picture, a save, a folder. ROMs come as dropped files.
            // First, before a menu or the settings page can pass the event by.)
            if (e.type == IosPickEvent() && e.user.data1)
            {
                const std::string picked = (const char*)e.user.data1;
                SDL_free(e.user.data1);
                if (e.user.code >= IOS_PICK_STATES_FOLDER && e.user.code <= IOS_PICK_SAVES_FOLDER)
                {
                    // (a folder of the player's own: used at once, as Android's; saves from the next start)
                    const std::string kindName = e.user.code == IOS_PICK_STATES_FOLDER ? "states" : e.user.code == IOS_PICK_CHEATS_FOLDER ? "cheats"
                                               : e.user.code == IOS_PICK_SAVES_FOLDER ? "saves" : "settings";
                    note = UseOwnFolder(fo, kindName, picked, games);
                    // (not taken: its bookmark goes too, or the next start would use it)
                    if (Launcher::ConfigValue(fo.cfg, (kindName + "_folder").c_str()) != picked) IosForgetFolder(kindName.c_str());
                    fprintf(stderr, "[folders] %s folder chosen in Files (%s): %s\n", kindName.c_str(), picked.c_str(), note.c_str());
                    // (what came of it, as the row's value: as the PC's picker shows it)
                    if (page.selected >= 0 && page.selected < (int)page.items.size() && !page.items[page.selected].values.empty())
                        page.items[page.selected].values[0].second = note;
                    any = SDL_PollEvent(&e);
                    continue;
                }
                if (e.user.code == IOS_PICK_SAVE_FILE)
                {
                    // (Manage Saves > Import Save: the chosen file brought in for the game on that page; backed up first)
                    Launcher::SavesPick("#import:" + picked);
                    savesRequest();
                    std::error_code rmSaveEc;
                    std::filesystem::remove(std::filesystem::u8path(picked), rmSaveEc);
                    any = SDL_PollEvent(&e);
                    continue;
                }
                if (e.user.code == IOS_PICK_THEME) Launcher::ThemeImport(picked);
                else if (e.user.code == IOS_PICK_LOOK) { if (!Launcher::LookAddPicture(picked)) note = "COULD NOT USE THAT PICTURE"; }
                else if (e.user.code == IOS_PICK_GAME_ART && !iosArtRom.empty()) importPicture(iosArtRom, picked);
                std::error_code rmEc;
                if (e.user.code != IOS_PICK_THEME) std::filesystem::remove(std::filesystem::u8path(picked), rmEc); // (copied in by then)
                any = SDL_PollEvent(&e); // (this loop's own next event, as the others here)
                continue;
            }
#endif
            const bool rawMenu = modalMenuOpen();
            hadModalMenu |= rawMenu;
            int menuAction = -1;
            if (e.type == SDL_KEYDOWN)
            {
                if (rawMenu)
                {
                    // Dialogs use their fixed navigation keys, not the game's remappings.
                    switch (e.key.keysym.sym)
                    {
                    case SDLK_LEFT: menuAction = Controls::LEFT; break;
                    case SDLK_RIGHT: menuAction = Controls::RIGHT; break;
                    case SDLK_UP: menuAction = Controls::UP; break;
                    case SDLK_DOWN: case SDLK_TAB: menuAction = Controls::DOWN; break;
                    case SDLK_RETURN: case SDLK_KP_ENTER: menuAction = Controls::A; break;
                    case SDLK_ESCAPE: case SDLK_AC_BACK: menuAction = Controls::B; break;
                    default: break;
                    }
#ifdef SSR_UPDATER
                    if (updateMenu.open && e.key.keysym.sym == SDLK_w) menuAction = Controls::UP;
                    if (updateMenu.open && e.key.keysym.sym == SDLK_s) menuAction = Controls::DOWN;
#endif
                }
                else
                {
                    for (int a = 0; a < Controls::COUNT; a++)
                        if (ctl.KeyCustom(a) && ctl.key[a] == e.key.keysym.scancode) menuAction = a;
                    if (menuAction < 0)
                        switch (e.key.keysym.sym)
                        {
                        case SDLK_LEFT: case SDLK_a: menuAction = Controls::LEFT; break;
                        case SDLK_RIGHT: case SDLK_d: menuAction = Controls::RIGHT; break;
                        case SDLK_UP: case SDLK_w: menuAction = Controls::UP; break;
                        case SDLK_DOWN: case SDLK_s: menuAction = Controls::DOWN; break;
                        case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_SPACE: menuAction = Controls::A; break;
                        case SDLK_ESCAPE: case SDLK_AC_BACK: menuAction = Controls::B; break;
                        case SDLK_f: menuAction = Controls::X; break;
                        case SDLK_h: case SDLK_F1: menuAction = Controls::Y; break;
                        case SDLK_q: case SDLK_PAGEUP: menuAction = Controls::L; break;
                        case SDLK_e: case SDLK_PAGEDOWN: case SDLK_TAB: menuAction = Controls::R; break;
                        default: break;
                        }
                }
            }
            else if (e.type == SDL_CONTROLLERBUTTONDOWN)
            {
                const int input = e.cbutton.button;
                if (rawMenu)
                {
                    switch (input)
                    {
                    case SDL_CONTROLLER_BUTTON_A: case SDL_CONTROLLER_BUTTON_START: menuAction = Controls::A; break;
                    case SDL_CONTROLLER_BUTTON_B: case SDL_CONTROLLER_BUTTON_BACK: menuAction = Controls::B; break;
                    case SDL_CONTROLLER_BUTTON_DPAD_UP: menuAction = Controls::UP; break;
                    case SDL_CONTROLLER_BUTTON_DPAD_DOWN: menuAction = Controls::DOWN; break;
                    case SDL_CONTROLLER_BUTTON_DPAD_LEFT: menuAction = Controls::LEFT; break;
                    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: menuAction = Controls::RIGHT; break;
                    default: break;
                    }
                }
                else
                {
                    menuAction = ctl.PadCustom() ? ctl.ActionOfPad(input, ctl.byLabel) :
                        input == Controls::IN_A || input == Controls::IN_START ? Controls::A :
                        input == Controls::IN_B || input == Controls::IN_BACK ? Controls::B :
                        input == Controls::IN_X ? Controls::X : input == Controls::IN_Y ? Controls::Y :
                        input == Controls::IN_LB ? Controls::L : input == Controls::IN_RB ? Controls::R : -1;
                    // Ordinary controller directions are applied by the held-input poll below.
                    // Do not consume the edge here, before that poll can move the selection.
                    if (menuAction >= Controls::UP && menuAction <= Controls::RIGHT) menuAction = -1;
                }
            }
            if (!(keysOpen && keysCapture >= 0) && !firstMenuPress(menuAction))
            {
                any = SDL_PollEvent(&e);
                continue;
            }
            if (e.type == SDL_APP_WILLENTERBACKGROUND) appBackgrounded = true;
            if (e.type == SDL_APP_DIDENTERFOREGROUND) { appBackgrounded = false; forceRescan = true; settingsLabelsDirty = true; displayCfgDirty = true; }
            if (e.type == SDL_WINDOWEVENT)
            {
                if (e.window.event == SDL_WINDOWEVENT_EXPOSED) needPresent = true;
                else if (e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED || e.window.event == SDL_WINDOWEVENT_RESIZED) { forceRedraw = true; needPresent = true; }
                else if (e.window.event == SDL_WINDOWEVENT_FOCUS_GAINED) { forceRescan = true; needPresent = true; settingsLabelsDirty = true; }
            }
            if (e.type == SDL_RENDER_DEVICE_RESET || e.type == SDL_RENDER_TARGETS_RESET || e.type == SDL_APP_DIDENTERFOREGROUND)
            {
                // Android can replace its GL surface while choosing a folder or resuming.
                if (texture) SDL_DestroyTexture(texture);
                texture = nullptr;
                forceRedraw = true;
                needPresent = true;
                fprintf(stderr, "[launcher] render surface reset; recreating launcher texture\n");
            }
            // (RETROACHIEVEMENTS' LOG IN takes the keyboard, the buttons and taps while it is up.)
            if (raOpen && e.type != SDL_QUIT)
            {
                if (e.type == SDL_TEXTINPUT && !raState->busy && raField <= 1)
                {
                    std::string& f = raField == 0 ? raUser : raPass;
                    for (const char* p = e.text.text; *p; p++)
                        if ((unsigned char)*p >= 32 && f.size() < 64) f += *p;
                    raNote.clear();
                    raBuild();
                }
                else if (e.type == SDL_KEYDOWN)
                {
                    const SDL_Scancode sc = e.key.keysym.scancode;
                    if (sc == SDL_SCANCODE_ESCAPE || sc == SDL_SCANCODE_AC_BACK) raClose();
                    else if (sc == SDL_SCANCODE_BACKSPACE && raField <= 1)
                    {
                        std::string& f = raField == 0 ? raUser : raPass;
                        if (!f.empty()) f.pop_back();
                        raBuild();
                    }
                    else if (sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_KP_ENTER)
                    {
                        if (raField == 0 && !raUser.empty()) { raField = 1; raMenu.selected = 1; raBuild(); }
                        else raSubmit();
                    }
                    else if (sc == SDL_SCANCODE_TAB || sc == SDL_SCANCODE_DOWN || sc == SDL_SCANCODE_UP)
                    {
                        raMenu.selected = (raMenu.selected + (sc == SDL_SCANCODE_UP ? 3 : 1)) % 4;
                        if (raMenu.selected <= 1) raField = raMenu.selected;
                        raBuild();
                    }
                }
                else if (e.type == SDL_CONTROLLERBUTTONDOWN)
                {
                    const int b = e.cbutton.button;
                    if (b == SDL_CONTROLLER_BUTTON_B || b == SDL_CONTROLLER_BUTTON_BACK) raClose();
                    else if (b == SDL_CONTROLLER_BUTTON_A || b == SDL_CONTROLLER_BUTTON_START) raActivate(raMenu.selected);
                    else if (b == SDL_CONTROLLER_BUTTON_DPAD_UP || b == SDL_CONTROLLER_BUTTON_DPAD_DOWN)
                    {
                        raMenu.selected = (raMenu.selected + (b == SDL_CONTROLLER_BUTTON_DPAD_UP ? 3 : 1)) % 4;
                        if (raMenu.selected <= 1) raField = raMenu.selected;
                        raBuild();
                    }
                }
                else if (e.type == SDL_MOUSEBUTTONUP && e.button.button == SDL_BUTTON_LEFT)
                {
                    int ww = 1, wh = 1;
                    ListWindowSize(window, &ww, &wh);
                    const int row = raMenu.ItemAt(e.button.x * canvas.w / std::max(1, ww), e.button.y * canvas.h / std::max(1, wh));
                    if (row >= 0)
                    {
                        raMenu.selected = row;
                        raActivate(row);
                        if (raOpen && row <= 1) SDL_StartTextInput(); // (a phone's keyboard, again)
                    }
                }
                else if (e.type == SDL_CONTROLLERDEVICEADDED || e.type == SDL_CONTROLLERDEVICEREMOVED || e.type == SDL_JOYDEVICEADDED ||
                         e.type == SDL_JOYDEVICEREMOVED || e.type == SDL_WINDOWEVENT)
                    goto normal;
                any = SDL_PollEvent(&e);
                continue;
            }
            // (A glass launcher dialog takes the keyboard, the buttons and taps while it is up.)
            if (Launcher::Focus().dialog && e.type != SDL_QUIT && !guide)
            {
                Launcher::GlassFocus& F = Launcher::Focus();
                if (F.dialog == 3)
                {
                    if (!kb.open) { kbLayer = 0; kbBuild(); }
                    auto erase = [&]() {
                        while (!F.text.empty() && ((unsigned char)F.text.back() & 0xC0) == 0x80) F.text.pop_back();
                        if (!F.text.empty()) F.text.pop_back();
                    };
                    auto press = [&](int hit) {
                        const int id = hit >= 0 && hit < (int)kbIds.size() ? kbIds[hit] : -2;
                        if (id == Launcher::KB_BACK) { dialogClose(); return; }
                        if (id == Launcher::KB_DONE) { F.drow = 0; dialogAct(); return; }
                        if (id == Launcher::KB_LAYER) kbLayer = kbLayer == 0 ? 1 : 0;
                        else if (id == Launcher::KB_SYMBOLS) kbLayer = kbLayer == 2 ? 1 : 2;
                        else if (id == Launcher::KB_DEL) erase();
                        else if (id == Launcher::KB_SPACE) { if (F.text.size() < 48) F.text += ' '; }
                        else if (id >= Launcher::KB_KEY0 && id < Launcher::KB_LAYER)
                        {
                            if (F.text.size() < 48) F.text += kb.items[hit].label;
                            if (kbLayer == 0 && isupper((unsigned char)kb.items[hit].label[0])) kbLayer = 1; // (a capital, then small letters)
                        }
                        kbBuild();
                    };
                    MenuInput nav;
                    if (e.type == SDL_TEXTINPUT)
                    {
                        for (const char* p = e.text.text; *p; p++)
                            if ((unsigned char)*p >= 32 && F.text.size() < 48) F.text += *p;
                        kbBuild();
                    }
                    else if (e.type == SDL_KEYDOWN)
                    {
                        const SDL_Scancode sc = e.key.keysym.scancode;
                        if (sc == SDL_SCANCODE_ESCAPE || sc == SDL_SCANCODE_AC_BACK) dialogClose();
                        else if (sc == SDL_SCANCODE_BACKSPACE) { erase(); kbBuild(); }
                        else if (sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_KP_ENTER) { F.drow = 0; dialogAct(); }
                        else { nav.up = sc == SDL_SCANCODE_UP; nav.down = sc == SDL_SCANCODE_DOWN; nav.left = sc == SDL_SCANCODE_LEFT; nav.right = sc == SDL_SCANCODE_RIGHT; }
                    }
                    else if (e.type == SDL_CONTROLLERBUTTONDOWN)
                    {
                        const int b = e.cbutton.button;
                        if (b == SDL_CONTROLLER_BUTTON_B || b == SDL_CONTROLLER_BUTTON_BACK) dialogClose();
                        else if (b == SDL_CONTROLLER_BUTTON_START) { F.drow = 0; dialogAct(); }
                        else if (b == SDL_CONTROLLER_BUTTON_X) { erase(); kbBuild(); }
                        else
                        {
                            nav.accept = b == SDL_CONTROLLER_BUTTON_A;
                            nav.up = b == SDL_CONTROLLER_BUTTON_DPAD_UP; nav.down = b == SDL_CONTROLLER_BUTTON_DPAD_DOWN;
                            nav.left = b == SDL_CONTROLLER_BUTTON_DPAD_LEFT; nav.right = b == SDL_CONTROLLER_BUTTON_DPAD_RIGHT;
                        }
                    }
                    else if (e.type == SDL_MOUSEBUTTONUP && e.button.button == SDL_BUTTON_LEFT)
                    {
                        int ww = 1, wh = 1;
                        ListWindowSize(window, &ww, &wh);
                        const int hit = kb.ItemAt(e.button.x * canvas.w / std::max(1, ww), e.button.y * canvas.h / std::max(1, wh));
                        if (hit >= 0) { kb.selected = hit; press(hit); }
                    }
                    else if (e.type == SDL_CONTROLLERDEVICEADDED || e.type == SDL_CONTROLLERDEVICEREMOVED || e.type == SDL_JOYDEVICEADDED ||
                             e.type == SDL_JOYDEVICEREMOVED || e.type == SDL_WINDOWEVENT)
                        goto normal;
                    if (kb.open && (nav.up || nav.down || nav.left || nav.right || nav.accept))
                    {
                        int dir = 0;
                        const int hit = kb.Update(nav, dir);
                        if (hit >= 0) press(hit);
                    }
                    any = SDL_PollEvent(&e);
                    continue;
                }
                const int rows = F.dialog >= 5 ? std::max(1, (int)F.dItems.size()) : F.dialog == 1 ? 3 : F.dialog == 4 ? 5 : 2;
                if (e.type == SDL_TEXTINPUT && F.dialog == 3)
                {
                    for (const char* p = e.text.text; *p; p++)
                        if ((unsigned char)*p >= 32 && F.text.size() < 48) F.text += *p;
                }
                else if (e.type == SDL_KEYDOWN)
                {
                    const SDL_Scancode sc = e.key.keysym.scancode;
                    if (sc == SDL_SCANCODE_ESCAPE || sc == SDL_SCANCODE_AC_BACK) dialogClose();
                    else if (sc == SDL_SCANCODE_BACKSPACE && F.dialog == 3)
                    {
                        while (!F.text.empty() && ((unsigned char)F.text.back() & 0xC0) == 0x80) F.text.pop_back();
                        if (!F.text.empty()) F.text.pop_back();
                    }
                    else if (sc == SDL_SCANCODE_UP || sc == SDL_SCANCODE_DOWN || sc == SDL_SCANCODE_TAB) F.drow = (F.drow + (sc == SDL_SCANCODE_UP ? rows - 1 : 1)) % rows;
                    else if (sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_KP_ENTER) dialogAct();
                }
                else if (e.type == SDL_CONTROLLERBUTTONDOWN)
                {
                    const int b = e.cbutton.button;
                    if (b == SDL_CONTROLLER_BUTTON_B || b == SDL_CONTROLLER_BUTTON_BACK) dialogClose();
                    else if (b == SDL_CONTROLLER_BUTTON_A || b == SDL_CONTROLLER_BUTTON_START) dialogAct();
                    else if (b == SDL_CONTROLLER_BUTTON_DPAD_UP || b == SDL_CONTROLLER_BUTTON_DPAD_DOWN)
                        F.drow = (F.drow + (b == SDL_CONTROLLER_BUTTON_DPAD_UP ? rows - 1 : 1)) % rows;
                }
                else if (e.type == SDL_MOUSEBUTTONUP && e.button.button == SDL_BUTTON_LEFT)
                {
                    int ww = 1, wh = 1;
                    ListWindowSize(window, &ww, &wh);
                    const int row = Launcher::DialogAt(e.button.x * canvas.w / std::max(1, ww), e.button.y * canvas.h / std::max(1, wh));
                    if (row >= 0) { F.drow = row; dialogAct(); }
                }
                else if (e.type == SDL_CONTROLLERDEVICEADDED || e.type == SDL_CONTROLLERDEVICEREMOVED || e.type == SDL_JOYDEVICEADDED ||
                         e.type == SDL_JOYDEVICEREMOVED || e.type == SDL_WINDOWEVENT)
                    goto normal;
                any = SDL_PollEvent(&e);
                continue;
            }
#ifdef SSR_UPDATER
            if (updateMenu.open && e.type != SDL_QUIT)
            {
                auto pick = [&](int row) {
                    updateMenu.open = false;
                    if (row != 0) return;
                    const std::string url = Updater::Choose();
#if SDL_VERSION_ATLEAST(2, 0, 14)
                    if (!url.empty() && SDL_OpenURL(url.c_str()) != 0)
                        fprintf(stderr, "[launcher] could not open %s: %s\n", url.c_str(), SDL_GetError());
#endif
                    if (!url.empty()) note = "OPEN THE DOWNLOAD IN YOUR BROWSER";
                };
                if (e.type == SDL_KEYDOWN && !e.key.repeat)
                {
                    if (e.key.keysym.sym == SDLK_UP || e.key.keysym.sym == SDLK_w) updateMenu.selected = 0;
                    else if (e.key.keysym.sym == SDLK_DOWN || e.key.keysym.sym == SDLK_s) updateMenu.selected = 1;
                    else if (e.key.keysym.sym == SDLK_RETURN || e.key.keysym.sym == SDLK_KP_ENTER || e.key.keysym.sym == SDLK_SPACE)
                        pick(updateMenu.selected);
                    else if (e.key.keysym.sym == SDLK_ESCAPE || e.key.keysym.sym == SDLK_AC_BACK) updateMenu.open = false;
                }
                else if (e.type == SDL_CONTROLLERBUTTONDOWN)
                {
                    const int b = e.cbutton.button;
                    if (b == SDL_CONTROLLER_BUTTON_DPAD_UP) updateMenu.selected = 0;
                    else if (b == SDL_CONTROLLER_BUTTON_DPAD_DOWN) updateMenu.selected = 1;
                    else if (b == SDL_CONTROLLER_BUTTON_A || b == SDL_CONTROLLER_BUTTON_START) pick(updateMenu.selected);
                    else if (b == SDL_CONTROLLER_BUTTON_B || b == SDL_CONTROLLER_BUTTON_BACK) updateMenu.open = false;
                }
                else if (e.type == SDL_MOUSEBUTTONUP && e.button.button == SDL_BUTTON_LEFT)
                {
                    int ww = 1, wh = 1;
                    ListWindowSize(window, &ww, &wh);
                    const int row = updateMenu.ItemAt(e.button.x * canvas.w / std::max(1, ww), e.button.y * canvas.h / std::max(1, wh));
                    if (row >= 0) { updateMenu.selected = row; pick(row); }
                    else if (row == -2) updateMenu.open = false;
                }
                else if (e.type == SDL_CONTROLLERDEVICEADDED || e.type == SDL_CONTROLLERDEVICEREMOVED || e.type == SDL_JOYDEVICEADDED ||
                         e.type == SDL_JOYDEVICEREMOVED || e.type == SDL_WINDOWEVENT)
                    goto normal;
                any = SDL_PollEvent(&e);
                continue;
            }
#endif
            // (KEYS AND BUTTONS takes the keys and buttons while it is up.)
            if (keysOpen && e.type != SDL_QUIT)
            {
                if (e.type == SDL_KEYDOWN && !e.key.repeat) keysInput(e.key.keysym.scancode, -1);
                else if (e.type == SDL_CONTROLLERBUTTONDOWN) keysInput(0, e.cbutton.button);
                else if (e.type == SDL_CONTROLLERAXISMOTION)
                {
                    const int t = e.caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERLEFT ? 0 : e.caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERRIGHT ? 1 : -1;
                    if (t >= 0)
                    {
                        const float v = e.caxis.value / 32767.0f;
                        if (v > 0.5f && trig[t] <= 0.5f) keysInput(0, t ? Controls::IN_RT : Controls::IN_LT);
                        trig[t] = v;
                    }
                }
                else if (e.type == SDL_JOYBUTTONDOWN)
                {
                    bool generic = false;
                    for (SDL_Joystick* j : joys) generic |= SDL_JoystickInstanceID(j) == e.jbutton.which;
                    if (generic) keysInput(0, Controls::JoyButtonInput(e.jbutton.button));
                }
                else if (e.type == SDL_MOUSEBUTTONUP && e.button.button == SDL_BUTTON_LEFT && keysCapture < 0)
                {
                    // (A click or tap on a row: chosen and used.)
                    int ww = 1, wh = 1;
                    ListWindowSize(window, &ww, &wh);
                    const int row = keysMenu.ItemAt(e.button.x * canvas.w / std::max(1, ww), e.button.y * canvas.h / std::max(1, wh));
                    if (row >= 0) { keysMenu.selected = row; keysActivate(row); }
                    else if (row == -2) keysOpen = false;
                }
                else if (e.type == SDL_CONTROLLERDEVICEADDED || e.type == SDL_CONTROLLERDEVICEREMOVED || e.type == SDL_JOYDEVICEADDED ||
                         e.type == SDL_JOYDEVICEREMOVED || e.type == SDL_WINDOWEVENT)
                    goto normal; // (controllers coming and going are still followed)
                any = SDL_PollEvent(&e);
                continue;
            }
        normal:
            // (Fullscreen: the mouse pointer hidden once a controller is used, back as the mouse moves.)
            {
                static bool pointerHidden = false;
                const bool mouse = e.type == SDL_MOUSEMOTION || e.type == SDL_MOUSEBUTTONDOWN || e.type == SDL_MOUSEWHEEL;
                const bool pad = e.type == SDL_CONTROLLERBUTTONDOWN || e.type == SDL_JOYBUTTONDOWN || e.type == SDL_JOYHATMOTION ||
                                 (e.type == SDL_CONTROLLERAXISMOTION && (e.caxis.value > 16000 || e.caxis.value < -16000));
                if (mouse && pointerHidden) { SDL_ShowCursor(SDL_ENABLE); pointerHidden = false; }
                else if (pad && fullscreen && !pointerHidden) { SDL_ShowCursor(SDL_DISABLE); pointerHidden = true; }
                else if (!fullscreen && pointerHidden) { SDL_ShowCursor(SDL_ENABLE); pointerHidden = false; }
            }
            switch (e.type)
            {
            case SDL_QUIT:
                quit = true;
                break;
            case SDL_DROPFILE:
                // A ROM dropped on the window, or opened with the app from the Files app (iOS)
                // or the Finder (Mac). Copied in, then the list looks again.
                if (e.drop.file)
                {
#if defined(SSR_N3DS_PC) && (defined(_WIN32) || defined(FULLDEX_NATIVE_PC_LINUX))
                    // (an HD texture pack, a folder or a zip, for the 3DS game being put on a Switch or a
                    // phone: Put On My Switch's dialog takes it, n3ds_texpacks.h)
                    if (Launcher::Focus().dialog == 21 && N3ds::SetupDrop(e.drop.file)) { SDL_free(e.drop.file); break; }
#endif
#ifdef SSR_IOS
                    // (fulldex://game/<code>: a Home Screen shortcut made with Add To Phone Home Screen: that game starts)
                    if (!strncmp(e.drop.file, "fulldex://game/", 15))
                    {
                        const std::string want = e.drop.file + 15;
                        SDL_free(e.drop.file);
                        for (size_t gi = 0; gi < games.size(); gi++)
                            if (games[gi].code == want && !games[gi].comingSoon) { selected = (int)gi; onSettings = onTabs = false; Launcher::Focus() = Launcher::GlassFocus{}; launchSelected(); break; }
                        break;
                    }
#endif
                    if (!ImportFile(fo, e.drop.file)) note = "FILE NOT IMPORTED";
                    SDL_free(e.drop.file);
                    lastScan = 0;
                }
                break;
            case SDL_CONTROLLERDEVICEADDED:
                if (SDL_GameController* p = SDL_GameControllerOpen(e.cdevice.which))
                {
                    pads.push_back(p);
                    const char* name = SDL_GameControllerName(p);
                    fprintf(stderr, "[launcher] controller: %s\n", name ? name : "?");
                }
                break;
            case SDL_CONTROLLERDEVICEREMOVED:
                for (size_t i = 0; i < pads.size(); i++)
                    if (SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pads[i])) == e.cdevice.which)
                    {
                        SDL_GameControllerClose(pads[i]);
                        pads.erase(pads.begin() + i);
                        break;
                    }
                break;
            case SDL_JOYDEVICEREMOVED:
                for (size_t i = 0; i < joys.size(); i++)
                    if (SDL_JoystickInstanceID(joys[i]) == e.jdevice.which)
                    {
                        SDL_JoystickClose(joys[i]);
                        joys.erase(joys.begin() + i);
                        break;
                    }
                break;
            case SDL_JOYDEVICEADDED:
                // Any other gamepad (SDL has no layout for it), as the games take it (main.cpp, Pads).
                if (!SDL_IsGameController(e.jdevice.which))
                {
                    SDL_Joystick* j = SDL_JoystickOpen(e.jdevice.which);
                    if (j && SDL_JoystickNumButtons(j) >= 2)
                    {
                        joys.push_back(j);
                        const char* name = SDL_JoystickName(j);
                        fprintf(stderr, "[launcher] joystick without a known layout: %s (%d buttons, %d axes, %d hats)\n",
                            name ? name : "?", SDL_JoystickNumButtons(j), SDL_JoystickNumAxes(j), SDL_JoystickNumHats(j));
                    }
                    else if (j) SDL_JoystickClose(j);
                }
                break;
            case SDL_KEYDOWN:
            {
                int act = -1;
                for (int a = 0; a < Controls::COUNT; a++)
                    if (ctl.KeyCustom(a) && ctl.key[a] == e.key.keysym.scancode) act = a;
                if (act >= 0)
                {
                    if (act == Controls::L || act == Controls::R) { if (!guide) setTab(Launcher::TabStep(tab, act == Controls::R ? 1 : -1), "a key"); }
                    else if (act == Controls::A || act == Controls::START) { if (!e.key.repeat) choose(); }
                    else if (act == Controls::B || act == Controls::MENU) { if (guide) { if (!page.Back()) guide = false; } else if (Launcher::Focus().popup >= 0) Launcher::Focus().popup = -1; else if (Launcher::PageBack()) {} else Launcher::OpenQuitAsk(); }
                    else if (act == Controls::X && !guide)toggleFavourite();
                else if (act == Controls::Y) toggleGuide();
                    else if (act >= Controls::UP && act <= Controls::RIGHT)
                    {
                        if (KeyDirMove()) move(act == Controls::LEFT ? 1 : act == Controls::RIGHT ? 2 : act == Controls::UP ? 3 : 4);
                    }
                    break;
                }
                switch (e.key.keysym.sym)
                {
                case SDLK_LEFT: case SDLK_a: if (KeyDirMove()) move(1); break;
                case SDLK_RIGHT: case SDLK_d: if (KeyDirMove()) move(2); break;
                case SDLK_UP: case SDLK_w: if (KeyDirMove()) move(3); break;
                case SDLK_DOWN: case SDLK_s: if (KeyDirMove()) move(4); break;
                case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_SPACE: if (!e.key.repeat) choose(); break;
                case SDLK_ESCAPE: case SDLK_AC_BACK: if (guide) { if (!page.Back()) guide = false; } else if (Launcher::Focus().popup >= 0) Launcher::Focus().popup = -1; else if (Launcher::PageBack()) {} else Launcher::OpenQuitAsk(); break;
                case SDLK_f: if(!guide)toggleFavourite(); break;
                case SDLK_h: case SDLK_F1: toggleGuide(); break;
                case SDLK_o: OpenFolder(fo.roms); break;
                case SDLK_q: case SDLK_PAGEUP: if (!guide) setTab(Launcher::TabStep(tab, -1), "a key"); break;
                case SDLK_e: case SDLK_PAGEDOWN: case SDLK_TAB: if (!guide) setTab(Launcher::TabStep(tab, 1), "a key"); break;
                case SDLK_F11:
                    fullscreen = !fullscreen;
                    SDL_SetWindowFullscreen(window, fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
                    SetConfigFullscreen(fo.cfg, fullscreen);
                    if (guide) page.Open(fo.cfg, true); // (the page shows the file as it now is)
                    break;
                default: break;
                }
                break;
            }
            case SDL_CONTROLLERAXISMOTION:
            case SDL_CONTROLLERBUTTONDOWN:
            case SDL_JOYBUTTONDOWN:
            {
                // A controller's button (Controls::IN_*): a trigger counts once pushed past half
                // way; a joystick SDL has no layout for goes by Controls::JoyButtonInput (a known
                // controller's own joystick events are left to its controller events).
                int in = -1;
                if (e.type == SDL_CONTROLLERAXISMOTION)
                {
                    const int t = e.caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERLEFT ? 0 : e.caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERRIGHT ? 1 : -1;
                    if (t < 0) break;
                    const float v = e.caxis.value / 32767.0f;
                    if (v > 0.5f && trig[t] <= 0.5f) in = t ? Controls::IN_RT : Controls::IN_LT;
                    trig[t] = v;
                }
                else if (e.type == SDL_JOYBUTTONDOWN)
                {
                    bool generic = false;
                    for (SDL_Joystick* j : joys) generic |= SDL_JoystickInstanceID(j) == e.jbutton.which;
                    if (!generic) break;
                    in = Controls::JoyButtonInput(e.jbutton.button);
                }
                else in = e.cbutton.button;
                if (in < 0) break;
                // The buttons changed in CONTROLS do their actions; otherwise A (or START) plays, B
                // (or BACK) goes back and Y opens the settings.
                const int act = ctl.PadCustom() ? ctl.ActionOfPad(in, ctl.byLabel)
                              : in == Controls::IN_A || in == Controls::IN_START ? Controls::A
                              : in == Controls::IN_B || in == Controls::IN_BACK ? Controls::B
                              : in == Controls::IN_X ? Controls::X
                              : in == Controls::IN_Y ? Controls::Y
                              : in == Controls::IN_LB ? Controls::L : in == Controls::IN_RB ? Controls::R : -1;
                if (act == Controls::L || act == Controls::R)
                {
                    char why[64];
                    snprintf(why, sizeof why, "a controller's input %d, event %u", in, (unsigned)e.type);
                    if (!guide) setTab(Launcher::TabStep(tab, act == Controls::R ? 1 : -1), why);
                }
                else if (act == Controls::A || act == Controls::START) choose();
                else if (act == Controls::B || act == Controls::SELECT) { if (guide) { if (!page.Back()) guide = false; } else if (Launcher::Focus().popup >= 0) Launcher::Focus().popup = -1; else if (Launcher::PageBack()) {} else Launcher::OpenQuitAsk(); }
                else if (act == Controls::X && !guide)toggleFavourite();
                else if (act == Controls::Y) toggleGuide();
                break;
            }
            case SDL_MOUSEMOTION:
            case SDL_MOUSEBUTTONDOWN:
            case SDL_MOUSEBUTTONUP:
            {
                // (Window points to the canvas's pixels, which are more on a high-DPI screen.)
                int ww = 1, wh = 1;
                ListWindowSize(window, &ww, &wh);
                const int mx = (e.type == SDL_MOUSEMOTION ? e.motion.x : e.button.x) * canvas.w / std::max(1, ww);
                const int my = (e.type == SDL_MOUSEMOTION ? e.motion.y : e.button.y) * canvas.h / std::max(1, wh);
                const int s = std::max(1, std::min(canvas.w, canvas.h) / 240);
                // The buttons in the title band (touch screens): SETTINGS at the right, and in the
                // settings BACK at the left; on Android FOLDER at the left of the list.
                // The Theme Editor's wheel and bars: pressed and dragged along (a mouse or a finger), the value follows.
                {
                    static bool lkDrag = false;
                    if (Launcher::Glassy(canvas) && !guide && Launcher::Focus().dialog == 0 && Launcher::Focus().page == Launcher::SIDE_LAUNCHER)
                    {
                        if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT) { if (Launcher::LookDragBegin(mx, my)) { lkDrag = true; break; } }
                        else if (e.type == SDL_MOUSEMOTION && lkDrag) { Launcher::LookDragMove(mx, my); break; }
                        else if (e.type == SDL_MOUSEBUTTONUP && lkDrag) { lkDrag = false; Launcher::LookDragEnd(); break; }
                    }
                    else if (lkDrag && e.type == SDL_MOUSEBUTTONUP) { lkDrag = false; Launcher::LookDragEnd(); }
                }
                // The game's menu open: the mouse or a finger chooses in it; elsewhere closes it.
                if (Launcher::Glassy(canvas) && !guide && Launcher::Focus().popup >= 0)
                {
                    const int pi = Launcher::PopupAt(mx, my);
                    if (e.type == SDL_MOUSEMOTION && pi >= 0) Launcher::Focus().popup = pi;
                    if (e.type == SDL_MOUSEBUTTONUP)
                    {
                        if (pi >= 0) { Launcher::Focus().popup = pi; choose(); }
                        else Launcher::Focus().popup = -1;
                    }
                    break;
                }
                // The Tiles home: a finger flicked sideways over the covers goes along the games.
                if (Launcher::Glassy(canvas) && !guide && Launcher::TilesHome() && !Launcher::SpotOn() && !Launcher::HandOn())
                {
                    static bool swOn = false;
                    static int swX = 0, swY = 0;
                    const Launcher::TilesBox tb = Launcher::TilesGeometry(canvas);
                    const float su = Launcher::GU(canvas);
                    // (One game along is from the middle cover to the one beside it.)
                    const float ks = std::min(1.0f, tb.cover / (250.0f * su));
                    const double oneGame = tb.cover / 2.0 + 24 * su * ks + 168 * su * ks / 2.0;
                    Launcher::CarouselMotion& cm = Launcher::Carousel();
                    if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT) { swOn = my >= tb.coverY - (int)(10 * su) && my < tb.tileY; swX = mx; swY = my; }
                    else if (e.type == SDL_MOUSEMOTION && swOn)
                    {
                        // The covers go along under the finger (once it has moved enough not to be a tap).
                        const int dx = mx - swX, dy = my - swY;
                        if (cm.drag != 0 || (std::abs(dx) > (int)(10 * su) && std::abs(dx) > std::abs(dy)))
                        {
                            const Launcher::View v = view();
                            const int at = v.SpotOf(selected), last = (int)v.spots.size() - 1;
                            double d = -dx / oneGame;
                            // (Past the first or the last game the pull is only felt a little.)
                            if (at >= 0 && at + d < 0) d = -at + (at + d) * 0.3;
                            if (at >= 0 && at + d > last) d = last - at + (at + d - last) * 0.3;
                            cm.drag = d == 0 ? 1e-6 : d;
                        }
                    }
                    else if (e.type == SDL_MOUSEBUTTONUP && swOn)
                    {
                        swOn = false;
                        const int dx = mx - swX, dy = my - swY;
                        const bool held = cm.drag != 0;
                        const double pulled = cm.drag;
                        cm.Release(); // (on from where the finger left it, to the game it comes to rest on)
                        if (held || (std::abs(dx) > (int)(48 * su) && std::abs(dx) > std::abs(dy) * 3 / 2))
                        {
                            // (The games, never the tiles or the buttons: whatever was chosen with a tap or the arrows is let go.)
                            Launcher::Focus() = Launcher::GlassFocus{}; onSettings = onTabs = false; follow = true;
                            // How many games along: the nearest to where it was let go, and a flick is at least one.
                            int steps = (int)std::lround(pulled);
                            if (steps == 0 && std::abs(dx) > (int)(48 * su)) steps = dx < 0 ? 1 : -1;
                            for (int i = 0; i < std::abs(steps); i++) move(steps > 0 ? 2 : 1); // (left: the next game)
                            tapPlay = -1; pressed = dragging = false;
                            break;
                        }
                    }
                }
                // Spotlight: a finger slid sideways along the row of games goes along them, one game for
                // each small cover's width it passes (left: the next game), so the row follows the finger.
                if (Launcher::Glassy(canvas) && !guide && Launcher::SpotOn() && Launcher::Focus().page < 0 && Launcher::Focus().dialog == 0 && Launcher::Focus().popup < 0)
                {
                    static bool spOn = false, spMoved = false;
                    static int spX = 0, spY = 0, spLast = 0;
                    const Launcher::TilesBox tb = Launcher::TilesGeometry(canvas);
                    const float su = Launcher::GU(canvas);
                    const int one = std::max(1, tb.small + (int)((canvas.h > canvas.w ? 10 : 14) * su));
                    if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT) { spOn = my >= tb.coverY - (int)(10 * su) && my < tb.coverY + tb.cover + (int)(10 * su); spX = spLast = mx; spY = my; spMoved = false; }
                    else if (e.type == SDL_MOUSEMOTION && spOn)
                    {
                        const int dx = mx - spX, dy = my - spY;
                        if (!spMoved && std::abs(dx) > (int)(10 * su) && std::abs(dx) > std::abs(dy)) { spMoved = true; dragging = true; Launcher::Focus() = Launcher::GlassFocus{}; onSettings = onTabs = false; }
                        if (spMoved)
                        {
                            while (mx - spLast <= -one) { move(2); spLast -= one; }
                            while (mx - spLast >= one) { move(1); spLast += one; }
                            follow = true;
                            break;
                        }
                    }
                    else if (e.type == SDL_MOUSEBUTTONUP && spOn)
                    {
                        spOn = false;
                        if (spMoved)
                        {
                            // (A quick flick shorter than one cover still goes one game.)
                            const int dx = mx - spX;
                            if (std::abs(dx) < one && std::abs(dx) > (int)(32 * su)) move(dx < 0 ? 2 : 1);
                            spMoved = false; tapPlay = -1; pressed = dragging = false;
                            break;
                        }
                    }
                }
                // A page's detail panel upright (a phone): a finger dragged up or down scrolls what is in it.
                if (Launcher::Glassy(canvas) && !guide && canvas.h > canvas.w && Launcher::Focus().page >= 0 && Launcher::Focus().pdY > 0 && Launcher::Focus().dMax > 0
                    && !(Launcher::Focus().page == Launcher::SIDE_LAUNCHER && Launcher::LauncherMode() == 1 && Launcher::Look().edit >= 0))
                {
                    static bool dOn = false, dDrag = false; static int dY0 = 0, dS0 = 0;
                    Launcher::GlassFocus& DF = Launcher::Focus();
                    if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT) { dOn = my >= DF.pdY; dY0 = my; dS0 = DF.dScroll; dDrag = false; }
                    else if (e.type == SDL_MOUSEMOTION && dOn)
                    {
                        if (!dDrag && std::abs(my - dY0) > 8 * s) { dDrag = true; dragging = true; }
                        if (dDrag) { DF.freeScroll = true; DF.dScroll = std::max(0, std::min(DF.dMax, dS0 - (my - dY0))); break; }
                    }
                    else if (e.type == SDL_MOUSEBUTTONUP && dOn) { dOn = false; if (dDrag) { dDrag = false; dragging = pressed = false; break; } }
                }
                // The About page's Copy Diagnostics card: show the press at once, before the action on release.
                if (Launcher::Glassy(canvas) && !guide && e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT &&
                    Launcher::Focus().page == Launcher::SIDE_ABOUT && Launcher::Focus().dialog == 0)
                    if (const char* url = Launcher::AboutLinkAt(mx, my))
                        if (std::string(url) == Launcher::kDiagnosticsUrl)
                            Launcher::DiagnosticsPressedAt() = std::chrono::steady_clock::now();
                // The ROMs, Hub and Launcher lists: a finger dragged up or down scrolls them (the chosen row stays where the list was put).
                if (Launcher::Glassy(canvas) && !guide && (Launcher::Focus().page == Launcher::SIDE_ROMS || Launcher::Focus().page == Launcher::SIDE_HUB || Launcher::Focus().page == Launcher::SIDE_LAUNCHER || Launcher::Focus().page == Launcher::SIDE_ABOUT) && Launcher::Focus().rVis > 0)
                {
                    static bool lsOn = false; static int lsY = 0, lsS = 0;
                    Launcher::GlassFocus& LF = Launcher::Focus();
                    if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT) { const bool ab = LF.page == Launcher::SIDE_ABOUT; lsOn = ab ? (mx >= LF.abX && mx < LF.abX + LF.abW && my >= LF.pY) : (mx >= LF.pX && mx < LF.pX + LF.pW && my >= LF.pY); lsY = my; lsS = LF.rScroll; dragging = false; }
                    else if (e.type == SDL_MOUSEMOTION && lsOn)
                    {
                        if (!dragging && std::abs(my - lsY) > 8 * s) dragging = true;
                        if (dragging) { LF.freeScroll = true; LF.rScroll = std::max(0, lsS - (my - lsY) / std::max(1, LF.page == Launcher::SIDE_ABOUT ? LF.abRow : LF.pRow)); break; }
                    }
                    else if (e.type == SDL_MOUSEBUTTONUP && lsOn) { lsOn = false; if (dragging) { dragging = pressed = false; break; } }
                }
                // The back arrow (a phone sideways): the same as Esc.
                if (Launcher::Glassy(canvas) && e.type == SDL_MOUSEBUTTONUP && !dragging && Launcher::BackAt(mx, my))
                {
                    SDL_Event k; SDL_zero(k);
                    k.type = SDL_KEYDOWN; k.key.state = SDL_PRESSED; k.key.keysym.sym = SDLK_ESCAPE; k.key.keysym.scancode = SDL_SCANCODE_ESCAPE;
                    SDL_PushEvent(&k);
                    break;
                }
                // The About page's cards that open a page (credits, licences, the support codes, the bug page, the website).
                if (Launcher::Glassy(canvas) && !guide && e.type == SDL_MOUSEBUTTONUP && !dragging && Launcher::Focus().page == Launcher::SIDE_ABOUT && Launcher::Focus().dialog == 0)
                    if (const char* url = Launcher::AboutLinkAt(mx, my))
                    {
                        if (std::string(url) == Launcher::kDiagnosticsUrl) { note = copyDiagnostics(); break; }
                        if (SDL_OpenURL(url) != 0) fprintf(stderr, "[launcher] could not open %s: %s\n", url, SDL_GetError());
                        break;
                    }
                // The music bar: previous, play / pause, next.
                if (Launcher::Glassy(canvas) && !guide && e.type == SDL_MOUSEBUTTONUP && !dragging)
                {
                    const int mb = Launcher::MusicAt(mx, my);
                    if (mb >= 0) { Launcher::Music().action = mb; break; }
                }
                // The glass launcher: a section in the sidebar (Settings opens the settings), or Continue.
                if (Launcher::Glassy(canvas) && !guide && e.type == SDL_MOUSEBUTTONUP && !dragging)
                {
                    const int side = Launcher::SideAt(canvas, mx, my);
                    if (side >= 0)
                    {
                        Launcher::Focus().side = -1;
                        if (side == Launcher::SIDE_SETTINGS) toggleGuide();
                        else if (!Launcher::OpenSide(side)) note = std::string(Launcher::SideName(side)) + ": COMING SOON";
                        break;
                    }
                    // (The ROMs page: a click chooses a ROM, or does one of its actions.)
                    if (Launcher::Focus().page == Launcher::SIDE_ROMS || Launcher::Focus().page == Launcher::SIDE_HUB)
                    {
                        Launcher::GlassFocus& RF = Launcher::Focus();
                        const int a = Launcher::RomActionAt(mx, my), r = Launcher::RomRowAt(mx, my);
                        if (a >= 0) { RF.side = -1; RF.pact = a; choose(); }
                        else if (r >= 0) { const bool again = RF.page == Launcher::SIDE_HUB && (Launcher::HubTop() || Launcher::HubMode() == 3 || Launcher::HubMode() == 6 || Launcher::MoverGridRow(r)) && RF.prow == r && RF.side < 0; RF.side = -1; RF.pact = -1; RF.prow = r; if (again) choose(); }
                        break;
                    }
                    if (Launcher::Focus().page == Launcher::SIDE_LAUNCHER)
                    {
                        // (A row's own page: its wheel, bars, presets; Picture asks for a file.)
                        const int lt = Launcher::LookTap(mx, my);
#ifdef _WIN32
                        if (lt == 3) { const std::string path = PickPictureFile(window); if (!path.empty() && !Launcher::LookAddPicture(path)) note = "COULD NOT USE THAT PICTURE"; }
#endif
#ifdef SSR_IOS
                        if (lt == 3) IosPick(IOS_PICK_LOOK); // (Photos)
#endif
                        if (lt) break;
                    }
                    // (A page's list: a click chooses a row; on the chosen one, opens it.)
                    if (Launcher::Focus().page >= 0)
                    {
                        const int r = Launcher::PageRowAt(mx, my);
                        if (r >= 0)
                        {
                            const bool again = Launcher::Focus().prow == r && Launcher::Focus().side < 0;
                            Launcher::Focus().freeScroll = false;
                            Launcher::Focus().side = -1;
                            Launcher::Focus().prow = r;
                            if (again) choose();
                        }
                        break;
                    }
#ifdef SSR_IOS
                    if (Launcher::AddRomsAt(mx, my)) { if (!IosPickRoms()) Launcher::OpenSetup(5); break; } // (iOS's file picker)
#else
                    if (Launcher::AddRomsAt(mx, my)) { Launcher::OpenSetup(5); break; }
#endif
                    if (const int tl = Launcher::ToolAt(mx, my)) { Launcher::Focus().side = -1; onSettings = false; onTabs = true; Launcher::Focus().onSort = true; Launcher::Focus().tool = tl; choose(); break; }
                    if (Launcher::GameOptionsAt(canvas, mx, my) && Launcher::ContinueGame(games, selected, tab) >= 0) { Launcher::Focus().side = -1; onSettings = onTabs = false; Launcher::Focus().banner = 2; choose(); break; }
                    if (Launcher::ContinueAt(canvas, mx, my))
                    {
                        const int cg = Launcher::ContinueGame(games, selected, tab);
                        // (As A on the banner's Continue: the game starts. With the focus cleared and
                        // nothing else, a tap or click here opened the game's menu instead.)
                        if (cg >= 0) { selected = cg; onSettings = onTabs = false; Launcher::Focus() = Launcher::GlassFocus{}; Launcher::Focus().banner = 1; choose(); }
                        break;
                    }
                }
                if (Launcher::Glassy(canvas) && !guide && Launcher::Focus().page >= 0) break; // (no games under a page)
                if (((guide && !Launcher::Glassy(canvas)) || !Launcher::Glassy(canvas)) && e.type == SDL_MOUSEBUTTONUP && my < (canvas.h > canvas.w ? 43 : 22) * s && !dragging)
                {
                    if (guide && mx < canvas.w / 4) { if (!page.Back()) guide = false; }
                    else if (!guide && mx > canvas.w * 3 / 4) toggleGuide();
#ifdef __ANDROID__
                    else if (!guide && mx < canvas.w / 4) chooseRomFolder();
#elif defined(SSR_IOS)
                    else if (!guide && mx < canvas.w / 4) OpenFolder(fo.roms);
#endif
                    break;
                }
                if (guide && Launcher::Glassy(canvas))
                {
                    // (The glass settings page: a tap or click chooses a row, again changes it; BACK goes back; a finger dragged scrolls the list.)
                    if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT) { downY = my; downScroll = setMenu.scrollPx; pressed = true; dragging = false; }
                    else if (e.type == SDL_MOUSEMOTION && pressed)
                    {
                        if (!dragging && std::abs(my - downY) > 8 * s) dragging = true;
                        if (dragging) { setMenu.freeScroll = true; setMenu.scrollPx = downScroll - (my - downY); }
                    }
                    if (e.type == SDL_MOUSEBUTTONUP && dragging) { dragging = pressed = false; break; }
                    if (e.type == SDL_MOUSEBUTTONUP)
                    {
                        pressed = false;
                        // (A section of the sidebar: the settings close and it opens, no Back first.
                        // Settings itself takes a step back: a group to the groups, the groups out.)
                        const int sd = Launcher::SideAt(canvas, mx, my);
                        if (sd == Launcher::SIDE_SETTINGS)
                        {
                            onBack = false;
                            if (!page.Back()) toggleGuide();
                            break;
                        }
                        if (sd >= 0)
                        {
                            guide = false; onBack = false; Launcher::Focus().side = -1;
                            if (!Launcher::OpenSide(sd)) note = std::string(Launcher::SideName(sd)) + ": COMING SOON";
                            break;
                        }
                        // (A picture card of the preview tapped: that choice, stepping the row on until it shows.)
                        bool cardHit = false;
                        if (page.selected >= 0 && page.selected < (int)page.items.size() && page.items[page.selected].key && page.items[page.selected].key[0] != '!')
                            for (const auto& r : setMenu.pickRects)
                                if (mx >= r[0] && mx < r[0] + r[2] && my >= r[1] && my < r[1] + r[3])
                                {
                                    // (The card's choice is in the drawn order; map it to the
                                    // stored value by its shown label before stepping to it.)
                                    int target = r[4];
                                    const Launcher::Setting& s = page.items[page.selected];
                                    if (setMenu.selected >= 0 && setMenu.selected < (int)setMenu.items.size() &&
                                        target < (int)setMenu.items[setMenu.selected].choices.size())
                                    {
                                        const std::string& shown = setMenu.items[setMenu.selected].choices[target];
                                        for (int i = 0; i < (int)s.values.size(); i++) if (s.values[i].second == shown) { target = i; break; }
                                    }
                                    for (size_t k = 0; k < s.values.size() && page.ValueIndex(s) != target; k++) change(1);
                                    cardHit = true;
                                    break;
                                }
                        const int hit = cardHit ? -1 : setMenu.SettingsItemAt(mx, my);
                        if (hit >= 0 && hit < (int)setMap.size())
                        {
                            const int item = setMap[hit];
                            if (item < 0) { onBack = false; if (!page.Back()) guide = false; }
                            else
                            {
                                page.selected = item; onBack = false;
                                // (Touch/mouse: the visible control is the hit target; the row's
                                // name only selects. The pad changes values with Left/Right.)
                                const UiInput::Part* part = nullptr;
                                for (const auto& p : setMenu.parts)
                                    if (p.item == hit && UiInput::InPart(p, mx, my)) { part = &p; break; }
                                if (part && part->intent == UiInput::Intent::Set)
                                {
                                    const Launcher::Setting& s = page.items[item];
                                    const int cur = page.ValueIndex(s), n = (int)s.values.size();
                                    // (The pill's index is the drawn OFF/ON order; the stored values
                                    // may be in another order, so map by the shown label.)
                                    int target = part->value;
                                    if (hit < (int)setMenu.items.size() && target < (int)setMenu.items[hit].choices.size())
                                    {
                                        const std::string& shown = setMenu.items[hit].choices[target];
                                        for (int i = 0; i < n; i++) if (s.values[i].second == shown) { target = i; break; }
                                    }
                                    if (n > 0 && target != cur)
                                    {
                                        const int fwd = (target - cur + n) % n, back = (cur - target + n) % n;
                                        const int steps = fwd <= back ? fwd : back;
                                        for (int k = 0; k < steps; k++) change(fwd <= back ? 1 : -1);
                                    }
                                }
                                else if (part && part->intent == UiInput::Intent::Step)
                                    change(part->value < 0 ? -1 : 1);
                                else if (part && part->intent == UiInput::Intent::Open)
                                    change(1);
                                else if (!part)
                                {
                                    const Launcher::Setting& s = page.items[item];
                                    bool onOff = s.values.size() == 2;
                                    for (const auto& v : s.values) onOff = onOff && (v.second == "ON" || v.second == "OFF");
                                    if (onOff)
                                    {
                                        // (The drawn pills: left = OFF, right = ON. Map the label
                                        // to the stored order, then step to it.)
                                        const bool right = mx >= setMenu.ctlX + setMenu.ctlW / 2;
                                        const char* shown = right ? "ON" : "OFF";
                                        int target = 0;
                                        for (int i = 0; i < (int)s.values.size(); i++) if (s.values[i].second == shown) { target = i; break; }
                                        const int cur = page.ValueIndex(s), n = (int)s.values.size();
                                        if (n > 0 && target != cur)
                                        {
                                            const int fwd = (target - cur + n) % n, back = (cur - target + n) % n;
                                            for (int k = 0; k < (fwd <= back ? fwd : back); k++) change(fwd <= back ? 1 : -1);
                                        }
                                    }
                                    else if (s.key && (!strncmp(s.key, "!group", 6) || s.key[0] == '!')) change(1);
                                }
                                // (Focus: the row's name; it only selects.)
                            }
                        }
                    }
                    break;
                }
                if (guide)
                {
                    // The settings: a finger dragged scrolls; a tap chooses an option, a second
                    // tap on it changes it.
                    if (e.type == SDL_MOUSEBUTTONDOWN)
                    {
                        downY = my;
                        downScroll = page.scroll;
                        dragging = false;
                        pressed = true;
                    }
                    else if (e.type == SDL_MOUSEMOTION && pressed)
                    {
                        if (std::abs(my - downY) > page.lineH / 2) dragging = true;
                        if (dragging)
                        {
                            page.follow = false;
                            page.scroll = downScroll - (my - downY) / std::max(1, page.lineH);
                        }
                    }
                    else if (e.type == SDL_MOUSEBUTTONUP)
                    {
                        if (pressed && !dragging)
                        {
                            const int item = page.ItemAt(my);
                            if (item >= 0 && page.items[item].key)
                            {
                                if (item == page.selected) change(1);
                                else page.selected = item;
                                page.follow = false;
                            }
                        }
                        pressed = dragging = false;
                    }
                    break;
                }
                // A tab: shown.
                if (e.type == SDL_MOUSEBUTTONUP && !dragging)
                {
                    const int t = Launcher::TabAt(canvas, mx, my);
                    if (t >= 0)
                    {
                        if (t != tab) setTab(t, "a tap");
                        else Launcher::OpenTabMenu(t); // (the tab shown: its menu)
                        pressed = false;
                        break;
                    }
                }
                // A finger (or the mouse, held) dragged up or down scrolls the list; it chooses
                // nothing and plays nothing.
                const bool leftDown = e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT;
                const bool hz = Launcher::Glassy(canvas) && Launcher::Layout(canvas).horiz; // (a phone sideways: the row of cards scrolls along)
                if (leftDown && my >= (Launcher::Glassy(canvas) ? Launcher::Layout(canvas).top : 22 * s))
                {
                    downY = hz ? mx : my;
                    downScroll = scroll;
                    gridMotion.Begin(scroll, SDL_GetTicks());
                    pressed = true;
                    dragging = false;
                }
                else if (e.type == SDL_MOUSEMOTION && pressed)
                {
                    const int curP = hz ? mx : my;
                    if (!dragging && std::abs(curP - downY) > std::max(6, (int)(8 * Launcher::GU(canvas)))) dragging = true;
                    if (dragging)
                    {
                        follow = false;
                        tapPlay = -1;
                        scroll = std::max(0, downScroll - (curP - downY));
                        Launcher::FollowSelection(view(), selected, scroll, false);
                        gridMotion.Drag(scroll, SDL_GetTicks());
                        break;
                    }
                }
                if (e.type == SDL_MOUSEBUTTONUP && dragging)
                {
                    gridMotion.End(SDL_GetTicks());
                    dragging = pressed = false;
                    break;
                }
                const int i = Launcher::TileAt(view(), scroll, mx, my);
                if (e.type == SDL_MOUSEMOTION && !pressed && e.motion.which != SDL_TOUCH_MOUSEID && i >= 0)
                { selected = i; follow = false; onSettings = onTabs = false; Launcher::Focus() = Launcher::GlassFocus{}; }

                if (e.type == SDL_MOUSEBUTTONUP)
                {
                    // A tap on the chosen game plays it when the finger lifts (not as it lands:
                    // the finger would still be on the screen when the game starts, and touch it).
                    // (The glass launcher: a click on the chosen game opens its menu, as a tap does (glass).)
                    const bool play = tapPlay >= 0 && i == tapPlay && (e.button.which == SDL_TOUCH_MOUSEID || Launcher::Glassy(canvas));
                    tapPlay = -1;
                    dragging = pressed = false;
                    // (The game tapped is what is chosen: SEARCH or a tab left chosen from before (a search
                    // just made) took the tap, and the keyboard opened again in place of the game.)
                    if (play) { onSettings = onTabs = false; Launcher::Focus() = Launcher::GlassFocus{}; choose(); }
                    break;
                }
                // A tap on another game chooses that one; a double click plays.
                const bool touch = e.type == SDL_MOUSEBUTTONDOWN && (e.button.which == SDL_TOUCH_MOUSEID || (Launcher::Glassy(canvas) && e.button.button == SDL_BUTTON_LEFT));
                if (touch && i >= 0 && i == selected)
                {
                    tapPlay = i;
                    break;
                }
                if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT && i >= 0 && e.button.clicks >= 2)
                {
                    choose();
                    break;
                }
                if (i >= 0 && (i != selected || onSettings) && (e.type == SDL_MOUSEBUTTONDOWN || (e.motion.xrel || e.motion.yrel)))
                {
                    selected = i;
                    onSettings = onTabs = false; Launcher::Focus() = Launcher::GlassFocus{};
                    if (!noteKeep) note.clear();
                    noteKeep = false;
                    // Pointer selection leaves the list under the finger; controller movement
                    // follows its chosen card. A partial card must not jump at touch-down.
                    if (e.type == SDL_MOUSEBUTTONDOWN) follow = false;
                }
#ifdef __ANDROID__
                // (Asking for the ROM folder: a tap anywhere.)
                if (e.type == SDL_MOUSEBUTTONDOWN && i < 0 && my >= (Launcher::Glassy(canvas) ? Launcher::Layout(canvas).top : 22 * s) && games.empty()) choose();
#endif
                break;
            }
            case SDL_MOUSEWHEEL:
                // (The settings page scrolls under the wheel, as a finger's drag does.)
                if (Launcher::Glassy(canvas) && guide && setMenu.open)
                {
                    int steps = e.wheel.y;
                    if (e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED) steps = -steps;
                    if (steps) { setMenu.freeScroll = true; setMenu.scrollPx = std::max(0, setMenu.scrollPx - steps * std::max(30, setMenu.rowH * 2)); }
                    break;
                }
                if (Launcher::Glassy(canvas) && !guide && Launcher::NotesScroll(e.wheel.y > 0 ? -2 : 2)) break; // (What's New)
                if (!guide && !setMenu.open && Launcher::Focus().page < 0 && Launcher::Focus().dialog == 0 && Launcher::Focus().popup < 0 && (!Launcher::TilesOn() || Launcher::HandOn()))
                {
                    double steps = e.wheel.y;
#if SDL_VERSION_ATLEAST(2, 0, 18)
                    if (e.wheel.preciseY != 0) steps = e.wheel.preciseY;
#endif
                    if (e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED) steps = -steps;
                    const auto g = Launcher::Layout(canvas);
                    gridMotion.Wheel(-steps * std::max(24.0, g.rowStep * 0.45), scroll, SDL_GetTicks());
                    follow = false;
                    break;
                }
                move(e.wheel.y > 0 ? 3 : 4);
                break;
            default:
                break;
            }
            any = SDL_PollEvent(&e);
        }
        if (quit) break;
#ifdef SSR_UPDATER
        // The update check and install (on threads of their own): shown on CHECK FOR UPDATES, a
        // new version said under the list too, and the list closed for the new program to start.
        {
            const Updater::Status u = Updater::Get();
            if (u.serial != updateSeen)
            {
                updateSeen = u.serial;
                for (auto* list : { &page.items, &page.all })
                    for (Launcher::Setting& s : *list)
                        if (s.key && !strcmp(s.key, "!updates") && !s.values.empty()) s.values[0].second = u.text;
                if (u.state == Updater::State::Available && !updateAsked && !getenv("SSR_UPDATE_TEST"))
                {
                    updateAsked = true;
                    updateMenu.items = { { u.canInstall ? Updater::PopupInstall() : Updater::PopupOpen(), "" },
                                         { Updater::PopupLater(), "" } };
                    updateMenu.selected = 0;
                    updateMenu.open = true;
                }
                if (u.state == Updater::State::Downloading || u.state == Updater::State::Installed) updateMenu.open = false;
                if (u.state == Updater::State::Installed && Updater::RestartPending()) break;
                // (Tests, without anyone there: SSR_UPDATE_TEST=1 installs what the check finds, as
                // CHECK FOR UPDATES chosen, and closes the list when there is nothing to install.)
                if (getenv("SSR_UPDATE_TEST"))
                {
                    if (u.state == Updater::State::Available && u.canInstall) Updater::Choose();
                    else if (u.state == Updater::State::UpToDate || u.state == Updater::State::Failed ||
                             u.state == Updater::State::Available)
                    {
                        fprintf(stderr, "[launcher] test: update check ended: %s\n", u.text.c_str());
                        break;
                    }
                }
            }
        }
#endif
        // Held directions on any controller (the D-pad or the left stick) repeat.
        int dir = 0;
        for (SDL_GameController* p : pads)
        {
            const int ax = SDL_GameControllerGetAxis(p, SDL_CONTROLLER_AXIS_LEFTX), ay = SDL_GameControllerGetAxis(p, SDL_CONTROLLER_AXIS_LEFTY);
            // (The buttons the directions have in CONTROLS: the D-pad unless changed.)
            auto down = [&](int a) {
                const int in = ctl.Pad(a, ctl.byLabel);
                if (in == Controls::IN_LT || in == Controls::IN_RT)
                    return SDL_GameControllerGetAxis(p, in == Controls::IN_LT ? SDL_CONTROLLER_AXIS_TRIGGERLEFT : SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 16000;
                return SDL_GameControllerGetButton(p, (SDL_GameControllerButton)in) != 0;
            };
            if (down(Controls::LEFT) || ax < -16000) dir = 1;
            else if (down(Controls::RIGHT) || ax > 16000) dir = 2;
            else if (down(Controls::UP) || ay < -16000) dir = 3;
            else if (down(Controls::DOWN) || ay > 16000) dir = 4;
            if (dir) break;
        }
        for (SDL_Joystick* j : joys)
        {
            if (dir) break;
            const Uint8 h = SDL_JoystickNumHats(j) > 0 ? SDL_JoystickGetHat(j, 0) : 0;
            const int ax = SDL_JoystickNumAxes(j) >= 2 ? SDL_JoystickGetAxis(j, 0) : 0, ay = SDL_JoystickNumAxes(j) >= 2 ? SDL_JoystickGetAxis(j, 1) : 0;
            if ((h & SDL_HAT_LEFT) || ax < -16000) dir = 1;
            else if ((h & SDL_HAT_RIGHT) || ax > 16000) dir = 2;
            else if ((h & SDL_HAT_UP) || ay < -16000) dir = 3;
            else if ((h & SDL_HAT_DOWN) || ay > 16000) dir = 4;
        }
        // (A direction let go for under 45 ms is still held: some pads (an 8BitDo Lite 2 on an iPad,
        // #202) drop the D-pad for a moment while it is held, and the list moved twice for one press.)
        {
            static Uint32 dirSeenAt = 0;
            const Uint32 nowTicks = SDL_GetTicks();
            if (dir) dirSeenAt = g_padDirAt = nowTicks;
            else if (heldDir && nowTicks - dirSeenAt < 45) dir = heldDir;
        }
        held = dir && dir == heldDir ? held + 1 : dir ? 1 : 0;
        heldDir = dir;
        if ((held == 1 || (held > 8 && held % 3 == 0)) && !hadModalMenu && !modalMenuOpen() &&
            !(held == 1 && g_keyDirAt && SDL_GetTicks() - g_keyDirAt < 150) &&
            firstMenuPress(dir == 1 ? Controls::LEFT : dir == 2 ? Controls::RIGHT : dir == 3 ? Controls::UP : Controls::DOWN)) move(dir);
        // (KEYS AND BUTTONS: the capture's 5 seconds.)
        if (keysOpen && keysCapture >= 0 && SDL_GetTicks() > keysUntil)
        {
            keysCapture = -1;
            keysBuild();
        }

#ifdef __ANDROID__
        // FOLDERS: back from the picker with a folder for saves, states, cheats or settings.
        if (!PendingPick().empty() && !JavaBool("picking"))
        {
            const std::string kind = PendingPick();
            PendingPick().clear();
            note = UseOwnFolder(fo, kind, JavaStringStringArg("takePicked", kind), games);
        }
        // Back from Android's folder picker (or its "All files access" page): the folder it
        // gave, and the games in it at once.
        const bool pickingNow = JavaBool("picking");
        if ((wasPicking && !pickingNow) || (needFolder && SDL_GetTicks() - lastFolderCheck > 1000))
        {
            lastFolderCheck = SDL_GetTicks();
            SetRomFolder(fo);
            ResolveFolders(fo, false);
            needFolder = (fo.roms.empty() || !JavaBool("canUseFiles")) && !getenv("SSR_ANDROID_ROMS");
            if (!needFolder)
            {
                MakeDir(fo.saves);
                Launcher::LoadLook(fo.cfg, fo.art, theme, background);
                lastScan = 0;
                fprintf(stderr, "[launcher] ROM folder %s\n", fo.roms.c_str());
            }
        }
        wasPicking = pickingNow;
        // A frontend can open a ROM while the library is already running. The Java side never
        // queues this while a game is active, so no unsaved game is interrupted.
        const std::string incoming = JavaString("takeLaunchRom");
        if (!incoming.empty()) {
            const int game = DirectRom::Ds(incoming, fo.saves, fo.art, games);
            if (game >= 0) { selected = game; launchSelected(); }
            else note = "COULD NOT OPEN THIS ROM";
        }

#endif
        // ROMs put in the folder (or taken out) show up by themselves.
        // Gate the 5-second rescan on directory mtime changes (or explicit focus/folder/import triggers)
        // so an idle launcher does not re-open every ROM and sync saves on the UI thread every 5 s.
        if (lastScan == 0 || SDL_GetTicks() - lastScan > 5000)
        {
            const bool forced = lastScan == 0 || forceRescan;
            lastScan = SDL_GetTicks();
            const uint64_t stamp = RomFoldersStamp(fo);
            if (forced || stamp != lastFoldersStamp)
            {
                forceRescan = false;
                lastFoldersStamp = stamp;
                const std::string current = selected < 0 || selected >= (int)games.size() ? std::string() : games[selected].rom;
                games = FindGames(fo, artCache);
                Launcher::BuildRomList(games, fo.settings);
                gamesEpoch++;
                forceRedraw = true;
                // (KEEP_SCROLL_ON_RESCAN: the list stays where a finger or the wheel put it)
                const int keepScroll = scroll; const bool keepFollow = follow;
                reorderLibrary();
                scroll = keepScroll; follow = keepFollow;
                selected = -1;
                for (size_t i = 0; i < games.size(); i++)
                    if (games[i].rom == current) selected = (int)i;
                if (selected < 0 || view().SpotOf(selected) < 0) selected = Launcher::FirstIn(view());
            }
        }

        if (appBackgrounded) { gridMotion.Stop(); SDL_Delay(50); continue; }
        int ow = 1280, oh = 720;
#ifdef SSR_IOS
        SDL_Rect safeDst = { 0, 0, 0, 0 };
        if (SDL_GetRendererOutputSize(renderer, &ow, &oh) != 0 || ow <= 0 || oh <= 0)
        {
            if (!loggedDrawableError) fprintf(stderr, "[launcher] waiting for drawable: %dx%d %s\n", ow, oh, SDL_GetError());
            loggedDrawableError = true;
            SDL_Delay(16);
            continue; // SDL_PollEvent on the next iteration pumps UIKit's lifecycle.
        }
        loggedDrawableError = false;
        if (ow != loggedDrawableW || oh != loggedDrawableH)
        {
            int pointsW = 0, pointsH = 0;
            SDL_GetWindowSize(window, &pointsW, &pointsH);
            fprintf(stderr, "[launcher] drawable window=%u points=%dx%d pixels=%dx%d\n",
                SDL_GetWindowID(window), pointsW, pointsH, ow, oh);
            loggedDrawableW = ow; loggedDrawableH = oh;
            loggedPresent = false;
        }
        {
            // (The safe area, in the drawable's pixels.)
            // (Set again after a game: its SDL_Quit took every event filter away, and taps on the list
            // came in without the safe area's shift, so the left rail opened the game under it.)
            SDL_EventFilter filterNow = nullptr; void* filterData = nullptr;
            if (!SDL_GetEventFilter(&filterNow, &filterData) || !filterNow) { SDL_SetEventFilter(SafeAreaFilter, nullptr); IosIgnoreControllerPresses(); }
            int pointsW = 1, pointsH = 1;
            SDL_GetWindowSize(window, &pointsW, &pointsH);
            {
                // iPadOS gives and takes back room at the top (the status bar, the window's
                // controls) while the list is up: following it moved the whole list 32 points
                // under the player's finger, so a tap could land on what was there a moment
                // before. The insets only grow until the window's size changes (a turn).
                static int keepW = 0, keepH = 0;
                int t = 0, b = 0, l = 0, r = 0;
                IosSafeInsets(&t, &b, &l, &r);
                if (pointsW != keepW || pointsH != keepH) { keepW = pointsW; keepH = pointsH; g_safeT = t; g_safeB = b; g_safeL = l; g_safeR = r; }
                else { g_safeT = std::max(g_safeT, t); g_safeB = std::max(g_safeB, b); g_safeL = std::max(g_safeL, l); g_safeR = std::max(g_safeR, r); }
            }
            const double px = (double)ow / std::max(1, pointsW);
            safeDst = { (int)(g_safeL * px), (int)(g_safeT * px), 0, 0 };
            ow = std::max(1, ow - (int)((g_safeL + g_safeR) * px));
            oh = std::max(1, oh - (int)((g_safeT + g_safeB) * px));
            safeDst.w = ow; safeDst.h = oh;
        }
#else
        if (SDL_GetRendererOutputSize(renderer, &ow, &oh) != 0 || ow <= 0 || oh <= 0)
        {
            SDL_Delay(16);
            continue; // Keep pumping lifecycle events while the drawable is recreated.
        }
#endif
#ifdef SSR_PHONE
        // Bound software composition work on high density phone displays. (Drawn at 1280 on the long side and
        // stretched 2.3 times on a 2992 wide phone, the writing and icons were soft: 1920 is sharper, 1.6 times.)
        const double scale = std::min(1.0, 1920.0 / std::max(ow, oh));
        ow = std::max(1, (int)(ow * scale));
        oh = std::max(1, (int)(oh * scale));
#endif
        if (ow != canvas.w || oh != canvas.h || !texture)
        {
            canvas.Resize(ow, oh);
            if (texture) SDL_DestroyTexture(texture);
            texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, ow, oh);
            forceRedraw = true;
            needPresent = true;
        }
        if (follow || setMenu.open || guide || Launcher::Focus().page >= 0 || Launcher::Focus().dialog || Launcher::Focus().popup >= 0)
            gridMotion.Stop();
        else
        {
            const auto v = view();
            gridMotion.Advance(SDL_GetTicks(), std::max(0, v.height - (v.g.horiz ? v.g.panelW : v.g.bottom - v.g.top)), scroll);
        }
        if (testBrowseDialog == 19) { folderBrowse = fo.roms; folderFirst = 0; showRomFolder(); testBrowseDialog = 0; }
        else if (testBrowseDialog == 20) { pictureBrowse = fo.roms; pictureRom = games.empty() ? "" : games[0].rom; pictureFirst = 0; showPictureFolder(); testBrowseDialog = 0; }
        // (SSR_LIST_ITEM: once the canvas has its size, so the glass launcher's menu is there to use.)
        if (testItem && selected >= 0)
        {
            if (selected < (int)games.size()) Launcher::SetPopupFlags(games[selected]);
#if defined(_WIN32) || defined(FULLDEX_NATIVE_PC_LINUX)
                    Launcher::PopupEmu3ds() = Launcher::Popup3ds() && N3ds::EmuHere(); // (Play (Emulator), item 15)
#endif
            Launcher::Focus().popup = atoi(testItem); testItem = nullptr; choose();
        }
        // A controller's buttons named as it has them (PlayStation's CROSS, TRIANGLE, ...) and as
        // CONTROLS has them, while one is connected.
        const bool padIn = !pads.empty() || !joys.empty();
        auto btn = [&](int a) {
            const int def = a == Controls::A ? Controls::IN_A : a == Controls::B ? Controls::IN_B
                          : a == Controls::L ? Controls::IN_LB : a == Controls::R ? Controls::IN_RB : a == Controls::X ? Controls::IN_X : Controls::IN_Y;
            return std::string(Controls::InputName(ctl.PadCustom() ? ctl.Pad(a, ctl.byLabel) : def,
                Controls::StyleOf(pads.empty() ? nullptr : pads[0])));
        };
#ifdef SSR_IOS
        const std::string hint = games.empty() ? std::string("FOLDER: YOUR ROMS FOLDER IN THE FILES APP")
                               : padIn ? "TAP A GAME TWICE OR PRESS " + btn(Controls::A) + " TO PLAY    " + btn(Controls::Y) + ": SETTINGS"
                                       : std::string("TAP A GAME TWICE TO PLAY    SETTINGS: AT THE TOP");
        const std::string pageHint = padIn ? "UP / DOWN: CHOOSE    " + btn(Controls::A) + ": CHANGE    " + btn(Controls::B) + ": BACK"
                                           : std::string("TAP AN OPTION THEN TAP AGAIN TO CHANGE    DRAG TO SCROLL");
#elif defined(__ANDROID__)
        const std::string hint = games.empty() ? "TAP OR PRESS " + (padIn ? btn(Controls::A) : std::string("A")) + " TO CHOOSE YOUR ROMS FOLDER    BACK: QUIT"
                               : padIn ? "TAP A GAME TWICE OR PRESS " + btn(Controls::A) + " TO PLAY    " + btn(Controls::L) + " / " + btn(Controls::R) + ": TABS    BACK: QUIT"
                                       : std::string("TAP A GAME TWICE TO PLAY    SETTINGS: AT THE TOP    BACK: QUIT");
        const std::string pageHint = padIn ? "UP / DOWN: CHOOSE    " + btn(Controls::A) + ": CHANGE    " + btn(Controls::B) + ": BACK"
                                           : std::string("TAP AN OPTION THEN TAP AGAIN TO CHANGE    DRAG TO SCROLL    BACK: DONE");
#else
        const std::string hint = games.empty() ? std::string("O: OPEN THE ROMS FOLDER    H: SETTINGS    ESC: QUIT")
                               : padIn ? btn(Controls::A) + ": PLAY    " + btn(Controls::L) + " / " + btn(Controls::R) + ": TABS    " + btn(Controls::Y) + ": SETTINGS    " + btn(Controls::B) + ": QUIT"
                                       : std::string("ENTER: PLAY    Q / E: TABS    H: SETTINGS    ESC: QUIT");
        const std::string pageHint = page.group < 0 ? (padIn ? "UP / DOWN: CHOOSE    " + btn(Controls::A) + ": OPEN    " + btn(Controls::B) + ": BACK"
                                                             : std::string("UP / DOWN: CHOOSE    ENTER: OPEN    ESC: BACK"))
                                   : padIn ? "UP / DOWN: CHOOSE    LEFT / RIGHT / " + btn(Controls::A) + ": CHANGE    " + btn(Controls::B) + ": BACK"
                                           : std::string("UP / DOWN: CHOOSE    LEFT / RIGHT / ENTER: CHANGE    ESC: BACK");
#endif
        if (wasGuide && !guide) { SettingsArt::ClearRowCache(); forceRedraw = true; }
        wasGuide = guide;
        if (guide)
        {
            const bool raWasBusy = raState->busy;
            raPoll();
            if (raWasBusy && !raState->busy) settingsLabelsDirty = true;
            const bool pageChanged = page.group != lastSettingsGroup || page.items.size() != lastSettingsItems || Launcher::SettingsQuery() != lastSettingsQuery;
            if (settingsLabelsDirty || pageChanged || raState->busy)
            {
                lastSettingsGroup = page.group;
                lastSettingsItems = page.items.size();
                lastSettingsQuery = Launcher::SettingsQuery();
                settingsLabelsDirty = false;
                const std::string raLabel = raAccountShown();
                const std::string coverLabel = CoverArt::Key(Launcher::ConfigValue(fo.cfg, "sgdb_key"), fo.dir).empty() ? "ADD" : "SET";
                const std::string savesCfg = Launcher::ConfigValue(fo.cfg, "saves_folder");
                for (Launcher::Setting& it : page.items)
                {
                    if (it.key && !strcmp(it.key, "!ra_login") && !it.values.empty()) it.values[0].second = raLabel;
                    if (it.key && !strcmp(it.key, "!roms_folder") && !it.values.empty() && it.values[0].second == "CHOOSE" && !fo.roms.empty())
                    {
                        // (The folder's own name: a whole path ran over the row's name. The preview shows it all.)
                        std::string p = fo.roms;
                        while (p.size() > 1 && (p.back() == '/' || p.back() == '\\')) p.pop_back();
                        const size_t cut = p.find_last_of("/\\");
                        it.values[0].second = cut == std::string::npos ? p : p.substr(cut + 1);
                    }
                    if (it.key && !strcmp(it.key, "!folders") && !it.values.empty() && it.values[0].second == "TIDY") it.values[0].second = FoldersShown(fo);
                    if (it.key && !strcmp(it.key, "!cover_key") && !it.values.empty()) it.values[0].second = coverLabel;
                    if (it.key && !strcmp(it.key, "!more_roms") && !it.values.empty() && !fo.moreRoms.empty()) it.values[0].second = UiLang::F("{0} ADDED", { std::to_string(fo.moreRoms.size()) });
                    if (it.key && (!strcmp(it.key, "!states_folder") || !strcmp(it.key, "!cheats_folder") || !strcmp(it.key, "!settings_folder")) && !it.values.empty() && it.values[0].second == "FULLDEX'S") it.values[0].second = OwnFolderShown(fo, it.key);
#ifdef __ANDROID__
                    if (it.key && !strcmp(it.key, "!saves_folder") && !it.values.empty() && it.values[0].second == "FULLDEX'S") it.values[0].second = OwnFolderShown(fo, it.key);
                    if (it.key && PendingPick().empty() && !it.values.empty() && it.values[0].second == "CHOOSE THE FOLDER...") it.values[0].second = OwnFolderShown(fo, it.key);
#endif
                    if (it.key && !strcmp(it.key, "!saves_folder") && !it.values.empty() && it.values[0].second == "BESIDE THE ROMS") { if (!savesCfg.empty()) it.values[0].second = savesCfg; }
                }
                forceRedraw = true;
            }
        }
        else if (!guide && !(Launcher::Focus().dialog == 3 && Launcher::Glassy(canvas)))
        {
            FillUpdateStatus();
#ifdef __ANDROID__
            {
                // (A page opened on a phone held upright: the screen turns sideways for it, back again when it closes.)
                static int lastLand = 0;
                static const bool forceLand = getenv("SSR_ANDROID_LANDSCAPE") != nullptr; // (test)
                const int wantLand = forceLand ? 1 : 0; // (the pages stay upright now: they have their own upright layouts)
                if (wantLand != lastLand) { lastLand = wantLand; JavaVoid(wantLand ? "showPageOrientation" : "showLauncherOrientation"); }
                // Launcher > Camera Cutout: told to Android when it changes (and once at the start).
                static int lastCut = -1;
                Launcher::LookLoad();
                const int wantCut = Launcher::Look().avoidCutout ? 1 : 0;
                if (wantCut != lastCut) { lastCut = wantCut; JavaBoolArg("setAvoidCutout", wantCut != 0); }
            }
#endif
            // NOW PLAYING: the music app's song, now and then, for the bar on the home screen (SSR_LIST_NOWPLAYING: a made-up song, for the test picture).
            {
                Launcher::MusicBar& MB = Launcher::Music();
                NowPlaying::Start(); NowPlaying::Want(2);
                NowPlaying::Info np = NowPlaying::Now();
                const bool fake = getenv("SSR_LIST_NOWPLAYING") != nullptr;
                if (fake)
                {
                    np.active = true; np.playing = true; np.canPrev = np.canNext = true; np.title = "Midnight City"; np.artist = "M83"; np.app = "Spotify";
                    if (np.art.empty()) { np.artW = np.artH = 64; np.art.resize(64 * 64); for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) np.art[y * 64 + x] = 0xFF000000u | ((60 + x * 3) << 16) | ((40 + y) << 8) | (200 - y * 2); np.artVersion = 1; }
                }
                MB.shown = NowPlaying::Supported() || fake;
                MB.idle = !np.active && !(np.needAccess && np.soundOn); // (no song names allowed: shown only while something plays)
                MB.blind = np.needAccess; MB.playing = np.playing; MB.canPrev = np.canPrev; MB.canNext = np.canNext;
                MB.title = np.title; MB.artist = np.artist; MB.app = np.app;
                static unsigned artSeen = ~0u;
                if (np.artVersion != artSeen) { artSeen = np.artVersion; MB.art = np.art; MB.artW = np.artW; MB.artH = np.artH; forceRedraw = true; }
                if (MB.action >= 0) { if (!fake) NowPlaying::Command(MB.action); MB.action = -1; }
            }
#if defined(SSR_N3DS_PC) && (defined(_WIN32) || defined(FULLDEX_NATIVE_PC_LINUX) || defined(FULLDEX_NATIVE_PC_MAC))
            // (Put On My Switch / Phone: its dialog kept up to date; one note when it ends out of sight.)
            if (Launcher::Focus().dialog == 21) { N3ds::SetupFill(Launcher::Focus()); Launcher::Focus().drow = std::min(Launcher::Focus().drow, std::max(0, (int)Launcher::Focus().dItems.size() - 1)); }
            else if (N3ds::SJ().open) { std::lock_guard<std::mutex> sl(N3ds::SJ().m); N3ds::SJ().open = false; }
            if (note.empty()) note = N3ds::SetupNote();
#endif
#ifdef SSR_N3DS_PC
            n3dsPrep = N3ds::Peek();
            // (Test: SSR_PREP_PREVIEW=name|step|done|total|elapsed|counting|run, ready or failed[|error]: the preparing card
            // as it would be then, for pictures of it.)
            if (const char* pv = getenv("SSR_PREP_PREVIEW"))
            {
                std::vector<std::string> f;
                for (std::string all = pv, part; ; ) { const size_t b = all.find('|'); f.push_back(all.substr(0, b)); if (b == std::string::npos) break; all = all.substr(b + 1); }
                if (f.size() >= 7)
                {
                    n3dsPrep = N3ds::StatusInfo();
                    n3dsPrep.active = true; n3dsPrep.name = f[0]; n3dsPrep.step = f[1];
                    n3dsPrep.done = atoi(f[2].c_str()); n3dsPrep.total = atoi(f[3].c_str());
                    n3dsPrep.elapsed = atoll(f[4].c_str()); n3dsPrep.counting = atoll(f[5].c_str());
                    n3dsPrep.finished = f[6] != "run"; n3dsPrep.failed = f[6] == "failed"; n3dsPrep.running = f[6] == "run";
                    if (f.size() > 7) n3dsPrep.error = f[7];
                }
            }
            if (n3dsPrep.active)
                for (Launcher::Game& g : games) if (g.platform == Launcher::N3DS && !g.built) g.built = N3ds::Prepared(g);
#elif defined(__ANDROID__)
            // (The 3DS games' copying and building: how it goes, twice a second.)
            static int n3dsPoll = 0;
            if (++n3dsPoll >= 30)
            {
                n3dsPoll = 0;
                const std::string n3 = JavaString("threeDsNote");
                if (!n3.empty()) note = n3;
                bool any = false;
                for (const Launcher::Game& g : games) any |= g.platform == Launcher::N3DS;
                if (any)
                {
                    const bool busy3ds = JavaBool("threeDsBusy");
                    // (Built, or code from a PC taken: the tile and menu say so.)
                    for (Launcher::Game& g : games)
                        if (g.platform == Launcher::N3DS && !busy3ds)
                        {
                            const bool builtNow = JavaBoolStringArg("threeDsBuilt", N3ds::IdOf(g));
                            if (builtNow != g.built) { g.built = builtNow; gamesEpoch++; }
                        }
                    // (Back from a game: its save copied to the saves folder.)
                    if (!busy3ds)
                        for (const Launcher::Game& g : games)
                            if (g.platform == Launcher::N3DS) N3ds::SyncSave(g, fo.saves + "/" + g.saveName);
                    // (The first Play's copy done: the game starts.)
                    std::string& afterAdd = N3dsAfterAdd();
                    if (!afterAdd.empty() && !busy3ds)
                    {
                        for (const Launcher::Game& g : games)
                            if (g.platform == Launcher::N3DS && "build:" + g.folder == afterAdd && N3ds::Added(g)) JavaStringArg("threeDsBuild", N3ds::IdOf(g));
                        afterAdd.clear();
                    }
                    static std::set<std::string> codesTried;
                    bool takingCode = false; // (game code from a PC being taken in: the first Play waits for it)
                    if (!busy3ds)
                        for (const Launcher::Game& g : games)
                        {
                            const auto pc = N3ds::PhoneCodes().find(N3ds::IdOf(g));
                            if (g.platform != Launcher::N3DS || g.built || !N3ds::Added(g) || pc == N3ds::PhoneCodes().end() || !codesTried.insert(pc->second).second) continue;
                            JavaStringArg("threeDsImportFile", N3ds::IdOf(g) + "\n" + pc->second);
                            takingCode = true;
                            break;
                        }
                    std::string& autoPlay = N3dsAutoPlay();
                    if (!autoPlay.empty() && !busy3ds && !takingCode)
                    {
                        for (const Launcher::Game& g : games)
                            if (g.platform == Launcher::N3DS && g.folder == autoPlay && N3ds::Added(g)) { JavaStringArg("threeDsPlay", N3ds::IdOf(g)); note = "STARTING " + g.name; }
                        autoPlay.clear();
                    }
                }
            }
#endif
            // (Handheld: All Games just opened shows the All tab; its twelve have no tabs to be on.)
            if (Launcher::HandOn() && Launcher::Focus().page < 0)
            {
                if (Launcher::HandOpened()) { Launcher::HandOpened() = false; tab = Launcher::TAB_ALL; scroll = 0; onTabs = false; const Launcher::View hv = view(); if (hv.SpotOf(selected) < 0) selected = Launcher::FirstIn(hv); }
                if (!Launcher::HandAll() && onTabs) { onTabs = false; Launcher::Focus().onSort = false; const Launcher::View hv = view(); if (hv.SpotOf(selected) < 0 && Launcher::FirstIn(hv) >= 0) selected = Launcher::FirstIn(hv); }
            }
        }
        {
            // (FIND ARTWORK ONLINE's answer: the cover kept as the game's picture, as an imported one is.)
            CoverArt::Answer ca;
            if (CoverArt::Take(ca))
            {
                fprintf(stderr, "[cover] %s: %s\n", ca.rom.c_str(), ca.ok ? "found" : ca.error.c_str());
                if (ca.ok)
                {
                    const std::string tmp = fo.settings + "/steamgriddb-cover.tmp";
                    if (FILE* f = fopen(tmp.c_str(), "wb")) { fwrite(ca.image.data(), 1, ca.image.size(), f); fclose(f); }
                    importPicture(ca.rom, tmp);
                    remove(tmp.c_str());
                    if (note == "PICTURE CHANGED") note = UiLang::F("COVER {0} OF {1} FROM STEAMGRIDDB: FIND IT AGAIN FOR ANOTHER", { std::to_string(ca.index + 1), std::to_string(ca.total) });
                }
                else note = ca.error;
                forceRedraw = true;
            }
            // (Tests: SSR_TEST_COVER=a game code, its cover looked for once at the start.)
            static int testCover = 0; // (tried each pass until the game is listed under that name: a hack's name comes a moment after)
            if (const char* tc = getenv("SSR_TEST_COVER"); tc && testCover >= 0 && testCover++ < 400)
                for (const auto& g : games)
                    if (g.code == tc || Launcher::ShortName(g) == tc) { CoverArt::Start(g.rom, Launcher::ShortName(g), CoverArt::Key(Launcher::ConfigValue(fo.cfg, "sgdb_key"), fo.dir)); testCover = -1; break; }
        }
        // (Tests: SSR_TEST_BGTASK=words: a background job of that name going from the start, for a picture of the strip.)
        if (const char* bt = getenv("SSR_TEST_BGTASK")) { static bool begun = false; if (!begun) { begun = true; BgTasks::Begin(bt); } }
        int bgOthers = 0; float bgSec = 0;
        const bool bgTaskActive = !BgTasks::Shown(bgOthers, bgSec).empty();
        bool animated = !Launcher::Glassy(canvas) || forceRedraw || bgTaskActive || prevBgTask || Launcher::SnowNow() ||
            gridMotion.Active() || dragging || (Launcher::TilesHome() && (Launcher::Carousel().active || Launcher::Carousel().drag != 0)) ||
            (guide && (raOpen || keysOpen)) || Launcher::Focus().dialog == 21;
#ifdef SSR_UPDATER
        if (updateMenu.open) animated = true;
#endif
#ifdef SSR_N3DS_PC
        if (n3dsPrep.active) animated = true;
#endif
        auto makeGlassKey = [&]() -> std::string {
            const Launcher::GlassFocus& F = Launcher::Focus();
            const Launcher::MusicBar& MB = Launcher::Music();
            bool hasCountdown = false;
            for (const auto& g : games) if (g.comingSoon && g.soonAt > 0) { hasCountdown = true; break; }
            std::string k;
            k.reserve(512);
            k += std::to_string(canvas.w) + "x" + std::to_string(canvas.h) + "|" + std::to_string(guide) + "," + std::to_string(onBack) + "," + std::to_string(padIn) + "|";
            k += std::to_string(F.side) + "," + std::to_string(F.banner) + "," + std::to_string(F.popup) + "," + std::to_string(F.dialog) + "," +
                 std::to_string(F.drow) + "," + std::to_string(F.page) + "," + std::to_string(F.prow) + "," + std::to_string(F.upState) + F.upText + "," +
                 std::to_string(F.nScroll) + "," + std::to_string(F.rScroll) + "," + std::to_string(F.dScroll) + "," + std::to_string(F.onSort) + "," +
                 std::to_string(F.tool) + "," + std::to_string(F.pact) + "," + std::to_string(F.kbFor) + "," + std::to_string(F.dItems.size()) + "|" +
                 F.text + "|" + F.dTitle + "|" + F.dMsg + "|";
            k += Launcher::SortKey() + "|" + Launcher::SearchText() + "|" + Launcher::TabsSig() + "|" + Launcher::HubSig() + "|" +
                 std::to_string(Launcher::RomList().size()) + "," +
                 std::to_string(std::count_if(Launcher::RomList().begin(), Launcher::RomList().end(), [](const Launcher::Game& g) { return g.hidden; })) + "|" +
                 std::to_string(kb.open) + "," + std::to_string(kb.selected) + "," + std::to_string(kbLayer) + "|" +
                 std::to_string(games.size()) + "," + std::to_string(gamesEpoch) + "," + std::to_string(lookEpoch) + "|" +
                 Launcher::BackdropRom() + "|" + std::to_string(tab) + "," + std::to_string(selected) + "," + std::to_string(scroll) + "," +
                 std::to_string(follow) + "," + std::to_string(onTabs) + "," + std::to_string(onSettings) + "," +
                 std::to_string(Launcher::HandAll()) + "," + std::to_string(Launcher::TilesOn()) + "," + std::to_string(UiLang::lang) + "," +
                 std::to_string(UiScale()) + "|" + note + "|" + hint + "|";
            k += std::to_string(MB.shown) + "," + std::to_string(MB.idle) + "," + std::to_string(MB.blind) + "," + std::to_string(MB.playing) + "|" +
                 MB.title + "|" + MB.artist + "|" + MB.app + "|";
            if (guide)
            {
                k += "G:" + std::to_string(page.group) + "," + std::to_string(page.selected) + "," + std::to_string(page.scroll) + "," +
                     std::to_string(setMenu.selected) + "," + std::to_string(setMenu.scrollPx) + "," + std::to_string(raState->busy) + "|" +
                     Launcher::SettingsQuery() + "|";
                for (const std::string& l : page.lines) { k += l; k += '\n'; }
                for (const Launcher::Setting& it : page.items)
                    if (it.key && it.key[0] == '!' && !it.values.empty()) { k += it.values[0].second; k += '|'; }
            }
            if (hasCountdown) k += "|T:" + std::to_string((long long)(time(nullptr) / 60));
            return k;
        };
        const std::string keyNow = animated ? std::string() : makeGlassKey();
        const bool needRedraw = animated || keyNow != glassKey;
        if (needRedraw)
        {
        if (guide)
        {
            if (Launcher::Glassy(canvas))
            {
                // (The pause menu's glass settings pages, ui_settings.h, over the chosen game's picture blurred.)
                setMenu.touchRows = Launcher::PhoneUi() && !Launcher::LargeUi() ? 1.5f : 1.0f; // (a phone: rows big enough for a finger, the page larger)
                setMenu.laneK = Launcher::PhoneUi() ? std::max(0.42f, Launcher::GU(canvas) * (480.0f / 720.0f) * 0.94f * 1.3f) : 0.0f; // (by the launcher's own unit: right upright too)
                { static int lastSel = -99; if (page.selected != lastSel) { lastSel = page.selected; setMenu.freeScroll = false; } }
                Launcher::BuildSettingsMenu(setMenu, setMap, page, onBack);
                Launcher::PreviewFrames(canvas, games);
                Launcher::DrawSettingsPage(canvas, setMenu, games, tab, scroll, Launcher::SettingsPageTitle(page),
                                           padIn ? btn(Controls::A) + (page.group < 0 ? ": OPEN    " : ": CHANGE    ") + btn(Controls::B) + ": BACK"
                                                 : std::string(page.group < 0 ? "ENTER: OPEN    ESC: BACK" : "ENTER: CHANGE    ESC: BACK"), theme);
            }
            else page.Draw(canvas, pageHint, theme);
            if (raOpen)
                raMenu.Draw(canvas, "RETROACHIEVEMENTS: LOG IN",
                            raField == 0 ? "TYPE YOUR USER NAME, THEN ENTER" : raField == 1 ? "TYPE YOUR PASSWORD, THEN ENTER" : "ENTER: LOG IN   ESC: CANCEL",
                            raNote);
            if (keysOpen)
            {
                std::string kh = keysCapture >= 0 ? (keysKeyboard ? "ESC: LEAVE IT AS IT WAS" : "OR WAIT 5 SECONDS: AS IT WAS")
                               : padIn ? btn(Controls::A) + ": CHANGE   " + btn(Controls::B) + ": BACK" : std::string("ENTER: CHANGE   ESC: BACK");
                if (keysCapture < 0 && keysMenu.selected == 0) kh = "CHANGE: KEYBOARD OR CONTROLLER";
                else if (keysCapture < 0)
                    if (const char* h = Controls::ActionHint(keysMenu.selected - keysFirst)) kh = h;
                keysMenu.Draw(canvas, "KEYS AND BUTTONS", kh);
            }
        }
        else if (!guide && Launcher::Focus().dialog == 3 && Launcher::Glassy(canvas))
        {
            // (Rename: the pause menu's keyboard page over the whole screen.)
            if (!kb.open) { kbLayer = 0; kbBuild(); }
            Launcher::GlassBackdrop(canvas, selected >= 0 && selected < (int)games.size() ? &games[selected] : nullptr); // (the game's picture, blurred)
            kb.Draw(canvas, Launcher::KbTitle(), padIn ? btn(Controls::A) + ": TYPE    " + btn(Controls::X) + ": DELETE    START: SAVE    " + btn(Controls::B) + ": CANCEL"
                                          : std::string("TYPE OR CLICK THE KEYS    ENTER: SAVE    ESC: CANCEL"));
        }
        else
        {
            const bool bannerOnly = (!Launcher::TilesOn() || Launcher::HandOn()) && (onSettings || onTabs || Launcher::Focus().side >= 0 || Launcher::Focus().banner);
            const int gridSelected = bannerOnly ? -1 : selected;
            const int menuGame = Launcher::Focus().popup >= 0 ? selected : -1;
            Launcher::Draw(canvas, games, tab, gridSelected, scroll, note, (Launcher::Focus().popup >= 0 || Launcher::Focus().dialog || Launcher::Focus().page >= 0) ? (padIn ? btn(Controls::A) + ": CHOOSE    " + btn(Controls::B) + ": BACK" : std::string("ENTER: CHOOSE    ESC: BACK")) : hint, theme, follow, onTabs, onSettings, menuGame);
        }
#ifdef SSR_UPDATER
        if (updateMenu.open)
            updateMenu.Draw(canvas, Updater::PopupTitle(),
                            padIn ? btn(Controls::A) + ": CHOOSE    " + btn(Controls::B) + ": LATER"
                                  : "ENTER: CHOOSE    ESC: LATER",
                            Updater::PopupNote(Updater::Get().canInstall));
#endif
        {
            // The title band's buttons (for touch screens and the mouse): SETTINGS, or BACK in
            // the settings; on Android FOLDER, to choose the ROM folder again.
            const int s = std::max(1, std::min(canvas.w, canvas.h) / 240);
            // (The chosen one, by the D-pad: framed as a game is.)
            const int buttonY = canvas.h > canvas.w ? 21 * s : 0;
            auto button = [&](int x, const char* text, bool on) {
                if (on) canvas.Fill(x - 3 * s, buttonY + 4 * s, Canvas::TextWidth(text, s) + 5 * s, 13 * s, theme.frame);
                Launcher::ModernText(canvas, x, buttonY + 7 * s, text, s, on ? theme.title : theme.pokemon ? 0xFFFFFFFFu : theme.hint);
            };
            if (guide && !Launcher::Glassy(canvas)) button(8 * s, "< BACK", onBack); // (the glass page has its own)
            else if (!Launcher::Glassy(canvas))
            {
                button(canvas.w - 8 * s - Canvas::TextWidth("SETTINGS", s), "SETTINGS", onSettings);
#ifdef SSR_PHONE
                Launcher::ModernText(canvas, 8 * s, buttonY + 7 * s, "FOLDER", s, theme.pokemon ? 0xFFFFFFFFu : theme.hint);
#endif
            }
        }
        // (The glass list says it itself, in its own place: this older text is for the plain list.)
        // (Android too: the glass list's Add Your Games card says where ROMs go and its Add ROMs button chooses the
        // folder. This older text was drawn across that card, and across Welcome To FullDex, on a new phone.)
        const bool plainEmpty = !Launcher::Glassy(canvas);
        if (games.empty() && !guide && plainEmpty)
        {
            const int s = std::max(1, std::min(canvas.w, canvas.h) / 240);
#ifdef __ANDROID__
            const bool asking = needFolder;
            const char* lines[] = { asking ? "CHOOSE YOUR ROMS FOLDER" : "NO GAMES FOUND", "",
                                    asking ? "TAP ANYWHERE: ALLOW ACCESS TO FILES, THEN PICK THE FOLDER" : "NO .NDS FILES IN",
                                    asking ? "WITH YOUR .NDS FILES. SAVES GO IN A SAVES FOLDER INSIDE IT." : fo.roms.c_str(),
                                    "",
                                    "IT PLAYS POKEMON BLACK / WHITE / BLACK 2 / WHITE 2,",
                                    "SOULSILVER / HEARTGOLD / PLATINUM",
                                    "SUPPORTED REGIONAL VERSIONS: SEE THE README" };
            const char* heading = lines[0];
#elif defined(SSR_IOS)
            const char* lines[] = { "NO GAMES FOUND", "",
                                    "PUT YOUR .NDS FILES IN THE FILES APP: ON MY IPHONE (OR IPAD)",
                                    "> POKEMON DS WIDESCREEN > ROMS. TAP FOLDER AT THE TOP TO GO THERE.",
                                    "THEY SHOW UP HERE BY THEMSELVES.", "",
                                    "IT PLAYS POKEMON BLACK / WHITE / BLACK 2 / WHITE 2,",
                                    "SOULSILVER / HEARTGOLD / PLATINUM",
                                    "SUPPORTED REGIONAL VERSIONS: SEE THE README" };
            const char* heading = lines[0];
#else
            const char* lines[] = { "NO GAMES FOUND", "",
                                    "PUT YOUR ROMS IN THE ROMS FOLDER BESIDE THIS PROGRAM.", "THEY SHOW UP HERE BY THEMSELVES.", "",
                                    "IT PLAYS POKEMON BLACK / WHITE / BLACK 2 / WHITE 2,",
                                    "SOULSILVER / HEARTGOLD / PLATINUM",
                                    "SUPPORTED REGIONAL VERSIONS: SEE THE README" };
            const char* heading = lines[0];
#endif
            int y = canvas.h / 3;
            for (const char* l : lines)
            {
                const int ls = l == heading ? s + 1 : s;
                int ts = ls;
                while (ts > 1 && Canvas::TextWidth(l, ts) > canvas.w - 8) ts--;
                canvas.Text((canvas.w - Canvas::TextWidth(l, ts)) / 2, y, l, ts, ls > s ? theme.title : theme.name);
                y += 12 * s;
            }
        }
#ifdef SSR_N3DS_PC
        // (The 3DS first-launch preparation: a glass card like the 3DS setup's dialog, sized in design pixels (GU) so
        // it looks the same in any window: the steps, what it is doing, a bar with how many files and the time left
        // (from how fast it has gone so far, not a fixed guess). The list stays behind it; the game starts by itself.)
        if (n3dsPrep.active)
        {
            using Launcher::GT; using Launcher::GW;
            const float u = Launcher::GU(canvas);
            const uint32_t text = 0xFFF2F5F9u, hint = 0xB3DCE3EDu, green = 0xE69BE8BBu, red = 0xFFF2A08Au;
            const std::string name = Launcher::TitleCase(n3dsPrep.name);
            const int pw = std::min((int)(560 * u), canvas.w - (int)(24 * u)), pad = (int)(24 * u);
            const int x0 = (canvas.w - pw) / 2 + pad, w0 = pw - 2 * pad;
            auto wrap = [&](const std::string& msg0) {
                const std::string msg = LauncherText::Tr(msg0);
                std::vector<std::string> out;
                std::string line, word;
                auto flush = [&]() {
                    if (word.empty()) return;
                    const std::string t = line.empty() ? word : line + " " + word;
                    if (!line.empty() && GW(t, 15 * u, false) > w0) { out.push_back(line); line = word; } else line = t;
                    word.clear();
                };
                for (char ch : msg) { if (ch == ' ') flush(); else word += ch; }
                flush();
                if (!line.empty()) out.push_back(line);
                return out;
            };
            auto clock = [](long long sec) {
                char t[32];
                if (sec >= 3600) snprintf(t, sizeof t, "%lld:%02lld:%02lld", sec / 3600, sec / 60 % 60, sec % 60);
                else snprintf(t, sizeof t, "%lld:%02lld", sec / 60, sec % 60);
                return std::string(t);
            };
            std::string title, msg;
            uint32_t titleInk = text;
            if (n3dsPrep.failed) { title = "Couldn't Prepare " + name; msg = n3dsPrep.error; titleInk = red; }
            else if (n3dsPrep.finished) { title = name + " Is Ready"; msg = "The one-time setup is done. The game is starting."; }
            else { title = "Preparing " + name; msg = "A one-time setup so the game runs at full speed. It starts by itself when it is done."; }
            const std::vector<std::string> lines = wrap(msg);
            // (the steps, the one under way from the preparation's own step)
            const std::string& st = n3dsPrep.step;
            const int now = st == "TRANSLATING THE GAME'S CODE" ? 1 : st == "BUILDING THE GAME'S CODE" ? 2
                          : st == "FINDING THE SHADERS" || st == "PREPARING THE SHADERS" ? 3 : st == "FINISHING" ? 4 : 0;
            const std::vector<std::string> steps = { st == "COPYING THE DUMP" ? "Copying the dump" : st == "UNPACKING THE COMPILER" ? "Unpacking the compiler" : "Getting ready",
                                                     "Translating the game's code", "Building the game's code", "Making the shaders", "Finishing" };
            const bool working = !n3dsPrep.failed && !n3dsPrep.finished;
            const int listH = working ? (int)steps.size() * (int)(32 * u) + (int)(54 * u) : 0, rowH = (int)(48 * u);
            const int ph = pad + (int)(36 * u) + (int)lines.size() * (int)(22 * u) + (int)(16 * u) + listH + (n3dsPrep.failed ? rowH : (int)(22 * u)) + pad;
            const int px = x0 - pad, py = (canvas.h - ph) / 2;
            Glass::Round(canvas, 0, 0, canvas.w, canvas.h, 0, 0xB3000000u);
            Glass::Round(canvas, px, py, pw, ph, 20 * u, 0xFF161B22u, 0x33FFFFFFu, 1.0f * u);
            int y = py + pad;
            if (n3dsPrep.finished && !n3dsPrep.failed)
            {
                const int d = (int)(18 * u);
                Glass::Round(canvas, x0, (int)(y + 14 * u - d * 0.5f), d, d, d * 0.5f, green);
                GT(canvas, x0 + d + (int)(12 * u), y + 14 * u, title, 22 * u, titleInk, true);
            }
            else GT(canvas, x0, y + 14 * u, title, 22 * u, titleInk, true);
            y += (int)(36 * u);
            for (const std::string& l : lines) { GT(canvas, x0, y + 10 * u, l, 15 * u, hint, false); y += (int)(22 * u); }
            y += (int)(16 * u);
            if (working)
            {
                for (int i = 0; i < (int)steps.size(); i++)
                {
                    const int d = (int)(18 * u), state = i < now ? 2 : i == now ? 1 : 0;
                    const float cy = y + 15 * u;
                    if (state == 2) Glass::Round(canvas, x0 + 2, (int)(cy - d * 0.5f), d, d, d * 0.5f, green);
                    else Glass::Round(canvas, x0 + 2, (int)(cy - d * 0.5f), d, d, d * 0.5f, state == 1 ? 0x33FFFFFFu : 0, state == 1 ? 0xF2FFFFFFu : 0x40FFFFFFu, (state == 1 ? 2.5f : 1.5f) * u);
                    GT(canvas, x0 + d + (int)(14 * u), cy, steps[i], 15 * u, state == 1 ? text : hint, state == 1);
                    y += (int)(32 * u);
                }
                // (the bar: the files built so far of all of them; no count yet, a piece moving along it)
                const int bh = std::max(4, (int)(8 * u));
                y += (int)(6 * u);
                Glass::Round(canvas, x0, y, w0, bh, bh * 0.5f, 0x1FFFFFFFu);
                if (n3dsPrep.total > 0)
                    Glass::Round(canvas, x0, y, std::max(bh, (int)((long long)w0 * std::clamp(n3dsPrep.done, 0, n3dsPrep.total) / n3dsPrep.total)), bh, bh * 0.5f, 0xF2F2F5F9u);
                else
                {
                    const int seg = std::max(bh * 4, w0 / 4), x = (int)((SDL_GetTicks() / 6) % (unsigned)(w0 + seg)) - seg;
                    const int a = std::max(0, x), b = std::min(w0, x + seg);
                    if (b - a >= bh) Glass::Round(canvas, x0 + a, y, b - a, bh, bh * 0.5f, 0xF2F2F5F9u);
                }
                // (the time left from how fast the count has gone since it began)
                std::string left = "Working out the time left";
                if (n3dsPrep.total > 0 && n3dsPrep.done > 0 && n3dsPrep.counting >= 20)
                {
                    const double rest = (double)n3dsPrep.counting * (n3dsPrep.total - n3dsPrep.done) / n3dsPrep.done + (now == 2 ? 60.0 : 0.0);
                    const int minutes = (int)std::lround(rest / 60.0);
                    left = minutes <= 1 ? "About a minute left" : minutes < 90 ? "About " + std::to_string(minutes) + " minutes left"
                         : "About " + std::to_string((int)std::lround(rest / 3600.0)) + " hours left";
                }
                GT(canvas, x0, y + bh + 16 * u, left, 13 * u, hint, false);
                const std::string count = n3dsPrep.total > 0 && now == 2 ? std::to_string(n3dsPrep.done) + " of " + std::to_string(n3dsPrep.total) + " files"
                                        : n3dsPrep.total > 0 ? std::to_string(n3dsPrep.done * 100 / std::max(1, n3dsPrep.total)) + "%" : std::string();
                if (!count.empty()) GT(canvas, x0 + w0 - GW(count, 13 * u, false), y + bh + 16 * u, count, 13 * u, hint, false);
                y += (int)(48 * u);
                GT(canvas, x0, y + 8 * u, "Elapsed " + clock(n3dsPrep.elapsed), 13 * u, 0x80DCE3EDu, false);
            }
            else if (n3dsPrep.failed)
            {
                Glass::Glow(canvas, x0, y, w0, rowH, 12 * u, u);
                Glass::Round(canvas, x0, y, w0, rowH, 12 * u, Menu::FrostChosen, Glass::ChosenEdge(), 1.5f * u);
                GT(canvas, x0 + (w0 - GW("Continue", 17 * u, true)) / 2, y + rowH * 0.5f, "Continue", 17 * u, text, true);
            }
            else GT(canvas, x0, y + 8 * u, "Elapsed " + clock(n3dsPrep.elapsed), 13 * u, 0x80DCE3EDu, false);
        }
        // (The ready card lingers a moment, then the game starts without another click.)
        {
            static Uint32 n3dsReadyAt = 0;
            if (n3dsPrep.active && n3dsPrep.finished && !n3dsPrep.failed)
            {
                if (!n3dsReadyAt) n3dsReadyAt = SDL_GetTicks();
                if (SDL_GetTicks() - n3dsReadyAt > 1500 && !N3dsQueue().empty())
                {
                    // (The next one queued.)
                    N3ds::Ack();
                    n3dsReadyAt = 0;
                    while (!N3dsQueue().empty())
                    {
                        const std::string rom = N3dsQueue().front();
                        N3dsQueue().erase(N3dsQueue().begin());
                        int at = -1;
                        for (int i = 0; i < (int)games.size(); i++)
                            if (games[i].platform == Launcher::N3DS && games[i].rom == rom) at = i;
                        if (at >= 0 && !N3ds::Prepared(games[at])) { N3dsPrepRom() = rom; N3ds::StartPrepare(fo.dir, games[at]); break; }
                    }
                }
                else if (SDL_GetTicks() - n3dsReadyAt > 1500 && N3dsQueued())
                {
                    N3ds::Ack();
                    N3dsQueued() = false;
                    N3dsPrepRom().clear();
                    note = "THE 3DS GAMES YOU CHOSE ARE READY TO PLAY";
                    n3dsReadyAt = 0;
                }
                else if (SDL_GetTicks() - n3dsReadyAt > 1500)
                {
                    int at = -1;
                    for (int i = 0; i < (int)games.size(); i++)
                        if (games[i].platform == Launcher::N3DS && games[i].rom == N3dsPrepRom()) at = i;
                    if (at >= 0) { N3ds::Ack(); result = at; quit = true; N3dsPrepRom().clear(); }
                    else N3ds::Ack(); // (no game found: clear the READY card too)
                    n3dsReadyAt = 0;
                }
            }
            else n3dsReadyAt = 0;
        }
#endif
        Launcher::DrawBackgroundTasks(canvas); // (BACKGROUND PROGRESS: a cover, the Theme Gallery, the cloud saves)
        Launcher::DrawSnowFlakes(canvas); // (CHRISTMAS SNOW: falling, behind whatever is drawn)
        glassKey = animated ? std::string() : keyNow;
        forceRedraw = false;
        prevBgTask = bgTaskActive;
        needPresent = true;
        }
        if (needPresent)
        {
            SDL_SetRenderDrawColor(renderer, 16, 16, 16, 255);
            if (!texture || (needRedraw && SDL_UpdateTexture(texture, nullptr, canvas.px.data(), canvas.w * 4) != 0) ||
                SDL_RenderClear(renderer) != 0 || SDL_RenderCopy(renderer, texture, nullptr,
#ifdef SSR_IOS
                                                        safeDst.w > 0 ? &safeDst : nullptr
#else
                                                        nullptr
#endif
                                                        ) != 0)
            {
                fprintf(stderr, "[launcher] drawing failed: %s\n", SDL_GetError());
                if (renderInfo.flags & SDL_RENDERER_SOFTWARE)
                {
                    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Pokemon Fulldex", "The launcher could not draw. Restart the app. Details are in game.log.", window);
                    break;
                }
                // A driver can accept renderer creation but fail its first texture or draw.
                SDL_DestroyRenderer(renderer);
                texture = nullptr;
                forceRedraw = true;
                renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
                if (!renderer)
                {
                    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Pokemon Fulldex", "The launcher could not start its graphics. Details are in game.log.", window);
                    break;
                }
                SDL_GetRendererInfo(renderer, &renderInfo);
                fprintf(stderr, "[launcher] switched to software renderer\n");
                continue;
            }
            SDL_RenderPresent(renderer);
            needPresent = false;
        }
        if (displayCfgDirty || libraryDisplayCheck == 0)
        {
            libraryDisplayCheck = SDL_GetTicks();
            displayCfgDirty = false;
            // (Second screen: whenever the device has one, unless SECOND SCREEN is turned off in Settings.)
            const bool enabled = Launcher::ConfigValue(fo.cfg, "launcher_second") != "0";
            if (enabled && !libraryDisplay)
            {
                libraryDisplay = std::make_unique<AndroidSecondScreen>(true);
                libraryDisplay->Launcher(true);
                SecondInputTicks() = SDL_GetTicks();
                // (Any press or touch: the second screen wakes; five minutes without one: dark.)
                static bool watching = false;
                if (!watching)
                {
                    watching = true;
                    SDL_AddEventWatch([](void*, SDL_Event* ev) -> int {
                        if (ev->type == SDL_KEYDOWN || ev->type == SDL_CONTROLLERBUTTONDOWN || ev->type == SDL_MOUSEBUTTONDOWN ||
                            ev->type == SDL_FINGERDOWN || ev->type == SDL_JOYBUTTONDOWN)
                            SecondInputTicks() = SDL_GetTicks();
                        return 0; }, nullptr);
                }
            }
            else if (!enabled && libraryDisplay) { libraryDisplay.reset(); libraryCardKey.clear(); }
        }
        const uint64_t libraryState = libraryDisplay ? libraryDisplay->State() : 0;
        if (libraryState & DsDisplayState::AcceptingFrames)
        {
            const Launcher::Game* g = selected >= 0 && selected < (int)games.size() ? &games[selected] : nullptr;
            const bool idle = SDL_GetTicks() - SecondInputTicks() > 5u * 60u * 1000u;
            const std::string key = Launcher::SecondScreenKey(g, idle, SDL_GetTicks());
            // (Drawn and sent only when its picture changes.)
            if (key != libraryCardKey)
            {
                libraryCardKey = key;
                Launcher::DrawSecondScreen(libraryCard, g, &canvas, idle);
                libraryDisplay->Submit(libraryCard.px.data(), 640, 480);
            }
        }
        else libraryCardKey.clear();
#ifdef SSR_IOS
        if (!loggedPresent)
        {
            fprintf(stderr, "[launcher] frame presented window=%u renderer=%s canvas=%dx%d drawable=%dx%d\n",
                SDL_GetWindowID(window), renderInfo.name ? renderInfo.name : "unknown",
                canvas.w, canvas.h, loggedDrawableW, loggedDrawableH);
            loggedPresent = true;
        }
#endif
        // (SSR_LIST_KEYS=lrud...: those arrow presses (a: A), once, before the first picture, for the navigation tests.)
        static int keysAge = -1;
        if (keysAge >= 0) keysAge++;
        if (const char* tk = getenv("SSR_LIST_KEYS")) { static bool keysDone = false; if (!keysDone) { keysDone = true; keysAge = 0; for (const char* q = tk; *q; q++) { if (*q == 'a') choose(); else move(*q == 'l' ? 1 : *q == 'r' ? 2 : *q == 'u' ? 3 : 4); } } }
        // (SSR_LIST_CHOOSE=a game code: that game chosen once as a player would, its menu's Play: a 3DS
        // game not prepared yet starts preparing, and SSR_LIST_SHOT waits until that has ended.)
        if (const char* tc = getenv("SSR_LIST_CHOOSE"))
        {
            static bool chosenOnce = false;
            if (!chosenOnce)
            {
                chosenOnce = true;
                for (size_t i = 0; i < games.size(); i++)
                    if (games[i].code == tc) selected = (int)i;
                fprintf(stderr, "[launcher] test: %s chosen as a player would\n", tc);
                launchSelected();
                if (quit) break;
            }
        }
        if (testPick && *testPick)
        {
            for (size_t i = 0; i < games.size(); i++)
                if (games[i].code == testPick) result = (int)i;
            fprintf(stderr, "[launcher] test: %s chosen\n", testPick);
            break;
        }
        // (SSR_LIST_HUB=tradeauto: the first room found joined and the first Pokemon offered; SSR_LIST_SHOT_WAIT=seconds:
        // the picture only after that long, for the test of a trade with another device.)
        static const auto shotStart = std::chrono::steady_clock::now();
        static bool autoJoined = false, autoOffered = false;
        if (const char* at = getenv("SSR_LIST_HUB"); at && !strcmp(at, "tradeauto"))
        {
            const HubLink::Status ls = HubLink::Snapshot();
            if (ls.state == HubLink::State::Off && !autoJoined) Launcher::TradeDo(2, 1);
            if (ls.state == HubLink::State::Browsing && !ls.rooms.empty() && !autoJoined) { HubLink::Join(ls.rooms[0]); autoJoined = true; }
            if (ls.state == HubLink::State::Linked && !ls.mine.any && !autoOffered) { Launcher::TradeDo(Launcher::TRADE_FIRST, 0); autoOffered = true; }
        }
        // (SSR_LIST_HUB=tradeonline: code TEST42 at the relay, the first Pokemon offered, the trade accepted when it can be.)
        static bool autoAccepted = false;
        if (const char* at = getenv("SSR_LIST_HUB"); at && !strcmp(at, "tradeonline"))
        {
            const HubLink::Status ls = HubLink::Snapshot();
            if (ls.state == HubLink::State::Off && !autoJoined) { Launcher::TradeEnterCode(getenv("SSR_TRADE_CODE") ? getenv("SSR_TRADE_CODE") : "TEST42"); autoJoined = true; }
            if (ls.state == HubLink::State::Linked && !ls.mine.any && !autoOffered) { Launcher::TradeDo(Launcher::TRADE_FIRST, 0); autoOffered = true; }
            if (ls.state == HubLink::State::Linked && ls.mine.any && ls.theirs.any && ls.theyCanTake && !ls.iAccepted && !autoAccepted) { HubLink::Accept(true); autoAccepted = true; }
        }
#if defined(SSR_N3DS_PC) && (defined(_WIN32) || defined(FULLDEX_NATIVE_PC_LINUX))
        // (Tests of the HD texture packs, Windows and Linux: SSR_SETUP_OPEN=a 3DS title id opens Put On My Switch's dialog for that game
        // once (SSR_SETUP_KIND=2: Put On My Phone); SSR_SETUP_DROP=path|path drops those on the window once the dialog
        // is up, as a player drags a pack's folder or zip onto it.)
        if (const char* so = getenv("SSR_SETUP_OPEN"))
        {
            static bool soDone = false;
            if (!soDone)
            {
                soDone = true;
                const char* sk = getenv("SSR_SETUP_KIND");
                for (int gi = 0; gi < (int)games.size(); gi++)
                    // (a DS game by its code, Linux's Put On My Switch: SSR_SETUP_OPEN=CPUE SSR_SETUP_KIND=4 or menu)
                    // (SSR_SETUP_OPEN=BPEE: English Emerald's options (menu) or its dialog, kind 6 or 7)
                    if (Launcher::NativeGbaBuildable(games[gi]) && !strcmp(so, "BPEE") && sk)
                    {
                        if (!strcmp(sk, "menu"))
                        {
                            selected = gi; Launcher::Focus().banner = 2; Launcher::Focus().popup = 0;
                            Launcher::Popup3ds() = false; Launcher::PopupNativeDs() = false; Launcher::PopupNativePc() = true;
                        }
                        else
                        {
                            N3ds::SetupOpenAndGo(fo.dir, games[gi], atoi(sk));
                            Launcher::Focus().dialog = 21; Launcher::Focus().drow = 0; N3ds::SetupFill(Launcher::Focus());
                        }
                        keysAge = 0;
                        fprintf(stderr, "[launcher] test: English Emerald, %s\n", sk);
                        break;
                    }
                    else if (const Launcher::Game& g = games[gi]; ((g.platform == Launcher::N3DS && !g.hack && N3ds::IdOf(g) == so) || (g.platform == Launcher::DS && g.code == so)) && sk && !strcmp(sk, "menu"))
                    {
                        // (SSR_SETUP_KIND=menu: the game's options, as Game Options opens them, for a picture of its rows)
                        selected = gi; Launcher::Focus().banner = 2; Launcher::Focus().popup = 0;
                        Launcher::Popup3ds() = g.platform == Launcher::N3DS; Launcher::PopupEmu3ds() = Launcher::Popup3ds() && N3ds::EmuHere(); Launcher::PopupNativeDs() = g.platform == Launcher::DS; Launcher::PopupNativeIos() = false; Launcher::PopupNativePhone() = false;
                        keysAge = 0;
                        fprintf(stderr, "[launcher] test: the game options for %s\n", so);
                        break;
                    }
                    else if ((g.platform == Launcher::N3DS && !g.hack && N3ds::IdOf(g) == so) || (g.platform == Launcher::DS && g.code == so))
                    {
                        if (sk && !strcmp(sk, "delete")) N3ds::SetupOpenDeleteNative(fo.dir, g); // (SSR_SETUP_KIND=delete: Delete Native Build's question)
                        else N3ds::SetupOpenAndGo(fo.dir, g, sk ? atoi(sk) : 1);
                        Launcher::Focus().dialog = 21; Launcher::Focus().drow = 0; N3ds::SetupFill(Launcher::Focus());
                        keysAge = 0;
                        fprintf(stderr, "[launcher] test: the 3DS setup's dialog for %s\n", so);
                        break;
                    }
            }
        }
        if (const char* sd = getenv("SSR_SETUP_DROP"))
        {
            static bool sdDone = false;
            if (!sdDone && Launcher::Focus().dialog == 21 && keysAge >= 1)
            {
                sdDone = true;
                const std::string all = sd;
                for (size_t a = 0; a <= all.size();)
                {
                    size_t b = all.find('|', a);
                    if (b == std::string::npos) b = all.size();
                    const std::string one = all.substr(a, b - a);
                    if (!one.empty()) fprintf(stderr, "[launcher] test: %s dropped: %s\n", one.c_str(), N3ds::SetupDrop(one) ? "taken by the dialog" : "not taken");
                    a = b + 1;
                }
            }
        }
        // (Tests of Put On My Switch: SSR_SETUP_TEST=folder chooses Save To A Folder Instead once its dialog is
        // up; SSR_SETUP_SHOTS=prefix keeps a picture of the dialog every 20 seconds, prefix-0.bmp and on.)
        if (const char* st = getenv("SSR_SETUP_TEST"))
        {
            static bool stDone = false;
            // (SSR_SETUP_TEST=card: the first SD card the dialog lists)
            if (!stDone && Launcher::Focus().dialog == 21 && keysAge >= 3 && !strcmp(st, "card"))
                for (const std::string& dp : Launcher::Focus().dPaths) if (dp.rfind("#card:", 0) == 0) { stDone = true; fprintf(stderr, "[launcher] test: %s\n", dp.c_str()); N3ds::SetupPick(dp); Launcher::Focus().drow = 0; break; }
            if (!stDone && Launcher::Focus().dialog == 21 && keysAge >= 3) { stDone = true; if (!strcmp(st, "folder")) { N3ds::SetupPick("#folder"); Launcher::Focus().drow = 0; } else if (!strcmp(st, "texadd") || !strcmp(st, "texremove") || !strcmp(st, "deletenative")) { N3ds::SetupPick(std::string("#") + st); Launcher::Focus().drow = 0; } else if (!strcmp(st, "card")) { const auto paths = Launcher::Focus().dPaths; for (const std::string& dp : paths) if (dp.rfind("#card:", 0) == 0) { N3ds::SetupPick(dp); Launcher::Focus().drow = 0; break; } } }
        }
        if (const char* sp = getenv("SSR_SETUP_SHOTS"))
        {
            static auto lastShot = std::chrono::steady_clock::now() - std::chrono::seconds(60);
            static int shotN = 0;
            if ((Launcher::Focus().dialog == 21 || Launcher::Focus().popup >= 0) && keysAge >= 3 && std::chrono::steady_clock::now() - lastShot >= std::chrono::seconds(20))
            {
                lastShot = std::chrono::steady_clock::now();
                const std::string file = std::string(sp) + "-" + std::to_string(shotN++) + ".bmp";
                if (SDL_Surface* sf = SDL_CreateRGBSurfaceWithFormatFrom(canvas.px.data(), canvas.w, canvas.h, 32, canvas.w * 4, SDL_PIXELFORMAT_ARGB8888)) { SDL_SaveBMP(sf, file.c_str()); SDL_FreeSurface(sf); }
            }
        }
#endif
        const char* shotWait = getenv("SSR_LIST_SHOT_WAIT");
#ifdef SSR_N3DS_PC
        const bool preparing = N3ds::P().running;
#else
        const bool preparing = false;
#endif
        if (testShot && *testShot && !preparing && (keysAge < 0 || keysAge >= 4) && (!shotWait || std::chrono::steady_clock::now() - shotStart >= std::chrono::seconds(atoi(shotWait))))
        {
#ifdef SSR_POKEMON_HUB
            // (SSR_INSPECT_SHOT=file.bmp: the second screen's Pokemon inspector as it would be sent, for the tests.)
            if (const char* is = getenv("SSR_INSPECT_SHOT"))
            {
                // (SSR_SECOND_GAME=code: that game's card; SSR_SECOND_INSPECT=1: the inspector even with the Summary open.)
                Canvas card; card.Resize(640, 480);
                const Launcher::Game* sg = selected >= 0 && selected < (int)games.size() ? &games[selected] : nullptr;
                if (const char* gc = getenv("SSR_SECOND_GAME")) for (const Launcher::Game& x : games) if (x.code == gc || x.rom.find(gc) != std::string::npos) { sg = &x; break; }
                const bool keepSum = Launcher::Mover().summary;
                if (getenv("SSR_SECOND_INSPECT")) Launcher::Mover().summary = false;
                fprintf(stderr, "[launcher] test: second screen %s\n", Launcher::SecondScreenKey(sg, false, SDL_GetTicks()).c_str());
                Launcher::DrawSecondScreen(card, sg, &canvas, false);
                Launcher::Mover().summary = keepSum;
                if (SDL_Surface* sf = SDL_CreateRGBSurfaceWithFormatFrom(card.px.data(), card.w, card.h, 32, card.w * 4, SDL_PIXELFORMAT_ARGB8888)) { SDL_SaveBMP(sf, is); SDL_FreeSurface(sf); }
            }
#endif
            if (SDL_Surface* sf = SDL_CreateRGBSurfaceWithFormatFrom(canvas.px.data(), canvas.w, canvas.h, 32, canvas.w * 4, SDL_PIXELFORMAT_ARGB8888))
            {
                SDL_SaveBMP(sf, testShot);
                SDL_FreeSurface(sf);
            }
            fprintf(stderr, "[launcher] test: the list in %s\n", testShot);
            result = -1;
            break;
        }
    }
    if(libraryDisplay)libraryDisplay->Stop();
    SettingsArt::ClearRowCache();
    lastTab = tab;
    SetConfigValues(fo.cfg, {{"launcher_tab2", std::to_string(tab)}});
    for (SDL_GameController* p : pads) SDL_GameControllerClose(p);
    if (texture) SDL_DestroyTexture(texture);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
#ifndef SSR_PHONE
    // (Not on a phone: SDL stays up for the game, which opens its own window in the same
    // activity (Android) or app (iOS).)
    SDL_Quit();
#endif
    return result;
}
}

namespace
{
// A saves folder the player chose (SAVES FOLDER), as against the one FullDex writes down itself when a
// phone's ROM folder is chosen (the folder beside the ROMs, or the tidy one): only the first is theirs.
bool OwnSavesFolder(const Folders& fo)
{
    namespace fs = std::filesystem;
    const std::string sf = Launcher::ConfigValue(fo.cfg, "saves_folder");
    if (sf.empty()) return false;
#ifdef __ANDROID__
    const std::string base = fo.roms.empty() ? fo.dir : fo.roms;
    const std::string classic = base + "/saves", tidy = (fo.roms.empty() ? fo.dir : fo.roms + "/FullDex") + "/saves";
#else
    const std::string classic = fo.dir + "/saves", tidy = classic;
#endif
    const fs::path p = fs::u8path(sf).lexically_normal();
    return p != fs::u8path(classic).lexically_normal() && p != fs::u8path(tidy).lexically_normal();
}

// FOLDERS (folders.h): the saves, save states, cheats and settings folders. At the start, an update's
// files are moved once into the tidy layout (unless the player chose a saves folder of their own: that
// setup is left as it is); a move cut short last time is finished or taken back first. atStart false
// (a phone's new ROM folder): the folders worked out again, nothing moved.
void ResolveFolders(Folders& fo, bool atStart)
{
    namespace fs = std::filesystem;
    const bool customSaves = OwnSavesFolder(fo);
#ifdef __ANDROID__
    const std::string root = fo.roms.empty() ? fo.dir : fo.roms + "/FullDex";
#else
    const std::string root = fo.dir;
#endif
    const std::string tidySaves = root + "/saves", journal = fo.dir + "/folders-move.txt";
    const bool sameSaves = fs::u8path(fo.saves).lexically_normal() == fs::u8path(tidySaves).lexically_normal();
    std::vector<std::string> keep = { fo.dir, root, tidySaves };
    if (!fo.roms.empty()) keep.push_back(fo.roms);
    if (sameSaves || customSaves) keep.push_back(fo.saves);
    std::string layout = Launcher::ConfigValue(fo.cfg, "folders_layout");
    if (atStart)
    {
        if (FolderSet::FinishCutShort(fo.dir + "/folders-move.txt", keep)) fprintf(stderr, "[folders] a move cut short was finished or taken back\n");
        if (layout.empty())
        {
            if (customSaves) layout = "classic";
            else
            {
                // (What there is in the folders as they were: the saves folder's files, by kind, and on a
                // phone the cheats folder beside it.)
                FolderSet::Pairs pairs;
                std::error_code e;
                bool collected = true;
                const bool sourceExists = fs::exists(fs::u8path(fo.saves), e);
                if (e) collected = false;
                else if (sourceExists)
                {
                    if (!fs::is_directory(fs::u8path(fo.saves), e) || e) collected = false;
                    else for (fs::directory_iterator it(fs::u8path(fo.saves), e), end; !e && collected && it != end; it.increment(e))
                    {
                        const std::string name = it->path().filename().u8string(), path = it->path().u8string();
                        const bool dir = it->is_directory(e);
                        if (e) { collected = false; break; }
                        if (FolderSet::IsSettingsName(name, dir)) collected = FolderSet::AddTree(path, root + "/settings/" + name, pairs);
                        else if (!dir && FolderSet::IsStateName(name)) collected = FolderSet::AddTree(path, root + "/states/" + name, pairs);
                        else if (!sameSaves) collected = FolderSet::AddTree(path, tidySaves + "/" + name, pairs);
                    }
                }
                if (e) collected = false;
                const fs::path sp = fs::u8path(fo.saves);
                if (sp.filename() == "saves")
                {
                    const std::string oldCheats = sp.parent_path().u8string() + "/cheats", newCheats = root + "/cheats";
                    if (collected && fs::u8path(oldCheats).lexically_normal() != fs::u8path(newCheats).lexically_normal())
                        collected = FolderSet::AddTree(oldCheats, newCheats, pairs);
                }
                if (!collected) fprintf(stderr, "[folders] not moved: cannot read all current files; keeping the classic folders\n");
                else if (pairs.empty()) layout = "tidy";
                else
                {
                    std::string why;
                    if (FolderSet::Move(pairs, journal, keep, why))
                    {
                        layout = "tidy";
                        SetConfigValues(fo.cfg, { { "folders_moved", "1" } });
                        if (!Launcher::ConfigValue(fo.cfg, "saves_folder").empty()) SetConfigValues(fo.cfg, { { "saves_folder", tidySaves } });
                        fprintf(stderr, "[folders] %d files moved into the tidy folders under %s\n", (int)pairs.size(), root.c_str());
                    }
                    else fprintf(stderr, "[folders] not moved (%s): as before for now, tried again next time\n", why.c_str());
                }
            }
            if (!layout.empty()) SetConfigValues(fo.cfg, { { "folders_layout", layout } });
        }
    }
    if (layout == "tidy")
    {
        if (!customSaves)
        {
            fo.saves = tidySaves;
            if (!Launcher::ConfigValue(fo.cfg, "saves_folder").empty() && Launcher::ConfigValue(fo.cfg, "saves_folder") != tidySaves) SetConfigValues(fo.cfg, { { "saves_folder", tidySaves } });
        }
        fo.states = root + "/states";
        fo.settings = root + "/settings";
        // (A saves folder left empty where the classic one was, beside the ROMs: taken away.)
        if (!fo.roms.empty())
        {
            std::error_code e;
            const fs::path old = fs::u8path(fo.roms + "/saves");
            if (old.lexically_normal() != fs::u8path(fo.saves).lexically_normal() && fs::is_directory(old, e) && fs::is_empty(old, e)) fs::remove(old, e);
        }
    }
    else { fo.states.clear(); fo.settings = fo.saves; }
    fo.cheats.clear();
    // (Folders of the player's own, when they are there.)
    if (const std::string v = Launcher::ConfigValue(fo.cfg, "states_folder"); FolderSet::IsDir(v)) fo.states = v;
    if (const std::string v = Launcher::ConfigValue(fo.cfg, "cheats_folder"); FolderSet::IsDir(v)) fo.cheats = v;
    if (const std::string v = Launcher::ConfigValue(fo.cfg, "settings_folder"); FolderSet::IsDir(v)) fo.settings = v;
    FolderSet::MakeDirs(fo.saves);
    FolderSet::MakeDirs(fo.settings);
    if (!fo.states.empty()) FolderSet::MakeDirs(fo.states);
    FolderSet::States() = fo.states;
    FolderSet::CheatsDir() = fo.cheats;
    // (Cloud saves: the Hub syncs the save the game reads, in the saves folder, not the one beside
    // the settings. Refreshed here so a change of saves folder is followed.)
    Launcher::PlatformSavePath() = [saves = fo.saves](const Launcher::Game& g) { return saves + "/" + g.saveName; };
    // (said when it changes: Android looks at the folders again every second while it waits for one to be chosen)
    static std::string said;
    const std::string line = (layout.empty() ? std::string("classic (for now)") : layout) + ": saves " + fo.saves + ", states " +
        (fo.states.empty() ? std::string("(beside the saves)") : fo.states) + ", cheats " +
        (fo.cheats.empty() ? std::string("(beside the saves folder)") : fo.cheats) + ", settings " + fo.settings;
    if (line != said) { said = line; fprintf(stderr, "[folders] %s\n", line.c_str()); }
}

// FOLDERS (the option): what it says, and a choice of it: TIDY to AS BEFORE (UNDO) or back, every file
// moved the careful way (folders.h Move). The list's tabs and names read again from where they now are.
std::string FoldersShown(const Folders& fo)
{
    if (OwnSavesFolder(fo)) return "YOUR OWN SAVES FOLDER";
    return Launcher::ConfigValue(fo.cfg, "folders_layout") == "tidy" ? "TIDY" : "AS BEFORE";
}
std::string SwitchFolders(Folders& fo, const std::vector<Launcher::Game>& games)
{
    namespace fs = std::filesystem;
    if (OwnSavesFolder(fo)) return "YOUR OWN SAVES FOLDER: LEFT AS IT IS";
    std::string result;
    if (Launcher::ConfigValue(fo.cfg, "folders_layout") == "tidy")
    {
#ifdef __ANDROID__
        const std::string root = fo.roms.empty() ? fo.dir : fo.roms + "/FullDex";
        const std::string classic = (fo.roms.empty() ? fo.dir : fo.roms) + "/saves";
#else
        const std::string root = fo.dir, classic = fo.dir + "/saves";
#endif
        FolderSet::Pairs pairs;
        if (!FolderSet::AddTree(root + "/states", classic, pairs) ||
            !FolderSet::AddTree(root + "/settings", classic, pairs)) return "NOT MOVED: CANNOT READ ALL CURRENT FILES";
        if (fs::u8path(root + "/saves").lexically_normal() != fs::u8path(classic).lexically_normal())
        {
            if (!FolderSet::AddTree(root + "/saves", classic, pairs) ||
                !FolderSet::AddTree(root + "/cheats", fs::u8path(classic).parent_path().u8string() + "/cheats", pairs)) return "NOT MOVED: CANNOT READ ALL CURRENT FILES";
        }
        std::vector<std::string> keep = { fo.dir, classic };
        if (!fo.roms.empty()) keep.push_back(fo.roms);
        std::string why;
        if (!pairs.empty() && !FolderSet::Move(pairs, fo.dir + "/folders-move.txt", keep, why)) return "NOT MOVED: " + why;
        SetConfigValues(fo.cfg, { { "folders_layout", "classic" } });
        if (!Launcher::ConfigValue(fo.cfg, "saves_folder").empty()) SetConfigValues(fo.cfg, { { "saves_folder", classic } });
        fo.saves = classic;
        ResolveFolders(fo, false);
        result = "AS BEFORE: " + std::to_string(pairs.size()) + " FILES MOVED BACK";
    }
    else
    {
        SetConfigValues(fo.cfg, { { "folders_layout", "" } });
        ResolveFolders(fo, true);
        if (Launcher::ConfigValue(fo.cfg, "folders_layout") != "tidy") return "NOT MOVED: SEE GAME.LOG";
        SetConfigValues(fo.cfg, { { "folders_moved", "shown" } });
        result = "TIDY: FILES MOVED";
    }
    Launcher::LoadTabs(fo.settings);
    Launcher::BuildRomList(games, fo.settings);
    fprintf(stderr, "[folders] %s\n", result.c_str());
    return result;
}

// FOLDERS of the player's own (SAVE STATES FOLDER, CHEATS FOLDER, SETTINGS FOLDER; SAVES FOLDER on a
// phone): the kind waiting for a phone's folder picker; what the option says.
std::string& PendingPick() { static std::string k; return k; }
std::string OwnFolderShown(const Folders& fo, const char* key)
{
    const std::string kind(key + 1, strlen(key) - 8), v = Launcher::ConfigValue(fo.cfg, (kind + "_folder").c_str());
    if (v.empty() || (kind == "saves" && !OwnSavesFolder(fo))) return "FULLDEX'S";
    const size_t s = v.find_last_of("/\\");
    return s == std::string::npos ? v : v.substr(s + 1);
}
// Copy a chosen kind before changing its setting. Missing optional folders are empty;
// unreadable folders and partial copies are errors, so the old setting stays active.
static int CopyOwnFolder(const std::string& from, const std::string& to, const std::string& kind,
                         bool amongSaves, std::string& why)
{
    namespace fs = std::filesystem;
    std::error_code e;
    const auto a = fs::weakly_canonical(fs::u8path(from), e);
    if (e) { why = "CANNOT READ THE CURRENT FOLDER"; return -1; }
    const bool exists = fs::exists(a, e);
    if (e) { why = "CANNOT READ THE CURRENT FOLDER"; return -1; }
    if (!exists) return 0;
    if (!fs::is_directory(a, e) || e) { why = "CANNOT READ THE CURRENT FOLDER"; return -1; }
    const auto b = fs::weakly_canonical(fs::u8path(to), e);
    if (e) { why = "CANNOT RESOLVE THAT FOLDER"; return -1; }
    for (auto parent = b; !parent.empty();)
    {
        const bool same = fs::equivalent(a, parent, e);
        e.clear();
        if (same)
        {
            if (parent == b) return 0;
            why = "CHOOSE A FOLDER OUTSIDE THE CURRENT FOLDER"; return -1;
        }
        const auto next = parent.parent_path();
        if (next == parent) break;
        parent = next;
    }
    int copied = 0;
    for (fs::recursive_directory_iterator it(a, e), end; !e && it != end; it.increment(e))
    {
        const auto rel = it->path().lexically_relative(a);
        const bool directory = it->is_directory(e);
        if (e) { why = "CANNOT READ " + rel.u8string(); return -1; }
        if (amongSaves && it.depth() == 0)
        {
            const auto name = it->path().filename().u8string();
            const bool selected = kind == "states" ? (!directory && FolderSet::IsStateName(name)) : FolderSet::IsSettingsName(name, directory);
            if (!selected) { it.disable_recursion_pending(); continue; }
        }
        const bool linked = it->is_symlink(e);
        if (e || linked) { why = "CANNOT COPY LINKED OR UNREADABLE PATH " + rel.u8string(); return -1; }
        const auto dst = b / rel;
        const auto status = fs::symlink_status(dst, e);
        if (e && e != std::errc::no_such_file_or_directory) { why = "CANNOT CHECK " + rel.u8string(); return -1; }
        e.clear();
        if (fs::is_symlink(status)) { why = "CANNOT COPY INTO LINKED PATH " + rel.u8string(); return -1; }
        if (directory)
        {
            fs::create_directories(dst, e);
            if (e) { why = "CANNOT MAKE " + rel.u8string(); return -1; }
            continue;
        }
        const bool regular = it->is_regular_file(e);
        if (e) { why = "CANNOT READ " + rel.u8string(); return -1; }
        if (!regular) continue;
        const bool present = fs::exists(dst, e);
        if (e) { why = "CANNOT CHECK " + rel.u8string(); return -1; }
        if (present)
        {
            if (!fs::is_regular_file(status)) { why = "A FILE IS BLOCKED BY " + rel.u8string(); return -1; }
            continue;
        }
        FolderSet::CopyPlain(it->path(), dst, e);
        if (e) { why = "COULD NOT COPY " + rel.u8string(); return -1; }
        ++copied;
    }
    if (e) { why = "CANNOT READ THE CURRENT FOLDER"; return -1; }
    return copied;
}
// A folder for one kind: the files of that kind copied there (none replaced; the old ones stay where
// they were), then used at once. dir: the folder ("" none chosen; "!" one that cannot be used).
std::string UseOwnFolder(Folders& fo, const std::string& kind, const std::string& dir, const std::vector<Launcher::Game>& games)
{
    namespace fs = std::filesystem;
    if (dir.empty() || dir == "-") return "NO FOLDER CHOSEN";
    if (dir == "!" || !FolderSet::IsDir(dir)) return "THAT FOLDER CANNOT BE USED: CHOOSE ONE ON THIS DEVICE'S STORAGE";
    int copied = 0;
    if (kind == "saves")
    {
        std::string said;
        copied = Launcher::CopySavesTo(fo.saves, dir, said);
        if (copied < 0) return said;
    }
    else
    {
        // (Where that kind is now: its own folder, or among the saves in the classic layout.)
        const fs::path sp = fs::u8path(fo.saves);
        const std::string cheatsNow = !fo.cheats.empty() ? fo.cheats : sp.filename() == "saves" ? sp.parent_path().u8string() + "/cheats" : fo.saves + "/cheats";
        const std::string from = kind == "states" ? (fo.states.empty() ? fo.saves : fo.states) : kind == "cheats" ? cheatsNow : fo.settings;
        const bool amongSaves = (kind == "states" && fo.states.empty()) || (kind == "settings" && fo.settings == fo.saves);
        std::string why;
        copied = CopyOwnFolder(from, dir, kind, amongSaves, why);
        if (copied < 0) return why;
    }
    SetConfigValues(fo.cfg, { { kind + "_folder", dir } });
#ifndef __ANDROID__
    if (kind == "saves") return std::to_string(copied) + " FILES COPIED: USED FROM THE NEXT START";
#endif
    ResolveFolders(fo, false);
    Launcher::LoadTabs(fo.settings);
    Launcher::BuildRomList(games, fo.settings);
    fprintf(stderr, "[folders] %s folder %s (%d files copied)\n", kind.c_str(), dir.c_str(), copied);
    return std::to_string(copied) + " FILES COPIED: IN USE NOW";
}
// A folder chosen in the system's own picker ("" none): Windows' own, zenity or kdialog on Linux,
// AppleScript on a Mac. Not on a phone (its picker answers later: PendingPick).
#if !defined(__ANDROID__) && !defined(SSR_IOS) && !defined(_WIN32)
static std::string RunPicker(const std::string& command)
{
    std::string out;
    if (FILE* p = popen(command.c_str(), "r"))
    {
        char buf[4096];
        while (fgets(buf, sizeof buf, p)) out += buf;
        pclose(p);
    }
    while (!out.empty() && (out.back() == '\n' || out.back() == '\r')) out.pop_back();
    while (out.size() > 1 && out.back() == '/') out.pop_back();
    return out;
}
#endif
std::string PickAnyFolder(SDL_Window* window, const std::string& kind)
{
    (void)window;
    const std::string what = kind == "states" ? "save states" : kind;
#if defined(_WIN32)
    std::wstring t = L"Choose the folder for your ";
    for (char ch : what) t += (wchar_t)ch;
    return PickFolder(window, t.c_str());
#elif defined(__APPLE__) && !defined(SSR_IOS)
    return RunPicker("osascript -e 'POSIX path of (choose folder with prompt \"Choose the folder for your " + what + "\")' 2>/dev/null");
#elif defined(__linux__) && !defined(__ANDROID__)
    return LinuxFolderPicker::Choose(".", "Choose the folder for your " + what).path;
#else
    return "";
#endif
}
}

bool Start(int& argc, char**& argv)
{
    // "--game IREO" (the desktop shortcuts, shortcuts.h): that game at once, without the list.
    // Other arguments (a ROM given by hand, the test harness): the program runs as it always has.
    std::string direct;
    // "--rom <file>": that ROM at once, without the list (a GBA one is imported into roms first).
    std::string directRom;
    if (argc == 3 && !strcmp(argv[1], "--rom")) directRom = argv[2];
    else if (argc == 3 && !strcmp(argv[1], "--game"))
    {
        direct = argv[2];
        for (char& c : direct) c = (char)toupper((unsigned char)c);
    }
    else if (argc == 2 && argv[1] && (N3ds::EndsWith(argv[1], ".3ds") || N3ds::EndsWith(argv[1], ".cci") || N3ds::EndsWith(argv[1], ".cia")))
        directRom = argv[1]; // (a 3DS dump opened with FullDex, "Open With" or a Steam shortcut: the 3DS game, never the DS one)
    else if (argc >= 2)
    {
#ifdef SSR_GBA
        // A .gba (or Ultra Violet's .ips) opened with the app is a GBA game. Anything else,
        // including a DS ROM or the test harness, is handled as it always has been.
        bool onlyGba = true;
        for (int i = 1; i < argc; i++)
            if (!argv[i] || !IsGbaRomName(argv[i])) onlyGba = false;
        if (!onlyGba) return true;
#else
        return true;
#endif
    }
#ifdef _WIN32
    Shortcuts::SetAppId(direct);
#endif
    Folders fo;
#ifdef __ANDROID__
    // The app's own folder on the shared storage (Android/data/io.github.mamesj.pokemonds/
    // files: settings, game.log, the function tables), which a PC over USB can open; the
    // ROMs and saves in the folder the player chooses (GameActivity).
    {
        const char* ext = SDL_AndroidGetExternalStoragePath();
        const char* own = SDL_AndroidGetInternalStoragePath();
        fo.dir = ext ? ext : own ? own : ".";
    }
    // (Test: <the app's folder>/test-env.txt, lines NAME=value, set as environment variables: the SSR_LIST_* test hooks, and
    // SSR_ANDROID_ROMS=<a folder> to use it as the ROMs folder without the picker.)
    if (FILE* tf = fopen((fo.dir + "/test-env.txt").c_str(), "r"))
    {
        char ln[512];
        while (fgets(ln, sizeof ln, tf))
        {
            std::string t = ln;
            while (!t.empty() && (t.back() == '\n' || t.back() == '\r')) t.pop_back();
            const size_t eq = t.find('=');
            if (eq != std::string::npos && eq > 0 && t[0] != '#') setenv(t.substr(0, eq).c_str(), t.substr(eq + 1).c_str(), 1);
        }
        fclose(tf);
    }
    fo.funcs = fo.dir + "/data/funcs";
    fo.cfg = fo.dir + "/settings.cfg";
    MakeDir(fo.dir);
    MakeDir(fo.dir + "/data");
    MakeDir(fo.funcs);
    ExtractFuncs(fo);
    SetRomFolder(fo);
    if (const char* ar = getenv("SSR_ANDROID_ROMS")) { fo.roms = ar; fo.saves = fo.roms + "/saves"; fo.art = fo.roms; MakeDir(fo.roms); }
    if (!fo.roms.empty() && Launcher::ConfigValue(fo.cfg, "folders_layout") != "tidy") MakeDir(fo.saves); // (FOLDERS: the tidy one made by ResolveFolders)
#else
    fo.dir = ProgramDir();
    fo.funcs = fo.dir + "/data/funcs";
#if defined(SSR_IOS)
    // iOS: the function tables in the app (read-only); the ROMs, saves, settings and game.log in
    // its Documents folder, which the Files app shows as On My iPhone > Pokémon Fulldex
    // (Info.plist: UIFileSharingEnabled), so ROMs can be put there and logs taken out.
    {
        const char* home = getenv("HOME");
        fo.dir = std::string(home ? home : ".") + "/Documents";
        MakeDir(fo.dir);
    }
#elif defined(__APPLE__)
    // The Mac app: the program's folder is inside the app (Contents/Resources, with the function
    // tables), which macOS may keep read-only, so the ROMs, saves and settings are in the user's
    // Application Support folder (O in the list opens its roms folder in the Finder).
    if (fo.dir.find(".app/Contents/") != std::string::npos)
    {
        const char* home = getenv("HOME");
        // (The program's name before it was Pokémon Fulldex: kept, so the ROMs, saves and
        // settings already there stay where they are.)
        fo.dir = std::string(home ? home : ".") + "/Library/Application Support/Pokemon DS Widescreen";
        for (size_t i = 1; i <= fo.dir.size(); i++) // (each folder on the way, as mkdir -p)
            if (i == fo.dir.size() || fo.dir[i] == '/') MakeDir(fo.dir.substr(0, i));
    }
#elif !defined(_WIN32)
    // From an AppImage (the Linux download for Gear Lever and the like): the program's folder is
    // the AppImage's own, read-only, so the ROMs, saves and settings are in the user's data
    // folder (~/.local/share/pokemon-ds-wide, O in the list opens its roms folder); the function
    // tables stay in the AppImage.
    if (const char* appImage = getenv("APPIMAGE"); appImage && *appImage)
    {
        const char* xdg = getenv("XDG_DATA_HOME");
        const char* home = getenv("HOME");
        const std::string base = xdg && *xdg ? xdg : std::string(home ? home : ".") + "/.local/share";
        fo.dir = base + "/pokemon-ds-wide";
        for (size_t i = 1; i <= fo.dir.size(); i++) // (each folder on the way, as mkdir -p)
            if (i == fo.dir.size() || fo.dir[i] == '/') MakeDir(fo.dir.substr(0, i));
        const std::string app = appImage;
        const size_t slash = app.rfind('/');
        if (slash != std::string::npos && slash > 0) fo.besideApp = app.substr(0, slash);
    }
#endif
    fo.roms = fo.dir + "/roms";
    fo.saves = fo.dir + "/saves";
    fo.cfg = fo.dir + "/settings.cfg";
    if (const std::string rf = Launcher::ConfigValue(fo.cfg, "roms_folder"); !rf.empty())
    {
        std::error_code ec;
        if (std::filesystem::is_directory(std::filesystem::u8path(rf), ec)) fo.roms = rf;
        else fprintf(stderr, "[launcher] ROM folder is unavailable: %s\n", rf.c_str());
    }
    {
        // (MORE ROM FOLDERS: the ones that are there now; one on a drive not plugged in is kept in the file.)
        const std::string more = Launcher::ConfigValue(fo.cfg, "more_roms");
        for (size_t a = 0; a < more.size();)
        {
            size_t b = more.find('|', a);
            if (b == std::string::npos) b = more.size();
            const std::string d = more.substr(a, b - a);
            std::error_code ec;
            if (!d.empty() && std::filesystem::is_directory(std::filesystem::u8path(d), ec)) fo.moreRoms.push_back(d);
            else if (!d.empty()) fprintf(stderr, "[launcher] another ROM folder is unavailable: %s\n", d.c_str());
            a = b + 1;
        }
    }
#ifdef SSR_IOS
    {
        // (folders of the player's own, chosen before in the Files picker: usable again, and where they are now)
        std::vector<std::pair<std::string, std::string>> own;
        IosRestoreFolders(own);
        for (const auto& k : own)
            if (Launcher::ConfigValue(fo.cfg, (k.first + "_folder").c_str()) != k.second) SetConfigValues(fo.cfg, { { k.first + "_folder", k.second } });
    }
#endif
    // SAVES FOLDER (the settings): a folder of the player's own, when it is there.
    if (const std::string sf = Launcher::ConfigValue(fo.cfg, "saves_folder"); !sf.empty())
    {
        std::error_code ec;
        if (std::filesystem::is_directory(std::filesystem::u8path(sf), ec)) { fo.saves = sf; fprintf(stderr, "[launcher] saves folder %s (the settings)\n", sf.c_str()); }
        else fprintf(stderr, "[launcher] saves folder %s is not there: the one beside the ROMs is used\n", sf.c_str());
    }
    fo.art = fo.dir;
    MakeDir(fo.roms);
    MakeDir(fo.saves);
#endif

    // The log goes to game.log beside the program (the last game's is kept as game-previous.log:
    // QUIT starts the program again for the list, whose few lines would otherwise replace it).
    const std::string logPath = fo.dir + "/game.log";
    struct stat ls;
    if (stat(logPath.c_str(), &ls) == 0 && ls.st_size > 1024)
    {
        const std::string prev = fo.dir + "/game-previous.log";
        remove(prev.c_str());
        rename(logPath.c_str(), prev.c_str());
    }
    // (Each line straight to the file. Windows has no line buffering (_IOLBF is full buffering
    // there), so a crash or a killed program lost the end of game.log: the lines a report needs.)
#ifdef _WIN32
    if (freopen(logPath.c_str(), "w", stderr)) setvbuf(stderr, nullptr, _IONBF, 0);
#else
    if (freopen(logPath.c_str(), "w", stderr)) setvbuf(stderr, nullptr, _IOLBF, 0);
#endif
    Diagnostics::SetLogPath(logPath);
    CrashNote::Install(fo.dir + "/crash.txt", FULLDEX_VERSION);
    fprintf(stderr, "[launcher] FullDex %s\n", FULLDEX_VERSION);
    if (getenv("SSR_TEST_CRASH")) { fflush(stderr); *(volatile int*)nullptr = 1; } // (tests: crash.txt written)
    fprintf(stderr, "[launcher] folder %s\n", fo.dir.c_str());
    if (fo.saves != fo.dir + "/saves") fprintf(stderr, "[launcher] saves folder %s\n", fo.saves.c_str()); // (SAVES FOLDER, or the phone's ROM folder)
    ResolveFolders(fo, true);

#ifdef SSR_GBA
    for (int i = 1; i < argc; i++)
        if (argv[i] && IsGbaRomName(argv[i]) && directRom != argv[i]) ImportFile(fo, argv[i]);
#endif

    std::map<std::string, std::vector<uint32_t>> artCache;
    std::vector<Launcher::Game> games = FindGames(fo, artCache);
    bool copiedDirectGba = false;
    auto sameRom = [](const std::string& x, const std::string& y) {
        std::error_code e1, e2;
        const auto cx = std::filesystem::weakly_canonical(x, e1), cy = std::filesystem::weakly_canonical(y, e2);
        return !e1 && !e2 && cx == cy;
    };
#ifdef SSR_GBA
    // A shortcut into an existing library must not copy over another ROM with the same basename.
    if (!directRom.empty() && IsGbaRomName(directRom) &&
        std::none_of(games.begin(), games.end(), [&](const Launcher::Game& g) { return sameRom(g.rom, directRom); }))
    {
        copiedDirectGba = ImportFile(fo, directRom);
        if (copiedDirectGba) games = FindGames(fo, artCache);
    }
#endif

    // The list starts on the game played last.
    const std::string lastPath = fo.dir + "/last-game.txt";
    int chosen = 0;
    if (FILE* f = fopen(lastPath.c_str(), "r"))
    {
        char line[2048] = {};
        if (fgets(line, sizeof line, f))
        {
            std::string last = line;
            while (!last.empty() && (last.back() == '\n' || last.back() == '\r')) last.pop_back();
            for (size_t i = 0; i < games.size(); i++)
                if (games[i].rom == last) chosen = (int)i;
            Launcher::ContinueRom() = last;
        }
        fclose(f);
    }
    int winW = 1280, winH = 720;
    bool fullscreen = ConfigFullscreen(fo.cfg, winW, winH);
    int directGame = -1;
    // (The game itself, not a hack of it: a shortcut is for the game.)
    for (size_t i = 0; i < games.size() && !direct.empty(); i++)
        if (games[i].code == direct && Playable(fo, games[i]) && (directGame < 0 || (games[directGame].hack && !games[i].hack)))
            directGame = (int)i;
    if (!direct.empty() && directGame < 0) fprintf(stderr, "[launcher] --game %s: not in the list\n", direct.c_str());
    if (!directRom.empty())
    {
        const std::string copy = fo.roms + "/" + directRom.substr(directRom.find_last_of("/\\") + 1);
        for (size_t i = 0; i < games.size() && directGame < 0; i++)
            if (sameRom(games[i].rom, directRom) && Playable(fo, games[i])) directGame = (int)i;
        // Prefer an exact library path over an imported GBA copy with the same filename.
        if (directGame < 0 && copiedDirectGba && IsGbaRomName(directRom))
            for (size_t i = 0; i < games.size() && directGame < 0; i++)
                if (sameRom(games[i].rom, copy) && Playable(fo, games[i])) directGame = (int)i;
#if defined(SSR_N3DS_PC) || defined(SSR_N3DS_IOS)
        // (A 3DS dump from anywhere: the 3DS game, as if it were with the ROMs; one that cannot be played says why.)
        if (directGame < 0 && (N3ds::EndsWith(directRom, ".3ds") || N3ds::EndsWith(directRom, ".cci") || N3ds::EndsWith(directRom, ".cia")))
        {
            N3ds::Hack hack;
            if (const N3ds::Title* t = N3ds::Check(directRom, false, &hack))
            {
                // (Its game's tile, or a ROM hack's own: by the folder each plays in.)
                const std::string folder = fo.dir + "/3ds/" + N3ds::FolderId(*t, &hack);
                for (size_t i = 0; i < games.size() && directGame < 0; i++)
                    if (games[i].platform == Launcher::N3DS && !games[i].comingSoon && games[i].folder == folder) directGame = (int)i;
                if (directGame < 0 && N3ds::ProgramHere())
                {
                    games.push_back(N3ds::Make(*t, directRom, folder, &hack));
                    games.back().saveName = N3ds::SaveName(games.back());
                    games.back().built = N3ds::Prepared(games.back());
                    directGame = (int)games.size() - 1;
                }
                else if (directGame < 0)
                    N3ds::Skip(directRom, "THE 3DS FOLDER FROM THE FULLDEX DOWNLOAD IS MISSING BESIDE THE PROGRAM", 3);
            }
        }
        else
#endif
        if (directGame < 0) directGame = DirectRom::Ds(directRom, fo.saves, fo.art, games);
        if (directGame >= 0 && !Playable(fo, games[directGame])) directGame = -1;
        if (directGame < 0) fprintf(stderr, "[launcher] --rom %s: not in the list\n", directRom.c_str());
#if defined(SSR_N3DS_PC) || defined(SSR_N3DS_IOS)
        // (A 3DS game whose code is not made yet: the list, with it being made, rather than a game that cannot start.)
        if (directGame >= 0 && games[directGame].platform == Launcher::N3DS && !N3ds::Prepared(games[directGame]))
        {
            chosen = directGame;
            directGame = -1;
            if (!N3ds::Busy()) { N3dsPrepRom() = games[chosen].rom; N3ds::StartPrepare(fo.dir, games[chosen]); }
        }
#endif
    }
#ifdef __ANDROID__
    // (A home screen shortcut to a 3DS game: the phone plays those from the list, by the 3DS kit's own activity.
    // Taken as a DS game, the shortcut crashed as it opened (Discord: Neko, Omega Ruby and Y). The list opens on
    // it and starts it, as after adding a dump.)
    if (directGame >= 0 && games[directGame].platform == Launcher::N3DS)
    {
        chosen = directGame;
        if (N3ds::Added(games[directGame])) N3dsAutoPlay() = games[directGame].folder;
        directGame = -1;
    }
#endif
#ifdef SSR_UPDATER
    // (At launch, as the list opens: a popup if a new version is out, never installed unasked.)
    Updater::Init(ProgramDir(), fo.dir);
#ifndef __ANDROID__
    if (directGame < 0) Updater::Check(true);
#endif
#endif
#ifdef __ANDROID__
    if (directGame < 0) JavaVoid("checkUpdatesQuiet");
    // (A shortcut to English Emerald with Put On My Phone's code: the native game, the list behind it.)
    if (directGame >= 0 && Launcher::NativeGbaBuildable(games[directGame]) && !N3ds::EmeraldPhoneCode().empty())
    {
        const Launcher::Game& g = games[directGame];
        EmeraldPhonePlay(g, !g.folder.empty() ? g.folder + "/" + g.saveName : fo.saves + "/" + g.saveName);
        chosen = directGame;
        directGame = -1;
    }
#endif
    DiscordPresence::InLauncher();
    // FIRST START: the setup questions, once (settings.cfg's setup_done), only for a library with no games yet; a
    // test opens them with SSR_LIST_SETUP=<step>.
    Launcher::Setup().cfg = fo.cfg; Launcher::Setup().roms = fo.roms;
    {
        int ww = 0, wh = 0;
        if (SDL_DisplayMode dm; SDL_GetDesktopDisplayMode(0, &dm) == 0) { ww = dm.w; wh = dm.h; }
        Launcher::Setup().w = std::max(ww, wh); Launcher::Setup().h = std::min(ww, wh);
    }
    if (const char* st = getenv("SSR_LIST_SETUP")) Launcher::OpenSetup(atoi(st));
    else if (Launcher::ConfigValue(fo.cfg, "setup_done").empty() && std::none_of(games.begin(), games.end(), [](const Launcher::Game& g) { return !g.comingSoon; })) Launcher::OpenSetup(0);
    for (;;)
    {
        chosen = directGame >= 0 ? directGame : PickGame(fo, games, chosen, fullscreen, winW, winH);
#ifdef SSR_UPDATER
        if (chosen < 0 && Updater::RestartPending())
        {
            Updater::Restart();
            return false;
        }
#endif
        if (chosen < 0) return false;
#ifdef __ANDROID__
        // (#326: a pinned home screen shortcut uses --game. Quit closes its Activity
        // after the game saves. Opening a ROM file still returns to the library.)
        g_direct = directGame >= 0 && !direct.empty();
#else
        // (#196: a game started directly (a Steam or desktop shortcut, --rom, --game) ends the program when it is
        // quit, back to Steam or the desktop, rather than opening the list.)
        g_direct = directGame >= 0;
#endif
        if (directGame >= 0 && games[chosen].platform != Launcher::N3DS)
        {
            Launcher::ConfirmHack(games, (size_t)chosen, fo.settings,
                                  [&fo](const Launcher::Game&, const std::string& name) { return fo.saves + "/" + name; });
            if (Launcher::SavesPlayCheck(games[chosen], fo.saves + "/" + games[chosen].saveName)) { directGame = -1; continue; }
            const std::string error = PrepareLaunch(games[chosen]);
            if (!error.empty()) { fprintf(stderr, "[launcher] %s\n", error.c_str()); directGame = -1; continue; }
        }
#if defined(SSR_N3DS_PC) || defined(SSR_N3DS_IOS)
        // Omega Ruby or Alpha Sapphire: its own program plays it (n3ds.h), then the list again.
        if (games[chosen].platform == Launcher::N3DS)
        {
#ifdef SSR_N3DS_PC
            const bool inEmulator = std::exchange(Launcher::PlayWithEmulatorOnce(), false) && N3ds::EmuHere() && !games[chosen].hack;
#endif
            const std::string rom = games[chosen].rom;
            if (FILE* f = fopen(lastPath.c_str(), "w"))
            {
                fprintf(f, "%s\n", rom.c_str());
                fclose(f);
            }
            DiscordPresence::Playing(Launcher::TitleCase(games[chosen].name));
            const auto start = std::chrono::steady_clock::now();
            N3ds::SyncSave(games[chosen], fo.saves + "/" + games[chosen].saveName, true); // (a save brought in since the list was made)
#ifdef SSR_N3DS_IOS
            MobileOrientation::Game(false); // (the 3DS games sideways, as the DS games' wide view)
#endif
            // (FPS COUNTER and SMOOTH SCALING as the DS and GBA games have them, and back if changed there.)
#ifdef SSR_N3DS_PC
            if (inEmulator) N3ds::PlayEmulator(fo.dir, games[chosen], fo.saves + "/" + games[chosen].saveName, fo.states, fullscreen, fo.cfg);
            else
            {
                const std::string n3dsToml = N3ds::ProgramDir(fo.dir) + "/config/settings.toml";
                const auto n3dsWritten = Launcher::Sync3dsSettings(fo.cfg, n3dsToml);
                N3ds::Play(fo.dir, games[chosen]);
                Launcher::Sync3dsSettingsBack(fo.cfg, n3dsToml, n3dsWritten);
            }
#else // (iOS: the engine linked in keeps its settings itself, no 3DS program folder)
            N3ds::Play(fo.dir, games[chosen]);
#endif
            PlayTime::Add(fo.settings, (long long)std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - start).count(), games[chosen].rom);
            DiscordPresence::InLauncher();
            if (g_direct) return false;
            directGame = -1;
            games = FindGames(fo, artCache);
            chosen = 0;
            for (size_t i = 0; i < games.size(); i++)
                if (games[i].rom == rom) chosen = (int)i;
            continue;
        }
#endif
        const bool emulatorOnce = std::exchange(Launcher::PlayWithEmulatorOnce(), false); // (Play (Emulator))
#if defined(SSR_N3DS_PC) && (defined(_WIN32) || defined(FULLDEX_NATIVE_PC_LINUX) || defined(FULLDEX_NATIVE_PC_MAC))
        // A DS game with its native program on this PC (Put On This PC): that program plays it, then the list again.
        // (A ROM it was not made from, or one it can't start, plays here as before.)
        // (English Emerald the same way, on its GBA save.)
        if ((games[chosen].platform == Launcher::DS || Launcher::NativeGbaBuildable(games[chosen])) && !emulatorOnce)
        {
            const std::string exe = N3ds::NativePcProgram(fo.dir, games[chosen]);
            if (!exe.empty())
            {
                const std::string rom = games[chosen].rom;
                if (FILE* f = fopen(lastPath.c_str(), "w"))
                {
                    fprintf(f, "%s\n", rom.c_str());
                    fclose(f);
                }
                DiscordPresence::Playing(Launcher::TitleCase(games[chosen].name));
                const auto start = std::chrono::steady_clock::now();
                const std::string save = games[chosen].platform == Launcher::GBA && !games[chosen].folder.empty()
                                       ? games[chosen].folder + "/" + games[chosen].saveName : fo.saves + "/" + games[chosen].saveName;
                if (N3ds::NativePcPlay(exe, games[chosen], save, N3ds::MenuLanguage(), Launcher::TitleCase(games[chosen].name)))
                {
                    PlayTime::Add(fo.settings, (long long)std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - start).count(), rom);
                    DiscordPresence::InLauncher();
                    if (g_direct) return false;
                    directGame = -1;
                    games = FindGames(fo, artCache);
                    chosen = 0;
                    for (size_t i = 0; i < games.size(); i++)
                        if (games[i].rom == rom) chosen = (int)i;
                    continue;
                }
                DiscordPresence::InLauncher();
            }
        }
#endif
#if defined(SSR_IOS_NATIVE_DS) || defined(SSR_MAC_NATIVE_DS) || defined(SSR_ANDROID_NATIVE_DS)
        // A DS game whose native code the player's PC made (Put On My iPhone): it plays in FullDex's own process
        // (native_ios.h), then the list again. (A ROM it was not made from plays in the emulator, as before.)
        if (games[chosen].platform == Launcher::DS && !emulatorOnce)
        {
            const std::string lib = NativeIos::Lib(fo.dir, games[chosen]);
            if (!lib.empty())
            {
                const std::string rom = games[chosen].rom;
                if (FILE* f = fopen(lastPath.c_str(), "w"))
                {
                    fprintf(f, "%s\n", rom.c_str());
                    fclose(f);
                }
                const auto start = std::chrono::steady_clock::now();
#if defined(SSR_IOS_NATIVE_DS) || defined(SSR_ANDROID_NATIVE_DS)
                MobileOrientation::Game(false); // (sideways, as the 3DS games and the DS games' wide view)
#endif
                const char* lang = UiLang::lang >= 0 && UiLang::lang < UiLang::CodeCount ? UiLang::Codes[UiLang::lang] : "en";
                if (NativeIos::Play(fo.dir, lib, games[chosen], fo.saves + "/" + games[chosen].saveName, lang))
                {
                    PlayTime::Add(fo.settings, (long long)std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - start).count(), rom);
                    if (g_direct) return false;
                    directGame = -1;
                    games = FindGames(fo, artCache);
                    chosen = 0;
                    for (size_t i = 0; i < games.size(); i++)
                        if (games[i].rom == rom) chosen = (int)i;
                    continue;
                }
            }
        }
#endif
#if defined(__ANDROID__) || defined(SSR_IOS)
        // Orient before either engine opens its window. On Android the hint alone can
        // leave the shared activity upright; on iOS the same, until the window asks.
        MobileOrientation::Game(games[chosen].platform == Launcher::DS && Launcher::ConfigValue(fo.cfg, "view") == "vertical");
#endif
#ifdef SSR_GBA
        // A GBA game: played here (Pokemon GBA Widescreen, built in), then the list again.
        if (games[chosen].platform == Launcher::GBA)
        {
            const std::string rom = games[chosen].rom;
            LibraryHistory recent;recent.Load(fo.settings+"/fulldex-library.txt");if(Launcher::ConfigValue(fo.cfg,"extra_library_history")=="1")recent.Played(rom);
            if (FILE* f = fopen(lastPath.c_str(), "w"))
            {
                fprintf(f, "%s\n", rom.c_str());
                fclose(f);
            }
            GbaWide::Options o;
            o.roms = rom.substr(0, rom.find_last_of("/\\"));
            o.saves = games[chosen].folder;
            o.data = fo.dir;
            // GBA SECOND SCREEN (extra_gba_mirror) needs the PokeDaisy GBA-tree change (GbaWide::Options::secondDisplay),
            // not in the release GBA inputs yet: deferred to the GBA companion work.
            o.fullscreen = ConfigFullscreen(fo.cfg, o.w, o.h);
            Launcher::SyncGbaSettings(fo.cfg, o.data);
            fprintf(stderr, "[launcher] GBA: %s\n", rom.c_str());
            // (Cloud saves: a newer save comes down first; the save goes up when the game closes.)
            CloudAuto::Start(fo.settings, games[chosen].folder + "/" + games[chosen].saveName);
            const auto gbaStart = std::chrono::steady_clock::now();
            GbaRa::Play(rom, o, fo.cfg);
            PlayTime::Add(fo.settings, (long long)std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - gbaStart).count(), rom);
            CloudAuto::Saved();
            CloudAuto::Finish();
            if (g_direct) return false;
            directGame = -1;
            games = FindGames(fo, artCache);
            chosen = 0;
            for (size_t i = 0; i < games.size(); i++)
                if (games[i].rom == rom) chosen = (int)i;
            continue;
        }
#endif
        break;
    }
    g_canChange = true;
    Launcher::ConfirmHack(games, (size_t)chosen, fo.settings,
                          [&fo](const Launcher::Game&, const std::string& name) { return fo.saves + "/" + name; });
    const Launcher::Game& game = games[chosen];
    LibraryHistory recent;recent.Load(fo.settings+"/fulldex-library.txt");if(Launcher::ConfigValue(fo.cfg,"extra_library_history")=="1")recent.Played(game.rom);
    if (const Launcher::KnownGame* k = Launcher::Known(game.code)) g_name = game.hack ? Launcher::TitleCase(game.name) : k->name;
    DiscordPresence::Playing(g_name.empty() ? std::string("a game") : g_name);
    if (FILE* f = fopen(lastPath.c_str(), "w"))
    {
        fprintf(f, "%s\n", game.rom.c_str());
        fclose(f);
    }
    fprintf(stderr, "[launcher] %s (game code %s), save %s/%s\n", game.rom.c_str(), game.code.c_str(), fo.saves.c_str(),
        game.saveName.c_str());
    g_args = { argc > 0 && argv[0] ? argv[0] : "pokemon-ds-wide", game.rom, "--save", fo.saves + "/" + game.saveName,
               "--config", fo.cfg, "--cloud-dir", fo.settings };
    if (!fo.states.empty()) { g_args.push_back("--states"); g_args.push_back(fo.states); } // (FOLDERS)
    if (!fo.cheats.empty()) { g_args.push_back("--cheats"); g_args.push_back(fo.cheats); }
    if (game.hack) g_args.push_back("--rom-hack"); // (says once that widescreen is tried on it)
    // (Play From Slot, Manage Saves: the game starts from that state.)
    if (!Launcher::PlayState().empty() && game.platform == Launcher::DS && StateSlots::Exists(Launcher::PlayState())) { g_args.push_back("--state-load"); g_args.push_back(Launcher::PlayState()); }
    Launcher::PlayState().clear();
    // (Tests: SSR_TEST_ARGS, more arguments for the game chosen, e.g. "--frames 600".)
    // (On a phone, which cannot set the environment: the first line of test-args.txt in the
    // app's own folder, e.g. "--env SSR_WIDE_THREADS=3". For measuring, never shipped in it.)
    std::string testArgs = getenv("SSR_TEST_ARGS") ? getenv("SSR_TEST_ARGS") : "";
#ifdef __ANDROID__
    if (FILE* tf = fopen((fo.dir + "/test-args.txt").c_str(), "r"))
    {
        char line[512];
        if (fgets(line, sizeof(line), tf))
        {
            testArgs = line;
            while (!testArgs.empty() && (testArgs.back() == '\n' || testArgs.back() == '\r')) testArgs.pop_back();
            fprintf(stderr, "[launcher] test-args.txt: %s\n", testArgs.c_str());
        }
        fclose(tf);
    }
#endif
    if (const char* extra = testArgs.empty() ? nullptr : testArgs.c_str())
    {
        std::string a;
        for (const char* c = extra;; c++)
        {
            if (*c && *c != ' ') a += *c;
            else if (!a.empty()) { g_args.push_back(a); a.clear(); }
            if (!*c) break;
        }
    }
#ifndef SSR_IOS
    // (melonDS's JIT; iOS lets no app make code as it runs, so there the interpreter plays.)
    g_args.push_back("--jit");
#endif
    // SoulSilver and HeartGold take their layouts from the program's own tables and must not be
    // given a function table (one switches to the Black games' layouts); the others take theirs.
    if (!IsGame(game.code, "IPGE") && !IsGame(game.code, "IPKE"))
    {
        g_args.push_back("--funcs");
        g_args.push_back(fo.funcs + "/" + FuncsCode(game.code) + ".txt");
    }
    for (auto& a : g_args) g_argv.push_back(a.data());
    g_argv.push_back(nullptr);
    argc = (int)g_args.size();
    argv = g_argv.data();
    return true;
}

bool CanChangeGame() { return g_canChange; }
const char* GameName() { return g_name.c_str(); }
void ChangeGame() { g_change = true; }
bool BackToList() { const bool b = g_back; g_back = false; return b; }

void Finish()
{
    DiscordPresence::Stop();
#ifdef SSR_IOS
    // iOS lets no app start a program (execl fails), and SDL keeps the app open with nothing on
    // the screen when main ends: that was the black screen after QUIT. QUIT GAME now goes back to
    // the list in this same app: main runs again (BackToList, main.cpp), as Android's activity
    // starts again. A game started directly (a shortcut, #196) still closes the app with it.
    fflush(stderr);
    if (g_change && !g_direct)
    {
        g_back = true;
        g_args.clear(); g_argv.clear(); g_name.clear();
        g_change = g_canChange = false;
        return;
    }
    exit(0);
#endif
    if (!g_change || g_direct) return; // (#196: a game started directly: the program ends with it)
    fflush(stderr);
    // The program again, without arguments: the list.
#if defined(__ANDROID__)
    JavaVoid("restart"); // (GameActivity: a new process, which opens on the list)
#elif defined(_WIN32)
    wchar_t self[32768];
    const DWORD n = GetModuleFileNameW(nullptr, self, 32768);
    if (n == 0 || n >= 32768) return;
    // (game.log let go first: the new program keeps it as game-previous.log, which Windows does
    // not allow while this one still has it open, and the game's log was lost.)
    fflush(stderr);
    freopen("NUL", "w", stderr);
    std::wstring cmd = L"\"" + std::wstring(self) + L"\"";
    STARTUPINFOW si = {};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi = {};
    // The game list comes back as a new process, and Windows gives a new process's window
    // the focus only if the one that had it allows it: without this the list opened behind
    // or without the focus, and a controller did nothing until it was clicked. (This process
    // had the last input, the menu's QUIT, so it may allow it.)
    AllowSetForegroundWindow(ASFW_ANY);
    if (CreateProcessW(self, &cmd[0], nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi))
    {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
#elif defined(__APPLE__)
    char self[4096];
    uint32_t size = sizeof self;
    if (_NSGetExecutablePath(self, &size) != 0) return;
    execl(self, self, (char*)nullptr);
#else
    char self[4096];
    const ssize_t n = readlink("/proc/self/exe", self, sizeof self - 1);
    if (n <= 0) return;
    self[n] = 0;
    execl(self, self, (char*)nullptr);
#endif
}
}
#endif
