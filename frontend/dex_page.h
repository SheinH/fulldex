#pragma once
// COMBINED POKEDEX (the Hub's fifth row, GitHub #165): the Pokédexes of all the player's own games
// put together. A Pokémon counts as caught if any of the counted saves has caught it, and as seen if
// any has seen it. The saves are read with PKSM-Core (pokemon_hub.h); a ROM hack's is left out, as its
// Pokédex may not be the original's. Included in launcher.h after the Hub's other pages.
//
// Its pages (ideas from Coolman4128's combined National Dex, PR #169):
//   the main page   SAVES (which saves count), SHOW (all, unseen, seen, caught), VIEW (a grid of icons or a
//                   list of names) and the regions, each counted in the National total or not (COUNTED);
//                   beside them, the chosen region's Pokémon as SHOW and VIEW say, and its counts
//   SAVES           each save found, counted or not (a new one is counted); one that can't be read stays
//                   listed and the counts say PARTIAL
//   a region        its Pokémon one by one (as SHOW says), and beside them the chosen one's entry: its icon
//                   large, number, name, types, base stats, Pokédex text (from the player's own DS ROMs) and
//                   which games have caught or seen it. Nothing is shown of one not seen yet; one only seen
//                   is a shadow with its name and types.
// Kept in fulldex-dex.txt in the Hub's settings folder.

#ifdef SSR_POKEMON_HUB
#include <chrono>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

struct DexRegion { const char* name; int first, last; };
// The regions, by the National Pokédex numbers each brought in.
inline const std::vector<DexRegion>& DexRegions()
{
    static const std::vector<DexRegion> r = {
        { "National", 1, 0 }, // (last: the highest any save knows)
        { "Kanto", 1, 151 }, { "Johto", 152, 251 }, { "Hoenn", 252, 386 }, { "Sinnoh", 387, 493 },
        { "Unova", 494, 649 }, { "Kalos", 650, 721 }, { "Alola", 722, 807 }, // (808 and 809, Meltan and Melmetal, are in no 3DS game)
    };
    return r;
}

// What the player chose, kept in fulldex-dex.txt: saves left out (by path), regions left out of the
// National total (by name), SHOW and VIEW.
struct DexChoices
{
    bool loaded = false;
    std::set<std::string> savesOff, regionsOff;
    int show = 0; // 0 all, 1 unseen, 2 seen (not caught), 3 caught, 4 owned (a living dex: in a box, the party or the Bank), 5 not owned
    int view = 0; // 0 grid, 1 list
    unsigned version = 1;
};
inline DexChoices& DexChosen()
{
    static DexChoices c;
    if (!c.loaded)
    {
        c.loaded = true;
        std::ifstream f(std::filesystem::u8path(HubDir() + "/fulldex-dex.txt"));
        std::string line;
        while (std::getline(f, line))
        {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            const size_t sp = line.find(' ');
            const std::string k = line.substr(0, sp), v = sp == std::string::npos ? std::string() : line.substr(sp + 1);
            if (k == "save-off") c.savesOff.insert(v);
            else if (k == "region-off") c.regionsOff.insert(v);
            else if (k == "show") c.show = std::clamp(atoi(v.c_str()), 0, 5);
            else if (k == "view") c.view = std::clamp(atoi(v.c_str()), 0, 1);
        }
    }
    return c;
}
inline void DexSave()
{
    DexChoices& c = DexChosen();
    c.version++;
    if (HubDir().empty()) return;
    std::ofstream f(std::filesystem::u8path(HubDir() + "/fulldex-dex.txt"));
    f << "show " << c.show << "\nview " << c.view << "\n";
    for (const std::string& s : c.savesOff) f << "save-off " << s << "\n";
    for (const std::string& r : c.regionsOff) f << "region-off " << r << "\n";
}

struct CombinedDex
{
    std::string key;                   // the saves, their times and the choices: read again when it changes
    int maxSpecies = 0;                // the highest number any of the counted saves knows
    std::vector<uint8_t> seen, caught; // by National Pokédex number
    std::vector<uint8_t> owned;        // (LIVING DEX, as PKForge's: one in a box, a party or the Bank, eggs left out)
    std::vector<std::string> games;    // the games counted
    std::vector<std::string> skipped;  // and those left out (a hack, or a save that can't be read)
    // Each save found (SAVES): its name, path, whether it counts, and why it isn't read ("" if it is).
    struct Source { std::string name, path, problem; bool on = true; };
    std::vector<Source> sources;
    bool partial = false;              // a counted save could not be read
    // Each counted game's own flags (Caught in, Seen in), in the order of games.
    std::vector<std::vector<uint8_t>> gameSeen, gameCaught;
    uint32_t checkedAt = 0;
};
inline CombinedDex& DexNow()
{
    static CombinedDex d;
    // (Looked at again at most every two seconds: each save's time, then read only if one changed.)
    // (The standard clock, not SDL's: the Switch launcher has no SDL.)
    const uint32_t now = (uint32_t)std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
    const DexChoices& ch = DexChosen();
    if (d.checkedAt && now - d.checkedAt < 2000 && d.key.find("|v" + std::to_string(ch.version) + ";") != std::string::npos) return d;
    d.checkedAt = now ? now : 1;
    const std::vector<MoverGame> gs = MoverGames();
    std::string key = "|v" + std::to_string(ch.version) + ";";
    for (const MoverGame& g : gs)
    {
        std::error_code ec;
        const auto t = std::filesystem::last_write_time(std::filesystem::u8path(g.path), ec);
        key += g.path + "|" + (ec ? std::string("?") : std::to_string((long long)t.time_since_epoch().count())) + ";";
    }
    if (key == d.key && !d.key.empty()) return d;
    d.key = key;
    d.maxSpecies = 0;
    d.seen.assign(1024, 0);
    d.caught.assign(1024, 0);
    d.owned.assign(1024, 0);
    d.games.clear();
    d.skipped.clear();
    d.sources.clear();
    d.gameSeen.clear();
    d.gameCaught.clear();
    d.partial = false;
    for (const MoverGame& g : gs)
    {
        const std::string name = g.name.substr(0, g.name.find("  \xC2\xB7  "));
        auto own = [](const PokemonHub::Save& sv) { // (d is static: used, not captured)
            for (int b = 0; b < sv.Boxes(); b++)
                for (const PokemonHub::Mon& mo : sv.Box(b)) if (!mo.egg && mo.species > 0 && mo.species < (int)d.owned.size()) d.owned[mo.species] = 1;
            for (const PokemonHub::Mon& mo : PokemonHub::Party(sv)) if (!mo.egg && mo.species > 0 && mo.species < (int)d.owned.size()) d.owned[mo.species] = 1;
        };
        // (The Bank: its Pokemon owned, but it has no Pokedex of its own.)
        if (g.path.size() >= 4 && (g.path.compare(g.path.size() - 4, 4, "bank") == 0))
        {
            std::string err;
            if (std::unique_ptr<PokemonHub::Save> b = PokemonHub::Save::Open(g.path, err, false)) own(*b);
            continue;
        }
        CombinedDex::Source src{ name, g.path, "", ch.savesOff.count(g.path) == 0 };
        if (g.hack) { src.problem = "A ROM hack"; src.on = false; d.sources.push_back(src); d.skipped.push_back(name + " (a ROM hack)"); continue; }
        if (!src.on) { d.sources.push_back(src); continue; }
        std::string err;
        const auto t0 = std::chrono::steady_clock::now();
        std::unique_ptr<PokemonHub::Save> s = PokemonHub::Save::Open(g.path, err, false);
        const long long openMs = (long long)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
        if (!s) { src.problem = "Can't be read"; d.sources.push_back(src); d.skipped.push_back(name); d.partial = true; continue; }
        const int max = std::min(s->MaxSpecies(), (int)d.seen.size() - 1);
        std::vector<uint8_t> gSeen(d.seen.size(), 0), gCaught(d.seen.size(), 0);
        int any = 0;
        for (int sp = 1; sp <= max; sp++)
        {
            if (s->DexCaught(sp)) { d.caught[sp] = 1; d.seen[sp] = 1; gCaught[sp] = gSeen[sp] = 1; any++; }
            else if (s->DexSeen(sp)) { d.seen[sp] = 1; gSeen[sp] = 1; any++; }
        }
        own(*s);
        d.maxSpecies = std::max(d.maxSpecies, max);
        d.games.push_back(name);
        d.gameSeen.push_back(std::move(gSeen));
        d.gameCaught.push_back(std::move(gCaught));
        d.sources.push_back(src);
        fprintf(stderr, "[dex] %s: %d of %d in its Pokedex (read in %lld ms, all %lld ms)\n", name.c_str(), any, max, openMs,
                (long long)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count());
    }
    return d;
}
// The regions the counted saves' Pokédexes reach (all of them up to the highest number known).
inline std::vector<DexRegion> DexRegionRows()
{
    const CombinedDex& d = DexNow();
    std::vector<DexRegion> out;
    for (const DexRegion& r : DexRegions())
    {
        if (r.last == 0) { out.push_back({ r.name, 1, std::max(d.maxSpecies, 151) }); continue; }
        // (Cut at the highest number the saves know: Sun and Moon's Pokedex ends at 802, so 803 to 807
        // were counted as never caught.)
        if (r.first <= std::max(d.maxSpecies, 151)) out.push_back({ r.name, r.first, std::min(r.last, std::max(d.maxSpecies, 151)) });
    }
    return out;
}
// (Kept for the Hub's other pages: the regions.)
inline std::vector<DexRegion> DexRows() { return DexRegionRows(); }
// Whether a National number is in a region counted in the National total (COUNTED).
inline bool DexCounted(int sp)
{
    const DexChoices& ch = DexChosen();
    for (size_t i = 1; i < DexRegions().size(); i++)
    {
        const DexRegion& r = DexRegions()[i];
        if (sp >= r.first && sp <= r.last) return ch.regionsOff.count(r.name) == 0;
    }
    return true;
}
inline void DexCount(const CombinedDex& d, const DexRegion& r, int& seen, int& caught, int* total = nullptr)
{
    seen = caught = 0;
    int all = 0;
    const bool national = !strcmp(r.name, "National");
    for (int sp = r.first; sp <= r.last && sp < (int)d.seen.size(); sp++)
    {
        if (national && !DexCounted(sp)) continue;
        all++;
        seen += d.seen[sp];
        caught += d.caught[sp];
    }
    if (total) *total = all;
}
// A species' state: 2 caught, 1 seen, 0 neither; and whether SHOW lets it through.
inline int DexState(const CombinedDex& d, int sp) { return sp < (int)d.caught.size() && d.caught[sp] ? 2 : sp < (int)d.seen.size() && d.seen[sp] ? 1 : 0; }
inline bool DexShown(const CombinedDex& d, int sp)
{
    const int s = DexState(d, sp), show = DexChosen().show;
    const bool owned = sp > 0 && sp < (int)d.owned.size() && d.owned[sp];
    return show == 0 || (show == 1 && s == 0) || (show == 2 && s == 1) || (show == 3 && s == 2) || (show == 4 && owned) || (show == 5 && !owned);
}
// The chosen region's Pokémon as SHOW lets them through (a National list counts only COUNTED regions).
inline std::vector<int> DexList(const DexRegion& r)
{
    const CombinedDex& d = DexNow();
    const bool national = !strcmp(r.name, "National");
    std::vector<int> out;
    for (int sp = r.first; sp <= r.last; sp++)
        if ((!national || DexCounted(sp)) && DexShown(d, sp)) out.push_back(sp);
    return out;
}

// The page's state: 0 the main page, 1 SAVES, 2 a region's Pokémon one by one, 3 REGIONS (which count).
struct DexUiState { int sub = 0; int region = 0; int returnRow = 0; };
inline DexUiState& DexUi() { static DexUiState s; return s; }
enum { DEX_ROW_SAVES, DEX_ROW_REGIONS, DEX_ROW_SHOW, DEX_ROW_VIEW, DEX_FIRST_REGION };

inline int DexPageRows()
{
    const DexUiState& ui = DexUi();
    if (ui.sub == 1) return std::max(1, (int)DexNow().sources.size());
    if (ui.sub == 3) return (int)DexRegions().size() - 1;
    if (ui.sub == 2)
    {
        const std::vector<DexRegion> rr = DexRegionRows();
        return std::max(1, (int)DexList(rr[std::clamp(ui.region, 0, (int)rr.size() - 1)]).size());
    }
    return DEX_FIRST_REGION + (int)DexRegionRows().size();
}
inline std::vector<std::string> DexActions(int row)
{
    const DexUiState& ui = DexUi();
    if (ui.sub != 0) return {}; // (SAVES, REGIONS: A turns a row on or off)
    if (row == DEX_ROW_SHOW) return { "All", "Unseen", "Seen", "Caught", "Owned", "Not Owned" };
    if (row == DEX_ROW_VIEW) return { "Grid", "List" };
    return {};
}
// A on a row: SAVES and REGIONS open their pages, a region its Pokémon; SHOW and VIEW go to their next choice
// (so a tap does it too).
inline bool DexEnter(int row)
{
    DexUiState& ui = DexUi();
    GlassFocus& F = Focus();
    if (ui.sub == 1)
    {
        // (A on a save: counted or not, as its action does.)
        const CombinedDex& d = DexNow();
        if (row >= 0 && row < (int)d.sources.size() && d.sources[row].problem != "A ROM hack")
        {
            DexChoices& ch = DexChosen();
            const std::string& p = d.sources[row].path;
            if (ch.savesOff.count(p)) ch.savesOff.erase(p); else ch.savesOff.insert(p);
            DexSave();
            Hub().version++;
        }
        return true;
    }
    if (ui.sub == 3)
    {
        if (row >= 0 && row + 1 < (int)DexRegions().size())
        {
            DexChoices& ch = DexChosen();
            const std::string r = DexRegions()[row + 1].name;
            if (ch.regionsOff.count(r)) ch.regionsOff.erase(r); else ch.regionsOff.insert(r);
            DexSave();
            Hub().version++;
        }
        return true;
    }
    if (ui.sub == 2) return true; // (the entry is shown already)
    if (row == DEX_ROW_SHOW) { DexChosen().show = (DexChosen().show + 1) % 6; DexSave(); Hub().version++; return true; }
    if (row == DEX_ROW_VIEW) { DexChosen().view = 1 - DexChosen().view; DexSave(); Hub().version++; return true; }
    if (row == DEX_ROW_REGIONS) { ui.sub = 3; ui.returnRow = row; F.prow = 0; F.pact = -1; F.rScroll = 0; Hub().version++; return true; }
    if (row == DEX_ROW_SAVES) { ui.sub = 1; ui.returnRow = row; F.prow = 0; F.pact = -1; F.rScroll = 0; Hub().version++; return true; }
    if (row >= DEX_FIRST_REGION)
    {
        ui.region = row - DEX_FIRST_REGION;
        ui.returnRow = row;
        ui.sub = 2; F.prow = 0; F.pact = -1; F.rScroll = 0; Hub().version++;
        return true;
    }
    return false;
}
inline std::string DexDo(int row, int act)
{
    DexChoices& ch = DexChosen();
    DexUiState& ui = DexUi();
    if (ui.sub == 1 || ui.sub == 3) { DexEnter(row); return ""; }
    if (row == DEX_ROW_SHOW && act >= 0 && act <= 5) { ch.show = act; DexSave(); Hub().version++; return ""; }
    if (row == DEX_ROW_VIEW && act >= 0 && act <= 1) { ch.view = act; DexSave(); Hub().version++; return ""; }
    return "";
}
// B: SAVES or a region back to the main page, on the row that opened it. False on the main page.
inline void DexOpen() { DexUi() = DexUiState(); }
inline bool DexBack()
{
    DexUiState& ui = DexUi();
    if (ui.sub == 0) return false;
    GlassFocus& F = Focus();
    ui.sub = 0; F.prow = ui.returnRow; F.pact = -1; F.rScroll = 0; Hub().version++;
    return true;
}

// Each Pokémon's icon, as Move Pokémon shows it, kept once made (empty: none in the ROM found).
inline const std::vector<uint32_t>& DexIcon(int species)
{
    static std::map<int, std::vector<uint32_t>> cache;
    auto it = cache.find(species);
    if (it != cache.end()) return it->second;
    std::vector<uint32_t> ic;
    if (!MonIcon(species, false, ic)) ic.clear();
    return cache.emplace(species, std::move(ic)).first->second;
}
// An icon as caught (as it is), seen (darker), a shadow (black: the entry of one only seen) or
// neither (a faint shape).
inline void DrawDexIcon(Canvas& c, const std::vector<uint32_t>& ic, int x, int y, int size, int state)
{
    if (ic.size() < 32 * 32 || size <= 0) return;
    for (int j = 0; j < size; j++)
    {
        const int yy = y + j;
        if (yy < 0 || yy >= c.h) continue;
        for (int i = 0; i < size; i++)
        {
            const int xx = x + i;
            if (xx < 0 || xx >= c.w) continue;
            uint32_t p = ic[(size_t)(j * 32 / size) * 32 + (i * 32 / size)];
            if (!(p >> 24)) continue;
            uint32_t& dst = c.px[(size_t)yy * c.w + xx];
            if (state == 2) dst = p | 0xFF000000u;
            else if (state == 1)
                dst = 0xFF000000u | (((p >> 16) & 0xFF) * 11 / 20) << 16 | (((p >> 8) & 0xFF) * 11 / 20) << 8 | ((p & 0xFF) * 11 / 20);
            else if (state == 3) dst = 0xFF0A0C10u;
            else
            {
                // (a faint silhouette: the background lightened a little)
                const uint32_t d = dst;
                dst = 0xFF000000u | (((d >> 16) & 0xFF) * 3 / 4 + 0x18) << 16 | (((d >> 8) & 0xFF) * 3 / 4 + 0x18) << 8 | ((d & 0xFF) * 3 / 4 + 0x18);
            }
        }
    }
}

// A species' Pokédex text, from the player's own DS ROMs (Black 2, White 2, Black, White first: the most
// Pokémon; then Platinum, HeartGold, SoulSilver); "" if none has it. Read once, the first time it's asked.
// (The message banks are the ones PR #169 by Coolman4128 found.)
inline const std::string& DexText(int species)
{
    static bool loaded = false;
    static std::vector<std::string> text(1024);
    if (!loaded)
    {
        loaded = true;
        for (int generation : { 5, 4 })
            for (const Game& game : RomList())
            {
                if (!game.known || game.platform != DS || IsHack(game) || game.code.size() < 4) continue;
                const std::string family = game.code.substr(0, 3);
                const bool hg = family == "IPG" || family == "IPK", pt = family == "CPU";
                const bool bw = family == "IRB" || family == "IRA", b2 = family == "IRE" || family == "IRD";
                if ((generation == 5 && !bw && !b2) || (generation == 4 && !hg && !pt)) continue;
                FILE* f = fopen(game.rom.c_str(), "rb");
                if (!f) continue;
                const auto messages = Companion::Narc(RomFileFrom(f, generation == 5 ? "a/0/0/2" : hg ? "a/0/2/7" : "msgdata/pl_msg.narc"));
                fclose(f);
                const int bank = b2 ? 442 : bw ? 235 : hg ? (family == "IPG" ? 804 : 803) : 706;
                if (bank >= (int)messages.size()) continue;
                const std::vector<std::string> t = Companion::Text(messages[bank], generation == 5);
                for (int sp = 1; sp < (int)t.size() && sp < (int)text.size() && sp <= (generation == 5 ? 649 : 493); sp++)
                {
                    if (!text[sp].empty() || t[sp].empty()) continue;
                    std::istringstream words(t[sp]);
                    std::string w, out;
                    while (words >> w) out += (out.empty() ? "" : " ") + w; // (the cartridge's line breaks taken out)
                    text[sp] = out;
                }
            }
    }
    static const std::string none;
    return species > 0 && species < (int)text.size() ? text[species] : none;
}
// WHERE TO CATCH (PKHeX's encounter database idea, our own code on the game's own data): for each of the player's own
// DS games (Gen 4 and 5, the games themselves, not hacks: a hack's places may be its own), every place whose wild
// encounters have the species, by how and at what levels, read from the ROM's encounter tables as the companion reads
// them (Companion::Metadata::WhereToFind). The ROMs are read once, on a thread of their own, so the Pokedex never waits;
// until then the entry says it is looking.
struct DexWild { std::string game, place, method; int low = 0, high = 0; };
// (The reading's thread. On the Switch with a stack of 4 MB: a thread's own is too small for the companion's reader, and
// the program ended when a Pokémon's entry was opened. Throws when no thread can be had.)
inline void DexBgThread(std::function<void()> job)
{
#ifdef __SWITCH__
    std::function<void()>* p = new std::function<void()>(std::move(job));
    pthread_attr_t a;
    pthread_attr_init(&a);
    pthread_attr_setstacksize(&a, 4u << 20);
    pthread_t t;
    const int rc = pthread_create(&t, &a, [](void* q) -> void* { std::function<void()>* f = (std::function<void()>*)q; (*f)(); delete f; return nullptr; }, p);
    pthread_attr_destroy(&a);
    if (rc != 0) { delete p; throw 0; }
    pthread_detach(t);
#else
    std::thread t(std::move(job));
    if (getenv("SSR_DEX_WAIT")) t.join(); else t.detach(); // (tests: the picture with them read)
#endif
}
struct DexWildSet { std::mutex m; bool started = false, ready = false; int games = 0; std::vector<std::vector<DexWild>> by; };
inline DexWildSet& DexWildAll() { static DexWildSet s; return s; }
// WHERE TO CATCH in the 3DS games (X and Y, Omega Ruby and Alpha Sapphire, Sun to Ultra Moon), read from the game's
// RomFS as pk3DS reads it. Gen 6: the encounter GARC's first file is the zones (56 bytes each, the met location at 0x1C,
// 9 bits), then a file a zone with its table (X and Y: 94 slots at [0x10]+0x10, grass and flowers and rough ground,
// surf, rock smash, three rods, hordes; Omega Ruby and Alpha Sapphire: 61 at [0x10]+0xE, grass, tall grass, swarm,
// surf, rock smash, three rods, hordes). Gen 7: zones (0x54 bytes, the location at 0x1C) mapped to areas through the
// world data, each area's tables packed "EA", a day and a night table each, levels for the table, the first ten
// slots the ones met in the wild. Places named by the met location, in the player's language.
struct DexCtrFind { int species, low, high; std::string place, method; };
inline std::vector<DexCtrFind> DexCtrWild(const std::string& path, const std::string& lang)
{
    using namespace Icons3ds;
    std::vector<DexCtrFind> out;
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return out;
    std::vector<uint8_t> h, n, iv, l3;
    RomFs fs;
    fs.f = f;
    uint32_t title = 0;
    auto garc = [&](const char* p) {
        uint64_t off = 0, size = 0;
        std::vector<uint8_t> all;
        if (!fs.Find(p, off, size) || size > (64u << 20) || !ReadAt(f, off, (size_t)size, all)) return std::vector<std::vector<uint8_t>>();
        std::vector<std::vector<uint8_t>> v = GarcFiles(all);
        for (auto& x : v) if (!x.empty() && x[0] == 0x11) { std::vector<uint8_t> u = Lz11Big(x); if (!u.empty()) x = std::move(u); }
        return v;
    };
    // (A GARC's file table, and then a file at a time: Ultra Sun's encounter GARC is 480 MB, each area's map models in it.)
    struct Lazy { uint64_t base = 0; uint32_t dataOff = 0, count = 0, hs = 0, fb = 0; std::vector<uint8_t> head; };
    auto lazy = [&](const char* p) {
        Lazy g;
        uint64_t off = 0, size = 0;
        std::vector<uint8_t> h0;
        if (!fs.Find(p, off, size) || size < 0x1C || !ReadAt(f, off, 0x1C, h0) || memcmp(h0.data(), "CRAG", 4)) return g;
        const uint32_t dOff = U32(h0.data() + 0x10);
        if (dOff < 0x1C || dOff > (4u << 20) || dOff > size || !ReadAt(f, off, dOff, g.head)) return g;
        g.base = off; g.dataOff = dOff; g.hs = U32(g.head.data() + 4);
        if (g.hs + 12 > g.head.size() || memcmp(g.head.data() + g.hs, "OTAF", 4)) return g;
        g.fb = g.hs + U32(g.head.data() + g.hs + 4);
        if (g.fb + 12 > g.head.size() || memcmp(g.head.data() + g.fb, "BTAF", 4)) return g;
        g.count = U16(g.head.data() + g.hs + 8);
        if (g.hs + 12 + (size_t)g.count * 4 > g.head.size()) g.count = 0;
        return g;
    };
    auto lazyGet = [&](const Lazy& g, uint32_t i) {
        std::vector<uint8_t> out;
        if (i >= g.count) return out;
        const size_t e = g.fb + 12 + U32(g.head.data() + g.hs + 12 + i * 4);
        if (e + 16 > g.head.size() || !(U32(g.head.data() + e) & 1)) return out;
        const uint32_t st = U32(g.head.data() + e + 4), en = U32(g.head.data() + e + 8);
        if (en <= st || en - st > (16u << 20) || !ReadAt(f, g.base + g.dataOff + st, en - st, out)) return std::vector<uint8_t>();
        if (!out.empty() && out[0] == 0x11) { std::vector<uint8_t> u = Lz11Big(out); if (!u.empty()) out = std::move(u); }
        return out;
    };
    bool good = false;
    do
    {
        if (!ReadAt(f, 0, 0x200, h) || memcmp(h.data() + 0x100, "NCSD", 4)) break;
        const uint64_t p0 = (uint64_t)U32(h.data() + 0x120) * 0x200;
        if (!ReadAt(f, p0, 0x200, n) || memcmp(n.data() + 0x100, "NCCH", 4)) break;
        title = U32(n.data() + 0x118);
        const uint64_t rfo = p0 + (uint64_t)U32(n.data() + 0x1B0) * 0x200;
        if (!ReadAt(f, rfo, 0x60, iv) || memcmp(iv.data(), "IVFC", 4)) break;
        const uint32_t master = U32(iv.data() + 8), bs = U32(iv.data() + 0x4C);
        if (bs > 20) break;
        const uint64_t l3o = rfo + ((0x60 + master + (1u << bs) - 1) & ~(uint64_t)((1u << bs) - 1));
        if (!ReadAt(f, l3o, 0x28, l3)) break;
        const uint32_t dmo = U32(l3.data() + 0xC), dms = U32(l3.data() + 0x10), fmo = U32(l3.data() + 0x1C), fms = U32(l3.data() + 0x20), fdo = U32(l3.data() + 0x24);
        if (dms > (8u << 20) || fms > (8u << 20) || !ReadAt(f, l3o + dmo, dms, fs.dirs) || !ReadAt(f, l3o + fmo, fms, fs.files)) break;
        fs.data = l3o + fdo;
        good = true;
    } while (false);
    if (getenv("SSR_CTR_TEST")) fprintf(stderr, "[dex] ctr test: romfs %d, title %08x\n", (int)good, title);
    if (!good) { fclose(f); return out; }
    auto g16 = [](const std::vector<uint8_t>& b, size_t o) { return o + 2 <= b.size() ? (int)(b[o] | b[o + 1] << 8) : -1; };
    auto g32 = [](const std::vector<uint8_t>& b, size_t o) { return o + 4 <= b.size() ? (uint32_t)(b[o] | b[o + 1] << 8 | b[o + 2] << 16 | (uint32_t)b[o + 3] << 24) : 0u; };
    std::map<std::tuple<int, std::string, std::string>, std::pair<int, int>> merged;
    auto add = [&](int sp, const std::string& place, const char* how, int lo, int hi) {
        if (sp <= 0 || sp > 807 || place.empty() || lo <= 0) return;
        auto& lv = merged[std::make_tuple(sp, place, std::string(how))];
        lv = lv.first ? std::make_pair(std::min(lv.first, lo), std::max(lv.second, hi)) : std::make_pair(lo, std::max(lo, hi));
    };
    const std::vector<std::vector<uint8_t>> personal7 = garc("a/0/1/7");
    if (personal7.size() > 800 && personal7[1].size() == 84)
    {
        // (Sun and Ultra Sun read the first encounter GARC, Moon and Ultra Moon the second.)
        const bool second = title == 0x00175E00u || title == 0x001B5100u;
        const Lazy ed = lazy(second ? "a/0/8/3" : "a/0/8/2");
        const std::vector<std::vector<uint8_t>> zd = garc("a/0/7/7"), wd = garc("a/0/9/1");
        if (zd.size() >= 2 && !wd.empty() && ed.count >= 11)
        {
            auto mini = [&](const std::vector<uint8_t>& b, char a0, char a1) {
                std::vector<std::vector<uint8_t>> r;
                if (b.size() < 4 || b[0] != (uint8_t)a0 || b[1] != (uint8_t)a1) return r;
                const int cnt = g16(b, 2);
                for (int i = 0; i < cnt; i++)
                {
                    const uint32_t s = g32(b, 4 + 4 * i), e = g32(b, 8 + 4 * i);
                    r.push_back(s <= e && e <= b.size() ? std::vector<uint8_t>(b.begin() + s, b.begin() + e) : std::vector<uint8_t>());
                }
                return r;
            };
            std::vector<std::vector<uint8_t>> worlds;
            for (const auto& w : wd) { auto m = mini(w, 'W', 'D'); worlds.push_back(m.empty() ? std::vector<uint8_t>() : m[0]); }
            const std::vector<uint8_t>& zones = zd[0];
            const std::vector<uint8_t>& worldOf = zd[1];
            const int nz = (int)(zones.size() / 0x54), areas = (int)(ed.count / 11);
            std::vector<std::vector<std::string>> areaPlaces(areas);
            std::vector<std::map<std::string, int>> areaCount(areas);
            for (int z = 0; z < nz; z++)
            {
                const int wi = g16(worldOf, z * 2);
                if (wi < 0 || wi >= (int)worlds.size()) continue;
                const std::vector<uint8_t>& w = worlds[wi];
                int area = -1;
                for (size_t o = g32(w, 8); o + 4 <= w.size(); o += 4) if (g16(w, o) == z) { area = g16(w, o + 2); break; }
                if (area < 0 || area >= areas) continue;
                const std::string nm = PokemonHub::LocationName(7, (int)g32(zones, z * 0x54 + 0x1C), lang);
                if (!nm.empty()) areaCount[area][nm]++;
            }
            for (int a = 0; a < areas; a++)
            {
                int most = 0;
                for (const auto& kv : areaCount[a]) if (kv.second > most) { most = kv.second; areaPlaces[a] = { kv.first }; }
                if (areaPlaces[a].empty()) continue;
                for (const auto& t : mini(lazyGet(ed, 9 + 11 * a), 'E', 'A'))
                    for (int half = 0; half < 2; half++)
                    {
                        const size_t base = half ? 0x168 : 4;
                        if (t.size() < base + 0xC + 40) continue;
                        const int lo = t[base], hi = t[base + 1];
                        if (const char* dsp = getenv("SSR_CTR_DUMP"))
                            for (int s = 0; s < 66 && base + 0xC + 4 * s + 4 <= t.size(); s++)
                                if ((int)(g32(t, base + 0xC + 4 * s) & 0x7FF) == atoi(dsp)) fprintf(stderr, "[dex] 3ds dump: area %d (%s) %s slot %d Lv %d-%d\n", a, areaPlaces[a][0].c_str(), half ? "night" : "day", s, lo, hi);
                        // (Ten slots met in the wild, then the ones that come when a wild Pokémon calls for help: seven sets of ten
                        // and six more at 0x14C.)
                        for (int s = 0; s < 80; s++)
                        {
                            const int sp = (int)(g32(t, base + 0xC + 4 * s) & 0x7FF);
                            for (const std::string& pl : areaPlaces[a]) add(sp, pl, s < 10 ? "WILD" : "SOS BATTLE", lo, hi);
                        }
                        for (int s = 0; s < 6 && base + 0x14C + 4 * s + 4 <= t.size(); s++)
                            for (const std::string& pl : areaPlaces[a]) add((int)(g32(t, base + 0x14C + 4 * s) & 0x7FF), pl, "SOS BATTLE", lo, hi);
                    }
            }
        }
    }
    else
    {
        const std::vector<std::vector<uint8_t>> p6 = garc("a/1/9/5");
        const bool oras = p6.size() > 700 && p6[1].size() == 80;
        const std::vector<std::vector<uint8_t>> ed = garc(oras ? "a/0/1/3" : "a/0/1/2");
        const std::vector<uint8_t>* zp = nullptr;
        if (getenv("SSR_CTR_TEST")) fprintf(stderr, "[dex] ctr test: gen 6, oras %d (personal %zu, %zu), %zu files\n", (int)oras, p6.size(), p6.size() > 1 ? p6[1].size() : 0, ed.size());
        for (const auto& x : ed) if (!x.empty() && x.size() % 56 == 0 && x.size() / 56 + 4 >= ed.size() && x.size() / 56 <= ed.size()) zp = &x;
        if (ed.size() > 2 && zp)
        {
            const std::vector<uint8_t>& zones = *zp;
            static const int xyGroups[][2] = { { 60, 0 }, { 5, 1 }, { 5, 2 }, { 9, 3 }, { 15, 4 } };
            static const int orGroups[][2] = { { 24, 0 }, { 3, 5 }, { 5, 1 }, { 5, 2 }, { 9, 3 }, { 15, 4 } };
            static const char* const hows[] = { "GRASS", "SURF", "ROCK SMASH", "FISHING", "HORDE", "SWARM" };
            for (size_t k = 0; k < ed.size(); k++)
            {
                const std::vector<uint8_t>& b = ed[k];
                if (b.size() < 0x18 || b[0] != 'Z' || b[1] != 'O') continue; // (a zone's pack)
                const uint32_t off = g32(b, 0x10) + (oras ? 0xE : 0x10), next = g32(b, 0x14);
                const uint32_t len = oras ? 0xF6 : 0x178;
                if (off + len > b.size() || next < off || next - off < len) continue; // (shorter: no encounters on this map)
                const size_t z = k * 56 + 0x1C;
                if (z + 2 > zones.size()) continue;
                const std::string place = PokemonHub::LocationName(6, zones[z] | (zones[z + 1] & 1) << 8, lang);
                int slot = 0;
                const auto& groups = oras ? std::vector<std::pair<int, int>>{ { 24, 0 }, { 3, 5 }, { 5, 1 }, { 5, 2 }, { 9, 3 }, { 15, 4 } }
                                          : std::vector<std::pair<int, int>>{ { 60, 0 }, { 5, 1 }, { 5, 2 }, { 9, 3 }, { 15, 4 } };
                for (const auto& gp : groups)
                    for (int s = 0; s < gp.first; s++, slot++)
                    {
                        const size_t o = off + slot * 4;
                        add(g16(b, o) & 0x7FF, place, hows[gp.second], b[o + 2], b[o + 3]);
                    }
            }
            (void)xyGroups; (void)orGroups;
        }
    }
    fclose(f);
    for (const auto& kv : merged) out.push_back({ std::get<0>(kv.first), kv.second.first, kv.second.second, std::get<1>(kv.first), std::get<2>(kv.first) });
    return out;
}
inline const std::vector<DexWild>* DexWhere(int species, int* games = nullptr)
{
    DexWildSet& w = DexWildAll();
    std::vector<std::pair<std::string, std::string>> roms; // (its name, its file)
    bool start = false;
    {
        std::lock_guard<std::mutex> l(w.m);
        if (!w.started)
        {
            w.started = start = true;
            std::vector<std::string> fams;
            for (const Game& g : RomList())
            {
                if (!g.known || (g.platform != DS && g.platform != GBA && g.platform != N3DS) || IsHack(g) || (g.code.size() < 4 && g.platform != N3DS)) continue;
                const std::string f = g.code.size() >= 3 ? g.code.substr(0, 3) : ShortName(g);
                // (A 3DS game on the Switch is a native port: its game.3ds is in its folder beside the .nro.)
                std::string romFile = g.rom;
                if (g.platform == N3DS)
                {
                    std::string low = romFile;
                    for (char& ch : low) ch = (char)tolower((unsigned char)ch);
                    if (low.size() < 4 || (low.compare(low.size() - 4, 4, ".3ds") != 0 && low.compare(low.size() - 4, 4, ".cci") != 0))
                    {
                        std::error_code ec;
                        const std::string dir = !g.folder.empty() ? g.folder : romFile.substr(0, romFile.find_last_of("/\\") == std::string::npos ? 0 : romFile.find_last_of("/\\"));
                        if (std::filesystem::is_regular_file(std::filesystem::u8path(dir + "/game.3ds"), ec)) romFile = dir + "/game.3ds";
                        else continue;
                    }
                }
                if (f != "IPK" && f != "IPG" && f != "CPU" && f != "ADA" && f != "APA" && f != "IRB" && f != "IRA" && f != "IRE" && f != "IRD" &&
                    f != "AXV" && f != "AXP" && f != "BPE" && f != "BPR" && f != "BPG" && g.platform != N3DS) continue;
                // (One of each game: HeartGold in two languages has the same places; the first in the list is read.)
                bool dup = false;
                for (const std::string& had : fams) if (had == f) dup = true;
                fams.push_back(f);
                if (!dup && roms.size() < 12) roms.push_back({ ShortName(g), romFile });
            }
            w.games = (int)roms.size();
        }
    }
    if (start && getenv("SSR_CTR_TEST")) // (tests: a 3DS ROM's wild Pokémon, read only; SSR_CTR_SP the species to show)
    {
        const std::vector<DexCtrFind> v = DexCtrWild(getenv("SSR_CTR_TEST"), "en");
        const int want = getenv("SSR_CTR_SP") ? atoi(getenv("SSR_CTR_SP")) : 0;
        fprintf(stderr, "[dex] ctr test: %zu places\n", v.size());
        for (const DexCtrFind& d : v) if (d.species == want) fprintf(stderr, "[dex] ctr test: %s, %s, Lv %d-%d\n", d.place.c_str(), d.method.c_str(), d.low, d.high);
    }
    if (start && getenv("SSR_ROAMER_TEST")) // (tests: save|rom, read only)
    {
        const std::string t = getenv("SSR_ROAMER_TEST");
        const SvRoamer ro = SavesRoamer(t.substr(0, t.find('|')), t.substr(t.find('|') + 1));
        fprintf(stderr, "[hub] roamer test: species %d, Lv %d, HP %d, roaming %d\n", ro.species, ro.level, ro.hp, (int)ro.active);
    }
    if (start && getenv("SSR_HOF_TEST")) // (tests: a GBA save's Hall of Fame, read only)
    {
        const auto teams = SavesHallOfFame(getenv("SSR_HOF_TEST"));
        fprintf(stderr, "[hub] hof test: %zu teams\n", teams.size());
        for (size_t t = 0; t < teams.size() && t < 3; t++) { std::string l; for (const auto& m : teams[t]) l += " " + std::to_string(m.species) + "/" + std::to_string(m.level); fprintf(stderr, "[hub] hof test:%s\n", l.c_str()); }
    }
    if (start && getenv("SSR_GB_TEST")) // (tests: "a;b;c": each described, a's first Pokemon checked against b, b's against c...; copies only)
    {
        std::vector<std::string> ps;
        const std::string all = getenv("SSR_GB_TEST");
        for (size_t a = 0; a < all.size();) { size_t b = all.find(';', a); if (b == std::string::npos) b = all.size(); ps.push_back(all.substr(a, b - a)); a = b + 1; }
        for (size_t k = 0; k < ps.size(); k++)
            fprintf(stderr, "[hub] gb test: %s: %s\n", ps[k].substr(ps[k].find_last_of("/\\") + 1).c_str(), PokemonHub::GbSelfTest(ps[k], k + 1 < ps.size() ? ps[k + 1] : std::string()).c_str());
    }
    if (start && getenv("SSR_EXTRAS_TEST")) // (tests: flags flipped and back, Day Care, Hall of Fame, roamers; copies only)
    {
        (void)HubGames(); // (the hacks' ROMs told to the Hub, as the app has done before its saves page)
        const std::string all = getenv("SSR_EXTRAS_TEST");
        for (size_t a = 0; a < all.size();)
        {
            size_t b = all.find(';', a);
            if (b == std::string::npos) b = all.size();
            std::string p = all.substr(a, b - a);
            const std::string fn = p.substr(p.find_last_of("/\\") + 1);
            for (const HubGame& hg : HubGames()) if (hg.path.substr(hg.path.find_last_of("/\\") + 1) == fn && hg.path != p) { fprintf(stderr, "[hub] extras test: as the Hub's %s\n", hg.path.c_str()); p = hg.path; }
            fprintf(stderr, "[hub] extras test: %s: %s\n", fn.c_str(), PokemonHub::ExtrasSelfTest(p).c_str());
            a = b + 1;
        }
    }
    if (start && getenv("SSR_EXTRAS_EGG")) // (tests: an egg made ready, on a copy)
    {
        const std::string all = getenv("SSR_EXTRAS_EGG");
        for (size_t a = 0; a < all.size();)
        {
            size_t b = all.find(';', a);
            if (b == std::string::npos) b = all.size();
            const std::string p = all.substr(a, b - a);
            fprintf(stderr, "[hub] extras egg: %s: %s\n", p.substr(p.find_last_of("/\\") + 1).c_str(), PokemonHub::DaycareSelfTest(p).c_str());
            a = b + 1;
        }
    }
    if (start && getenv("SSR_EGG_TEST")) fprintf(stderr, "[hub] egg test: %s\n", PokemonHub::EggSelfTest(getenv("SSR_EGG_TEST")).c_str()); // (tests)
    if (start && getenv("SSR_LEGAL_SUM")) // (tests: the move check's tables of every DS game, LegalMeta)
        for (const Game& g : RomList()) if (g.known && g.platform == DS) LegalMeta(g);
    if (start)
    try
    {
        const std::string lang = HubLangCode();
        DexBgThread([roms, lang] {
            std::vector<std::vector<DexWild>> by(1024);
            for (const auto& r : roms)
            try
            {
                // (Each ROM made small first, DexSmallRom; never an exception out of this thread, which would close the program.)
                FILE* f = fopen(r.second.c_str(), "rb");
                if (!f) continue;
                struct Shut { FILE*& f; ~Shut() { if (f) fclose(f); } } shut{ f };
                fseek(f, 0, SEEK_END);
                const long n = ftell(f);
                fseek(f, 0, SEEK_SET);
                const auto t0 = std::chrono::steady_clock::now();
                {
                    // (A 3DS game: its RomFS's files, DexCtrWild.)
                    uint8_t ch[0x104];
                    if (fread(ch, 1, sizeof ch, f) == sizeof ch && !memcmp(ch + 0x100, "NCSD", 4))
                    {
                        fclose(f); f = nullptr;
                        const std::vector<DexCtrFind> finds = DexCtrWild(r.second, lang);
                        for (const DexCtrFind& d : finds) if (d.species > 0 && d.species < (int)by.size()) by[d.species].push_back({ r.first, d.place, d.method, d.low, d.high });
                        fprintf(stderr, "[dex] where to catch: %s, %zu places (3DS, %lld ms)\n", r.first.c_str(), finds.size(),
                                (long long)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count());
                        continue;
                    }
                    fseek(f, 0, SEEK_SET);
                }
                {
                    // (A GBA game: 32 MB at most, read whole, its own tables, DexGbaWild.)
                    uint8_t gh[0xC0];
                    if (n <= (32L << 20) && fread(gh, 1, sizeof gh, f) == sizeof gh && gh[0xB2] == 0x96)
                    {
                        std::vector<uint8_t> gba((size_t)n);
                        const bool okG = fseek(f, 0, SEEK_SET) == 0 && fread(gba.data(), 1, gba.size(), f) == gba.size();
                        fclose(f); f = nullptr;
                        if (!okG) continue;
                        const std::vector<DexGbaFind> finds = DexGbaWild(gba);
                        for (const DexGbaFind& d : finds) if (d.species > 0 && d.species < (int)by.size()) by[d.species].push_back({ r.first, d.place, d.method, d.low, d.high });
                        fprintf(stderr, "[dex] where to catch: %s, %zu places (GBA, %lld ms)\n", r.first.c_str(), finds.size(),
                                (long long)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count());
                        continue;
                    }
                    fseek(f, 0, SEEK_SET);
                }
                std::vector<uint8_t> rom = getenv("SSR_DEX_WHOLE") ? std::vector<uint8_t>() : DexSmallRom(f, n);
                if (rom.empty() && getenv("SSR_DEX_WHOLE") && n > 0x200 && n < 600L * 1024 * 1024)
                {
                    rom.resize((size_t)n); // (tests: the whole ROM, to compare)
                    if (fseek(f, 0, SEEK_SET) != 0 || fread(rom.data(), 1, rom.size(), f) != rom.size()) rom.clear();
                }
                const bool ok = rom.size() >= 0x200;
                fclose(f); f = nullptr;
                const long long readMs = (long long)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
                const size_t held = rom.size();
                if (!ok) continue;
                const std::string code(rom.begin() + 0xC, rom.begin() + 0x10);
                Companion::Metadata meta;
                meta.Load(rom, code, Companion::ProfileFor(code, rom[0x1E]));
                rom.clear(); rom.shrink_to_fit();
                int found = 0;
                for (int sp = 1; sp < (int)by.size(); sp++)
                    for (const auto& h : meta.WhereToFind(sp)) { by[sp].push_back({ r.first, h.place, h.method, h.low, h.high }); found++; }
                fprintf(stderr, "[dex] where to catch: %s, %d places (%zu MB read in %lld ms)\n", r.first.c_str(), found, held >> 20, readMs);
            }
            catch (const std::exception& e) { fprintf(stderr, "[dex] where to catch: %s left out (%s)\n", r.first.c_str(), e.what()); }
            catch (...) { fprintf(stderr, "[dex] where to catch: %s left out\n", r.first.c_str()); }
            DexWildSet& all = DexWildAll();
            { std::lock_guard<std::mutex> l2(all.m); all.by = std::move(by); all.ready = true; }
            { HubState& h = Hub(); std::lock_guard<std::mutex> l3(h.m); h.version++; }
        });
    }
    catch (...) // (no thread to be had: the entry says it found nothing, never the program closed)
    {
        fprintf(stderr, "[dex] where to catch: no thread\n");
        std::lock_guard<std::mutex> l(w.m);
        w.by.assign(1024, {}); w.ready = true;
    }
    std::lock_guard<std::mutex> l(w.m);
    if (games) *games = w.games;
    if (!w.ready) return nullptr;
    static const std::vector<DexWild> none;
    return species > 0 && species < (int)w.by.size() ? &w.by[species] : &none;
}
// (A method as the companion names it, GRASS or OLD ROD: as a word of the app's, translated.)
inline std::string DexWildMethod(std::string m)
{
    // (The same grass by time of day, or swapped in by the clock, is grass; a GBA game in slot 2 said plainly.)
    for (const char* t : { "MORNING ", "DAY ", "NIGHT " }) if (m.rfind(t, 0) == 0 && m.find("GRASS") != std::string::npos) m = m.substr(strlen(t));
    if (m == "TIME REPLACEMENT") m = "GRASS";
    if (m == "GRASS / CAVE") m = "GRASS";
    if (m == "POKE RADAR") return LauncherText::Tr("Pok\xC3\xA9 Radar");
    if (m == "GBA SLOT") return LauncherText::Tr("With A GBA Game");
    if (m == "SOS BATTLE") return LauncherText::Tr("SOS Battle");
    std::string t;
    bool up = true;
    for (char ch : m) { t += up ? ch : (char)tolower((unsigned char)ch); up = ch == ' ' || ch == '/' || ch == '('; }
    return LauncherText::Tr(t);
}
// The 18 types, as PKSM-Core numbers them.
inline const char* DexTypeName(int t)
{
    static const char* const n[] = { "Normal", "Fighting", "Flying", "Poison", "Ground", "Rock", "Bug", "Ghost", "Steel",
                                     "Fire", "Water", "Grass", "Electric", "Psychic", "Ice", "Dragon", "Dark", "Fairy" };
    return t >= 0 && t < 18 ? n[t] : "";
}
inline uint32_t DexTypeColour(int t)
{
    static const uint32_t c[] = { 0xFFA8A878, 0xFFC03028, 0xFFA890F0, 0xFFA040A0, 0xFFE0C068, 0xFFB8A038, 0xFFA8B820, 0xFF705898, 0xFFB8B8D0,
                                  0xFFF08030, 0xFF6890F0, 0xFF78C850, 0xFFF8D030, 0xFFF85888, 0xFF98D8D8, 0xFF7038F8, 0xFF705848, 0xFFEE99AC };
    return t >= 0 && t < 18 ? c[t] : 0x40FFFFFFu;
}

// A region's Pokémon as SHOW and VIEW say, in the box (x, y, w, h): a grid of icons, or a list of
// numbers and names in columns. `sel` (a National number, 0 none) is ringed.
inline void DrawDexSpecies(Canvas& c, float u, const std::vector<int>& list, int x, int y, int w, int h, int sel)
{
    const CombinedDex& d = DexNow();
    const uint32_t text = Menu::GlassText, hint = Menu::GlassHint;
    if (list.empty()) { GT(c, x, y + 14 * u, "None to show", 14 * u, hint, false); return; }
    const int total = (int)list.size();
    if (DexChosen().view == 0)
    {
        // (Tiles, as Pokémon HOME and the living-dex trackers show them: the largest that fit them all, up to 64.
        // Caught: the icon on a lit tile. Seen: the icon dimmed. Not seen: an empty tile with its number.)
        const int gap = std::max(2, (int)(4 * u));
        int size = (int)(64 * u);
        while (size > (int)(14 * u))
        {
            const int cols = std::max(1, (w + gap) / (size + gap)), rowsNeeded = (total + cols - 1) / cols;
            if (rowsNeeded * (size + gap) - gap <= h) break;
            size--;
        }
        const int cols = std::max(1, (w + gap) / (size + gap)), x0 = x + (w - (cols * (size + gap) - gap)) / 2;
        const bool numbers = size >= (int)(34 * u);
        for (int k = 0; k < total; k++)
        {
            const int sp = list[k], state = DexState(d, sp);
            const int tx = x0 + (k % cols) * (size + gap), ty = y + (k / cols) * (size + gap);
            if (ty + size > y + h) break;
            const uint32_t fill = state == 2 ? 0x2EFFFFFFu : state == 1 ? 0x16FFFFFFu : 0x0BFFFFFFu;
            Glass::Round(c, tx, ty, size, size, size * 0.22f, fill, sp == sel ? Glass::ChosenEdge() : 0, sp == sel ? 1.5f * u : 0);
            if (state == 0)
            {
                if (numbers)
                {
                    const std::string num = std::to_string(sp);
                    GT(c, tx + (size - GW(num, 10 * u, false)) / 2, ty + size / 2, num, 10 * u, 0x55FFFFFFu, false);
                }
                continue;
            }
            const std::vector<uint32_t>& ic = DexIcon(sp);
            const int is = std::max(8, size * 7 / 8), io = (size - is) / 2;
            if (!ic.empty()) DrawDexIcon(c, ic, tx + io, ty + io, is, state);
            else Glass::Round(c, tx + size / 3, ty + size / 3, size / 3, size / 3, size / 6.0f, state == 2 ? 0xC0FFFFFFu : 0x60FFFFFFu);
        }
        return;
    }
    // (The list: as many columns of names as fit, a line each.)
    const float fp = 12 * u;
    const int lineH = (int)(20 * u), colW = (int)(170 * u), cols = std::max(1, w / colW), perCol = std::max(1, h / lineH);
    int start = 0;
    if (sel)
        for (int k = 0; k < total; k++)
            if (list[k] == sel) { start = std::max(0, k / perCol - cols + 1) * perCol; break; } // (the chosen one in view)
    for (int k = start; k < total; k++)
    {
        const int slot = k - start, col = slot / perCol;
        if (col >= cols) break;
        const int sp = list[k], state = DexState(d, sp);
        const int lx = x + col * colW, ly = y + (slot % perCol) * lineH + lineH / 2;
        char num[8];
        snprintf(num, sizeof num, "%03d", sp);
        if (sp == sel) Glass::Round(c, lx - (int)(4 * u), ly - lineH / 2, colW - (int)(8 * u), lineH, 6 * u, 0x30FFFFFFu, Glass::ChosenEdge(), 1.0f * u);
        GT(c, lx, ly, num, fp, hint, false);
        const std::string name = state == 0 ? std::string("???") : CleanFont::Title(PokemonHub::DexSpeciesInfo(sp).name);
        GT(c, lx + (int)(36 * u), ly, name, fp, state == 2 ? text : state == 1 ? hint : 0x60FFFFFFu, state == 2);
    }
}

// A completion bar: caught (green) over seen (blue) over the track.
inline void DrawDexBar(Canvas& c, float u, int x, int y, int w, int h, int caught, int seen, int total)
{
    Glass::Round(c, x, y, w, h, h / 2.0f, 0x1FFFFFFFu);
    if (total <= 0) return;
    const int sw = (int)((long long)w * seen / total), cw = (int)((long long)w * caught / total);
    if (sw > 0) Glass::Round(c, x, y, std::max(h, sw), h, h / 2.0f, 0x808CC8FFu);
    if (cw > 0) Glass::Round(c, x, y, std::max(h, cw), h, h / 2.0f, caught == total ? 0xFF8FE3A2u : 0xFF6FD08Cu);
}
// The National Pokédex as the trackers show it: a card for each region, its counts, its bar and some of
// the Pokémon caught there.
// (false: no room for the regions' cards; the caller shows the Pokémon instead of an empty panel.)
inline bool DrawDexOverview(Canvas& c, float u, int x, int y, int w, int h)
{
    const CombinedDex& d = DexNow();
    const DexChoices& ch = DexChosen();
    const uint32_t text = Menu::GlassText, hint = Menu::GlassHint, green = 0xFF8FE3A2u;
    std::vector<DexRegion> rr = DexRegionRows();
    rr.erase(rr.begin()); // (not the National one)
    if (rr.empty()) return false;
    // (Two columns when each is wide enough for a name and its count; three when the cards would be too short.)
    const int gap = (int)(12 * u);
    int cols = w >= (int)(400 * u) ? 2 : 1, rowsN = 0, cw = 0, ch_ = 0;
    for (;; cols++)
    {
        rowsN = ((int)rr.size() + cols - 1) / cols;
        cw = (w - (cols - 1) * gap) / cols;
        ch_ = std::min((int)(104 * u), (h - (rowsN - 1) * gap) / std::max(1, rowsN));
        if (ch_ >= (int)(48 * u) || cols >= 3 || (w - cols * gap) / (cols + 1) < (int)(190 * u)) break;
    }
    if (ch_ < (int)(48 * u) || cw < (int)(150 * u)) return false;
    for (size_t k = 0; k < rr.size(); k++)
    {
        const DexRegion& r = rr[k];
        const int cx = x + (int)(k % cols) * (cw + gap), cy = y + (int)(k / cols) * (ch_ + gap);
        const bool off = ch.regionsOff.count(r.name) > 0;
        int seen, caught, total;
        DexCount(d, r, seen, caught, &total);
        Glass::Round(c, cx, cy, cw, ch_, 14 * u, off ? 0x0CFFFFFFu : 0x16FFFFFFu, 0x26FFFFFFu, 1.0f * u);
        const int px = cx + (int)(14 * u), pw = cw - (int)(28 * u);
        GT(c, px, cy + 20 * u, r.name, 15 * u, off ? hint : text, true);
        const std::string n = std::to_string(caught) + " / " + std::to_string(total) + (total ? "   " + std::to_string(caught * 100 / total) + "%" : std::string());
        GT(c, px + pw - GW(n, 12 * u, true), cy + 20 * u, n, 12 * u, off ? hint : caught == total ? green : text, true);
        DrawDexBar(c, u, px, cy + (int)(34 * u), pw, (int)(6 * u), caught, seen, total);
        if (off) { GT(c, px, cy + 58 * u, "Not Counted", 11 * u, hint, false); continue; }
        // (Some of its Pokémon caught, in a row.)
        const int is = std::min((int)(40 * u), ch_ - (int)(52 * u));
        if (is < (int)(16 * u)) continue;
        int ix = px, shown = 0;
        for (int sp = r.first; sp <= r.last && ix + is <= px + pw; sp++)
        {
            if (DexState(d, sp) != 2) continue;
            const std::vector<uint32_t>& ic = DexIcon(sp);
            if (ic.empty()) continue;
            DrawDexIcon(c, ic, ix, cy + (int)(46 * u), is, 2);
            ix += is + (int)(2 * u); shown++;
        }
        if (!shown) GT(c, px, cy + 62 * u, "None caught yet", 11 * u, hint, false);
    }
    return true;
}

// (Where to catch it, in the player's own DS games: a game a line, its places with how and at what level. Shown for one
// not seen yet too, without its name: it is how to find it. Returns where the next thing goes.)
inline int DrawDexWhere(Canvas& c, float u, int sp, int x, int yy, int w, int bottomY)
{
    const uint32_t text = Menu::GlassText;
    const int y = 0, h = bottomY;
        int games = 0;
        const std::vector<DexWild>* wild = DexWhere(sp, &games);
        if (games > 0 && yy < y + h - (int)(60 * u))
        {
            GT(c, x, yy + 8 * u, "Where To Catch", 12 * u, 0xFFF2C46Bu, true);
            yy += (int)(18 * u);
            const uint32_t hintC = Menu::GlassHint, gameC = 0xFF8CC8FFu;
            if (!wild || wild->empty())
            {
                GT(c, x, yy + 8 * u, LauncherText::Tr(!wild ? "Reading your games..." : "Not in the wild in your games."), 12 * u, text, false);
                yy += (int)(17 * u);
            }
            else
            {
                // (Each game in a row of its own: its name in a column, then its places, the earliest first, as many as one
                // line holds and how many more; under them, how it is found and at what levels. The three rods are fishing.)
                struct Place { std::string name; int low = 0; };
                struct DwGame { std::string name; std::vector<Place> places; std::vector<std::string> ways; int low = 0, high = 0; };
                std::vector<DwGame> games;
                for (const DexWild& e : *wild)
                {
                    if (games.empty() || games.back().name != e.game) games.push_back({ e.game, {}, {}, 0, 0 });
                    DwGame& g = games.back();
                    const std::string name = CleanFont::Title(e.place);
                    Place* pl = nullptr;
                    for (auto& q : g.places) if (q.name == name) pl = &q;
                    if (!pl) { g.places.push_back({ name, e.low }); pl = &g.places.back(); }
                    else if (e.low && (!pl->low || e.low < pl->low)) pl->low = e.low;
                    const std::string how = DexWildMethod(e.method.find("ROD") != std::string::npos || e.method.find("FISHING") != std::string::npos ? std::string("FISHING") : e.method);
                    if (std::find(g.ways.begin(), g.ways.end(), how) == g.ways.end()) g.ways.push_back(how);
                    if (e.low) { g.low = g.low ? std::min(g.low, e.low) : e.low; g.high = std::max(g.high, e.high); }
                }
                int col = 0;
                for (const DwGame& g : games) col = std::max(col, GW(g.name, 12 * u, true));
                col = std::min(col + (int)(16 * u), w / 3);
                const int pw = w - col;
                for (DwGame& g : games)
                {
                    if (yy > y + h - (int)(60 * u)) break;
                    std::stable_sort(g.places.begin(), g.places.end(), [](const Place& a, const Place& b) { return (a.low ? a.low : 999) < (b.low ? b.low : 999); });
                    GT(c, x, yy + 8 * u, g.name, 12 * u, gameC, true);
                    std::string line;
                    size_t used = 0;
                    for (; used < g.places.size(); used++)
                    {
                        const size_t left = g.places.size() - used - 1;
                        const std::string more = left ? "   +" + std::to_string(left) + " " + LauncherText::Tr(left == 1 ? "more place" : "more places") : std::string();
                        const std::string next = line + (used ? ", " : "") + g.places[used].name;
                        if (used && GW(next + more, 12 * u, false) > pw) break;
                        line = next;
                    }
                    if (used < g.places.size()) line += "   +" + std::to_string(g.places.size() - used) + " " + LauncherText::Tr(g.places.size() - used == 1 ? "more place" : "more places");
                    GTFit(c, x + col, yy + 8 * u, line, 12 * u, pw, text, false);
                    // (The ways met in the wild first; called for help in an SOS battle last.)
                    const std::string sos = LauncherText::Tr("SOS Battle");
                    std::stable_partition(g.ways.begin(), g.ways.end(), [&](const std::string& w) { return w != sos; });
                    std::string how;
                    for (size_t k = 0; k < g.ways.size(); k++) how += (k ? ", " : "") + g.ways[k];
                    if (g.low) how += "   \xC2\xB7   Lv " + std::to_string(g.low) + (g.high > g.low ? "-" + std::to_string(g.high) : std::string());
                    GTFit(c, x + col, yy + 24 * u, how, 11 * u, pw, hintC, false);
                    yy += (int)(38 * u);
                }
            }
            yy += (int)(6 * u);
        }
    return yy;
}
// One Pokémon's entry in the box (x, y, w, h).
inline void DrawDexEntry(Canvas& c, float u, int sp, int x, int y, int w, int h)
{
    const CombinedDex& d = DexNow();
    const uint32_t text = Menu::GlassText, hint = Menu::GlassHint, green = 0xFF8FE3A2u, blue = 0xFF8CC8FFu;
    const int state = DexState(d, sp);
    const int big = std::min((int)(128 * u), w / 3);
    const std::vector<uint32_t>& ic = DexIcon(sp);
    char num[8];
    snprintf(num, sizeof num, "#%03d", sp);
    if (state == 0)
    {
        // (Not seen yet: nothing of it shown.)
        Glass::Round(c, x, y, big, big, 18 * u, 0x18FFFFFFu);
        GT(c, x + big / 2 - GW("?", 40 * u, true) / 2, y + big / 2, "?", 40 * u, hint, true);
        GT(c, x + big + (int)(20 * u), y + 16 * u, num, 16 * u, hint, true);
        GT(c, x + big + (int)(20 * u), y + 44 * u, "Not seen yet", 18 * u, text, true);
        DrawDexWhere(c, u, sp, x, y + big + (int)(18 * u), w, y + h);
        return;
    }
    if (!ic.empty()) DrawDexIcon(c, ic, x, y, big, state == 2 ? 2 : 3);
    const PokemonHub::DexSpecies info = PokemonHub::DexSpeciesInfo(sp);
    const int tx = x + big + (int)(20 * u), tw = x + w - tx;
    GT(c, tx, y + 14 * u, num, 14 * u, hint, true);
    GTFit(c, tx, y + 40 * u, CleanFont::Title(info.name), 22 * u, tw, text, true);
    GT(c, tx, y + 70 * u, state == 2 ? "Caught" : "Seen", 13 * u, state == 2 ? green : blue, true);
    // (Its types, as chips.)
    int cx = tx;
    for (int t : { info.type1, info.type2 })
    {
        if (t < 0) continue;
        // (Looked up as "type:Dark" and so on: "Dark" alone is the theme's word.)
        std::string tn = LauncherText::Tr(std::string("type:") + DexTypeName(t));
        if (!tn.compare(0, 5, "type:")) tn = DexTypeName(t);
        if (tn.empty()) continue;
        const int cw = GW(tn, 12 * u, true) + (int)(20 * u);
        Glass::Round(c, cx, y + (int)(88 * u), cw, (int)(24 * u), 12 * u, DexTypeColour(t));
        GT(c, cx + (int)(10 * u), y + 100 * u, tn, 12 * u, 0xFFFFFFFFu, true);
        cx += cw + (int)(8 * u);
        if (info.type2 == info.type1) break;
    }
    int yy = y + std::max(big, (int)(124 * u)) + (int)(14 * u);
    // (Base stats, caught only: bars against 255.)
    if (state == 2 && info.stats[0] > 0)
    {
        static const char* const names[] = { "HP", "Attack", "Defense", "Sp. Atk", "Sp. Def", "Speed" };
        // (A short panel, the Switch's: the stats in two columns of three, so its text and where to catch it still fit.)
        const bool two = y + h - yy < (int)(380 * u) && w >= (int)(360 * u);
        const int cols = two ? 2 : 1, colGap = (int)(20 * u), colW = (w - (cols - 1) * colGap) / cols;
        const int labelW = (int)((two ? 62 : 80) * u), numW = (int)((two ? 34 : 40) * u), barW = std::max((int)(30 * u), colW - labelW - numW - (int)(10 * u)), barH = (int)(8 * u);
        const int rows = 6 / cols;
        for (int k = 0; k < 6; k++)
        {
            const int cx = x + (k / rows) * (colW + colGap), ry = yy + (k % rows) * (int)(20 * u);
            GT(c, cx, ry + 6 * u, names[k], 12 * u, hint, false);
            GT(c, cx + labelW, ry + 6 * u, std::to_string(info.stats[k]), 12 * u, text, true);
            const int bx = cx + labelW + numW, bw = barW * std::min(255, info.stats[k]) / 255;
            Glass::Round(c, bx, ry + (int)(2 * u), barW, barH, barH / 2.0f, 0x20FFFFFFu);
            Glass::Round(c, bx, ry + (int)(2 * u), std::max(barH, bw), barH, barH / 2.0f, info.stats[k] >= 100 ? green : blue);
        }
        yy += rows * (int)(20 * u) + (int)(8 * u);
    }
    // (Its Pokédex text, from the player's DS ROMs.)
    const std::string& dt = state == 2 ? DexText(sp) : std::string();
    if (!dt.empty())
    {
        const std::vector<std::string> lines = WrapLines(dt, 13 * u, w, false);
        // (Room kept under it for where to catch it; a text cut short ends with "...", never in the middle of a sentence unsaid.)
        const int stop = y + h - (int)(DexWhere(sp) && !DexWhere(sp)->empty() ? 120 * u : 60 * u);
        for (size_t k = 0; k < lines.size() && yy < stop; k++, yy += (int)(19 * u))
        {
            std::string ln = lines[k];
            if (k + 1 < lines.size() && yy + (int)(19 * u) >= stop)
            {
                while (!ln.empty() && GW(ln + "...", 13 * u, false) > w) { while (!ln.empty() && ((unsigned char)ln.back() & 0xC0) == 0x80) ln.pop_back(); if (!ln.empty()) ln.pop_back(); }
                while (!ln.empty() && ln.back() == ' ') ln.pop_back();
                ln += "...";
            }
            GT(c, x, yy + 8 * u, ln, 13 * u, text, false);
        }
        yy += (int)(8 * u);
    }
    yy = DrawDexWhere(c, u, sp, x, yy, w, y + h);
    // (Which games: caught in, seen in.)
    std::string caughtIn, seenIn;
    for (size_t g = 0; g < d.games.size(); g++)
    {
        if (sp < (int)d.gameCaught[g].size() && d.gameCaught[g][sp]) caughtIn += (caughtIn.empty() ? "" : ", ") + d.games[g];
        else if (sp < (int)d.gameSeen[g].size() && d.gameSeen[g][sp]) seenIn += (seenIn.empty() ? "" : ", ") + d.games[g];
    }
    for (int k = 0; k < 2; k++)
    {
        const std::string& list = k == 0 ? caughtIn : seenIn;
        if (list.empty() || yy > y + h - (int)(40 * u)) continue; // (the heading only with room for a line under it)
        GT(c, x, yy + 8 * u, k == 0 ? "Caught in" : "Seen in", 12 * u, k == 0 ? green : blue, true);
        yy += (int)(18 * u);
        const std::vector<std::string> lines = WrapLines(list, 12 * u, w, false);
        for (size_t j = 0; j < lines.size() && yy < y + h - (int)(8 * u); j++, yy += (int)(17 * u)) GT(c, x, yy + 8 * u, lines[j], 12 * u, text, false);
        yy += (int)(6 * u);
    }
}

// A row of the left column: its words, and at the right its value or its choices (the chosen one lit).
inline void DrawDexRow(Canvas& c, float u, int rx, int ry, int rww, int rowH, bool chosen, bool focused, const std::string& label,
                       const std::string& value, uint32_t valueCol, const std::vector<std::string>& acts, int lit, int pact)
{
    const uint32_t text = Menu::GlassText;
    const int mid = ry + rowH / 2;
    if (chosen)
    {
        if (focused && pact < 0) Glass::Glow(c, rx, ry, rww, rowH, 14 * u, u);
        Glass::Round(c, rx, ry, rww, rowH, 14 * u, Menu::FrostChosen, Glass::ChosenEdge(), 1.5f * u);
    }
    else Glass::Round(c, rx, ry, rww, rowH, 14 * u, SettingsArt::Row, 0x3DFFFFFF, 1.0f * u);
    GT(c, rx + (int)(16 * u), mid, label, 15 * u, text, true);
    int ax = rx + rww - (int)(12 * u);
    if (!acts.empty())
    {
        // (Too many to fit beside the words, on a narrow panel: only the one chosen, between arrows: A or left / right
        // moves along them.)
        const int room = rww - (int)(24 * u) - GW(label, 15 * u, true) - (int)(16 * u);
        int all = 0;
        for (const std::string& a : acts) all += GW(a, 11 * u, true) + (int)(22 * u);
        if (all - (int)(6 * u) > room)
        {
            const int k = chosen && pact >= 0 && pact < (int)acts.size() ? pact : std::max(0, std::min(lit, (int)acts.size() - 1));
            const std::string one = "\xE2\x80\xB9  " + acts[k] + "  \xE2\x80\xBA";
            const int cw = GW(one, 11 * u, true) + (int)(16 * u);
            const bool on = k == lit, at = chosen && pact == k;
            ax -= cw;
            Glass::Round(c, ax, mid - (int)(11 * u), cw, (int)(22 * u), 11 * u, on ? 0xE6FFFFFFu : 0x24FFFFFFu, at ? Glass::ChosenEdge() : 0, at ? 1.5f * u : 0);
            GT(c, ax + (int)(8 * u), mid, one, 11 * u, on ? 0xFF101418u : text, true);
            return;
        }
        for (int k = (int)acts.size() - 1; k >= 0; k--)
        {
            const int cw = GW(acts[k], 11 * u, true) + (int)(16 * u);
            ax -= cw;
            const bool on = k == lit, at = chosen && pact == k;
            Glass::Round(c, ax, mid - (int)(11 * u), cw, (int)(22 * u), 11 * u, on ? 0xE6FFFFFFu : 0x24FFFFFFu, at ? Glass::ChosenEdge() : 0, at ? 1.5f * u : 0);
            GT(c, ax + (int)(8 * u), mid, acts[k], 11 * u, on ? 0xFF101418u : text, true);
            ax -= (int)(6 * u);
        }
        return;
    }
    if (value.empty()) return;
    const int chipW = GW(value, 12 * u, true) + (int)(20 * u), chipX = rx + rww - (int)(14 * u) - chipW;
    Glass::Round(c, chipX, mid - (int)(11 * u), chipW, (int)(22 * u), 11 * u, 0x24FFFFFFu);
    GT(c, chipX + (int)(10 * u), mid, value, 12 * u, valueCol, true);
}

inline void DrawDexPage(Canvas& c, bool solid, float u, int L, int R, int top, int bottom)
{
    GlassFocus& F = Focus();
    DexUiState& ui = DexUi();
    const uint32_t text = Menu::GlassText, hint = Menu::GlassHint, green = 0xFF8FE3A2u, blue = 0xFF8CC8FFu, amber = 0xFFFFD27Au;
    const CombinedDex& d = DexNow();
    const DexChoices& ch = DexChosen();
    const std::vector<DexRegion> regions = DexRegionRows();
    const int n = DexPageRows();
    F.prow = std::max(0, std::min(F.prow, n - 1));
    const bool stk = PhoneLook() && c.h > c.w;
    const int gap = (int)(18 * u), pad = (int)(14 * u);
    const int rowH = (int)((stk ? 38 : 44) * u), rg = (int)((stk ? 5 : 6) * u);
    const int lw = stk ? R - L : std::max((int)(300 * u), (int)((R - L - gap) * 0.34f));
    const int fit = std::max(1, (bottom - top - 2 * pad + rg) / (rowH + rg));
    const int vis = std::min(n, stk ? std::min(fit, 6) : fit);
    if (F.prow < F.rScroll) F.rScroll = F.prow;
    if (F.prow >= F.rScroll + vis) F.rScroll = F.prow - vis + 1;
    F.rScroll = std::max(0, std::min(F.rScroll, n - vis));
    const int lh = stk ? 2 * pad + vis * (rowH + rg) - rg : bottom - top;
    Menu::FrostBox(c, solid, L, top, lw, lh, 18 * u);
    F.pX = L + pad; F.pY = top + pad; F.pW = lw - 2 * pad; F.pRow = rowH + rg; F.rVis = vis;
    // (The chosen row's choices, where they were drawn: for a tap on one.)
    F.aW = 0;
    for (int v = 0; v < vis; v++)
    {
        const int i = F.rScroll + v;
        const int rx = L + pad, ry = top + pad + v * (rowH + rg), rww = lw - 2 * pad;
        const bool chosen = i == F.prow, focused = F.side < 0;
        const std::vector<std::string> acts = DexActions(i);
        if (ui.sub == 1)
        {
            if (d.sources.empty()) { GT(c, rx + (int)(16 * u), ry + rowH / 2, "No saves found yet", 14 * u, hint, false); break; }
            const CombinedDex::Source& s = d.sources[i];
            DrawDexRow(c, u, rx, ry, rww, rowH, chosen, focused, s.name, !s.problem.empty() ? s.problem : s.on ? "Counted" : "Not Counted",
                       !s.problem.empty() ? amber : s.on ? green : hint, {}, -1, -1);
            continue;
        }
        if (ui.sub == 3)
        {
            const DexRegion& r = DexRegions()[i + 1];
            const bool on = !ch.regionsOff.count(r.name);
            char span[24];
            snprintf(span, sizeof span, "#%03d-%03d", r.first, r.last);
            DrawDexRow(c, u, rx, ry, rww, rowH, chosen, focused, std::string(r.name) + "   " + span, on ? "Counted" : "Not Counted", on ? green : hint, {}, -1, -1);
            continue;
        }
        if (ui.sub == 2)
        {
            const std::vector<int> list = DexList(regions[std::clamp(ui.region, 0, (int)regions.size() - 1)]);
            if (list.empty()) { GT(c, rx + (int)(16 * u), ry + rowH / 2, "None to show", 14 * u, hint, false); break; }
            const int sp = list[i], state = DexState(d, sp);
            char num[8];
            snprintf(num, sizeof num, "%03d", sp);
            const std::string name = state == 0 ? std::string("???") : CleanFont::Title(PokemonHub::DexSpeciesInfo(sp).name);
            DrawDexRow(c, u, rx, ry, rww, rowH, chosen, focused, std::string(num) + "   " + name, state == 2 ? "Caught" : state == 1 ? "Seen" : "",
                       state == 2 ? green : blue, {}, -1, -1);
            continue;
        }
        if (i == DEX_ROW_SAVES)
        {
            int on = 0, all = 0;
            for (const CombinedDex::Source& s : d.sources) if (s.problem != "A ROM hack") { all++; on += s.on; }
            DrawDexRow(c, u, rx, ry, rww, rowH, chosen, focused, "Saves", std::to_string(on) + " / " + std::to_string(all), d.partial ? amber : text, {}, -1, -1);
        }
        else if (i == DEX_ROW_REGIONS)
        {
            const int all = (int)DexRegions().size() - 1;
            DrawDexRow(c, u, rx, ry, rww, rowH, chosen, focused, "Regions", std::to_string(all - (int)ch.regionsOff.size()) + " / " + std::to_string(all), text, {}, -1, -1);
        }
        else if (i == DEX_ROW_SHOW) DrawDexRow(c, u, rx, ry, rww, rowH, chosen, focused, "Show", "", text, acts, ch.show, chosen ? F.pact : -1);
        else if (i == DEX_ROW_VIEW) DrawDexRow(c, u, rx, ry, rww, rowH, chosen, focused, "View", "", text, acts, ch.view, chosen ? F.pact : -1);
        else
        {
            const DexRegion& r = regions[i - DEX_FIRST_REGION];
            int seen, caught, total;
            DexCount(d, r, seen, caught, &total);
            const bool off = i > DEX_FIRST_REGION && ch.regionsOff.count(r.name);
            DrawDexRow(c, u, rx, ry, rww, rowH, chosen, focused, r.name, std::to_string(caught) + " / " + std::to_string(total),
                           off ? hint : caught == total ? green : text, {}, -1, -1);
        }
    }
    // The right side: the chosen region (main page), what SAVES does, or the chosen Pokémon's entry.
    const int dx = stk ? L : L + lw + gap, dTop = stk ? top + lh + gap : top, dw = stk ? R - L : R - dx, dh = bottom - dTop;
    if (dh < (int)(80 * u)) return;
    Menu::FrostBox(c, solid, dx, dTop, dw, dh, 18 * u);
    // (Darker behind the Pokémon, so the wallpaper doesn't show through them.)
    Glass::Round(c, dx, dTop, dw, dh, 18 * u, 0x66101418u);
    const int ix = dx + (int)(22 * u), iw = dw - (int)(44 * u);
    int y = dTop + (int)(22 * u);
    if (ui.sub == 1)
    {
        GT(c, ix, y + 12 * u, "Saves", 22 * u, text, true);
        y += (int)(44 * u);
        const char* const lines[] = { "Choose which saves count in the Pokédex. A save that isn't yours, or a test, can be left out.",
                                      "A save found later counts until you say otherwise.",
                                      d.partial ? "A counted save can't be read, so the counts are partial." : "" };
        for (const char* l : lines)
        {
            if (!*l) continue;
            for (const std::string& w : WrapLines(LauncherText::Tr(l), 14 * u, iw, false)) { GT(c, ix, y, w, 14 * u, l == lines[2] ? amber : hint, false); y += (int)(22 * u); }
            y += (int)(8 * u);
        }
        return;
    }
    if (ui.sub == 3)
    {
        GT(c, ix, y + 12 * u, "Regions", 22 * u, text, true);
        y += (int)(44 * u);
        for (const std::string& w : WrapLines(LauncherText::Tr("Choose which regions count in the National total. A region left out is still shown on its own."), 14 * u, iw, false))
        { GT(c, ix, y, w, 14 * u, hint, false); y += (int)(22 * u); }
        return;
    }
    if (ui.sub == 2)
    {
        const std::vector<int> list = DexList(regions[std::clamp(ui.region, 0, (int)regions.size() - 1)]);
        if (list.empty()) return;
        DrawDexEntry(c, u, list[std::clamp(F.prow, 0, (int)list.size() - 1)], ix, y, iw, dh - (int)(44 * u));
        return;
    }
    // (The main page: the chosen region, or the National Pokédex while SAVES, SHOW or VIEW is chosen.)
    const DexRegion& r = regions[F.prow >= DEX_FIRST_REGION ? F.prow - DEX_FIRST_REGION : 0];
    int seen, caught, total;
    DexCount(d, r, seen, caught, &total);
    GT(c, ix, y + 12 * u, std::string(r.name) + " Pok\xC3\xA9" "dex", 22 * u, text, true);
    // (As "dex:caught" and so on: words are looked up without their case, and "Caught" is the entry's.)
    auto word = [](const char* k) { std::string t = LauncherText::Tr(std::string("dex:") + k); return t.compare(0, 4, "dex:") ? t : std::string(k); };
    std::string counts = std::to_string(caught) + " " + word("caught") + "   \xC2\xB7   " + std::to_string(seen) + " " +
                         word("seen") + "   \xC2\xB7   " + std::to_string(total) + " " + word("in all");
    if (total) counts += "   \xC2\xB7   " + std::to_string(caught * 100 / total) + "%";
    if (d.partial) counts += "   \xC2\xB7   " + LauncherText::Tr("Partial");
    GTFit(c, ix, y + 42 * u, counts, 14 * u, iw, d.partial ? amber : caught == total ? green : blue, true);
    DrawDexBar(c, u, ix, y + (int)(58 * u), iw, (int)(8 * u), caught, seen, total);
    y += (int)(82 * u);
    // (Who is counted, under the Pokémon.)
    std::string from = d.games.empty() ? std::string("No saves with a Pok\xC3\xA9" "dex yet: play a game and save it.") : LauncherText::Tr("From:") + " ";
    for (size_t k = 0; k < d.games.size(); k++) from += (k ? ", " : "") + d.games[k];
    if (!d.skipped.empty())
    {
        from += ".  " + LauncherText::Tr("Left out:") + " ";
        for (size_t k = 0; k < d.skipped.size(); k++) from += (k ? ", " : "") + d.skipped[k];
    }
    const int footH = (int)(46 * u);
    if (!(!strcmp(r.name, "National") && ch.view == 0 && ch.show == 0 && DrawDexOverview(c, u, ix, y, iw, dTop + dh - footH - y - (int)(8 * u))))
        DrawDexSpecies(c, u, DexList(r), ix, y, iw, dTop + dh - footH - y, 0);
    const std::vector<std::string> lines = WrapLines(from, 12 * u, iw, false);
    int fy = dTop + dh - footH + (int)(10 * u);
    for (size_t k = 0; k < lines.size() && k < 2; k++, fy += (int)(17 * u)) GT(c, ix, fy, lines[k], 12 * u, hint, false);
}
#endif
