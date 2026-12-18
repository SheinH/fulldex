// FullDex 3DS emulator: what the game is showing, from the modules (CROs) it has loaded: a battle's module is loaded
// for as long as the battle lasts. After PokeDaisy's N3dsReader::modules (GPL-3.0): the static module's header (magic
// "CRO0" at +0x80) points to the first loaded module (+0x88), each module to its name (+0x84) and the next (+0x88).
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include <algorithm>

namespace Scene3ds
{
typedef bool (*ReadFn)(uint32_t address, void* out, uint32_t n);

struct Game { uint32_t staticModule = 0; const char* battle = nullptr; };

// (by title ID: X and Y, Omega Ruby and Alpha Sapphire, Sun and Moon, Ultra Sun and Ultra Moon)
inline Game GameOf(uint64_t id)
{
    switch (id)
    {
    case 0x0004000000055D00ull: case 0x0004000000055E00ull: return { 0x012B6000, "DllBattle" };
    case 0x000400000011C400ull: case 0x000400000011C500ull: return { 0x01307000, "DllBattle" };
    case 0x0004000000164800ull: case 0x0004000000175E00ull: return { 0x00869000, "Battle" };
    case 0x00040000001B5000ull: case 0x00040000001B5100ull: return { 0x008B2000, "Battle" };
    default: return {};
    }
}

inline std::vector<std::string> Modules(ReadFn read, uint32_t base)
{
    std::vector<std::string> out;
    uint32_t magic = 0, a = 0;
    if (!read || !read(base + 0x80, &magic, 4) || magic != 0x304F5243 || !read(base + 0x88, &a, 4)) return out;
    for (int n = 0; n < 32 && a; n++)
    {
        uint32_t name = 0;
        if (!read(a + 0x84, &name, 4)) break;
        char buf[49] = {};
        if (!read(name, buf, 48))
        {
            // (a name near the end of a page: a byte at a time)
            for (int i = 0; i < 48 && read(name + i, &buf[i], 1); i++) {}
        }
        std::string s;
        for (int i = 0; i < 48 && buf[i] >= 0x20 && buf[i] <= 0x7E; i++) s += buf[i];
        out.push_back(s);
        if (!read(a + 0x88, &a, 4)) break;
    }
    return out;
}

// (in a battle: its module loaded, and not the nickname keyboard after a catch; two reads alike before it changes)
struct Watch
{
    Game game;
    bool battle = false, known = false;
    int streak = 0;
    bool last = false;
    std::vector<std::string> names;
    // (returns true when battle changed)
    bool Update(ReadFn read)
    {
        if (!game.battle) return false;
        names = Modules(read, game.staticModule);
        if (names.empty()) return false;
        known = true;
        const auto has = [&](const char* n) { return std::find(names.begin(), names.end(), n) != names.end(); };
        const bool now = has(game.battle) && !has("DllStrInput");
        streak = now == last ? streak + 1 : 1;
        last = now;
        if (streak >= 2 && now != battle) { battle = now; return true; }
        return false;
    }
};
} // namespace Scene3ds
