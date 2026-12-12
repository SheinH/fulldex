// The Pokémon hub (pokemon_hub.h) on PKSM-Core.
#include <random>
#include "pokemon_hub.h"
#include "utils/ValueConverter.hpp"
#include <set>
#include "pkx/PK9.hpp"
#include "pkx/PK7.hpp"
#include <functional>
#include <cstring>
#include <cctype>
#include <mutex>
#include <map>

#include "personal/personal.hpp"
#include "pkx/PKX.hpp"
#include "sav/Sav.hpp"
#include "sav/Sav3.hpp"
#include "sav/Sav4.hpp"
#include "sav/SavB2W2.hpp"
#include "sav/SavBW.hpp"
#include "sav/SavDP.hpp"
#include "sav/SavE.hpp"
#include "sav/SavFRLG.hpp"
#include "sav/SavHGSS.hpp"
#include "sav/SavPT.hpp"
#include "sav/SavRS.hpp"
#include "sav/SavXY.hpp"
#include "sav/SavORAS.hpp"
#include "sav/SavSUMO.hpp"
#include "sav/SavUSUM.hpp"
#include "hub_egg_groups.h"
#include "hub_event_flags.h"
#include <array>
#include "utils/crypto.hpp"
#include "utils/i18n.hpp"
#include "wcx/PCD.hpp"
#include "wcx/PGF.hpp"
#include "wcx/WC4.hpp"

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <filesystem>

namespace PokemonHub
{
namespace fs = std::filesystem;
using pksm::Generation;
using pksm::GameVersion;

namespace
{

// UTF-8 paths, whichever C++ this builds as (PKSM-Core wants C++20, where u8string changed).
fs::path P(const std::string& s)
{
#if defined(__cpp_char8_t)
    return fs::path(std::u8string(s.begin(), s.end()));
#else
    return fs::u8path(s);
#endif
}
std::string S(const fs::path& p)
{
    const auto u = p.u8string();
    return std::string(u.begin(), u.end());
}

int GenNumber(Generation g)
{
    if (g == Generation::ONE) return 1;
    if (g == Generation::TWO) return 2;
    if (g == Generation::THREE) return 3;
    if (g == Generation::FOUR) return 4;
    if (g == Generation::FIVE) return 5;
    if (g == Generation::SIX) return 6;
    if (g == Generation::SEVEN) return 7;
    return 0; // (Let's Go and the Switch games: not Fulldex's)
}

std::string Upper(std::string s)
{
    for (char& c : s)
        if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
    return s;
}

std::string SpeciesName(int n) { return Upper(i18n::species(pksm::Language::ENG, pksm::Species{(u16)n})); }
std::string MoveName(int n) { return Upper(i18n::move(pksm::Language::ENG, pksm::Move{(u16)n})); }
std::string ItemName(int n) { return Upper(i18n::item(pksm::Language::ENG, (u16)n)); }

bool IsHm(int move)
{
    for (int m : { 15, 19, 57, 70, 127, 148, 249, 250, 291, 431, 432 })
        if (m == move) return true;
    return false;
}

// Trade evolutions: species, item it must hold (0: none), what it becomes, the generation the
// item and evolution first existed in. (Karrablast and Shelmet need each other: not here.)
struct TradeEvo { int from, item, to, gen; };
const TradeEvo kTradeEvos[] = {
    { 64, 0, 65, 1 },   { 67, 0, 68, 1 },     { 75, 0, 76, 1 },     { 93, 0, 94, 1 },
    { 61, 221, 186, 2 }, { 79, 221, 199, 2 }, { 95, 233, 208, 2 }, { 123, 233, 212, 2 },
    { 117, 235, 230, 2 }, { 137, 252, 233, 2 }, { 366, 226, 367, 3 }, { 366, 227, 368, 3 },
    { 233, 324, 474, 4 }, { 112, 321, 464, 4 }, { 125, 322, 466, 4 }, { 126, 323, 467, 4 },
    { 356, 325, 477, 4 }, { 349, 537, 350, 5 }, { 525, 0, 526, 5 },  { 533, 0, 534, 5 },
    { 682, 647, 683, 6 }, { 684, 646, 685, 6 }, { 708, 0, 709, 6 },  { 710, 0, 711, 6 },
};
const int kEverstone = 229;

// (Karrablast and Shelmet: only when traded for each other.)
const TradeEvo kPairEvos[] = { { 588, 0, 589, 5 }, { 616, 0, 617, 5 } };

const TradeEvo* EvolutionFor(const pksm::PKX& pk, const pksm::Sav& to, int tradedFor = 0)
{
    if (pk.egg() || pk.heldItem() == kEverstone) return nullptr;
    const int species = (int)pk.species(), item = pk.heldItem();
    if ((species == 588 && tradedFor == 616) || (species == 616 && tradedFor == 588))
        for (const TradeEvo& e : kPairEvos)
            if (e.from == species && e.to <= (int)to.maxSpecies() && GenNumber(to.generation()) >= 5) return &e;
    for (const TradeEvo& e : kTradeEvos)
        if (e.from == species && (e.item == 0 || e.item == item) && e.to <= (int)to.maxSpecies() && GenNumber(to.generation()) >= std::max(e.gen, 3))
            return &e;
    return nullptr;
}

std::string GameNameOf(const pksm::Sav& s)
{
    const GameVersion v = s.version();
    if (v == GameVersion::RD || v == GameVersion::BU)
    {
        // (PKSM takes Red, Blue and Yellow as one; Yellow's own starter, Pikachu (0x54), as PKHeX tells it.)
        const size_t at = s.language() == pksm::Language::JPN ? 0x29B9 : 0x29C3;
        return s.getLength() > at && s.rawData()[at] == 0x54 ? "Yellow" : "Red / Blue";
    }
    if (v == GameVersion::GN) return "Green";
    if (v == GameVersion::YW) return "Yellow";
    if (v == GameVersion::GD || v == GameVersion::SV) return "Gold / Silver";
    if (v == GameVersion::C) return "Crystal";
    if (v == GameVersion::S || v == GameVersion::R) return "Ruby / Sapphire";
    if (v == GameVersion::E) return "Emerald";
    if (v == GameVersion::FR || v == GameVersion::LG) return "FireRed / LeafGreen";
    if (v == GameVersion::D || v == GameVersion::P) return "Diamond / Pearl";
    if (v == GameVersion::Pt) return "Platinum";
    if (v == GameVersion::HG || v == GameVersion::SS) return "HeartGold / SoulSilver";
    if (v == GameVersion::B) return "Black";
    if (v == GameVersion::W) return "White";
    if (v == GameVersion::B2) return "Black 2";
    if (v == GameVersion::W2) return "White 2";
    if (v == GameVersion::X) return "X";
    if (v == GameVersion::Y) return "Y";
    if (v == GameVersion::OR) return "Omega Ruby";
    if (v == GameVersion::AS) return "Alpha Sapphire";
    if (v == GameVersion::SN) return "Sun";
    if (v == GameVersion::MN) return "Moon";
    if (v == GameVersion::US) return "Ultra Sun";
    if (v == GameVersion::UM) return "Ultra Moon";
    return "?";
}

std::string Why(pksm::Sav::BadTransferReason r, const std::string& game)
{
    using R = pksm::Sav::BadTransferReason;
    switch (r)
    {
        case R::SPECIES: return "THIS POKEMON IS NOT IN " + Upper(game);
        case R::FORM: return "THIS FORM IS NOT IN " + Upper(game);
        case R::MOVE: return "IT KNOWS A MOVE " + Upper(game) + " DOES NOT HAVE";
        case R::ABILITY: return "ITS ABILITY IS NOT IN " + Upper(game);
        case R::ITEM: return "ITS HELD ITEM IS NOT IN " + Upper(game);
        case R::BALL: return "ITS POKE BALL IS NOT IN " + Upper(game);
        default: return "IT CANNOT GO TO " + Upper(game);
    }
}

bool ReadFile(const std::string& path, std::vector<u8>& out)
{
    out.clear();
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return false;
    u8 buf[65536];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) out.insert(out.end(), buf, buf + n);
    const bool ok = !ferror(f);
    fclose(f);
    return ok;
}

bool WriteAtomic(const std::string& path, const u8* data, size_t size)
{
    const std::string tmp = path + ".hub-tmp";
    FILE* f = fopen(tmp.c_str(), "wb");
    if (!f) return false;
    bool ok = fwrite(data, 1, size, f) == size;
    ok = fflush(f) == 0 && ok;
    ok = fclose(f) == 0 && ok;
    if (!ok) { remove(tmp.c_str()); return false; }
#ifdef __SWITCH__
    const std::string old = path + ".hub-old";
    remove(old.c_str());
    const bool hadOld = rename(path.c_str(), old.c_str()) == 0;
    if (rename(tmp.c_str(), path.c_str()) != 0)
    {
        if (hadOld) rename(old.c_str(), path.c_str());
        remove(tmp.c_str());
        return false;
    }
    if (hadOld) remove(old.c_str());
#else
    std::error_code ec;
    fs::rename(P(tmp), P(path), ec);
    if (ec) { remove(tmp.c_str()); return false; }
#endif
    return true;
}

// Into the backups folder beside the save, named as the game's own (black2-20261105-091500.sav).
std::string BackUp(const std::string& path, const std::vector<u8>& data)
{
    const fs::path p = P(path);
    const fs::path dir = (p.has_parent_path() ? p.parent_path() : fs::path(".")) / "backups";
    std::error_code ec;
    fs::create_directories(dir, ec);
    const std::string stem = S(p.stem()).empty() ? S(p.filename()) : S(p.stem());
    time_t now = time(nullptr);
    for (int tries = 0; tries < 10; tries++, now++)
    {
        char when[32];
        strftime(when, sizeof when, "%Y%m%d-%H%M%S", localtime(&now));
        const fs::path out = dir / (stem + "-" + when + ".sav");
        if (fs::exists(out, ec)) continue;
        return WriteAtomic(S(out), data.data(), data.size()) ? S(out) : std::string();
    }
    return std::string();
}

}

// ---------------------------------------------------------------------------------------------

struct Save::Impl
{
    std::string path;
    std::vector<u8> original;            // the file as read, for putting back
    std::vector<u8> tail;                // what an emulator keeps after a GBA save (mGBA: 16 bytes of clock), kept as it was
    std::unique_ptr<pksm::Sav> sav;
    bool readOnly = false, changed = false;
    // (The Bank: each box's name and its 30 places, a Pokemon's generation and its box-form bytes; as read, for putting back.)
    struct Slot
    {
        int gen = 0;
        std::vector<u8> data;
        std::string hackGame;            // (a Pokemon from a CFRU hack: that game, and its own 58 bytes there)
        std::vector<u8> hack;
        bool operator==(const Slot& o) const { return gen == o.gen && data == o.data && hackGame == o.hackGame && hack == o.hack; }
    };
    struct BankBox { std::string name; std::vector<Slot> slots = std::vector<Slot>(30); };
    bool bank = false;
    std::vector<BankBox> boxes, boxesRead;
    // (A CFRU hack's save: its boxes as read, each Pokemon as a Generation 9 one with national numbers where its
    // species has one, and what the box shows of it either way.)
    struct HackSlot { std::unique_ptr<pksm::PKX> pk; Mon shown; bool any = false; std::vector<u8> raw; };
    bool cfru = false;
    int cfruKind = 0, cfruOff[14] = {}, cfruWin[14] = {};
    bool cfruWritable = false;           // (every section's checksum window proven by the file itself)
    // (A GBA hack on its base game's layout, Emerald Legacy: each sector's checksum length as the save proves it, put
    // back after the save is written, where a hack sums more of a section than its base game does.)
    int g3Win[32] = {};
    std::vector<u8> cfruOrig;            // (the save as read, to tell which sections changed)
    std::vector<u8> cfruImage;           // the save as it will be written (the file's first 128 KB)
    const void* cfruTables = nullptr;    // (its ROM's names: HackNames)
    std::string cfruGame;
    std::vector<std::string> cfruNames;
    std::vector<std::vector<HackSlot>> cfruBoxes;
    // (An expansion hack's storage: the sector id its stream starts at, how many bytes each sector holds, and where each
    // id's newest sector is in the file.)
    int expFirst = 5, expChunk = 0xF80;
    // (A save PKSM has no game for, Brilliant Diamond / Shining Pearl's: its generation and trainer, kept here.)
    int cfruGen = 0;
    std::string cfruTrainer;
    std::vector<int> expOff;

    // (The places in a box: 20 in Red to Crystal, 30 from Ruby on, in the Bank and in the hacks.)
    int Slots() const { return !bank && !cfru && sav && sav->maxBoxes() > 0 && GenNumber(sav->generation()) <= 2 ? sav->maxSlot() / sav->maxBoxes() : 30; }
    std::unique_ptr<pksm::PKX> At(int box, int slot) const
    {
        if (cfru)
        {
            if (box < 0 || box >= (int)cfruBoxes.size() || slot < 0 || slot >= 30 || !cfruBoxes[box][slot].pk) return nullptr;
            return cfruBoxes[box][slot].pk->clone();
        }
        if (bank)
        {
            if (box < 0 || box >= (int)boxes.size() || slot < 0 || slot >= 30) return nullptr;
            const Slot& x = boxes[box].slots[slot];
            if (x.gen < 1 || x.gen > 7 || x.data.empty()) return nullptr;
            const pksm::Generation g = x.gen == 1 ? pksm::Generation::ONE : x.gen == 2 ? pksm::Generation::TWO : x.gen == 3 ? pksm::Generation::THREE : x.gen == 4 ? pksm::Generation::FOUR : x.gen == 5 ? pksm::Generation::FIVE
                                     : x.gen == 6 ? pksm::Generation::SIX : pksm::Generation::SEVEN;
            std::vector<u8> raw = x.data;
            auto pk = pksm::PKX::getPKM(g, raw.data(), raw.size());
            return pk && (int)pk->species() != 0 ? std::move(pk) : nullptr;
        }
        if (box == PARTY)
        {
            if (slot < 0 || slot >= 6 || slot >= (int)sav->partyCount()) return nullptr;
            auto pk = sav->pkm((u8)slot);
            return pk && (int)pk->species() != 0 ? std::move(pk) : nullptr;
        }
        if (box < 0 || box >= sav->maxBoxes() || slot < 0 || slot >= Slots()) return nullptr;
        auto pk = sav->pkm((u8)box, (u8)slot);
        return pk && (int)pk->species() != 0 ? std::move(pk) : nullptr;
    }
};

namespace
{
pksm::Generation GenOf(int n)
{
    return n == 1 ? Generation::ONE : n == 2 ? Generation::TWO : n == 3 ? Generation::THREE : n == 4 ? Generation::FOUR : n == 5 ? Generation::FIVE : n == 6 ? Generation::SIX : Generation::SEVEN;
}
// A party Pokémon as a box one (the first part of the party form is the box form).
std::unique_ptr<pksm::PKX> BoxForm(const pksm::PKX& pk)
{
    if (!pk.isParty()) return pk.clone();
    const int g = GenNumber(pk.generation());
    if (g <= 2) return pk.clone(); // (Red to Crystal: PKSM keeps one form)
    const size_t len = g == 3 ? 80 : g <= 5 ? 136 : 232;
    std::vector<u8> raw(pk.rawData().begin(), pk.rawData().begin() + std::min<size_t>(len, pk.rawData().size()));
    return pksm::PKX::getPKM(pk.generation(), raw.data(), raw.size());
}
Mon MonOf(const pksm::PKX& pk, int box, int slot)
{
    Mon m;
    m.box = box;
    m.slot = slot;
    m.species = (int)pk.species();
    m.form = pk.alternativeForm();
    m.level = pk.level();
    m.pid = (unsigned)pk.PID();
    m.ability = (int)pk.ability();
    m.nickname = pk.nickname();
    m.speciesName = SpeciesName(m.species);
    m.trainer = pk.otName();
    m.shiny = pk.shiny();
    m.egg = pk.egg();
    m.heldItem = pk.heldItem();
    return m;
}
}


// --- ROM hacks on the CFRU engine (Radical Red, Unbound) ---
// PKForge's ideas, written for FullDex: a CFRU save keeps FireRed's 32 sectors but sizes each section's checksum
// to its own table, keeps the PC as a stream of 58-byte unencrypted Pokemon across sections 5-13 (plus three boxes in
// the raw sectors 30-31), and numbers species and moves its own way. Names come from the player's own ROM: the
// species and move name tables are found by their first entries, and each name is matched to its national one.
namespace
{
u16 Rd16(const u8* p) { return (u16)(p[0] | p[1] << 8); }
u32 Rd32(const u8* p) { return (u32)p[0] | (u32)p[1] << 8 | (u32)p[2] << 16 | (u32)p[3] << 24; }

char G3Char(u8 c)
{
    if (c >= 0xBB && c <= 0xD4) return (char)('A' + c - 0xBB);
    if (c >= 0xD5 && c <= 0xEE) return (char)('a' + c - 0xD5);
    if (c >= 0xA1 && c <= 0xAA) return (char)('0' + c - 0xA1);
    switch (c)
    {
        case 0x00: return ' ';
        case 0xAB: return '!';
        case 0xAC: return '?';
        case 0xAD: return '.';
        case 0xAE: return '-';
        case 0xB4: return '\'';
        case 0xB8: return ',';
        case 0xBA: return '/';
        case 0xF0: return ':';
        case 0x1B: return 'e';
        case 0xB5: return 'M';
        case 0xB6: return 'F';
    }
    return 0;
}
std::string G3Text(const u8* p, size_t n)
{
    std::string s;
    for (size_t i = 0; i < n && p[i] != 0xFF; i++)
    {
        const char ch = G3Char(p[i]);
        if (!ch) break;
        s += ch;
    }
    while (!s.empty() && s.back() == ' ') s.pop_back();
    return s;
}
// (Names compared as their letters and digits, any case; "é" as "e".)
std::string NameKey(const std::string& s)
{
    std::string k;
    for (size_t i = 0; i < s.size(); i++)
    {
        const unsigned char ch = (unsigned char)s[i];
        if (ch == 0xC3 && i + 1 < s.size() && ((unsigned char)s[i + 1] == 0xA9 || (unsigned char)s[i + 1] == 0x89)) { k += 'e'; i++; }
        else if (isalnum(ch)) k += (char)tolower(ch);
    }
    return k;
}
// A ROM's table of fixed-length names, found by its first two real entries (the entry before them is its "none").
// The longest such table wins: a hack keeps the old one beside its own.
std::vector<std::string> RomNames(const std::vector<u8>& rom, const std::string& first, const std::string& second, size_t maxStride = 20)
{
    std::vector<std::string> best;
    const size_t n = rom.size();
    for (size_t i = 24; i + 64 < n; i++)
    {
        if (G3Char(rom[i]) != first[0] || rom[i + first.size()] != 0xFF || G3Text(&rom[i], first.size() + 1) != first) continue;
        for (size_t st = 11; st <= maxStride; st++)
        {
            if (i + st + second.size() >= n || rom[i + st + second.size()] != 0xFF || G3Text(&rom[i + st], second.size() + 1) != second) continue;
            std::vector<std::string> t;
            for (size_t o = i - st; o + st <= n && t.size() < 4000; o += st)
            {
                if (rom[o] == 0x00 || !G3Char(rom[o])) break;
                t.push_back(G3Text(&rom[o], st));
            }
            if (t.size() > best.size()) best = std::move(t);
        }
    }
    return best;
}
struct HackNames
{
    bool ok = false;
    std::vector<std::string> species, moves;
    std::vector<int> nat, natMove; // national numbers (0: none)
    std::vector<bool> form;        // a species the hack keeps as a form of an earlier one
};
// (A name as the ROM has it, matched to the national list: whole, or the start of one name only when the ROM cut it.)
int MatchName(const std::string& name, size_t cut, const std::vector<std::pair<std::string, int>>& keys)
{
    const std::string k = NameKey(name);
    if (k.empty()) return 0;
    for (const auto& p : keys) if (p.first == k) return p.second;
    if (name.size() + 1 < cut) return 0;
    // (A name the ROM had to shorten, "Fletchindr" or "Dazzle Gleam": its letters in order in one national name that
    // starts the same; when several, the shortest, if only one is.)
    int found = 0;
    size_t best = 0;
    bool tie = false;
    for (const auto& p : keys)
    {
        if (p.first.empty() || p.first[0] != k[0]) continue;
        size_t j = 0;
        for (size_t i = 0; i < p.first.size() && j < k.size(); i++) if (p.first[i] == k[j]) j++;
        if (j != k.size()) continue;
        if (!found || p.first.size() < best) { found = p.second; best = p.first.size(); tie = false; }
        else if (p.first.size() == best) tie = true;
    }
    return tie ? 0 : found;
}
const HackNames& NamesFromRom(const std::string& romPath)
{
    static std::mutex m;
    static std::map<std::string, HackNames> kept;
    std::lock_guard<std::mutex> l(m);
    auto it = kept.find(romPath);
    if (it != kept.end()) return it->second;
    HackNames& h = kept[romPath];
    std::vector<u8> rom;
    if (romPath.empty() || !ReadFile(romPath, rom) || rom.size() < 0x100000) return h;
    h.species = RomNames(rom, "Bulbasaur", "Ivysaur");
    if (h.species.empty()) h.species = RomNames(rom, "BULBASAUR", "IVYSAUR");
    h.moves = RomNames(rom, "Pound", "Karate Chop");
    if (h.moves.empty()) h.moves = RomNames(rom, "POUND", "KARATE CHOP");
    if (h.species.size() < 252) return h;
    std::vector<std::pair<std::string, int>> sk, mk;
    for (int n = 1; n <= 1025; n++) sk.push_back({ NameKey(i18n::species(pksm::Language::ENG, pksm::Species{(u16)n})), n });
    for (int n = 1; n <= 919; n++) mk.push_back({ NameKey(i18n::move(pksm::Language::ENG, pksm::Move{(u16)n})), n });
    std::vector<bool> seen(1026, false);
    h.nat.assign(h.species.size(), 0);
    h.form.assign(h.species.size(), false);
    for (size_t k = 1; k < h.species.size(); k++)
    {
        // (Kanto and Johto keep their numbers in every Generation 3 game; after them, the names decide.)
        const std::string key = NameKey(h.species[k]);
        // (Unown's letters are species of their own in these games: "UNOWNB".)
        const int n = k <= 251 ? (int)k : key.size() == 6 && key.compare(0, 5, "unown") == 0 ? 201 : MatchName(h.species[k], 11, sk);
        h.nat[k] = n;
        if (n > 0) { h.form[k] = seen[n]; seen[n] = true; }
    }
    h.natMove.assign(h.moves.size(), 0);
    for (size_t k = 1; k < h.moves.size(); k++) h.natMove[k] = MatchName(h.moves[k], 11, mk);
    h.ok = true;
    return h;
}

// --- Generation 4 hacks on HeartGold's layout with more room (Heartfelt Gold, Origin HeartGold) ---
// (A DS ROM's file by its path, through the ROM's own file name table; a NARC's files; a message file's lines.)
bool NdsFile(const std::vector<u8>& r, const std::string& want, size_t& a, size_t& b, size_t romSize = 0)
{
    if (r.size() < 0x200) return false;
    const size_t fnt = Rd32(&r[0x40]), fat = Rd32(&r[0x48]);
    if (fnt + 8 > r.size() || fat > r.size()) return false;
    std::function<bool(u16, const std::string&, int)> walk = [&](u16 dir, const std::string& path, int depth) -> bool
    {
        if (depth > 8) return false;
        const size_t e = fnt + (size_t)(dir & 0xFFF) * 8;
        if (e + 8 > r.size()) return false;
        size_t p = fnt + Rd32(&r[e]);
        u16 id = Rd16(&r[e + 4]);
        while (p < r.size())
        {
            const u8 t = r[p++];
            if (t == 0) break;
            const size_t n = t & 0x7F;
            if (p + n > r.size()) return false;
            const std::string name(r.begin() + p, r.begin() + p + n);
            p += n;
            if (t & 0x80)
            {
                if (p + 2 > r.size()) return false;
                const u16 sub = Rd16(&r[p]);
                p += 2;
                const std::string full = path + name + "/";
                if (want.compare(0, full.size(), full) == 0 && walk(sub, full, depth + 1)) return true;
            }
            else
            {
                if (path + name == want)
                {
                    const size_t f = fat + (size_t)id * 8;
                    if (f + 8 > r.size()) return false;
                    a = Rd32(&r[f]);
                    b = Rd32(&r[f + 4]);
                    return a <= b && b <= (romSize ? romSize : r.size());
                }
                id++;
            }
        }
        return false;
    };
    return walk(0xF000, "", 0);
}
// (One file of a DS ROM, read alone: its header, the file tables, then that file's bytes. The whole ROM, 128 to 512 MB,
// took 20 seconds on a Switch's card for a hack's names.)
bool ReadNdsInner(const std::string& romPath, const std::string& inner, std::vector<u8>& out)
{
    out.clear();
    FILE* f = fopen(romPath.c_str(), "rb");
    if (!f) return false;
    bool ok = false;
    std::vector<u8> head(0x200);
    if (fread(head.data(), 1, head.size(), f) == head.size())
    {
        fseek(f, 0, SEEK_END);
        const long total = ftell(f);
        const size_t fnt = Rd32(&head[0x40]), fntN = Rd32(&head[0x44]), fat = Rd32(&head[0x48]), fatN = Rd32(&head[0x4C]);
        const size_t need = std::max(fnt + fntN, fat + fatN);
        if (total > 0 && need <= (size_t)total && need < (64u << 20))
        {
            head.resize(need);
            fseek(f, 0, SEEK_SET);
            size_t a = 0, b = 0;
            if (fread(head.data(), 1, need, f) == need && NdsFile(head, inner, a, b, (size_t)total) && b - a < (128u << 20))
            {
                out.resize(b - a);
                fseek(f, (long)a, SEEK_SET);
                ok = out.empty() || fread(out.data(), 1, out.size(), f) == out.size();
            }
        }
    }
    fclose(f);
    if (!ok) out.clear();
    return ok;
}
std::vector<std::pair<size_t, size_t>> NarcFiles(const std::vector<u8>& r, size_t a, size_t b)
{
    std::vector<std::pair<size_t, size_t>> out;
    if (b - a < 0x20 || memcmp(&r[a], "NARC", 4) != 0) return out;
    const size_t fatb = a + Rd16(&r[a + 0xC]);
    if (fatb + 12 > b || memcmp(&r[fatb], "BTAF", 4) != 0) return out;
    const u32 n = Rd32(&r[fatb + 8]);
    const size_t fntb = fatb + Rd32(&r[fatb + 4]);
    if (fntb + 8 > b) return out;
    const size_t img = fntb + Rd32(&r[fntb + 4]) + 8;
    for (u32 i = 0; i < n && fatb + 12 + i * 8 + 8 <= b; i++)
    {
        const size_t x = img + Rd32(&r[fatb + 12 + i * 8]), y = img + Rd32(&r[fatb + 16 + i * 8]);
        if (x > y || y > b) return {};
        out.push_back({ x, y });
    }
    return out;
}
// (Generation 4's letters, as far as names need them: digits, letters, space and a few marks.)
std::string G4Char(u16 c)
{
    if (c >= 0x121 && c <= 0x12A) return std::string(1, (char)('0' + c - 0x121));
    if (c >= 0x12B && c <= 0x144) return std::string(1, (char)('A' + c - 0x12B));
    if (c >= 0x145 && c <= 0x15E) return std::string(1, (char)('a' + c - 0x145));
    switch (c)
    {
        case 0x1DE: return " ";
        case 0x1AE: return ".";
        case 0x1B3: return "'";
        case 0x1BE: return "-";
        case 0x1AB: return "!";
        case 0x1AC: return "?";
        case 0x1C4: return ":";
        case 0x188: return "\xC3\xA9"; // (é)
        case 0x1BB: return "\xE2\x99\x82"; // (♂)
        case 0x1BC: return "\xE2\x99\x80"; // (♀)
    }
    return std::string();
}
std::string G4Text(const u8* p, size_t chars)
{
    std::string s;
    for (size_t i = 0; i < chars; i++)
    {
        const u16 c = Rd16(p + 2 * i);
        if (c == 0xFFFF) break;
        s += G4Char(c);
    }
    return s;
}
std::vector<std::string> G4Messages(const std::vector<u8>& r, size_t a, size_t b)
{
    std::vector<std::string> out;
    if (b - a < 4) return out;
    const u16 n = Rd16(&r[a]), seed = Rd16(&r[a + 2]);
    if (a + 4 + (size_t)n * 8 > b) return out;
    for (u32 i = 0; i < n; i++)
    {
        u32 k = ((u32)seed * 0x2FD) & 0xFFFF;
        k = (k * (i + 1)) & 0xFFFF;
        k |= k << 16;
        const u32 off = Rd32(&r[a + 4 + i * 8]) ^ k, len = Rd32(&r[a + 8 + i * 8]) ^ k;
        if (a + off + (size_t)len * 2 > b || len > 512) return {};
        u16 key = (u16)((0x91BD3u * (i + 1)) & 0xFFFF);
        std::string s;
        for (u32 j = 0; j < len; j++)
        {
            const u16 c = Rd16(&r[a + off + j * 2]) ^ key;
            key = (u16)(key + 0x493D);
            if (c == 0xFFFF) break;
            s += G4Char(c);
        }
        out.push_back(s);
    }
    return out;
}
// (A HeartGold hack's species and move names, from its message files: national numbers kept to Arceus and Shadow
// Force, the names deciding after them.)
const HackNames& NamesFromNds(const std::string& romPath)
{
    static std::mutex m;
    static std::map<std::string, HackNames> kept;
    std::lock_guard<std::mutex> l(m);
    auto it = kept.find(romPath);
    if (it != kept.end()) return it->second;
    HackNames& h = kept[romPath];
    std::vector<u8> rom;
    size_t a = 0, b = 0;
    if (romPath.empty() || !ReadNdsInner(romPath, "a/0/2/7", rom)) return h;
    b = rom.size();
    for (const auto& f : NarcFiles(rom, a, b))
    {
        std::vector<std::string> msg = G4Messages(rom, f.first, f.second);
        if (msg.size() > 2 && (msg[1] == "Bulbasaur" || msg[1] == "BULBASAUR") && msg.size() > h.species.size()) h.species = msg;
        if (msg.size() > 2 && (msg[1] == "Pound" || msg[1] == "POUND") && (msg[2] == "Karate Chop" || msg[2] == "KARATE CHOP") && msg.size() > h.moves.size()) h.moves = msg;
    }
    if (h.species.size() < 494 || h.moves.size() < 468) return h;
    std::vector<std::pair<std::string, int>> sk, mk;
    for (int n = 1; n <= 1025; n++) sk.push_back({ NameKey(i18n::species(pksm::Language::ENG, pksm::Species{(u16)n})), n });
    for (int n = 1; n <= 919; n++) mk.push_back({ NameKey(i18n::move(pksm::Language::ENG, pksm::Move{(u16)n})), n });
    std::vector<bool> seen(1026, false);
    h.nat.assign(h.species.size(), 0);
    h.form.assign(h.species.size(), false);
    for (size_t k = 1; k < h.species.size(); k++)
    {
        const int n = k <= 493 ? (int)k : MatchName(h.species[k], 11, sk);
        h.nat[k] = n;
        if (n > 0) { h.form[k] = seen[n]; seen[n] = true; }
    }
    h.natMove.assign(h.moves.size(), 0);
    for (size_t k = 1; k < h.moves.size(); k++) h.natMove[k] = k <= 467 ? (int)k : MatchName(h.moves[k], 13, mk);
    h.ok = true;
    return h;
}

std::mutex& HackRomLock() { static std::mutex m; return m; }
std::map<std::string, std::string>& HackRoms() { static std::map<std::string, std::string> m; return m; }

u16 G3Checksum(const u8* p, size_t len)
{
    u32 t = 0;
    for (size_t o = 0; o + 4 <= (len & ~(size_t)3); o += 4) t += Rd32(p + o);
    return (u16)(t + (t >> 16));
}
const u16 CFRU_WINDOWS[14] = { 0xF24, 0xFF0, 0xFF0, 0xFF0, 0xD98, 0xFF0, 0xFF0, 0xFF0, 0xFF0, 0xFF0, 0xFF0, 0xFF0, 0xFF0, 0x450 };
const u16 FRLG_WINDOWS[14] = { 0xF2C, 0xF80, 0xF80, 0xF80, 0xF08, 0xF80, 0xF80, 0xF80, 0xF80, 0xF80, 0xF80, 0xF80, 0xF80, 0x7D0 };
// (Each section's newest copy; -1: none. unbound: any signature, else FireRed's family only.)
void CfruSections(const u8* d, int off[14], bool unbound)
{
    u32 idx[14] = {};
    for (int i = 0; i < 14; i++) off[i] = -1;
    for (int s = 0; s < 32; s++)
    {
        const u8* p = d + s * 0x1000;
        if (!unbound && (Rd32(p + 0xFF8) & 0xFFFFFF00u) != 0x08012000u) continue;
        if (unbound && Rd32(p + 0xFF8) != 0x01121999u && Rd32(p + 0xFF8) != 0x01122000u) continue;
        const u16 id = Rd16(p + 0xFF4);
        if (id >= 14) continue;
        const u32 n = Rd32(p + 0xFFC);
        if (off[id] < 0 || n >= idx[id]) { off[id] = s * 0x1000; idx[id] = n; }
    }
}
// 0: not CFRU; 1: Radical Red's layout; 2: Unbound's.
int CfruKind(const u8* d, size_t n)
{
    if (n < 0x20000) return 0;
    int stamps = 0;
    for (int s = 0; s < 32; s++) if (Rd32(d + s * 0x1000 + 0xFF8) == 0x01121999u || Rd32(d + s * 0x1000 + 0xFF8) == 0x01122000u) stamps++;
    if (stamps >= 8) return 2;
    int off[14];
    CfruSections(d, off, false);
    int frlgBad = 0;
    for (int i = 0; i < 14; i++)
    {
        if (off[i] < 0) return 0;
        const u16 stored = Rd16(d + off[i] + 0xFF6);
        if (G3Checksum(d + off[i], CFRU_WINDOWS[i]) != stored) return 0;
        if (G3Checksum(d + off[i], FRLG_WINDOWS[i]) != stored) frlgBad++;
    }
    if (!frlgBad) return 0; // FireRed itself
    bool erased = true;
    for (size_t o = 0x1E000; o < 0x20000 && erased; o++) erased = d[o] == 0xFF;
    if (erased) return 0; // another hack with these windows (Fire Red Extended): not claimed
    return Rd32(d + off[1] + 0x34) <= 6 ? 1 : 0;
}
// CFRU's balls (the engine's item order, from Master Ball) and the Ball numbers of the newer games.
int CfruBallToPksm(int b)
{
    if (b >= 0 && b < 16) return b + 1;
    if (b >= 17 && b <= 24) return b;
    if (b == 25) return 26;
    if (b == 26) return 25;
    return 4; // (a Poke Ball)
}
int PksmBallToCfru(int b)
{
    for (int c = 0; c <= 26; c++) if (c != 16 && CfruBallToPksm(c) == b) return c;
    return 3; // (one the hack lacks: a Poke Ball)
}
// Where byte i of box b's place s is in the file; false: the save has no such place. Radical Red: boxes 1-19 in the
// stream of sections 5-13, 20-22 in the raw sectors 30-31. Unbound: 1-19 in the stream of sections 5-12 (box 19 as far
// as it reaches), 20-22 at fixed places in sectors 30-31, 23-24 in SaveBlock1 (sections 1-3), 25 its preset box in
// section 0.
bool CfruSlotFile(const int kind, const int off[14], int b, int s, size_t i, size_t& file)
{
    const size_t BOX = 30 * 58, at = (size_t)s * 58 + i;
    if (s < 0 || s >= 30 || i >= 58 || b < 0) return false;
    if (b < 19)
    {
        const int last = kind == 1 ? 13 : 12;
        size_t total = 0;
        for (int id = 5; id <= last; id++) total += kind == 1 ? CFRU_WINDOWS[id] : 0xFF0;
        const size_t a0 = 4 + b * BOX + (size_t)s * 58;
        if (a0 + 58 > total) return false;
        size_t a = a0 + i;
        for (int id = 5; id <= last; id++)
        {
            const size_t len = kind == 1 ? CFRU_WINDOWS[id] : 0xFF0;
            if (a < len) { file = off[id] + a; return true; }
            a -= len;
        }
        return false;
    }
    if (kind == 1)
    {
        if (b > 21) return false;
        const size_t ro = 0xB0C + (b - 19) * BOX + at;
        file = ro < 0xFF0 ? 0x1E000 + ro : 0x1F000 + (ro - 0xFF0);
        return true;
    }
    switch (b)
    {
        case 19: if (s > 20) return false; file = 0x1EB0C + at; return true;
        case 20: file = 0x1F1E8 + at; return true;
        case 21: file = 0x1F8B4 + at; return true;
        case 22:
        case 23:
        {
            const size_t bo = 0x1F08 + (b - 22) * BOX + at;
            const int sec = 1 + (int)(bo / 0xFF0);
            if (sec > 4) return false;
            file = off[sec] + bo % 0xFF0;
            return true;
        }
        case 24: file = off[0] + 0xB0 + at; return true;
    }
    return false;
}
// One 58-byte Pokemon, as a Generation 7 (or 9) one with national numbers, and what its box shows.
void CfruMon(const u8* r, const HackNames& h, int box, int slot, Save::Impl::HackSlot& out)
{
    out.raw.assign(r, r + 58);
    const u16 sp = Rd16(r + 0x1C);
    if (sp == 0) return;
    out.any = true;
    const std::string romName = sp < h.species.size() ? h.species[sp] : std::string();
    const int nat = sp < h.nat.size() ? h.nat[sp] : 0;
    const u32 pid = Rd32(r), ids = Rd32(r + 4), exp = Rd32(r + 0x20), iv = Rd32(r + 0x36);
    const std::string nick = G3Text(r + 8, 10), ot = G3Text(r + 0x14, 7);
    Mon& m = out.shown;
    m.box = box;
    m.slot = slot;
    m.pid = pid;
    m.nickname = nick;
    m.trainer = ot;
    m.egg = (iv & 0x80000000u) != 0;
    m.speciesName = Upper(romName.empty() ? std::string("?") : romName);
    m.shiny = (((ids & 0xFFFF) ^ (ids >> 16) ^ (pid & 0xFFFF) ^ (pid >> 16)) < 16);
    if (nat <= 0 || nat > 1025) return; // (one the national list has no name for: shown, but nothing more)
    // (Generation 7 knows every species to Melmetal and their stats; Generation 9 the ones after.)
    std::unique_ptr<pksm::PKX> pk;
    if (nat <= 807) pk = pksm::PKX::getPKM<pksm::PK7>(nullptr, 0);
    else pk = pksm::PKX::getPKM<pksm::PK9>(nullptr, 0);
    if (!pk) return;
    pk->species(pksm::Species{(u16)nat});
    pk->PID(pid);
    pk->encryptionConstant(pid);
    pk->TID((u16)(ids & 0xFFFF));
    pk->SID((u16)(ids >> 16));
    pk->language(pksm::Language::ENG);
    pk->experience(exp);
    pk->nature(pksm::Nature{(u8)(pid % 25)});
    pk->otName(ot.empty() ? std::string("-") : ot);
    pk->nickname(nick.empty() ? romName : nick);
    pk->nicknamed(NameKey(nick) != NameKey(romName));
    pk->otFriendship(r[0x25]);
    pk->egg(m.egg);
    const pksm::Stat order[6] = { pksm::Stat::HP, pksm::Stat::ATK, pksm::Stat::DEF, pksm::Stat::SPD, pksm::Stat::SPATK, pksm::Stat::SPDEF };
    for (int i = 0; i < 6; i++) pk->iv(order[i], (u8)((iv >> (5 * i)) & 0x1F));
    for (int i = 0; i < 6; i++) pk->ev(order[i], r[0x2C + i]);
    u64 packed = 0;
    for (int i = 0; i < 5; i++) packed |= (u64)r[0x27 + i] << (8 * i);
    for (int i = 0; i < 4; i++)
    {
        const u16 mv = (u16)((packed >> (10 * i)) & 0x3FF);
        const int nm = mv < h.natMove.size() ? h.natMove[mv] : 0;
        pk->move((u8)i, pksm::Move{(u16)nm});
    }
    pk->ball(pksm::Ball{(u8)CfruBallToPksm(r[0x26])});
    const u16 metInfo = Rd16(r + 0x34);
    pk->metLevel((u8)(metInfo & 0x7F));
    pk->otGender((metInfo & 0x8000) ? pksm::Gender::Female : pksm::Gender::Male);
    if (iv & 0x40000000u) pk->setAbility(2);
    pk->refreshChecksum();
    m = MonOf(*pk, box, slot);
    m.speciesName = Upper(romName);
    m.egg = (iv & 0x80000000u) != 0;
    m.shiny = (((ids & 0xFFFF) ^ (ids >> 16) ^ (pid & 0xFFFF) ^ (pid >> 16)) < 16);
    m.heldItem = 0;
    out.pk = std::move(pk);
}
// (A Generation 4 hack's Pokemon: as it is where its species and moves have Generation 4 numbers, else as a newer
// one with national numbers; one the national list has no name for, or a form, is shown and nothing more.)
void G4HackMon(const u8* raw, const HackNames& h, int box, int slot, Save::Impl::HackSlot& out, int gen = 4)
{
    out.raw.assign(raw, raw + 136);
    if (Rd32(raw) == 0 && Rd16(raw + 6) == 0) return;
    std::vector<u8> copy(raw, raw + 136);
    auto pk4 = pksm::PKX::getPKM(gen == 5 ? pksm::Generation::FIVE : pksm::Generation::FOUR, copy.data(), copy.size());
    if (!pk4) return;
    const u16 sp = u16(pk4->species());
    if (sp == 0) return;
    out.any = true;
    const std::string romName = sp < h.species.size() ? h.species[sp] : std::string();
    const int nat = sp < h.nat.size() ? h.nat[sp] : 0;
    Mon& m = out.shown;
    m.box = box;
    m.slot = slot;
    m.pid = pk4->PID();
    m.nickname = pk4->nickname();
    m.trainer = pk4->otName();
    m.egg = pk4->egg();
    m.shiny = pk4->shiny();
    m.speciesName = Upper(romName.empty() ? std::string("?") : romName);
    if (nat <= 0 || nat > 1025 || (sp < h.form.size() && h.form[sp])) return;
    int moves[4];
    bool old = nat <= (gen == 5 ? 649 : 493);
    for (int i = 0; i < 4; i++)
    {
        const u16 mv = u16(pk4->move((u8)i));
        moves[i] = mv < h.natMove.size() ? h.natMove[mv] : 0;
        if (moves[i] > (gen == 5 ? 559 : 467)) old = false;
    }
    std::unique_ptr<pksm::PKX> pk;
    if (old)
    {
        pk = pk4->clone();
        pk->species(pksm::Species{(u16)nat});
        for (int i = 0; i < 4; i++) pk->move((u8)i, pksm::Move{(u16)moves[i]});
        if (u16(pk->heldItem()) > (gen == 5 ? 638 : 536)) pk->heldItem(0); // (an item the hack added)
    }
    else
    {
        if (nat <= 807) pk = pksm::PKX::getPKM<pksm::PK7>(nullptr, 0);
        else pk = pksm::PKX::getPKM<pksm::PK9>(nullptr, 0);
        if (!pk) return;
        pk->species(pksm::Species{(u16)nat});
        pk->PID(pk4->PID());
        pk->encryptionConstant(pk4->PID());
        pk->TID(pk4->TID());
        pk->SID(pk4->SID());
        pk->language(pksm::Language::ENG);
        pk->experience(pk4->experience());
        pk->nature(pksm::Nature{(u8)(pk4->PID() % 25)});
        pk->otName(m.trainer.empty() ? std::string("-") : m.trainer);
        pk->nickname(m.nickname.empty() ? romName : m.nickname);
        pk->nicknamed(NameKey(m.nickname) != NameKey(romName));
        pk->otFriendship(pk4->otFriendship());
        pk->egg(m.egg);
        const pksm::Stat order[6] = { pksm::Stat::HP, pksm::Stat::ATK, pksm::Stat::DEF, pksm::Stat::SPD, pksm::Stat::SPATK, pksm::Stat::SPDEF };
        for (int i = 0; i < 6; i++) { pk->iv(order[i], pk4->iv(order[i])); pk->ev(order[i], pk4->ev(order[i])); }
        for (int i = 0; i < 4; i++) pk->move((u8)i, pksm::Move{(u16)moves[i]});
        pk->ball(pk4->ball());
        pk->metLevel(pk4->metLevel());
        pk->otGender(pk4->otGender());
    }
    pk->refreshChecksum();
    m = MonOf(*pk, box, slot);
    m.speciesName = Upper(romName);
    m.egg = pk4->egg();
    m.shiny = pk4->shiny();
    if (!old) m.heldItem = 0;
    out.pk = std::move(pk);
}
u16 Ccitt16(const u8* p, size_t n)
{
    u16 c = 0xFFFF;
    for (size_t i = 0; i < n; i++)
    {
        c ^= (u16)(p[i] << 8);
        for (int k = 0; k < 8; k++) c = (c & 0x8000) ? (u16)((c << 1) ^ 0x1021) : (u16)(c << 1);
    }
    return c;
}
// (A HeartGold-layout block of a Generation 4 hack: where it starts, how long it is, and its save count, from a footer
// whose checksum is right.)
struct G4Block { size_t start = 0, size = 0; u32 count = 0; };
std::vector<G4Block> G4Blocks(const std::vector<u8>& f, size_t from, size_t to)
{
    std::vector<G4Block> out;
    for (size_t i = from + 0x10; i + 8 <= to; i += 4)
    {
        if (Rd32(&f[i]) != 0x20060623) continue;
        const u32 size = Rd32(&f[i - 4]);
        if (size < 0x1000 || i + 8 < (size_t)size || i + 8 - size < from) continue;
        const size_t start = i + 8 - size;
        if (Ccitt16(&f[start], size - 0x10) != Rd16(&f[i + 6])) continue;
        out.push_back({ start, size, Rd32(&f[i - 8]) });
    }
    return out;
}
bool G4HackLoad(Save::Impl& d, const std::vector<u8>& file, const std::string& romPath)
{
    if (file.size() < 0x80000) return false;
    // (Each copy: a general block at its start and the boxes' block after it; the newer of each, as the game does.)
    const G4Block* gen = nullptr;
    const G4Block* box = nullptr;
    std::vector<G4Block> copies[2] = { G4Blocks(file, 0, 0x40000), G4Blocks(file, 0x40000, 0x80000) };
    for (int c = 0; c < 2; c++)
    {
        if (copies[c].size() != 2 || copies[c][0].start != (size_t)c * 0x40000) continue;
        if (!gen || copies[c][0].count > gen->count) gen = &copies[c][0];
        if (!box || copies[c][1].count > box->count) box = &copies[c][1];
    }
    if (!gen || !box || box->size < 0x1000 * 18 + 0x10) return false;
    if (gen->size == 0xF628 && box->size == 0x12310) return false; // (HeartGold itself: not a hack's room)
    // (A HeartGold save the Hub can ask the trainer's name of: the general block under HeartGold's own footer.)
    auto shell = std::shared_ptr<u8[]>(new u8[0x80000]());
    const u32 len = 0xF628, magic = 0x20060623;
    for (size_t at : { (size_t)0, (size_t)0x40000 }) // (both copies the same, so either is the current one)
    {
        std::copy(file.begin() + gen->start, file.begin() + gen->start + std::min<size_t>(gen->size - 0x10, 0xF618), shell.get() + at);
        memcpy(shell.get() + at + 0xF61C, &len, 4);
        memcpy(shell.get() + at + 0xF620, &magic, 4);
    }
    d.sav = pksm::Sav::getSave(shell, 0x80000);
    if (!d.sav || GenNumber(d.sav->generation()) != 4) { d.sav.reset(); return false; }
    const HackNames& h = NamesFromNds(romPath);
    const int boxes = (int)((box->size - 0x10) / 0x1000);
    const size_t names = box->start + (size_t)boxes * 0x1000 + 8;
    for (int b = 0; b < boxes; b++)
    {
        d.cfruBoxes.emplace_back(30);
        for (int s = 0; s < 30; s++) G4HackMon(&file[box->start + (size_t)b * 0x1000 + (size_t)s * 136], h, b, s, d.cfruBoxes.back()[s]);
        std::string n = names + (size_t)b * 0x28 + 0x28 <= box->start + box->size - 0x10 ? G4Text(&file[names + (size_t)b * 0x28], 20) : std::string();
        d.cfruNames.push_back(n.empty() ? "BOX " + std::to_string(b + 1) : n);
    }
    d.cfru = true;
    d.cfruKind = 3;
    d.cfruGame = romPath.empty() ? std::string("HeartGold hack") : S(P(romPath).stem());
    d.cfruTables = &h;
    // (Written back into the block it was read from, with that block's checksum made again.)
    d.cfruOff[0] = (int)box->start;
    d.cfruOff[1] = (int)box->size;
    d.cfruImage = file;
    d.cfruOrig = file;
    d.cfruWritable = h.ok;
    if (getenv("SSR_LIST_HUB"))
    {
        int all = 0, named = 0;
        for (const auto& b : d.cfruBoxes) for (const auto& x : b) if (x.any) { all++; if (x.pk) named++; }
        fprintf(stderr, "test: hack %s: %d boxes, %d pokemon, %d with national numbers; ROM names %d species, %d moves\n",
                d.cfruGame.c_str(), boxes, all, named, (int)h.species.size(), (int)h.moves.size());
    }
    return true;
}
// --- pokeemerald-expansion hacks (Emerald Imperium; PKForge's idea, FullDex's own code) ---
// The save keeps Emerald's 32 sectors; the boxes are 14 of 30 80-byte records across sections 5-13 (0xF80 each, the last
// 0x7D0), after a 4-byte current box, names at 0x8344. A record is Gen 3's: its 48 bytes XORed with PID ^ OTID and
// shuffled by PID % 24, but the expansion packs its fields: 11-bit species and moves, 21-bit EXP, the ball in growth.
const char EXP_ORDER[24][5] = { "GAEM", "GAME", "GEAM", "GEMA", "GMAE", "GMEA", "AGEM", "AGME", "AEGM", "AEMG", "AMGE", "AMEG",
                                "EGAM", "EGMA", "EAGM", "EAMG", "EMGA", "EMAG", "MGAE", "MGEA", "MAGE", "MAEG", "MEGA", "MEAG" };
int ExpSub(char c) { return c == 'G' ? 0 : c == 'A' ? 1 : c == 'E' ? 2 : 3; }
void Put32(u8* p, u32 v) { p[0] = (u8)v; p[1] = (u8)(v >> 8); p[2] = (u8)(v >> 16); p[3] = (u8)(v >> 24); }
// (The four substructs, decrypted, in Growth Attacks EVs Misc order; false when the record's checksum is wrong.)
bool ExpDecrypt(const u8* r, u8 out[48])
{
    const u32 pid = Rd32(r), key = pid ^ Rd32(r + 4);
    u8 raw[48];
    for (int i = 0; i < 48; i += 4) Put32(raw + i, Rd32(r + 0x20 + i) ^ key);
    u16 sum = 0;
    for (int i = 0; i < 48; i += 2) sum = (u16)(sum + Rd16(raw + i));
    const char* o = EXP_ORDER[pid % 24];
    for (int i = 0; i < 4; i++) memcpy(out + 12 * ExpSub(o[i]), raw + 12 * i, 12);
    return sum == Rd16(r + 0x1C);
}
void ExpEncrypt(u8* r, const u8 sub[48])
{
    const u32 pid = Rd32(r), key = pid ^ Rd32(r + 4);
    u16 sum = 0;
    for (int i = 0; i < 48; i += 2) sum = (u16)(sum + Rd16(sub + i));
    r[0x1C] = (u8)sum;
    r[0x1D] = (u8)(sum >> 8);
    const char* o = EXP_ORDER[pid % 24];
    u8 raw[48];
    for (int i = 0; i < 4; i++) memcpy(raw + 12 * i, sub + 12 * ExpSub(o[i]), 12);
    for (int i = 0; i < 48; i += 4) Put32(r + 0x20 + i, Rd32(raw + i) ^ key);
}
u32 Bits(const u8* p, int bit, int width)
{
    u32 v = 0;
    for (int i = 0; i < width; i++) v |= (u32)((p[(bit + i) >> 3] >> ((bit + i) & 7)) & 1) << i;
    return v;
}
void SetBits(u8* p, int bit, int width, u32 v)
{
    for (int i = 0; i < width; i++)
    {
        const int q = bit + i;
        p[q >> 3] = (u8)((p[q >> 3] & ~(1 << (q & 7))) | (((v >> i) & 1) << (q & 7)));
    }
}
// (The expansion's ball numbers, as PKSM's: Poke, Great, Ultra, Master, Premier, Heal, Net, Nest, Dive, Dusk, Timer, Quick,
// Repeat, Luxury, Level, Lure, Moon, Friend, Love, Fast, Heavy, Dream, Safari, Sport, Park (none), Beast, Cherish.)
const u8 EXP_BALLS[28] = { 0, 4, 3, 2, 1, 12, 14, 6, 8, 7, 13, 10, 15, 9, 11, 18, 19, 23, 22, 21, 17, 20, 25, 5, 24, 0, 26, 16 };
int ExpBallToPksm(int b) { return b >= 0 && b < 28 && EXP_BALLS[b] ? EXP_BALLS[b] : 4; }
int PksmBallToExp(int b)
{
    for (int i = 1; i < 28; i++) if (EXP_BALLS[i] == b) return i;
    return 1; // (one the hack lacks: a Poke Ball)
}
// (Its names: the species and move tables found in the player's ROM at any stride; species in national order to Pecharunt
// and moves to Hyperspace Fury where the ROM has no table, the names deciding after them.)
const HackNames& NamesFromExpansionRom(const std::string& romPath)
{
    static std::mutex m;
    static std::map<std::string, HackNames> kept;
    std::lock_guard<std::mutex> l(m);
    auto it = kept.find(romPath);
    if (it != kept.end()) return it->second;
    HackNames& h = kept[romPath];
    std::vector<u8> rom;
    if (!romPath.empty() && ReadFile(romPath, rom) && rom.size() >= 0x100000)
    {
        h.species = RomNames(rom, "Bulbasaur", "Ivysaur", 256);
        if (h.species.empty()) h.species = RomNames(rom, "BULBASAUR", "IVYSAUR", 256);
        h.moves = RomNames(rom, "Pound", "Karate Chop", 256);
        if (h.moves.empty()) h.moves = RomNames(rom, "POUND", "KARATE CHOP", 256);
    }
    std::vector<std::pair<std::string, int>> sk, mk;
    for (int n = 1; n <= 1025; n++) sk.push_back({ NameKey(i18n::species(pksm::Language::ENG, pksm::Species{(u16)n})), n });
    for (int n = 1; n <= 919; n++) mk.push_back({ NameKey(i18n::move(pksm::Language::ENG, pksm::Move{(u16)n})), n });
    const size_t ns = std::max<size_t>(h.species.size(), 1026);
    h.species.resize(ns);
    std::vector<bool> seen(1026, false);
    h.nat.assign(ns, 0);
    h.form.assign(ns, false);
    for (size_t k = 1; k < ns; k++)
    {
        int n = h.species[k].empty() ? 0 : MatchName(h.species[k], 13, sk);
        if (!n && h.species[k].empty() && k <= 1025) n = (int)k;
        h.nat[k] = n;
        if (h.species[k].empty() && n > 0) h.species[k] = i18n::species(pksm::Language::ENG, pksm::Species{(u16)n});
        if (n > 0) { h.form[k] = seen[n]; seen[n] = true; }
    }
    const size_t nm = std::max<size_t>(h.moves.size(), 622);
    h.moves.resize(nm);
    h.natMove.assign(nm, 0);
    for (size_t k = 1; k < nm; k++) h.natMove[k] = k <= 621 ? (int)k : h.moves[k].empty() ? 0 : MatchName(h.moves[k], 16, mk);
    h.ok = true;
    return h;
}
void ExpMon(const u8* r, const HackNames& h, int box, int slot, Save::Impl::HackSlot& out)
{
    out.raw.assign(r, r + 80);
    if (Rd32(r) == 0 && Rd32(r + 4) == 0) return;
    u8 s[48];
    const bool good = ExpDecrypt(r, s);
    const u16 sp = (u16)(Rd16(s) & 0x7FF);
    Mon& m = out.shown;
    m.box = box;
    m.slot = slot;
    if (!good) { out.any = true; m.speciesName = "BAD EGG"; return; }
    if (sp == 0) return;
    out.any = true;
    const u8 *G = s, *A = s + 12, *E = s + 24, *M = s + 36;
    const std::string romName = sp < h.species.size() ? h.species[sp] : std::string();
    const int nat = sp < h.nat.size() ? h.nat[sp] : 0;
    const u32 pid = Rd32(r), ids = Rd32(r + 4), iv = Rd32(M + 4);
    const std::string nick = G3Text(r + 8, 10), ot = G3Text(r + 0x14, 7);
    m.pid = pid;
    m.nickname = nick;
    m.trainer = ot;
    m.egg = (iv & 0x40000000u) != 0;
    m.speciesName = Upper(romName.empty() ? std::string("?") : romName);
    m.shiny = (((ids & 0xFFFF) ^ (ids >> 16) ^ (pid & 0xFFFF) ^ (pid >> 16)) < 8);
    if (nat <= 0 || nat > 1025 || (sp < h.form.size() && h.form[sp])) return;
    std::unique_ptr<pksm::PKX> pk;
    if (nat <= 807) pk = pksm::PKX::getPKM<pksm::PK7>(nullptr, 0);
    else pk = pksm::PKX::getPKM<pksm::PK9>(nullptr, 0);
    if (!pk) return;
    pk->species(pksm::Species{(u16)nat});
    pk->PID(pid);
    pk->encryptionConstant(pid);
    pk->TID((u16)(ids & 0xFFFF));
    pk->SID((u16)(ids >> 16));
    pk->language(pksm::Language::ENG);
    pk->experience(Bits(G, 32, 21));
    int nature = (int)(pid % 25) ^ (r[0x12] >> 3);
    if (nature >= 25) nature = (int)(pid % 25);
    pk->nature(pksm::Nature{(u8)nature});
    pk->otName(ot.empty() ? std::string("-") : ot);
    pk->nickname(nick.empty() ? romName : nick);
    pk->nicknamed(NameKey(nick) != NameKey(romName));
    pk->otFriendship(G[9]);
    pk->egg(m.egg);
    const pksm::Stat order[6] = { pksm::Stat::HP, pksm::Stat::ATK, pksm::Stat::DEF, pksm::Stat::SPD, pksm::Stat::SPATK, pksm::Stat::SPDEF };
    for (int i = 0; i < 6; i++) { pk->iv(order[i], (u8)((iv >> (5 * i)) & 0x1F)); pk->ev(order[i], E[i]); }
    for (int i = 0; i < 4; i++)
    {
        const u32 mv = Bits(A, 16 * i, 11);
        pk->move((u8)i, pksm::Move{(u16)(mv < h.natMove.size() ? h.natMove[mv] : 0)});
    }
    pk->ball(pksm::Ball{(u8)ExpBallToPksm((int)Bits(G, 80, 6))});
    pk->metLevel((u8)Bits(M, 16, 7));
    pk->otGender(Bits(M, 31, 1) ? pksm::Gender::Female : pksm::Gender::Male);
    const u32 slotA = Bits(M, 93, 2);
    pk->setAbility(slotA == 2 ? 2 : (u8)(slotA & 1));
    pk->refreshChecksum();
    m = MonOf(*pk, box, slot);
    m.speciesName = Upper(romName);
    m.egg = (iv & 0x40000000u) != 0;
    m.shiny = (((ids & 0xFFFF) ^ (ids >> 16) ^ (pid & 0xFFFF) ^ (pid >> 16)) < 8);
    m.heldItem = 0;
    out.pk = std::move(pk);
}
// (A byte of the storage stream, as its place in the file: from sector id first on, chunk bytes a sector.)
bool ExpStreamFile(const std::vector<int>& off, int first, int chunk, size_t so, size_t& file)
{
    const size_t id = (size_t)first + so / (size_t)chunk, in = so % (size_t)chunk;
    if (id >= off.size() || off[id] < 0) return false;
    file = (size_t)off[id] + in;
    return true;
}
bool ExpSlotFile(const std::vector<int>& off, int first, int chunk, int b, int s, size_t i, size_t& file)
{
    return ExpStreamFile(off, first, chunk, 4 + ((size_t)b * 30 + (size_t)s) * 80 + i, file);
}
// (Where the storage is: the box names prove it. They sit 0x8344 into the stream, nine bytes each, numbered "Box1"
// or "BOX 1" on; the sector holding them and the chunk size that puts them there give the stream's first sector.
// Emerald's own, sections 5-13 of 0xF80, when no names are found.)
void ExpFindStorage(const std::vector<u8>& file, const std::vector<int>& off, int& first, int& chunk)
{
    first = 5;
    chunk = 0xF80;
    auto endsWith = [](const std::string& t, const std::string& n) { return t.size() > n.size() && t.compare(t.size() - n.size(), n.size(), n) == 0; };
    for (int id = 0; id < (int)off.size(); id++)
    {
        if (off[id] < 0) continue;
        const u8* p = &file[(size_t)off[id]];
        for (int k = 0; k + 9 * 3 < 0xFF0; k++)
        {
            if (!G3Char(p[k])) continue;
            const std::string a = G3Text(p + k, 9), b = G3Text(p + k + 9, 9), c = G3Text(p + k + 18, 9);
            if (a.size() < 2 || !endsWith(a, "1") || !endsWith(b, "2") || !endsWith(c, "3") || a.substr(0, a.size() - 1) != b.substr(0, b.size() - 1)) continue;
            for (int ch : { 0xF80, 0xFF0, 0xFF4 })
            {
                const int before = 0x8344 - k;
                if (before < 0 || before % ch != 0 || id - before / ch < 1) continue;
                first = id - before / ch;
                chunk = ch;
                return;
            }
        }
    }
}
// An expansion save: read when the ROM is one the Hub knows is on the expansion (named), or when the save itself proves
// the expansion's SaveBlock3 (a SaveBlock1 sector that sums only with the 116 bytes after Emerald's 0xF80); writable only
// when named and every box section's checksum window is proven.
bool ExpLoad(Save::Impl& d, const std::vector<u8>& file, const std::string& romPath, bool named)
{
    if (file.size() < 0x20000) return false;
    std::vector<int> off(32, -1);
    u32 idx[32] = {};
    for (int sct = 0; sct < 32; sct++)
    {
        const u8* p = &file[(size_t)sct * 0x1000];
        if (Rd32(p + 0xFF8) != 0x08012025u) continue;
        const u16 id = Rd16(p + 0xFF4);
        if (id >= 32) continue;
        const u32 n = Rd32(p + 0xFFC);
        if (off[id] < 0 || n >= idx[id]) { off[id] = sct * 0x1000; idx[id] = n; }
    }
    for (int i = 0; i < 14; i++) if (off[i] < 0) return false;
    int first = 5, chunk = 0xF80;
    ExpFindStorage(file, off, first, chunk);
    bool sb3 = false;
    for (int id = 1; id <= 3; id++)
    {
        const u8* p = &file[(size_t)off[id]];
        const u16 stored = Rd16(p + 0xFF6);
        if (G3Checksum(p, 0xFF4) == stored && G3Checksum(p, 0xF80) != stored) sb3 = true;
    }
    if (!named && !sb3) return false;
    const HackNames& h = NamesFromExpansionRom(romPath);
    int boxes = 14;
    {
        // (Emerald Rogue: box 11 on is its own save block, which starts with its version (u16), its format (u8) and 27615.)
        u8 rb[5];
        bool all = true;
        for (size_t i = 0; i < 5 && all; i++)
        {
            size_t f = 0;
            all = ExpStreamFile(off, first, chunk, 4 + 10 * 30 * 80 + i, f);
            if (all) rb[i] = file[f];
        }
        if (all && Rd16(rb + 3) == 27615) boxes = 10;
    }
    for (int b = 0; b < boxes; b++)
    {
        d.cfruBoxes.emplace_back(30);
        for (int s = 0; s < 30; s++)
        {
            u8 r[80];
            bool all = true;
            for (size_t i = 0; i < 80 && all; i++)
            {
                size_t f = 0;
                all = ExpSlotFile(off, first, chunk, b, s, i, f);
                if (all) r[i] = file[f];
            }
            if (all) ExpMon(r, h, b, s, d.cfruBoxes.back()[s]);
        }
        std::string n;
        {
            u8 nb[9];
            bool all = true;
            for (size_t i = 0; i < 9 && all; i++)
            {
                size_t f = 0;
                all = ExpStreamFile(off, first, chunk, 0x8344 + (size_t)b * 9 + i, f);
                if (all) nb[i] = file[f];
            }
            if (all) n = G3Text(nb, 9);
        }
        while (!n.empty() && n.back() == ' ') n.pop_back();
        d.cfruNames.push_back(n.empty() ? "BOX " + std::to_string(b + 1) : n);
    }
    d.cfru = true;
    d.cfruKind = 4;
    d.cfruGame = romPath.empty() ? std::string("Expansion hack") : S(P(romPath).stem());
    d.expOff = off;
    d.expFirst = first;
    d.expChunk = chunk;
    d.cfruImage.assign(file.begin(), file.begin() + 0x20000);
    d.cfruOrig = d.cfruImage;
    d.cfruTables = &h;
    d.cfruWritable = named;
    // (The storage sectors' checksums: over the chunk the save keeps there, proven against what each one stores.)
    const int last = first + (int)((0x8344 + 14 * 9 + 14 + (size_t)chunk - 1) / (size_t)chunk) - 1;
    for (int id = first; id <= last; id++)
    {
        if (id >= (int)off.size() || off[id] < 0) { d.cfruWritable = false; continue; }
        const u16 stored = Rd16(&file[(size_t)off[id] + 0xFF6]);
        if (G3Checksum(&file[(size_t)off[id]], (size_t)chunk) != stored) d.cfruWritable = false;
    }
    if (getenv("SSR_LIST_HUB"))
    {
        int all = 0, named2 = 0;
        for (const auto& b : d.cfruBoxes) for (const auto& x : b) if (x.any) { all++; if (x.pk) named2++; }
        fprintf(stderr, "test: hack %s (expansion): storage from id %d, %X a sector; %d boxes, %d pokemon, %d with national numbers; ROM names %d species, %d moves; writable %d\n",
                d.cfruGame.c_str(), first, chunk, (int)d.cfruBoxes.size(), all, named2, (int)h.species.size(), (int)h.moves.size(), d.cfruWritable ? 1 : 0);
    }
    return true;
}
// --- Boundless Black 2 (PKForge's idea, FullDex's own code) ---
// (A Generation 5 message file's lines: UTF-16, each line XORed from its end with a key rotated three bits a character.)
std::string Utf8(u16 c)
{
    std::string o;
    if (c < 0x80) o += (char)c;
    else if (c < 0x800) { o += (char)(0xC0 | (c >> 6)); o += (char)(0x80 | (c & 0x3F)); }
    else { o += (char)(0xE0 | (c >> 12)); o += (char)(0x80 | ((c >> 6) & 0x3F)); o += (char)(0x80 | (c & 0x3F)); }
    return o;
}
std::vector<std::string> G5Messages(const std::vector<u8>& r, size_t a, size_t b)
{
    std::vector<std::string> out;
    if (b < a + 0x10) return out;
    const u16 n = Rd16(&r[a + 2]);
    const size_t s0 = a + Rd32(&r[a + 0xC]);
    if (s0 + 4 + (size_t)n * 8 > b) return out;
    for (u32 i = 0; i < n; i++)
    {
        const size_t p = s0 + Rd32(&r[s0 + 4 + i * 8]);
        const u16 len = Rd16(&r[s0 + 8 + i * 8]);
        if (len == 0 || p + (size_t)len * 2 > b) return {};
        std::vector<u16> c(len);
        for (u16 j = 0; j < len; j++) c[j] = Rd16(&r[p + 2 * j]);
        u16 key = (u16)(c[len - 1] ^ 0xFFFF);
        for (int j = len - 1; j >= 0; j--) { c[j] ^= key; key = (u16)((key >> 3) | (key << 13)); }
        std::string t;
        for (u16 j = 0; j < len && c[j] != 0xFFFF; j++)
        {
            if (c[j] == 0xF000) break; // (a placeholder: none in a name)
            t += Utf8(c[j]);
        }
        out.push_back(t);
    }
    return out;
}
// (A Black 2 hack's species and move names from its message files: national numbers kept to Genesect and V-create,
// the names deciding after them.)
const HackNames& NamesFromNds5(const std::string& romPath)
{
    static std::mutex m;
    static std::map<std::string, HackNames> kept;
    std::lock_guard<std::mutex> l(m);
    auto it = kept.find(romPath);
    if (it != kept.end()) return it->second;
    HackNames& h = kept[romPath];
    std::vector<u8> rom;
    size_t a = 0, b = 0;
    if (romPath.empty() || !ReadNdsInner(romPath, "a/0/0/2", rom)) return h;
    b = rom.size();
    for (const auto& f : NarcFiles(rom, a, b))
    {
        std::vector<std::string> msg = G5Messages(rom, f.first, f.second);
        if (msg.size() > 2 && msg[1] == "Bulbasaur" && msg.size() > h.species.size()) h.species = msg;
        if (msg.size() > 2 && msg[1] == "Pound" && msg[2] == "Karate Chop" && msg.size() > h.moves.size()) h.moves = msg;
    }
    if (h.species.size() < 650 || h.moves.size() < 560) return h;
    std::vector<std::pair<std::string, int>> sk, mk;
    for (int n = 1; n <= 1025; n++) sk.push_back({ NameKey(i18n::species(pksm::Language::ENG, pksm::Species{(u16)n})), n });
    for (int n = 1; n <= 919; n++) mk.push_back({ NameKey(i18n::move(pksm::Language::ENG, pksm::Move{(u16)n})), n });
    std::vector<bool> seen(1026, false);
    h.nat.assign(h.species.size(), 0);
    h.form.assign(h.species.size(), false);
    for (size_t k = 1; k < h.species.size(); k++)
    {
        const int n = k <= 649 ? (int)k : MatchName(h.species[k], 11, sk);
        h.nat[k] = n;
        if (n > 0) { h.form[k] = seen[n]; seen[n] = true; }
    }
    h.natMove.assign(h.moves.size(), 0);
    for (size_t k = 1; k < h.moves.size(); k++) h.natMove[k] = k <= 559 ? (int)k : MatchName(h.moves[k], 17, mk);
    h.ok = true;
    return h;
}
// (Each block of a copy: its offset and length, its [u16 counter][u16 CRC] footer after it.)
const int BB2_BLOCKS[90][2] = {
    {0x00000, 0x03E0}, {0x00400, 0x0FF0}, {0x01400, 0x0FF0}, {0x02400, 0x0FF0}, {0x03400, 0x0FF0}, {0x04400, 0x0FF0},
    {0x05400, 0x0FF0}, {0x06400, 0x0FF0}, {0x07400, 0x0FF0}, {0x08400, 0x0FF0}, {0x09400, 0x0FF0}, {0x0A400, 0x0FF0}, {0x0B400, 0x0FF0}, {0x0C400, 0x0FF0}, {0x0D400, 0x0FF0}, {0x0E400, 0x0FF0}, {0x0F400, 0x0FF0}, {0x10400, 0x0FF0}, {0x11400, 0x0FF0}, {0x12400, 0x0FF0}, {0x13400, 0x0FF0}, {0x14400, 0x0FF0}, {0x15400, 0x0FF0}, {0x16400, 0x0FF0}, {0x17400, 0x0FF0}, {0x18400, 0x09EC}, {0x18E00, 0x0534}, {0x19400, 0x00B0}, {0x19500, 0x00A8}, {0x19600, 0x1338}, {0x1AA00, 0x07C4}, {0x1B200, 0x0D54}, {0x1C000, 0x0094}, {0x1C100, 0x0658}, {0x1C800, 0x0A94}, {0x1D300, 0x01AC}, {0x1D500, 0x03EC}, {0x1D900, 0x005C}, {0x1DA00, 0x01E0}, {0x1DC00, 0x00A8}, {0x1DD00, 0x0460}, {0x1E200, 0x1400}, {0x1F700, 0x02A4}, {0x1FA00, 0x00E0}, {0x1FB00, 0x034C}, {0x1FF00, 0x04E0}, {0x20400, 0x00F8}, {0x20500, 0x02FC}, {0x20800, 0x0094}, {0x20900, 0x035C}, {0x20D00, 0x01D4}, {0x20F00, 0x01E0}, {0x21100, 0x00F0}, {0x21200, 0x01B4}, {0x21400, 0x04DC}, {0x21900, 0x0034}, {0x21A00, 0x003C}, {0x21B00, 0x01AC}, {0x21D00, 0x0B90}, {0x22900, 0x00AC}, {0x22A00, 0x0850}, {0x23300, 0x0284}, {0x23600, 0x0010}, {0x23700, 0x00A8}, {0x23800, 0x016C}, {0x23A00, 0x0080}, {0x23B00, 0x00FC}, {0x23C00, 0x16A8}, {0x25300, 0x0498}, {0x25800, 0x0060}, {0x25900, 0x00FC}, {0x25A00, 0x03E4}, {0x25E00, 0x00F0}, {0x25F00, 0x0FF0}, {0x26F00, 0x0FF0}, {0x27F00, 0x0FF0}, {0x28F00, 0x0FF0}, {0x29F00, 0x0FF0}, {0x2AF00, 0x0FF0}, {0x2BF00, 0x0FF0}, {0x2CF00, 0x0FF0}, {0x2DF00, 0x0FF0}, {0x2EF00, 0x0FF0}, {0x2FF00, 0x0FF0}, {0x30F00, 0x0FF0}, {0x31F00, 0x0FF0}, {0x32F00, 0x0FF0}, {0x33F00, 0x0FF0}, {0x34F00, 0x0FF0}, {0x35F00, 0x0290}
};
const size_t BB2_MIRROR = 0xC5000, BB2_TABLE = 0x36200, BB2_COUNTER = 0x362B4, BB2_END = 0x362C4;
bool B2CopyValid(const std::vector<u8>& f, size_t c)
{
    if (Rd32(&f[c + 0x362BC]) != 0x31053527u || Rd32(&f[c + 0x362B8]) != BB2_END) return false;
    if (Ccitt16(&f[c + BB2_TABLE], BB2_COUNTER - BB2_TABLE) != Rd16(&f[c + 0x362C2])) return false;
    for (int k = 0; k < 90; k++)
    {
        const size_t o = c + (size_t)BB2_BLOCKS[k][0], n = (size_t)BB2_BLOCKS[k][1];
        const u16 crc = Ccitt16(&f[o], n);
        if (Rd16(&f[o + n + 2]) != crc || Rd16(&f[c + BB2_TABLE + 2 * (size_t)k]) != crc) return false;
    }
    return true;
}
// (The seal: the live B2DEXEXT slot keeps a SHA-256 of a salt, every block (index, length, bytes) and the table, and a
// SHA-256 of its own header, that hash zeroed, and its payload.)
std::array<u8, 32> B2Binding(const std::vector<u8>& f, size_t c)
{
    static const char salt[16] = { 'B', '2', 'D', 'E', 'X', '-', 'n', 'a', 't', 'i', 'v', 'e', '-', 'v', '2', 0 };
    std::vector<u8> buf(salt, salt + 16);
    for (int k = 0; k < 90; k++)
    {
        u8 head[8];
        Put32(head, (u32)k);
        Put32(head + 4, (u32)BB2_BLOCKS[k][1]);
        buf.insert(buf.end(), head, head + 8);
        buf.insert(buf.end(), f.begin() + (long)(c + (size_t)BB2_BLOCKS[k][0]), f.begin() + (long)(c + (size_t)BB2_BLOCKS[k][0] + (size_t)BB2_BLOCKS[k][1]));
    }
    buf.insert(buf.end(), f.begin() + (long)(c + BB2_TABLE), f.begin() + (long)(c + BB2_END));
    return pksm::crypto::sha256(std::span<const u8>(buf.data(), buf.size()));
}
std::array<u8, 32> B2SelfHash(const std::vector<u8>& f, size_t slot)
{
    std::vector<u8> buf(f.begin() + (long)slot, f.begin() + (long)slot + 0x80);
    std::fill(buf.begin() + 0x54, buf.begin() + 0x74, (u8)0);
    const u32 len = Rd32(&f[slot + 0x0C]);
    buf.insert(buf.end(), f.begin() + (long)slot + 0x80, f.begin() + (long)slot + 0x80 + len);
    return pksm::crypto::sha256(std::span<const u8>(buf.data(), buf.size()));
}
bool B2SlotIntact(const std::vector<u8>& f, size_t slot)
{
    if (memcmp(&f[slot], "B2DEXEXT", 8) != 0 || memcmp(&f[slot + 0x20000 - 16], "B2DEX-COMMIT-v1!", 16) != 0) return false;
    if (Rd32(&f[slot + 0x0C]) > 0x20000 - 0x80 - 16) return false;
    const auto h = B2SelfHash(f, slot);
    return memcmp(h.data(), &f[slot + 0x54], 32) == 0;
}
// (The live slot, when the save is as the game left it: both copies valid and the same, one intact slot of the save's
// counter, its binding and its copy of the Pokedex block matching. Else -1: read only.)
long B2LiveSlot(const std::vector<u8>& f)
{
    if (!B2CopyValid(f, 0) || !B2CopyValid(f, BB2_MIRROR) || !std::equal(f.begin(), f.begin() + (long)BB2_END, f.begin() + (long)BB2_MIRROR)) return -1;
    const u32 counter = Rd32(&f[BB2_COUNTER]);
    long live = -1;
    int count = 0;
    for (size_t slot : { (size_t)0x80000, (size_t)0xA0000 })
        if (B2SlotIntact(f, slot) && Rd32(&f[slot + 0x14]) == counter) { live = (long)slot; count++; }
    if (count != 1) return -1;
    const auto b = B2Binding(f, 0);
    if (memcmp(b.data(), &f[(size_t)live + 0x34], 32) != 0) return -1;
    const size_t dex = (size_t)BB2_BLOCKS[54][0], dexLen = (size_t)BB2_BLOCKS[54][1];
    if (Rd32(&f[(size_t)live + 0x0C]) < 0x4000 + dexLen || !std::equal(f.begin() + (long)dex, f.begin() + (long)(dex + dexLen), f.begin() + live + 0x80 + 0x4000)) return -1;
    return live;
}
// The save: 1 MB, Black 2's save twice (copy A at 0, B at 0xC5000), boxes 1-24 where Black 2 keeps them and 25-40 from
// 0x25F00, the hack's own checksum table at 0x36200 (magic 0x31053527 at 0x362BC). Read from copy A, read only: the game
// seals the save with a SHA-256 it checks at boot.
bool B2HackLoad(Save::Impl& d, const std::vector<u8>& file, const std::string& romPath)
{
    if (file.size() < 0x100000 || Rd32(&file[0x362BC]) != 0x31053527u) return false;
    auto shell = std::shared_ptr<u8[]>(new u8[0x80000]());
    std::copy(file.begin(), file.begin() + 0x80000, shell.get());
    std::fill(shell.get() + 0x25F00, shell.get() + 0x26000, (u8)0);
    const u16 c = Ccitt16(shell.get() + 0x25F00, 0x94);
    shell[0x25FA2] = (u8)c;
    shell[0x25FA3] = (u8)(c >> 8);
    d.sav = pksm::Sav::getSave(shell, 0x80000);
    if (!d.sav || GenNumber(d.sav->generation()) != 5) { d.sav.reset(); return false; }
    const HackNames& h = NamesFromNds5(romPath);
    for (int bx = 0; bx < 40; bx++)
    {
        const size_t base = bx < 24 ? 0x400 + (size_t)bx * 0x1000 : 0x25F00 + (size_t)(bx - 24) * 0x1000;
        d.cfruBoxes.emplace_back(30);
        for (int sl = 0; sl < 30; sl++) G4HackMon(&file[base + (size_t)sl * 136], h, bx, sl, d.cfruBoxes.back()[sl], 5);
        const size_t nm = bx < 24 ? 0x04 + (size_t)bx * 0x28 : 0x35F00 + (size_t)(bx - 24) * 0x28;
        std::string n;
        for (int i = 0; i < 20; i++)
        {
            const u16 ch = Rd16(&file[nm + 2 * i]);
            if (ch == 0xFFFF || ch == 0) break;
            n += Utf8(ch);
        }
        d.cfruNames.push_back(n.empty() ? "BOX " + std::to_string(bx + 1) : n);
    }
    d.cfru = true;
    d.cfruKind = 5;
    d.cfruGame = "Boundless Black 2";
    d.cfruTables = &h;
    // (Writable only when the save is sealed as the game left it, and its names were read from the ROM.)
    const long live = B2LiveSlot(file);
    d.cfruOff[0] = (int)live;
    d.cfruImage = file;
    d.cfruOrig = file;
    d.cfruWritable = live >= 0 && h.ok;
    if (getenv("SSR_LIST_HUB"))
    {
        int all = 0, named = 0;
        for (const auto& b2 : d.cfruBoxes) for (const auto& x : b2) if (x.any) { all++; if (x.pk) named++; }
        fprintf(stderr, "test: hack %s: 40 boxes, %d pokemon, %d with national numbers; ROM names %d species, %d moves\n",
                d.cfruGame.c_str(), all, named, (int)h.species.size(), (int)h.moves.size());
    }
    return true;
}
// --- Brilliant Diamond / Shining Pearl and Luminescent Platinum (read only; docs: LUMINESCENT-PLAN) ---
// The save (0xE9828 to 0xEF0A4 bytes by the game's version): 40 boxes of 30 from 0x14EF4, each record 0x158 bytes (Gen 8's
// encryption and block order, as PK8), box names UTF-16 from 0x148AA 0x22 bytes apart, the trainer's name at 0x79BB4.
bool G8Valid(const u8* r)
{
    if (Rd32(r) == 0 && Rd16(r + 6) == 0) return false;
    u32 seed = Rd32(r);
    u16 sum = 0;
    for (int i = 8; i < 0x148; i += 2)
    {
        seed = seed * 0x41C64E6Du + 0x6073u;
        sum = (u16)(sum + (Rd16(r + i) ^ (seed >> 16)));
    }
    return sum == Rd16(r + 6);
}
std::string Utf16Text(const u8* p, int chars)
{
    std::string t;
    for (int i = 0; i < chars; i++)
    {
        const u16 c = Rd16(p + 2 * i);
        if (c == 0 || c == 0xFFFF) break;
        t += Utf8(c);
    }
    return t;
}
bool B8Load(Save::Impl& d, const std::vector<u8>& file, const std::string& path)
{
    const size_t n = file.size();
    if (n != 0xE9828 && n != 0xEDC20 && n != 0xEED8C && n != 0xEF0A4) return false;
    if (Utf16Text(&file[0x148AA], 16).empty()) return false; // (box names: a new game names its boxes)
    for (int b = 0; b < 40; b++)
    {
        d.cfruBoxes.emplace_back(30);
        for (int sl = 0; sl < 30; sl++)
        {
            const u8* r = &file[0x14EF4 + ((size_t)b * 30 + (size_t)sl) * 0x158];
            Save::Impl::HackSlot& x = d.cfruBoxes.back()[sl];
            x.raw.assign(r, r + 0x158);
            if (!G8Valid(r)) continue;
            std::vector<u8> copy(r, r + 0x148);
            auto pk = pksm::PKX::getPKM(pksm::Generation::EIGHT, copy.data(), copy.size());
            if (!pk || (int)pk->species() == 0) continue;
            x.any = true;
            x.shown = MonOf(*pk, b, sl);
            x.pk = std::move(pk);
        }
        const std::string nm = Utf16Text(&file[0x148AA + (size_t)b * 0x22], 16);
        d.cfruNames.push_back(nm.empty() ? "BOX " + std::to_string(b + 1) : nm);
    }
    std::string low;
    for (char c : S(P(path).filename())) low += (char)tolower((unsigned char)c);
    d.cfru = true;
    d.cfruKind = 6;
    d.cfruGen = 8;
    d.cfruTrainer = Utf16Text(&file[0x79BB4], 12);
    d.cfruGame = low.find("lumin") != std::string::npos ? "Luminescent Platinum" : "Brilliant Diamond / Shining Pearl";
    d.cfruWritable = false;
    if (getenv("SSR_LIST_HUB"))
    {
        int all = 0;
        for (const auto& b2 : d.cfruBoxes) for (const auto& x : b2) all += x.any;
        fprintf(stderr, "test: hack %s: 40 boxes, %d pokemon, trainer %s\n", d.cfruGame.c_str(), all, d.cfruTrainer.c_str());
    }
    return true;
}
// --- Monomyth (read only; FullDex's own reading of its save) ---
// Emerald's 32 sectors, each section's data compressed: a u16 header (bit 15: a run of literal words comes first; the
// low bits: the stream's length, which is also the checksum's window), then u16 counts taking turns, literal words and
// zero words, to 0xF80 bytes. Records are Gen 3's (80 bytes, Gen 3's fields and moves), XORed with a key of the hack's
// own: found as the record's word that decrypts it with a right checksum. Species in Monomyth's own order, named from
// the player's ROM (the table holding "Spinarak" then "Ariados", 11 bytes apart, back to its "??????????").
bool MonoDecompress(const u8* sec, std::vector<u8>& out)
{
    const u16 h = Rd16(sec);
    const size_t n = h & 0x7FFF;
    bool lit = (h & 0x8000) != 0;
    if (n < 2 || n > 0xFF4) return false;
    out.clear();
    size_t p = 2;
    while (p < n)
    {
        if (p + 2 > n) return false;
        const size_t c = Rd16(sec + p);
        p += 2;
        if (lit)
        {
            if (p + 2 * c > n) return false;
            out.insert(out.end(), sec + p, sec + p + 2 * c);
            p += 2 * c;
        }
        else out.insert(out.end(), 2 * c, (u8)0);
        lit = !lit;
        if (out.size() > 0xF80) return false;
    }
    out.resize(0xF80, 0);
    return true;
}
std::vector<u8> G3Plain(const std::string& t)
{
    std::vector<u8> o;
    for (char c : t) o.push_back(c >= 'A' && c <= 'Z' ? (u8)(0xBB + c - 'A') : c >= 'a' && c <= 'z' ? (u8)(0xD5 + c - 'a') : (u8)0);
    o.push_back(0xFF);
    return o;
}
// (A name entry: text ending in 0xFF within its 11 bytes.)
bool G3Entry(const std::vector<u8>& r, size_t o)
{
    if (o + 11 > r.size() || r[o] == 0xFF) return false;
    for (size_t i = 0; i < 11; i++)
    {
        if (r[o + i] == 0xFF) return true;
        if (r[o + i] > 0x00 && r[o + i] < 0x1A) return false;
    }
    return false;
}
const HackNames& MonoNames(const std::string& romPath)
{
    static std::mutex m;
    static std::map<std::string, HackNames> kept;
    std::lock_guard<std::mutex> l(m);
    auto it = kept.find(romPath);
    if (it != kept.end()) return it->second;
    HackNames& h = kept[romPath];
    std::vector<u8> rom;
    if (romPath.empty() || !ReadFile(romPath, rom)) return h;
    const std::vector<u8> a = G3Plain("Spinarak"), b = G3Plain("Ariados");
    size_t start = 0;
    for (size_t i = 11; i + 22 < rom.size() && !start; i++)
    {
        if (rom[i] != a[0] || !std::equal(a.begin(), a.end(), rom.begin() + (long)i) || !std::equal(b.begin(), b.end(), rom.begin() + (long)(i + 11))) continue;
        size_t s0 = i;
        for (int k = 0; k < 2000 && s0 >= 11 && G3Entry(rom, s0 - 11); k++)
        {
            s0 -= 11;
            bool none = rom[s0 + 10] == 0xFF;
            for (int j = 0; j < 10 && none; j++) none = rom[s0 + (size_t)j] == 0xAC;
            if (none) { start = s0; break; }
        }
    }
    if (!start) return h;
    for (size_t o = start; G3Entry(rom, o) && h.species.size() < 2000; o += 11) h.species.push_back(G3Text(&rom[o], 11));
    std::vector<std::pair<std::string, int>> sk;
    for (int n = 1; n <= 1025; n++) sk.push_back({ NameKey(i18n::species(pksm::Language::ENG, pksm::Species{(u16)n})), n });
    std::vector<bool> seen(1026, false);
    h.nat.assign(h.species.size(), 0);
    h.form.assign(h.species.size(), false);
    for (size_t k = 1; k < h.species.size(); k++)
    {
        const int n = MatchName(h.species[k], 11, sk);
        h.nat[k] = n;
        if (n > 0) { h.form[k] = seen[n]; seen[n] = true; }
    }
    h.natMove.assign(355, 0);
    for (int k = 1; k <= 354; k++) h.natMove[(size_t)k] = k;
    h.ok = true;
    return h;
}
void MonoMon(const u8* r, const HackNames& h, int box, int slot, Save::Impl::HackSlot& out)
{
    out.raw.assign(r, r + 80);
    const u32 pid = Rd32(r), ids = Rd32(r + 4);
    if (pid == 0 && ids == 0) return;
    // (The key: one of the record's own words, a zero field encrypted, the one whose decryption sums right.)
    u8 s[48] = {};
    bool found = false;
    for (int c = 0; c < 12 && !found; c++)
    {
        const u32 key = Rd32(r + 0x20 + 4 * c);
        u8 raw[48];
        for (int i = 0; i < 48; i += 4) Put32(raw + i, Rd32(r + 0x20 + i) ^ key);
        u16 sum = 0;
        for (int i = 0; i < 48; i += 2) sum = (u16)(sum + Rd16(raw + i));
        if (sum != Rd16(r + 0x1C)) continue;
        const char* o = EXP_ORDER[pid % 24];
        for (int i = 0; i < 4; i++) memcpy(s + 12 * ExpSub(o[i]), raw + 12 * i, 12);
        found = true;
    }
    Mon& m = out.shown;
    m.box = box;
    m.slot = slot;
    out.any = true;
    if (!found) { m.speciesName = "BAD EGG"; return; }
    const u8 *G = s, *A = s + 12, *E = s + 24, *M = s + 36;
    const u16 sp = Rd16(G);
    if (sp == 0) { out.any = false; return; }
    const std::string romName = sp < h.species.size() ? h.species[sp] : std::string();
    const int nat = sp < h.nat.size() ? h.nat[sp] : 0;
    const u32 iv = Rd32(M + 4);
    const u16 origins = Rd16(M + 2);
    const std::string nick = G3Text(r + 8, 10), ot = G3Text(r + 0x14, 7);
    m.pid = pid;
    m.nickname = nick;
    m.trainer = ot;
    m.egg = (iv & 0x40000000u) != 0;
    m.speciesName = Upper(romName.empty() ? std::string("?") : romName);
    m.shiny = (((ids & 0xFFFF) ^ (ids >> 16) ^ (pid & 0xFFFF) ^ (pid >> 16)) < 8);
    if (nat <= 0 || nat > 1025 || (sp < h.form.size() && h.form[sp])) return; // (one of Monomyth's own: shown, nothing more)
    std::unique_ptr<pksm::PKX> pk;
    if (nat <= 807) pk = pksm::PKX::getPKM<pksm::PK7>(nullptr, 0);
    else pk = pksm::PKX::getPKM<pksm::PK9>(nullptr, 0);
    if (!pk) return;
    pk->species(pksm::Species{(u16)nat});
    pk->PID(pid);
    pk->encryptionConstant(pid);
    pk->TID((u16)(ids & 0xFFFF));
    pk->SID((u16)(ids >> 16));
    pk->language(pksm::Language::ENG);
    pk->experience(Rd32(G + 4));
    pk->nature(pksm::Nature{(u8)(pid % 25)});
    pk->otName(ot.empty() ? std::string("-") : ot);
    pk->nickname(nick.empty() ? romName : nick);
    pk->nicknamed(NameKey(nick) != NameKey(romName));
    pk->otFriendship(G[9]);
    pk->egg(m.egg);
    const pksm::Stat order[6] = { pksm::Stat::HP, pksm::Stat::ATK, pksm::Stat::DEF, pksm::Stat::SPD, pksm::Stat::SPATK, pksm::Stat::SPDEF };
    for (int i = 0; i < 6; i++) { pk->iv(order[i], (u8)((iv >> (5 * i)) & 0x1F)); pk->ev(order[i], E[i]); }
    for (int i = 0; i < 4; i++)
    {
        const u16 mv = Rd16(A + 2 * i);
        pk->move((u8)i, pksm::Move{(u16)(mv < h.natMove.size() ? h.natMove[mv] : 0)});
    }
    pk->ball(pksm::Ball{(u8)((origins >> 11) & 0xF ? ((origins >> 11) & 0xF) : 4)});
    pk->metLevel((u8)(origins & 0x7F));
    pk->otGender((origins & 0x8000) ? pksm::Gender::Female : pksm::Gender::Male);
    if (iv & 0x80000000u) pk->setAbility(1);
    pk->refreshChecksum();
    m = MonOf(*pk, box, slot);
    m.speciesName = Upper(romName);
    m.egg = (iv & 0x40000000u) != 0;
    m.heldItem = 0;
    out.pk = std::move(pk);
}
bool MonoLoad(Save::Impl& d, const std::vector<u8>& file, const std::string& romPath)
{
    if (file.size() < 0x20000) return false;
    int off[14];
    u32 idx[14] = {};
    for (int i = 0; i < 14; i++) off[i] = -1;
    for (int sct = 0; sct < 32; sct++)
    {
        const u8* p = &file[(size_t)sct * 0x1000];
        if (Rd32(p + 0xFF8) != 0x08012025u || Rd16(p + 0xFF4) >= 14) continue;
        const u16 id = Rd16(p + 0xFF4);
        if (off[id] < 0 || Rd32(p + 0xFFC) >= idx[id]) { off[id] = sct * 0x1000; idx[id] = Rd32(p + 0xFFC); }
    }
    std::vector<std::vector<u8>> data(14);
    for (int id = 0; id < 14; id++)
    {
        if (off[id] < 0) return false;
        const u8* p = &file[(size_t)off[id]];
        // (Every section a stream whose own length is its checksum's window: no other save is laid out so.)
        if (G3Checksum(p, Rd16(p) & 0x7FFF) != Rd16(p + 0xFF6) || !MonoDecompress(p, data[id])) return false;
    }
    std::vector<u8> st;
    for (int id = 5; id <= 13; id++) st.insert(st.end(), data[id].begin(), data[id].end());
    const HackNames& h = MonoNames(romPath);
    for (int b = 0; b < 14; b++)
    {
        d.cfruBoxes.emplace_back(30);
        for (int sl = 0; sl < 30; sl++) MonoMon(&st[4 + ((size_t)b * 30 + (size_t)sl) * 80], h, b, sl, d.cfruBoxes.back()[sl]);
        std::string n = G3Text(&st[0x8344 + (size_t)b * 21], 20);
        d.cfruNames.push_back(n.empty() ? "BOX " + std::to_string(b + 1) : n);
    }
    d.cfru = true;
    d.cfruKind = 7;
    d.cfruGen = 3;
    d.cfruTrainer = G3Text(data[0].data(), 7);
    d.cfruGame = "Monomyth";
    d.cfruTables = &h;
    d.cfruWritable = false;
    if (getenv("SSR_LIST_HUB"))
    {
        int all = 0;
        for (const auto& b2 : d.cfruBoxes) for (const auto& x : b2) all += x.any;
        // (The party, as a check of the records' key and names: SaveBlock1 0x23C, 100 bytes each.)
        std::vector<u8> sb1;
        for (int id = 1; id <= 4; id++) sb1.insert(sb1.end(), data[id].begin(), data[id].end());
        Save::Impl::HackSlot p0;
        MonoMon(&sb1[0x23C], h, -1, 0, p0);
        fprintf(stderr, "test: hack Monomyth: trainer %s, 14 boxes, %d pokemon; ROM names %d species; party 1st %s %s lv %d\n", d.cfruTrainer.c_str(), all,
                (int)h.species.size(), p0.shown.speciesName.c_str(), p0.shown.nickname.c_str(), (int)sb1[0x23C + 0x54]);
    }
    return true;
}
// (A hack's own record: CFRU's 58 bytes, an expansion hack's 80, or a Generation 4 or 5 hack's 136.)
size_t HackRecLen(const Save::Impl& d) { return d.cfruKind == 3 || d.cfruKind == 5 ? 136 : d.cfruKind == 4 ? 80 : 58; }
// The boxes of a CFRU save: Radical Red's 19 in the stream and 3 in the raw sectors; Unbound's first 18.
bool CfruLoad(Save::Impl& d, const std::vector<u8>& file, const std::string& romPath)
{
    if (file.size() < 0x20000) return false;
    const int kind = CfruKind(file.data(), file.size());
    if (!kind) return false;
    int off[14];
    CfruSections(file.data(), off, kind == 2);
    for (int i = 0; i < 14; i++) if (off[i] < 0) return false;
    std::vector<u8> stream;
    for (int id = 5; id <= (kind == 1 ? 13 : 12); id++)
    {
        const int len = kind == 1 ? CFRU_WINDOWS[id] : 0xFF0;
        stream.insert(stream.end(), file.begin() + off[id], file.begin() + off[id] + len);
    }
    const HackNames& h = NamesFromRom(romPath);
    // (Every place of every box, through the file's own places; a place the save does not have stays empty-handed.)
    const int boxes = kind == 1 ? 22 : 25;
    for (int b = 0; b < boxes; b++)
    {
        d.cfruBoxes.emplace_back(30);
        for (int s = 0; s < 30; s++)
        {
            u8 r[58];
            bool all = true;
            for (size_t i = 0; i < 58 && all; i++)
            {
                size_t f = 0;
                all = CfruSlotFile(kind, off, b, s, i, f) && f < 0x20000;
                if (all) r[i] = file[f];
            }
            if (all) CfruMon(r, h, b, s, d.cfruBoxes.back()[s]);
        }
    }
    if (kind == 1)
    {
        // (Box names: boxes 1-14 forwards from 0x8344 of the stream, the others backwards below it.)
        for (int b = 0; b < (int)d.cfruBoxes.size(); b++)
        {
            const size_t a = b < 14 ? 0x8344 + 9 * b : 0x8344 - 9 * (b - 13);
            d.cfruNames.push_back(a + 9 <= stream.size() ? G3Text(&stream[a], 9) : std::string());
        }
    }
    for (int b = 0; b < (int)d.cfruBoxes.size(); b++)
    {
        if ((int)d.cfruNames.size() <= b) d.cfruNames.push_back(std::string());
        if (d.cfruNames[b].empty()) d.cfruNames[b] = "BOX " + std::to_string(b + 1);
    }
    d.cfru = true;
    d.cfruGame = kind == 1 ? "Radical Red" : "Unbound";
    d.cfruKind = kind;
    for (int i = 0; i < 14; i++) d.cfruOff[i] = off[i];
    d.cfruImage.assign(file.begin(), file.begin() + 0x20000);
    d.cfruOrig = d.cfruImage;
    d.cfruTables = &h;
    d.cfruWritable = true;
    for (int id = 0; id < 14; id++)
    {
        const u16 stored = Rd16(&file[off[id] + 0xFF6]);
        const int cand[] = { kind == 1 ? (int)CFRU_WINDOWS[id] : 0xFF0, 0xFF0, 0xFF4, 0xF24, 0xADC, (int)CFRU_WINDOWS[id], (int)FRLG_WINDOWS[id] };
        d.cfruWin[id] = 0;
        for (int c : cand) if (c > 0 && G3Checksum(&file[off[id]], (size_t)c) == stored) { d.cfruWin[id] = c; break; }
        if (!d.cfruWin[id]) d.cfruWritable = false;
    }
    if (getenv("SSR_LIST_HUB"))
    {
        int all = 0, named = 0;
        for (const auto& b : d.cfruBoxes) for (const auto& x : b) if (x.any) { all++; if (x.pk) named++; }
        int places = 0;
        for (const auto& b : d.cfruBoxes) for (const auto& x : b) places += x.raw.size() == 58;
        fprintf(stderr, "test: hack %s: %d boxes, %d places, %d pokemon, %d with national numbers; ROM names %d species, %d moves; writable %d\n",
                d.cfruGame.c_str(), (int)d.cfruBoxes.size(), places, all, named, (int)h.species.size(), (int)h.moves.size(), d.cfruWritable ? 1 : 0);
    }
    return true;
}
}

namespace
{
// (Gen 3's letters for a name; any other letter as "?". ok: all of them could be written.)
std::vector<u8> G3Encode(const std::string& s, size_t n, bool& ok)
{
    std::vector<u8> b(n, 0xFF);
    ok = s.size() <= n;
    for (size_t i = 0; i < s.size() && i < n; i++)
    {
        const char c = s[i];
        u8 x = 0xAC;
        if (c >= 'A' && c <= 'Z') x = (u8)(0xBB + c - 'A');
        else if (c >= 'a' && c <= 'z') x = (u8)(0xD5 + c - 'a');
        else if (c >= '0' && c <= '9') x = (u8)(0xA1 + c - '0');
        else if (c == ' ') x = 0x00;
        else if (c == '.') x = 0xAD;
        else if (c == '-') x = 0xAE;
        else if (c == '\'') x = 0xB4;
        else ok = false;
        b[i] = x;
    }
    return b;
}
// A Pokemon as a CFRU game stores it, every number in the hack's own: false with the reason when its species, form
// or a move has none there. A DS hack numbers items as its game does, so its held item goes with it.
bool G4RecordOf(const pksm::PKX& pk, const Save::Impl& to, std::vector<u8>& r, std::string& error, std::vector<std::string>* losses)
{
    if (GenNumber(pk.generation()) > (to.cfruKind == 5 ? 5 : 4)) { error = "POKEMON ONLY MOVE TO NEWER GAMES, AS IN THE ORIGINAL GAMES"; return false; }
    auto a = to.sav->transfer(pk);
    if (!a) { error = "IT CANNOT GO TO " + Upper(to.cfruGame); return false; }
    const auto why = to.sav->invalidTransferReason(*a);
    if (why != pksm::Sav::BadTransferReason::OKAY) { error = Why(why, to.cfruGame); return false; }
    // (A DS hack keeps its game's item numbers: the item stays with it, as into the games themselves.)
    if (GenNumber(pk.generation()) >= 4 && pk.heldItem() != 0 && a->heldItem() == 0 && (int)pk.heldItem() <= to.sav->maxItem())
    {
        a->heldItem(pk.heldItem());
        a->refreshChecksum();
    }
    if (losses && pk.heldItem() != 0 && a->heldItem() != pk.heldItem()) losses->push_back("LEAVES ITS " + ItemName(pk.heldItem()) + " BEHIND");
    auto bx = BoxForm(*a);
    if (!bx) { error = "IT CANNOT GO TO " + Upper(to.cfruGame); return false; }
    bx->refreshChecksum();
    bx->encrypt();
    r.assign(bx->rawData().begin(), bx->rawData().end());
    r.resize(136, 0);
    return true;
}
bool ExpRecordOf(const pksm::PKX& pk, const Save::Impl& to, std::vector<u8>& r, std::string& error, std::vector<std::string>* losses)
{
    const HackNames& h = *(const HackNames*)to.cfruTables;
    const std::string game = Upper(to.cfruGame);
    const int nat = (int)pk.species();
    if (pk.egg()) { error = "EGGS STAY IN THEIR OWN GAME"; return false; }
    if (pk.alternativeForm() != 0 && nat != 201) { error = SpeciesName(nat) + " IS IN A FORM " + game + " CANNOT STORE"; return false; }
    int sp = 0;
    for (size_t k = 1; k < h.nat.size() && !sp; k++) if (h.nat[k] == nat && !h.form[k]) sp = (int)k;
    if (!sp) { error = SpeciesName(nat) + " IS NOT IN " + game; return false; }
    int mv[4] = {};
    for (int i = 0; i < 4; i++)
    {
        const int m = (int)pk.move((u8)i);
        if (!m) continue;
        for (size_t k = 1; k < h.natMove.size() && !mv[i]; k++) if (h.natMove[k] == m) mv[i] = (int)k;
        if (!mv[i]) { error = "IT KNOWS " + MoveName(m) + ", A MOVE " + game + " DOES NOT HAVE"; return false; }
    }
    if (pk.heldItem() != 0 && losses) losses->push_back("LEAVES ITS " + ItemName(pk.heldItem()) + " BEHIND");
    r.assign(80, 0);
    Put32(&r[0], pk.PID());
    Put32(&r[4], (u32)pk.TID() | (u32)pk.SID() << 16);
    bool ok = true;
    const std::string romName = (size_t)sp < h.species.size() ? h.species[sp] : std::string();
    std::vector<u8> nick = G3Encode(pk.nicknamed() ? pk.nickname() : romName, 10, ok);
    if (!ok) nick = G3Encode(romName, 10, ok);
    std::copy(nick.begin(), nick.end(), r.begin() + 8);
    r[0x12] = 2;    // (English)
    r[0x13] = 0x02; // (it has a species)
    const std::vector<u8> ot = G3Encode(pk.otName(), 7, ok);
    std::copy(ot.begin(), ot.end(), r.begin() + 0x14);
    u8 s[48] = {};
    u8 *G = s, *A = s + 12, *E = s + 24, *M = s + 36;
    G[0] = (u8)sp;
    G[1] = (u8)((sp >> 8) & 0x07);
    SetBits(G, 32, 21, std::min<u32>(pk.experience(), 0x1FFFFF));
    G[9] = pk.currentFriendship();
    SetBits(G, 80, 6, (u32)PksmBallToExp((int)pk.ball()));
    for (int i = 0; i < 4; i++)
    {
        SetBits(A, 16 * i, 11, (u32)mv[i]);
        A[8 + i] = (u8)std::min<int>(mv[i] ? pk.PP((u8)i) : 0, 0x7F);
    }
    const pksm::Stat order[6] = { pksm::Stat::HP, pksm::Stat::ATK, pksm::Stat::DEF, pksm::Stat::SPD, pksm::Stat::SPATK, pksm::Stat::SPDEF };
    u32 iv = 0;
    for (int i = 0; i < 6; i++)
    {
        E[i] = (u8)std::min<int>(pk.ev(order[i]), 255);
        iv |= (u32)(pk.iv(order[i]) & 0x1F) << (5 * i);
    }
    M[1] = 0xFE; // (met: in a trade)
    SetBits(M, 16, 7, (u32)std::min<int>(pk.metLevel(), 100));
    SetBits(M, 23, 4, 3);
    SetBits(M, 31, 1, pk.otGender() == pksm::Gender::Female ? 1u : 0u);
    Put32(M + 4, iv);
    SetBits(M, 93, 2, pk.abilityNumber() == 4 ? 2u : pk.abilityNumber() == 2 ? 1u : 0u);
    ExpEncrypt(r.data(), s);
    return true;
}
bool CfruRecordOf(const pksm::PKX& pk, const Save::Impl& to, std::vector<u8>& r, std::string& error, std::vector<std::string>* losses)
{
    if (to.cfruKind == 3 || to.cfruKind == 5) return G4RecordOf(pk, to, r, error, losses);
    if (to.cfruKind == 4) return ExpRecordOf(pk, to, r, error, losses);
    const HackNames& h = *(const HackNames*)to.cfruTables;
    const std::string game = Upper(to.cfruGame);
    const int nat = (int)pk.species();
    if (pk.egg()) { error = "EGGS STAY IN THEIR OWN GAME"; return false; }
    if (pk.alternativeForm() != 0 && nat != 201) { error = SpeciesName(nat) + " IS IN A FORM " + game + " CANNOT STORE"; return false; }
    int sp = 0;
    for (size_t k = 1; k < h.nat.size() && !sp; k++) if (h.nat[k] == nat && !h.form[k]) sp = (int)k;
    if (!sp) { error = SpeciesName(nat) + " IS NOT IN " + game; return false; }
    int mv[4] = {};
    for (int i = 0; i < 4; i++)
    {
        const int m = (int)pk.move((u8)i);
        if (!m) continue;
        for (size_t k = 1; k < h.natMove.size() && !mv[i]; k++) if (h.natMove[k] == m) mv[i] = (int)k;
        if (!mv[i]) { error = "IT KNOWS " + MoveName(m) + ", A MOVE " + game + " DOES NOT HAVE"; return false; }
    }
    if (pk.heldItem() != 0 && losses) losses->push_back("LEAVES ITS " + ItemName(pk.heldItem()) + " BEHIND");
    r.assign(58, 0);
    auto w16 = [&](size_t o, u32 v) { r[o] = (u8)v; r[o + 1] = (u8)(v >> 8); };
    auto w32 = [&](size_t o, u32 v) { w16(o, v & 0xFFFF); w16(o + 2, v >> 16); };
    w32(0, pk.PID());
    w32(4, (u32)pk.TID() | (u32)pk.SID() << 16);
    bool ok = true;
    const std::string romName = (size_t)sp < h.species.size() ? h.species[sp] : std::string();
    std::vector<u8> nick = G3Encode(pk.nicknamed() ? pk.nickname() : romName, 10, ok);
    if (!ok) nick = G3Encode(romName, 10, ok);
    std::copy(nick.begin(), nick.end(), r.begin() + 8);
    r[0x12] = 2;    // (English)
    r[0x13] = 0x02; // (it has a species)
    const std::vector<u8> ot = G3Encode(pk.otName(), 7, ok);
    std::copy(ot.begin(), ot.end(), r.begin() + 0x14);
    w16(0x1C, (u32)sp);
    w32(0x20, pk.experience());
    r[0x25] = pk.currentFriendship();
    r[0x26] = (u8)PksmBallToCfru((int)pk.ball());
    u64 packed = 0;
    for (int i = 0; i < 4; i++) packed |= (u64)(mv[i] & 0x3FF) << (10 * i);
    for (int i = 0; i < 5; i++) r[0x27 + i] = (u8)(packed >> (8 * i));
    const pksm::Stat order[6] = { pksm::Stat::HP, pksm::Stat::ATK, pksm::Stat::DEF, pksm::Stat::SPD, pksm::Stat::SPATK, pksm::Stat::SPDEF };
    u32 iv = 0;
    for (int i = 0; i < 6; i++)
    {
        r[0x2C + i] = (u8)std::min<int>(pk.ev(order[i]), 255);
        iv |= (u32)(pk.iv(order[i]) & 0x1F) << (5 * i);
    }
    if (pk.abilityNumber() == 4) iv |= 0x40000000u;
    w32(0x36, iv);
    r[0x33] = 0xFE; // (met: in a trade)
    w16(0x34, (u32)std::min<int>(pk.metLevel(), 100) | 4u << 7 | (pk.otGender() == pksm::Gender::Female ? 0x8000u : 0u));
    return true;
}
// A slot's bytes set (or emptied), and what the box shows of it made again.
void CfruSet(Save::Impl& d, int box, int slot, const std::vector<u8>& raw)
{
    Save::Impl::HackSlot& x = d.cfruBoxes[box][slot];
    if (d.cfruKind == 6 || d.cfruKind == 7) return; // (Brilliant Diamond / Shining Pearl, Monomyth: read only)
    if (d.cfruKind == 5)
    {
        x = Save::Impl::HackSlot();
        std::vector<u8> r = raw;
        r.resize(136, 0);
        G4HackMon(r.data(), *(const HackNames*)d.cfruTables, box, slot, x, 5);
        x.raw = r;
        d.changed = true;
        return;
    }
    if (d.cfruKind == 4)
    {
        x = Save::Impl::HackSlot();
        std::vector<u8> r = raw;
        r.resize(80, 0);
        ExpMon(r.data(), *(const HackNames*)d.cfruTables, box, slot, x);
        x.raw = r;
        d.changed = true;
        return;
    }
    if (d.cfruKind == 3)
    {
        x = Save::Impl::HackSlot();
        std::vector<u8> r = raw;
        r.resize(136, 0);
        G4HackMon(r.data(), *(const HackNames*)d.cfruTables, box, slot, x);
        x.raw = r;
        d.changed = true;
        return;
    }
    x = Save::Impl::HackSlot();
    std::vector<u8> r = raw;
    r.resize(58, 0);
    CfruMon(r.data(), *(const HackNames*)d.cfruTables, box, slot, x);
    x.raw = r;
    d.changed = true;
}
// The boxes put back where they came from, and the checksums of the sections that hold them made again. Nothing
// else of the save is touched: the bytes past each section's own checksum window stay as they were.
void CfruWrite(Save::Impl& d)
{
    if (d.cfruKind == 5)
    {
        // (Both copies the same: each changed box block, its footer CRC and table entry, the table's CRC; then the live
        // slot's binding and its own hash. Counters kept: the game reads it as the save it wrote last.)
        bool any = false;
        for (int b = 0; b < (int)d.cfruBoxes.size() && b < 40; b++)
        {
            const int k = b < 24 ? 1 + b : 73 + b - 24;
            const size_t off = (size_t)BB2_BLOCKS[k][0], len = (size_t)BB2_BLOCKS[k][1];
            for (int s = 0; s < 30; s++)
            {
                const std::vector<u8>& raw = d.cfruBoxes[b][s].raw;
                if (raw.size() == 136) std::copy(raw.begin(), raw.end(), d.cfruImage.begin() + (long)(off + (size_t)s * 136));
            }
            if (std::equal(d.cfruImage.begin() + (long)off, d.cfruImage.begin() + (long)(off + len), d.cfruOrig.begin() + (long)off)) continue;
            any = true;
            const u16 crc = Ccitt16(&d.cfruImage[off], len);
            for (size_t c : { (size_t)0, BB2_MIRROR })
            {
                std::copy(d.cfruImage.begin() + (long)off, d.cfruImage.begin() + (long)(off + len), d.cfruImage.begin() + (long)(c + off));
                d.cfruImage[c + off + len + 2] = (u8)crc;
                d.cfruImage[c + off + len + 3] = (u8)(crc >> 8);
                d.cfruImage[c + BB2_TABLE + 2 * (size_t)k] = (u8)crc;
                d.cfruImage[c + BB2_TABLE + 2 * (size_t)k + 1] = (u8)(crc >> 8);
            }
        }
        if (!any || d.cfruOff[0] < 0) return;
        for (size_t c : { (size_t)0, BB2_MIRROR })
        {
            const u16 t = Ccitt16(&d.cfruImage[c + BB2_TABLE], BB2_COUNTER - BB2_TABLE);
            d.cfruImage[c + 0x362C2] = (u8)t;
            d.cfruImage[c + 0x362C3] = (u8)(t >> 8);
        }
        const size_t live = (size_t)d.cfruOff[0];
        const auto bind = B2Binding(d.cfruImage, 0);
        std::copy(bind.begin(), bind.end(), d.cfruImage.begin() + (long)(live + 0x34));
        const auto self = B2SelfHash(d.cfruImage, live);
        std::copy(self.begin(), self.end(), d.cfruImage.begin() + (long)(live + 0x54));
        return;
    }
    if (d.cfruKind == 4)
    {
        for (int b = 0; b < (int)d.cfruBoxes.size(); b++)
            for (int s = 0; s < 30; s++)
            {
                const std::vector<u8>& raw = d.cfruBoxes[b][s].raw;
                if (raw.size() != 80) continue;
                for (size_t i = 0; i < 80; i++)
                {
                    size_t file = 0;
                    if (ExpSlotFile(d.expOff, d.expFirst, d.expChunk, b, s, i, file) && file < d.cfruImage.size()) d.cfruImage[file] = raw[i];
                }
            }
        for (int id = d.expFirst; id < (int)d.expOff.size(); id++)
        {
            if (d.expOff[id] < 0) continue;
            const size_t o = (size_t)d.expOff[id];
            if (std::equal(d.cfruImage.begin() + o, d.cfruImage.begin() + o + 0xFF4, d.cfruOrig.begin() + o)) continue;
            const u16 c = G3Checksum(&d.cfruImage[o], (size_t)d.expChunk);
            d.cfruImage[o + 0xFF6] = (u8)c;
            d.cfruImage[o + 0xFF7] = (u8)(c >> 8);
        }
        return;
    }
    if (d.cfruKind == 3)
    {
        const size_t st = (size_t)d.cfruOff[0], sz = (size_t)d.cfruOff[1];
        for (int b = 0; b < (int)d.cfruBoxes.size(); b++)
            for (int s = 0; s < 30; s++)
            {
                const std::vector<u8>& raw = d.cfruBoxes[b][s].raw;
                const size_t o = st + (size_t)b * 0x1000 + (size_t)s * 136;
                if (raw.size() == 136 && o + 136 <= st + sz - 0x10) std::copy(raw.begin(), raw.end(), d.cfruImage.begin() + o);
            }
        if (!std::equal(d.cfruImage.begin() + st, d.cfruImage.begin() + st + sz, d.cfruOrig.begin() + st))
        {
            const u16 c = Ccitt16(&d.cfruImage[st], sz - 0x10);
            d.cfruImage[st + sz - 2] = (u8)c;
            d.cfruImage[st + sz - 1] = (u8)(c >> 8);
        }
        return;
    }
    for (int b = 0; b < (int)d.cfruBoxes.size(); b++)
        for (int s = 0; s < 30; s++)
        {
            const std::vector<u8>& raw = d.cfruBoxes[b][s].raw;
            if (raw.size() != 58) continue;
            for (size_t i = 0; i < 58; i++)
            {
                size_t file = 0;
                if (CfruSlotFile(d.cfruKind, d.cfruOff, b, s, i, file) && file < d.cfruImage.size()) d.cfruImage[file] = raw[i];
            }
        }
    for (int id = 0; id < 14; id++)
    {
        const size_t o = (size_t)d.cfruOff[id];
        if (!d.cfruWin[id] || std::equal(d.cfruImage.begin() + o, d.cfruImage.begin() + o + 0xFF4, d.cfruOrig.begin() + o)) continue;
        const u16 c = G3Checksum(&d.cfruImage[o], (size_t)d.cfruWin[id]);
        d.cfruImage[o + 0xFF6] = (u8)c;
        d.cfruImage[o + 0xFF7] = (u8)(c >> 8);
    }
}
}

namespace
{
// Each sector's checksum length, as the save itself proves it: the base game's own for that section first (Emerald,
// FireRed, Ruby), then the longer ones hacks use. Nothing proven: 0, and that sector is left as written.
void G3ProveWindows(Save::Impl& d, const std::vector<u8>& file)
{
    static const u16 E[14] = { 0xF2C, 0xF80, 0xF80, 0xF80, 0x3D0, 0xF80, 0xF80, 0xF80, 0xF80, 0xF80, 0xF80, 0xF80, 0xF80, 0x7D0 };
    for (int s = 0; s < 32; s++)
    {
        d.g3Win[s] = 0;
        const size_t o = (size_t)s * 0x1000;
        if (o + 0x1000 > file.size() || Rd32(&file[o + 0xFF8]) != 0x08012025u) continue;
        const u16 id = Rd16(&file[o + 0xFF4]), stored = Rd16(&file[o + 0xFF6]);
        if (id >= 14) continue;
        const int cand[] = { E[id], FRLG_WINDOWS[id], 0xF80, 0xFF0, 0xFF4 };
        for (int c : cand) if (G3Checksum(&file[o], (size_t)c) == stored) { d.g3Win[s] = c; break; }
    }
}
void G3PutWindows(const Save::Impl& d, std::vector<u8>& out)
{
    for (int s = 0; s < 32; s++)
    {
        const size_t o = (size_t)s * 0x1000;
        if (!d.g3Win[s] || o + 0x1000 > out.size() || Rd32(&out[o + 0xFF8]) != 0x08012025u) continue;
        const u16 c = G3Checksum(&out[o], (size_t)d.g3Win[s]);
        out[o + 0xFF6] = (u8)c;
        out[o + 0xFF7] = (u8)(c >> 8);
    }
}
}

void Save::SetHackRom(const std::string& savePath, const std::string& romPath)
{
    std::lock_guard<std::mutex> l(HackRomLock());
    HackRoms()[savePath] = romPath;
}
std::string Save::HackLayout() const { return d->cfru ? d->cfruGame : std::string(); }

Save::Save() : d(new Impl) {}
Save::~Save() {}

std::unique_ptr<Save> Save::Open(const std::string& path, std::string& error, bool romHack)
{
    {
        std::error_code ec;
        const std::string base = S(P(path).filename());
        if (fs::is_directory(P(path), ec) || base == "bank" || base == "Bank") return OpenBank(path, error);
    }
    std::unique_ptr<Save> s(new Save);
    if (!ReadFile(path, s->d->original) || s->d->original.empty()) { error = "CANNOT READ THE SAVE"; return nullptr; }
    // (A GBA save with something after its 128 KB, as mGBA's clock: read without it, written back with it.)
    size_t size = s->d->original.size();
    if (size > 0x20000 && size <= 0x20000 + 0x100) size = 0x20000;
    else if (size > 0x8000 && size <= 0x8000 + 0x100) size = 0x8000; // (a Game Boy save and its clock, Gold to Crystal)
    s->d->tail.assign(s->d->original.begin() + size, s->d->original.end());
    auto data = std::shared_ptr<u8[]>(new u8[size]);
    std::copy(s->d->original.begin(), s->d->original.begin() + size, data.get());
    s->d->sav = pksm::Sav::getSave(data, (u32)size);
    {
        // (Monomyth: its sections compressed, whatever PKSM made of them.)
        std::string monoRom;
        {
            std::lock_guard<std::mutex> l(HackRomLock());
            auto it = HackRoms().find(path);
            if (it != HackRoms().end()) monoRom = it->second;
        }
        if ((romHack || !monoRom.empty()) && size == 0x20000)
        {
            std::vector<u8> whole(s->d->original.begin(), s->d->original.begin() + 0x20000);
            if (MonoLoad(*s->d, whole, monoRom))
            {
                s->d->sav.reset();
                s->d->path = path;
                s->d->readOnly = true;
                return s;
            }
        }
    }
    if (!s->d->sav || GenNumber(s->d->sav->generation()) == 0)
    {
        std::string rom;
        {
            std::lock_guard<std::mutex> l(HackRomLock());
            auto it = HackRoms().find(path);
            if (it != HackRoms().end()) rom = it->second;
        }
        s->d->sav.reset();
        if (B8Load(*s->d, s->d->original, path))
        {
            s->d->path = path;
            s->d->readOnly = true;
            return s;
        }
        // (An expansion hack's save, which PKSM refuses for its checksums: its trainer's details from a copy summed as
        // Emerald sums it, its boxes from the hack's own layout.)
        if ((romHack || !rom.empty()) && size == 0x20000)
        {
            std::string low;
            for (char c : S(P(rom).filename())) low += (char)tolower((unsigned char)c);
            const bool named = low.find("imperium") != std::string::npos;
            static const u16 E[14] = { 0xF2C, 0xF80, 0xF80, 0xF80, 0x3D0, 0xF80, 0xF80, 0xF80, 0xF80, 0xF80, 0xF80, 0xF80, 0xF80, 0x7D0 };
            // (Each section's newest copy in its own sector of the first slot, as PKSM expects a save laid out: the hack
            // may rotate its sections across both slots.)
            auto shell = std::shared_ptr<u8[]>(new u8[0x20000]());
            int newest[14];
            u32 count[14] = {};
            for (int i = 0; i < 14; i++) newest[i] = -1;
            for (int sct = 0; sct < 32; sct++)
            {
                const u8* p = &s->d->original[(size_t)sct * 0x1000];
                if (Rd32(p + 0xFF8) != 0x08012025u || Rd16(p + 0xFF4) >= 14) continue;
                const u16 id = Rd16(p + 0xFF4);
                if (newest[id] < 0 || Rd32(p + 0xFFC) >= count[id]) { newest[id] = sct; count[id] = Rd32(p + 0xFFC); }
            }
            for (int id = 0; id < 14; id++)
            {
                if (newest[id] < 0) continue;
                u8* p = shell.get() + (size_t)id * 0x1000;
                std::copy(s->d->original.begin() + (size_t)newest[id] * 0x1000, s->d->original.begin() + (size_t)newest[id] * 0x1000 + 0x1000, p);
                const u16 c = G3Checksum(p, E[id]);
                p[0xFF6] = (u8)c;
                p[0xFF7] = (u8)(c >> 8);
            }
            s->d->sav = pksm::Sav::getSave(shell, 0x20000);
            std::vector<u8> whole(s->d->original.begin(), s->d->original.begin() + 0x20000);
            if (s->d->sav && GenNumber(s->d->sav->generation()) == 3 && ExpLoad(*s->d, whole, rom, named))
            {
                s->d->path = path;
                s->d->readOnly = !s->d->cfruWritable;
                return s;
            }
            s->d->sav.reset();
            s->d->cfruBoxes.clear();
            s->d->cfruNames.clear();
        }
        if ((romHack || !rom.empty()) && B2HackLoad(*s->d, s->d->original, rom))
        {
            s->d->path = path;
            s->d->readOnly = !s->d->cfruWritable;
            return s;
        }
        if ((romHack || !rom.empty()) && G4HackLoad(*s->d, s->d->original, rom))
        {
            s->d->path = path;
            s->d->readOnly = !s->d->cfruWritable;
            return s;
        }
        error = "THIS SAVE IS NOT ONE THE HUB KNOWS";
        return nullptr;
    }
    s->d->path = path;
    s->d->readOnly = romHack;
    bool gbaHack = false;
    {
        std::lock_guard<std::mutex> l(HackRomLock());
        gbaHack = HackRoms().count(path) != 0;
    }
    // (The security key at 0xAC of the newest copy's first section: none in Ruby and Sapphire.)
    auto G3Key = [](const std::vector<u8>& f) -> u32 {
        u32 best = 0, key = 0;
        for (size_t o = 0; o + 0x1000 <= std::min<size_t>(f.size(), 0x20000); o += 0x1000)
            if (Rd16(&f[o + 0xFF4]) == 0 && Rd32(&f[o + 0xFF8]) == 0x08012025 && Rd32(&f[o + 0xFFC]) + 1 > best) { best = Rd32(&f[o + 0xFFC]) + 1; key = Rd32(&f[o + 0xAC]); }
        return key;
    };
    if (gbaHack && size == 0x20000 && (s->d->sav->version() == GameVersion::R || s->d->sav->version() == GameVersion::S))
    {
        std::string rom;
        {
            std::lock_guard<std::mutex> l(HackRomLock());
            auto it = HackRoms().find(path);
            if (it != HackRoms().end()) rom = it->second;
        }
        std::string low;
        for (char c : S(P(rom).filename())) low += (char)tolower((unsigned char)c);
        if (low.find("emerald") != std::string::npos && G3Key(s->d->original) != 0)
        {
            auto e = std::shared_ptr<u8[]>(new u8[size]);
            std::copy(s->d->original.begin(), s->d->original.begin() + size, e.get());
            s->d->sav = std::make_unique<pksm::SavE>(e);
        }
    }
    if ((romHack || gbaHack) && GenNumber(s->d->sav->generation()) == 3 && size >= 0x20000) G3ProveWindows(*s->d, s->d->original);
    if (romHack && GenNumber(s->d->sav->generation()) == 3)
    {
        std::string rom;
        {
            std::lock_guard<std::mutex> l(HackRomLock());
            auto it = HackRoms().find(path);
            if (it != HackRoms().end()) rom = it->second;
        }
        std::vector<u8> whole(s->d->original.begin(), s->d->original.begin() + size);
        if (CfruLoad(*s->d, whole, rom))
        {
            const HackNames& h = *(const HackNames*)s->d->cfruTables;
            s->d->readOnly = !(s->d->cfruWritable && h.ok && h.species.size() > 1000 && h.moves.size() > 300);
        }
        else
        {
            // (Hacks on pokeemerald-expansion the Hub has checked a save of, by the ROM's name.)
            std::string low;
            for (char c : S(P(rom).filename())) low += (char)tolower((unsigned char)c);
            const bool named = low.find("imperium") != std::string::npos;
            if (ExpLoad(*s->d, whole, rom, named)) s->d->readOnly = !s->d->cfruWritable;
        }
    }
    return s;
}

const std::string& Save::Path() const { return d->path; }
int Save::Generation() const { return d->bank ? 0 : !d->sav ? d->cfruGen : GenNumber(d->sav->generation()); }
std::string Save::GameName() const { return d->bank ? std::string("Bank") : d->cfru ? d->cfruGame : GameNameOf(*d->sav); }
std::string Save::Trainer() const { return d->bank ? std::string() : !d->sav ? d->cfruTrainer : d->sav->otName(); }
bool Save::ReadOnly() const { return d->readOnly; }
int Save::Boxes() const { return d->bank ? (int)d->boxes.size() : d->cfru ? (int)d->cfruBoxes.size() : d->sav->maxBoxes(); }
std::string Save::BoxName(int box) const
{
    if (d->bank) return box >= 0 && box < (int)d->boxes.size() ? d->boxes[box].name : std::string();
    if (d->cfru) return box >= 0 && box < (int)d->cfruNames.size() ? d->cfruNames[box] : std::string();
    return d->sav->boxName((u8)box);
}
bool Save::Changed() const { return d->changed; }
int Save::Wallpaper(int box) const
{
    if (d->bank || d->cfru || !d->sav || box < 0 || box >= Boxes() || GenNumber(d->sav->generation()) <= 2) return -1;
    return d->sav->boxWallpaper((u8)box);
}
bool Save::DexSeen(int species) const { return !d->bank && species > 0 && species <= MaxSpecies() && d->sav->dexSeenSpecies(pksm::Species{(u16)species}); }
bool Save::DexCaught(int species) const { return !d->bank && species > 0 && species <= MaxSpecies() && d->sav->dexCaughtSpecies(pksm::Species{(u16)species}); }
int Save::BoxSlots() const { return d->Slots(); }
int Save::MaxSpecies() const { return d->bank || !d->sav ? 0 : (int)u16(d->sav->maxSpecies()); }
bool Save::IsBank() const { return d->bank; }

// --- The Bank's folder ---
namespace
{
std::string BankBoxDir(const std::string& folder, int box)
{
    char n[16];
    snprintf(n, sizeof n, "box-%02d", box + 1);
    return S(P(folder) / n);
}
std::string BankSlotFile(const std::string& folder, int box, int slot, int gen)
{
    char n[16];
    snprintf(n, sizeof n, "%02d.pk%d", slot + 1, gen);
    return S(P(BankBoxDir(folder, box)) / n);
}
// (Always one empty box at the end, for the next Pokemon put in.)
void BankKeepSpare(std::vector<Save::Impl::BankBox>& boxes)
{
    auto empty = [](const Save::Impl::BankBox& b) { for (const auto& x : b.slots) if (!x.data.empty()) return false; return true; };
    if (boxes.empty() || !empty(boxes.back())) { boxes.emplace_back(); }
    while (boxes.size() > 1 && empty(boxes.back()) && empty(boxes[boxes.size() - 2]) && boxes[boxes.size() - 2].name.empty()) boxes.pop_back();
}
bool WriteBank(Save::Impl& d, std::string& error)
{
    std::error_code ec;
    fs::create_directories(P(d.path), ec);
    for (int b = 0; b < (int)d.boxes.size(); b++)
    {
        const Save::Impl::BankBox* was = b < (int)d.boxesRead.size() ? &d.boxesRead[b] : nullptr;
        const Save::Impl::BankBox& now = d.boxes[b];
        fs::create_directories(P(BankBoxDir(d.path, b)), ec);
        if (!was || was->name != now.name)
        {
            const std::string nf = S(P(BankBoxDir(d.path, b)) / "name.txt");
            if (!WriteAtomic(nf, (const u8*)now.name.data(), now.name.size())) { error = "CANNOT WRITE THE BANK"; return false; }
        }
        for (int i = 0; i < 30; i++)
        {
            const Save::Impl::Slot& x = now.slots[i];
            const Save::Impl::Slot* y = was ? &was->slots[i] : nullptr;
            if (y && *y == x) continue;
            if (!x.data.empty() && !WriteAtomic(BankSlotFile(d.path, b, i, x.gen), x.data.data(), x.data.size())) { error = "CANNOT WRITE THE BANK"; return false; }
            const std::string hf = BankSlotFile(d.path, b, i, 0).substr(0, BankSlotFile(d.path, b, i, 0).size() - 4) + ".cfru";
            if (!x.data.empty() && (x.hack.size() == 58 || x.hack.size() == 80 || x.hack.size() == 136))
            {
                std::vector<u8> h(x.hackGame.begin(), x.hackGame.end());
                h.push_back('\n');
                h.insert(h.end(), x.hack.begin(), x.hack.end());
                if (!WriteAtomic(hf, h.data(), h.size())) { error = "CANNOT WRITE THE BANK"; return false; }
            }
            else fs::remove(P(hf), ec);
            for (int g = 1; g <= 7; g++)
                if (g != x.gen || x.data.empty()) fs::remove(P(BankSlotFile(d.path, b, i, g)), ec);
        }
    }
    return true;
}
}

std::unique_ptr<Save> Save::OpenBank(const std::string& folder, std::string& error)
{
    std::unique_ptr<Save> s(new Save);
    s->d->bank = true;
    s->d->path = folder;
    std::error_code ec;
    fs::create_directories(P(folder), ec);
    if (!fs::is_directory(P(folder), ec)) { error = "CANNOT MAKE THE BANK'S FOLDER"; return nullptr; }
    for (int b = 0; b < 999; b++)
    {
        if (!fs::is_directory(P(BankBoxDir(folder, b)), ec)) break;
        Impl::BankBox box;
        std::vector<u8> name;
        if (ReadFile(S(P(BankBoxDir(folder, b)) / "name.txt"), name)) box.name.assign(name.begin(), name.end());
        while (!box.name.empty() && (box.name.back() == '\n' || box.name.back() == '\r')) box.name.pop_back();
        for (int i = 0; i < 30; i++)
            for (int g = 1; g <= 7; g++)
            {
                std::vector<u8> raw;
                if (ReadFile(BankSlotFile(folder, b, i, g), raw) && !raw.empty() && raw.size() <= 512) { box.slots[i].gen = g; box.slots[i].data = raw; break; }
            }
        for (int i = 0; i < 30; i++)
        {
            std::vector<u8> h;
            const std::string hf = BankSlotFile(folder, b, i, 0).substr(0, BankSlotFile(folder, b, i, 0).size() - 4) + ".cfru";
            if (box.slots[i].data.empty() || !ReadFile(hf, h)) continue;
            const auto nl = std::find(h.begin(), h.end(), (u8)'\n');
            if (nl == h.end() || (h.end() - nl - 1 != 58 && h.end() - nl - 1 != 80 && h.end() - nl - 1 != 136)) continue;
            box.slots[i].hackGame.assign(h.begin(), nl);
            box.slots[i].hack.assign(nl + 1, h.end());
        }
        s->d->boxes.push_back(box);
    }
    s->d->boxesRead = s->d->boxes;
    BankKeepSpare(s->d->boxes);
    return s;
}

bool Save::RenameBox(int box, const std::string& name)
{
    if (!d->bank || box < 0 || box >= (int)d->boxes.size() || name.size() > 40) return false;
    d->boxes[box].name = name;
    d->changed = true;
    return true;
}

std::vector<Mon> Save::Box(int box) const
{
    std::vector<Mon> out;
    if (d->cfru)
    {
        if (box >= 0 && box < (int)d->cfruBoxes.size())
            for (const auto& x : d->cfruBoxes[box]) if (x.any) out.push_back(x.shown);
        return out;
    }
    for (int slot = 0; slot < d->Slots(); slot++)
        if (auto pk = d->At(box, slot)) out.push_back(MonOf(*pk, box, slot));
    return out;
}

namespace
{
struct BoxLocks { std::string file; bool read = false; std::set<std::pair<std::string, int>> on; };
BoxLocks& Locks() { static BoxLocks l; return l; }
void LocksRead()
{
    BoxLocks& l = Locks();
    if (l.read || l.file.empty()) return;
    l.read = true;
    if (FILE* f = fopen(l.file.c_str(), "rb"))
    {
        char line[4096];
        while (fgets(line, sizeof line, f))
        {
            std::string s = line;
            while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
            const size_t tab = s.find('\t');
            if (tab != std::string::npos && tab > 0) l.on.insert({ s.substr(tab + 1), atoi(s.c_str()) });
        }
        fclose(f);
    }
}
}
void SetBoxLockFile(const std::string& file)
{
    BoxLocks& l = Locks();
    if (l.file == file) return;
    l.file = file;
    l.read = false;
    l.on.clear();
}
bool BoxLocked(const Save& save, int box)
{
    if (box < 0) return false;
    LocksRead();
    return Locks().on.count({ save.Path(), box }) != 0;
}
void LockBox(const Save& save, int box, bool on)
{
    if (box < 0) return;
    LocksRead();
    BoxLocks& l = Locks();
    if (on) l.on.insert({ save.Path(), box });
    else l.on.erase({ save.Path(), box });
    if (l.file.empty()) return;
    std::string all;
    for (const auto& k : l.on) all += std::to_string(k.second) + "\t" + k.first + "\n";
    WriteAtomic(l.file, (const u8*)all.data(), all.size());
}

bool Save::FirstEmpty(int& box, int& slot) const
{
    for (box = 0; box < Boxes(); box++)
        if (!BoxLocked(*this, box))
        for (slot = 0; slot < d->Slots(); slot++)
            if (d->cfru ? d->cfruBoxes[box][slot].raw.size() == 58 && !d->cfruBoxes[box][slot].any : !d->At(box, slot)) return true;
    return false;
}

namespace
{
// The ability a Pokémon has after evolving, as the games work it out: the new species' ability in
// the slot it already had (first, second or hidden), or its first if it has none there (Haunter's
// Levitate is Gengar's only one). Never through setAbility(): that takes 0, 1 or 2 where
// abilityNumber() gives 1, 2 or 4, and in Gens 4 and 5 it makes the Pokémon a new personality value,
// which the games never do (the evolved Pokémon then had the wrong ability or none, and a PID that
// no longer matched how it was met). Gen 3 keeps its ability as one bit: nothing to write.
void AbilityAfterEvolving(pksm::PKX& pk)
{
    if (pk.generation() == pksm::Generation::THREE) return;
    const u8 n = pk.abilityNumber();
    pksm::Ability a = pk.abilities(n == 4 ? 2 : n == 2 ? 1 : 0);
    if (a == pksm::Ability::None) a = pk.abilities(0);
    pk.ability(a);
}

// The trade evolution itself: species, ability by its slot, the item used up, the name if it had
// none of its own (Gens 3 and 4 write names in capitals, from 5 on as words: "GOLEM", "Golem").
void Evolve(pksm::PKX& pk, const TradeEvo& e, int generation)
{
    const bool named = pk.nicknamed();
    pk.species(pksm::Species{(u16)e.to});
    AbilityAfterEvolving(pk);
    if (e.item) pk.heldItem((u16)0);
    if (!named)
    {
        std::string name = i18n::species(pk.language(), pksm::Species{(u16)e.to});
        if (generation <= 4) name = Upper(name);
        pk.nickname(name);
    }
    pk.updatePartyData();
    pk.refreshChecksum(); // (a changed Pokémon whose own checksum is not redone is a Bad Egg in Gen 3)
}
}

// ---------------------------------------------------------------------------------------------

namespace
{
// The Pokémon as it would arrive, and the check of it. needRoom: a free place in the boxes too.
std::unique_ptr<pksm::PKX> ArrivingPk(const pksm::PKX& source, int a, bool readOnly, const Save& to, Check& c, bool needRoom, int tradedFor)
{
    auto pk = BoxForm(source);
    if (!pk) { c.verdict = Verdict::Empty; c.reason = "THERE IS NO POKEMON THERE"; return nullptr; }
    if (readOnly || to.ReadOnly())
    {
        c.verdict = Verdict::ReadOnly;
        c.reason = "THE HUB CANNOT CHANGE THIS GAME'S SAVE YET";
        return nullptr;
    }
    if (to.d->bank)
    {
        int fb, fs;
        if (needRoom && !to.FirstEmpty(fb, fs)) { c.verdict = Verdict::Full; c.reason = "THERE IS NO ROOM IN THE BANK"; return nullptr; }
        c.verdict = Verdict::Ok;
        return pk;
    }
    const bool gameBoy = a <= 2 && !to.d->bank;
    if (gameBoy && (to.d->cfru || (to.Generation() >= 3 && to.Generation() != 7)))
    {
        c.verdict = Verdict::NotInGame;
        c.reason = "POKEMON FROM THE FIRST TWO GENERATIONS ONLY MOVE ON TO GENERATION 7 GAMES, AS IN THE ORIGINAL GAMES";
        return nullptr;
    }
    if (to.d->cfru)
    {
        // (Into a CFRU hack: any generation, as the hack has them all, if it has its species and moves.)
        std::vector<u8> rec;
        std::string why;
        if (!CfruRecordOf(*pk, *to.d, rec, why, &c.losses)) { c.verdict = Verdict::NotInGame; c.reason = why; return nullptr; }
        int fb, fs;
        if (needRoom && !to.FirstEmpty(fb, fs)) { c.verdict = Verdict::Full; c.reason = "THERE IS NO ROOM IN " + Upper(to.GameName()) + "'S BOXES"; return nullptr; }
        c.verdict = Verdict::Ok;
        return pk;
    }
    const int b = to.Generation();
    if (b < a && !(a == 2 && b == 1)) // (Gen 2 to Gen 1: the Time Capsule)
    {
        c.verdict = Verdict::Backwards;
        c.reason = "POKEMON ONLY MOVE TO NEWER GAMES, AS IN THE ORIGINAL GAMES";
        return nullptr;
    }
    if (pk->egg() && b != a)
    {
        c.verdict = Verdict::Egg;
        c.reason = "EGGS CAN ONLY MOVE BETWEEN GAMES OF THE SAME GENERATION";
        return nullptr;
    }
    auto arrives = to.d->sav->transfer(*pk);
    if (!arrives) { c.verdict = Verdict::NotInGame; c.reason = "IT CANNOT GO TO " + Upper(to.GameName()); return nullptr; }
    const auto why = to.d->sav->invalidTransferReason(*arrives);
    if (why != pksm::Sav::BadTransferReason::OKAY)
    {
        c.verdict = Verdict::NotInGame;
        c.reason = Why(why, to.GameName());
        return nullptr;
    }
    // (Poké Transfer and Pokémon Bank took no held item, so PKSM-Core leaves it behind as they did. From
    // Generation 4 on the games number items alike: it keeps its item when the game it goes to has it.)
    if (a >= 4 && pk->heldItem() != 0 && arrives->heldItem() == 0 && (int)pk->heldItem() <= to.d->sav->maxItem())
    {
        arrives->heldItem(pk->heldItem());
        arrives->refreshChecksum();
    }
    // What it gives up on the way.
    for (int i = 0; i < 4; i++)
    {
        const int m = (int)pk->move((u8)i);
        if (m == 0) continue;
        bool kept = false;
        for (int j = 0; j < 4; j++) kept = kept || (int)arrives->move((u8)j) == m;
        if (!kept) c.losses.push_back("FORGETS " + MoveName(m) + (IsHm(m) ? " (HM)" : ""));
    }
    if (pk->heldItem() != 0 && arrives->heldItem() != pk->heldItem())
        c.losses.push_back("LEAVES ITS " + ItemName(pk->heldItem()) + " BEHIND");
    if (const TradeEvo* e = EvolutionFor(*arrives, *to.d->sav, tradedFor))
    {
        c.evolvesTo = e->to;
        c.evolution = SpeciesName(e->from) + " CAN EVOLVE INTO " + SpeciesName(e->to) + " ON ARRIVAL, AS IF TRADED" +
                      (e->item ? " (USING ITS " + ItemName(e->item) + ")" : "");
    }
    int fb, fs;
    if (needRoom && !to.FirstEmpty(fb, fs)) { c.verdict = Verdict::Full; c.reason = "THERE IS NO ROOM IN " + Upper(to.GameName()) + "'S BOXES"; return nullptr; }
    c.verdict = Verdict::Ok;
    return arrives;
}
std::unique_ptr<pksm::PKX> Arriving(const Save& from, int box, int slot, const Save& to, Check& c, bool needRoom = true, int tradedFor = 0)
{
    auto pk = from.d->At(box, slot);
    if (!pk) { c.verdict = Verdict::Empty; c.reason = "THERE IS NO POKEMON THERE"; return nullptr; }
    if (from.d->cfru && !to.d->bank)
    {
        c.verdict = Verdict::NotInGame;
        c.reason = "POKEMON FROM " + Upper(from.GameName()) + " GO TO THE BANK";
        return nullptr;
    }
    if (from.d->cfru && GenNumber(pk->generation()) > 7)
    {
        c.verdict = Verdict::NotInGame;
        c.reason = "THE BANK CANNOT KEEP " + SpeciesName((int)pk->species()) + " YET";
        return nullptr;
    }
    // (Back to the hack it came from: as it was there.)
    if (from.d->bank && to.d->cfru && box >= 0 && box < (int)from.d->boxes.size() && from.d->boxes[box].slots[slot].hackGame == to.d->cfruGame &&
        from.d->boxes[box].slots[slot].hack.size() == HackRecLen(*to.d))
    {
        if (to.ReadOnly() || from.ReadOnly()) { c.verdict = Verdict::ReadOnly; c.reason = "THE HUB CANNOT CHANGE THIS GAME'S SAVE YET"; return nullptr; }
        int fb, fs;
        if (needRoom && !to.FirstEmpty(fb, fs)) { c.verdict = Verdict::Full; c.reason = "THERE IS NO ROOM IN " + Upper(to.GameName()) + "'S BOXES"; return nullptr; }
        c.verdict = Verdict::Ok;
        return pk;
    }
    return ArrivingPk(*pk, from.d->bank ? GenNumber(pk->generation()) : from.Generation(), from.ReadOnly(), to, c, needRoom, tradedFor);
}
// (Taking the party's last Pokémon that is not an egg would leave a game nothing to play with.)
bool LastInParty(const Save& s, int box, int slot)
{
    if (box != PARTY || s.d->bank || !s.d->sav) return false;
    int others = 0;
    for (int i = 0; i < (int)s.d->sav->partyCount(); i++)
        if (i != slot)
            if (auto pk = s.d->At(PARTY, i)) others += !pk->egg();
    return others == 0;
}
// Puts a Pokémon at a place (the party, or a box), and takes one away.
void Put(Save& s, const pksm::PKX& pk, int box, int slot)
{
    if (s.d->cfru)
    {
        std::vector<u8> rec;
        std::string why;
        if (CfruRecordOf(pk, *s.d, rec, why, nullptr)) CfruSet(*s.d, box, slot, rec);
        return;
    }
    if (s.d->bank)
    {
        auto bx = BoxForm(pk);
        bx->encrypt();
        Save::Impl::Slot& x = s.d->boxes[box].slots[slot];
        x.gen = GenNumber(bx->generation());
        x.data.assign(bx->rawData().begin(), bx->rawData().end());
        x.hack.clear();
        x.hackGame.clear();
        BankKeepSpare(s.d->boxes);
        s.d->changed = true;
        return;
    }
    if (box == PARTY)
    {
        s.d->sav->pkm(pk, (u8)slot);
        s.d->sav->fixParty();
    }
    else s.d->sav->pkm(pk, (u8)box, (u8)slot, true);
    // (#185: in the game's Pokedex, seen and caught, as a trade in the game does.)
    if (!pk.egg()) s.d->sav->dex(pk);
    s.d->changed = true;
}
void Take(Save& s, int box, int slot)
{
    if (s.d->cfru && (s.d->cfruKind == 3 || s.d->cfruKind == 5))
    {
        // (An empty place as HeartGold keeps it: an empty Pokemon, encrypted.)
        auto e = BoxForm(*s.d->sav->emptyPkm());
        e->encrypt();
        std::vector<u8> r(e->rawData().begin(), e->rawData().end());
        CfruSet(*s.d, box, slot, r);
        return;
    }
    if (s.d->cfru) { CfruSet(*s.d, box, slot, std::vector<u8>(HackRecLen(*s.d), 0)); return; }
    if (s.d->bank)
    {
        s.d->boxes[box].slots[slot] = Save::Impl::Slot();
        s.d->changed = true;
        return;
    }
    if (box == PARTY)
    {
        s.d->sav->pkm(*s.d->sav->emptyPkm(), (u8)slot);
        s.d->sav->fixParty();
    }
    else s.d->sav->pkm(*s.d->sav->emptyPkm(), (u8)box, (u8)slot, false);
    s.d->changed = true;
}
// Where it goes: ANY_BOX the first free place, TO_PARTY the end of the party. False: no room there.
bool Place(const Save& to, int& box, int& slot)
{
    if (box == TO_PARTY)
    {
        if (to.d->bank || to.d->cfru || (int)to.d->sav->partyCount() >= 6) return false;
        box = PARTY;
        slot = (int)to.d->sav->partyCount();
        return true;
    }
    if (box == ANY_BOX) return to.FirstEmpty(box, slot);
    if (box < 0 || box >= to.Boxes()) return false;
    if (slot < 0)
    {
        // (A box chosen, not a slot: its first free one.)
        for (slot = 0; slot < to.d->Slots(); slot++)
            if (to.d->cfru ? to.d->cfruBoxes[box][slot].raw.size() == HackRecLen(*to.d) && !to.d->cfruBoxes[box][slot].any : !to.d->At(box, slot)) return true;
        return false;
    }
    if (box < 0 || box >= to.Boxes() || slot < 0 || slot >= to.d->Slots()) return false;
    if (to.d->cfru) return to.d->cfruBoxes[box][slot].raw.size() == HackRecLen(*to.d) && !to.d->cfruBoxes[box][slot].any;
    return !to.d->At(box, slot);
}
}

Check CanMove(const Save& from, int box, int slot, const Save& to)
{
    Check c;
    Arriving(from, box, slot, to, c);
    return c;
}

bool Move(Save& from, int box, int slot, Save& to, bool evolve, std::string& error, int toBox, int toSlot)
{
    if (&from == &to) { error = "CHOOSE TWO DIFFERENT GAMES"; return false; }
    const Check c = CanMoveTo(from, box, slot, to, toBox, toSlot);
    if (c.verdict != Verdict::Ok) { error = c.reason; return false; }
    Check again;
    auto pk = Arriving(from, box, slot, to, again, false);
    if (!pk || !Place(to, toBox, toSlot)) { error = "THERE IS NO ROOM THERE"; return false; }
    if (evolve && !to.d->bank && !to.d->cfru)
        if (const TradeEvo* e = EvolutionFor(*pk, *to.d->sav)) Evolve(*pk, *e, to.Generation());
    pk->refreshChecksum();
    // (A hack's Pokemon keeps its own bytes from there in the Bank, and goes back with them.)
    std::vector<u8> hackRaw;
    std::string hackGame;
    if (from.d->cfru) { hackRaw = from.d->cfruBoxes[box][slot].raw; hackGame = from.d->cfruGame; }
    if (from.d->bank) { hackRaw = from.d->boxes[box].slots[slot].hack; hackGame = from.d->boxes[box].slots[slot].hackGame; }
    Take(from, box, slot);
    if (to.d->cfru && hackGame == to.d->cfruGame && hackRaw.size() == HackRecLen(*to.d)) CfruSet(*to.d, toBox, toSlot, hackRaw);
    else Put(to, *pk, toBox, toSlot);
    if (to.d->bank && !hackRaw.empty() && from.d->cfru) { to.d->boxes[toBox].slots[toSlot].hack = hackRaw; to.d->boxes[toBox].slots[toSlot].hackGame = hackGame; }
    return true;
}

bool Release(Save& s, int box, int slot, std::string& error)
{
    if (s.ReadOnly()) { error = "THE HUB CANNOT CHANGE THIS GAME'S SAVE YET"; return false; }
    if (BoxLocked(s, box)) { error = "THAT BOX IS LOCKED"; return false; }
    const std::vector<Mon> here = box == PARTY ? Party(s) : s.Box(box);
    bool there = false;
    int others = 0;
    for (const Mon& m : here)
    {
        if (m.slot == slot && m.species) there = true;
        else if (m.species && !m.egg) others++;
    }
    if (!there) { error = "THERE IS NO POKEMON THERE"; return false; }
    if (box == PARTY && others == 0) { error = "THE LAST POKEMON IN THE PARTY CANNOT BE RELEASED"; return false; }
    Take(s, box, slot);
    s.d->changed = true;
    return true;
}

bool SetWallpaper(Save& s, int box, int wallpaper, std::string& error)
{
    if (s.ReadOnly() || s.d->bank || s.d->cfru || !s.d->sav) { error = "THE HUB CANNOT CHANGE THIS GAME'S SAVE YET"; return false; }
    if (box < 0 || box >= s.Boxes() || wallpaper < 0 || wallpaper > 255) { error = "CHOOSE A BOX"; return false; }
    if (BoxLocked(s, box)) { error = "THAT BOX IS LOCKED"; return false; }
    s.d->sav->boxWallpaper((u8)box, (u8)wallpaper);
    s.d->changed = true;
    return true;
}

Check CanEvolve(const Save& save, int box, int slot)
{
    Check c;
    if (save.d->cfru) { c.verdict = Verdict::NoEvolution; c.reason = "NOT IN ROM HACKS YET"; return c; }
    auto pk = save.d->At(box, slot);
    if (!pk) { c.verdict = Verdict::Empty; c.reason = "THERE IS NO POKEMON THERE"; return c; }
    if (save.ReadOnly()) { c.verdict = Verdict::ReadOnly; c.reason = "THE HUB CANNOT CHANGE THIS GAME'S SAVE YET"; return c; }
    if (save.d->bank) { c.verdict = Verdict::NoEvolution; c.reason = "POKEMON EVOLVE IN A GAME, NOT IN THE BANK"; return c; }
    const TradeEvo* e = EvolutionFor(*pk, *save.d->sav);
    if (!e)
    {
        c.verdict = Verdict::NoEvolution;
        c.reason = pk->heldItem() == kEverstone ? "IT IS HOLDING AN EVERSTONE" : "IT DOES NOT EVOLVE BY TRADING, OR NEEDS TO HOLD AN ITEM";
        return c;
    }
    c.verdict = Verdict::Ok;
    c.evolvesTo = e->to;
    c.evolution = SpeciesName(e->from) + " WILL EVOLVE INTO " + SpeciesName(e->to) + (e->item ? " (USING ITS " + ItemName(e->item) + ")" : "");
    return c;
}

bool Evolve(Save& save, int box, int slot, std::string& error)
{
    const Check c = CanEvolve(save, box, slot);
    if (c.verdict != Verdict::Ok) { error = c.reason; return false; }
    auto pk = save.d->At(box, slot);
    Evolve(*pk, *EvolutionFor(*pk, *save.d->sav), save.Generation());
    save.d->sav->pkm(*pk, (u8)box, (u8)slot, false);
    save.d->sav->dex(*pk); // (the evolved form, in the Pokedex too)
    save.d->changed = true;
    return true;
}

namespace
{
// READ BACK (PKForge's idea: every write checked): the file on disk is the bytes meant, and opened again it holds the
// same Pokemon in the same places (boxes and party: species, personality value, level, egg). If not, the save as it
// was is put back, so a write the game could not read never stays.
bool SameMons(const std::vector<Mon>& a, const std::vector<Mon>& b)
{
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); i++)
        if (a[i].box != b[i].box || a[i].slot != b[i].slot || a[i].species != b[i].species || a[i].pid != b[i].pid || a[i].level != b[i].level ||
            a[i].egg != b[i].egg) return false;
    return true;
}
bool ReadsBack(Save& s, const std::vector<u8>& out)
{
    std::vector<u8> back;
    if (!ReadFile(s.d->path, back) || back != out) return false;
    std::string err;
    auto again = Save::Open(s.d->path, err, s.d->cfru);
    if (!again || again->Boxes() != s.Boxes()) return false;
    for (int b = 0; b < s.Boxes(); b++)
        if (!SameMons(again->Box(b), s.Box(b))) return false;
    return SameMons(Party(*again), Party(s));
}
bool PutBack(Save& s, std::string& error)
{
    const bool back = !s.d->original.empty() && WriteAtomic(s.d->path, s.d->original.data(), s.d->original.size());
    fprintf(stderr, "[hub] %s: the save written did not read back the same; %s\n", s.d->path.c_str(), back ? "put back as it was" : "COULD NOT BE PUT BACK");
    error = back ? "THE SAVE DID NOT READ BACK AS WRITTEN, SO IT WAS PUT BACK AS IT WAS" : "THE SAVE DID NOT READ BACK AS WRITTEN: RESTORE ITS BACKUP";
    return false;
}
bool WriteSave(Save& s, std::string& error)
{
    if (s.d->bank)
    {
        if (!WriteBank(*s.d, error)) return false;
        s.d->boxesRead = s.d->boxes;
        return true;
    }
    if (s.d->cfru)
    {
        CfruWrite(*s.d);
        std::vector<u8> out = s.d->cfruImage;
        out.insert(out.end(), s.d->tail.begin(), s.d->tail.end());
        const bool ok = WriteAtomic(s.d->path, out.data(), out.size());
        if (!ok) error = "CANNOT WRITE " + Upper(s.GameName()) + "'S SAVE";
        else if (!ReadsBack(s, out)) return PutBack(s, error);
        else s.d->cfruOrig = s.d->cfruImage;
        return ok;
    }
    s.d->sav->finishEditing();
    std::vector<u8> out(s.d->sav->rawData().get(), s.d->sav->rawData().get() + s.d->sav->getLength());
    if (GenNumber(s.d->sav->generation()) == 3) G3PutWindows(*s.d, out);
    out.insert(out.end(), s.d->tail.begin(), s.d->tail.end());
    const bool ok = WriteAtomic(s.d->path, out.data(), out.size());
    s.d->sav->beginEditing();
    if (!ok) error = "CANNOT WRITE " + Upper(s.GameName()) + "'S SAVE";
    else if (getenv("SSR_HUB_BREAK_READBACK")) { out[out.size() / 2] ^= 0xFF; WriteAtomic(s.d->path, out.data(), out.size()); out[out.size() / 2] ^= 0xFF; } // (a test: a damaged write)
    if (ok && !ReadsBack(s, out)) return PutBack(s, error);
    return ok;
}
}

bool Commit(Save& save, std::string& error, std::vector<std::string>* backups)
{
    if (!save.Changed()) return true;
    if (save.d->bank) { if (!WriteSave(save, error)) return false; save.d->changed = false; return true; }
    const std::string kept = BackUp(save.Path(), save.d->original);
    if (kept.empty()) { error = "CANNOT BACK UP " + Upper(save.GameName()) + "'S SAVE - NOTHING CHANGED"; return false; }
    if (backups) backups->push_back(kept);
    if (!WriteSave(save, error)) return false;
    ReadFile(save.Path(), save.d->original);
    save.d->changed = false;
    return true;
}

bool Commit(Save& a, Save& b, std::string& error, std::vector<std::string>* backups)
{
    Save* both[2] = { &a, &b };
    for (Save* s : both)
        if (s->Changed() && !s->d->bank)
        {
            const std::string kept = BackUp(s->Path(), s->d->original);
            if (kept.empty()) { error = "CANNOT BACK UP " + Upper(s->GameName()) + "'S SAVE - NOTHING CHANGED"; return false; }
            if (backups) backups->push_back(kept);
        }
    if (a.Changed() && !WriteSave(a, error)) return false;
    if (b.Changed() && !WriteSave(b, error))
    {
        // (The first is put back as it was: the Pokémon stays where it was.)
        bool back = true;
        if (a.Changed() && a.d->bank) { std::swap(a.d->boxes, a.d->boxesRead); std::string e2; back = WriteBank(*a.d, e2); std::swap(a.d->boxes, a.d->boxesRead); }
        else if (a.Changed()) back = WriteAtomic(a.Path(), a.d->original.data(), a.d->original.size());
        if (!back)
            error += " - AND " + Upper(a.GameName()) + "'S SAVE COULD NOT BE PUT BACK: RESTORE ITS BACKUP";
        return false;
    }
    for (Save* s : both)
        if (s->Changed())
        {
            if (!s->d->bank) ReadFile(s->Path(), s->d->original);
            s->d->changed = false;
        }
    return true;
}

// ---------------------------------------------------------------------------------------------

std::vector<Mon> Party(const Save& save)
{
    std::vector<Mon> out;
    for (int slot = 0; slot < 6; slot++)
        if (auto pk = save.d->At(PARTY, slot)) out.push_back(MonOf(*pk, PARTY, slot));
    return out;
}

bool Free(const Save& save, int box, int slot) { return !save.d->At(box, slot); }
bool PartyFull(const Save& save) { return save.d->bank || !save.d->sav || (int)save.d->sav->partyCount() >= 6; }

Check CanMoveTo(const Save& from, int box, int slot, const Save& to, int toBox, int toSlot)
{
    Check c;
    if (&from == &to) { c.verdict = Verdict::Empty; c.reason = "CHOOSE TWO DIFFERENT GAMES"; return c; }
    if (BoxLocked(from, box) || BoxLocked(to, toBox)) { c.verdict = Verdict::Locked; c.reason = "THAT BOX IS LOCKED"; return c; }
    if (!Arriving(from, box, slot, to, c, false)) return c;
    if (LastInParty(from, box, slot))
    {
        c.verdict = Verdict::LastInParty;
        c.reason = "IT IS THE LAST POKEMON IN YOUR PARTY: A GAME NEEDS ONE";
        return c;
    }
    int b = toBox, s = toSlot;
    if (!Place(to, b, s))
    {
        c.verdict = toBox == ANY_BOX ? Verdict::Full : Verdict::Taken;
        c.reason = toBox == ANY_BOX ? "THERE IS NO ROOM IN " + Upper(to.GameName()) + "'S BOXES"
                 : toBox == TO_PARTY ? "THE PARTY IN " + Upper(to.GameName()) + " IS FULL" : "THAT PLACE IS TAKEN";
    }
    return c;
}

Check CanSwap(const Save& a, int boxA, int slotA, const Save& b, int boxB, int slotB)
{
    Check c;
    if (&a == &b) { c.verdict = Verdict::Empty; c.reason = "CHOOSE TWO DIFFERENT GAMES"; return c; }
    if (a.d->bank || b.d->bank) { c.verdict = Verdict::NotInGame; c.reason = "THE BANK KEEPS POKEMON: IT DOES NOT TRADE THEM"; return c; }
    if (BoxLocked(a, boxA) || BoxLocked(b, boxB)) { c.verdict = Verdict::Locked; c.reason = "THAT BOX IS LOCKED"; return c; }
    auto pa = a.d->At(boxA, slotA), pb = b.d->At(boxB, slotB);
    if (!pa || !pb) { c.verdict = Verdict::Empty; c.reason = "CHOOSE A POKEMON IN EACH GAME"; return c; }
    Check ca, cb;
    if (!Arriving(a, boxA, slotA, b, ca, false, (int)pb->species())) return ca;
    if (!Arriving(b, boxB, slotB, a, cb, false, (int)pa->species())) return cb;
    c.verdict = Verdict::Ok;
    for (const std::string& l : ca.losses) c.losses.push_back(SpeciesName((int)pa->species()) + ": " + l);
    for (const std::string& l : cb.losses) c.losses.push_back(SpeciesName((int)pb->species()) + ": " + l);
    if (ca.evolvesTo || cb.evolvesTo)
    {
        c.evolvesTo = ca.evolvesTo ? ca.evolvesTo : cb.evolvesTo;
        c.evolution = ca.evolution + (ca.evolvesTo && cb.evolvesTo ? "; " : "") + cb.evolution;
    }
    return c;
}

bool Swap(Save& a, int boxA, int slotA, Save& b, int boxB, int slotB, bool evolve, std::string& error)
{
    const Check c = CanSwap(a, boxA, slotA, b, boxB, slotB);
    if (c.verdict != Verdict::Ok) { error = c.reason; return false; }
    const int sa = (int)a.d->At(boxA, slotA)->species(), sb = (int)b.d->At(boxB, slotB)->species();
    Check x, y;
    auto toB = Arriving(a, boxA, slotA, b, x, false, sb);
    auto toA = Arriving(b, boxB, slotB, a, y, false, sa);
    if (!toB || !toA) { error = "THE TRADE COULD NOT BE MADE"; return false; }
    if (evolve)
    {
        if (const TradeEvo* e = EvolutionFor(*toB, *b.d->sav, sb)) Evolve(*toB, *e, b.Generation());
        if (const TradeEvo* e = EvolutionFor(*toA, *a.d->sav, sa)) Evolve(*toA, *e, a.Generation());
    }
    toB->refreshChecksum();
    toA->refreshChecksum();
    Put(b, *toB, boxB, slotB);
    Put(a, *toA, boxA, slotA);
    return true;
}

bool Pack(const Save& save, int box, int slot, Packed& out, std::string& error)
{
    auto pk = save.d->At(box, slot);
    if (!pk) { error = "THERE IS NO POKEMON THERE"; return false; }
    auto bx = BoxForm(*pk);
    if (!bx) { error = "THIS POKEMON CANNOT BE SENT"; return false; }
    out.generation = save.d->bank ? GenNumber(bx->generation()) : save.Generation();
    out.mon = MonOf(*bx, box, slot);
    out.game = save.GameName();
    bx->encrypt();
    out.data.assign(bx->rawData().begin(), bx->rawData().end());
    return true;
}

namespace
{
std::unique_ptr<pksm::PKX> Unpack(const Packed& p)
{
    if (p.generation < 3 || p.generation > 7 || p.data.empty() || p.data.size() > 512) return nullptr;
    std::vector<u8> raw = p.data;
    auto pk = pksm::PKX::getPKM(GenOf(p.generation), raw.data(), raw.size());
    return pk && (int)pk->species() != 0 ? std::move(pk) : nullptr;
}
}

Check CanReceive(const Packed& p, const Save& to, int tradedFor)
{
    Check c;
    auto pk = Unpack(p);
    if (!pk) { c.verdict = Verdict::Empty; c.reason = "WHAT ARRIVED IS NOT A POKEMON THE HUB CAN READ"; return c; }
    ArrivingPk(*pk, p.generation, false, to, c, true, tradedFor);
    return c;
}

bool Receive(Save& to, const Packed& p, bool evolve, int tradedFor, std::string& error, int toBox, int toSlot)
{
    auto src = Unpack(p);
    if (!src) { error = "WHAT ARRIVED IS NOT A POKEMON THE HUB CAN READ"; return false; }
    Check c;
    auto pk = ArrivingPk(*src, p.generation, false, to, c, false, tradedFor);
    if (!pk) { error = c.reason; return false; }
    if (!Place(to, toBox, toSlot)) { error = "THERE IS NO ROOM THERE"; return false; }
    if (evolve && !to.d->bank)
        if (const TradeEvo* e = EvolutionFor(*pk, *to.d->sav, tradedFor)) Evolve(*pk, *e, to.Generation());
    pk->refreshChecksum();
    Put(to, *pk, toBox, toSlot);
    return true;
}

namespace
{
std::string SdTrim(std::string s)
{
    while (!s.empty() && (s.back() == ' ' || s.back() == '\r' || s.back() == '\t')) s.pop_back();
    size_t i = 0;
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t')) i++;
    return s.substr(i);
}
bool SdStarts(const std::string& l, const char* p)
{
    size_t n = 0;
    for (; p[n]; n++)
        if (n >= l.size() || tolower((unsigned char)l[n]) != tolower((unsigned char)p[n])) return false;
    return true;
}
// (The number whose English name is this one, as NameKey compares names; -1 none.)
template <class F> int SdFind(const std::string& name, int from, int to, F nameOf)
{
    const std::string k = NameKey(name);
    if (k.empty()) return -1;
    for (int n = from; n <= to; n++) if (NameKey(nameOf(n)) == k) return n;
    return -1;
}
}

bool ImportShowdown(Save& save, const std::string& text, int box, std::string& name, int& toBox, int& toSlot, std::string& error)
{
    name.clear();
    if (save.d->bank) { error = "CHOOSE ONE OF YOUR GAMES TO IMPORT INTO"; return false; }
    if (save.d->cfru || save.ReadOnly() || !save.d->sav) { error = "THE HUB CANNOT CHANGE THIS GAME'S SAVE YET"; return false; }
    if (box >= 0 && BoxLocked(save, box)) { error = "THAT BOX IS LOCKED"; return false; }
    // (The set: its first line "Nickname (Species) (F) @ Item", then Ability:, Level:, Shiny:, Happiness:, EVs:, IVs:,
    // "Jolly Nature", Ball: and "- Move" lines; anything else (Tera Type and so on) is passed by.)
    std::vector<std::string> lines;
    {
        std::string cur;
        for (char ch : text) { if (ch == '\n') { lines.push_back(cur); cur.clear(); } else cur += ch; }
        lines.push_back(cur);
    }
    std::string head, nick, speciesName, itemName, abilityName, natureName, ballName;
    int level = 100, happiness = -1, wantGender = -1;
    bool shiny = false;
    int evs[6] = { 0, 0, 0, 0, 0, 0 }, ivs[6] = { 31, 31, 31, 31, 31, 31 };
    std::vector<std::string> moveNames;
    auto spread = [](const std::string& s, int* out) {
        static const char* const names[6] = { "HP", "ATK", "DEF", "SPA", "SPD", "SPE" };
        size_t i = 0;
        while (i < s.size())
        {
            size_t j = s.find('/', i);
            if (j == std::string::npos) j = s.size();
            const std::string part = SdTrim(s.substr(i, j - i));
            const size_t sp = part.find(' ');
            if (sp != std::string::npos)
            {
                const int v = atoi(part.c_str());
                std::string st = Upper(SdTrim(part.substr(sp + 1)));
                for (int k = 0; k < 6; k++) if (st == names[k]) out[k] = v;
            }
            i = j + 1;
        }
    };
    for (std::string l : lines)
    {
        l = SdTrim(l);
        if (l.empty()) { if (!head.empty()) break; continue; }
        if (head.empty()) { head = l; continue; }
        if (SdStarts(l, "Ability:")) abilityName = SdTrim(l.substr(8));
        else if (SdStarts(l, "Level:")) level = atoi(l.c_str() + 6);
        else if (SdStarts(l, "Shiny:")) shiny = SdStarts(SdTrim(l.substr(6)), "Yes");
        else if (SdStarts(l, "Happiness:")) happiness = atoi(l.c_str() + 10);
        else if (SdStarts(l, "Friendship:")) happiness = atoi(l.c_str() + 11);
        else if (SdStarts(l, "EVs:")) spread(l.substr(4), evs);
        else if (SdStarts(l, "IVs:")) spread(l.substr(4), ivs);
        else if (SdStarts(l, "Ball:")) ballName = SdTrim(l.substr(5));
        else if (l.size() > 7 && Upper(l.substr(l.size() - 7)) == " NATURE") natureName = SdTrim(l.substr(0, l.size() - 7));
        else if (l[0] == '-' || l[0] == '~')
        {
            std::string mv = SdTrim(l.substr(1));
            if (mv.find(" / ") != std::string::npos) mv = SdTrim(mv.substr(0, mv.find(" / "))); // (a choice: the first)
            if (mv.find('[') != std::string::npos) mv = SdTrim(mv.substr(0, mv.find('['))); // (Hidden Power [Fire])
            if (!mv.empty() && moveNames.size() < 4) moveNames.push_back(mv);
        }
    }
    if (head.empty()) { error = "NO POKEMON IS NAMED IN THAT TEXT"; return false; }
    {
        std::string left = head;
        const size_t at = left.find(" @ ");
        if (at != std::string::npos) { itemName = SdTrim(left.substr(at + 3)); left = SdTrim(left.substr(0, at)); }
        if (left.size() > 4 && (left.compare(left.size() - 4, 4, " (M)") == 0 || left.compare(left.size() - 4, 4, " (F)") == 0))
        {
            wantGender = left[left.size() - 2] == 'F' ? 1 : 0;
            left = SdTrim(left.substr(0, left.size() - 4));
        }
        const size_t open = left.rfind(" (");
        if (!left.empty() && left.back() == ')' && open != std::string::npos)
        {
            nick = SdTrim(left.substr(0, open));
            speciesName = SdTrim(left.substr(open + 2, left.size() - open - 3));
        }
        else speciesName = left;
    }
    if (speciesName.empty()) { error = "NO POKEMON IS NAMED IN THAT TEXT"; return false; }
    pksm::Sav& sav = *save.d->sav;
    const auto species = [](int n) { return i18n::species(pksm::Language::ENG, pksm::Species{(u16)n}); };
    int sp = SdFind(speciesName, 1, 1025, species);
    // (A form, "Rotom-Wash": the species; the form is not made yet.)
    if (sp < 0 && speciesName.find('-') != std::string::npos) sp = SdFind(speciesName.substr(0, speciesName.rfind('-')), 1, 1025, species);
    if (sp < 0) { error = "UNKNOWN"; name = speciesName; return false; }
    if (!sav.availableSpecies().count(pksm::Species{(u16)sp})) { error = "NOT IN GAME"; name = speciesName; return false; }
    int nature = -1, ability = -1, item = 0, ball = 4; // (4: the Poke Ball)
    if (!natureName.empty())
    {
        nature = SdFind(natureName, 0, 24, [](int n) { return i18n::nature(pksm::Language::ENG, pksm::Nature{(u8)n}); });
        if (nature < 0) { error = "UNKNOWN"; name = natureName; return false; }
    }
    if (!itemName.empty())
    {
        item = SdFind(itemName, 1, std::max(1, sav.maxItem()), [](int n) { return i18n::item(pksm::Language::ENG, (u16)n); });
        if (item < 0) { error = "UNKNOWN"; name = itemName; return false; }
        if (!sav.availableItems().count(item)) { error = "NOT IN GAME"; name = itemName; return false; }
    }
    if (!ballName.empty())
    {
        ball = SdFind(ballName, 1, (int)(u8)sav.maxBall(), [](int n) { return i18n::ball(pksm::Language::ENG, pksm::Ball{(u8)n}); });
        if (ball < 0) { error = "UNKNOWN"; name = ballName; return false; }
        if (!sav.availableBalls().count(pksm::Ball{(u8)ball})) { error = "NOT IN GAME"; name = ballName; return false; }
    }
    std::vector<int> moves;
    for (const std::string& mvName : moveNames)
    {
        const int mv = SdFind(mvName, 1, (int)(u16)sav.maxMove(), [](int n) { return i18n::move(pksm::Language::ENG, pksm::Move{(u16)n}); });
        if (mv < 0) { error = "UNKNOWN"; name = mvName; return false; }
        if (!sav.availableMoves().count(pksm::Move{(u16)mv})) { error = "NOT IN GAME"; name = mvName; return false; }
        moves.push_back(mv);
    }
    int evTotal = 0;
    for (int k = 0; k < 6; k++) { evs[k] = std::clamp(evs[k], 0, 255); ivs[k] = std::clamp(ivs[k], 0, 31); evTotal += evs[k]; }
    if (evTotal > 510) { error = "MORE THAN 510 EVS IN ALL"; return false; }
    // (The Pokemon: the save's own kind, its trainer the save's, as a Pokemon caught in this game.)
    std::unique_ptr<pksm::PKX> pk = sav.emptyPkm();
    if (!pk) { error = "THE HUB CANNOT CHANGE THIS GAME'S SAVE YET"; return false; }
    const pksm::Generation gen = sav.generation();
    pk->species(pksm::Species{(u16)sp});
    pk->alternativeForm(0);
    pk->TID(sav.TID());
    pk->SID(sav.SID());
    pk->otName(sav.otName());
    pk->otGender(sav.gender());
    pk->version(sav.version());
    pk->language(sav.language());
    if (!abilityName.empty())
    {
        ability = SdFind(abilityName, 1, (int)(u16)sav.maxAbility(), [](int n) { return i18n::ability(pksm::Language::ENG, pksm::Ability{(u16)n}); });
        if (ability < 0) { error = "UNKNOWN"; name = abilityName; return false; }
        int slotN = -1;
        for (u8 n = 0; n < 3 && slotN < 0; n++) if ((int)(u16)pk->abilities(n) == ability) slotN = n;
        if (slotN < 0) { error = "NOT ITS ABILITY"; name = abilityName; return false; }
        pk->setAbility((u8)slotN);
    }
    const u8 ratio = pksm::PersonalSMUSUM::gender((u16)sp);
    const pksm::Gender gender = ratio == 255 ? pksm::Gender::Genderless : ratio == 254 ? pksm::Gender::Female : ratio == 0 ? pksm::Gender::Male
                              : wantGender == 1 ? pksm::Gender::Female : pksm::Gender::Male;
    static std::mt19937 rng{ std::random_device{}() };
    if (nature < 0) nature = (int)(rng() % 25);
    if (gen >= pksm::Generation::SIX) pk->encryptionConstant((u32)rng());
    const u16 tsv = (u16)((sav.TID() ^ sav.SID()) >> (gen >= pksm::Generation::SIX ? 4 : 3));
    pk->PID(pksm::PKX::getRandomPID(pksm::Species{(u16)sp}, gender, sav.version(), pksm::Nature{(u8)nature}, 0, pk->abilityNumber(), shiny, tsv, pk->PID(), gen));
    pk->nature(pksm::Nature{(u8)nature});
    pk->gender(gender);
    pk->level((u8)std::clamp(level, 1, 100));
    pk->metLevel((u8)std::clamp(level, 1, 100));
    pk->ball(pksm::Ball{(u8)ball});
    pk->otFriendship((u8)(happiness >= 0 ? std::min(happiness, 255) : 70));
    pk->heldItem((u16)item);
    const pksm::Stat order[6] = { pksm::Stat::HP, pksm::Stat::ATK, pksm::Stat::DEF, pksm::Stat::SPATK, pksm::Stat::SPDEF, pksm::Stat::SPD };
    for (int k = 0; k < 6; k++) { pk->iv(order[k], (u8)ivs[k]); pk->ev(order[k], (u8)evs[k]); }
    for (int k = 0; k < 4; k++) pk->move((u8)k, pksm::Move{(u16)(k < (int)moves.size() ? moves[k] : 0)});
    pk->healPP();
    const std::string own = i18n::species(sav.language(), pksm::Species{(u16)sp});
    pk->nickname(nick.empty() ? own : nick.substr(0, gen == pksm::Generation::THREE ? 10 : 12));
    pk->nicknamed(!nick.empty() && NameKey(nick) != NameKey(speciesName));
    pk->egg(false);
    pk->refreshChecksum();
    toBox = box;
    toSlot = -1;
    if (!Place(save, toBox, toSlot)) { error = "THERE IS NO ROOM THERE"; return false; }
    Put(save, *pk, toBox, toSlot);
    name = SpeciesName(sp);
    return true;
}

Check CanRemove(const Save& save, int box, int slot)
{
    Check c;
    if (!save.d->At(box, slot)) { c.verdict = Verdict::Empty; c.reason = "THERE IS NO POKEMON THERE"; return c; }
    if (save.ReadOnly()) { c.verdict = Verdict::ReadOnly; c.reason = "THE HUB CANNOT CHANGE THIS GAME'S SAVE YET"; return c; }
    if (BoxLocked(save, box)) { c.verdict = Verdict::Locked; c.reason = "THAT BOX IS LOCKED"; return c; }
    if (LastInParty(save, box, slot)) { c.verdict = Verdict::LastInParty; c.reason = "IT IS THE LAST POKEMON IN YOUR PARTY: A GAME NEEDS ONE"; return c; }
    c.verdict = Verdict::Ok;
    return c;
}

bool Remove(Save& save, int box, int slot, std::string& error)
{
    if (save.d->cfru) { error = "NOT IN ROM HACKS YET"; return false; }
    const Check c = CanRemove(save, box, slot);
    if (c.verdict != Verdict::Ok) { error = c.reason; return false; }
    Take(save, box, slot);
    return true;
}

}

namespace PokemonHub
{
namespace
{
pksm::Language LangOf(const std::string& code)
{
    return code == "ja" ? pksm::Language::JPN : code == "fr" ? pksm::Language::FRE : code == "it" ? pksm::Language::ITA
         : code == "de" ? pksm::Language::GER : code == "es" ? pksm::Language::SPA : code == "ko" ? pksm::Language::KOR
         : code == "zh" ? pksm::Language::CHS : pksm::Language::ENG;
}
// (A name in that language, else in English.)
template <class F> std::string Named(pksm::Language l, F f)
{
    std::string n = f(l);
    if (n.empty() || n == "???" || n == "-") n = f(pksm::Language::ENG);
    return n;
}
const pksm::Stat kStats[6] = { pksm::Stat::HP, pksm::Stat::ATK, pksm::Stat::DEF, pksm::Stat::SPATK, pksm::Stat::SPDEF, pksm::Stat::SPD };
}

std::vector<std::string> LegalTableProblems(const pksm::PKX& pk);
MonDetails Details(const Save& save, int box, int slot, const std::string& lang)
{
    MonDetails m;
    auto pk = save.d->At(box, slot);
    if (!pk) return m;
    const pksm::Language l = LangOf(lang);
    m.ok = true;
    m.egg = pk->egg();
    m.shiny = pk->shiny();
    m.level = pk->level();
    m.generation = GenNumber(pk->generation());
    m.species = Named(l, [&](pksm::Language x) { return i18n::species(x, pk->species()); });
    m.nickname = pk->nickname();
    m.nature = Named(l, [&](pksm::Language x) { return i18n::nature(x, pk->nature()); });
    m.ability = Named(l, [&](pksm::Language x) { return i18n::ability(x, pk->ability()); });
    m.item = pk->heldItem() ? Named(l, [&](pksm::Language x) { return i18n::item(x, pk->heldItem()); }) : std::string();
    m.ball = Named(l, [&](pksm::Language x) { return i18n::ball(x, pk->ball()); });
    m.trainer = pk->otName();
    m.tid = pk->TID();
    m.sid = pk->SID();
    // (Brought from Generation 4: met at 30001, which Generation 5's own list leaves as dashes; its games call
    // the place the Poké Transfer Lab.)
    const u16 metAt = pk->generation() == pksm::Generation::FIVE && pk->metLocation() == 30001 ? 0x3C : pk->metLocation();
    m.met = Named(l, [&](pksm::Language x) { return i18n::location(x, pk->generation(), metAt); });
    m.metLevel = pk->metLevel();
    m.game = Named(l, [&](pksm::Language x) { return i18n::game(x, pk->version()); });
    m.friendship = pk->currentFriendship();
    m.pokerus = pk->pkrs() != 0;
    m.hiddenPower = Named(l, [&](pksm::Language x) { return i18n::type(x, pk->hpType()); });
    for (int i = 0; i < 6; i++)
    {
        m.ivs[i] = pk->iv(kStats[i]);
        m.evs[i] = pk->ev(kStats[i]);
        m.stats[i] = pk->stat(kStats[i]);
    }
    for (int i = 0; i < 4; i++)
    {
        const pksm::Move mv = pk->move((u8)i);
        if ((int)mv == 0) continue;
        m.moves[i] = Named(l, [&](pksm::Language x) { return i18n::move(x, mv); });
        m.pp[i] = pk->PP((u8)i);
    }
    // CHECK: the plain rules (PKForge checks far more, with PKHeX; this is the start).
    int evTotal = 0;
    for (int i = 0; i < 6; i++)
    {
        if (m.ivs[i] > 31) m.problems.push_back("An IV above 31");
        if (m.evs[i] > 255) m.problems.push_back("An EV above 255");
        evTotal += m.evs[i];
    }
    if (evTotal > 510) m.problems.push_back("More than 510 EVs in all");
    if (m.level < 1 || m.level > 100) m.problems.push_back("A level outside 1 to 100");
    if (!m.egg && m.metLevel > m.level) m.problems.push_back("A level below the one it was met at");
    for (int i = 0; i < 4; i++)
        for (int j = i + 1; j < 4; j++)
            if (!m.moves[i].empty() && m.moves[i] == m.moves[j]) m.problems.push_back("The same move twice");
    if ((int)pk->move(0) == 0 && !m.egg) m.problems.push_back("No first move");
    if (!save.d->bank && save.MaxSpecies() > 0 && (int)pk->species() > save.MaxSpecies()) m.problems.push_back("A Pokémon this game does not have");
    // (Part 2, as PKHeX's: what its species and its own game allow, from PKSM-Core's tables.)
    // (Not in a ROM hack's own save: it may change abilities, balls and places, so the base game's tables do not hold.)
    if (save.d->bank || !HackRoms().count(save.d->path))
        for (const std::string& p : LegalTableProblems(*pk)) m.problems.push_back(p);
    // (A ROM hack's Pokemon: its own game decides what it may be, so there is nothing to check it against.)
    if (save.d->cfru) m.problems.clear();
    std::sort(m.problems.begin(), m.problems.end());
    m.problems.erase(std::unique(m.problems.begin(), m.problems.end()), m.problems.end());
    return m;
}

namespace
{
std::unique_ptr<pksm::WCX> ReadCard(const std::string& file, std::vector<u8>& raw)
{
    raw.clear();
    if (!ReadFile(file, raw)) return nullptr;
    std::string ext = S(P(file).extension());
    for (char& ch : ext) ch = (char)tolower((unsigned char)ch);
    if (ext == ".pgf" && raw.size() == pksm::PGF::length) return std::make_unique<pksm::PGF>(raw.data());
    if ((ext == ".pcd" || ext == ".wc4") && raw.size() == (size_t)pksm::PCD::length) return std::make_unique<pksm::PCD>(raw.data());
    return nullptr;
}
std::string CardTitle(const pksm::WCX& wc)
{
    std::string t = wc.title();
    while (!t.empty() && (t.back() == ' ' || t.back() == '\0')) t.pop_back();
    if (t.empty() && wc.pokemon() && (int)wc.species() > 0) t = i18n::species(pksm::Language::ENG, wc.species());
    return t.empty() ? std::string("Wonder Card") : t;
}
}

namespace
{
bool Refillable(pksm::Sav::Pouch p) { return p != pksm::Sav::Pouch::KeyItem && p != pksm::Sav::Pouch::TM && p != pksm::Sav::Pouch::Mail; }
}

TrainerCard TrainerOf(const std::string& savePath)
{
    TrainerCard t;
    std::string err;
    std::unique_ptr<Save> save = Save::Open(savePath, err, false);
    if (!save || save->IsBank()) return t;
    pksm::Sav& sv = *save->d->sav;
    t.ok = true;
    t.name = sv.otName();
    t.tid = sv.TID();
    t.sid = sv.SID();
    t.money = sv.money();
    t.badges = sv.badges();
    t.hours = sv.playedHours();
    t.minutes = sv.playedMinutes();
    for (const auto& pc : sv.pouches())
        for (int i = 0; i < pc.second; i++)
            if (auto it = sv.item(pc.first, (u16)i)) if (it->id()) { t.kinds++; t.items += it->count(); }
    return t;
}

bool UseSaveTool(const std::string& savePath, SaveTool what, int& changed, std::string& error)
{
    changed = 0;
    std::unique_ptr<Save> save = Save::Open(savePath, error, false);
    if (!save) return false;
    if (save->ReadOnly() || save->IsBank()) { error = "THE HUB CANNOT CHANGE THIS GAME'S SAVE YET"; return false; }
    pksm::Sav& sv = *save->d->sav;
    if (what == SaveTool::MaxMoney) { sv.money(999999); changed = 1; }
    else if (what == SaveTool::HatchEggs)
    {
        // (An egg's steps to go are kept where a Pokémon keeps its friendship, in cycles of 255 or 256 steps: none left,
        // it hatches at the end of the cycle the player is in.)
        for (int b = 0; b < (int)sv.maxBoxes(); b++)
            for (int i = 0; i < 30; i++)
            {
                auto pk = sv.pkm((u8)b, (u8)i);
                if (!pk || !(int)pk->species() || !pk->egg() || pk->otFriendship() == 0) continue;
                pk->otFriendship(0);
                sv.pkm(*pk, (u8)b, (u8)i, false);
                changed++;
            }
    }
    else
        for (const auto& pc : sv.pouches())
        {
            if (!Refillable(pc.first)) continue;
            for (int i = 0; i < pc.second; i++)
            {
                auto it = sv.item(pc.first, (u16)i);
                if (!it || !it->id() || it->count() >= 99) continue;
                it->count(99);
                sv.item(*it, pc.first, (u16)i);
                changed++;
            }
        }
    if (!changed) return true;
    save->d->changed = true;
    return Commit(*save, error);
}

std::string EggSelfTest(const std::string& path)
{
    std::string err;
    int tb = 0, ts = 0;
    {
        std::unique_ptr<Save> save = Save::Open(path, err, false);
        if (!save) return "open: " + err;
        pksm::Sav& sv = *save->d->sav;
        std::unique_ptr<pksm::PKX> pk;
        for (tb = 0; tb < (int)sv.maxBoxes() && !pk; tb++)
            for (ts = 0; ts < 30; ts++) { pk = sv.pkm((u8)tb, (u8)ts); if (pk && (int)pk->species() && !pk->egg()) break; pk.reset(); }
        if (!pk) return "no Pokemon in the boxes";
        tb--;
        pk->egg(true);
        pk->otFriendship(40);
        sv.pkm(*pk, (u8)tb, (u8)ts, false);
        save->d->changed = true;
        if (!Commit(*save, err)) return "commit: " + err;
    }
    int changed = 0;
    if (!UseSaveTool(path, SaveTool::HatchEggs, changed, err)) return "tool: " + err;
    std::unique_ptr<Save> save = Save::Open(path, err, false);
    if (!save) return "reopen: " + err;
    auto pk = save->d->sav->pkm((u8)tb, (u8)ts);
    return "changed " + std::to_string(changed) + ", egg " + (pk && pk->egg() ? "yes" : "no") + ", cycles left " + std::to_string(pk ? (int)pk->otFriendship() : -1);
}

namespace
{
const char* PouchName(pksm::Sav::Pouch p)
{
    switch (p)
    {
    case pksm::Sav::Pouch::NormalItem: return "Items";
    case pksm::Sav::Pouch::KeyItem: return "Key Items";
    case pksm::Sav::Pouch::TM: return "TMs And HMs";
    case pksm::Sav::Pouch::Mail: return "Mail";
    case pksm::Sav::Pouch::Medicine: return "Medicine";
    case pksm::Sav::Pouch::Berry: return "Berries";
    case pksm::Sav::Pouch::Ball: return "Pok\xC3\xA9 Balls";
    case pksm::Sav::Pouch::Battle: return "Battle Items";
    case pksm::Sav::Pouch::Candy: return "Candies";
    case pksm::Sav::Pouch::ZCrystals: return "Z-Crystals";
    case pksm::Sav::Pouch::Treasure: return "Treasures";
    case pksm::Sav::Pouch::PCItem: return "PC Items";
    default: return "Other Items";
    }
}
pksm::Sav* BagSav(const Save& save) { return save.d->bank || save.d->cfru || !save.d->sav ? nullptr : save.d->sav.get(); }
}

std::string ItemName(int id, const std::string& lang)
{
    const pksm::Language l = LangOf(lang);
    return Named(l, [&](pksm::Language x) { return i18n::item(x, (u16)id); });
}

std::string SpeciesIn(int species, const std::string& lang)
{
    const pksm::Language l = LangOf(lang);
    return Named(l, [&](pksm::Language x) { return i18n::species(x, pksm::Species{(u16)species}); });
}

std::vector<BagPouch> Bag(const Save& save, const std::string& lang)
{
    std::vector<BagPouch> out;
    pksm::Sav* sv = BagSav(save);
    if (!sv) return out;
    for (const auto& pc : sv->pouches())
    {
        BagPouch p;
        p.pouch = (int)pc.first; p.name = PouchName(pc.first); p.slots = pc.second; p.most = sv->maxCount(pc.first);
        for (int i = 0; i < pc.second; i++)
            if (auto it = sv->item(pc.first, (u16)i)) if (it->id()) p.items.push_back({ i, (int)it->id(), (int)it->count(), ItemName(it->id(), lang) });
        out.push_back(p);
    }
    return out;
}

int BagPouchOf(const Save& save, int id)
{
    pksm::Sav* sv = BagSav(save);
    if (!sv || id <= 0) return -1;
    for (const auto& v : sv->validItems())
        for (int x : v.second) if (x == id) return (int)v.first;
    return -1;
}

bool SetBagCount(Save& save, int pouch, int slot, int count, std::string& error)
{
    pksm::Sav* sv = BagSav(save);
    if (!sv || save.ReadOnly()) { error = "THE HUB CANNOT CHANGE THIS GAME'S SAVE YET"; return false; }
    const pksm::Sav::Pouch p = (pksm::Sav::Pouch)pouch;
    int slots = 0;
    for (const auto& pc : sv->pouches()) if (pc.first == p) slots = pc.second;
    if (slot < 0 || slot >= slots) { error = "THERE IS NOTHING THERE"; return false; }
    const int most = sv->maxCount(p);
    if (count < 0 || count > most) { error = "THAT IS MORE THAN THE POCKET HOLDS"; return false; }
    auto it = sv->item(p, (u16)slot);
    if (!it || !it->id()) { error = "THERE IS NOTHING THERE"; return false; }
    if (count > 0) { it->count((u16)count); sv->item(*it, p, (u16)slot); }
    else
    {
        // (Taken away: the ones after it move up, as the games keep their pockets.)
        for (int i = slot; i + 1 < slots; i++)
        {
            auto next = sv->item(p, (u16)(i + 1));
            if (!next) break;
            sv->item(*next, p, (u16)i);
            if (!next->id()) break;
        }
        if (auto last = sv->item(p, (u16)(slots - 1))) { last->id(0); last->count(0); sv->item(*last, p, (u16)(slots - 1)); }
    }
    save.d->changed = true;
    return true;
}

// (added: how many went in; a pocket full of it already takes none, and the rest stays where it came from.)
bool AddBagItem(Save& save, int id, int count, std::string& error, int* added)
{
    if (added) *added = 0;
    pksm::Sav* sv = BagSav(save);
    if (!sv || save.ReadOnly()) { error = "THE HUB CANNOT CHANGE THIS GAME'S SAVE YET"; return false; }
    const int pouch = BagPouchOf(save, id);
    if (pouch < 0) { error = "THAT ITEM IS NOT IN THIS GAME"; return false; }
    const pksm::Sav::Pouch p = (pksm::Sav::Pouch)pouch;
    int slots = 0;
    for (const auto& pc : sv->pouches()) if (pc.first == p) slots = pc.second;
    const int most = sv->maxCount(p);
    int empty = -1;
    for (int i = 0; i < slots; i++)
    {
        auto it = sv->item(p, (u16)i);
        if (!it) continue;
        if ((int)it->id() == id)
        {
            const int before = (int)it->count(), after = std::min(most, before + std::max(1, count));
            if (after <= before) { error = "THE POCKET HOLDS NO MORE OF IT"; return false; }
            it->count((u16)after);
            sv->item(*it, p, (u16)i);
            save.d->changed = true;
            if (added) *added = after - before;
            return true;
        }
        if (!it->id() && empty < 0) empty = i;
    }
    if (empty < 0) { error = "THAT POCKET IS FULL"; return false; }
    auto it = sv->item(p, (u16)empty);
    it->id((u16)id);
    it->count((u16)std::min(most, std::max(1, count)));
    sv->item(*it, p, (u16)empty);
    save.d->changed = true;
    if (added) *added = (int)it->count();
    return true;
}

std::vector<std::pair<int, std::string>> BagChoices(const Save& save, const std::string& query, const std::string& lang, size_t max)
{
    std::vector<std::pair<int, std::string>> starts, holds;
    pksm::Sav* sv = BagSav(save);
    if (!sv) return starts;
    const std::string q = NameKey(query);
    std::set<int> seen;
    for (const auto& v : sv->validItems())
        for (int id : v.second)
        {
            if (id <= 0 || !seen.insert(id).second) continue;
            const std::string name = ItemName(id, lang);
            if (name.empty() || name == "???") continue;
            const size_t at = q.empty() ? 0 : NameKey(name).find(q);
            if (at == 0) starts.push_back({ id, name });
            else if (at != std::string::npos) holds.push_back({ id, name });
        }
    auto byName = [](const std::pair<int, std::string>& a, const std::pair<int, std::string>& b) { return a.second < b.second; };
    std::sort(starts.begin(), starts.end(), byName);
    std::sort(holds.begin(), holds.end(), byName);
    starts.insert(starts.end(), holds.begin(), holds.end());
    if (starts.size() > max) starts.resize(max);
    return starts;
}

bool LivingDex(Save& bank, int& placed, int& extra, std::vector<int>& missing, std::string& error)
{
    placed = extra = 0;
    missing.clear();
    if (!bank.d->bank) { error = "THE LIVING DEX IS LAID OUT IN THE BANK"; return false; }
    auto& bx = bank.d->boxes;
    struct One { Save::Impl::Slot slot; int species = 0; };
    std::vector<One> all;
    int top = 0;
    for (int b = 0; b < (int)bx.size(); b++)
        for (int i = 0; i < (int)bx[b].slots.size(); i++)
        {
            const Save::Impl::Slot& x = bx[b].slots[i];
            if (x.data.empty()) continue;
            One o; o.slot = x;
            if (x.hackGame.empty()) if (auto pk = bank.d->At(b, i)) if (!pk->egg()) o.species = (int)(u16)pk->species();
            top = std::max(top, o.species);
            all.push_back(o);
        }
    if (all.empty()) { error = "THE BANK IS EMPTY"; return false; }
    int upTo = 151;
    for (int end : { 151, 251, 386, 493, 649, 721, 809 }) { upTo = end; if (top <= end) break; }
    std::vector<int> first(upTo + 1, -1);
    std::vector<int> rest;
    for (int k = 0; k < (int)all.size(); k++)
    {
        const int sp = all[k].species;
        if (sp > 0 && sp <= upTo && first[sp] < 0) first[sp] = k;
        else rest.push_back(k);
    }
    const int dexBoxes = (upTo + 29) / 30, restBoxes = ((int)rest.size() + 29) / 30;
    std::vector<Save::Impl::BankBox> nb(dexBoxes + restBoxes);
    for (int b = 0; b < dexBoxes; b++) nb[b].name = std::to_string(b * 30 + 1) + "-" + std::to_string(std::min(upTo, (b + 1) * 30));
    for (int sp = 1; sp <= upTo; sp++)
    {
        if (first[sp] < 0) { missing.push_back(sp); continue; }
        nb[(sp - 1) / 30].slots[(sp - 1) % 30] = all[first[sp]].slot;
        placed++;
    }
    for (int k = 0; k < (int)rest.size(); k++) nb[dexBoxes + k / 30].slots[k % 30] = all[rest[k]].slot;
    extra = (int)rest.size();
    bx = nb;
    BankKeepSpare(bx);
    bank.d->changed = true;
    return true;
}

Report NuzlockeReport(const std::string& savePath, const std::string& lang)
{
    Report r;
    std::string err;
    std::unique_ptr<Save> save = Save::Open(savePath, err, false);
    if (!save || save->IsBank()) return r;
    const pksm::Language l = LangOf(lang);
    struct Met { std::string where; std::vector<std::string> mons; };
    std::vector<Met> places;
    auto add = [&](const pksm::PKX& pk) {
        if (pk.egg()) return;
        // (Only those caught in this game: a traded or transferred one was met somewhere else.)
        const std::string where = Named(l, [&](pksm::Language x) { return i18n::location(x, pk.generation(), pk.metLocation()); });
        const std::string sp = Named(l, [&](pksm::Language x) { return i18n::species(x, pk.species()); });
        const std::string nick = pk.nickname();
        const std::string who = (nick.empty() || nick == sp ? sp : nick + " (" + sp + ")") + ", Lv " + std::to_string((int)pk.level());
        for (Met& m : places) if (m.where == where) { m.mons.push_back(who); r.pokemon++; return; }
        places.push_back({ where, { who } });
        r.pokemon++;
    };
    for (int slot = 0; slot < 6; slot++) if (auto pk = save->d->At(PARTY, slot)) add(*pk);
    for (int b = 0; b < save->Boxes(); b++)
        for (int slot = 0; slot < save->d->Slots(); slot++) if (auto pk = save->d->At(b, slot)) add(*pk);
    std::sort(places.begin(), places.end(), [](const Met& a, const Met& b) { return a.where < b.where; });
    for (const Met& m : places)
    {
        std::string line = (m.where.empty() ? std::string("?") : m.where) + ": " + m.mons[0];
        if (m.mons.size() > 1)
        {
            line += "   +" + std::to_string(m.mons.size() - 1) + ": ";
            for (size_t i = 1; i < m.mons.size(); i++) line += (i > 1 ? "; " : "") + m.mons[i];
        }
        r.lines.push_back(line);
    }
    r.places = (int)places.size();
    return r;
}

std::vector<Gift> GiftsIn(const std::string& folder, const std::string& savePath)
{
    std::vector<Gift> out;
    std::string err;
    std::unique_ptr<Save> save = Save::Open(savePath, err, false);
    if (!save || save->IsBank()) return out;
    std::error_code ec;
    for (const fs::directory_entry& e : fs::directory_iterator(P(folder), ec))
    {
        if (!e.is_regular_file(ec)) continue;
        std::vector<u8> raw;
        auto wc = ReadCard(S(e.path()), raw);
        if (!wc || GenNumber(wc->generation()) != save->Generation()) continue;
        Gift g;
        g.file = S(e.path());
        g.title = CardTitle(*wc);
        g.generation = GenNumber(wc->generation());
        g.pokemon = wc->pokemon();
        g.species = wc->pokemon() ? (int)wc->species() : 0;
        out.push_back(g);
    }
    std::sort(out.begin(), out.end(), [](const Gift& a, const Gift& b) { return a.title < b.title; });
    // (Two cards of one title: each with its file's name, to tell them apart.)
    for (size_t i = 0; i < out.size(); i++)
        for (size_t j = 0; j < out.size(); j++)
            if (i != j && out[i].title.rfind(out[j].title, 0) == 0 && out[i].title.find("   \xC2\xB7   ") == std::string::npos && out[j].title == out[i].title)
            {
                for (Gift* g : { &out[i], &out[j] }) if (g->title.find("   \xC2\xB7   ") == std::string::npos) g->title += "   \xC2\xB7   " + S(P(g->file).stem());
            }
    return out;
}

bool GiveGiftFile(const std::string& savePath, const std::string& file, std::string& title, std::string& error)
{
    std::unique_ptr<Save> save = Save::Open(savePath, error, false);
    if (!save) return false;
    if (save->ReadOnly() || save->IsBank()) { error = "THE HUB CANNOT CHANGE THIS GAME'S SAVE YET"; return false; }
    std::vector<u8> raw;
    auto wc = ReadCard(file, raw);
    if (!wc) { error = "THAT FILE IS NOT A WONDER CARD THE HUB CAN READ"; return false; }
    if (GenNumber(wc->generation()) != save->Generation()) { error = "THAT WONDER CARD IS FOR ANOTHER GENERATION"; return false; }
    // (The first place with no card in it, else the first.)
    const int slots = (int)save->d->sav->maxWondercards();
    int pos = 0;
    for (int p = 0; p < slots; p++)
    {
        auto have = save->d->sav->mysteryGift(p);
        if (!have || (have->ID() == 0 && (int)have->species() == 0)) { pos = p; break; }
    }
    title = CardTitle(*wc);
    save->d->sav->mysteryGift(*wc, pos);
    save->d->changed = true;
    return Commit(*save, error);
}

bool MoveInside(Save& save, int box, int slot, int toBox, int toSlot, std::string& error)
{
    if (save.ReadOnly()) { error = "THE HUB CANNOT CHANGE THIS GAME'S SAVE YET"; return false; }
    if (box == PARTY || toBox == PARTY) { error = "THE PARTY IS ARRANGED IN THE GAME"; return false; }
    if (BoxLocked(save, box) || BoxLocked(save, toBox)) { error = "THAT BOX IS LOCKED"; return false; }
    if (box < 0 || toBox < 0 || box >= save.Boxes() || toBox >= save.Boxes() || slot < 0 || slot >= save.d->Slots() || toSlot < 0 || toSlot >= save.d->Slots()) { error = "THERE IS NO ROOM THERE"; return false; }
    if (save.d->cfru)
    {
        if (!save.d->cfruBoxes[box][slot].any) { error = "THERE IS NO POKEMON THERE"; return false; }
        if (save.d->cfruBoxes[toBox][toSlot].raw.size() != HackRecLen(*save.d)) { error = "THERE IS NO ROOM THERE"; return false; }
        const std::vector<u8> a = save.d->cfruBoxes[box][slot].raw, b = save.d->cfruBoxes[toBox][toSlot].raw;
        CfruSet(*save.d, toBox, toSlot, a);
        CfruSet(*save.d, box, slot, b);
        return true;
    }
    if (save.d->bank)
    {
        if (save.d->boxes[box].slots[slot].data.empty()) { error = "THERE IS NO POKEMON THERE"; return false; }
        std::swap(save.d->boxes[box].slots[slot], save.d->boxes[toBox].slots[toSlot]);
        BankKeepSpare(save.d->boxes);
        save.d->changed = true;
        return true;
    }
    auto a = save.d->At(box, slot);
    if (!a) { error = "THERE IS NO POKEMON THERE"; return false; }
    auto b = save.d->At(toBox, toSlot);
    auto place = [&](const pksm::PKX* pk, int bx, int sl) {
        if (!pk) { Take(save, bx, sl); return; }
        if (save.d->bank) Put(save, *pk, bx, sl);
        else { save.d->sav->pkm(*pk, (u8)bx, (u8)sl, false); save.d->changed = true; }
    };
    place(a.get(), toBox, toSlot);
    place(b.get(), box, slot);
    return true;
}

bool Nickname(Save& save, int box, int slot, const std::string& name, std::string& error)
{
    if (save.d->cfru) { error = "NOT IN ROM HACKS YET"; return false; }
    if (save.ReadOnly()) { error = "THE HUB CANNOT CHANGE THIS GAME'S SAVE YET"; return false; }
    if (box == PARTY) { error = "PUT IT IN A BOX FIRST: THE PARTY IS NOT EDITED"; return false; }
    if (BoxLocked(save, box)) { error = "THAT BOX IS LOCKED"; return false; }
    auto pk = save.d->At(box, slot);
    if (!pk || pk->egg()) { error = "THERE IS NO POKEMON THERE"; return false; }
    if (name.empty() || name.size() > 36) { error = "A NICKNAME HAS 1 TO 12 LETTERS"; return false; }
    const std::string own = i18n::species(pk->language(), pk->species());
    pk->nickname(name);
    pk->nicknamed(name != own);
    pk->refreshChecksum();
    if (save.d->bank) Put(save, *pk, box, slot);
    else { save.d->sav->pkm(*pk, (u8)box, (u8)slot, false); save.d->changed = true; }
    return true;
}

bool EditMon(Save& save, int box, int slot, Edit what, std::string& error)
{
    if (save.d->cfru) { error = "NOT IN ROM HACKS YET"; return false; }
    if (save.ReadOnly()) { error = "THE HUB CANNOT CHANGE THIS GAME'S SAVE YET"; return false; }
    if (box == PARTY) { error = "PUT IT IN A BOX FIRST: THE PARTY IS NOT EDITED"; return false; }
    if (BoxLocked(save, box)) { error = "THAT BOX IS LOCKED"; return false; }
    auto pk = save.d->At(box, slot);
    if (!pk) { error = "THERE IS NO POKEMON THERE"; return false; }
    const int gen = GenNumber(pk->generation());
    switch (what)
    {
    case Edit::MaxIvs: for (pksm::Stat st : kStats) pk->iv(st, gen <= 2 ? 15 : 31); break;
    case Edit::ClearEvs: for (pksm::Stat st : kStats) pk->ev(st, 0); break;
    case Edit::Level100: if (pk->egg()) { error = "AN EGG HAS NO LEVEL"; return false; } pk->level(100); break;
    case Edit::MaxFriendship:
        if (gen == 1) { error = "THIS GAME KEEPS NO FRIENDSHIP"; return false; }
        pk->currentFriendship(255);
        break;
    case Edit::NextNature:
        if (gen < 5) { error = "IN THIS GENERATION ITS NATURE COMES FROM ITS PERSONALITY VALUE"; return false; }
        pk->nature(pksm::Nature{(u8)(((u8)pk->nature() + 1) % 25)});
        break;
    case Edit::OtherAbility:
        if (gen < 5) { error = "IN THIS GENERATION ITS ABILITY COMES FROM ITS PERSONALITY VALUE"; return false; }
        {
            // (abilityNumber: 1, 2 or 4 (the hidden one); setAbility takes 0, 1 or 2: the next of the three)
            const u8 now = pk->abilityNumber() == 1 ? 0 : pk->abilityNumber() == 2 ? 1 : 2;
            pk->setAbility((u8)((now + 1) % 3));
        }
        break;
    }
    pk->refreshChecksum();
    if (save.d->bank) Put(save, *pk, box, slot);
    else { save.d->sav->pkm(*pk, (u8)box, (u8)slot, false); save.d->changed = true; }
    return true;
}

namespace
{
// (The game a Bank Pokemon's lists come from: its generation's last.)
pksm::GameVersion EditVersion(const Save& save, const pksm::PKX& pk)
{
    if (!save.d->bank && save.d->sav) return save.d->sav->version();
    const int g = GenNumber(pk.generation());
    if (g <= 2) return g == 1 ? pksm::GameVersion::YW : pksm::GameVersion::C;
    return g == 3 ? pksm::GameVersion::E : g == 4 ? pksm::GameVersion::HG : g == 5 ? pksm::GameVersion::B2 : g == 6 ? pksm::GameVersion::OR : pksm::GameVersion::UM;
}
std::unique_ptr<pksm::PKX> EditTarget(Save& save, int box, int slot, std::string& error)
{
    if (save.d->cfru) { error = "NOT IN ROM HACKS YET"; return nullptr; }
    if (save.ReadOnly()) { error = "THE HUB CANNOT CHANGE THIS GAME'S SAVE YET"; return nullptr; }
    if (box == PARTY) { error = "PUT IT IN A BOX FIRST: THE PARTY IS NOT EDITED"; return nullptr; }
    if (BoxLocked(save, box)) { error = "THAT BOX IS LOCKED"; return nullptr; }
    auto pk = save.d->At(box, slot);
    if (!pk || pk->egg()) { error = "THERE IS NO POKEMON THERE"; return nullptr; }
    return pk;
}
void EditPut(Save& save, pksm::PKX& pk, int box, int slot)
{
    pk.refreshChecksum();
    if (save.d->bank) Put(save, pk, box, slot);
    else { save.d->sav->pkm(pk, (u8)box, (u8)slot, false); save.d->changed = true; }
}
}

std::vector<std::pair<int, std::string>> EditChoices(const Save& save, int box, int slot, int kind, const std::string& query, const std::string& lang, size_t max)
{
    std::vector<std::pair<int, std::string>> starts, holds;
    auto pk = save.d->At(box, slot);
    if (!pk) return starts;
    const pksm::GameVersion v = EditVersion(save, *pk);
    const pksm::Language l = LangOf(lang);
    const std::string q = NameKey(query);
    auto consider = [&](int n, const std::string& name) {
        if (name.empty() || name == "???" || name == "-") return;
        const std::string k = NameKey(name);
        const size_t at = q.empty() ? 0 : k.find(q);
        if (at == 0) starts.push_back({ n, name });
        else if (at != std::string::npos || (!query.empty() && name.find(query) != std::string::npos)) holds.push_back({ n, name });
    };
    if (kind == 0)
    {
        for (const pksm::Move& mv : pksm::VersionTables::availableMoves(v))
            if ((int)(u16)mv) consider((int)(u16)mv, Named(l, [&](pksm::Language x) { return i18n::move(x, mv); }));
    }
    else if (kind == 1)
    {
        for (int n : pksm::VersionTables::availableItems(v))
            if (n > 0) consider(n, Named(l, [&](pksm::Language x) { return i18n::item(x, (u16)n); }));
    }
    else
    {
        // (Places: those of its generation, in the language asked, else English; one of each name.)
        const std::map<u16, std::string>* places = &i18n::rawLocations(l, pk->generation());
        if (places->empty()) places = &i18n::rawLocations(pksm::Language::ENG, pk->generation());
        std::set<std::string> seen;
        for (const auto& p : *places)
            if (seen.insert(p.second).second) consider((int)p.first, p.second);
    }
    auto byName = [](const std::pair<int, std::string>& a, const std::pair<int, std::string>& b) { return a.second < b.second; };
    std::sort(starts.begin(), starts.end(), byName);
    std::sort(holds.begin(), holds.end(), byName);
    starts.insert(starts.end(), holds.begin(), holds.end());
    if (starts.size() > max) starts.resize(max);
    return starts;
}

bool SetMove(Save& save, int box, int slot, int index, int move, std::string& error)
{
    auto pk = EditTarget(save, box, slot, error);
    if (!pk) return false;
    if (index < 0 || index > 3 || move <= 0) { error = "CHOOSE A MOVE"; return false; }
    if (!pksm::VersionTables::availableMoves(EditVersion(save, *pk)).count(pksm::Move{(u16)move})) { error = "THAT MOVE IS NOT IN THIS GAME"; return false; }
    for (int k = 0; k < 4; k++)
        if (k != index && (int)(u16)pk->move((u8)k) == move) { error = "IT ALREADY KNOWS THAT MOVE"; return false; }
    // (An empty place before it: the move goes to the first empty one, as the games keep them.)
    int at = index;
    for (int k = 0; k < index; k++) if (!(int)(u16)pk->move((u8)k)) { at = k; break; }
    pk->move((u8)at, pksm::Move{(u16)move});
    pk->PPUp((u8)at, 0);
    pk->healPP((u8)at);
    EditPut(save, *pk, box, slot);
    return true;
}

bool SetHeldItem(Save& save, int box, int slot, int item, std::string& error)
{
    auto pk = EditTarget(save, box, slot, error);
    if (!pk) return false;
    if (item < 0 || (item > 0 && !pksm::VersionTables::availableItems(EditVersion(save, *pk)).count(item))) { error = "THAT ITEM IS NOT IN THIS GAME"; return false; }
    pk->heldItem((u16)item);
    EditPut(save, *pk, box, slot);
    return true;
}

bool SetLevel(Save& save, int box, int slot, int level, std::string& error)
{
    auto pk = EditTarget(save, box, slot, error);
    if (!pk) return false;
    if (level < 1 || level > 100) { error = "A LEVEL IS 1 TO 100"; return false; }
    pk->level((u8)level);
    EditPut(save, *pk, box, slot);
    return true;
}

bool EditDetail(Save& save, int box, int slot, int what, std::string& error)
{
    auto pk = EditTarget(save, box, slot, error);
    if (!pk) return false;
    if (what == 0) pk->shiny(!pk->shiny());
    else if (what == 1)
    {
        const std::set<pksm::Ball>& balls = pksm::VersionTables::availableBalls(EditVersion(save, *pk));
        if (balls.empty()) { error = "THIS GAME HAS NO BALLS TO CHOOSE"; return false; }
        auto it = balls.upper_bound(pk->ball());
        pk->ball(it == balls.end() ? *balls.begin() : *it);
    }
    else if (what == 2)
    {
        static std::mt19937 rng{ std::random_device{}() };
        const u8 strain = (u8)(1 + rng() % 15);
        pk->pkrsStrain(strain);
        pk->pkrsDays((u8)(strain % 4 + 1));
    }
    else if (what == 3) { pk->pkrsStrain(0); pk->pkrsDays(0); }
    else { error = "THERE IS NO SUCH CHANGE"; return false; }
    EditPut(save, *pk, box, slot);
    return true;
}

bool SetTrainerName(Save& save, int box, int slot, const std::string& name, std::string& error)
{
    auto pk = EditTarget(save, box, slot, error);
    if (!pk) return false;
    size_t letters = 0;
    for (unsigned char ch : name) if ((ch & 0xC0) != 0x80) letters++;
    const size_t most = GenNumber(pk->generation()) <= 5 ? 7 : 12;
    if (letters < 1 || letters > most) { error = most == 7 ? "A NAME IS 1 TO 7 LETTERS" : "A NAME IS 1 TO 12 LETTERS"; return false; }
    pk->otName(name);
    EditPut(save, *pk, box, slot);
    return true;
}

bool SetMetLevel(Save& save, int box, int slot, int level, std::string& error)
{
    auto pk = EditTarget(save, box, slot, error);
    if (!pk) return false;
    if (level < 0 || level > 100) { error = "A MET LEVEL IS 0 TO 100"; return false; }
    pk->metLevel((u8)level);
    EditPut(save, *pk, box, slot);
    return true;
}

bool SetMetPlace(Save& save, int box, int slot, int place, std::string& error)
{
    auto pk = EditTarget(save, box, slot, error);
    if (!pk) return false;
    const auto& places = i18n::rawLocations(pksm::Language::ENG, pk->generation());
    if (place < 0 || !places.count((u16)place)) { error = "THAT PLACE IS NOT IN THIS GAME"; return false; }
    pk->metLocation((u16)place);
    EditPut(save, *pk, box, slot);
    return true;
}

int PlaceByName(const Save& save, int box, int slot, const std::string& name)
{
    auto pk = save.d->At(box, slot);
    if (!pk || name.empty()) return -1;
    const std::string want = NameKey(name);
    for (const auto& x : i18n::rawLocations(pksm::Language::ENG, pk->generation()))
        if (x.first && NameKey(x.second) == want) return (int)x.first;
    return -1;
}

bool SetMetDate(Save& save, int box, int slot, const std::string& text, std::string& error)
{
    auto pk = EditTarget(save, box, slot, error);
    if (!pk) return false;
    if (GenNumber(pk->generation()) <= 3) { error = "THIS GAME KEEPS NO MET DATE"; return false; }
    std::vector<int> v;
    std::string num;
    for (size_t k = 0; k <= text.size(); k++)
    {
        const char ch = k < text.size() ? text[k] : ' ';
        if (ch >= '0' && ch <= '9') { if (num.size() < 5) num += ch; }
        else if (!num.empty()) { v.push_back(atoi(num.c_str())); num.clear(); }
    }
    static const int days[12] = { 31, 29, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    const bool ok = v.size() == 3 && v[0] >= 2000 && v[0] <= 2099 && v[1] >= 1 && v[1] <= 12 && v[2] >= 1 && v[2] <= days[v[1] - 1]
                    && !(v[1] == 2 && v[2] == 29 && v[0] % 4 != 0);
    if (!ok) { error = "A DATE IS A REAL DAY FROM 2000 TO 2099"; return false; }
    pk->metDate(Date{(u8)v[2], (u8)v[1], (u32)v[0]});
    EditPut(save, *pk, box, slot);
    return true;
}

int Gen3Species(int national) { return (int)pksm::SpeciesConverter::nationalToG3(pksm::Species{ (u16)national }); }
std::string LocationName(int gen, int id, const std::string& lang)
{
    const pksm::Generation g = gen == 7 ? pksm::Generation::SEVEN : gen == 6 ? pksm::Generation::SIX : gen == 5 ? pksm::Generation::FIVE : pksm::Generation::FOUR;
    std::string s = i18n::location(LangOf(lang), g, (u16)id);
    if (s.empty()) s = i18n::location(pksm::Language::ENG, g, (u16)id);
    return s;
}
int NationalFromGen3(int gen3) { return gen3 > 0 && gen3 < 440 ? (int)u16(pksm::SpeciesConverter::g3ToNational((u16)gen3)) : 0; }

bool Basics(const Save& save, int box, int slot, int& species, int& form, int& level, int moves[4], int& gen, bool& egg)
{
    auto pk = save.d->At(box, slot);
    if (!pk || !(int)(u16)pk->species()) return false;
    species = (int)(u16)pk->species();
    form = pk->alternativeForm();
    level = pk->level();
    for (int k = 0; k < 4; k++) moves[k] = (int)(u16)pk->move((u8)k);
    gen = GenNumber(pk->generation());
    egg = pk->egg();
    return true;
}

std::string MetDateText(const Save& save, int box, int slot)
{
    auto pk = save.d->At(box, slot);
    if (!pk || GenNumber(pk->generation()) <= 3) return "";
    const Date d = pk->metDate();
    char buf[16];
    snprintf(buf, sizeof buf, "%04u-%02u-%02u", (unsigned)d.year(), (unsigned)d.month(), (unsigned)d.day());
    return buf;
}

bool SetStats(Save& save, int box, int slot, bool evs, const std::vector<int>& values, std::string& error)
{
    auto pk = EditTarget(save, box, slot, error);
    if (!pk) return false;
    std::vector<int> v = values;
    if (v.size() == 1) v.assign(6, values[0]);
    if (v.size() != 6) { error = "TYPE ONE NUMBER OR SIX"; return false; }
    const bool old = GenNumber(pk->generation()) <= 2;
    const int most = evs ? (old ? 65535 : GenNumber(pk->generation()) >= 6 ? 252 : 255) : old ? 15 : 31;
    int total = 0;
    for (int x : v)
    {
        if (x < 0 || x > most)
        {
            error = !evs ? (old ? "EACH NUMBER IS 0 TO 15" : "EACH NUMBER IS 0 TO 31") : most == 65535 ? "EACH NUMBER IS AT MOST 65535" : most == 252 ? "EACH NUMBER IS AT MOST 252" : "EACH NUMBER IS AT MOST 255";
            return false;
        }
        total += x;
    }
    if (evs && !old && total > 510) { error = "THE SIX ADD UP TO AT MOST 510"; return false; }
    for (int k = 0; k < 6; k++)
    {
        if (evs) pk->ev(kStats[k], (u16)v[k]);
        else pk->iv(kStats[k], (u8)v[k]);
    }
    EditPut(save, *pk, box, slot);
    return true;
}

namespace
{
// (Its gender as its species and personality value give it: fixed for one-gender species; from the PID to Gen 5.)
int LegalGender(const pksm::PKX& pk)
{
    const u8 gt = pk.genderType();
    if (gt == 255) return 2;
    if (gt == 254) return 1;
    if (gt == 0) return 0;
    if (GenNumber(pk.generation()) <= 2) return (int)pk.gender(); // (Red to Crystal: from its Attack IV, as PKSM works it out)
    if (GenNumber(pk.generation()) <= 5) return (int)pksm::PKX::genderFromRatio(pk.PID(), gt);
    return -1; // (Gen 6 on: kept apart from the personality value; either is fine)
}
bool LegalBall(const pksm::PKX& pk)
{
    const std::set<pksm::Ball>& balls = pksm::VersionTables::availableBalls(pk.version());
    return balls.empty() || balls.count(pk.ball());
}
}

std::vector<std::string> LegalTableProblems(const pksm::PKX& pk)
{
    std::vector<std::string> out;
    if (pk.egg() || !(int)(u16)pk.species()) return out;
    bool ability = false;
    for (u8 n = 0; n < 3; n++) if (pk.abilities(n) == pk.ability() && (int)pk.ability()) ability = true;
    if (!ability) out.push_back("An ability this Pokémon cannot have");
    const int g = LegalGender(pk);
    if (g >= 0 && (int)pk.gender() != g) out.push_back(pk.genderType() == 0 || pk.genderType() >= 254 ? "A gender this Pokémon cannot have" : "A gender its personality value does not give");
    if (!LegalBall(pk)) out.push_back("A ball its game does not have");
    const auto& places = i18n::rawLocations(pksm::Language::ENG, pk.generation());
    if (!places.empty() && !places.count(pk.metLocation())) out.push_back("A met place its game does not have");
    return out;
}

bool FixLegal(Save& save, int box, int slot, int& fixed, std::string& error)
{
    fixed = 0;
    auto pk = EditTarget(save, box, slot, error);
    if (!pk) return false;
    bool ability = false;
    for (u8 n = 0; n < 3; n++) if (pk->abilities(n) == pk->ability() && (int)pk->ability()) ability = true;
    if (!ability) { pk->setAbility(0); fixed++; }
    const int g = LegalGender(*pk);
    if (g >= 0 && (int)pk->gender() != g)
    {
        const u8 gt = pk->genderType();
        pk->gender((gt == 0 || gt >= 254) ? (pksm::Gender)g : pk->gender()); // (one-gender species: theirs; else a PID that gives the one it shows)
        fixed++;
    }
    if (!LegalBall(*pk)) { pk->ball(pksm::Ball::Poke); fixed++; }
    if (!fixed) { error = "NOTHING HERE CAN BE FIXED FOR YOU"; return false; }
    EditPut(save, *pk, box, slot);
    return true;
}

// (The DS games' random numbers: s * 0x41C64E6D + 0x6073, the top 16 bits used; and a step back.)
static inline u32 RngNext(u32 s) { return s * 0x41C64E6Du + 0x6073u; }
static inline u32 RngPrev(u32 s) { return s * 0xEEB9EB65u + 0x0A3561A1u; }
// (A wild Pokémon's frame, Method J or K: the call before the personality value's two was the nature's, or the high half
// of a personality value thrown away for its nature not being that one, and so on back.)
static bool PidIvFrame(u32 lo, u32 pid, bool hgss, u32* natureSeed = nullptr)
{
    const u32 want = pid % 25;
    u32 t = RngPrev(lo);
    for (int k = 0; k < 400; k++)
    {
        const u32 top = t >> 16, nat = hgss ? top % 25 : top / 0xA3E;
        if (nat == want) { if (natureSeed) *natureSeed = RngPrev(t); return true; } // (the seed before the nature's call)
        const u32 lo2 = RngPrev(t), rejected = (top << 16) | (lo2 >> 16);
        if (rejected % 25 == want) return false; // (that one would have been taken)
        t = RngPrev(lo2);
    }
    return false;
}
bool FixPidIv(Save& save, int box, int slot, bool hgss, int& dropped, std::string& error)
{
    dropped = 0;
    auto pk = EditTarget(save, box, slot, error);
    if (!pk) return false;
    if (pk->generation() != pksm::Generation::FOUR && pk->generation() != pksm::Generation::THREE) { error = "ONLY FOR THE GEN 3 AND GEN 4 GAMES"; return false; }
    if (pk->generation() == pksm::Generation::THREE) hgss = true; // (Ruby to LeafGreen, Method H: the nature drawn is the number % 25, as HeartGold's)
    if (pk->shiny()) { error = "A SHINY ONE IS LEFT AS IT IS"; return false; }
    const u32 pid0 = pk->PID();
    const u32 nature = pid0 % 25, ability = pid0 & 1;
    const u8 gt = pk->genderType();
    const int gender = (int)pk->gender();
    const u32 tsv = (u32)pk->TID() ^ (u32)pk->SID();
    // (The order the game draws them: HP, Attack, Defense; then Speed, Sp. Atk, Sp. Def.)
    static const pksm::Stat order[6] = { pksm::Stat::HP, pksm::Stat::ATK, pksm::Stat::DEF, pksm::Stat::SPD, pksm::Stat::SPATK, pksm::Stat::SPDEF };
    int iv[6];
    for (int i = 0; i < 6; i++) iv[i] = pk->iv(order[i]);
    auto fits = [&](u32 pid) {
        if (pid % 25 != nature || (pid & 1) != ability) return false;
        if (gt > 0 && gt < 254 && (int)((pid & 0xFF) < gt ? 1 : 0) != gender) return false; // (0 male, 1 female)
        return (tsv ^ (pid >> 16) ^ (pid & 0xFFFF)) >= 8;
    };
    // (Already one of the game's: nothing to do.)
    {
        const u32 a = (u32)(iv[0] | iv[1] << 5 | iv[2] << 10), b = (u32)(iv[3] | iv[4] << 5 | iv[5] << 10);
        for (u32 hi = 0; hi < 2; hi++)
            for (u32 low = 0; low < 0x10000; low++)
            {
                const u32 s3 = ((a | hi << 15) << 16) | low;
                if (((RngNext(s3) >> 16) & 0x7FFF) != b) continue;
                const u32 s2 = RngPrev(s3), s1 = RngPrev(s2), pid = ((s2 >> 16) << 16) | (s1 >> 16);
                if (pid == pid0 && PidIvFrame(s1, pid, hgss)) { error = "IT FOLLOWS FROM A SEED ALREADY"; return false; }
            }
    }
    // (Each way of lowering the IVs, 0 to 3 a stat, the smallest loss first.)
    std::vector<std::pair<int, int>> tries; // (loss, code: 2 bits a stat)
    for (int code = 0; code < 4096; code++)
    {
        int loss = 0; bool ok = true;
        for (int i = 0; i < 6; i++) { const int d = code >> (2 * i) & 3; if (iv[i] - d < 0) ok = false; loss += d; }
        if (ok) tries.push_back({ loss, code });
    }
    std::stable_sort(tries.begin(), tries.end());
    for (const auto& tr : tries)
    {
        int v[6];
        for (int i = 0; i < 6; i++) v[i] = iv[i] - (tr.second >> (2 * i) & 3);
        const u32 a = (u32)(v[0] | v[1] << 5 | v[2] << 10), b = (u32)(v[3] | v[4] << 5 | v[5] << 10);
        for (u32 hi = 0; hi < 2; hi++)
            for (u32 low = 0; low < 0x10000; low++)
            {
                const u32 s3 = ((a | hi << 15) << 16) | low;
                if (((RngNext(s3) >> 16) & 0x7FFF) != b) continue;
                const u32 s2 = RngPrev(s3), s1 = RngPrev(s2), pid = ((s2 >> 16) << 16) | (s1 >> 16);
                u32 seed = 0;
                if (!fits(pid) || !PidIvFrame(s1, pid, hgss, &seed)) continue;
                fprintf(stderr, "[hub] pid/iv: %s, seed %08x, pid %08x, ivs %d/%d/%d/%d/%d/%d (lost %d)\n", hgss ? "Method K" : "Method J", seed, pid, v[0], v[1], v[2], v[3], v[4], v[5], tr.first);
                pk->PID(pid);
                for (int i = 0; i < 6; i++) pk->iv(order[i], (u8)v[i]);
                EditPut(save, *pk, box, slot);
                dropped = tr.first;
                return true;
            }
    }
    error = "NO SEED GIVES IT WITH THESE IVS";
    return false;
}

std::string Showdown(const Save& save, int box, int slot)
{
    const MonDetails d = Details(save, box, slot, "en");
    if (!d.ok || d.egg) return "";
    const char* names[6] = { "HP", "Atk", "Def", "SpA", "SpD", "Spe" };
    std::string out = d.nickname.empty() || d.nickname == d.species ? d.species : d.nickname + " (" + d.species + ")";
    if (!d.item.empty()) out += " @ " + d.item;
    out += "\nAbility: " + d.ability + "\nLevel: " + std::to_string(d.level) + "\n";
    if (d.shiny) out += "Shiny: Yes\n";
    std::string evs, ivs;
    for (int i = 0; i < 6; i++)
    {
        if (d.evs[i]) evs += (evs.empty() ? "" : " / ") + std::to_string(d.evs[i]) + " " + names[i];
        if (d.ivs[i] != 31) ivs += (ivs.empty() ? "" : " / ") + std::to_string(d.ivs[i]) + " " + names[i];
    }
    if (!evs.empty()) out += "EVs: " + evs + "\n";
    out += d.nature + " Nature\n";
    if (!ivs.empty()) out += "IVs: " + ivs + "\n";
    for (const std::string& mv : d.moves) if (!mv.empty()) out += "- " + mv + "\n";
    return out;
}

bool SortBox(Save& save, int box, SortBy by, std::string& error)
{
    if (save.d->cfru) { error = "NOT IN ROM HACKS YET"; return false; }
    if (save.ReadOnly()) { error = "THE HUB CANNOT CHANGE THIS GAME'S SAVE YET"; return false; }
    if (box < 0 || box >= save.Boxes()) { error = "CHOOSE A BOX TO SORT"; return false; }
    if (BoxLocked(save, box)) { error = "THAT BOX IS LOCKED"; return false; }
    struct Item { std::unique_ptr<pksm::PKX> pk; int key1, key2, at; };
    std::vector<Item> items;
    for (int i = 0; i < 30; i++)
        if (auto pk = save.d->At(box, i))
        {
            int k1 = 0, k2 = (int)pk->species();
            if (by == SortBy::Dex) { k1 = (int)pk->species(); k2 = pk->alternativeForm(); }
            else if (by == SortBy::Level) k1 = -(int)pk->level();
            else if (by == SortBy::Ivs) { for (pksm::Stat st : kStats) k1 -= pk->iv(st); }
            else if (by == SortBy::Type) k1 = (int)pksm::PersonalSMUSUM::type1((u16)pk->species());
            else k1 = i;
            items.push_back({ std::move(pk), k1, k2, i });
        }
    std::stable_sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.key1 != b.key1 ? a.key1 < b.key1 : a.key2 != b.key2 ? a.key2 < b.key2 : a.at < b.at; });
    bool moved = false;
    for (int i = 0; i < (int)items.size(); i++) moved = moved || items[i].at != i;
    if (!moved) return true;
    for (int i = 0; i < 30; i++) if (save.d->At(box, i)) Take(save, box, i);
    for (int i = 0; i < (int)items.size(); i++)
    {
        if (save.d->bank) Put(save, *items[i].pk, box, i);
        else { save.d->sav->pkm(*items[i].pk, (u8)box, (u8)i, false); save.d->changed = true; }
    }
    return true;
}
// HALL OF FAME, ROAMING POKEMON, THE DAY CARE AND EVENT FLAGS (Ruby to White 2, the official games' saves), where
// PKHeX finds them: SAV3/SAV4/SAV5 and their blocks (PKHeX, kwsch and contributors, GPL-3.0). Each read opens the save
// as everything else here does; a change is backed up, written and read back by Commit, as every edit.
namespace
{
// (Where a Gen 3 save's sectors are in the bytes PKSM-Core holds: its own, kept from the Hub as protected. A pointer to
// that member, taken in a class that derives from it, is how C++ lets it be read; nothing of Sav3 is changed.)
struct Sav3Peek : pksm::Sav3
{
    static std::array<int, 14> pksm::Sav3::*Blocks() { return &Sav3Peek::blockOfs; }
};
enum class G35 { None, RS, E, FRLG, DP, Pt, HGSS, BW, B2W2, XY, ORAS, SM, USUM };
G35 KindOf(pksm::Sav& sv)
{
    if (dynamic_cast<pksm::SavUSUM*>(&sv)) return G35::USUM;
    if (dynamic_cast<pksm::SavSUMO*>(&sv)) return G35::SM;
    if (dynamic_cast<pksm::SavORAS*>(&sv)) return G35::ORAS;
    if (dynamic_cast<pksm::SavXY*>(&sv)) return G35::XY;
    if (dynamic_cast<pksm::SavE*>(&sv)) return G35::E;
    if (dynamic_cast<pksm::SavRS*>(&sv)) return G35::RS;
    if (dynamic_cast<pksm::SavFRLG*>(&sv)) return G35::FRLG;
    if (dynamic_cast<pksm::SavHGSS*>(&sv)) return G35::HGSS;
    if (dynamic_cast<pksm::SavPT*>(&sv)) return G35::Pt;
    if (dynamic_cast<pksm::SavDP*>(&sv)) return G35::DP;
    if (dynamic_cast<pksm::SavB2W2*>(&sv)) return G35::B2W2;
    if (dynamic_cast<pksm::SavBW*>(&sv)) return G35::BW;
    return G35::None;
}
bool Gen3(G35 g) { return g == G35::RS || g == G35::E || g == G35::FRLG; }
bool Gen4(G35 g) { return g == G35::DP || g == G35::Pt || g == G35::HGSS; }
bool Gen6(G35 g) { return g == G35::XY || g == G35::ORAS; }
bool Gen7(G35 g) { return g == G35::SM || g == G35::USUM; }
// (A place in a Gen 3 save's large block, counted as PKHeX counts it, its four sectors' 3968 bytes one after another:
// where it is in the save's bytes. -1: none.)
long G3Large(pksm::Sav& sv, int at)
{
    auto* s3 = dynamic_cast<pksm::Sav3*>(&sv);
    if (!s3 || at < 0 || at >= 4 * 0xF80) return -1;
    const int base = ((*s3).*Sav3Peek::Blocks())[1 + at / 0xF80];
    return base < 0 ? -1 : (long)base + at % 0xF80;
}
// (The general block's start in a Gen 4 save, the newer copy's, as PKSM-Core chose it.)
long G4General(pksm::Sav& sv)
{
    auto* s4 = dynamic_cast<pksm::Sav4*>(&sv);
    return s4 ? s4->getGBO() : -1;
}
// (A save opened for these, if it is one of Ruby to White 2's: not the Bank, not a hack's own layout.)
struct Opened
{
    std::unique_ptr<Save> save;
    pksm::Sav* sv = nullptr;
    G35 kind = G35::None;
    u8* d = nullptr;
    size_t n = 0;
};
Opened OpenFor(const std::string& path, std::string& error)
{
    Opened o;
    o.save = Save::Open(path, error, false);
    if (!o.save || o.save->IsBank() || o.save->d->cfru || !o.save->d->sav) return o;
    o.sv = o.save->d->sav.get();
    o.kind = KindOf(*o.sv);
    o.d = o.sv->rawData().get();
    o.n = o.sv->getLength();
    return o;
}
// THE EVENT FLAGS: where each game keeps them (PKHeX's EventFlag offsets) and how many there are. -1: not a flag of it.
long FlagByte(Opened& o, int number)
{
    if (number < 0) return -1;
    long at = -1;
    switch (o.kind)
    {
    case G35::RS: case G35::E: case G35::FRLG:
        if (number >= (o.kind == G35::E ? 300 : 288) * 8) return -1;
        at = G3Large(*o.sv, (o.kind == G35::RS ? 0x1220 : o.kind == G35::E ? 0x1270 : 0xEE0) + number / 8);
        break;
    case G35::DP: case G35::Pt: case G35::HGSS:
    {
        if (number >= 0xB60) return -1;
        const long g = G4General(*o.sv);
        if (g < 0) return -1;
        at = g + (o.kind == G35::DP ? 0xFDC : o.kind == G35::Pt ? 0xFEC : 0x10C4) + number / 8;
        break;
    }
    case G35::BW: if (number < 0xB60) at = 0x20100 + 0x13E * 2 + number / 8; break;
    case G35::B2W2: if (number < 0xBF8) at = 0x1FF00 + 0x1AF * 2 + number / 8; break;
    // (X to Alpha Sapphire: the event block at 0x14A00, 0x178 work values, then 0xD00 flags; Sun and Moon at 0x1C00,
    // Ultra Sun and Ultra Moon at 0x1E00: 1000 work values, then 4000 or 4960 flags.)
    case G35::XY: case G35::ORAS: if (number < 0xD00) at = 0x14A00 + 0x178 * 2 + number / 8; break;
    case G35::SM: if (number < 4000) at = 0x1C00 + 1000 * 2 + number / 8; break;
    case G35::USUM: if (number < 4960) at = 0x1E00 + 1000 * 2 + number / 8; break;
    default: break;
    }
    return at >= 0 && (size_t)at < o.n ? at : -1;
}
bool FlagOn(Opened& o, int number) { const long at = FlagByte(o, number); return at >= 0 && (o.d[at] >> (number & 7) & 1); }
void FlagSet(Opened& o, int number, bool on)
{
    const long at = FlagByte(o, number);
    if (at < 0) return;
    if (on) o.d[at] = (u8)(o.d[at] | 1 << (number & 7));
    else o.d[at] = (u8)(o.d[at] & ~(1 << (number & 7)));
}
const char* FlagGame(G35 g)
{
    switch (g)
    {
    case G35::RS: return "rs"; case G35::E: return "e"; case G35::FRLG: return "frlg";
    case G35::DP: return "dp"; case G35::Pt: return "pt"; case G35::HGSS: return "hgss";
    case G35::BW: return "bw"; case G35::B2W2: return "b2w2";
    case G35::XY: return "xy"; case G35::ORAS: return "oras"; case G35::SM: return "sm"; case G35::USUM: return "usum";
    default: return nullptr;
    }
}
// THE DAY CARE: where its two Pokémon are, how long each record is, where the experience each has gained since is,
// and where the egg's seed is (PKHeX's DaycareOffset, the slots' layout and DaycareSeed).
struct DayCareAt { long slot[2] = { -1, -1 }, exp[2] = { -1, -1 }, seed = -1; int len = 0, seedBytes = 0, pkLen = 0; };
int DayCarePlaces(Opened& o) { return o.kind == G35::ORAS ? 2 : 1; }
DayCareAt DayCareIn(Opened& o, int place = 0)
{
    DayCareAt c;
    if (place < 0 || place >= DayCarePlaces(o)) return c;
    if (Gen3(o.kind))
    {
        const int off = o.kind == G35::RS ? 0x2F9C : o.kind == G35::E ? 0x3030 : 0x2F80, slotLen = o.kind == G35::RS ? 80 : 80 + 0x3C;
        for (int k = 0; k < 2; k++)
        {
            c.slot[k] = G3Large(*o.sv, off + k * slotLen);
            c.exp[k] = G3Large(*o.sv, o.kind == G35::RS ? off + 2 * 80 + 2 * 0x38 + 4 * k : off + (k + 1) * slotLen - 4);
        }
        c.seed = G3Large(*o.sv, o.kind == G35::RS ? 0x30B4 : o.kind == G35::E ? 0x3148 : 0x3098);
        c.seedBytes = o.kind == G35::E ? 4 : 2;
        c.pkLen = 80;
    }
    else if (Gen4(o.kind))
    {
        const long g = G4General(*o.sv);
        if (g < 0) return c;
        const long off = g + (o.kind == G35::DP ? 0x141C : o.kind == G35::Pt ? 0x1654 : 0x15FC);
        for (int k = 0; k < 2; k++) { c.slot[k] = off + k * 0xEC; c.exp[k] = off + (k + 1) * 0xEC - 4; }
        c.seed = off + 2 * 0xEC;
        c.seedBytes = 4;
        c.pkLen = 136;
    }
    else if (o.kind == G35::BW || o.kind == G35::B2W2)
    {
        const long off = o.kind == G35::BW ? 0x20E00 : 0x20D00;
        for (int k = 0; k < 2; k++) { c.slot[k] = off + k * 0xE4 + 4; c.exp[k] = off + k * 0xE4 + 4 + 0xDC; }
        c.seed = off + 0x1C8; // (Black and White to White 2: the egg's bit; the seed, White 2 only, after it)
        c.seedBytes = 1;
        c.pkLen = 136;
    }
    else if (Gen6(o.kind))
    {
        // (X and Y at 0x1B200; Omega Ruby and Alpha Sapphire two of them from 0x1BC00, 0x1F0 each: two places of 0xF0
        // (whether one is there, the experience gained, the Pokémon), then whether an egg waits and its seed.)
        const long off = o.kind == G35::XY ? 0x1B200 : 0x1BC00 + place * 0x1F0;
        for (int k = 0; k < 2; k++) { c.slot[k] = off + k * 0xF0 + 8; c.exp[k] = off + k * 0xF0 + 4; }
        c.seed = off + 0x1E0;
        c.seedBytes = 1;
        c.pkLen = 0xE8;
    }
    else if (Gen7(o.kind))
    {
        // (Sun and Moon at 0x6B400, Ultra Sun and Ultra Moon at 0x6BA00: two places of 0xE9 (whether one is there, the
        // Pokémon; they gain nothing there), then whether an egg waits and its seed.)
        const long off = o.kind == G35::SM ? 0x6B400 : 0x6BA00;
        for (int k = 0; k < 2; k++) c.slot[k] = off + k * 0xE9 + 1;
        c.seed = off + 0x1D8;
        c.seedBytes = 1;
        c.pkLen = 0xE8;
    }
    for (int k = 0; k < 2; k++)
        if (c.slot[k] < 0 || (!Gen7(o.kind) && c.exp[k] < 0) || (size_t)(c.slot[k] + c.pkLen) > o.n || (size_t)c.exp[k] + 4 > o.n) return DayCareAt();
    if (c.seed < 0 || (size_t)c.seed + 20 > o.n) return DayCareAt();
    return c;
}
std::unique_ptr<pksm::PKX> DayCarePk(Opened& o, const DayCareAt& c, int k)
{
    if (o.kind == G35::BW || o.kind == G35::B2W2) { if (Rd32(o.d + c.slot[k] - 4) != 1) return nullptr; }
    if (Gen6(o.kind)) { if (Rd32(o.d + c.slot[k] - 8) != 1) return nullptr; }
    if (Gen7(o.kind)) { if (!o.d[c.slot[k] - 1]) return nullptr; }
    std::vector<u8> raw(o.d + c.slot[k], o.d + c.slot[k] + c.pkLen);
    if (Rd32(raw.data()) == 0 && Rd32(raw.data() + 4) == 0) return nullptr;
    auto pk = pksm::PKX::getPKM(Gen3(o.kind) ? pksm::Generation::THREE : Gen4(o.kind) ? pksm::Generation::FOUR : Gen6(o.kind) ? pksm::Generation::SIX : Gen7(o.kind) ? pksm::Generation::SEVEN : pksm::Generation::FIVE, raw.data(), raw.size());
    if (!pk || !(int)u16(pk->species())) return nullptr;
    return pk;
}
bool EggWaiting(Opened& o, const DayCareAt& c)
{
    if (Gen3(o.kind)) return FlagOn(o, o.kind == G35::FRLG ? 0x266 : 0x86);
    if (Gen4(o.kind)) return Rd32(o.d + c.seed) != 0;
    return (o.d[c.seed] & 1) != 0;
}
// (Whether two Pokémon can have an egg, as the games decide: neither Undiscovered; Ditto with anything but Ditto;
// otherwise a male and a female that share an Egg Group.)
bool CanBreed(const pksm::PKX& a, const pksm::PKX& b)
{
    const int sa = (int)u16(a.species()), sb = (int)u16(b.species());
    if (sa <= 0 || sb <= 0 || sa >= 808 || sb >= 808 || a.egg() || b.egg()) return false;
    const HubEggInfo &ea = kHubEggInfo[sa], &eb = kHubEggInfo[sb];
    if (ea.group1 == 15 || eb.group1 == 15) return false;
    const bool da = ea.group1 == 13, db = eb.group1 == 13;
    if (da || db) return !(da && db);
    const int ga = (int)u8(a.gender()), gb = (int)u8(b.gender());
    if (ga == 2 || gb == 2 || ga == gb) return false;
    return ea.group1 == eb.group1 || ea.group1 == eb.group2 || ea.group2 == eb.group1 || ea.group2 == eb.group2;
}
}

namespace
{
// (An egg waiting at the Day Care, as the game makes one when it is found: a new seed for it, never 0; Ruby to
// LeafGreen also set the flag the Day Care man checks; Black to White 2 keep a bit for it.)
void EggReady(Opened& o, const DayCareAt& c)
{
    std::mt19937 rng((unsigned)std::random_device{}() ^ (unsigned)time(nullptr));
    u32 seed = 0;
    while (seed == 0 || (c.seedBytes == 2 && (seed & 0xFFFF) == 0)) seed = rng();
    if (Gen3(o.kind))
    {
        if (c.seedBytes == 4) Put32(o.d + c.seed, seed);
        else { o.d[c.seed] = (u8)seed; o.d[c.seed + 1] = (u8)(seed >> 8); }
        FlagSet(o, o.kind == G35::FRLG ? 0x266 : 0x86, true);
    }
    else if (Gen4(o.kind)) Put32(o.d + c.seed, seed);
    else
    {
        o.d[c.seed] |= 1;
        if (o.kind == G35::B2W2 && Rd32(o.d + c.seed + 4) == 0 && Rd32(o.d + c.seed + 8) == 0) { Put32(o.d + c.seed + 4, seed); Put32(o.d + c.seed + 8, rng() | 1); }
        // (X to Alpha Sapphire: an 8-byte seed 8 on; Sun to Ultra Moon: 16 bytes 4 on. A new one where there is none.)
        const long sd = Gen6(o.kind) ? c.seed + 8 : Gen7(o.kind) ? c.seed + 4 : -1;
        const int words = Gen6(o.kind) ? 2 : 4;
        bool none = sd >= 0;
        for (int w = 0; sd >= 0 && w < words; w++) none = none && Rd32(o.d + sd + 4 * w) == 0;
        for (int w = 0; none && w < words; w++) Put32(o.d + sd + 4 * w, w ? (u32)rng() : seed);
    }
}
}

std::vector<HofTeam> HallOfFame(const std::string& savePath)
{
    std::vector<HofTeam> teams;
    std::string err;
    Opened o = OpenFor(savePath, err);
    // (Diamond to SoulSilver: a block of its own after the general and box blocks, in both halves of the save, its
    // footer's count telling the newer; Black to White 2: a block after the save in two copies, a count and checksum
    // after it. Either way: records of 6 Pokémon (species, level, form, PID, IDs, names, and in Black to White 2 their
    // moves), 0x3C each, then the date (year, month, day), then which record is written next and how many times the
    // game was won: 30 records in Diamond to SoulSilver, 15 in Black to White 2, as the saves hold them.)
    const u8* best = nullptr;
    int records = 0, maxSpecies = 0;
    if (Gen4(o.kind))
    {
        const size_t at = o.kind == G35::HGSS ? 0x23000 : 0x20000, len = 0x2AC0;
        u32 bestRev = 0;
        for (size_t half : { (size_t)0, (size_t)0x40000 })
        {
            if (half + at + len > o.n) continue;
            const u8* b = o.d + half + at;
            const u8* f = b + len - 0x10;
            const u32 rev = Rd32(f + 4);
            if (rev == 0xFFFFFFFFu || Rd32(f + 8) + 0x10 != len || Ccitt16(b, len - 2) != Rd16(f + 0xE)) continue;
            if (!best || rev > bestRev) { best = b; bestRev = rev; }
        }
        records = 30; maxSpecies = 493;
    }
    else if (o.kind == G35::BW || o.kind == G35::B2W2)
    {
        const size_t len = 0x155C;
        int bestCount = -1;
        // (Black and White keep it at 0x7C800, White 2 and Black 2 at 0x74000, each with its copy 0x1800 on.)
        const size_t copies[2] = { o.kind == G35::BW ? (size_t)0x7C800 : (size_t)0x74000, o.kind == G35::BW ? (size_t)0x7E000 : (size_t)0x75800 };
        for (size_t at : copies)
        {
            if (at + len + 4 > o.n) continue;
            const u8* b = o.d + at;
            const int count = Rd16(b + len);
            if (Ccitt16(b, len) != Rd16(b + len + 2) || count > 0xFFF0) continue;
            if (count > bestCount) { best = b; bestCount = count; }
        }
        records = 15; maxSpecies = 649;
    }
    else if (Gen6(o.kind))
    {
        // (X and Y at 0x19400, Omega Ruby and Alpha Sapphire at 0x19E00: 16 records, the first clear then the newest,
        // each six of 0x48 (species, level in bits 7 to 13 of the word at 0x14) and a word: kept (bit 31), the date
        // (year from 2000 in bits 14 to 21, month, day).)
        const size_t at = o.kind == G35::XY ? 0x19400 : 0x19E00;
        if (at + 16 * 0x1B4 > o.n) return teams;
        for (int r = 0; r < 16; r++)
        {
            const u8* rec = o.d + at + r * 0x1B4;
            const u32 w = Rd32(rec + 0x1B0);
            if (!(w >> 31)) break;
            HofTeam team;
            for (int m = 0; m < 6; m++)
            {
                const u8* e = rec + m * 0x48;
                const int sp = Rd16(e) & 0x7FF, lv = (int)(Rd32(e + 0x14) >> 7 & 0x7F);
                if (sp > 0 && sp <= 721 && lv > 0 && lv <= 100) team.mons.push_back({ sp, lv });
            }
            const int mo = (int)(w >> 22 & 0xF), d = (int)(w >> 26 & 0x1F);
            if (mo >= 1 && mo <= 12 && d >= 1) { team.year = 2000 + (int)(w >> 14 & 0xFF); team.month = mo; team.day = d; }
            if (!team.mons.empty()) teams.push_back(team);
        }
        return teams;
    }
    if (!best) return teams;
    const u32 next = Rd32(best + records * 0x16C) % records, wins = Rd32(best + records * 0x16C + 4);
    const u32 have = std::min<u32>(wins, records);
    for (u32 i = 0; i < have; i++)
    {
        const u32 r = wins > (u32)records ? (next + i) % records : i;
        const u8* rec = best + r * 0x16C;
        HofTeam team;
        for (int m = 0; m < 6; m++)
        {
            const u8* e = rec + m * 0x3C;
            const int sp = Rd16(e), lv = e[2];
            if (sp > 0 && sp <= maxSpecies && lv > 0 && lv <= 100) team.mons.push_back({ sp, lv });
        }
        const int y = Rd16(rec + 0x168), mo = rec[0x16A], d = rec[0x16B];
        if (mo >= 1 && mo <= 12 && d >= 1 && d <= 31) { team.year = y < 100 ? 2000 + y : y; team.month = mo; team.day = d; }
        if (!team.mons.empty()) teams.push_back(team);
    }
    return teams;
}

std::vector<Roamer> Roamers(const std::string& savePath)
{
    std::vector<Roamer> out;
    std::string err;
    Opened o = OpenFor(savePath, err);
    long at = -1;
    int count = 0;
    // (Diamond to SoulSilver: in the general block, PKHeX's Roamer4: Mesprit, Cresselia and an unused one; Platinum
    // also Moltres, Zapdos, Articuno; HeartGold and SoulSilver Raikou, Entei, Latias, Latios. Black and White, White 2:
    // two in the encounter block, Roamer5 (Tornadus, Thundurus).) Each: species at 0xC, HP, level at 0x10, still
    // roaming at 0x12.
    if (Gen4(o.kind))
    {
        const long g = G4General(*o.sv);
        if (g >= 0) at = g + (o.kind == G35::DP ? 0x73A0 : o.kind == G35::Pt ? 0x7FF4 : 0x68B4);
        count = o.kind == G35::Pt ? 6 : o.kind == G35::DP ? 3 : 4;
    }
    else if (o.kind == G35::BW || o.kind == G35::B2W2) { at = (o.kind == G35::BW ? 0x21B00 : 0x21900) + 4; count = 2; }
    else if (Gen6(o.kind))
    {
        // (X and Y: the legendary bird; Omega Ruby and Alpha Sapphire keep the same in their encounter block, at 0x1C:
        // species (10 bits), level at 4, its state in the top of the byte at 7: 1 roaming, 2 waiting, 3 defeated,
        // 4 caught.)
        const size_t e = (o.kind == G35::XY ? 0x17E00 : 0x18800) + 0x1C;
        if (e + 0x28 > o.n) return out;
        const u8* r = o.d + e;
        const int sp = Rd16(r) & 0x3FF, lv = r[4], st = r[7] >> 4;
        if (sp > 0 && sp <= 721 && lv > 0 && lv <= 100 && st >= 1 && st <= 4) out.push_back({ sp, lv, st <= 2 });
        return out;
    }
    if (at < 0 || (size_t)at + count * 0x14 > o.n) return out;
    for (int k = 0; k < count; k++)
    {
        const u8* r = o.d + at + k * 0x14;
        Roamer x;
        x.species = Rd16(r + 0xC);
        x.level = r[0x10];
        x.active = r[0x12] != 0;
        if (x.species > 0 && x.species <= 649 && x.level > 0 && x.level <= 100) out.push_back(x);
    }
    return out;
}

int DaycarePlaces(const std::string& savePath)
{
    std::string err;
    Opened o = OpenFor(savePath, err);
    return o.kind == G35::None ? 0 : DayCarePlaces(o);
}

Daycare DaycareOf(const std::string& savePath, int place)
{
    Daycare dc;
    std::string err;
    Opened o = OpenFor(savePath, err);
    if (o.kind == G35::None) return dc;
    const DayCareAt c = DayCareIn(o, place);
    if (!c.pkLen) return dc;
    dc.ok = true;
    std::unique_ptr<pksm::PKX> pk[2];
    for (int k = 0; k < 2; k++)
    {
        pk[k] = DayCarePk(o, c, k);
        if (!pk[k]) continue;
        DaycareMon m;
        m.species = (int)u16(pk[k]->species());
        m.level = pk[k]->level();
        m.gender = (int)u8(pk[k]->gender());
        m.nickname = pk[k]->nickname();
        // (Its level now: the experience it has gained in the Day Care added, as the game adds it when it is taken out.)
        auto now = pk[k]->clone();
        now->experience(pk[k]->experience() + (c.exp[k] >= 0 ? Rd32(o.d + c.exp[k]) : 0));
        m.levelNow = std::max(m.level, (int)now->level());
        dc.mons.push_back(m);
    }
    dc.eggWaiting = EggWaiting(o, c);
    dc.canBreed = pk[0] && pk[1] && CanBreed(*pk[0], *pk[1]);
    return dc;
}

bool DaycareEggNow(const std::string& savePath, std::string& error, int place)
{
    Opened o = OpenFor(savePath, error);
    if (!o.save) return false;
    if (o.kind == G35::None || o.save->ReadOnly()) { error = "THE HUB CANNOT CHANGE THIS GAME'S SAVE YET"; return false; }
    const DayCareAt c = DayCareIn(o, place);
    auto a = c.pkLen ? DayCarePk(o, c, 0) : nullptr, b = c.pkLen ? DayCarePk(o, c, 1) : nullptr;
    if (!a || !b || !CanBreed(*a, *b)) { error = "THESE TWO CANNOT HAVE AN EGG TOGETHER"; return false; }
    if (EggWaiting(o, c)) return true;
    EggReady(o, c);
    o.save->d->changed = true;
    return Commit(*o.save, error);
}

std::vector<EventFlag> EventFlags(const std::string& savePath, const std::string& lang)
{
    std::vector<EventFlag> out;
    std::string err;
    Opened o = OpenFor(savePath, err);
    const char* game = FlagGame(o.kind);
    if (!game) return out;
    const char* text = HubEventFlagNames(game, lang.c_str());
    if (!text) text = HubEventFlagNames(game, "en");
    if (!text) return out;
    for (const char* p = text; *p;)
    {
        const char* e = strchr(p, '\n');
        const std::string line(p, e ? (size_t)(e - p) : strlen(p));
        p = e ? e + 1 : p + line.size();
        const size_t t1 = line.find('\t'), t2 = t1 == std::string::npos ? t1 : line.find('\t', t1 + 1);
        if (t2 == std::string::npos || t2 != t1 + 2) continue;
        EventFlag f;
        f.number = atoi(line.c_str());
        f.kind = line[t1 + 1];
        f.name = line.substr(t2 + 1);
        if (FlagByte(o, f.number) < 0) continue;
        f.on = FlagOn(o, f.number);
        out.push_back(f);
    }
    return out;
}

bool SetEventFlag(const std::string& savePath, int number, bool on, std::string& error)
{
    Opened o = OpenFor(savePath, error);
    if (!o.save) return false;
    if (o.kind == G35::None || o.save->ReadOnly()) { error = "THE HUB CANNOT CHANGE THIS GAME'S SAVE YET"; return false; }
    if (FlagByte(o, number) < 0) { error = "NO SUCH FLAG IN THIS GAME"; return false; }
    if (FlagOn(o, number) == on) return true;
    FlagSet(o, number, on);
    o.save->d->changed = true;
    return Commit(*o.save, error);
}

// (A test, SSR_EXTRAS_EGG, on a copy: two Pokemon from the boxes or the party that can have an egg put in the Day Care,
// 1000 experience gained each, then Egg Ready Now; each step read back.)
std::string DaycareSelfTest(const std::string& path)
{
    std::string err;
    {
        Opened o = OpenFor(path, err);
        if (o.kind == G35::None) return "not one of Ruby to White 2's saves";
        const DayCareAt c = DayCareIn(o);
        if (!c.pkLen) return "no Day Care found";
        std::vector<std::unique_ptr<pksm::PKX>> mons;
        for (int i = 0; i < (int)o.sv->partyCount(); i++) { auto pk = o.sv->pkm((u8)i); if (pk && (int)u16(pk->species()) && !pk->egg()) mons.push_back(std::move(pk)); }
        for (int b = 0; b < (int)o.sv->maxBoxes() && mons.size() < 120; b++)
            for (int i = 0; i < 30; i++) { auto pk = o.sv->pkm((u8)b, (u8)i); if (pk && (int)u16(pk->species()) && !pk->egg()) mons.push_back(std::move(pk)); }
        int x = -1, y = -1;
        for (int i = 0; i < (int)mons.size() && x < 0; i++)
            for (int j = i + 1; j < (int)mons.size(); j++) if (CanBreed(*mons[i], *mons[j])) { x = i; y = j; break; }
        // (None of them can have an egg together: the first twice, only to try the save's Day Care and its egg.)
        const bool force = x < 0;
        if (force && mons.empty()) return "no Pokemon to put in the Day Care";
        if (force) { x = 0; y = 0; }
        int k = 0;
        for (int w : { x, y })
        {
            auto e = mons[w]->clone();
            e->encrypt();
            if (e->rawData().size() < (size_t)c.pkLen) return "record too short";
            std::memcpy(o.d + c.slot[k], e->rawData().data(), (size_t)c.pkLen);
            if (c.exp[k] >= 0) Put32(o.d + c.exp[k], 1000);
            if (o.kind == G35::BW || o.kind == G35::B2W2) Put32(o.d + c.slot[k] - 4, 1);
            if (Gen6(o.kind)) Put32(o.d + c.slot[k] - 8, 1);
            if (Gen7(o.kind)) o.d[c.slot[k] - 1] = 1;
            k++;
        }
        if (Gen3(o.kind)) FlagSet(o, o.kind == G35::FRLG ? 0x266 : 0x86, false);
        else if (Gen4(o.kind)) Put32(o.d + c.seed, 0);
        else if (Gen6(o.kind) || Gen7(o.kind)) o.d[c.seed] = 0;
        else o.d[c.seed] = (u8)(o.d[c.seed] & ~1);
        if (force) EggReady(o, c);
        o.save->d->changed = true;
        if (!Commit(*o.save, err)) return "commit: " + err;
        if (force)
        {
            const Daycare f = DaycareOf(path);
            return "the same one twice: mons " + std::to_string(f.mons.size()) + ", egg " + (f.eggWaiting ? "yes" : "no") + ", can breed " + (f.canBreed ? "yes (wrong)" : "no (right)");
        }
    }
    const Daycare a = DaycareOf(path);
    std::string out = "in the Day Care:";
    for (const DaycareMon& m : a.mons) out += " " + std::to_string(m.species) + " Lv " + std::to_string(m.level) + "->" + std::to_string(m.levelNow) + " g" + std::to_string(m.gender);
    out += std::string(", can breed ") + (a.canBreed ? "yes" : "no") + ", egg " + (a.eggWaiting ? "yes" : "no");
    if (!DaycareEggNow(path, err)) return out + ", egg now: " + err;
    const Daycare b = DaycareOf(path);
    return out + ", after Egg Ready Now: egg " + (b.eggWaiting ? "yes" : "no") + ", mons " + std::to_string(b.mons.size());
}
// (A test, SSR_EXTRAS_TEST: each of these on a copy, read back.)
std::string GbSelfTest(const std::string& path, const std::string& other)
{
    std::string err, out;
    auto s = Save::Open(path, err);
    if (!s) return "OPEN FAILED: " + err;
    int total = 0, caught = 0;
    for (int b = 0; b < s->Boxes(); b++) total += (int)s->Box(b).size();
    for (int sp = 1; sp <= s->MaxSpecies(); sp++) caught += s->DexCaught(sp);
    out += "gen " + std::to_string(s->Generation()) + " '" + s->GameName() + "' trainer '" + s->Trainer() + "' boxes " + std::to_string(s->Boxes()) +
           "x" + std::to_string(s->BoxSlots()) + " box1 '" + s->BoxName(0) + "' mons " + std::to_string(total) + " caught " + std::to_string(caught) + "/" + std::to_string(s->MaxSpecies()) + " party";
    for (const Mon& m : Party(*s)) out += " " + std::to_string(m.species) + "/" + std::to_string(m.level) + "(" + m.speciesName + ")";
    int fb = -1, fs = -1;
    for (int b = 0; b < s->Boxes() && fb < 0; b++) { const auto v = s->Box(b); if (!v.empty()) { fb = b; fs = v[0].slot; } }
    bool found = fb >= 0;
    if (!found && Party(*s).size() > 1) { fb = PARTY; fs = 0; found = true; } // (the boxes empty: the party's first)
    if (other.empty() || !found) return out;
    auto o = Save::Open(other, err);
    if (!o) return out + ", other: " + err;
    const Check c = CanMove(*s, fb, fs, *o);
    out += ", to '" + o->GameName() + "': " + (c.verdict == Verdict::Ok ? std::string("OK") : c.reason);
    for (const auto& l : c.losses) out += " [" + l + "]";
    if (c.verdict == Verdict::Ok && getenv("SSR_GB_MOVE"))
    {
        int before = 0, eb = 0, es = 0;
        for (int b = 0; b < o->Boxes(); b++) before += (int)o->Box(b).size();
        o->FirstEmpty(eb, es);
        if (!Move(*s, fb, fs, *o, false, err) || !Commit(*s, *o, err)) return out + ", MOVE FAILED: " + err;
        auto o2 = Save::Open(other, err);
        auto s2 = Save::Open(path, err);
        int after = 0;
        if (o2) for (int b = 0; b < o2->Boxes(); b++) after += (int)o2->Box(b).size();
        int now = 0;
        if (s2) for (int b = 0; b < s2->Boxes(); b++) now += (int)s2->Box(b).size();
        out += ", moved: this save boxes " + std::to_string(total) + "->" + std::to_string(now) + " party " + std::to_string(s2 ? Party(*s2).size() : 0) +
               ", other boxes " + std::to_string(before) + "->" + std::to_string(after);
        if (o2)
            for (const Mon& m : o2->Box(eb)) if (m.slot == es)
                out += " arrived " + std::to_string(m.species) + "/" + std::to_string(m.level) + " '" + m.nickname + "' OT '" + m.trainer + "' at box " + std::to_string(eb + 1) + " slot " + std::to_string(es + 1);
    }
    return out;
}
std::string ExtrasSelfTest(const std::string& path)
{
    std::string out, err;
    const std::vector<EventFlag> flags = EventFlags(path, "en");
    out += "flags " + std::to_string(flags.size());
    if (!flags.empty())
    {
        const EventFlag f = flags.front();
        if (!SetEventFlag(path, f.number, !f.on, err)) return out + ", set: " + err;
        const std::vector<EventFlag> again = EventFlags(path, "en");
        const bool flipped = !again.empty() && again.front().on == !f.on;
        SetEventFlag(path, f.number, f.on, err);
        const std::vector<EventFlag> back = EventFlags(path, "en");
        out += ", first '" + f.name + "' " + (f.on ? "on" : "off") + (flipped ? " flipped" : " NOT FLIPPED") + (!back.empty() && back.front().on == f.on ? " and back" : " NOT BACK");
        int on = 0;
        for (const EventFlag& x : flags) on += x.on;
        out += ", on " + std::to_string(on);
    }
    const Daycare dc = DaycareOf(path);
    out += std::string(", daycare ") + (dc.ok ? "yes" : "no") + " mons " + std::to_string(dc.mons.size());
    for (const DaycareMon& m : dc.mons) out += " [" + std::to_string(m.species) + " Lv " + std::to_string(m.level) + "->" + std::to_string(m.levelNow) + " g" + std::to_string(m.gender) + "]";
    out += std::string(" egg ") + (dc.eggWaiting ? "yes" : "no") + " breed " + (dc.canBreed ? "yes" : "no");
    const std::vector<HofTeam> hof = HallOfFame(path);
    out += ", hof " + std::to_string(hof.size());
    if (!hof.empty())
    {
        out += " latest " + std::to_string(hof.back().year) + "-" + std::to_string(hof.back().month) + "-" + std::to_string(hof.back().day);
        for (const HofMon& m : hof.back().mons) out += " " + std::to_string(m.species) + "/" + std::to_string(m.level);
    }
    const std::vector<Roamer> ro = Roamers(path);
    out += ", roamers " + std::to_string(ro.size());
    for (const Roamer& r : ro) out += " " + std::to_string(r.species) + "/" + std::to_string(r.level) + (r.active ? "a" : "x");
    return out;
}

}

PokemonHub::DexSpecies PokemonHub::DexSpeciesInfo(int n)
{
    DexSpecies d;
    if (n <= 0 || n > 807) return d;
    d.name = SpeciesName(n);
    const u16 sp = (u16)n;
    d.type1 = (int)pksm::PersonalSMUSUM::type1(sp);
    d.type2 = (int)pksm::PersonalSMUSUM::type2(sp);
    d.stats[0] = pksm::PersonalSMUSUM::baseHP(sp);
    d.stats[1] = pksm::PersonalSMUSUM::baseAtk(sp);
    d.stats[2] = pksm::PersonalSMUSUM::baseDef(sp);
    d.stats[3] = pksm::PersonalSMUSUM::baseSpa(sp);
    d.stats[4] = pksm::PersonalSMUSUM::baseSpd(sp);
    d.stats[5] = pksm::PersonalSMUSUM::baseSpe(sp);
    return d;
}
