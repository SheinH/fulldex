// FullDex 3DS emulator: the field tools for X / Y, Omega Ruby / Alpha Sapphire, Sun / Moon and Ultra Sun / Ultra Moon,
// as plain changes to the game's own party and bag in memory while it is paused on its field (no game code called):
// POKEMON CENTER (heal the party), the party's and the moves' order, FORGET, TAKE, the bag's medicine and berries (USE,
// GIVE) and QUICK HATCH. The games' structures are PokeDaisy 1.7.2-beta.1's (Gen6Reader.kt, N3dsBag.kt, N3dsParty.kt,
// GPL-3.0): the live party (six records of 0x1E4 bytes, each a PK6 / PK7's 0xE8 bytes with its 0x1C bytes of party
// stats at +0x158, enciphered alike), its order (the list 0x8C before it) and the bag's pockets.
#pragma once
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <array>
#include <algorithm>
#include "gen6_data.h"

namespace Field3ds
{
typedef bool (*ReadFn)(uint32_t address, void* out, uint32_t n);
typedef bool (*WriteFn)(uint32_t address, const void* in, uint32_t n);

// ---- the games
struct Pocket { uint32_t off, cap; int kind; };
enum { K_ITEMS, K_KEY, K_TM, K_MEDICINE, K_BERRIES, K_OTHER };
struct Config
{
    uint32_t party = 0, bag = 0;
    bool gen7 = false;
    std::vector<Pocket> pockets;
    uint32_t myStatus = 0, nameAt = 0x48; // (the trainer: ID and secret ID at +0, the name, UTF-16, at nameAt)
    uint32_t zone = 0;                   // (the zone the player is in now, a u16)
};
static const uint32_t kStride = 0x1E4, kStatsAt = 0x158, kStored = 0xE8, kFull = 0x104, kList = 0x8C, kListSize = 0x1C, kSlotObject = 0x40;

inline const Config* ConfigFor(uint64_t id)
{
    static const Config xy { 0x08CE1CE8, 0x08C67154, false, { {0x400, 400, K_ITEMS}, {0xA40, 96, K_KEY}, {0xBC0, 106, K_TM}, {0xD68, 64, K_MEDICINE}, {0xE68, 64, K_BERRIES} }, 0x08C79C2C, 0x48, 0x08C6709E };
    static const Config oras { 0x08CF727C, 0x08C6A880, false, xy.pockets, 0x08C7D350, 0x48, 0x08C6A7B2 };
    static const Config sm { 0x34195E10, 0x330D5934, true, { {0x000, 430, K_ITEMS}, {0x6B8, 184, K_KEY}, {0x998, 108, K_TM}, {0xB48, 64, K_MEDICINE}, {0xC48, 72, K_BERRIES}, {0xD68, 30, K_OTHER} }, 0x330D67D0, 0x38, 0x300019AC };
    static const Config usum { 0x33F7FA44, 0x33011934, true, { {0x000, 427, K_ITEMS}, {0x6AC, 198, K_KEY}, {0x9C4, 108, K_TM}, {0xB74, 60, K_MEDICINE}, {0xC64, 67, K_BERRIES}, {0xD70, 35, K_OTHER}, {0xDFC, 11, K_OTHER} }, 0x33012818, 0x38, 0x300019CC };
    switch (id)
    {
    case 0x0004000000055D00ull: case 0x0004000000055E00ull: return &xy;
    case 0x000400000011C400ull: case 0x000400000011C500ull: return &oras;
    case 0x0004000000164800ull: case 0x0004000000175E00ull: return &sm;
    case 0x00040000001B5000ull: case 0x00040000001B5100ull: return &usum;
    default: return nullptr;
    }
}

// ---- a Pokemon's record (PK6 / PK7: the same cipher and shuffle)
typedef std::array<uint8_t, 0x104> Raw;
inline uint16_t U16(const uint8_t* p, int o) { return (uint16_t)(p[o] | (p[o + 1] << 8)); }
inline void Put16(uint8_t* p, int o, int v) { p[o] = (uint8_t)v; p[o + 1] = (uint8_t)(v >> 8); }
inline uint32_t U32(const uint8_t* p, int o) { return (uint32_t)U16(p, o) | ((uint32_t)U16(p, o + 2) << 16); }

static const char* const kOrders[24] = { "ABCD", "ABDC", "ACBD", "ACDB", "ADBC", "ADCB", "BACD", "BADC", "BCAD", "BCDA", "BDAC", "BDCA",
    "CABD", "CADB", "CBAD", "CBDA", "CDAB", "CDBA", "DABC", "DACB", "DBAC", "DBCA", "DCAB", "DCBA" };

// (false when it doesn't add up: an empty slot, or not a record)
inline bool Decrypt(const Raw& in, Raw& out)
{
    const uint32_t ec = U32(in.data(), 0);
    Raw x = in;
    uint32_t seed = ec;
    for (uint32_t i = 8; i < kFull; i += 2)
    {
        if (i == kStored) seed = ec;
        seed = seed * 0x41C64E6Du + 0x6073u;
        Put16(x.data(), i, U16(in.data(), i) ^ (seed >> 16));
    }
    const char* order = kOrders[((ec >> 13) & 31) % 24];
    out = x;
    for (int k = 0; k < 4; k++) memcpy(out.data() + 8 + 56 * (order[k] - 'A'), x.data() + 8 + 56 * k, 56);
    uint16_t sum = 0;
    for (uint32_t j = 8; j < kStored; j += 2) sum = (uint16_t)(sum + U16(out.data(), j));
    return sum == U16(out.data(), 6) && U16(out.data(), 8) != 0;
}
inline Raw Encrypt(const Raw& plain)
{
    Raw p = plain;
    uint16_t sum = 0;
    for (uint32_t j = 8; j < kStored; j += 2) sum = (uint16_t)(sum + U16(p.data(), j));
    Put16(p.data(), 6, sum);
    const uint32_t ec = U32(p.data(), 0);
    const char* order = kOrders[((ec >> 13) & 31) % 24];
    Raw out = p;
    for (int k = 0; k < 4; k++) memcpy(out.data() + 8 + 56 * k, p.data() + 8 + 56 * (order[k] - 'A'), 56);
    uint32_t seed = ec;
    for (uint32_t i = 8; i < kFull; i += 2)
    {
        if (i == kStored) seed = ec;
        seed = seed * 0x41C64E6Du + 0x6073u;
        Put16(out.data(), i, U16(out.data(), i) ^ (seed >> 16));
    }
    return out;
}

// (the decrypted record's places)
enum { O_SPECIES = 0x08, O_HELD = 0x0A, O_FORM = 0x1D, O_NICK = 0x40, O_MOVES = 0x5A, O_PP = 0x62, O_PPUPS = 0x66, O_IV = 0x74,
       O_CYCLES = 0xCA, O_STATUS = 0xE8, O_LEVEL = 0xEC, O_HP = 0xF0, O_MAXHP = 0xF2 };
inline bool IsEgg(const Raw& p) { return (p[0x77] & 0x40) != 0; }
inline int MaxPp(bool gen7, int move, int ups)
{
    if (move <= 0 || move > Gen6Data::kMoves) return 0;
    const int base = gen7 ? Gen6Data::kPp7[move] : Gen6Data::kPp6[move];
    return base + base / 5 * std::min(ups, 3);
}

// ---- names (PKSM-Core's, in FullDex's language; Portuguese reads the English ones, as the games have no Portuguese)
inline std::string& LangCode() { static std::string c = "en"; return c; }
inline std::string NameOf(int which, int id)
{
    const Gen6Data::Lang* l = &Gen6Data::kLangs[0];
    for (const auto& x : Gen6Data::kLangs) if (LangCode().compare(0, 2, x.code) == 0) l = &x;
    const char* t = which == 0 ? l->species : which == 1 ? l->moves : which == 2 ? l->items : which == 3 ? l->natures : l->abilities;
    for (int i = 0; i < id && t; i++) { t = strchr(t, '\n'); if (t) t++; }
    if (!t) return std::string();
    const char* e = strchr(t, '\n');
    return e ? std::string(t, e) : std::string(t);
}
inline std::string Species(int id) { return NameOf(0, id); }
inline std::string Move(int id) { return NameOf(1, id); }
inline std::string Item(int id) { return NameOf(2, id); }
inline std::string Nature(int id) { return NameOf(3, id); }
inline std::string Ability(int id) { return NameOf(4, id); }
// (the record's nickname, UTF-16 to UTF-8; the games' own male / female signs as the usual ones)
inline std::string Nickname(const Raw& p)
{
    std::string s;
    for (int i = 0; i < 12; i++)
    {
        uint32_t c = U16(p.data(), O_NICK + 2 * i);
        if (!c) break;
        if (c == 0xE08E) c = 0x2642; else if (c == 0xE08F) c = 0x2640;
        if (c < 0x80) s += (char)c;
        else if (c < 0x800) { s += (char)(0xC0 | (c >> 6)); s += (char)(0x80 | (c & 0x3F)); }
        else { s += (char)(0xE0 | (c >> 12)); s += (char)(0x80 | ((c >> 6) & 0x3F)); s += (char)(0x80 | (c & 0x3F)); }
    }
    return s;
}

// ---- what an item does (the medicine and berries the field can use: the games' own effects; Sun / Moon's smaller heals)
enum { C_SLEEP = 1, C_POISON = 2, C_BURN = 4, C_FREEZE = 8, C_PARALYSIS = 0x10, C_ALL = 0x1F };
enum { HP_ALL = 1000, HP_HALF = 1001, HP_QUARTER = 1002, PP_ALL = 1000 };
struct Effect { int hp = 0, cures = 0, pp = 0; bool revive = false, everyMove = false, ok = false; };
inline Effect EffectOf(int id, bool gen7)
{
    Effect e; e.ok = true;
    switch (id)
    {
    case 17: e.hp = 20; break;                                   // Potion
    case 18: e.cures = C_POISON; break;                          // Antidote
    case 19: e.cures = C_BURN; break;                            // Burn Heal
    case 20: e.cures = C_FREEZE; break;                          // Ice Heal
    case 21: e.cures = C_SLEEP; break;                           // Awakening
    case 22: e.cures = C_PARALYSIS; break;                       // Paralyze Heal
    case 23: e.hp = HP_ALL; e.cures = C_ALL; break;              // Full Restore
    case 24: e.hp = HP_ALL; break;                               // Max Potion
    case 25: e.hp = gen7 ? 120 : 200; break;                     // Hyper Potion
    case 26: e.hp = gen7 ? 60 : 50; break;                       // Super Potion
    case 27: case 36: case 42: case 54: case 504: case 591: case 708: case 709: e.cures = C_ALL; break; // Full Heal, Heal Powder, the treats
    case 28: e.revive = true; e.hp = HP_HALF; break;             // Revive
    case 29: case 37: e.revive = true; e.hp = HP_ALL; break;     // Max Revive, Revival Herb
    case 30: e.hp = gen7 ? 30 : 50; break;                       // Fresh Water
    case 31: e.hp = gen7 ? 50 : 60; break;                       // Soda Pop
    case 32: e.hp = gen7 ? 70 : 80; break;                       // Lemonade
    case 33: e.hp = 100; break;                                  // Moomoo Milk
    case 34: e.hp = gen7 ? 60 : 50; break;                       // Energy Powder
    case 35: e.hp = gen7 ? 120 : 200; break;                     // Energy Root
    case 38: e.pp = 10; break;                                   // Ether
    case 39: e.pp = PP_ALL; break;                               // Max Ether
    case 40: e.pp = 10; e.everyMove = true; break;               // Elixir
    case 41: e.pp = PP_ALL; e.everyMove = true; break;           // Max Elixir
    case 43: case 134: e.hp = 20; break;                         // Berry Juice, Sweet Heart
    case 149: e.cures = C_PARALYSIS; break;                      // Cheri Berry
    case 150: e.cures = C_SLEEP; break;                          // Chesto Berry
    case 151: e.cures = C_POISON; break;                         // Pecha Berry
    case 152: e.cures = C_BURN; break;                           // Rawst Berry
    case 153: e.cures = C_FREEZE; break;                         // Aspear Berry
    case 154: e.pp = 10; break;                                  // Leppa Berry
    case 155: e.hp = 10; break;                                  // Oran Berry
    case 157: e.cures = C_ALL; break;                            // Lum Berry
    case 158: e.hp = HP_QUARTER; break;                          // Sitrus Berry
    default: e.ok = false;
    }
    return e;
}
inline bool PicksMove(const Effect& e) { return e.ok && e.pp && !e.everyMove; }
// (the party stats' status: 1 paralysis, 2 sleep, 3 freeze, 4 burn, 5 poison)
inline int CureOf(int status) { static const int c[] = { 0, C_PARALYSIS, C_SLEEP, C_FREEZE, C_BURN, C_POISON }; return status >= 0 && status <= 5 ? c[status] : 0; }
// (false: no effect)
inline bool Apply(Raw& p, const Effect& e, int move, bool gen7)
{
    const int hp = U16(p.data(), O_HP), max = U16(p.data(), O_MAXHP);
    auto amount = [&]() { return std::max(1, e.hp == HP_ALL ? max : e.hp == HP_HALF ? max / 2 : e.hp == HP_QUARTER ? max / 4 : e.hp); };
    if (IsEgg(p)) return false;
    if (e.revive)
    {
        if (hp != 0 || max == 0) return false;
        Put16(p.data(), O_HP, std::min(amount(), max));
        memset(p.data() + O_STATUS, 0, 4);
        return true;
    }
    bool changed = false;
    if (e.hp && hp > 0 && hp < max) { Put16(p.data(), O_HP, std::min(hp + amount(), max)); changed = true; }
    if (hp > 0 && (CureOf(p[O_STATUS]) & e.cures)) { memset(p.data() + O_STATUS, 0, 4); changed = true; }
    if (e.pp)
        for (int m = e.everyMove ? 0 : move; m <= (e.everyMove ? 3 : move) && m >= 0 && m < 4; m++)
        {
            const int id = U16(p.data(), O_MOVES + 2 * m);
            const int top = MaxPp(gen7, id, p[O_PPUPS + m]), now = p[O_PP + m];
            if (!id || now >= top) continue;
            p[O_PP + m] = (uint8_t)(e.pp == PP_ALL ? top : std::min(now + e.pp, top));
            changed = true;
        }
    return changed;
}
// (where a held item goes back to; mail and what changes a form are the game's to move)
inline int PocketOf(int id)
{
    if ((id >= 149 && id <= 212) || (id >= 686 && id <= 688)) return K_BERRIES;
    if ((id >= 17 && id <= 54) || id == 134 || id == 504 || id == 591 || id == 708 || id == 709) return K_MEDICINE;
    return K_ITEMS;
}
inline bool CanHold(int id)
{
    // (the Z-Crystals: their own pocket, the game's to move)
    if ((id >= 776 && id <= 794) || (id >= 798 && id <= 836) || (id >= 921 && id <= 932) || id == 947) return false;
    if (id <= 0 || (id >= 137 && id <= 148) || (id >= 116 && id <= 119) || (id >= 298 && id <= 313) || (id >= 904 && id <= 920) || id == 112 || id == 644) return false;
    return true;
}

// ---- the game's party and bag, read at once
struct State
{
    const Config* c = nullptr;
    std::vector<uint8_t> party, bag; // (the party's six records; the bag from its first pocket to the end of the last)
    uint32_t bagFrom = 0;
    std::vector<int> order;          // (the record each place in the party holds)
    Raw raw(int slot) const
    {
        Raw r{};
        const uint32_t at = (uint32_t)order[slot] * kStride;
        memcpy(r.data(), party.data() + at, kStored);
        memcpy(r.data() + kStored, party.data() + at + kStatsAt, kFull - kStored);
        return r;
    }
    bool mon(int slot, Raw& out) const { return slot >= 0 && slot < (int)order.size() && Decrypt(raw(slot), out); }
};
inline bool Read(const Config* c, ReadFn read, State& s)
{
    if (!c || !read) return false;
    s = State(); s.c = c;
    s.party.resize(kStride * 6);
    if (!read(c->party, s.party.data(), (uint32_t)s.party.size())) return false;
    uint32_t lo = 0xFFFFFFFF, hi = 0;
    for (const Pocket& p : c->pockets) { lo = std::min(lo, p.off); hi = std::max(hi, p.off + p.cap * 4); }
    s.bagFrom = lo;
    s.bag.resize(hi - lo);
    if (!read(c->bag + lo, s.bag.data(), (uint32_t)s.bag.size())) return false;
    // (the party's order: a list of the places' objects, 0x40 before each record; every record in its place when it doesn't read)
    uint8_t list[kListSize];
    std::vector<int> all = { 0, 1, 2, 3, 4, 5 };
    if (read(c->party - kList, list, kListSize))
    {
        std::vector<int> o;
        for (int i = 0; i < 6; i++)
        {
            const int64_t off = (int64_t)U32(list, 4 * i) - (int64_t)(c->party - kSlotObject);
            if (off < 0 || off % kStride || off / kStride >= 6) { o.clear(); break; }
            o.push_back((int)(off / kStride));
        }
        std::vector<int> sorted = o; std::sort(sorted.begin(), sorted.end());
        if (o.size() == 6 && std::unique(sorted.begin(), sorted.end()) == sorted.end())
        {
            const int count = list[0x18];
            if (count >= 1 && count <= 6) o.resize(count);
            all = o;
        }
    }
    // (a place with no Pokemon in it is left out)
    for (int i : all)
    {
        Raw r{}, p{};
        memcpy(r.data(), s.party.data() + i * kStride, kStored);
        memcpy(r.data() + kStored, s.party.data() + i * kStride + kStatsAt, kFull - kStored);
        if (Decrypt(r, p)) s.order.push_back(i);
    }
    return !s.order.empty();
}

// ---- changes: the bytes to write, written and read back
struct Write { uint32_t at; std::vector<uint8_t> bytes; };
inline void MonWrites(const State& s, int slot, const Raw& plain, std::vector<Write>& out)
{
    const Raw e = Encrypt(plain);
    const uint32_t at = s.c->party + (uint32_t)s.order[slot] * kStride;
    out.push_back({ at, std::vector<uint8_t>(e.begin(), e.begin() + kStored) });
    out.push_back({ at + kStatsAt, std::vector<uint8_t>(e.begin() + kStored, e.end()) });
}
inline bool Commit(WriteFn write, ReadFn read, const std::vector<Write>& w)
{
    if (!write || w.empty()) return false;
    std::vector<std::vector<uint8_t>> before;
    for (const Write& x : w)
    {
        std::vector<uint8_t> b(x.bytes.size());
        if (!read(x.at, b.data(), (uint32_t)b.size())) return false;
        before.push_back(b);
    }
    bool ok = true;
    for (const Write& x : w) ok = write(x.at, x.bytes.data(), (uint32_t)x.bytes.size()) && ok;
    for (const Write& x : w)
    {
        std::vector<uint8_t> b(x.bytes.size());
        if (!read(x.at, b.data(), (uint32_t)b.size()) || b != x.bytes) ok = false;
    }
    // (put back whole if any of it didn't take)
    if (!ok) for (size_t i = 0; i < w.size(); i++) write(w[i].at, before[i].data(), (uint32_t)before[i].size());
    return ok;
}

// ---- the bag
struct Bag
{
    const State& s;
    std::vector<uint8_t> b;
    explicit Bag(const State& st) : s(st), b(st.bag) {}
    uint32_t at(const Pocket& p, uint32_t i) const { return p.off - s.bagFrom + 4 * i; }
    uint32_t word(const Pocket& p, uint32_t i) const { return U32(b.data(), at(p, i)); }
    void put(const Pocket& p, uint32_t i, uint32_t v) { const uint32_t o = at(p, i); b[o] = (uint8_t)v; b[o + 1] = (uint8_t)(v >> 8); b[o + 2] = (uint8_t)(v >> 16); b[o + 3] = (uint8_t)(v >> 24); }
    int id(uint32_t v) const { return s.c->gen7 ? (int)(v & 0x3FF) : (int)(v & 0xFFFF); }
    int count(uint32_t v) const { return s.c->gen7 ? (int)((v >> 10) & 0x3FF) : (int)(v >> 16); }
    uint32_t with(uint32_t v, int n) const { return s.c->gen7 ? ((v & ~(0x3FFu << 10)) | ((uint32_t)n << 10)) : ((v & 0xFFFF) | ((uint32_t)n << 16)); }
    uint32_t used(const Pocket& p) const { for (uint32_t i = 0; i < p.cap; i++) if (!id(word(p, i))) return i; return p.cap; }
    bool find(int item, const Pocket*& pp, uint32_t& ii) const
    {
        for (const Pocket& p : s.c->pockets) for (uint32_t i = 0, n = used(p); i < n; i++) if (id(word(p, i)) == item) { pp = &p; ii = i; return true; }
        return false;
    }
    int has(int item) const { const Pocket* p; uint32_t i; return find(item, p, i) ? count(word(*p, i)) : 0; }
    bool take(int item)
    {
        const Pocket* p; uint32_t i;
        if (!find(item, p, i)) return false;
        const uint32_t v = word(*p, i);
        const int left = count(v) - 1;
        if (left < 0) return false;
        // (X / Y and Omega Ruby / Alpha Sapphire drop the entry with its last one; Sun / Moon's own bag leaves it at 0)
        if (left > 0 || s.c->gen7) put(*p, i, with(v, left));
        else { const uint32_t n = used(*p); for (uint32_t k = i; k < n; k++) put(*p, k, k + 1 < n ? word(*p, k + 1) : 0); }
        return true;
    }
    bool add(int item, int kind)
    {
        const Pocket* p; uint32_t i;
        if (find(item, p, i)) { const uint32_t v = word(*p, i); if (count(v) >= 999) return false; put(*p, i, with(v, count(v) + 1)); return true; }
        for (const Pocket& q : s.c->pockets)
            if (q.kind == kind) { const uint32_t n = used(q); if (n >= q.cap) return false; put(q, n, with((uint32_t)item, 1)); return true; }
        return false;
    }
    void writes(std::vector<Write>& out) const
    {
        for (const Pocket& p : s.c->pockets)
        {
            int first = -1, last = -1;
            for (uint32_t i = 0; i < p.cap; i++) if (memcmp(b.data() + at(p, i), s.bag.data() + at(p, i), 4)) { if (first < 0) first = (int)i; last = (int)i; }
            if (first < 0) continue;
            const uint32_t from = at(p, first), to = at(p, last + 1);
            out.push_back({ s.c->bag + s.bagFrom + from, std::vector<uint8_t>(b.begin() + from, b.begin() + to) });
        }
    }
    // (the items of a pocket kind, in the bag's order, with how many)
    std::vector<std::pair<int, int>> list(int kind) const
    {
        std::vector<std::pair<int, int>> out;
        for (const Pocket& p : s.c->pockets)
            if (p.kind == kind)
                for (uint32_t i = 0, n = used(p); i < n; i++) { const uint32_t v = word(p, i); if (count(v) > 0) out.push_back({ id(v), count(v) }); }
        return out;
    }
};

// ---- the jobs: each answers with a word for the note (FullDex's) and the writes
enum Result { R_OK, R_FAILED, R_CHANGED, R_NO_EFFECT, R_NONE_LEFT, R_BAG_FULL, R_EGG, R_LAST_MOVE, R_NOT_EGG, R_EGG_AHEAD, R_TRADED };

inline Result Heal(const State& s, std::vector<Write>& w)
{
    bool any = false;
    for (int slot = 0; slot < (int)s.order.size(); slot++)
    {
        Raw p;
        if (!s.mon(slot, p)) return R_FAILED;
        if (IsEgg(p)) continue;
        Put16(p.data(), O_HP, U16(p.data(), O_MAXHP));
        memset(p.data() + O_STATUS, 0, 4);
        for (int m = 0; m < 4; m++) { const int id = U16(p.data(), O_MOVES + 2 * m); if (id) p[O_PP + m] = (uint8_t)MaxPp(s.c->gen7, id, p[O_PPUPS + m]); }
        MonWrites(s, slot, p, w);
        any = true;
    }
    return any ? R_OK : R_FAILED;
}
// (QUICK HATCH: the Egg's cycles to 0, so the game hatches it on the player's next step, with its own scene. An Egg
// ahead of it already at 0 would hatch in its place.)
inline Result Hatch(const State& s, int slot, std::vector<Write>& w)
{
    Raw p;
    if (!s.mon(slot, p)) return R_CHANGED;
    if (!IsEgg(p)) return R_NOT_EGG;
    for (int i = 0; i < slot; i++) { Raw q; if (s.mon(i, q) && IsEgg(q) && q[O_CYCLES] == 0) return R_EGG_AHEAD; }
    p[O_CYCLES] = 0;
    MonWrites(s, slot, p, w);
    return R_OK;
}
inline int FirstEgg(const State& s) { for (int i = 0; i < (int)s.order.size(); i++) { Raw p; if (s.mon(i, p) && IsEgg(p)) return i; } return -1; }
// (two places trade what's in their records' blocks, never the bytes between them)
inline Result Swap(const State& s, int a, int b, std::vector<Write>& w)
{
    Raw pa, pb;
    if (a == b || !s.mon(a, pa) || !s.mon(b, pb)) return R_FAILED;
    MonWrites(s, a, pb, w);
    MonWrites(s, b, pa, w);
    return R_OK;
}
inline Result MoveOrder(const State& s, int slot, int from, int to, std::vector<Write>& w)
{
    Raw p;
    if (!s.mon(slot, p) || IsEgg(p) || from < 0 || from > 3 || to < 0 || to > 3 || from == to) return R_FAILED;
    if (!U16(p.data(), O_MOVES + 2 * from) || !U16(p.data(), O_MOVES + 2 * to)) return R_FAILED;
    Raw q = p;
    for (int k : { O_PP, O_PPUPS }) std::swap(q[k + from], q[k + to]);
    Put16(q.data(), O_MOVES + 2 * from, U16(p.data(), O_MOVES + 2 * to));
    Put16(q.data(), O_MOVES + 2 * to, U16(p.data(), O_MOVES + 2 * from));
    MonWrites(s, slot, q, w);
    return R_OK;
}
inline Result Forget(const State& s, int slot, int index, std::vector<Write>& w)
{
    Raw p;
    if (!s.mon(slot, p)) return R_CHANGED;
    if (IsEgg(p)) return R_EGG;
    int known = 0;
    for (int m = 0; m < 4; m++) known += U16(p.data(), O_MOVES + 2 * m) != 0;
    if (index < 0 || index > 3 || !U16(p.data(), O_MOVES + 2 * index)) return R_FAILED;
    if (known <= 1) return R_LAST_MOVE;
    Raw q = p;
    for (int i = index; i < 4; i++)
    {
        Put16(q.data(), O_MOVES + 2 * i, i < 3 ? U16(p.data(), O_MOVES + 2 * (i + 1)) : 0);
        q[O_PP + i] = i < 3 ? p[O_PP + i + 1] : 0;
        q[O_PPUPS + i] = i < 3 ? p[O_PPUPS + i + 1] : 0;
    }
    MonWrites(s, slot, q, w);
    return R_OK;
}
inline Result Use(const State& s, int item, int slot, int move, std::vector<Write>& w)
{
    const Effect e = EffectOf(item, s.c->gen7);
    Raw p;
    if (!e.ok) return R_FAILED;
    if (!s.mon(slot, p)) return R_CHANGED;
    if (IsEgg(p)) return R_EGG;
    if (!Apply(p, e, move, s.c->gen7)) return R_NO_EFFECT;
    Bag bag(s);
    if (!bag.take(item)) return R_NONE_LEFT;
    bag.writes(w);
    MonWrites(s, slot, p, w);
    return R_OK;
}
inline Result Give(const State& s, int item, int slot, std::vector<Write>& w)
{
    Raw p;
    if (!CanHold(item)) return R_FAILED;
    if (!s.mon(slot, p)) return R_CHANGED;
    if (IsEgg(p)) return R_EGG;
    const int held = U16(p.data(), O_HELD);
    if (held == item || (held && !CanHold(held))) return R_NO_EFFECT;
    Bag bag(s);
    if (!bag.take(item)) return R_NONE_LEFT;
    if (held && !bag.add(held, PocketOf(held))) return R_BAG_FULL;
    Put16(p.data(), O_HELD, item);
    bag.writes(w);
    MonWrites(s, slot, p, w);
    return R_OK;
}
inline Result Take(const State& s, int slot, std::vector<Write>& w)
{
    Raw p;
    if (!s.mon(slot, p)) return R_CHANGED;
    const int held = U16(p.data(), O_HELD);
    if (!held || !CanHold(held)) return R_NO_EFFECT;
    Bag bag(s);
    if (!bag.add(held, PocketOf(held))) return R_BAG_FULL;
    Put16(p.data(), O_HELD, 0);
    MonWrites(s, slot, p, w);
    bag.writes(w);
    return R_OK;
}
// (a move into the first empty place, or over [over]; never over an HM's ([keeps]). [keepPp]: a TM gives no more PP than
// the move it replaces had left, the games' own rule; RELEARN gives full PP.)
template <class Keeps> inline Result Teach(const State& s, int slot, int move, int over, bool keepPp, Keeps keeps, std::vector<Write>& w)
{
    Raw p;
    if (!s.mon(slot, p)) return R_CHANGED;
    if (IsEgg(p)) return R_EGG;
    int now[4], into = -1;
    for (int k = 0; k < 4; k++) { now[k] = U16(p.data(), O_MOVES + 2 * k); if (now[k] == move) return R_NO_EFFECT; }
    for (int k = 0; k < 4 && into < 0; k++) if (!now[k]) into = k;
    if (into < 0) into = over;
    if (into < 0 || into > 3 || (now[into] && keeps(now[into]))) return R_FAILED;
    const int base = MaxPp(s.c->gen7, move, 0);
    if (!base) return R_FAILED;
    Put16(p.data(), O_MOVES + 2 * into, move);
    // (full PP, as the games since X and Y give a move taught over another; keeping the old move's PP was Black and White's rule)
    (void)keepPp;
    p[O_PP + into] = (uint8_t)base;
    p[O_PPUPS + into] = 0;
    MonWrites(s, slot, p, w);
    return R_OK;
}
inline int Known(const Raw& p) { int n = 0; for (int k = 0; k < 4; k++) n += U16(p.data(), O_MOVES + 2 * k) != 0; return n; }

// ---- NICKNAME, by the Name Rater's rules: not an Egg, and only one whose first trainer is the player (the same ID,
// secret ID and name). Twelve characters, six for a Japanese, Korean or Chinese Pokemon; its species' own name in its
// language takes the "nicknamed" mark off.
inline std::vector<uint16_t> Utf16(const std::string& u)
{
    std::vector<uint16_t> out;
    for (size_t i = 0; i < u.size();)
    {
        uint32_t c = (unsigned char)u[i];
        int n = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
        if (n == 2) c = ((c & 0x1F) << 6) | (u[i + 1] & 0x3F);
        else if (n == 3) c = ((c & 0x0F) << 12) | ((u[i + 1] & 0x3F) << 6) | (u[i + 2] & 0x3F);
        else if (n == 4) c = '?';
        i += n;
        if (c == 0x2642) c = 0xE08E; else if (c == 0x2640) c = 0xE08F; else if (c == '\'') c = 0x2019;
        out.push_back((uint16_t)c);
    }
    return out;
}
inline int NameMax(const Raw& p) { const int l = p[0xE3]; return l == 1 || l == 8 || l == 9 || l == 10 ? 6 : 12; }
// (the species' name in the record's own language: 1 Japanese, 2 English, 3 French, 4 Italian, 5 German, 7 Spanish, 8 Korean, 9 / 10 Chinese)
inline std::string SpeciesIn(int language, int id)
{
    static const char* codes[] = { "en", "ja", "en", "fr", "it", "de", "en", "es", "ko", "zh", "zh" };
    const std::string keep = LangCode();
    LangCode() = language >= 0 && language <= 10 ? codes[language] : "en";
    const std::string n = Species(id);
    LangCode() = keep;
    return n;
}
inline bool Traded(const State& s, ReadFn read, const Raw& p)
{
    uint8_t me[0x60] = {};
    if (!read || !s.c->myStatus || !read(s.c->myStatus, me, sizeof me)) return true;
    if (U32(p.data(), 0x0C) != U32(me, 0)) return true;
    for (int i = 0; i < 12; i++)
    {
        const uint16_t a = U16(p.data(), 0xB0 + 2 * i), b = U16(me, (int)s.c->nameAt + 2 * i);
        if (a != b) return true;
        if (!a) break;
    }
    return false;
}
inline Result SetNickname(const State& s, ReadFn read, int slot, const std::string& name, std::vector<Write>& w)
{
    Raw p;
    if (!s.mon(slot, p)) return R_CHANGED;
    if (IsEgg(p)) return R_EGG;
    if (Traded(s, read, p)) return R_TRADED;
    const std::vector<uint16_t> u = Utf16(name);
    if (u.empty() || (int)u.size() > NameMax(p)) return R_FAILED;
    for (int i = 0; i < 13; i++) Put16(p.data(), O_NICK + 2 * i, i < (int)u.size() ? u[i] : 0);
    const bool own = name == SpeciesIn(p[0xE3], U16(p.data(), O_SPECIES));
    p[O_IV + 3] = (uint8_t)((p[O_IV + 3] & 0x7F) | (own ? 0 : 0x80));
    MonWrites(s, slot, p, w);
    return R_OK;
}

inline const char* Words(Result r)
{
    switch (r)
    {
    case R_OK: return "DONE";
    case R_CHANGED: return "THE PARTY CHANGED";
    case R_NO_EFFECT: return "IT WON'T HAVE ANY EFFECT";
    case R_NONE_LEFT: return "NONE LEFT IN THE BAG";
    case R_BAG_FULL: return "THE BAG IS FULL";
    case R_EGG: return "NOT ON AN EGG";
    case R_LAST_MOVE: return "IT CAN'T FORGET ITS LAST MOVE";
    case R_NOT_EGG: return "THAT ISN'T AN EGG THAT CAN HATCH";
    case R_EGG_AHEAD: return "AN EGG HIGHER IN THE PARTY HATCHES FIRST";
    case R_TRADED: return "ONLY ITS FIRST TRAINER CAN NAME IT";
    default: return "COULD NOT CHANGE THE GAME";
    }
}
} // namespace Field3ds
