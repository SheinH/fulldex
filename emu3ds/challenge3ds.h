// FullDex 3DS emulator: SHINY HUNT, NUZLOCKE TRACKER and BOSS RETRY, fed by the battles as they start. The foe is read as
// PokeDaisy 1.7.2-beta.1 reads it (Gen6Reader.kt, GPL-3.0): X / Y and Omega Ruby / Alpha Sapphire through the battle's
// controller (the word at 0x08000158, +0x264, +0x7C), its command panel's battler records (+0xDC: the one asked, then the
// player's and the foe's in turn); Sun / Moon's records from 0x30000404 (the player's party, then the foe's at +0x1C).
// A record's first word is the game's own Pokemon object, whose +4 is its record (the party's layout). A wild Pokemon
// carries the player's own trainer ID; a trainer's has its own.
#pragma once
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <string>
#include <map>
#include <vector>
#include <filesystem>
#include "field3ds.h"

namespace Challenge3ds
{
using Field3ds::ReadFn;
inline bool InHeap(uint32_t a) { return (a >= 0x08000000 && a < 0x10000000) || (a >= 0x30000000 && a < 0x40000000); }
inline uint32_t Word(ReadFn read, uint32_t a) { uint32_t v = 0; return read && read(a, &v, 4) ? v : 0; }

struct Foe { bool ok = false; int species = 0; uint32_t pid = 0; bool shiny = false, wild = false; };
typedef bool (*WriteFn)(uint32_t address, const void* data, uint32_t n);
// ReadFoe's way to the foe's record; also tests only: with write, the record is made shiny first (its PID's upper half
// chosen so the shiny value is 0), so SHINY HUNT can be tried without a shiny save
inline bool ReadFoe(const Field3ds::Config* c, ReadFn read, Foe& f, WriteFn makeShiny = nullptr);
inline bool ReadFoe(const Field3ds::Config* c, ReadFn read, Foe& f, WriteFn makeShiny)
{
    f = Foe();
    if (!c || !read) return false;
    uint32_t rec = 0;
    if (!c->gen7)
    {
        const uint32_t root = Word(read, 0x08000158);
        if (!InHeap(root)) return false;
        const uint32_t touch = Word(read, root + 0x264);
        if (!InHeap(touch)) return false;
        const uint32_t panel = Word(read, touch + 0x7C);
        if (!InHeap(panel)) return false;
        rec = Word(read, panel + 0xDC + 8);
    }
    else rec = Word(read, 0x30000404 + 7 * 4);
    if (!InHeap(rec)) return false;
    const uint32_t object = Word(read, rec);
    if (!InHeap(object)) return false;
    const uint32_t core = Word(read, object + 4);
    if (!InHeap(core)) return false;
    Field3ds::Raw raw{}, p{};
    if (!read(core, raw.data(), Field3ds::kStored)) return false;
    // (only the record's own part counts for its checksum; the party stats sit elsewhere in Sun / Moon)
    if (!Field3ds::Decrypt(raw, p)) return false;
    if (makeShiny)
    {
        const uint32_t ot0 = Field3ds::U32(p.data(), 0x0C), pid0 = Field3ds::U32(p.data(), 0x18);
        const uint32_t hi = ((ot0 & 0xFFFF) ^ (ot0 >> 16) ^ (pid0 & 0xFFFF)) & 0xFFFF;
        const uint32_t pid1 = (hi << 16) | (pid0 & 0xFFFF);
        for (int b = 0; b < 4; b++) p[0x18 + b] = (uint8_t)(pid1 >> (8 * b));
        const Field3ds::Raw enc = Field3ds::Encrypt(p);
        makeShiny(core, enc.data(), Field3ds::kStored);
    }
    uint16_t battleSpecies = 0;
    if (!read(rec + 0xC, &battleSpecies, 2) || battleSpecies != Field3ds::U16(p.data(), Field3ds::O_SPECIES)) return false;
    uint8_t me[4] = {};
    if (!c->myStatus || !read(c->myStatus, me, 4)) return false;
    const uint32_t ot = Field3ds::U32(p.data(), 0x0C), pid = Field3ds::U32(p.data(), 0x18);
    f.species = battleSpecies;
    f.pid = pid;
    f.shiny = ((ot & 0xFFFF) ^ (ot >> 16) ^ (pid & 0xFFFF) ^ (pid >> 16)) < 16;
    f.wild = ot == Field3ds::U32(me, 0);
    f.ok = true;
    return true;
}

// ---- what's been noted, kept beside the save states (<title>-emu-challenges.txt)
struct Notes
{
    int encounters = 0, shinies = 0, lastShiny = 0;
    std::vector<std::pair<int, int>> areas;            // (zone, the first wild species met there)
    std::vector<std::pair<uint32_t, std::string>> gone; // (fainted: the record's personality and name)
    std::map<uint32_t, int> goneSpecies;                // (and its species, for its icon)
    std::string path;
    void Load(const std::string& p)
    {
        path = p;
        *this = Notes(); path = p;
        std::ifstream f(std::filesystem::u8path(p));
        std::string l;
        while (std::getline(f, l))
        {
            if (!l.empty() && l.back() == '\r') l.pop_back();
            int a = 0, b = 0;
            unsigned long u = 0;
            char name[128] = {};
            if (sscanf(l.c_str(), "encounters=%d", &a) == 1) encounters = a;
            else if (sscanf(l.c_str(), "shinies=%d,%d", &a, &b) >= 1) { shinies = a; lastShiny = b; }
            else if (sscanf(l.c_str(), "area=%d,%d", &a, &b) == 2) areas.push_back({ a, b });
            else if (sscanf(l.c_str(), "gone=%lu,%127[^\n]", &u, name) == 2) gone.push_back({ (uint32_t)u, name });
            else if (sscanf(l.c_str(), "gonesp=%lu,%d", &u, &a) == 2) goneSpecies[(uint32_t)u] = a;
        }
    }
    void Save() const
    {
        if (path.empty()) return;
        std::ofstream f(std::filesystem::u8path(path), std::ios::trunc);
        f << "encounters=" << encounters << "\nshinies=" << shinies << "," << lastShiny << "\n";
        for (const auto& a : areas) f << "area=" << a.first << "," << a.second << "\n";
        for (const auto& g : gone) f << "gone=" << g.first << "," << g.second << "\n";
        for (const auto& g : goneSpecies) f << "gonesp=" << g.first << "," << g.second << "\n";
    }
    bool HasArea(int zone) const { for (const auto& a : areas) if (a.first == zone) return true; return false; }
    bool IsGone(uint32_t pid) const { for (const auto& g : gone) if (g.first == pid) return true; return false; }
};
inline Notes& N() { static Notes n; return n; }
} // namespace Challenge3ds
