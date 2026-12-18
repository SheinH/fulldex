// The games: finding the player's ROMs, telling which game each one is, and putting the
// widescreen patch on it as it starts. Nothing of the games comes with the program: it holds
// only this project's patches (our own code, tools/hookpatch.py) and the checks that make sure
// a ROM has what they need.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <dirent.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#endif

#include <SDL.h>
#include <mgba-util/crc32.h>
#include "hack_names.h"
#include <mgba-util/sha1.h>

#include "patches.h" // made at build time (tools/embed_patches.py): kWidePatches
// ROM hacks as UPS, BPS and xdelta patches too (Fulldex's romhacks.h, when this is built into it);
// on its own, IPS patches only.
#if __has_include("romhacks.h")
#include "romhacks.h"
#define GBAW_ROMHACKS 1
#endif

namespace gbaw
{

namespace Games
{

inline std::string Lower(std::string s)
{
    for (char& c : s) c = (char)tolower((unsigned char)c);
    return s;
}
inline bool EndsWith(const std::string& s, const char* end)
{
    const size_t n = strlen(end);
    return s.size() >= n && Lower(s.substr(s.size() - n)) == end;
}
inline bool Exists(const std::string& path)
{
    if (SDL_RWops* f = SDL_RWFromFile(path.c_str(), "rb"))
    {
        SDL_RWclose(f);
        return true;
    }
    return false;
}
inline void MakeDir(const std::string& path)
{
#ifdef _WIN32
    _mkdir(path.c_str());
#else
    mkdir(path.c_str(), 0755);
#endif
}
// (Through SDL, which takes UTF-8 names on every platform.)
inline bool ReadFile(const std::string& path, std::vector<uint8_t>& out, size_t limit = 64 << 20)
{
    SDL_RWops* f = SDL_RWFromFile(path.c_str(), "rb");
    if (!f) return false;
    const Sint64 size = SDL_RWsize(f);
    bool ok = size >= 0 && (size_t)size <= limit;
    if (ok)
    {
        out.resize((size_t)size);
        ok = size == 0 || SDL_RWread(f, out.data(), 1, (size_t)size) == (size_t)size;
    }
    SDL_RWclose(f);
    return ok;
}
inline bool WriteFile(const std::string& path, const std::vector<uint8_t>& data)
{
    SDL_RWops* f = SDL_RWFromFile(path.c_str(), "wb");
    if (!f) return false;
    const bool ok = data.empty() || SDL_RWwrite(f, data.data(), 1, data.size()) == data.size();
    return SDL_RWclose(f) == 0 && ok;
}
inline std::string Sha1(const std::vector<uint8_t>& data)
{
    uint8_t d[20];
    sha1Buffer(data.data(), data.size(), d);
    char hex[41];
    for (int i = 0; i < 20; i++) snprintf(hex + 2 * i, 3, "%02x", d[i]);
    return hex;
}

// An IPS patch onto data (strictly: false if it is cut short or not an IPS patch).
// IPS32: the same with 4-byte offsets ("IPS32" ... "EEOF"), for patches placed past 16 MB in a
// 32 MB hack that has no free space below (Inclement Emerald, Monomyth).
inline bool ApplyIps32(std::vector<uint8_t>& rom, const uint8_t* p, size_t n)
{
    size_t i = 5;
    while (i + 4 <= n)
    {
        if (!memcmp(p + i, "EEOF", 4) && i + 4 == n) return true;
        const size_t off = (size_t)p[i] << 24 | (size_t)p[i + 1] << 16 | (size_t)p[i + 2] << 8 | p[i + 3];
        i += 4;
        if (i + 2 > n) return false;
        size_t len = (size_t)(p[i] << 8 | p[i + 1]);
        i += 2;
        if (len)
        {
            if (i + len > n || off + len > (64u << 20)) return false;
            if (off + len > rom.size()) rom.resize(off + len, 0);
            memcpy(rom.data() + off, p + i, len);
            i += len;
        }
        else
        {
            if (i + 3 > n) return false;
            len = (size_t)(p[i] << 8 | p[i + 1]);
            if (off + len > (64u << 20)) return false;
            if (off + len > rom.size()) rom.resize(off + len, 0);
            memset(rom.data() + off, p[i + 2], len);
            i += 3;
        }
    }
    return false;
}
inline bool ApplyIps(std::vector<uint8_t>& rom, const uint8_t* p, size_t n)
{
    if (n >= 9 && !memcmp(p, "IPS32", 5)) return ApplyIps32(rom, p, n);
    if (n < 8 || memcmp(p, "PATCH", 5)) return false;
    size_t i = 5;
    while (i + 3 <= n)
    {
        if (!memcmp(p + i, "EOF", 3) && (i + 3 == n || i + 6 == n))
        {
            if (i + 6 == n) rom.resize((size_t)(p[i + 3] << 16 | p[i + 4] << 8 | p[i + 5])); // (Lunar IPS: cut to this size)
            return true;
        }
        const size_t off = (size_t)(p[i] << 16 | p[i + 1] << 8 | p[i + 2]);
        i += 3;
        if (i + 2 > n) return false;
        size_t len = (size_t)(p[i] << 8 | p[i + 1]);
        i += 2;
        if (len)
        {
            if (i + len > n) return false;
            if (off + len > rom.size()) rom.resize(off + len, 0);
            memcpy(rom.data() + off, p + i, len);
            i += len;
        }
        else
        {
            if (i + 3 > n) return false;
            len = (size_t)(p[i] << 8 | p[i + 1]);
            if (off + len > rom.size()) rom.resize(off + len, 0);
            memset(rom.data() + off, p[i + 2], len);
            i += 3;
        }
    }
    return false;
}

// A hack's patch (IPS, or UPS, BPS and xdelta with romhacks.h) onto the ROM it is for.
inline bool ApplyPatch(std::vector<uint8_t>& rom, const std::vector<uint8_t>& p, std::string* error = nullptr)
{
#ifdef GBAW_ROMHACKS
    if (RomHacks::FormatOf(p.data(), p.size()) != RomHacks::Format::Ips)
    {
        RomHacks::MemReader r(rom);
        RomHacks::MemWriter w;
        std::string e;
        if (!RomHacks::Apply(p, r, w, e))
        {
            if (error) *error = e;
            return false;
        }
        rom.swap(w.data);
        return true;
    }
#endif
    if (!ApplyIps(rom, p.data(), p.size()))
    {
        if (error) *error = "THE IPS PATCH IS DAMAGED";
        return false;
    }
    return true;
}
inline bool FormatIsIps(const std::vector<uint8_t>& p) { return p.size() >= 5 && (!memcmp(p.data(), "PATCH", 5) || !memcmp(p.data(), "IPS32", 5)); }
inline bool IsPatchFile(const std::string& n)
{
#ifdef GBAW_ROMHACKS
    return RomHacks::IsPatchName(n);
#else
    return EndsWith(n, ".ips");
#endif
}

// A patch that can be put on a ROM by how it fits: one with a .safety list to check. The Game Boy
// games' wide patches have none (each is for one cartridge, chosen by its SHA-1 in gb_wide.h), and
// an empty list "fits" anything: from 1.9.2 a GBA hack that fitted none of the GBA patches took
// gold-wide.ips (Gold's box art, then a white screen). A GBA ROM never takes a Game Boy patch.
inline bool PatchCanFit(const WidePatch& patch)
{
    for (const char* s = patch.safety; s && *s; s++)
        if (*s != ' ' && *s != '\n' && *s != '\r' && *s != '\t') return true;
    return false;
}

// Whether a ROM has everything a widescreen patch needs (its .safety list): the functions it
// replaces and the tables it reads exactly as in the original game, the functions it calls
// still there, and its space free. If not, `why` says what is in the way.
inline bool PatchFits(const std::vector<uint8_t>& rom, const WidePatch& patch, std::string& why)
{
    const char* s = patch.safety;
    while (*s)
    {
        const char* end = strchr(s, '\n');
        const std::string line(s, end ? end - s : strlen(s));
        s = end ? end + 1 : s + line.size();
        char kind[8] = {}, name[96] = {};
        unsigned off = 0, size = 0, crc = 0;
        const int got = sscanf(line.c_str(), "%7s %x %x %x %95s", kind, &off, &size, &crc, name);
        if (got < 3) continue;
        if (!strcmp(kind, "free"))
        {
            // (Past the end of a smaller ROM (Japanese Ruby and Sapphire are 8 MB) is free too:
            // the patch makes the ROM longer.)
            for (unsigned i = 0; i < size && off + i < rom.size(); i++)
                if (rom[off + i] != 0xFF)
                {
                    why = "ITS FREE SPACE IS IN USE";
                    return false;
                }
        }
        else if ((size_t)off + size > rom.size())
        {
            why = "TOO SMALL";
            return false;
        }
        else if (got >= 4 && doCrc32(rom.data() + off, size) != crc)
        {
            why = std::string("IT CHANGES ") + name;
            return false;
        }
    }
    return true;
}

// How nearly a patch fits a ROM it doesn't fit exactly: the number of its "same" lines (the code it
// hooks, written over) that match, or -1 when something it can't do without is in the way (its
// free space used, a function it calls changed, the ROM too small). A hack made from another
// copy of its game (Monomyth put on an Emerald other than the clean US one: its patch copies much
// of that Emerald) differs in a few of those places only, and plays as the build the patch is for;
// another version of the hack (its code moved) matches none of them.
inline int PatchNearFit(const std::vector<uint8_t>& rom, const WidePatch& patch, int& total)
{
    int same = 0;
    total = 0;
    const char* s = patch.safety;
    while (*s)
    {
        const char* end = strchr(s, '\n');
        const std::string line(s, end ? end - s : strlen(s));
        s = end ? end + 1 : s + line.size();
        char kind[8] = {}, name[96] = {};
        unsigned off = 0, size = 0, crc = 0;
        const int got = sscanf(line.c_str(), "%7s %x %x %x %95s", kind, &off, &size, &crc, name);
        if (got < 3) continue;
        if (!strcmp(kind, "free"))
        {
            for (unsigned i = 0; i < size && off + i < rom.size(); i++)
                if (rom[off + i] != 0xFF) return -1;
        }
        else if ((size_t)off + size > rom.size())
            return -1;
        else if (got >= 4)
        {
            const bool ok = doCrc32(rom.data() + off, size) == crc;
            if (!strcmp(kind, "same"))
            {
                total++;
                same += ok;
            }
            else if (!ok)
                return -1;
        }
    }
    return same;
}

// Why a hack can't take its game's widescreen patch even when tried anyway, or "" if it can be
// tried: the patch's code calls the game's own functions where they are in the original (its
// .safety list's call lines), and is written into space left free (its free lines). A hack
// that moved those functions (one rebuilt from the decompilation, as Emerald Legacy is) or put
// something of its own in that space would have its code or data overwritten, or the patch
// would call into the middle of something else: Emerald Legacy froze after the professor's
// introduction, its sound stuck (#163). A hack that only changed functions the patch replaces
// (its same lines) is still tried.
inline std::string PatchCantTry(const std::vector<uint8_t>& rom, const WidePatch& patch)
{
    const char* s = patch.safety;
    while (*s)
    {
        const char* end = strchr(s, '\n');
        const std::string line(s, end ? end - s : strlen(s));
        s = end ? end + 1 : s + line.size();
        char kind[8] = {};
        unsigned off = 0, size = 0, crc = 0;
        const int got = sscanf(line.c_str(), "%7s %x %x %x", kind, &off, &size, &crc);
        if (got < 3) continue;
        if (!strcmp(kind, "free"))
        {
            for (unsigned i = 0; i < size && off + i < rom.size(); i++)
                if (rom[off + i] != 0xFF) return "ITS FREE SPACE IS IN USE";
        }
        else if (!strcmp(kind, "call") && got >= 4 &&
                 ((size_t)off + size > rom.size() || doCrc32(rom.data() + off, size) != crc))
            return "ITS CODE IS ARRANGED DIFFERENTLY";
    }
    return "";
}

// The games this program knows by their exact ROM.
struct Known
{
    const char* sha1;
    const char* key;  // the save's name, and what --game takes
    const char* name; // as the list shows it
    const char* patch;
    uint32_t colour;
    const char* art; // its picture, art/<art>.jpg, "" for none yet
};
inline const std::vector<Known>& KnownGames()
{
    static const std::vector<Known> k = {
        { "f3ae088181bf583e55daf962a92bb46f4f1d07b7", "emerald", "POKEMON EMERALD", "emerald", 0xFF1E8C55, "emerald" },
        { "3b6c51d8fb6b513bdd01b7bda3ed8965bc985d58", "ultraviolet", "POKEMON ULTRA VIOLET", "firered", 0xFF6A3FC0, "ultraviolet" },
        // (FireRed 1.0 and 1.1 share a save, as do LeafGreen's: the same game either way.)
        { "41cb23d8dccc8ebd7c649cd8fbb58eeace6e2fdc", "firered", "POKEMON FIRERED", "firered", 0xFFC8382A, "firered" },
        { "dd5945db9b930750cb39d00c84da8571feebf417", "firered", "POKEMON FIRERED", "firered11", 0xFFC8382A, "firered" },
        { "574fa542ffebb14be69902d1d36f1ec0a4afd71e", "leafgreen", "POKEMON LEAFGREEN", "leafgreen", 0xFF4FA83A, "leafgreen" },
        { "7862c67bdecbe21d1d69ce082ce34327e1c6ed5e", "leafgreen", "POKEMON LEAFGREEN", "leafgreen11", 0xFF4FA83A, "leafgreen" },
        // (English Ruby and Sapphire, US and Europe: versions 1.2, 1.1 and 1.0 share a save.)
        { "5b64eacf892920518db4ec664e62a086dd5f5bc8", "ruby", "POKEMON RUBY", "ruby", 0xFFB8202E, "ruby" },
        { "89b45fb172e6b55d51fc0e61989775187f6fe63c", "sapphire", "POKEMON SAPPHIRE", "sapphire", 0xFF2452B0, "sapphire" },
        { "610b96a9c9a7d03d2bafb655e7560ccff1a6d894", "ruby", "POKEMON RUBY", "ruby11", 0xFFB8202E, "ruby" },
        { "4722efb8cd45772ca32555b98fd3b9719f8e60a9", "sapphire", "POKEMON SAPPHIRE", "sapphire11", 0xFF2452B0, "sapphire" },
        { "f28b6ffc97847e94a6c21a63cacf633ee5c8df1e", "ruby", "POKEMON RUBY", "ruby10", 0xFFB8202E, "ruby" },
        { "3ccbbd45f8553c36463f13b938e833f652b793e4", "sapphire", "POKEMON SAPPHIRE", "sapphire10", 0xFF2452B0, "sapphire" },
        // (German Ruby and Sapphire, version 1.1: their own saves, as a German save isn't an English one.)
        { "424740be1fc67a5ddb954794443646e6aeee2c1b", "rubyde", "POKEMON RUBIN", "rubyde", 0xFFB8202E, "ruby" },
        { "7e6e034f9cdca6d2c4a270fdb50a94def5883d17", "sapphirede", "POKEMON SAPHIR", "sapphirede", 0xFF2452B0, "sapphire" },
        // (French, Spanish, Italian and Japanese Ruby and Sapphire 1.1: their own saves too)
        { "ba888dfba231a231cbd60fe228e894b54fb1ed79", "rubyfr", "POKEMON RUBIS", "rubyfr", 0xFFB8202E, "ruby" },
        { "9ac73481d7f5d150a018309bba91d185ce99fb7c", "rubyes", "POKEMON RUBI", "rubyes", 0xFFB8202E, "ruby" },
        { "015a5d380afe316a2a6fcc561798ebff9dfb3009", "rubyit", "POKEMON RUBINO", "rubyit", 0xFFB8202E, "ruby" },
        { "971e0d670a95e5b32240b2deed20405b8daddf47", "rubyjp", "POCKET MONSTERS RUBY", "rubyjp", 0xFFB8202E, "ruby" },
        { "860e93f5ea44f4278132f6c1ee5650d07b852fd8", "sapphirefr", "POKEMON SAPHIR", "sapphirefr", 0xFF2452B0, "sapphire" },
        { "0fe9ad1e602e2fafa090aee25e43d6980625173c", "sapphirees", "POKEMON ZAFIRO", "sapphirees", 0xFF2452B0, "sapphire" },
        { "73edf67b9b82ff12795622dca412733755d2c0fe", "sapphireit", "POKEMON ZAFFIRO", "sapphireit", 0xFF2452B0, "sapphire" },
        { "01f509671445965236ac4c6b5a354fe2f1e69f13", "sapphirejp", "POCKET MONSTERS SAPPHIRE", "sapphirejp", 0xFF2452B0, "sapphire" },
        // (Emerald's, FireRed's and LeafGreen's other languages, #161: their own saves too)
        { "ca666651374d89ca439007bed54d839eb7bd14d0", "emeraldfr", "POKEMON EMERAUDE", "emeraldfr", 0xFF1E8C55, "emerald" },
        { "61c2eb2b380b1a75f0c94b767a2d4c26cd7ce4e3", "emeraldde", "POKEMON SMARAGD", "emeraldde", 0xFF1E8C55, "emerald" },
        { "fe1558a3dcb0360ab558969e09b690888b846dd9", "emeraldes", "POKEMON ESMERALDA", "emeraldes", 0xFF1E8C55, "emerald" },
        { "1692db322400c3141c5de2db38469913ceb1f4d4", "emeraldit", "POKEMON SMERALDO", "emeraldit", 0xFF1E8C55, "emerald" },
        { "d7cf8f156ba9c455d164e1ea780a6bf1945465c2", "emeraldjp", "POCKET MONSTERS EMERALD", "emeraldjp", 0xFF1E8C55, "emerald" },
        { "fc663907256f06a3a09e2d6b967bc9af4919f111", "fireredfr", "POKEMON ROUGE FEU", "fireredfr", 0xFFC8382A, "firered" },
        { "18a3758ceeef2c77b315144be2c3910d6f1f69fe", "fireredde", "POKEMON FEUERROT", "fireredde", 0xFFC8382A, "firered" },
        { "ab8f6bfe0ccdaf41188cd015c8c74c314d02296a", "fireredes", "POKEMON ROJO FUEGO", "fireredes", 0xFFC8382A, "firered" },
        { "66a9d415205321376b4318534c0dce5f69d28362", "fireredit", "POKEMON ROSSO FUOCO", "fireredit", 0xFFC8382A, "firered" },
        { "4b5758c14d0a07b70ef3ef0bd7fa5e7ce6978672", "leafgreenfr", "POKEMON VERT FEUILLE", "leafgreenfr", 0xFF4FA83A, "leafgreen" },
        { "0802d1fb185ee3ed48d9a22afb25e66424076dac", "leafgreende", "POKEMON BLATTGRUN", "leafgreende", 0xFF4FA83A, "leafgreen" },
        { "f9ebee5d228cb695f18ef2ced41630a09fa9eb05", "leafgreenes", "POKEMON VERDE HOJA", "leafgreenes", 0xFF4FA83A, "leafgreen" },
        { "a1dfea1493d26d1f024be8ba1de3d193fcfc651e", "leafgreenit", "POKEMON VERDE FOGLIA", "leafgreenit", 0xFF4FA83A, "leafgreen" },
    };
    return k;
}
// The art for a game the list knows (by its SHA-1), "" for none.
inline std::string ArtCode(const std::string& sha1)
{
    for (const Known& k : KnownGames())
        if (sha1 == k.sha1) return k.art;
    return "";
}
inline const WidePatch* FindPatch(const std::string& name)
{
    for (const WidePatch& p : kWidePatches)
        if (name == p.name) return &p;
    return nullptr;
}
// Which patch a ROM of this game code would take (a hack keeps its base game's code, or not:
// Ultra Violet is PUVV).
inline const char* PatchForCode(const std::string& code)
{
    if (code == "BPEE") return "emerald";
    if (code == "BPRE" || code == "PUVV") return "firered";
    if (code == "AXVE") return "ruby";
    if (code == "AXPE") return "sapphire";
    if (code == "AXVD") return "rubyde";
    if (code == "AXPD") return "sapphirede";
    if (code == "AXVF") return "rubyfr";
    if (code == "AXVS") return "rubyes";
    if (code == "AXVI") return "rubyit";
    if (code == "AXVJ") return "rubyjp";
    if (code == "AXPF") return "sapphirefr";
    if (code == "AXPS") return "sapphirees";
    if (code == "AXPI") return "sapphireit";
    if (code == "AXPJ") return "sapphirejp";
    if (code == "BPGE") return "leafgreen";
    // (Other languages, #161. Not Japanese FireRed and LeafGreen: their code is too different.)
    if (code == "BPEF") return "emeraldfr";
    if (code == "BPED") return "emeraldde";
    if (code == "BPES") return "emeraldes";
    if (code == "BPEI") return "emeraldit";
    if (code == "BPEJ") return "emeraldjp";
    if (code == "BPRF") return "fireredfr";
    if (code == "BPRD") return "fireredde";
    if (code == "BPRS") return "fireredes";
    if (code == "BPRI") return "fireredit";
    if (code == "BPGF") return "leafgreenfr";
    if (code == "BPGD") return "leafgreende";
    if (code == "BPGS") return "leafgreenes";
    if (code == "BPGI") return "leafgreenit";
    return nullptr;
}
// The same for a ROM of that code and version (header 0xBC): the patch for its own version where
// there is one (FireRed and LeafGreen 1.1, English Ruby and Sapphire 1.0 and 1.1).
inline const WidePatch* PatchForVersion(const std::string& code, int version)
{
    const char* base = PatchForCode(code);
    if (!base) return nullptr;
    std::string name = base;
    if ((code == "BPRE" || code == "BPGE") && version == 1) name += "11";
    else if ((code == "AXVE" || code == "AXPE") && version == 1) name += "11";
    else if ((code == "AXVE" || code == "AXPE") && version == 0) name += "10";
    return FindPatch(name);
}

struct Game
{
    std::string rom;       // the ROM's path
    std::string ips;       // a hack's patch put on it first (IPS, UPS, BPS or xdelta: Ultra Violet's .ips on FireRed), or ""
    std::string fileName;  // as shown under the name
    std::string key;       // its save is saves/<key>.sav
    std::string name;
    std::string sha1;      // of the ROM as played (after `ips`)
    std::string patch;     // the widescreen patch it takes, "" for none
    std::string why;       // why it has none
    uint32_t colour = 0xFF505A70;
    bool known = false;
    bool hasSave = false;
    // A hack whose widescreen patch doesn't fit (why says what is in the way): tried all the same,
    // unless the player chose the GBA's own shape (ASPECT RATIO 3:2 or 4:3).
    bool forced = false;
};

// A save the player put beside the ROM (or beside a hack's patch), with the ROM's name.
inline std::string SaveBeside(const Game& g)
{
    const std::string& f = g.ips.empty() ? g.rom : g.ips;
    return f.substr(0, f.rfind('.')) + ".sav";
}

inline std::string Header(const std::vector<uint8_t>& rom, size_t off, size_t len)
{
    std::string s;
    for (size_t i = off; i < off + len && i < rom.size() && rom[i]; i++) s += (char)rom[i];
    return s;
}
inline bool LooksLikeGba(const std::vector<uint8_t>& rom)
{
    return rom.size() >= 0x200 && rom.size() <= (32u << 20) && rom[0xB2] == 0x96;
}
// A Game Boy (or Game Boy Color) ROM: the start of the Nintendo logo and a right header checksum.
inline bool LooksLikeGb(const std::vector<uint8_t>& rom)
{
    if (rom.size() < 0x8000 || rom.size() > (8u << 20)) return false;
    if (rom[0x104] != 0xCE || rom[0x105] != 0xED || rom[0x106] != 0x66 || rom[0x107] != 0x66) return false;
    uint8_t x = 0;
    for (size_t i = 0x134; i <= 0x14C; i++) x = (uint8_t)(x - rom[i] - 1);
    return x == rom[0x14D];
}
inline bool IsGbFileName(const std::string& n) { return EndsWith(n, ".gb") || EndsWith(n, ".gbc"); }
// The Game Boy games this program knows: Red, Blue, Yellow (and Japan's Green) in each language,
// by the title in the cartridge header (0x134, 11 to 16 letters) and its region byte (0x14A).
// key: the save (red, redde, redfr, redes, redit, redjp...); false if it is none of them.
inline bool KnownGb(const std::vector<uint8_t>& rom, std::string& key, std::string& name, uint32_t& colour)
{
    std::string t;
    for (size_t i = 0x134; i < 0x143 && rom[i] >= 0x20 && rom[i] < 0x7F; i++) t += (char)rom[i];
    while (!t.empty() && t.back() == ' ') t.pop_back();
    // Gold, Silver (POKEMON_GLD, POKEMON_SLV) and Crystal (PM_CRYSTAL): a Game Boy Color title of 11
    // letters, then the game code (AAUE, AAXD, BYTF...), whose last letter is the language.
    {
        struct Gen2 { const char* title; const char* game; const char* name; uint32_t colour; };
        static const Gen2 gen2[] = {
            { "POKEMON_GLD", "gold", "POKEMON GOLD", 0xFFC9A227 }, { "POKEMON_SLV", "silver", "POKEMON SILVER", 0xFF9EA7B4 },
            { "PM_CRYSTAL", "crystal", "POKEMON CRYSTAL", 0xFF4FA9D0 },
        };
        for (const Gen2& x : gen2)
        {
            if (t.rfind(x.title, 0) != 0) continue;
            const char l = (char)rom[0x142];
            const char* lang = l == 'D' ? "de" : l == 'F' ? "fr" : l == 'S' ? "es" : l == 'I' ? "it" : l == 'J' ? "jp" : l == 'K' ? "ko" : "";
            key = std::string(x.game) + lang;
            name = x.name;
            colour = x.colour;
            return true;
        }
    }
    if (t.rfind("POKEMON ", 0) != 0) return false;
    const std::string v = t.substr(8);
    struct Title { const char* title; const char* game; const char* lang; uint32_t colour; };
    static const Title titles[] = {
        { "RED", "red", "", 0xFFC8382A }, { "BLUE", "blue", "", 0xFF2452B0 }, { "YELLOW", "yellow", "", 0xFFD8A81E },
        { "GREEN", "green", "jp", 0xFF4FA83A },
        { "ROT", "red", "de", 0xFFC8382A }, { "BLAU", "blue", "de", 0xFF2452B0 }, { "GELB", "yellow", "de", 0xFFD8A81E },
        { "ROUGE", "red", "fr", 0xFFC8382A }, { "BLEU", "blue", "fr", 0xFF2452B0 }, { "JAUNE", "yellow", "fr", 0xFFD8A81E },
        { "ROJO", "red", "es", 0xFFC8382A }, { "AZUL", "blue", "es", 0xFF2452B0 }, { "AMARILLO", "yellow", "es", 0xFFD8A81E },
        { "ROSSO", "red", "it", 0xFFC8382A }, { "BLU", "blue", "it", 0xFF2452B0 }, { "GIALLO", "yellow", "it", 0xFFD8A81E },
    };
    for (const Title& x : titles)
    {
        // (A Game Boy Color title can run into the maker code, POKEMON YELAPSE: matched by its first letters.)
        const size_t n = strlen(x.title);
        const bool same = v == x.title || ((rom[0x143] & 0x80) && n >= 6 && v.size() >= 3 && !v.compare(0, 3, x.title, 3));
        if (!same) continue;
        std::string lang = x.lang;
        if (lang.empty() && rom[0x14A] == 0) lang = "jp"; // (the Japanese games have the English titles)
        key = std::string(x.game) + lang;
        name = t;
        colour = x.colour;
        return true;
    }
    return false;
}
// A file name that says it is a hack (a Game Boy hack keeps the game's own header title).
inline bool IsHackFileName(const std::string& file)
{
    const std::string n = Lower(file);
    // (Crystal Legacy, Crystal Clear, Polished Crystal, the speedchoice and randomised builds: listed as
    // POKEMON CRYSTAL, Gold's picture and Crystal's save (Discord: dilfat, Jeezer).)
    for (const char* w : { "hack", "kaizo", "plus", "+", "remaster", "redux", "chaos", "brown", "prism", "maize", "orange",
                           "legacy", "clear", "polished", "speedchoice", "random", "nuzlocke", "rebalance", "rocket",
                           "extended", "perfect" })
        if (n.find(w) != std::string::npos) return true;
    return false;
}
inline std::string KeyFromFile(const std::string& file)
{
    std::string k;
    for (char c : Lower(file.substr(0, file.rfind('.'))))
        k += isalnum((unsigned char)c) ? c : '-';
    return k.empty() ? "game" : k;
}

// What a ROM (as it will be played) is: one of ours, a hack of one (widescreen if the patch
// fits), or another game (played as it is).
inline void Identify(Game& g, const std::vector<uint8_t>& rom)
{
    g.sha1 = Sha1(rom);
    if (LooksLikeGb(rom))
    {
        // A Game Boy game: no widescreen (yet); one of ours by its header, else a hack named by its file.
        std::string key, name;
        uint32_t colour = 0xFF505A70;
        if (KnownGb(rom, key, name, colour) && !IsHackFileName(g.fileName))
        {
            g.known = true;
            g.key = key;
            g.name = name;
            g.colour = colour;
        }
        else
        {
            g.key = "hack-" + KeyFromFile(g.fileName);
            g.name = g.fileName.substr(0, g.fileName.rfind('.'));
            for (char& c : g.name) c = (char)toupper((unsigned char)c);
            g.colour = colour;
        }
        g.why = "GAME BOY";
        return;
    }
    for (const Known& k : KnownGames())
        if (g.sha1 == k.sha1)
        {
            g.known = true;
            g.key = k.key;
            g.name = k.name;
            g.patch = k.patch;
            g.colour = k.colour;
            return;
        }
    g.key = KeyFromFile(g.fileName);
    // (Never one of the games' own saves: a hack named firered.ips is not FireRed.)
    for (const Known& k : KnownGames())
        if (g.key == k.key) g.key = "hack-" + g.key;
    g.name = g.fileName.substr(0, g.fileName.rfind('.'));
    for (char& c : g.name) c = (char)toupper((unsigned char)c);
    // (A hack told by its contents: a newer version, or a file named anything, has the hack's own name.)
    if (const HackNames::Hack* h = HackNames::ByContents(rom)) g.name = h->name;
    // A hack gets widescreen if it left alone everything a patch needs (whatever its code).
    std::string why;
    for (const WidePatch& p : kWidePatches)
        if (PatchCanFit(p) && PatchFits(rom, p, why))
        {
            g.patch = p.name;
            g.colour = !strcmp(p.name, "emerald") || !strcmp(p.name, "emeraldlegacy") || !strcmp(p.name, "inclement") || !strcmp(p.name, "imperium") || !strcmp(p.name, "emeraldrogue") || !strncmp(p.name, "monomyth", 8) ? 0xFF2A6E50 : !strncmp(p.name, "leafgreen", 9) ? 0xFF3E7A34
                     : !strncmp(p.name, "sapphire", 8) ? 0xFF2A4A8A : 0xFF8A3A30;
            return;
        }
    // Nearly: three in four of the code it hooks as the patch expects, the rest only where the hack
    // was put on another copy of its game (above). Taken as that build, "tried anyway".
    {
        const WidePatch* best = nullptr;
        int bestSame = 0;
        for (const WidePatch& p : kWidePatches)
        {
            if (!PatchCanFit(p)) continue;
            int total = 0;
            const int same = PatchNearFit(rom, p, total);
            if (total >= 4 && same * 4 >= total * 3 && same > bestSame) best = &p, bestSame = same;
        }
        if (best)
        {
            g.patch = best->name;
            g.forced = true;
            g.colour = !strncmp(best->name, "monomyth", 8) ? 0xFF2A6E50 : 0xFF8A3A30;
            return;
        }
    }
    const std::string code = Header(rom, 0xAC, 4);
    const WidePatch* p = PatchForVersion(code, rom.size() > 0xBC ? rom[0xBC] : 0);
    if (!p)
        g.why = PatchForCode(code) ? "NOT A VERSION WITH A WIDESCREEN PATCH" : "NOT ONE OF THE WIDESCREEN GAMES";
    else
    {
        PatchFits(rom, *p, why);
        g.why = why;
        // A hack of one of the games (its code kept): widescreen tried anyway, its patch put on
        // over what the hack changed. (Not when the ROM is too small for it, nor when the hack
        // has moved what the patch needs: PatchCantTry. It plays as it is.)
        const std::string cant = why == "TOO SMALL" ? std::string() : PatchCantTry(rom, *p);
        if (!cant.empty()) g.why = cant;
        else if (why != "TOO SMALL")
        {
            g.patch = p->name;
            g.forced = true;
        }
    }
    // Monomyth (its name in the header) that none of its patches fit: its patch copies much of
    // the Emerald it is put on, so one made from another Emerald (or a pre-patched download) is
    // a build of its own. Said plainly, with the two ways to the build FullDex knows.
    if (g.patch.empty() && Header(rom, 0xA0, 12) == "POKEMON MONO")
        g.why = "THIS MONOMYTH WAS MADE FROM ANOTHER EMERALD. PATCH A CLEAN EMERALD (USA), OR PUT THE .BPS IN THE ROMS FOLDER";
}

// What the ROMs in the folder were found to be, kept in a file (saves/rom-list.txt): telling a
// game needs the whole ROM read, which takes seconds from an SD card. A line per ROM (or .ips
// with its base): what it was keyed on (path, size and time of the files), then the Game's
// fields, separated by tabs. Only the lines used in the last look are kept.
// What the cache lines were made with: their format and the widescreen patches this build has. A
// newer FullDex with a patch for a game it had none for (Monomyth 1.0) then looks at that ROM
// again instead of keeping the old answer, "no widescreen patch".
inline const std::string& ScanCacheVersion()
{
    static const std::string v = [] {
        unsigned long h = 2166136261u;
        for (const WidePatch& p : kWidePatches)
        {
            for (const char* c = p.name; *c; c++) h = (h ^ (unsigned char)*c) * 16777619u;
            for (const char* c = p.safety; *c; c++) h = (h ^ (unsigned char)*c) * 16777619u;
        }
        char b[24];
        // (6: Gold, Silver and Crystal known by their headers; a list made before took them as hacks.
        // 7: a GBA hack no longer takes a Game Boy patch; lists from 1.9.2 and 1.9.3 gave some "gold".
        // 8: hacks told by their contents.)
        snprintf(b, sizeof b, "8-%08lx", h & 0xFFFFFFFFul);
        return std::string(b);
    }();
    return v;
}

struct ScanCache
{
    std::string path;
    std::vector<std::pair<std::string, Game>> entries;
    std::vector<bool> used;
    bool changed = false;

    static std::string Stamp(const std::string& file)
    {
        struct stat st{};
        if (stat(file.c_str(), &st) != 0) return "";
        return file + "|" + std::to_string((long long)st.st_size) + "|" + std::to_string((long long)st.st_mtime);
    }
    void Load(const std::string& p)
    {
        path = p;
        std::vector<uint8_t> data;
        if (path.empty() || !ReadFile(path, data, 4 << 20)) return;
        std::string text(data.begin(), data.end()), line;
        size_t pos = 0;
        while (pos < text.size())
        {
            size_t end = text.find('\n', pos);
            if (end == std::string::npos) end = text.size();
            line = text.substr(pos, end - pos);
            pos = end + 1;
            std::vector<std::string> f;
            size_t a = 0;
            while (true)
            {
                const size_t t = line.find('\t', a);
                f.push_back(line.substr(a, t == std::string::npos ? std::string::npos : t - a));
                if (t == std::string::npos) break;
                a = t + 1;
            }
            // (An older list's lines: looked at again. 13 fields since #163: a hack using the
            // widescreen patch's space is no longer listed as one to try widescreen on.)
            if (f.size() != 13 || f[12] != ScanCacheVersion()) continue;
            Game g;
            g.rom = f[1];
            g.ips = f[2];
            g.fileName = f[3];
            g.key = f[4];
            g.name = f[5];
            g.sha1 = f[6];
            g.patch = f[7];
            g.why = f[8];
            g.colour = (uint32_t)strtoul(f[9].c_str(), nullptr, 16);
            g.known = f[10] == "1";
            g.forced = f[11] == "1";
            entries.push_back({ f[0], g });
            used.push_back(false);
        }
    }
    const Game* Find(const std::string& stamp)
    {
        if (stamp.empty()) return nullptr;
        for (size_t i = 0; i < entries.size(); i++)
            if (entries[i].first == stamp)
            {
                used[i] = true;
                return &entries[i].second;
            }
        return nullptr;
    }
    void Put(const std::string& stamp, const Game& g)
    {
        if (stamp.empty()) return;
        entries.push_back({ stamp, g });
        used.push_back(true);
        changed = true;
    }
    void Save()
    {
        for (bool u : used) changed |= !u;
        if (!changed || path.empty()) return;
        std::string out;
        auto clean = [](std::string v) {
            for (char& c : v)
                if (c == '\t' || c == '\n' || c == '\r') c = ' ';
            return v;
        };
        for (size_t i = 0; i < entries.size(); i++)
        {
            if (!used[i]) continue;
            const auto& e = entries[i];
            const Game& g = e.second;
            char colour[16];
            snprintf(colour, sizeof colour, "%08X", (unsigned)g.colour);
            out += clean(e.first) + "\t" + clean(g.rom) + "\t" + clean(g.ips) + "\t" + clean(g.fileName) + "\t" + clean(g.key) +
                   "\t" + clean(g.name) + "\t" + g.sha1 + "\t" + g.patch + "\t" + clean(g.why) + "\t" + colour + "\t" +
                   (g.known ? "1" : "0") + "\t" + (g.forced ? "1" : "0") + "\t" + ScanCacheVersion() + "\n";
        }
        WriteFile(path, std::vector<uint8_t>(out.begin(), out.end()));
        changed = false;
    }
};

// Every game in the roms folder: .gba files, and hacks as patches (.ips; with romhacks.h also
// .ups, .bps, .xdelta) put on one of the games found here (Ultra Violet's .ips on FireRed 1.0).
inline std::vector<Game> Scan(const std::string& romsDir, const std::string& savesDir, const std::string& cacheFile = "")
{
    std::vector<std::string> gba, ips;
    if (DIR* d = opendir(romsDir.c_str()))
    {
        while (dirent* e = readdir(d))
        {
            const std::string n = e->d_name;
            if (n.empty() || n[0] == '.') continue;
            if (EndsWith(n, ".gba") || EndsWith(n, ".agb") || EndsWith(n, ".bin") || IsGbFileName(n)) gba.push_back(n);
            else if (IsPatchFile(n)) ips.push_back(n);
        }
        closedir(d);
    }
    std::sort(gba.begin(), gba.end());
    std::sort(ips.begin(), ips.end());
    std::vector<Game> games;
    std::vector<Game> bases; // (the games a patch can go on: ours, as found)
    ScanCache cache;
    cache.Load(cacheFile);
    for (const std::string& n : gba)
    {
        Game g;
        g.rom = romsDir + "/" + n;
        g.fileName = n;
        const std::string stamp = ScanCache::Stamp(g.rom);
        if (const Game* c = cache.Find(stamp))
            g = *c;
        else
        {
            std::vector<uint8_t> rom;
            if (!ReadFile(g.rom, rom) || !(LooksLikeGba(rom) || LooksLikeGb(rom))) continue;
            // (Game Boy: Pokemon games only, by the title in the header)
            if (LooksLikeGb(rom) && Header(rom, 0x134, 11).find("POKEMON") == std::string::npos && Header(rom, 0x134, 11).find("PM_") != 0) continue;
            Identify(g, rom);
            cache.Put(stamp, g);
        }
        if (g.known && g.ips.empty() && !IsGbFileName(g.fileName)) bases.push_back(g);
        games.push_back(g);
    }
    // The likeliest first: the game its file name says (Pokemon Ultra Violet (FireRed).ips), then
    // FireRed 1.0 (most hacks are of it), Emerald, the rest.
    auto order = [&](const std::string& patchName) {
        std::vector<Game> b = bases;
        auto score = [&](const Game& g) {
            const std::string n = Lower(patchName);
            int s = 0;
            if (n.find(g.key.substr(0, std::min<size_t>(g.key.size(), 6))) != std::string::npos) s += 100;
            if (g.key == "firered" && (n.find("fr") != std::string::npos)) s += 50;
            if (g.key == "emerald" && (n.find("em") != std::string::npos)) s += 50;
            if (g.key == "leafgreen" && (n.find("lg") != std::string::npos)) s += 50;
            if (g.patch == "firered") s += 20;
            else if (g.key == "emerald") s += 10;
            return s;
        };
        std::stable_sort(b.begin(), b.end(), [&](const Game& x, const Game& y) { return score(x) > score(y); });
        return b;
    };
    for (const std::string& n : ips)
    {
        // (A patch with each base: known from the list if neither file changed; "none" when it
        // doesn't go on that one.)
        const std::string patchPath = romsDir + "/" + n;
        const std::vector<Game> tryOn = order(n);
        bool done = false;
        for (const Game& base : tryOn)
        {
            const std::string stamp = ScanCache::Stamp(patchPath) + "+" + ScanCache::Stamp(base.rom);
            if (const Game* c = cache.Find(stamp))
            {
                if (c->key != "none")
                {
                    games.push_back(*c);
                    done = true;
                    break;
                }
            }
        }
        if (done) continue;
        std::vector<uint8_t> patch;
        if (!ReadFile(patchPath, patch, 32 << 20)) continue;
        Game firstGuess;
        std::string firstStamp;
#ifdef GBAW_ROMHACKS
        RomHacks::Info info;
        const bool infoOk = RomHacks::ReadInfo(patch, info);
        // (A DS ROM's patch: the DS list's.)
        if (!infoOk || (info.knowsSource && info.sourceSize > (32u << 20))) continue;
#endif
        for (const Game& base : tryOn)
        {
            const std::string stamp = ScanCache::Stamp(patchPath) + "+" + ScanCache::Stamp(base.rom);
            if (cache.Find(stamp)) continue; // ("none": tried)
            std::vector<uint8_t> rom;
            if (!ReadFile(base.rom, rom)) continue;
            Game none;
            none.key = "none";
#ifdef GBAW_ROMHACKS
            // (UPS and BPS say the CRC-32 of the ROM they go on.)
            if (info.knowsSource && (rom.size() != info.sourceSize || RomHacks::Crc32(0, rom.data(), rom.size()) != info.sourceCrc))
            {
                cache.Put(stamp, none);
                continue;
            }
#endif
            if (!ApplyPatch(rom, patch) || !LooksLikeGba(rom))
            {
                cache.Put(stamp, none);
                continue;
            }
            Game g;
            g.rom = base.rom;
            g.ips = patchPath;
            g.fileName = n;
            Identify(g, rom);
            // (An IPS patch says nothing of the ROM it is for, and goes on any: one that makes a
            // game known here (Ultra Violet) is the one; else the likeliest.)
            if (!g.known && FormatIsIps(patch))
            {
                if (firstGuess.key.empty()) firstGuess = g, firstStamp = stamp;
                else cache.Put(stamp, none);
                continue;
            }
            cache.Put(stamp, g);
            games.push_back(g);
            firstGuess = Game();
            done = true;
            break;
        }
        if (!done && !firstGuess.key.empty())
        {
            cache.Put(firstStamp, firstGuess);
            games.push_back(firstGuess);
        }
    }
    cache.Save();
    // One of each: the same game twice (its .gba and its .ips) is listed once.
    std::vector<Game> out;
    for (const Game& g : games)
    {
        bool dup = false;
        for (const Game& o : out) dup |= o.sha1 == g.sha1;
        if (!dup) out.push_back(g);
    }
    for (Game& g : out)
        g.hasSave = Exists(savesDir + "/" + g.key + ".sav") || Exists(SaveBeside(g));
    // Two versions of one game (FireRed 1.0 and 1.1): each named with its version. (They share
    // the save, as the game's own versions do.)
    for (Game& g : out)
        for (const Game& o : out)
            if (&o != &g && g.known && o.known && o.key == g.key && o.patch != g.patch && g.name.find(" 1.") == std::string::npos)
                g.name += g.patch.size() > 2 && !g.patch.compare(g.patch.size() - 2, 2, "11") ? " 1.1" : " 1.0";
    // Ours first (Emerald, Ultra Violet, FireRed, LeafGreen), then hacks with widescreen, then the rest.
    auto rank = [](const Game& g) {
        if (g.known)
            for (size_t i = 0; i < KnownGames().size(); i++)
                if (g.key == KnownGames()[i].key) return (int)i;
        return g.patch.empty() ? 20 : 10;
    };
    std::stable_sort(out.begin(), out.end(), [&](const Game& a, const Game& b) { return rank(a) < rank(b); });
    return out;
}

// The ROM to play: read, its hack's patch put on, then the widescreen patch if it takes one.
// `beforeWide`, when set, receives the ROM after its own patch and before the widescreen one
// (what RetroAchievements identifies the game by). tryForced false: a hack whose widescreen patch
// doesn't fit (g.forced) plays as it is.
inline bool Prepare(const Game& g, std::vector<uint8_t>& rom, std::string& error, std::vector<uint8_t>* beforeWide = nullptr,
                    bool tryForced = true)
{
    if (!ReadFile(g.rom, rom))
    {
        error = "CAN'T READ THE ROM";
        return false;
    }
    if (!g.ips.empty())
    {
        std::vector<uint8_t> p;
        std::string why;
        if (!ReadFile(g.ips, p, 32 << 20) || !ApplyPatch(rom, p, &why))
        {
            error = why.empty() ? "CAN'T READ ITS PATCH" : why;
            return false;
        }
    }
    if (beforeWide) *beforeWide = rom;
    if (g.patch.empty() || (g.forced && !tryForced)) return true;
    const WidePatch* p = FindPatch(g.patch);
    std::string why;
    if (p && g.forced) return ApplyIps(rom, p->ips, p->ipsSize) || (error = "THE WIDESCREEN PATCH DOESN'T FIT", false);
    if (!p || !PatchFits(rom, *p, why) || !ApplyIps(rom, p->ips, p->ipsSize))
    {
        error = "THE WIDESCREEN PATCH DOESN'T FIT: " + why;
        return false;
    }
    return true;
}

}

} // namespace gbaw
