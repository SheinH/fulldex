// Pokemon X, Y, Omega Ruby, Alpha Sapphire, Sun, Moon, Ultra Sun and Ultra Moon (3DS) in FullDex's game list.
//
// The games are the omega-nx programs, each in a folder of its own with its saves and settings:
// FullDex lists them and starts them, and they come back to the list when the player quits.
//   Switch: the folders the FullDex Builder makes (omega-nx, pokemon-alpha-sapphire) in /switch, each
//     with a .nro, the player's game.3ds and titles/<title id>. The game is started as FullDex ends,
//     told where FullDex is (FULLDEX_RETURN), and starts FullDex again when it quits from its menu.
//   Windows: the program is in the download's 3ds\program folder. A dump (.3ds) found with the ROMs
//     gets a folder of its own, 3ds\<title id>, a copy of the program, where the game's code is built
//     once from the dump ("Pokemon ORAS.exe" --prepare, 5 to 15 minutes) and the game then plays.
//   Linux (x86_64): the same, with the Linux program (pokemon-oras, title.so) in 3ds/program beside
//     FullDex's own program (inside the AppImage too); each game's folder in FullDex's data folder.
//   macOS (Apple silicon): as Linux, the Mac program (pokemon-oras, title.dylib, Vulkan on MoltenVK)
//     in 3ds/program beside FullDex's own (in the .app).
//   iPhone and iPad: the engine is linked into FullDex (SSR_IOS_3DS, libomega_ios.a) and plays in its process,
//     the game's code interpreted (iOS lets no app build or load code); without the engine, Coming Soon.
// ROM hacks with a title id of their own (Pokemon X Legacy and Y Legacy) play on Windows and Linux in a
// folder of their own, from a copy of the dump that carries their game's title id (see Hack, below).
// Older ROM hacks, which keep their game's title id, play there too: one made of mods (Rising Ruby, Sinking
// Sapphire: a folder with Luma3DS's luma/titles/<title id> or Azahar's mods/<title id>) over the player's own
// dump of its game (ModsHackOf), and one made into a .3ds told from its game by the title in its icon
// (SameIdHack); each in a folder of its own, with a save of its own.
#pragma once
#include "native_firmware.h" // (native programs: the DS settings file they need, n3ds_setup.h, native_pc_linux.h, native_pc_mac.h)
#include "thread_release.h" // (n3ds_setup.h's background tasks; included out here, as n3ds_setup.h is read inside namespace N3ds)
#include <algorithm>
#include <chrono>
#include <atomic>
#include <cctype>
#include <ctime>
#include <cstdint>
#include <set>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>
#include <sys/stat.h>
#ifdef __ANDROID__
#include <sys/statvfs.h>
#endif
#include <dirent.h>
#ifdef _WIN32
#include <windows.h>
#include "windows_runtime_log.h"
#endif
#ifdef __APPLE__
#include <TargetConditionals.h>
#endif
#if defined(__APPLE__) && TARGET_OS_OSX
#include <mach-o/dyld.h>
#include <sys/xattr.h>
#endif
#if (defined(__linux__) && !defined(__ANDROID__) && !defined(__SWITCH__)) || (defined(__APPLE__) && TARGET_OS_OSX)
#include <sys/wait.h>
#include <cerrno>
#include <unistd.h>
#if (defined(__linux__) && defined(__x86_64__)) || (defined(__APPLE__) && defined(SSR_MAC_NATIVE_DS))
#include <atomic>
#include <cmath>
#include <csignal>
#include <fcntl.h>
#include <sys/statvfs.h> // (native_pc_linux.h, native_pc_mac.h)
#endif
#if defined(__APPLE__)
extern char** environ; // (macOS: unistd.h does not declare it; EnvWith reads it)
#endif
#include <climits>
#endif
#include "launcher.h"
#include "runtime_kit.h"
#include "runtime_diagnostics.h"
#if defined(_WIN32) || (defined(__linux__) && !defined(__ANDROID__) && !defined(__SWITCH__)) || (defined(__APPLE__) && TARGET_OS_OSX)
#define SSR_N3DS_PC 1 // (the 3DS games' own program beside FullDex: Windows, Linux and macOS)
#endif
#if defined(__APPLE__) && !TARGET_OS_OSX && defined(SSR_IOS_3DS)
#define SSR_N3DS_IOS 1 // (iPhone and iPad: the engine linked in, tools/ios/build_all.sh with SSR_IOS_3DS_KIT)
#include <SDL2/SDL.h>
#include "omega_ios.h"
#endif
#include "sha256.h" // (a ROM hack's copy: its extended header's hash made again)

namespace N3ds
{
// (since20: a game the 3DS program of 1.9.3 and before does not have: listed only where the program here has it.)
struct Title { const char* code; const char* id; const char* name; bool since20 = false; };
inline const Title kTitles[] = {
    { "EKJA", "0004000000055D00", "POKEMON X" },
    { "EK2A", "0004000000055E00", "POKEMON Y" },
    { "ECRA", "000400000011C400", "POKEMON OMEGA RUBY" },
    { "ECLA", "000400000011C500", "POKEMON ALPHA SAPPHIRE" },
    { "BNDA", "0004000000164800", "POKEMON SUN", true },
    { "BNEA", "0004000000175E00", "POKEMON MOON", true },
    { "A2AA", "00040000001B5000", "POKEMON ULTRA SUN" },
    { "A2BA", "00040000001B5100", "POKEMON ULTRA MOON" },
};
inline const Title* ById(const std::string& id)
{
    for (const Title& t : kTitles)
        if (id == t.id) return &t;
    return nullptr;
}
// (The title id the games' program plays it as: its game's, for a ROM hack too, whose copy carries it.)
inline std::string IdOf(const Launcher::Game& g)
{
    for (const Title& t : kTitles)
        if (g.code == t.code) return t.id;
    return "";
}

inline bool IsDir(const std::string& p) { struct stat st; return stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode); }
inline bool IsFile(const std::string& p) { struct stat st; return stat(p.c_str(), &st) == 0 && S_ISREG(st.st_mode); }
// A 3DS dump found: said in the log the first time only (the list looks at its folders again every few seconds,
// and each look wrote the line again).
inline bool SaidOnce(const std::string& path)
{
    static std::mutex m;
    static std::set<std::string> said;
    std::lock_guard<std::mutex> l(m);
    return said.insert(path).second;
}
inline bool EndsWith(const std::string& s, const char* e)
{
    const size_t n = strlen(e);
    if (s.size() < n) return false;
    for (size_t i = 0; i < n; i++)
        if (tolower((unsigned char)s[s.size() - n + i]) != e[i]) return false;
    return true;
}

// The title id of a .3ds dump (8 bytes at 0x108, little-endian), as 16 capital hex digits; "" if unreadable.
inline std::string DumpTitle(const std::string& path)
{
#ifdef _WIN32
    FILE* f = _wfopen(std::filesystem::u8path(path).wstring().c_str(), L"rb");
#else
    FILE* f = fopen(path.c_str(), "rb");
#endif
    if (!f) return "";
    unsigned char b[8] = {};
    const bool ok = fseek(f, 0x108, SEEK_SET) == 0 && fread(b, 1, 8, f) == 8;
    fclose(f);
    if (!ok) return "";
    uint64_t v = 0;
    for (int i = 7; i >= 0; i--) v = v << 8 | b[i];
    char hex[17];
    snprintf(hex, sizeof hex, "%016llX", (unsigned long long)v);
    return hex;
}

// Whether a dump is encrypted, as a console's cartridge is (#155): 1 encrypted, 0 not, -1 not a .3ds dump at
// all. The first partition's NCCH header has a flag for "no encryption" (byte 0x18F, bit 2), which tools
// that decrypt a dump (GodMode9) usually set. Some decrypted dumps leave it clear: their exheader (the bytes
// after the NCCH header) is plaintext, so the program ID in it is the one in the NCCH header. An encrypted
// one's exheader is ciphertext, and the two do not match.
inline int DumpCrypt(const std::string& path, bool* truncated = nullptr)
{
#ifdef _WIN32
    FILE* f = _wfopen(std::filesystem::u8path(path).wstring().c_str(), L"rb");
#else
    FILE* f = fopen(path.c_str(), "rb");
#endif
    if (!f) return -1;
    unsigned char h[0x200] = {}, n[0x200] = {}, ex[0x208] = {};
    bool ok = fread(h, 1, sizeof h, f) == sizeof h && memcmp(h + 0x100, "NCSD", 4) == 0;
    const long at = ok ? (long)((uint32_t)h[0x120] | (uint32_t)h[0x121] << 8 | (uint32_t)h[0x122] << 16 | (uint32_t)h[0x123] << 24) * 0x200 : 0;
    ok = ok && at > 0 && fseek(f, at, SEEK_SET) == 0 && fread(n, 1, sizeof n, f) == sizeof n && memcmp(n + 0x100, "NCCH", 4) == 0;
    // (The exheader of an NCCH marked encrypted, read to see whether it is plaintext after all.)
    const bool plain = ok && !(n[0x18F] & 4) &&
        fseek(f, at + 0x200, SEEK_SET) == 0 && fread(ex, 1, sizeof ex, f) == sizeof ex &&
        memcmp(ex + 0x200, n + 0x118, 8) == 0;
    fclose(f);
    if (truncated)
    {
        *truncated = false;
        std::error_code ec;
        const auto fileSize = std::filesystem::file_size(std::filesystem::u8path(path), ec);
        // Validate only the declared file systems, so removing trailing cartridge padding stays supported.
        if (ok && !ec && fileSize >= static_cast<uint64_t>(at) && n[0x18E] < 55)
        {
            const uint64_t unit = uint64_t{512} << n[0x18E];
            const uint64_t available = (fileSize - static_cast<uint64_t>(at)) / unit;
            const auto read32 = [&n](int offset) -> uint64_t
            {
                return uint64_t(n[offset]) | uint64_t(n[offset + 1]) << 8 |
                       uint64_t(n[offset + 2]) << 16 | uint64_t(n[offset + 3]) << 24;
            };
            for (int offset : {0x1A0, 0x1B0}) // ExeFS, RomFS
            {
                const uint64_t size = read32(offset + 4);
                if (size && read32(offset) + size > available) *truncated = true;
            }
        }
    }
    if (!ok) return -1;
    return (n[0x18F] & 4) || plain ? 0 : 1;
}

// Some decrypted dumps do not carry the NCCH "no encryption" marker, and the games' own program
// (Zakuro) asks for it. When the exheader proves the content is plaintext (its program ID is the
// NCCH header's, as in DumpCrypt), set the marker on the player's own dump: one byte, only when a
// game is about to be made or played. It is the marker GodMode9's decrypted dumps carry, and it
// is what the launcher's own check reads. Returns true when it wrote the marker.
inline bool MarkDecrypted(const std::string& path)
{
#ifdef _WIN32
    FILE* f = _wfopen(std::filesystem::u8path(path).wstring().c_str(), L"r+b");
#else
    FILE* f = fopen(path.c_str(), "r+b");
#endif
    if (!f) return false;
    unsigned char h[0x200] = {}, n[0x200] = {}, ex[0x208] = {};
    bool ok = fread(h, 1, sizeof h, f) == sizeof h && memcmp(h + 0x100, "NCSD", 4) == 0;
    const long at = ok ? (long)((uint32_t)h[0x120] | (uint32_t)h[0x121] << 8 | (uint32_t)h[0x122] << 16 | (uint32_t)h[0x123] << 24) * 0x200 : 0;
    ok = ok && at > 0 && fseek(f, at, SEEK_SET) == 0 && fread(n, 1, sizeof n, f) == sizeof n && memcmp(n + 0x100, "NCCH", 4) == 0;
    // (Only an unmarked dump whose exheader is plaintext: this never writes to an encrypted one.)
    if (ok && !(n[0x18F] & 4))
        ok = fseek(f, at + 0x200, SEEK_SET) == 0 && fread(ex, 1, sizeof ex, f) == sizeof ex &&
             memcmp(ex + 0x200, n + 0x118, 8) == 0;
    else
        ok = false;
    if (ok)
    {
        const unsigned char marked = (unsigned char)(n[0x18F] | 4);
        ok = fseek(f, at + 0x18F, SEEK_SET) == 0 && fwrite(&marked, 1, 1, f) == 1 && fflush(f) == 0;
        if (ok) fprintf(stderr, "[3ds] marked %s as decrypted (NoCrypto set)\n", path.c_str());
    }
    fclose(f);
    return ok;
}
// A ROM hack with a title id of its own: a dump whose first partition's product code (CTR-P-EKJA) is one of
// the games above but whose title id is not that game's (Pokemon X Legacy: EKJA, 000400000E4C3100; Y Legacy:
// EK2A, 000400000E4C3200). The games' program plays only their own title ids, so on a PC a hack plays from a
// copy that carries its game's (MakeHackCopy), in a folder of its own, with a save of its own. Its name is the
// English title in the dump's icon (SMDH), POKEMON X LEGACY, else its file's name (HackName, as a DS hack's).
struct Hack { std::string id, name; };
inline uint32_t U32At(const unsigned char* p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
inline std::string IconTitle(FILE* f, long at, const unsigned char* n)
{
    // (The ExeFS's "icon" file: the SMDH, whose titles are 16 of 0x200 bytes from 0x8, English the second;
    // its short title, 0x40 UTF-16 letters, made capitals as the list's names are, its e with an accent an E: POKEMON.)
    const long exefs = at + (long)U32At(n + 0x1A0) * 0x200;
    unsigned char ex[0x200] = {};
    if (U32At(n + 0x1A0) == 0 || fseek(f, exefs, SEEK_SET) != 0 || fread(ex, 1, sizeof ex, f) != sizeof ex) return "";
    for (int i = 0; i < 10; i++)
    {
        if (memcmp(ex + i * 16, "icon\0\0\0\0", 8) != 0) continue;
        unsigned char smdh[0x8 + 0x200 * 2] = {};
        if (U32At(ex + i * 16 + 12) < sizeof smdh || fseek(f, exefs + 0x200 + (long)U32At(ex + i * 16 + 8), SEEK_SET) != 0 ||
            fread(smdh, 1, sizeof smdh, f) != sizeof smdh || memcmp(smdh, "SMDH", 4) != 0)
            return "";
        std::string name;
        for (int c = 0; c < 0x40; c++)
        {
            const unsigned ch = smdh[0x208 + 2 * c] | smdh[0x209 + 2 * c] << 8;
            if (ch == 0) break;
            const char a = ch == 0xE9 || ch == 0xC9 ? 'E' : ch < 0x80 && isprint((int)ch) ? (char)toupper((int)ch) : ' ';
            if (a != ' ' || (!name.empty() && name.back() != ' ')) name += a;
        }
        while (!name.empty() && name.back() == ' ') name.pop_back();
        return name;
    }
    return "";
}
inline const Title* HackOf(const std::string& path, const std::string& titleId, Hack& hack)
{
    // (An application's title id, 00040000..., that is not one of the six.)
    if (titleId.size() != 16 || titleId.compare(0, 8, "00040000") != 0 || ById(titleId)) return nullptr;
#ifdef _WIN32
    FILE* f = _wfopen(std::filesystem::u8path(path).wstring().c_str(), L"rb");
#else
    FILE* f = fopen(path.c_str(), "rb");
#endif
    if (!f) return nullptr;
    unsigned char h[0x200] = {}, n[0x200] = {};
    bool ok = fread(h, 1, sizeof h, f) == sizeof h && memcmp(h + 0x100, "NCSD", 4) == 0;
    const long at = ok ? (long)U32At(h + 0x120) * 0x200 : 0;
    ok = ok && at > 0 && fseek(f, at, SEEK_SET) == 0 && fread(n, 1, sizeof n, f) == sizeof n && memcmp(n + 0x100, "NCCH", 4) == 0;
    const Title* base = nullptr;
    if (ok && memcmp(n + 0x150, "CTR-P-", 6) == 0)
        for (const Title& t : kTitles)
            if (memcmp(n + 0x156, t.code, 4) == 0) base = &t;
    if (base)
    {
        hack.id = titleId;
        // (Its title is read only from a dump marked decrypted: an encrypted one's ExeFS is ciphertext.)
        hack.name = n[0x18F] & 4 ? IconTitle(f, at, n) : "";
        if (hack.name.empty() || hack.name == base->name) hack.name = Launcher::HackName(path);
    }
    fclose(f);
    return base;
}

// An older ROM hack made into a .3ds that kept its game's title id: the English title in its icon (SMDH) is not
// the game's own (POKEMON OMEGA RUBY), so it is a hack, and plays as one with a title id of its own does, in a
// folder named after that id and its title (3ds/000400000011C400-pokemon-glowing-garnet). A dump whose icon
// cannot be read, or has no English title (a Japanese cartridge's), is its game.
inline std::string Slug(const std::string& s)
{
    std::string k;
    for (char c : s) k += isalnum((unsigned char)c) ? (char)tolower((unsigned char)c) : '-';
    while (k.find("--") != std::string::npos) k.erase(k.find("--"), 1);
    if (!k.empty() && k.back() == '-') k.pop_back();
    if (!k.empty() && k.front() == '-') k.erase(0, 1);
    return k.empty() ? std::string("hack") : k;
}
inline bool SameIdHack(const std::string& path, const Title& t, Hack& hack)
{
#ifdef _WIN32
    FILE* f = _wfopen(std::filesystem::u8path(path).wstring().c_str(), L"rb");
#else
    FILE* f = fopen(path.c_str(), "rb");
#endif
    if (!f) return false;
    unsigned char h[0x200] = {}, n[0x200] = {};
    bool ok = fread(h, 1, sizeof h, f) == sizeof h && memcmp(h + 0x100, "NCSD", 4) == 0;
    const long at = ok ? (long)U32At(h + 0x120) * 0x200 : 0;
    ok = ok && at > 0 && fseek(f, at, SEEK_SET) == 0 && fread(n, 1, sizeof n, f) == sizeof n && memcmp(n + 0x100, "NCCH", 4) == 0 && (n[0x18F] & 4);
    const std::string name = ok ? IconTitle(f, at, n) : "";
    fclose(f);
    // (A real title: some letters of the alphabet, which a Japanese one has none of.)
    bool letters = false;
    for (char c : name) letters |= isalpha((unsigned char)c) != 0;
    if (!letters || name == t.name) return false;
    hack.id = std::string(t.id) + "-" + Slug(name);
    hack.name = name;
    return true;
}

// Why a 3DS file with the ROMs is not in the list (#155), said once on the list: the one that matters most (an
// Omega Ruby or Alpha Sapphire that cannot be played before another game, or a file that is no dump).
inline std::string& SkipNote() { static std::string s; return s; }
inline int& SkipRank() { static int r = 0; return r; }
inline void Skip(const std::string& path, const std::string& why, int rank = 1)
{
    const std::string name = path.substr(path.find_last_of("/\\") + 1); // (as it is: the list's notes set the case)
    fprintf(stderr, "[3ds] not listed: %s: %s\n", path.c_str(), why.c_str());
    if (rank > SkipRank()) { SkipNote() = name + ": " + why; SkipRank() = rank; }
}
// (A 3DS file among the ROMs: its title if FullDex plays it, else nullptr and why not said.)
// (A file that starts as a CIA does: its header's size, 0x2020, then its type and version, 0.)
inline bool LooksLikeCia(const std::string& path)
{
#ifdef _WIN32
    FILE* f = _wfopen(std::filesystem::u8path(path).wstring().c_str(), L"rb");
#else
    FILE* f = fopen(path.c_str(), "rb");
#endif
    if (!f) return false;
    unsigned char h[8] = {};
    const bool ok = fread(h, 1, sizeof h, f) == sizeof h;
    fclose(f);
    static const unsigned char cia[8] = { 0x20, 0x20, 0, 0, 0, 0, 0, 0 };
    return ok && memcmp(h, cia, sizeof cia) == 0;
}
// A cartridge dump named .cci is the same file as a .3ds: it is renamed to .3ds (the player was told
// to do this by hand before), unless a .3ds of that name is there already or the folder cannot be
// written. path becomes the new name. Returns false when it is left as it was.
inline bool RenameCci(std::string& path)
{
    if (!EndsWith(path, ".cci") || DumpCrypt(path) < 0) return false;
    const std::string to = path.substr(0, path.size() - 4) + ".3ds";
    std::error_code ec;
    if (std::filesystem::exists(std::filesystem::u8path(to), ec)) return false;
    std::filesystem::rename(std::filesystem::u8path(path), std::filesystem::u8path(to), ec);
    if (ec) { fprintf(stderr, "[3ds] could not rename %s to .3ds: %s\n", path.c_str(), ec.message().c_str()); return false; }
    fprintf(stderr, "[3ds] renamed %s to .3ds\n", path.c_str());
    path = to;
    return true;
}
// A dump Azahar compressed (.zcci) is unpacked once to a .3ds of the same name beside it, which is played
// from then on (the .zcci can then be deleted). g_unpackZ3ds is set by z3ds.cpp, in the program itself, which
// holds zstd's decoder; it returns "" or why it could not. why is "" when the .zcci is passed over quietly,
// as when its .3ds is there already (that one is listed).
inline std::string (*g_unpackZ3ds)(const std::string& from, const std::string& to) = nullptr;
inline bool UnpackZcci(std::string& path, std::string& why)
{
    why.clear();
    if (!EndsWith(path, ".zcci")) return false;
    const std::string to = path.substr(0, path.size() - 5) + ".3ds";
    std::error_code ec;
    if (std::filesystem::exists(std::filesystem::u8path(to), ec)) return false;
    if (!g_unpackZ3ds) { why = "UNPACK IT TO .3DS FIRST (AZAHAR'S TOOLS MENU)"; return false; }
    fprintf(stderr, "[3ds] unpacking %s to .3ds\n", path.c_str());
    why = g_unpackZ3ds(path, to);
    if (!why.empty()) { fprintf(stderr, "[3ds] could not unpack %s: %s\n", path.c_str(), why.c_str()); return false; }
    fprintf(stderr, "[3ds] unpacked %s to .3ds\n", path.c_str());
    path = to;
    return true;
}
// (path: a .cci dump is renamed to .3ds first, and path is then its new name; not with rename false,
// for a file FullDex was opened with, which a shortcut may name.)
// (hack: where a ROM hack with a title id of its own plays (Windows and Linux), it is returned as its game's
// title, with its id and name in *hack; elsewhere it is not listed, and the list says why. A game's own dump
// leaves *hack empty.)
inline const Title* Check(std::string& path, bool rename = true, Hack* hack = nullptr)
{
    static const char* const kCia = "A .CIA IS NOT PLAYED: THE 3DS GAMES NEED A .3DS DUMP OF THE CARTRIDGE";
    if (hack) *hack = Hack{};
    if (EndsWith(path, ".cia") || EndsWith(path, ".zcia")) { Skip(path, kCia, 2); return nullptr; }
    if (EndsWith(path, ".zcci"))
    {
        std::string why;
        if (!rename || !UnpackZcci(path, why)) { if (!why.empty()) Skip(path, why, 2); return nullptr; }
    }
    if (EndsWith(path, ".cci") && !(rename && RenameCci(path))) { Skip(path, DumpCrypt(path) < 0 && LooksLikeCia(path) ? kCia : "RENAME IT TO .3DS", 2); return nullptr; }
    if (!EndsWith(path, ".3ds")) return nullptr;
    bool truncated = false;
    const int crypt = DumpCrypt(path, &truncated);
    if (crypt < 0) { Skip(path, LooksLikeCia(path) ? kCia : "NOT A 3DS CARTRIDGE DUMP", LooksLikeCia(path) ? 2 : 1); return nullptr; }
    if (truncated) { Skip(path, "INCOMPLETE 3DS DUMP: THE GAME DATA ENDS AFTER THE FILE", 3); return nullptr; }
    const std::string id = DumpTitle(path);
    const Title* t = ById(id);
    Hack h;
    const Title* base = t ? nullptr : HackOf(path, id, h);
    if (!t && !base) { Skip(path, "NOT A 3DS GAME FULLDEX PLAYS (X, Y, OMEGA RUBY, ALPHA SAPPHIRE, SUN, MOON, ULTRA SUN, ULTRA MOON)"); return nullptr; }
    if (crypt == 1) { Skip(path, "ENCRYPTED: DECRYPT IT FIRST (GODMODE9 ON YOUR 3DS)", 3); return nullptr; }
    // (An older hack that kept its game's title id: where hacks play, its own; elsewhere it is listed as its game, as before.)
    if (t && hack && SameIdHack(path, *t, h)) { *hack = h; return t; }
    if (base && !hack) { Skip(path, "A ROM HACK: 3DS ROM HACKS PLAY ON WINDOWS AND LINUX FOR NOW", 2); return nullptr; }
    if (base) { *hack = h; return base; }
    return t;
}

// A ROM hack made of mods, as most older 3DS hacks come for Luma3DS or Azahar (Rising Ruby, Sinking Sapphire): a
// folder of its own with the ROMs, holding luma/titles/<title id>, mods/<title id> or <title id> (each with romfs/,
// code.bin, code.ips, code.bps or exheader.bin, the code files also in exefs/), or luma/code_sections/<title
// id>.bin, for one of the six games. It plays over the player's own dump of that game, its program given the
// folder (mods.txt), which reads it as the 3DS's own patching would. (A luma or mods folder straight in the ROMs
// folder is the games' own mods, which their program reads beside the dump: not a hack of its own.)
inline bool ModsAt(const std::string& r)
{
    return IsDir(r + "/romfs") || IsFile(r + "/code.bin") || IsFile(r + "/code.ips") || IsFile(r + "/code.bps") || IsFile(r + "/exheader.bin")
        || IsFile(r + "/exefs/code.bin") || IsFile(r + "/exefs/code.ips") || IsFile(r + "/exefs/code.bps");
}
inline const Title* ModsHackOf(const std::string& dir)
{
    std::string leaf = dir.substr(dir.find_last_of("/\\") + 1);
    for (char& c : leaf) c = (char)tolower((unsigned char)c);
    if (leaf == "mods" || leaf == "luma" || leaf == "romfs" || leaf == "exefs" || leaf == "titles") return nullptr;
    for (const Title& t : kTitles)
    {
        std::string low = t.id;
        for (char& c : low) c = (char)tolower((unsigned char)c);
        for (const std::string& id : { std::string(t.id), low })
            if (ModsAt(dir + "/luma/titles/" + id) || ModsAt(dir + "/mods/" + id) || ModsAt(dir + "/" + id) || IsFile(dir + "/luma/code_sections/" + id + ".bin"))
                return &t;
    }
    return nullptr;
}
// (Its name: its folder's, as a DS hack's is its file's.)
inline std::string ModsHackName(const std::string& dir)
{
    std::string n;
    for (char c : dir.substr(dir.find_last_of("/\\") + 1)) n += c == '_' ? ' ' : (char)toupper((unsigned char)c);
    return n.empty() ? "ROM HACK" : n;
}

// (A ROM hack's folder is named after its own title id: 3ds/000400000E4C3100 beside its game's 3ds/0004000000055D00.)
inline std::string FolderId(const Title& t, const Hack* hack) { return hack && !hack->id.empty() ? hack->id : t.id; }
inline Launcher::Game Make(const Title& t, const std::string& rom, const std::string& folder, const Hack* hack = nullptr)
{
    Launcher::Game g;
    g.platform = Launcher::N3DS;
    g.code = t.code;
    g.rom = rom;
    g.folder = folder;
    g.name = t.name;
    g.known = true;
    if (hack && !hack->id.empty())
    {
        g.hack = true;
        g.hackId = hack->id;
        g.name = hack->name;
    }
    return g;
}

// The save. The game keeps it in its own folder (data/user/savedata/<title id>/main, 472 KB); FullDex keeps
// a copy with the other games' saves (omegaruby.sav, alphasapphire.sav), which Manage Saves, a saves folder
// of the player's own and cloud saves use. SyncSave makes the two the same: whichever was written last
// wins (a game played, or a save brought in by Import Save or cloud saves), the one it replaces backed up first.
// (beforePlay: a backup of the save the game is about to start with, as the DS games make.)
// (X and Y: 0x65600 bytes; Omega Ruby and Alpha Sapphire: 0x76000; Sun and Moon: 0x6BE00; Ultra Sun and Ultra Moon: 0x6CC00.)
inline bool SaveSizeOk(uintmax_t n) { return n == 0x65600 || n == 0x76000 || n == 0x6BE00 || n == 0x6CC00; }
inline std::string SaveName(const std::string& code)
{
    return code == "EKJA" ? "pokemonx.sav" : code == "EK2A" ? "pokemony.sav" : code == "ECLA" ? "alphasapphire.sav" : code == "BNDA" ? "pokemonsun.sav" : code == "BNEA" ? "pokemonmoon.sav" : code == "A2AA" ? "ultrasun.sav" : code == "A2BA" ? "ultramoon.sav" : "omegaruby.sav";
}
// (A ROM hack's save is its own, named after its file as a DS hack's is: hack-pokemon-x-legacy.sav.)
inline std::string SaveName(const Launcher::Game& g) { return g.hack ? Launcher::HackSave(g.rom) : SaveName(g.code); }
// The game's folder in /switch on a Switch (the FullDex Builder's), and its program's name.
inline std::string SwitchFolder(const std::string& code)
{
    return code == "EKJA" ? "pokemon-x" : code == "EK2A" ? "pokemon-y" : code == "ECLA" ? "pokemon-alpha-sapphire" : code == "BNDA" ? "pokemon-sun" : code == "BNEA" ? "pokemon-moon" : code == "A2AA" ? "pokemon-ultra-sun" : code == "A2BA" ? "pokemon-ultra-moon" : "omega-nx";
}
// (The dump's size, as the notes say it: X, Y, Omega Ruby and Alpha Sapphire 2 GB, Sun, Moon, Ultra Sun and Ultra Moon 4 GB.)
inline std::string DumpGb(const Launcher::Game& g) { return g.code == "A2AA" || g.code == "A2BA" || g.code == "BNDA" || g.code == "BNEA" ? "4" : "2"; }
inline std::string ProgramName(const std::string& code)
{
    return code == "EKJA" ? "Pokemon X" : code == "EK2A" ? "Pokemon Y" : code == "ECLA" ? "Pokemon Alpha Sapphire" : code == "BNDA" ? "Pokemon Sun" : code == "BNEA" ? "Pokemon Moon" : code == "A2AA" ? "Pokemon Ultra Sun" : code == "A2BA" ? "Pokemon Ultra Moon" : "Pokemon Omega Ruby";
}
inline std::string GameSave(const Launcher::Game& g) { return g.folder + "/data/user/savedata/" + IdOf(g) + "/main"; }
inline bool ReadSave(const std::string& p, std::vector<unsigned char>& d)
{
    std::error_code ec;
    const std::filesystem::path f = std::filesystem::u8path(p);
    if (!std::filesystem::is_regular_file(f, ec) || !SaveSizeOk(std::filesystem::file_size(f, ec)) || ec) return false;
    const size_t size = (size_t)std::filesystem::file_size(f, ec);
#ifdef _WIN32
    FILE* h = _wfopen(f.wstring().c_str(), L"rb");
#else
    FILE* h = fopen(p.c_str(), "rb");
#endif
    if (!h) return false;
    d.resize(size);
    const bool ok = fread(d.data(), 1, size, h) == size;
    fclose(h);
    return ok;
}
// A copy of a save in the backups folder beside the saves folder's copy (backups/omegaruby-20261116-112000.sav,
// as the DS games' are, so Restore A Backup lists it), unless the newest is the same; the newest 10 kept.
inline void Backup(const std::string& copy, const std::vector<unsigned char>& d)
{
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path dir = fs::u8path(copy).parent_path() / "backups";
    const std::string stem = fs::u8path(copy).stem().u8string();
    fs::create_directories(dir, ec);
    std::vector<fs::path> old;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
    {
        const std::string n = it->path().filename().u8string();
        if (n.size() == stem.size() + 20 && n.compare(0, stem.size() + 1, stem + "-") == 0 && EndsWith(n, ".sav")) old.push_back(it->path());
    }
    std::sort(old.begin(), old.end());
    std::vector<unsigned char> last;
    if (!old.empty() && ReadSave(old.back().u8string(), last) && last == d) return;
    const time_t now = time(nullptr);
    char when[32];
    strftime(when, sizeof when, "%Y%m%d-%H%M%S", localtime(&now));
    const fs::path b = dir / fs::u8path(stem + "-" + when + ".sav");
#ifdef _WIN32
    FILE* h = _wfopen(b.wstring().c_str(), L"wb");
#else
    FILE* h = fopen(b.u8string().c_str(), "wb");
#endif
    if (!h) return;
    const bool ok = fwrite(d.data(), 1, d.size(), h) == d.size();
    fclose(h);
    if (!ok) { fs::remove(b, ec); return; }
    old.push_back(b);
    while (old.size() > 10) { fs::remove(old.front(), ec); old.erase(old.begin()); }
}
// (from over to: written beside it first, then put in its place and given from's time.)
inline bool CopySave(const std::string& from, const std::vector<unsigned char>& d, const std::string& to)
{
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path t = fs::u8path(to), tmp = fs::u8path(to + ".new");
    fs::create_directories(t.parent_path(), ec);
#ifdef _WIN32
    FILE* h = _wfopen(tmp.wstring().c_str(), L"wb");
#else
    FILE* h = fopen((to + ".new").c_str(), "wb");
#endif
    if (!h) return false;
    const bool ok = fwrite(d.data(), 1, d.size(), h) == d.size();
    if (fclose(h) != 0 || !ok) { fs::remove(tmp, ec); return false; }
    ec.clear();
    fs::rename(tmp, t, ec);
    if (ec) { fs::remove(tmp, ec); return false; }
    const auto when = fs::last_write_time(fs::u8path(from), ec);
    if (!ec) fs::last_write_time(t, when, ec);
    return true;
}
// The game's program keeps the same copy itself as it plays (omega-nx savefile.rs: written when the game saves,
// taken in at its start when newer), in <FullDex>/saves unless OMEGA_NX_SAVE names the file: told the saves
// folder FullDex uses, so the two keep one copy, a saves folder of the player's own included.
// The game's menu in FullDex's language (omega-nx lang.rs): FULLDEX_LANG. A language omega-nx has no
// catalogue for (omega_nx: false in localisation/languages.json, pt today) falls back to en here.
inline const char* MenuLanguage() { return UiLang::lang >= 0 && UiLang::lang < UiLang::CodeCount && UiLang::HasOmegaNx(UiLang::lang) ? UiLang::Codes[UiLang::lang] : "en"; }
#ifdef __ANDROID__
// Android: a game's HD texture pack from Put On My Phone, the folder <title id>-hd-textures in the ROM folders,
// by title id (AddAndroid finds them).
inline std::map<std::string, std::string>& PhoneTextures() { static std::map<std::string, std::string> m; return m; }
// Android: native English Emerald from Put On My Phone, BPEE.so in the ROM folders ("" when there is none).
inline std::string& EmeraldPhoneCode() { static std::string s; return s; }
inline void FindEmeraldPhoneCode(const std::vector<std::string>& romDirs)
{
    EmeraldPhoneCode().clear();
    for (const std::string& dir : romDirs)
        if (DIR* d = opendir(dir.c_str()))
        {
            while (dirent* e = readdir(d))
                if (!strcasecmp(e->d_name, "BPEE.so") && EmeraldPhoneCode().empty()) EmeraldPhoneCode() = dir + "/" + e->d_name;
            closedir(d);
        }
}
#endif
inline void TellSave(const std::string& copy)
{
#ifdef _WIN32
    _wputenv_s(L"OMEGA_NX_SAVE", std::filesystem::u8path(copy).wstring().c_str());
    _putenv_s("FULLDEX_LANG", MenuLanguage());
#else
    setenv("OMEGA_NX_SAVE", copy.c_str(), 1);
    setenv("FULLDEX_LANG", MenuLanguage(), 1);
#endif
}
inline void SyncSave(const Launcher::Game& g, const std::string& copy, bool beforePlay = false)
{
    namespace fs = std::filesystem;
    if (g.platform != Launcher::N3DS || g.comingSoon || copy.empty() || IdOf(g).empty()) return;
    if (beforePlay) TellSave(copy);
#ifdef __ANDROID__
    // (the game's HD texture pack from Put On My Phone, when it is beside the ROMs: the engine reads it there)
    if (beforePlay)
    {
        const auto tex = PhoneTextures().find(IdOf(g));
        if (tex != PhoneTextures().end()) setenv("ZAKURO_HD_TEXTURES", tex->second.c_str(), 1);
        else unsetenv("ZAKURO_HD_TEXTURES");
    }
#endif
    const std::string game = GameSave(g);
    std::vector<unsigned char> a, b;
    const bool hasGame = ReadSave(game, a), hasCopy = ReadSave(copy, b);
    if (beforePlay && hasGame && hasCopy && a == b) Backup(copy, a);
    if ((!hasGame && !hasCopy) || (hasGame && hasCopy && a == b)) return;
    std::error_code ec;
    const auto tg = hasGame ? fs::last_write_time(fs::u8path(game), ec) : fs::file_time_type::min();
    const auto tc = hasCopy ? fs::last_write_time(fs::u8path(copy), ec) : fs::file_time_type::min();
    if (hasGame && (!hasCopy || tg >= tc))
    {
        if (hasCopy) Backup(copy, b);
        const bool ok = CopySave(game, a, copy);
        if (ok && beforePlay) Backup(copy, a);
        fprintf(stderr, "[3ds] %s: save copied to %s%s\n", g.name.c_str(), copy.c_str(), ok ? "" : " (FAILED)");
        return;
    }
    // (Into the game: its save folder made as the game would make it, the first time.)
    const std::string fmt = g.folder + "/data/user/savedata/" + IdOf(g) + ".format";
    if (!IsFile(fmt))
    {
        fs::create_directories(fs::u8path(g.folder + "/data/user/savedata/" + IdOf(g)), ec);
        static const unsigned char kFormat[16] = { 0, 0, 4, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0 };
#ifdef _WIN32
        FILE* h = _wfopen(fs::u8path(fmt).wstring().c_str(), L"wb");
#else
        FILE* h = fopen(fmt.c_str(), "wb");
#endif
        if (h) { fwrite(kFormat, 1, sizeof kFormat, h); fclose(h); }
    }
    if (hasGame) Backup(copy, a);
    const bool ok = CopySave(copy, b, game);
    if (ok && beforePlay) Backup(copy, b);
    fprintf(stderr, "[3ds] %s: save from %s put in the game%s\n", g.name.c_str(), copy.c_str(), ok ? "" : " (FAILED)");
}

// Whether this download has the 3DS games' program (AddPc found it).
inline bool& ProgramHere() { static bool b = false; return b; }
// The since20 games (Sun and Moon) the program here has, by code: found with the program (AddPc, AddAndroid,
// AddSwitch). Without it such a game is not listed and its tile says Coming Soon, as an older download's
// program (1.9.3's tools, a phone's or Switch's) cannot prepare or play it.
inline std::set<std::string>& NewTitlesHere() { static std::set<std::string> s; return s; }
inline bool ProgramPlays(const Title& t) { return !t.since20 || NewTitlesHere().count(t.code) > 0; }
inline bool ProgramPlays(const std::string& code)
{
    for (const Title& t : kTitles)
        if (code == t.code) return ProgramPlays(t);
    return true;
}
inline const char* kTooOld = "THIS GAME NEEDS A NEWER 3DS FOLDER FROM THE FULLDEX DOWNLOAD";

// A real game takes the place of its COMING SOON tile; and once their day has come, the tiles of
// games this program cannot play here go (a platform without the 3DS programs).
inline void DropPlaceholders(std::vector<Launcher::Game>& games)
{
    // (The real games' codes first: the loop below moves the games it keeps out of the list. A ROM hack
    // does not take its game's place: X Legacy found, Pokemon X's tile stays.)
    std::set<std::string> realCodes;
    for (const Launcher::Game& o : games)
        if (!o.comingSoon && o.platform == Launcher::N3DS && !o.hack) realCodes.insert(o.code);
    std::vector<Launcher::Game> keep;
    for (Launcher::Game& g : games)
    {
        if (g.comingSoon && g.platform == Launcher::N3DS)
        {
            const bool real = realCodes.count(g.code) > 0;
            // (SHOW GAMES NOT INSTALLED off: no tile for a game whose dump is not here.)
            if (!real && !Launcher::ShowMissingGames()) continue;
            // (Mac, iPhone, iPad, and Linux without the program (ARM): still coming, so the tiles stay,
            // saying Coming Soon with no countdown.)
            bool stays = false;
#if defined(__APPLE__) && TARGET_OS_OSX
            stays = !ProgramHere(); // (macOS: as Linux, once the download has the 3DS program)
#elif defined(__APPLE__) && defined(SSR_N3DS_IOS)
            stays = !ProgramHere(); // (iPhone and iPad: with the engine linked in)
#elif defined(__APPLE__)
            stays = true;
#elif defined(__linux__) && !defined(__ANDROID__)
            stays = !ProgramHere();
#endif
            // (Sun and Moon where the program here does not have them: Coming Soon, not Add ROM.)
            if (!ProgramPlays(g.code)) stays = true;
            if (stays)
            {
                if (real) continue;
                g.soonAt = 0;
            }
            else if (real) continue;
            else if (g.soonAt <= (long long)std::time(nullptr)) g.addRom = true; // (no dump yet: Add ROM)
        }
        keep.push_back(std::move(g));
    }
    games.swap(keep);
}

// What the Switch says about a 3DS game it found as a dump but cannot build itself: Put On My Switch,
// on a Windows PC. (Its sentences apart, two spaces between, so each is looked up in the language.)
inline std::string SetupName(const std::string& name) { std::string n = Launcher::TitleCase(name); if (n.rfind("Pokemon ", 0) == 0) n = n.substr(8); return n; }
inline std::string SetupHowTo(const std::string& name)
{
    return "The Switch can't build 3DS games itself. FullDex on a Windows PC does it in 5 to 10 minutes, from your own dump."
           "  1. Put this SD card in your PC.  2. In FullDex on the PC, open " + name + "'s Game Options and choose Put On My Switch."
           "  3. Put the card back here: " + name + " is ready to play.";
}
// Switch: dumps (.3ds) of the games in the ROM folders that no folder of /switch plays yet: listed,
// needing the one-time setup on a PC (choosing one says how).
inline void AddSwitchDumps(const std::vector<std::string>& dirs, std::vector<Launcher::Game>& games)
{
    for (const std::string& dir : dirs)
    {
        DIR* d = opendir(dir.c_str());
        if (!d) continue;
        while (dirent* e = readdir(d))
        {
            if (e->d_name[0] == '.' || !(EndsWith(e->d_name, ".3ds") || EndsWith(e->d_name, ".cci"))) continue;
            std::string path = dir + "/" + e->d_name;
            const Title* t = Check(path);
            if (!t) continue;
            bool have = false;
            for (const Launcher::Game& o : games) have |= o.platform == Launcher::N3DS && !o.comingSoon && o.code == t->code;
            if (have) continue;
            Launcher::Game g = Make(*t, path, dir);
            g.needsSetup = true;
            games.push_back(g);
            fprintf(stderr, "[3ds] %s: a dump to set up on a PC (%s)\n", t->name, path.c_str());
        }
        closedir(d);
    }
}

// Switch: each folder in root with game.3ds, titles/<a title id> and a .nro. One tile a game: the
// FullDex Builder's own folder (omega-nx, pokemon-alpha-sapphire) when there, else the newest .nro
// (an older test folder of the same game is left out of the list).
inline void AddSwitch(std::vector<Launcher::Game>& games, const std::string& root = "sdmc:/switch")
{
    NewTitlesHere().clear();
    DIR* d = opendir(root.c_str());
    if (!d) return;
    std::vector<std::string> names;
    while (dirent* e = readdir(d))
        if (e->d_name[0] != '.') names.push_back(e->d_name);
    closedir(d);
    std::sort(names.begin(), names.end());
    for (const Title& t : kTitles)
    {
        const std::string builderFolder = SwitchFolder(t.code);
        std::string best, bestNro;
        long long bestTime = -1;
        bool bestIsBuilders = false;
        for (const std::string& name : names)
        {
            const std::string folder = root + "/" + name;
            if (!IsFile(folder + "/game.3ds") || !IsDir(folder + "/titles/" + t.id)) continue;
            std::string nro;
            long long when = -1;
            if (DIR* f = opendir(folder.c_str()))
            {
                while (dirent* e = readdir(f))
                {
                    if (e->d_name[0] == '.' || !EndsWith(e->d_name, ".nro")) continue;
                    struct stat st;
                    if (stat((folder + "/" + e->d_name).c_str(), &st) != 0) continue;
                    if ((long long)st.st_mtime > when) { when = (long long)st.st_mtime; nro = e->d_name; }
                }
                closedir(f);
            }
            if (nro.empty()) continue;
            if (t.since20) NewTitlesHere().insert(t.code);
            fprintf(stderr, "[3ds] %s in %s (%s)\n", t.name, folder.c_str(), nro.c_str());
            const bool builders = name == builderFolder;
            if (bestIsBuilders && !builders) continue;
            if (builders || when > bestTime) { best = folder; bestNro = nro; bestTime = when; bestIsBuilders = builders; }
        }
        if (best.empty()) continue;
        bool dup = false;
        for (const Launcher::Game& o : games) dup |= o.rom == best + "/" + bestNro;
        if (!dup) games.push_back(Make(t, best + "/" + bestNro, best));
        fprintf(stderr, "[3ds] %s: listed from %s\n", t.name, best.c_str());
    }
}

#ifdef __ANDROID__
// Android, with the Omega Ruby kit in the app (GameActivity.threeDsAvailable): a game already added
// (<app files>/3ds/<title id>/game.3ds, the kit's own folder), else a dump in the ROM folders, which
// is copied there the first time it is chosen (GameActivity.threeDsAdd).
// (Android: the game code Put On My Phone made on a PC, <title id>.so, found in the ROM folders: by title id.)
inline std::map<std::string, std::string>& PhoneCodes() { static std::map<std::string, std::string> m; return m; }
inline void AddAndroid(const std::vector<std::string>& romDirs, const std::string& appDir, std::vector<Launcher::Game>& games)
{
    SkipNote().clear(); SkipRank() = 0;
    PhoneCodes().clear();
    PhoneTextures().clear();
    NewTitlesHere().clear();
    for (const std::string& dir : romDirs)
        if (DIR* d = opendir(dir.c_str()))
        {
            while (dirent* e = readdir(d))
                for (const Title& t : kTitles)
                {
                    if (!strcasecmp(e->d_name, (std::string(t.id) + ".so").c_str())) PhoneCodes()[t.id] = dir + "/" + e->d_name;
                    if (!strcasecmp(e->d_name, (std::string(t.id) + "-hd-textures").c_str())) PhoneTextures()[t.id] = dir + "/" + e->d_name;
                }
            closedir(d);
        }
    for (const Title& t : kTitles)
        if (t.since20 && PhoneCodes().count(t.id)) NewTitlesHere().insert(t.code); // (made on a PC that has it)
    auto have = [&](const Title& t) {
        for (const Launcher::Game& o : games) if (o.platform == Launcher::N3DS && o.code == t.code) return true;
        return false;
    };
    for (const Title& t : kTitles)
    {
        const std::string folder = appDir + "/3ds/" + t.id;
        if (IsFile(folder + "/game.3ds") && ProgramPlays(t)) games.push_back(Make(t, folder + "/game.3ds", folder));
    }
    for (const std::string& dir : romDirs)
    {
        DIR* d = opendir(dir.c_str());
        if (!d) continue;
        while (dirent* e = readdir(d))
        {
            std::string path = dir + "/" + e->d_name;
            // (By name first: a stat for each of thousands of other files is slow on a phone, #232.)
            if (!EndsWith(path, ".3ds") && !EndsWith(path, ".cci") && !EndsWith(path, ".cia")) continue;
            if (!IsFile(path)) continue;
            const Title* t = Check(path);
            if (!t || have(*t)) continue;
            if (!ProgramPlays(*t)) { Skip(path, kTooOld, 3); continue; }
            games.push_back(Make(*t, path, appDir + "/3ds/" + t->id));
            if (SaidOnce(path)) fprintf(stderr, "[3ds] %s: %s\n", t->name, path.c_str());
        }
        closedir(d);
    }
}
inline bool Added(const Launcher::Game& g) { return IsFile(g.folder + "/game.3ds"); }
// Whether the phone has room to copy the dump in (its size and 300 MB to spare); how much is
// needed, in GB, for the note when it has not.
inline bool RoomFor(const Launcher::Game& g, const std::string& appDir, double& needGb)
{
    struct stat st;
    if (stat(g.rom.c_str(), &st) != 0) return true; // (the copy itself will say what went wrong)
    struct statvfs vs;
    if (statvfs(appDir.c_str(), &vs) != 0) return true;
    const double need = (double)st.st_size + 300.0 * 1024 * 1024;
    needGb = need / (1024.0 * 1024 * 1024);
    return (double)vs.f_bavail * vs.f_frsize >= need;
}
#endif

#ifdef SSR_N3DS_IOS
// iPhone and iPad (the engine linked in, libomega_ios.a from oras-apple's iOS engine kit): the dumps in the ROM
// folders (the app's Documents, which the Files app shows), each its folder 3ds/<title id> in FullDex's (its
// saves, settings and log). iOS lets no app build or load code, so nothing is prepared: the game's code is
// interpreted, and the game plays in FullDex's own process, in a window of its own, until the player quits.
inline void AddPc(const std::vector<std::string>& romDirs, const std::string& appDir, std::vector<Launcher::Game>& games)
{
    ProgramHere() = true;
    SkipNote().clear(); SkipRank() = 0;
    NewTitlesHere().clear();
    {
        char* base = SDL_GetBasePath();
        const std::string titles = std::string(base ? base : "./") + "3ds/titles/";
        if (base) SDL_free(base);
        for (const Title& t : kTitles)
            if (t.since20 && IsDir(titles + t.id)) NewTitlesHere().insert(t.code);
    }
    for (const std::string& dir : romDirs)
    {
        DIR* d = opendir(dir.c_str());
        if (!d) continue;
        while (dirent* e = readdir(d))
        {
            std::string path = dir + "/" + e->d_name;
            if (!EndsWith(path, ".3ds") && !EndsWith(path, ".cci") && !EndsWith(path, ".cia")) continue;
            if (!IsFile(path)) continue;
            const Title* t = Check(path);
            if (!t) continue;
            if (!ProgramPlays(*t)) { Skip(path, kTooOld, 3); continue; }
            bool dup = false;
            for (const Launcher::Game& o : games) dup |= o.platform == Launcher::N3DS && o.code == t->code;
            if (dup) continue;
            games.push_back(Make(*t, path, appDir + "/3ds/" + t->id));
            if (SaidOnce(path)) fprintf(stderr, "[3ds] %s: %s\n", t->name, path.c_str());
        }
        closedir(d);
    }
}
// (Nothing to prepare on iOS: these keep the PC's calls in pc_launcher.cpp as they are.)
inline bool Prepared(const Launcher::Game&) { return true; }
inline bool Busy() { return false; }
inline std::string Status() { return std::string(); }
inline void StartPrepare(const std::string&, const Launcher::Game&) {}

// Plays it in a full-screen window of its own (the list's window is closed by then), the engine drawing
// with Vulkan on MoltenVK (the app's Frameworks) into a Metal view on it; "Restart game" (3) starts it again.
inline int Play(const std::string& appDir, const Launcher::Game& g)
{
    std::error_code ec;
    std::filesystem::create_directories(g.folder + "/data", ec);
    const std::string own = appDir + "/3ds/engine";
    std::filesystem::create_directories(own, ec);
    MarkDecrypted(g.rom);
    char* base = SDL_GetBasePath();
    const std::string titles = std::string(base ? base : "./") + "3ds/titles";
    if (base) SDL_free(base);
    for (;;)
    {
        SDL_Window* w = SDL_CreateWindow(g.name.c_str(), SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, 0, 0,
            SDL_WINDOW_FULLSCREEN_DESKTOP | SDL_WINDOW_ALLOW_HIGHDPI | SDL_WINDOW_METAL | SDL_WINDOW_SHOWN);
        if (!w) { fprintf(stderr, "[3ds] no window for %s: %s\n", g.name.c_str(), SDL_GetError()); return -1; }
        const auto runtimeLog = RuntimeDiagnostics::Before(g.folder);
        fprintf(stderr, "[3ds] %s: playing (interpreted) from %s\n", g.name.c_str(), g.rom.c_str());
        const int code = omega_ios_start(w, titles.c_str(), own.c_str(), g.folder.c_str(), g.rom.c_str());
        RuntimeDiagnostics::AppendChanged(g.folder, runtimeLog);
        SDL_DestroyWindow(w);
        fprintf(stderr, "[3ds] %s ended (%d)%s\n", g.name.c_str(), code,
                code == 1 ? ": see 3ds/<title id>/data/log.txt (and panic.txt, start-error.txt)" : "");
        if (code != 3) return code;
    }
}
#endif

#ifdef SSR_N3DS_PC
#ifdef _WIN32
inline std::wstring W(const std::string& s) { return std::filesystem::u8path(s).wstring(); }
inline std::string ProgramDir(const std::string& appDir) { return appDir + "/3ds/program"; }
inline std::string Exe(const std::string& folder) { return folder + "/Pokemon ORAS.exe"; }
inline const char* kTitleLib = "title.dll";
#else
inline std::filesystem::path W(const std::string& s) { return std::filesystem::path(s); }
// (Linux: the program comes with FullDex's own, beside it, which in the AppImage cannot be written to;
// the games' folders are in FullDex's data folder.)
inline std::string ProgramDir(const std::string&)
{
    char b[PATH_MAX];
#ifdef __APPLE__
    uint32_t size = sizeof b;
    char real[PATH_MAX];
    if (_NSGetExecutablePath(b, &size) != 0 || !realpath(b, real)) return "3ds/program";
    const auto bin = std::filesystem::path(real).parent_path();
    const auto contents = bin.parent_path();
    if (bin.filename() == "MacOS" && contents.filename() == "Contents" &&
        contents.parent_path().extension() == ".app")
    {
        const auto bundled = contents / "Resources" / "3ds" / "program";
        std::error_code ec;
        if (std::filesystem::is_regular_file(bundled / "pokemon-oras", ec)) return bundled.string();
    }
    return (bin / "3ds" / "program").string();
#endif
    const ssize_t n = readlink("/proc/self/exe", b, sizeof b - 1);
    if (n <= 0) return "3ds/program";
    b[n] = 0;
    return std::filesystem::path(b).parent_path().string() + "/3ds/program";
}
inline std::string Exe(const std::string& folder) { return folder + "/pokemon-oras"; }
#ifdef __APPLE__
inline const char* kTitleLib = "title.dylib";
#else
inline const char* kTitleLib = "title.so";
#endif
#endif
inline bool HaveProgram(const std::string& appDir) { std::error_code ec; return std::filesystem::is_regular_file(W(Exe(ProgramDir(appDir))), ec); }
// FullDex's 3DS emulator (emu3ds/: a small player for Azahar's libretro core), in 3ds/emulator beside the 3DS program:
// Play (Emulator), and a game not built yet when the player would rather play now. Its own window, as the program's;
// the player's save kept the same as FullDex's copy (newer one wins), its files in 3ds/emulator-data.
#ifdef _WIN32
inline std::string EmuExe(const std::string& appDir) { return ProgramDir(appDir) + "/../emulator/FullDex 3DS Emulator.exe"; }
#else
inline std::string EmuExe(const std::string& appDir) { return ProgramDir(appDir) + "/../emulator/fulldex-3ds-emulator"; }
#endif
inline std::string& EmuAppDir() { static std::string d; return d; } // (FullDex's folder, set once as the list opens)
inline bool EmuHere()
{
    if (EmuAppDir().empty()) return false;
    std::error_code ec;
    return std::filesystem::is_regular_file(W(EmuExe(EmuAppDir())), ec);
}
inline int PlayEmulator(const std::string& appDir, const Launcher::Game& g, const std::string& saveCopy, const std::string& states, bool fullscreen,
                        const std::string& settings = std::string())
{
    const std::string data = appDir + "/3ds/emulator-data";
    std::error_code ec;
    std::filesystem::create_directories(W(data), ec);
    std::vector<std::string> args = { EmuExe(appDir), "--rom", g.rom, "--data", data, "--save", saveCopy,
                                      "--title", Launcher::TitleCase(g.name), "--log", data + "/emulator.log" };
    if (!states.empty()) { args.push_back("--states"); args.push_back(states); }
    // (FullDex's settings the emulator shares (FPS COUNTER, SMOOTH SCALING, VOLUME, FAST FORWARD SPEED, AUTO SAVE
    // STATE), the game's cheats as the 3DS program has them, and its HD texture pack where FullDex put it)
    if (!settings.empty()) { args.push_back("--settings"); args.push_back(settings); }
    const std::string cheats = ProgramDir(appDir) + "/titles/" + IdOf(g) + "/cheats.txt";
    if (IsFile(cheats)) { args.push_back("--cheat-list"); args.push_back(cheats); }
    {
        std::error_code tec;
        for (const auto& e : std::filesystem::directory_iterator(W(g.folder + "/data/hd-textures"), tec))
            if (e.is_directory(tec)) { args.push_back("--textures"); args.push_back(e.path().u8string()); break; }
    }
    if (fullscreen) args.push_back("--fullscreen");
    fprintf(stderr, "[3ds] %s: in the emulator\n", g.name.c_str());
#ifdef _WIN32
    std::wstring cmd;
    for (const std::string& a : args)
    {
        if (!cmd.empty()) cmd += L" ";
        cmd += L"\"" + W(a) + L"\"";
    }
    STARTUPINFOW si {};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi {};
    const std::wstring exe = W(args[0]), dir = std::filesystem::path(exe).parent_path().wstring();
    if (!CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, dir.c_str(), &si, &pi))
    {
        fprintf(stderr, "[3ds] couldn't start the emulator (%lu)\n", (unsigned long)GetLastError());
        return -1;
    }
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 0;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    fprintf(stderr, "[3ds] %s: the emulator ended (%lu)\n", g.name.c_str(), (unsigned long)code);
    return (int)code;
#else
    std::vector<char*> argv;
    for (std::string& a : args) argv.push_back(a.data());
    argv.push_back(nullptr);
    const pid_t pid = fork();
    if (pid == 0)
    {
        execv(argv[0], argv.data());
        _exit(127);
    }
    if (pid < 0) return -1;
    int st = 0;
    waitpid(pid, &st, 0);
    const int code = WIFEXITED(st) ? WEXITSTATUS(st) : -1;
    fprintf(stderr, "[3ds] %s: the emulator ended (%d)\n", g.name.c_str(), code);
    return code;
#endif
}

// A ROM hack's copy, game.3ds in its folder: the player's dump with its game's title id where the program
// reads it (RetitleDump); the player's own dump is never written to. Beside it, hack-source.txt: the size and
// time of the dump it was made from, then the fingerprint of the game code in it (the SHA-256 of the ExeFS
// header, which holds the code's own hash); and game-code.txt, the fingerprint of the code the game's code was
// built from. A new version of the hack (its file changed) is copied again, and its code built again only when
// the code itself changed.
inline std::string HackCopy(const Launcher::Game& g) { return g.folder + "/game.3ds"; }
// (The dump the program is given: a hack's copy, else the player's own.)
// (One made of mods plays over its game's own dump.)
inline std::string PlayRom(const Launcher::Game& g) { return !g.modsDump.empty() ? g.modsDump : g.hack ? HackCopy(g) : g.rom; }
inline FILE* OpenFile(const std::string& path, const char* mode)
{
#ifdef _WIN32
    const std::wstring m(mode, mode + strlen(mode));
    return _wfopen(std::filesystem::u8path(path).wstring().c_str(), m.c_str());
#else
    return fopen(path.c_str(), mode);
#endif
}
inline std::vector<std::string> ReadLines(const std::string& path)
{
    std::vector<std::string> lines;
    FILE* f = OpenFile(path, "rb");
    if (!f) return lines;
    std::string l;
    for (int c; (c = fgetc(f)) != EOF;)
    {
        if (c == '\n') { lines.push_back(l); l.clear(); }
        else if (c != '\r') l += (char)c;
    }
    if (!l.empty()) lines.push_back(l);
    fclose(f);
    return lines;
}
inline bool WriteLines(const std::string& path, const std::vector<std::string>& lines)
{
    FILE* f = OpenFile(path, "wb");
    if (!f) return false;
    bool ok = true;
    for (const std::string& l : lines) ok &= fprintf(f, "%s\n", l.c_str()) > 0;
    return fclose(f) == 0 && ok;
}
// (A file's size and time, as one line: "" if it is not there.)
inline std::string FileStamp(const std::string& path)
{
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path p = W(path);
    const uintmax_t size = fs::file_size(p, ec);
    if (ec) return "";
    const auto when = fs::last_write_time(p, ec);
    if (ec) return "";
    return std::to_string(size) + " " + std::to_string((long long)when.time_since_epoch().count());
}
// The fingerprint of a dump's game code: the SHA-256 of its first partition's ExeFS header, as hex; "" if unread.
inline std::string CodePrint(const std::string& path)
{
    FILE* f = OpenFile(path, "rb");
    if (!f) return "";
    unsigned char h[0x200] = {}, n[0x200] = {}, ex[0x200] = {};
    bool ok = fread(h, 1, sizeof h, f) == sizeof h && memcmp(h + 0x100, "NCSD", 4) == 0;
    const long at = ok ? (long)U32At(h + 0x120) * 0x200 : 0;
    ok = ok && at > 0 && fseek(f, at, SEEK_SET) == 0 && fread(n, 1, sizeof n, f) == sizeof n && memcmp(n + 0x100, "NCCH", 4) == 0;
    ok = ok && U32At(n + 0x1A0) != 0 && fseek(f, at + (long)U32At(n + 0x1A0) * 0x200, SEEK_SET) == 0 && fread(ex, 1, sizeof ex, f) == sizeof ex;
    fclose(f);
    if (!ok) return "";
    Sha256 s;
    s.Add(ex, sizeof ex);
    return s.Hex();
}
// The dump at path made to carry the title id id (16 hex digits): the NCSD header's media id (0x108) and its
// first partition's (0x190); that partition's NCCH header: its partition id (0x108) and program id (0x118); its
// extended header: the jump id (0x1C8), the access control's program id (0x200) and the access descriptor's
// (0x600); and the NCCH header's hash of the extended header's first 0x400 bytes (0x160), made again. Only a
// decrypted dump (marked so, as MarkDecrypted leaves it): an encrypted one's extended header is ciphertext.
inline bool RetitleDump(const std::string& path, const std::string& id)
{
    if (id.size() != 16) return false;
    const unsigned long long v = strtoull(id.c_str(), nullptr, 16);
    unsigned char le[8];
    for (int i = 0; i < 8; i++) le[i] = (unsigned char)(v >> (8 * i));
    FILE* f = OpenFile(path, "r+b");
    if (!f) return false;
    unsigned char h[0x200] = {}, n[0x200] = {}, ex[0x400] = {};
    bool ok = fread(h, 1, sizeof h, f) == sizeof h && memcmp(h + 0x100, "NCSD", 4) == 0;
    const long at = ok ? (long)U32At(h + 0x120) * 0x200 : 0;
    ok = ok && at > 0 && fseek(f, at, SEEK_SET) == 0 && fread(n, 1, sizeof n, f) == sizeof n && memcmp(n + 0x100, "NCCH", 4) == 0 &&
         (n[0x18F] & 4) && U32At(n + 0x180) == 0x400;
    auto put = [&](long off) { return fseek(f, off, SEEK_SET) == 0 && fwrite(le, 1, 8, f) == 8; };
    ok = ok && put(0x108) && put(0x190) && put(at + 0x108) && put(at + 0x118) && put(at + 0x200 + 0x1C8) && put(at + 0x200 + 0x200) && put(at + 0x200 + 0x600);
    ok = ok && fflush(f) == 0 && fseek(f, at + 0x200, SEEK_SET) == 0 && fread(ex, 1, sizeof ex, f) == sizeof ex;
    if (ok)
    {
        Sha256 s;
        s.Add(ex, sizeof ex);
        unsigned char d[32];
        s.Digest(d);
        ok = fseek(f, at + 0x160, SEEK_SET) == 0 && fwrite(d, 1, sizeof d, f) == sizeof d;
    }
    return fclose(f) == 0 && ok;
}
// Whether the hack's copy is there and made from its dump as it is now (its size and time).
inline bool HackCopyFresh(const Launcher::Game& g)
{
    const std::vector<std::string> src = ReadLines(g.folder + "/hack-source.txt");
    return IsFile(HackCopy(g)) && src.size() >= 2 && !src[0].empty() && src[0] == FileStamp(g.rom);
}
// The copy made (or made again): progress(done, total) in bytes as it goes; why, when it could not be.
inline bool MakeHackCopy(const Launcher::Game& g, const std::function<void(uint64_t, uint64_t)>& progress, std::string& why)
{
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::create_directories(W(g.folder), ec);
    const std::string stamp = FileStamp(g.rom);
    const uintmax_t size = fs::file_size(W(g.rom), ec);
    if (stamp.empty() || ec) { why = "COULDN'T READ THE DUMP"; return false; }
    // (An older copy goes first: room for one copy is what it needs.)
    fs::remove(W(g.folder + "/hack-source.txt"), ec);
    fs::remove(W(HackCopy(g)), ec);
    const std::string part = HackCopy(g) + ".part";
    const fs::space_info room = fs::space(W(g.folder), ec);
    if (!ec && room.available < size + (64u << 20))
    {
        char gb[16];
        snprintf(gb, sizeof gb, "%.1f", (double)(size + (64u << 20)) / (1024.0 * 1024 * 1024));
        why = std::string("NOT ENOUGH SPACE: ITS COPY NEEDS ") + gb + " GB FREE";
        return false;
    }
    FILE* in = OpenFile(g.rom, "rb");
    FILE* out = in ? OpenFile(part, "wb") : nullptr;
    bool ok = in && out;
    std::vector<unsigned char> buf(8u << 20);
    uint64_t done = 0;
    while (ok)
    {
        const size_t got = fread(buf.data(), 1, buf.size(), in);
        if (got == 0) { ok = !ferror(in); break; }
        ok = fwrite(buf.data(), 1, got, out) == got;
        done += got;
        if (progress) progress(done, size);
    }
    if (in) fclose(in);
    if (out && fclose(out) != 0) ok = false;
    ok = ok && done == size;
    // (Its own marker as a decrypted dump, if the player's lacks it, then the title id.)
    if (ok) MarkDecrypted(part);
    if (ok && !RetitleDump(part, IdOf(g))) { why = "COULDN'T MAKE ITS COPY (IS THE DUMP DECRYPTED?)"; ok = false; }
    else if (!ok) why = "COULDN'T COPY THE DUMP";
    if (ok) fs::rename(W(part), W(HackCopy(g)), ec);
    if (ok && ec) { why = "COULDN'T COPY THE DUMP"; ok = false; }
    if (!ok) { fs::remove(W(part), ec); return false; }
    WriteLines(g.folder + "/hack-source.txt", { stamp, CodePrint(HackCopy(g)), g.rom });
    fprintf(stderr, "[3ds] %s: its copy made in %s, as %s\n", g.name.c_str(), g.folder.c_str(), IdOf(g).c_str());
    return true;
}
// (A hack's game code is current when it was built from the code its copy has now.)
inline bool HackCodeBuilt(const Launcher::Game& g)
{
    const std::vector<std::string> src = ReadLines(g.folder + "/hack-source.txt"), built = ReadLines(g.folder + "/game-code.txt");
    return src.size() >= 2 && !src[1].empty() && !built.empty() && built[0] == src[1];
}
// The fingerprint of what a hack made of mods builds its game code from: the code files in its folder (code.bin,
// code.ips, code.bps, exheader.bin, the .cro and .crs modules, each by its path, size and time) and its game's
// dump's code. Its data alone changed leaves it the same: no new build for that.
inline std::string ModsPrint(const Launcher::Game& g)
{
    namespace fs = std::filesystem;
    std::vector<std::string> lines;
    std::error_code ec;
    for (fs::recursive_directory_iterator it(W(g.rom), ec), end; !ec && it != end; it.increment(ec))
    {
        std::error_code e2;
        if (!it->is_regular_file(e2)) continue;
        std::string n = it->path().filename().u8string();
        for (char& c : n) c = (char)tolower((unsigned char)c);
        std::string up = it->path().parent_path().filename().u8string();
        for (char& c : up) c = (char)tolower((unsigned char)c);
        if (n == "code.bin" || n == ".code.bin" || n == "code.ips" || n == "code.bps" || n == "exheader.bin" || EndsWith(n, ".cro") || EndsWith(n, ".crs") || up == "code_sections")
            lines.push_back(fs::relative(it->path(), W(g.rom), e2).generic_u8string() + " " + FileStamp(it->path().u8string()));
    }
    std::sort(lines.begin(), lines.end());
    lines.push_back("dump " + CodePrint(g.modsDump));
    Sha256 s;
    for (const std::string& l : lines) { s.Add((const unsigned char*)l.data(), l.size()); s.Add((const unsigned char*)"\n", 1); }
    return s.Hex();
}
inline bool Prepared(const Launcher::Game& g)
{
    std::error_code ec;
    if (!std::filesystem::is_regular_file(W(g.folder + "/" + kTitleLib), ec)) return false;
    if (!g.modsDump.empty())
    {
        const std::vector<std::string> built = ReadLines(g.folder + "/game-code.txt");
        return !built.empty() && built[0] == ModsPrint(g);
    }
    return !g.hack || (HackCopyFresh(g) && HackCodeBuilt(g));
}

// Windows and Linux: the dumps (.3ds) in the ROM folders, each its folder 3ds/<title id> in FullDex's folder
// (a ROM hack's, 3ds/<its own title id>).
inline void AddPc(const std::vector<std::string>& romDirs, const std::string& appDir, std::vector<Launcher::Game>& games)
{
    ProgramHere() = HaveProgram(appDir);
    SkipNote().clear(); SkipRank() = 0;
    NewTitlesHere().clear();
    for (const Title& t : kTitles)
    {
        std::error_code ec;
        if (t.since20 && std::filesystem::is_directory(W(ProgramDir(appDir) + "/titles/" + t.id), ec)) NewTitlesHere().insert(t.code);
    }
    for (const std::string& dir : romDirs)
    {
        std::error_code ec;
        for (std::filesystem::directory_iterator it(W(dir), ec), end; !ec && it != end; it.increment(ec))
        {
            if (!it->is_regular_file(ec)) continue;
            std::string path = it->path().u8string();
            Hack hack;
            const Title* t = Check(path, true, &hack);
            if (!t) continue;
            if (!ProgramHere())
            {
#if defined(_WIN32) || (defined(__x86_64__) && !defined(__APPLE__)) || (defined(__APPLE__) && defined(__aarch64__))
                Skip(path, "THE 3DS FOLDER FROM THE FULLDEX DOWNLOAD IS MISSING BESIDE THE PROGRAM", 3);
#endif
                continue;
            }
            if (!ProgramPlays(*t)) { Skip(path, kTooOld, 3); continue; }
            // (One tile a folder: a game's dump found twice is listed once; a hack beside its game is its own.)
            const std::string folder = appDir + "/3ds/" + FolderId(*t, &hack);
            bool dup = false;
            for (const Launcher::Game& o : games) dup |= o.platform == Launcher::N3DS && o.folder == folder;
            if (dup) continue;
            games.push_back(Make(*t, path, folder, &hack));
            if (SaidOnce(path)) fprintf(stderr, "[3ds] %s: %s\n", games.back().name.c_str(), path.c_str());
        }
    }
    // (ROM hacks made of mods: folders beside the dumps, each played over its game's dump found above.)
    for (const std::string& dir : romDirs)
    {
        std::error_code ec;
        for (std::filesystem::directory_iterator it(W(dir), ec), end; !ec && it != end; it.increment(ec))
        {
            std::error_code e2;
            if (!it->is_directory(e2)) continue;
            const std::string path = it->path().u8string();
            const Title* t = ModsHackOf(path);
            if (!t || !ProgramHere() || !ProgramPlays(*t)) continue;
            std::string dump;
            for (const Launcher::Game& o : games)
                if (o.platform == Launcher::N3DS && !o.hack && o.code == t->code) { dump = o.rom; break; }
            if (dump.empty()) { Skip(path, "A 3DS ROM HACK FOLDER: PUT YOUR OWN DUMP OF ITS GAME IN YOUR ROMS FOLDER TOO", 2); continue; }
            Hack hack;
            hack.name = ModsHackName(path);
            hack.id = std::string(t->id) + "-" + Slug(path.substr(path.find_last_of("/\\") + 1));
            const std::string folder = appDir + "/3ds/" + hack.id;
            bool dup = false;
            for (const Launcher::Game& o : games) dup |= o.platform == Launcher::N3DS && o.folder == folder;
            if (dup) continue;
            Launcher::Game g = Make(*t, path, folder, &hack);
            g.modsDump = dump;
            games.push_back(g);
            fprintf(stderr, "[3ds] %s: %s over %s\n", g.name.c_str(), path.c_str(), dump.c_str());
        }
    }
}

// The program's add-on (tools/pc/usum-addon: Ultra Sun and Ultra Moon's battle buttons and X menu, X and Y's X
// menu, for one screen): Windows's SDL2.dll in front of the program's own (SDL2_real.dll), Linux's usumfix.so, which
// Play loads in front of the program's libraries. Every build of it holds the name of the file that turns it off,
// which no other file does: an SDL2.dll that is SDL itself, or anything else, is never taken for it.
#ifdef _WIN32
inline const char* kAddon = "SDL2.dll";
#else
inline const char* kAddon = "usumfix.so";
#endif
inline bool IsAddon(const std::filesystem::path& p)
{
    std::ifstream f(p, std::ios::binary);
    if (!f) return false;
    const std::string bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    return bytes.find("usumfix_off.txt") != std::string::npos;
}

// The game's folder made (a copy of the program, when it has none yet) and told where the dump is.
inline bool MakeFolder(const std::string& appDir, const Launcher::Game& g)
{
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::create_directories(W(g.folder), ec);
    if (ec)
    {
        fprintf(stderr, "[3ds] cannot make %s: %d %s\n", g.folder.c_str(), ec.value(), ec.message().c_str());
        return false;
    }
    const fs::path from = W(ProgramDir(appDir)), to = W(g.folder);
    // An executable alone is not a complete kit. Retry missing tools after an interrupted
    // copy or extraction, while preserving existing settings and prepared game files.
    // A prepared game still works without the master kit, as before.
    if (fs::is_directory(from, ec) || !fs::is_regular_file(W(Exe(g.folder)), ec))
    {
        if (!RuntimeKit::CopyMissing(from, to, ec))
        {
            fprintf(stderr, "[3ds] copying the program to %s from %s: %d %s\n",
                    g.folder.c_str(), ProgramDir(appDir).c_str(), ec.value(), ec.message().c_str());
            return false;
        }
        // (Ultra Sun and Ultra Moon's add-on, tools/pc/usum-addon: the kit's SDL2.dll goes in front of the
        // program's own, which the kit has as SDL2_real.dll. CopyMissing never replaces a file, so a folder
        // made before the kit had the add-on still has the program's own SDL2.dll: the add-on goes in front
        // of it now. A folder whose SDL2.dll is anything else, such as an add-on put in by hand, keeps it.)
        if (RuntimeKit::SameBytes(from / "SDL2_real.dll", to / "SDL2.dll") && fs::is_regular_file(from / "SDL2.dll", ec)
            && fs::is_regular_file(to / "SDL2_real.dll", ec))
        {
            if (!RuntimeKit::ReplaceWith(from / "SDL2.dll", to / "SDL2.dll", ec))
                fprintf(stderr, "[3ds] the add-on's SDL2.dll to %s: %s\n", g.folder.c_str(), ec.message().c_str());
        }
        ec.clear();
        // (The add-on kept as the kit has it: CopyMissing never replaces a file, so a folder would keep the add-on
        // of the FullDex that made it, and miss what a newer one does, such as X and Y's X menu. Only an add-on
        // is replaced, by an add-on: a file of another kind put in its place is kept.)
        if (IsAddon(from / kAddon) && IsAddon(to / kAddon) && !RuntimeKit::SameBytes(from / kAddon, to / kAddon)
            && !RuntimeKit::ReplaceWith(from / kAddon, to / kAddon, ec))
            fprintf(stderr, "[3ds] the add-on (%s) to %s: %s\n", kAddon, g.folder.c_str(), ec.message().c_str());
        ec.clear();
        // (Each game's options kept as the kit has them, titles/<title id>/profile.toml: the program's own
        // list of what can be changed, never the player's choices, which are in data/settings.toml. A
        // folder made before a FullDex that added an option (OUTLINES for X, Y, Ultra Sun and Ultra Moon)
        // kept the older list, CopyMissing never replacing a file, and the option never showed.)
        for (fs::directory_iterator it(from / "titles", ec), end; !ec && it != end; it.increment(ec))
        {
            std::error_code e2;
            const fs::path kit = it->path() / "profile.toml", mine = to / "titles" / it->path().filename() / "profile.toml";
            if (fs::is_regular_file(kit, e2) && fs::is_regular_file(mine, e2) && !RuntimeKit::SameBytes(kit, mine)
                && !RuntimeKit::ReplaceWith(kit, mine, e2))
                fprintf(stderr, "[3ds] the game's options (%s) to %s: %s\n", it->path().filename().u8string().c_str(), g.folder.c_str(), e2.message().c_str());
        }
        ec.clear();
    }
#if defined(__APPLE__) && TARGET_OS_OSX
    // (macOS: the copied program, its libraries and the compiler keep the download's quarantine mark,
    // and macOS would refuse to run them from here; taken off the game's own folder only)
    removexattr(g.folder.c_str(), "com.apple.quarantine", XATTR_NOFOLLOW);
    for (fs::recursive_directory_iterator it(W(g.folder), ec), end; !ec && it != end; it.increment(ec))
        removexattr(it->path().c_str(), "com.apple.quarantine", XATTR_NOFOLLOW);
    ec.clear();
#endif
#ifdef _WIN32
    FILE* f = _wfopen(W(g.folder + "/rom.txt").c_str(), L"wb");
#else
    FILE* f = fopen((g.folder + "/rom.txt").c_str(), "wb");
#endif
    if (!f) { fprintf(stderr, "[3ds] cannot write %s/rom.txt\n", g.folder.c_str()); return false; }
    fprintf(f, "%s\n", PlayRom(g).c_str());
    fclose(f);
    // (A ROM hack made of mods: mods.txt names its folder, which the program reads over the dump; none for the others.)
    {
        std::error_code e2;
        if (!g.modsDump.empty()) WriteLines(g.folder + "/mods.txt", { g.rom });
        else std::filesystem::remove(W(g.folder + "/mods.txt"), e2);
    }
    // (The game's program checks the dump's "no encryption" marker, and some decrypted dumps lack
    // it: set it here, when the game is about to be made or played, never during the list's scan.
    // A ROM hack's copy has it already: the player's own dump of a hack is not written to.)
    if (!g.modsDump.empty()) MarkDecrypted(g.modsDump);
    else if (!g.hack) MarkDecrypted(g.rom);
    return true;
}

// Making the game's code: one at a time, on a thread of its own, the launcher showing how it goes.
// (A thread let go of when the program ends, still making a game's code or long finished: a joinable
// std::thread destroyed at exit ends the program with "terminate called", a crash on quitting.)
struct LooseThread : std::thread
{
    using std::thread::thread;
    // (the move written out: "using std::thread::operator=" also brings in a copy that libc++ (macOS)
    // keeps private, which will not compile there)
    LooseThread& operator=(std::thread&& t) noexcept { std::thread::operator=(std::move(t)); return *this; }
    ~LooseThread() { if (joinable()) detach(); }
};
struct Prep
{
    std::mutex m;
    LooseThread th;
    std::atomic<bool> running { false };
    bool finished = false, failed = false, told = true;
    int done = 0, total = 0;
    std::chrono::steady_clock::time_point started{}, counted{}; // (counted: when this step's count began)
    std::string code, name, step, error;
};
// A preparation worker may still run during exit. Its mutex and strings must
// outlive static teardown too: destroying Prep while the worker still uses it
// is a use-after-free. One process-lifetime instance keeps quitting non-blocking.
inline Prep& P() { static Prep* const p = new Prep; return *p; }

inline void StartPrepare(const std::string& appDir, const Launcher::Game& g)
{
    Prep& p = P();
    if (p.running) return;
    if (p.th.joinable()) p.th.join();
    {
        std::lock_guard<std::mutex> l(p.m);
        p.finished = p.failed = false;
        p.told = false;
        p.done = p.total = 0;
        p.counted = {};
        p.code = g.code;
        p.name = g.name;
        p.step = "GETTING READY";
        p.error.clear();
        p.started = std::chrono::steady_clock::now();
    }
    p.running = true;
    p.th = std::thread([appDir, g]() {
        Prep& p = P();
        auto fail = [&](const std::string& why) {
            std::lock_guard<std::mutex> l(p.m);
            p.failed = true;
            p.error = why;
        };
        auto take = [&](const std::string& l) {
            fprintf(stderr, "[3ds] prepare: %s\n", l.c_str());
            std::lock_guard<std::mutex> lk(p.m);
            int a = 0, b = 0;
            if (l.rfind("progress ", 0) == 0 && sscanf(l.c_str() + 9, "%d %d", &a, &b) == 2)
            {
                if (!p.counted.time_since_epoch().count()) p.counted = std::chrono::steady_clock::now();
                p.done = a; p.total = b;
            }
            else if (l.rfind("step ", 0) == 0)
            {
                const std::string s = l.substr(5);
                p.counted = {}; // (a new step: its own count)
                p.step = s == "unpack-compiler" ? "UNPACKING THE COMPILER" : s == "translate" ? "TRANSLATING THE GAME'S CODE"
                       : s == "compile" ? "BUILDING THE GAME'S CODE" : s == "shaders" ? "FINDING THE SHADERS"
                       : s == "compile-shaders" ? "PREPARING THE SHADERS" : s == "finish" ? "FINISHING" : "WORKING";
            }
            else if (l.rfind("error ", 0) == 0) { p.failed = true; p.error = l.substr(6); }
        };
        // (A ROM hack: its copy first, made again when its dump changed (a new version); its game's code is
        // built again only when the code in it changed, so a hack whose data alone changed is ready at once.)
        std::string copyFailed;
        bool built = false;
        if (g.hack && !g.modsDump.empty())
        {
            // (Made of mods: its code built again only when its code files changed.)
            built = Prepared(g);
            if (!built)
            {
                std::error_code ec;
                for (const char* name : { kTitleLib, "game-code.txt", "title.hints", "title.mods" }) std::filesystem::remove(W(g.folder + "/" + name), ec);
            }
        }
        else if (g.hack)
        {
            if (!HackCopyFresh(g))
            {
                {
                    std::lock_guard<std::mutex> l(p.m);
                    p.step = "COPYING THE DUMP";
                }
                MakeHackCopy(g, [&](uint64_t a, uint64_t b) {
                    std::lock_guard<std::mutex> l(p.m);
                    p.done = (int)(a >> 20);
                    p.total = (int)(b >> 20);
                }, copyFailed);
                std::lock_guard<std::mutex> l(p.m);
                p.done = p.total = 0;
            }
            built = copyFailed.empty() && Prepared(g);
            if (copyFailed.empty() && !built)
            {
                // (Code built from an older version is not kept: nothing can start the game with it.)
                std::error_code ec;
                std::filesystem::remove(W(g.folder + "/" + kTitleLib), ec);
                std::filesystem::remove(W(g.folder + "/game-code.txt"), ec);
                std::filesystem::remove(W(g.folder + "/title.hints"), ec);
            }
        }
        if (!copyFailed.empty()) fail(copyFailed);
        else if (built) fprintf(stderr, "[3ds] prepare: %s: its game code is already built from this code\n", g.name.c_str());
        else if (!MakeFolder(appDir, g)) fail("COULDN'T MAKE ITS FOLDER");
#ifndef _WIN32
        else
        {
            // (Linux: its output read line by line, as on Windows.)
            int fd[2];
            if (pipe(fd) != 0) fail("COULDN'T START IT");
            else
            {
                const std::string exe = Exe(g.folder), rom = PlayRom(g), dir = g.folder;
                const pid_t pid = fork();
                if (pid == 0)
                {
                    dup2(fd[1], 1);
                    dup2(fd[1], 2);
                    close(fd[0]);
                    close(fd[1]);
                    if (chdir(dir.c_str()) != 0) _exit(127);
                    execl(exe.c_str(), exe.c_str(), "--prepare", rom.c_str(), (char*)nullptr);
                    _exit(127);
                }
                close(fd[1]);
                if (pid < 0) { close(fd[0]); fail("COULDN'T START IT"); }
                else
                {
                    std::string line;
                    char buf[512];
                    ssize_t got;
                    for (;;)
                    {
                        got = read(fd[0], buf, sizeof buf);
                        if (got < 0 && errno == EINTR) continue;
                        if (got <= 0) break;
                        for (ssize_t i = 0; i < got; i++)
                        {
                            if (buf[i] == '\n') { if (!line.empty() && line.back() == '\r') line.pop_back(); take(line); line.clear(); }
                            else line += buf[i];
                        }
                    }
                    if (got < 0) fail("COULDN'T READ ITS PREPARATION OUTPUT");
                    if (!line.empty()) take(line);
                    close(fd[0]);
                    int st = 0;
                    pid_t waited;
                    do { waited = waitpid(pid, &st, 0); } while (waited < 0 && errno == EINTR);
                    if (waited != pid && !p.failed) fail("COULDN'T CHECK ITS PREPARATION RESULT");
                    else if (waited == pid && !(WIFEXITED(st) && WEXITSTATUS(st) == 0) && !p.failed) fail("IT STOPPED (SEE data/prepare.log IN ITS FOLDER)");
                }
            }
        }
#else
        else
        {
            SECURITY_ATTRIBUTES sa { sizeof sa, nullptr, TRUE };
            HANDLE rd = nullptr, wr = nullptr;
            CreatePipe(&rd, &wr, &sa, 0);
            SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
            STARTUPINFOW si {};
            si.cb = sizeof si;
            si.dwFlags = STARTF_USESTDHANDLES;
            si.hStdOutput = wr;
            si.hStdError = wr;
            si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
            PROCESS_INFORMATION pi {};
            std::wstring cmd = L"\"" + W(Exe(g.folder)) + L"\" --prepare \"" + W(PlayRom(g)) + L"\"";
            const BOOL ok = CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, W(g.folder).c_str(), &si, &pi);
            CloseHandle(wr);
            if (!ok) fail("COULDN'T START IT");
            else
            {
                std::string line;
                char buf[512];
                DWORD got = 0;
                while (ReadFile(rd, buf, sizeof buf, &got, nullptr) && got > 0)
                    for (DWORD i = 0; i < got; i++)
                    {
                        if (buf[i] == '\n') { if (!line.empty() && line.back() == '\r') line.pop_back(); take(line); line.clear(); }
                        else line += buf[i];
                    }
                if (!line.empty()) take(line);
                WaitForSingleObject(pi.hProcess, INFINITE);
                DWORD code = 1;
                GetExitCodeProcess(pi.hProcess, &code);
                CloseHandle(pi.hProcess);
                CloseHandle(pi.hThread);
                if (code != 0 && !p.failed) fail("IT STOPPED (SEE data\\prepare.log IN ITS FOLDER)");
            }
            CloseHandle(rd);
        }
#endif
        bool ok;
        {
            std::lock_guard<std::mutex> l(p.m);
            ok = !p.failed;
        }
        // (A hack's code built: from the code its copy has now.)
        if (ok && g.hack && !built && !g.modsDump.empty())
        {
            std::error_code ec;
            if (std::filesystem::is_regular_file(W(g.folder + "/" + kTitleLib), ec)) WriteLines(g.folder + "/game-code.txt", { ModsPrint(g) });
        }
        else if (ok && g.hack && !built)
        {
            const std::vector<std::string> src = ReadLines(g.folder + "/hack-source.txt");
            std::error_code ec;
            if (src.size() >= 2 && std::filesystem::is_regular_file(W(g.folder + "/" + kTitleLib), ec)) WriteLines(g.folder + "/game-code.txt", { src[1] });
        }
        {
            std::lock_guard<std::mutex> l(p.m);
            p.finished = true;
        }
        p.running = false;
    });
}

#ifdef _WIN32
#include "n3ds_setup.h" // (Put On My Switch, Put On My Phone)
#elif defined(FULLDEX_NATIVE_PC_LINUX)
#include "native_pc_linux.h" // (Put On This PC on Linux)
#elif defined(FULLDEX_NATIVE_PC_MAC)
#include "native_pc_mac.h" // (Put On This Mac)
#endif

// What the launcher says about it: while it is being made, and once, when it ends. "" otherwise.
inline std::string Status()
{
    Prep& p = P();
    std::lock_guard<std::mutex> l(p.m);
    if (p.told) return "";
    std::string name = Launcher::TitleCase(p.name);
    for (char& c : name) c = (char)toupper((unsigned char)c);
    if (!p.finished)
    {
        std::string s = "PREPARING " + name + " (ONE TIME, 5 TO 15 MINUTES): " + p.step;
        if (p.total > 0) s += " " + std::to_string(p.done * 100 / p.total) + "%";
        return s;
    }
    p.told = true;
    return p.failed ? "COULDN'T PREPARE " + name + ": " + p.error : name + " IS READY: CHOOSE IT TO PLAY";
}
inline bool Preparing(const std::string& code) { Prep& p = P(); std::lock_guard<std::mutex> l(p.m); return p.running && p.code == code; }
inline bool Busy() { Prep& p = P(); std::lock_guard<std::mutex> l(p.m); return !p.told; }
// (The launcher's preparation card: the whole state at once, without ending it.)
struct StatusInfo
{
    bool active = false, running = false, finished = false, failed = false;
    int done = 0, total = 0;
    long long elapsed = 0; // seconds since it started
    long long counting = -1; // seconds since this step's count began (-1: no count yet)
    std::string name, step, error;
};
inline StatusInfo Peek()
{
    Prep& p = P();
    std::lock_guard<std::mutex> l(p.m);
    StatusInfo s;
    s.active = !p.told;
    s.running = p.running;
    s.finished = p.finished;
    s.failed = p.failed;
    s.done = p.done;
    s.total = p.total;
    s.name = p.name;
    s.step = p.step;
    s.error = p.error;
    if (p.started.time_since_epoch().count())
        s.elapsed = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - p.started).count();
    if (p.counted.time_since_epoch().count())
        s.counting = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - p.counted).count();
    return s;
}
inline void Ack() { Prep& p = P(); std::lock_guard<std::mutex> l(p.m); p.told = true; }

#ifndef _WIN32
// (Linux) LD_PRELOAD for the game's program: the add-on in its folder first, in front of any others already asked
// for (such as Steam's overlay), which it leaves as they were; empty when there is no add-on. (A space or a colon
// would split the list, so a folder with one in its path, such as a card's whose name has a space, gives the add-on
// as ./usumfix.so: the program starts in its folder.)
inline std::string AddonPreload(const std::string& folder, const char* existing)
{
    std::string addon = folder + "/" + kAddon;
    std::error_code ec;
    if (!std::filesystem::is_regular_file(addon, ec)) return "";
    if (addon.find_first_of(" :") != std::string::npos) addon = std::string("./") + kAddon;
    return existing && *existing ? addon + ":" + existing : addon;
}
// The environment with name set to value (in place of any it had), for execve.
inline std::vector<std::string> EnvWith(const std::string& name, const std::string& value)
{
    std::vector<std::string> env;
    for (char** e = environ; e && *e; e++)
        if (std::strncmp(*e, name.c_str(), name.size()) != 0 || (*e)[name.size()] != '=') env.emplace_back(*e);
    env.push_back(name + "=" + value);
    return env;
}
#endif

// Plays it (its window, until it quits); "Restart game" (exit code 3) starts it again.
inline int Play(const std::string& appDir, const Launcher::Game& g)
{
    // (A ROM hack plays only from its copy, with the code built from it: never code of another version.)
    if (g.hack && !Prepared(g)) { fprintf(stderr, "[3ds] %s: not prepared from its dump as it is now\n", g.name.c_str()); return -1; }
    if (!MakeFolder(appDir, g)) return -1; // (rom.txt says where the dump is now)
#ifndef _WIN32
    for (;;)
    {
        const std::string exe = Exe(g.folder), dir = g.folder;
        const auto runtimeLog = RuntimeDiagnostics::Before(g.folder);
        // (The add-on in front of the program's libraries: the environment made here, as the child of a fork may
        // only exec.)
        const std::string preload = AddonPreload(dir, getenv("LD_PRELOAD"));
        const std::vector<std::string> env = preload.empty() ? std::vector<std::string>() : EnvWith("LD_PRELOAD", preload);
        std::vector<char*> envp;
        for (const std::string& e : env) envp.push_back(const_cast<char*>(e.c_str()));
        envp.push_back(nullptr);
        const pid_t pid = fork();
        if (pid == 0)
        {
            if (chdir(dir.c_str()) != 0) _exit(127);
            if (!preload.empty()) execle(exe.c_str(), exe.c_str(), (char*)nullptr, envp.data());
            else execl(exe.c_str(), exe.c_str(), (char*)nullptr);
            _exit(127);
        }
        if (pid < 0) return -1;
        int st = 0;
        waitpid(pid, &st, 0);
        RuntimeDiagnostics::AppendChanged(g.folder, runtimeLog);
        const int code = WIFEXITED(st) ? WEXITSTATUS(st) : -1;
        fprintf(stderr, "[3ds] %s ended (%d)\n", g.name.c_str(), code);
        if (code != 3) return code;
    }
#else
    for (;;)
    {
        const auto runtimeLog = RuntimeDiagnostics::Before(g.folder);
        DWORD code = 0;
        if (!WindowsRuntimeLog::Run(W(Exe(g.folder)), W(g.folder), code)) return -1;
        RuntimeDiagnostics::AppendChanged(g.folder, runtimeLog);
        fprintf(stderr, "[3ds] %s ended (%lu)\n", g.name.c_str(), (unsigned long)code);
        if (code != 3) return (int)code;
    }
#endif
}
#endif
}
