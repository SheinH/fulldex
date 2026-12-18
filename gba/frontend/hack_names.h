#pragma once
// The GBA ROM hacks with widescreen patches of their own (Radical Red, Unbound, ...): their names and
// pictures. A patch is chosen for any ROM whose code it fits (games.h, PatchFits), and other hacks
// on the same engine fit Radical Red's too (frostbytez0: several FireRed hacks were listed as
// RADICAL RED, with its picture). The hack's own name and picture go only to that hack: a known
// build of it (its SHA-1) or a file named after it. Any other keeps its own name, and widescreen.
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <string>
#include <vector>

namespace HackNames
{
struct Hack
{
    const char* patch;
    const char* name;
    const char* sha1[3]; // known builds (lower-case hex), or null
    // BY ITS CONTENTS (PKForge's idea: a hack is told by what is in it, not by its file): two of its own move
    // names, as its ROM spells them, that no other game or hack has. Both found: that hack, whatever its
    // version or file name. Null: told only by its builds and file name.
    const char* marks[2] = { nullptr, nullptr };
};
inline const Hack* Hacks(size_t& n)
{
    static const Hack k[] = {
        { "radicalred", "Radical Red", { "964f951a0fdaf209e4ea1344883ef0d557bb3a80", nullptr, nullptr }, { "Burning Bul.", "Banned Spell" } },  // 4.1
        { "unbound", "Unbound", { "b4776b82a4c7915d0fadeaa27e013523f99dfd94", nullptr, nullptr }, { "InfernalRage", "Light o Ruin" } },         // 2.1.1.1
        { "emeraldlegacy", "Emerald Legacy", { nullptr, nullptr, nullptr } },
        { "inclement", "Inclement Emerald", { nullptr, nullptr, nullptr } },
        { "imperium", "Emerald Imperium", { "1d20091c4d936f5eb122db8780554dd0829ffb63", nullptr, nullptr } }, // 1.3.1
        { "monomyth", "Monomyth", { "eb660caffbc26e1f09f86714d03af4c3eccd9e4d", nullptr, nullptr }, { "ChakraPoints", "Bibbidi Bop" } }, // 1.1
        { "monomyth10", "Monomyth", { "ae1c4be9be8d706bb989602bc05731203d42860d", nullptr, nullptr }, { "ChakraPoints", "Bibbidi Bop" } }, // 1.0 (its own patch: its code is a little earlier than 1.1's)
        { "monomyth12", "Monomyth", { "742e62ffa5a8d607171fdb8477eb1f417dc36086", nullptr, nullptr }, { "ChakraPoints", "Bibbidi Bop" } }, // 1.2 (its own patch: its code moved)
        { "gen3evolved", "Gen 3 Evolved", { nullptr, nullptr, nullptr } },
        { "emeraldrogue", "Emerald Rogue", { "7600af1fe08444c850c3c1227fd7dfd81336ae8e", nullptr, nullptr } }, // 2.2.1-EX
    };
    n = sizeof k / sizeof k[0];
    return k;
}
inline std::string Squash(const std::string& s)
{
    std::string o;
    for (char c : s)
        if (isalnum((unsigned char)c)) o += (char)tolower((unsigned char)c);
    return o;
}
// The hack a patch is named after, or null when the patch is a game's own (firered, emerald ...).
inline const Hack* ForPatch(const std::string& patch)
{
    size_t n = 0;
    const Hack* k = Hacks(n);
    for (size_t i = 0; i < n; i++)
        if (patch == k[i].patch) return &k[i];
    return nullptr;
}
// Generation 3's letters for a name as a ROM keeps it, ended as the games end it (0xFF).
inline std::vector<uint8_t> Gen3Bytes(const char* text)
{
    std::vector<uint8_t> b;
    for (const char* p = text; *p; p++)
    {
        const char c = *p;
        b.push_back(c >= 'A' && c <= 'Z' ? (uint8_t)(0xBB + c - 'A') : c >= 'a' && c <= 'z' ? (uint8_t)(0xD5 + c - 'a')
                  : c >= '0' && c <= '9' ? (uint8_t)(0xA1 + c - '0') : c == '.' ? 0xAD : c == '-' ? 0xAE : c == '\'' ? 0xB4 : 0x00);
    }
    b.push_back(0xFF);
    return b;
}
inline bool RomHas(const std::vector<uint8_t>& rom, const char* text)
{
    const std::vector<uint8_t> b = Gen3Bytes(text);
    return std::search(rom.begin(), rom.end(), b.begin(), b.end()) != rom.end();
}
// The hack a ROM is by its contents (its marks), or null.
inline const Hack* ByContents(const std::vector<uint8_t>& rom)
{
    size_t n = 0;
    const Hack* k = Hacks(n);
    for (size_t i = 0; i < n; i++)
        if (k[i].marks[0] && k[i].marks[1] && RomHas(rom, k[i].marks[0]) && RomHas(rom, k[i].marks[1])) return &k[i];
    return nullptr;
}
// Whether this ROM is that hack: a known build, a file named after it ("Radical Red 4.1.gba",
// "radicalred.ips", "Pokemon - Unbound (v2.1.1.1).gba"), or one told by its contents (its name is then the
// hack's own: name).
inline bool IsThatHack(const Hack& h, const std::string& sha1, const std::string& fileName, const std::string& name = std::string())
{
    if (!name.empty() && name == h.name) return true;
    for (const char* s : h.sha1)
        if (s && sha1 == s) return true;
    const std::string f = Squash(fileName);
    return f.find(Squash(h.name)) != std::string::npos || f.find(h.patch) != std::string::npos;
}
}
