// FullDex 3DS Emulator: what makes it FullDex. The glass pause menu (the DS games' Menu, through the
// GBA player's plain-words interface, gba_glass.h), FullDex's screens (one screen with the touch screen
// over it, large and small, stacked, side by side), the touch cursor on the stick, the settings FullDex
// shares (FPS COUNTER, SMOOTH SCALING, VOLUME, FAST FORWARD SPEED, AUTO SAVE STATE), save states with
// their pictures, the game's cheats from FullDex's 3DS program, and the auto save state.
// Included once, by main.cpp, after its own globals.
#pragma once
#include <filesystem>
#include <algorithm>
#include <cmath>
#include <map>
#include "gba_glass.h"
#include "overlay.h"
#include "field3ds.h"
#include "cart3ds.h"
#include "challenge3ds.h"
#include "companion_types.h"

namespace Emu3dsLang { void Set(const std::string& code); } // (glass_impl.cpp: FullDex's words in its language)

namespace Fd
{
// ---- settings
enum { L_MERGED, L_LARGE, L_STACKED, L_SIDE };
struct Settings
{
    int layout = L_MERGED;   // SCREEN LAYOUT
    bool swap = false;       // SWAP SCREENS: the touch screen big
    int small = 1;           // SMALL SCREEN SIZE: 0, 1, 2 (25%, 33%, 40% of the big one's width)
    int res = 3;             // 3D RESOLUTION: 1x to 6x
    bool smooth = true;      // SMOOTH SCALING (FullDex's)
    bool fps = false;        // FPS COUNTER (FullDex's)
    bool fullscreen = false; // BORDERLESS FULLSCREEN
    int volume = 100;        // VOLUME, 0 to 100 (FullDex's)
    int fastSpeed = 4;       // FAST FORWARD SPEED, 2 to 8 (FullDex's)
    bool autoState = true;   // AUTO SAVE STATE (FullDex's): saved on quitting, played on from at the next start
    bool freeCam = true;     // FREE CAMERA: the right stick turns the camera (else it is the C-stick)
    bool battleButtons = true; // BATTLE BUTTONS (FullDex's battle_buttons; its CORNER is off): the menus' own buttons in a battle
    bool navInSearch = true; // SHOW DEXNAV SEARCH (the built games' nav_in_search): Omega Ruby and Alpha Sapphire, a DexNav search
                             // brings the touch screen's panel up by itself on the one screen (off: only on a click of the left stick)
    bool menuLayouts = true; // MENU LAYOUTS (the built games' menu_layouts): one screen, the game's menus cut out and laid out, the touch
                             // screen left out while walking and the PlayNav brought up by a click of the left stick; off: the touch screen in the corner
    std::string battleStyle = "strip"; // (FullDex's value for the DS games, kept when turned on again)
    bool wide = true;        // WIDESCREEN WORLD (FullDex's wide): one screen, the 3D world drawn out to the window's sides
    int aspect = 0;          // ASPECT RATIO (FullDex's aspect): 0 the window's own, else 16:9, 16:10, 3:2, 4:3
    int battleZoom = 0;      // BATTLE ZOOM (FullDex's battle_zoom): 0 off, 1 1.25x, 2 1.5x
};
inline Settings& S() { static Settings s; return s; }
inline std::string& OwnCfg() { static std::string p; return p; }   // (3ds/emulator-data/emulator.cfg)
inline std::string& FullDexCfg() { static std::string p; return p; } // (FullDex's settings.cfg: the shared ones)

inline std::map<std::string, std::string> ReadCfg(const std::string& path)
{
    std::map<std::string, std::string> m;
    if (path.empty()) return m;
    std::ifstream f(fs::u8path(path));
    std::string l;
    while (std::getline(f, l))
    {
        if (!l.empty() && l.back() == '\r') l.pop_back();
        const size_t eq = l.find('=');
        if (eq != std::string::npos) m[l.substr(0, eq)] = l.substr(eq + 1);
    }
    return m;
}
// One line changed in a key=value file, the others kept as they are.
inline void SetCfg(const std::string& path, const std::string& key, const std::string& value)
{
    if (path.empty()) return;
    std::vector<std::string> lines;
    {
        std::ifstream f(fs::u8path(path));
        std::string l;
        while (std::getline(f, l)) { if (!l.empty() && l.back() == '\r') l.pop_back(); lines.push_back(l); }
    }
    bool done = false;
    for (std::string& l : lines) if (!l.compare(0, key.size() + 1, key + "=")) { l = key + "=" + value; done = true; }
    if (!done) lines.push_back(key + "=" + value);
    std::ofstream o(fs::u8path(path), std::ios::trunc);
    for (const std::string& l : lines) o << l << "\n";
}
inline void LoadSettings()
{
    Settings& s = S();
    const auto own = ReadCfg(OwnCfg()), fd = ReadCfg(FullDexCfg());
    auto num = [](const std::map<std::string, std::string>& m, const char* k, int d) { auto it = m.find(k); return it == m.end() || it->second.empty() ? d : atoi(it->second.c_str()); };
    s.layout = std::clamp(num(own, "layout", L_MERGED), 0, 3);
    s.swap = num(own, "swap", 0) != 0;
    s.small = std::clamp(num(own, "small", 1), 0, 2);
    s.res = std::clamp(num(own, "res", 3), 1, 6);
    s.freeCam = num(own, "free_camera", 1) != 0;
    s.menuLayouts = num(own, "menu_layouts", 1) != 0;
    s.navInSearch = num(own, "nav_in_search", 1) != 0;
    s.fullscreen = num(own, "fullscreen", 0) != 0;
    // (FullDex's own, as the DS, GBA and 3DS games share them)
    s.fps = num(fd, "show_fps", 0) == 1;
    s.smooth = num(fd, "smooth", 1) == 1;
    s.volume = std::clamp(num(fd, "volume", 100) / 10 * 10, 0, 100);
    s.fastSpeed = std::clamp(num(fd, "fast_speed", 4), 2, 8);
    s.autoState = num(fd, "auto_state", 1) != 0;
    s.wide = num(fd, "wide", 1) != 0;
    s.battleZoom = std::clamp(num(fd, "battle_zoom", 0), 0, 2);
    {
        auto it = fd.find("aspect");
        const std::string a = it == fd.end() ? "auto" : it->second;
        s.aspect = a == "16:9" ? 1 : a == "16:10" ? 2 : a == "3:2" ? 3 : a == "4:3" ? 4 : 0;
    }
    {
        auto it = fd.find("battle_buttons");
        const std::string v = it == fd.end() || it->second.empty() ? "strip" : it->second;
        s.battleButtons = v != "corner";
        if (v != "corner") s.battleStyle = v;
    }
}
inline void SaveSettings()
{
    const Settings& s = S();
    SetCfg(OwnCfg(), "layout", std::to_string(s.layout));
    SetCfg(OwnCfg(), "swap", s.swap ? "1" : "0");
    SetCfg(OwnCfg(), "small", std::to_string(s.small));
    SetCfg(OwnCfg(), "res", std::to_string(s.res));
    SetCfg(OwnCfg(), "free_camera", s.freeCam ? "1" : "0");
    SetCfg(OwnCfg(), "menu_layouts", s.menuLayouts ? "1" : "0");
    SetCfg(OwnCfg(), "nav_in_search", s.navInSearch ? "1" : "0");
    SetCfg(OwnCfg(), "fullscreen", s.fullscreen ? "1" : "0");
    SetCfg(FullDexCfg(), "show_fps", s.fps ? "1" : "0");
    SetCfg(FullDexCfg(), "smooth", s.smooth ? "1" : "0");
    SetCfg(FullDexCfg(), "volume", std::to_string(s.volume));
    SetCfg(FullDexCfg(), "fast_speed", std::to_string(s.fastSpeed));
    SetCfg(FullDexCfg(), "auto_state", s.autoState ? "1" : "0");
    SetCfg(FullDexCfg(), "wide", s.wide ? "1" : "0");
    SetCfg(FullDexCfg(), "battle_zoom", std::to_string(s.battleZoom));
    SetCfg(FullDexCfg(), "battle_buttons", s.battleButtons ? s.battleStyle : std::string("corner"));
}

// ---- the screens: where the top and the touch screen are drawn in the window (drawable pixels, from the top-left)
struct Rect { float x = 0, y = 0, w = 0, h = 0; bool shown = false; bool In(float px, float py) const { return shown && px >= x && py >= y && px < x + w && py < y + h; } };
struct Screens { Rect top, bottom; bool overlap = false; };
inline Screens Place(int ww, int wh)
{
    const Settings& s = S();
    Screens out;
    // (a screen's shape: the top 400 x 240, the touch screen 320 x 240)
    const float aBig = s.swap ? 320.0f / 240 : 400.0f / 240, aSmall = s.swap ? 400.0f / 240 : 320.0f / 240;
    Rect big, small;
    auto fit = [&](float aw, float ah, float& k, float& ox, float& oy) { k = std::min(ww / aw, wh / ah); ox = (ww - aw * k) / 2; oy = (wh - ah * k) / 2; };
    float k, ox, oy;
    switch (s.layout)
    {
    case L_MERGED:
    {
        // (one screen: the big one fills the window, the other over its corner, as the DS games' MERGED. WIDESCREEN
        // WORLD: the top screen as wide as the window, or ASPECT RATIO's shape, up to 2.5 times 5:3; the game's 3D is
        // drawn out to its sides by FullDex's core and its 2D kept at its shape in the middle)
        float aWide = aBig;
        if (s.wide && !s.swap)
        {
            static const float shapes[] = { 0, 16.0f / 9, 16.0f / 10, 3.0f / 2, 4.0f / 3 };
            const float want = s.aspect > 0 ? shapes[s.aspect] : (float)ww / std::max(1, wh);
            aWide = std::clamp(want, aBig, aBig * 2.5f);
        }
        fit(aWide, 1, k, ox, oy);
        big = { ox, oy, aWide * k, k, true };
        static const float frac[] = { 0.25f, 0.33f, 0.40f };
        const float sw = aBig * k * frac[s.small], sh = sw / aSmall, m = big.h * 0.02f;
        small = { big.x + big.w - sw - m, big.y + big.h - sh - m, sw, sh, true };
        out.overlap = true;
        break;
    }
    case L_LARGE:
    {
        // (the big one, the small one beside it at the bottom)
        static const float frac[] = { 0.40f, 0.50f, 0.60f };
        const float f = frac[s.small];
        fit(aBig + aSmall * f, 1, k, ox, oy);
        big = { ox, oy, aBig * k, k, true };
        small = { ox + aBig * k, oy + k * (1 - f), aSmall * k * f, k * f, true };
        break;
    }
    case L_STACKED:
    {
        // (as the 3DS: one over the other at the same scale, the big one first)
        const float wBig = s.swap ? 320 : 400, wSmall = s.swap ? 400 : 320, total = std::max(wBig, wSmall);
        fit(total, 480, k, ox, oy);
        big = { ox + (total - wBig) * k / 2, oy, wBig * k, 240 * k, true };
        small = { ox + (total - wSmall) * k / 2, oy + 240 * k, wSmall * k, 240 * k, true };
        break;
    }
    default:
    {
        // (side by side at the same height)
        const float wBig = s.swap ? 320 : 400, wSmall = s.swap ? 400 : 320;
        fit(wBig + wSmall, 240, k, ox, oy);
        big = { ox, oy, wBig * k, 240 * k, true };
        small = { ox + wBig * k, oy, wSmall * k, 240 * k, true };
        break;
    }
    }
    out.top = s.swap ? small : big;
    out.bottom = s.swap ? big : small;
    return out;
}

// ---- the touch screen: the mouse or a finger on it, or the cursor on the stick (L3 shows it, the right stick
// moves it, ZL touches); where it is, 0 to 1 across the touch screen
struct Touch { bool down = false; float u = 0.5f, v = 0.5f; bool cursor = false; float cu = 0.5f, cv = 0.5f; };
inline Touch& T() { static Touch t; return t; }

// ---- the pause menu
enum PageId { P_ROOT, P_SAVE, P_LOAD, P_CHEATS, P_SETTINGS, P_RESET, P_QUIT,
              // (POKEMON: the field tools, field3ds.h)
              P_FIELD, P_PARTY, P_MON, P_MOVES, P_MOVE, P_BAG, P_POCKET, P_ITEM, P_TARGET, P_TMOVE, P_RELEARN, P_FORGETFOR, P_NICK, P_HUNT, P_NUZLOCKE, P_PAGES };
// (where B and BACK go from a page)
inline PageId ParentOf(PageId p)
{
    switch (p)
    {
    case P_PARTY: case P_BAG: return P_FIELD;
    case P_MON: return P_PARTY;
    case P_MOVES: return P_MON;
    case P_MOVE: return P_MOVES;
    case P_POCKET: return P_BAG;
    case P_ITEM: return P_POCKET;
    case P_TARGET: return P_ITEM;
    case P_TMOVE: return P_TARGET;
    case P_RELEARN: return P_MON;
    case P_FORGETFOR: return P_FIELD;
    case P_NICK: return P_MON;
    case P_HUNT: case P_NUZLOCKE: return P_FIELD;
    default: return P_ROOT;
    }
}
struct Cheat { std::string name, codes; bool on = false; };
struct MenuState
{
    bool open = false;
    PageId page = P_ROOT;
    int sel[P_PAGES] = {};
    GbaGlass::Page glass;
    Overlay::Picture pic, fpsPic;
    std::vector<uint32_t> shot; // (the game as it was when the menu opened: under the menu, and a save state's picture)
    int shotW = 0, shotH = 0;
    bool dirty = true;
    std::vector<Cheat> cheats;
    std::string cheatsOn; // (where the names of the ones on are kept)
    bool hasFreeCam = false;
    bool hasDexNav = false; // (Omega Ruby and Alpha Sapphire: SHOW DEXNAV SEARCH is offered)
    std::string note;     // (a few words at the foot of the first page: SAVED TO SLOT 2)
    Uint32 noteAt = 0;
    // (POKEMON: the game's party and bag as read when the page was built, and what was picked on the way)
    const Field3ds::Config* fieldCfg = nullptr;
    Field3ds::ReadFn fieldRead = nullptr;
    bool inBattle = false;
    Field3ds::State fs;
    bool fsOk = false;
    int fSlot = 0, fMove = 0, fKind = Field3ds::K_MEDICINE, fItem = 0;
    bool fGive = false;
    std::string fieldRom;     // (the cart, for RELEARN's and the TMs' tables: cart3ds.h)
    uint64_t fieldTitle = 0;
    int fTeach = 0;           // (the move RELEARN or a TM teaches, and whether a TM: P_FORGETFOR then picks what goes)
    bool fTm = false;
    std::string fNick;        // (NICKNAME: what's typed, and the keys' letters: 0 capitals, 1 small)
    int fNickLayer = 0;
    bool bossReady = false;   // (BOSS RETRY: a trainer battle's start kept, to play it again from)
    std::string lang = "en";
};
inline MenuState& M() { static MenuState m; return m; }
inline std::string& Title() { static std::string t = "FullDex"; return t; } // (the game's name, over the first page)

// ---- cheats: FullDex's 3DS program's list for the game (titles/<title id>/cheats.txt), then the player's own
inline void LoadCheatList(const std::vector<std::string>& files, const std::string& onPath)
{
    MenuState& m = M();
    m.cheats.clear();
    m.cheatsOn = onPath;
    std::vector<std::string> on;
    {
        std::ifstream f(fs::u8path(onPath));
        std::string l;
        while (std::getline(f, l)) { if (!l.empty() && l.back() == '\r') l.pop_back(); if (!l.empty()) on.push_back(l); }
    }
    for (const std::string& file : files)
    {
        std::ifstream f(fs::u8path(file));
        std::string l;
        while (std::getline(f, l))
        {
            if (!l.empty() && l.back() == '\r') l.pop_back();
            const size_t a = l.find_first_not_of(" \t");
            if (a == std::string::npos) continue;
            l = l.substr(a);
            if (l[0] == '#' || l[0] == '*') continue;
            if (l[0] == '[')
            {
                const size_t b = l.find(']');
                Cheat c;
                c.name = l.substr(1, b == std::string::npos ? std::string::npos : b - 1);
                c.on = std::find(on.begin(), on.end(), c.name) != on.end();
                m.cheats.push_back(c);
                continue;
            }
            unsigned x = 0, y = 0;
            char extra = 0;
            if (!m.cheats.empty() && sscanf(l.c_str(), "%8x %8x %c", &x, &y, &extra) == 2)
            {
                char code[20];
                snprintf(code, sizeof code, "%08X %08X", x, y);
                Cheat& c = m.cheats.back();
                if (!c.codes.empty()) c.codes += "+";
                c.codes += code;
            }
        }
    }
    m.cheats.erase(std::remove_if(m.cheats.begin(), m.cheats.end(), [](const Cheat& c) { return c.codes.empty(); }), m.cheats.end());
}
inline int CheatsOn() { int n = 0; for (const Cheat& c : M().cheats) n += c.on; return n; }
// (the ones on given to the core again, and kept for the next start)
inline void ApplyCheats(void (*reset)(), void (*set)(unsigned, bool, const char*))
{
    MenuState& m = M();
    if (reset) reset();
    unsigned i = 0;
    if (set) for (const Cheat& c : m.cheats) if (c.on) set(i++, true, c.codes.c_str());
    std::ofstream o(fs::u8path(m.cheatsOn), std::ios::trunc);
    for (const Cheat& c : m.cheats) if (c.on) o << c.name << "\n";
}

inline std::string OnOff(bool b) { return b ? "ON" : "OFF"; }

// The page shown, in FullDex's words (translated as the DS games' menu draws them).
// ---- POKEMON's pages (field3ds.h does the changes; these show the party and the bag as the game has them now)
template <class MakeItem> inline void BuildField(GbaGlass::Page& g, MakeItem item)
{
    using namespace Field3ds;
    MenuState& m = M();
    g.style = GbaGlass::PAGE;
    g.icon = GbaGlass::IC_POKEBALL;
    g.note = m.note;
    g.items.push_back(item("BACK", GbaGlass::BACK, -1));
    m.fsOk = Read(m.fieldCfg, m.fieldRead, m.fs);
    const State& st = m.fs;
    // (a nickname as its trainer wrote it: the menus' title case would make "SE" "Se", ui_settings.h AsWritten)
    auto asWritten = [](const std::string& n) { return n.empty() ? n : std::string("\x1F") + n; };
    auto monName = [&](const Raw& p) { return IsEgg(p) ? Species(0) : Nickname(p).empty() ? Species(U16(p.data(), O_SPECIES)) : asWritten(Nickname(p)); };
    // (a Pokemon's card beside the rows, as the GBA and DS games' PARTY: its icon from the cart, its types, nature,
    // ability, item, stats and moves. The 3DS games number the types with Fairy last; the cards, as Generation 5 with
    // Fairy in the unused ninth place.)
    CompanionTypes::fairy = true;
    auto typeOf = [](int t) { return t < 0 || t > 17 ? -1 : t < 9 ? t : t < 17 ? t + 1 : 9; };
    // (a Pokemon's icon from the cart, its picture's own square so it fills its circle (the 3DS icons keep it small in
    // a wide space); unpacked once each)
    auto iconOf = [&](int species, int form, bool female, bool egg) -> const std::vector<uint32_t>&
    {
        const Cart3ds::Data& cd = Cart3ds::Load(m.fieldRom, m.fieldTitle);
        static std::map<uint32_t, std::vector<uint32_t>> icons;
        static const void* iconsOf = nullptr;
        if (iconsOf != &cd) { icons.clear(); iconsOf = &cd; }
        const uint32_t key = (uint32_t)species << 12 | (uint32_t)form << 2 | (female ? 2u : 0u) | (egg ? 1u : 0u);
        auto ic = icons.find(key);
        if (ic == icons.end())
        {
            std::vector<uint32_t> full = Cart3ds::Icon(cd, species, form, female, egg), sq;
            int x0 = 40, y0 = 40, x1 = -1, y1 = -1;
            for (int y = 0; y < 40 && !full.empty(); y++)
                for (int x = 0; x < 40; x++)
                    if (full[y * 40 + x] >> 24) { x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y); }
            if (x1 >= 0)
            {
                const int side = std::max(x1 - x0, y1 - y0) + 3, ox = (x0 + x1 + 1) / 2 - side / 2, oy = (y0 + y1 + 1) / 2 - side / 2;
                sq.assign((size_t)side * side, 0);
                for (int y = 0; y < side; y++)
                    for (int x = 0; x < side; x++)
                    {
                        const int X = ox + x, Y = oy + y;
                        if (X >= 0 && Y >= 0 && X < 40 && Y < 40) sq[(size_t)y * side + x] = full[Y * 40 + X];
                    }
            }
            ic = icons.emplace(key, std::move(sq)).first;
        }
        return ic->second;
    };
    // (a row with a Pokemon's icon, as its picture: NUZLOCKE's and SHINY HUNT's)
    auto withIcon = [&](GbaGlass::Item& it, int species)
    {
        if (species <= 0) return;
        const std::vector<uint32_t>& ic = iconOf(species, 0, false, false);
        if (ic.empty()) return;
        it.thumb = ic; it.thumbW = it.thumbH = (int)std::lround(std::sqrt((double)ic.size()));
    };
    auto card = [&](const Raw& p)
    {
        GbaGlass::MonCard c;
        const Cart3ds::Data& cd = Cart3ds::Load(m.fieldRom, m.fieldTitle);
        const int species = U16(p.data(), O_SPECIES), form = p[O_FORM] >> 3;
        const bool female = ((p[O_FORM] >> 1) & 3) == 1;
        c.egg = IsEgg(p);
        c.name = monName(p);
        const std::vector<uint32_t>& ic = iconOf(species, form, female, c.egg);
        if (!ic.empty()) { c.icon = ic; c.iconW = c.iconH = (int)std::lround(std::sqrt((double)ic.size())); }
        // (an Egg: its cycles left, each 257 steps in these games (256 for the Flame Body halving aside))
        if (c.egg) { c.eggSteps = p[O_CYCLES] * 257; return c; }
        const int held = U16(p.data(), O_HELD);
        if (held) c.item = Item(held);
        c.nature = Nature(p[0x1C]);
        c.ability = Ability(p[0x14]);
        c.level = p[O_LEVEL]; c.hp = U16(p.data(), O_HP); c.maxHp = U16(p.data(), O_MAXHP);
        c.status = p[O_STATUS];
        c.pokerus = (p[0x2B] & 0x0F) ? 1 : (p[0x2B] & 0xF0) ? 2 : 0;
        const int pi = Cart3ds::PersonalIndex(cd, species, form);
        if (pi >= 0 && pi < (int)cd.personal.size() && cd.personal[pi].size() > 7)
        {
            c.type1 = typeOf(cd.personal[pi][6]);
            c.type2 = cd.personal[pi][7] == cd.personal[pi][6] ? -1 : typeOf(cd.personal[pi][7]);
        }
        // (HP, Attack, Defence, Speed, Sp. Atk, Sp. Def: the order the record keeps them in, and the cards')
        const uint32_t iv = U32(p.data(), O_IV);
        c.stats[0] = c.maxHp;
        for (int k = 0; k < 6; k++)
        {
            if (k) c.stats[k] = U16(p.data(), O_MAXHP + 2 * k);
            c.iv[k] = (iv >> (5 * k)) & 31;
            c.ev[k] = p[0x1E + k];
        }
        for (int k = 0; k < 4; k++)
        {
            const int id = U16(p.data(), O_MOVES + 2 * k);
            if (!id) continue;
            const int t = id < (int)cd.moveTypes.size() ? typeOf(cd.moveTypes[id]) : -1;
            c.moves.push_back({ Move(id), t, p[O_PP + k], MaxPp(st.c->gen7, id, p[O_PPUPS + k]) });
        }
        return c;
    };
    // (a page of one Pokemon: its card beside each row that has no words of its own)
    auto withCard = [&](const Raw& p)
    {
        g.mons.push_back(card(p));
        for (auto& it : g.items) if (it.kind != GbaGlass::BACK && it.desc.empty()) it.monCard = (int)g.mons.size() - 1;
    };
    // (a bag's item as BAG's card shows it: its icon from the cart, what the game says of it, how many; a machine its
    // move's type's disc)
    auto itemCard = [&](int id, int quantity, const std::string& pocket)
    {
        GbaGlass::ItemCard c;
        const Cart3ds::Data& cd = Cart3ds::Load(m.fieldRom, m.fieldTitle);
        c.name = Item(id); c.quantity = quantity; c.pocket = pocket; c.usable = true;
        const std::vector<std::string>& descs = Cart3ds::ItemDescs(m.fieldRom, m.fieldTitle, m.lang);
        if (id > 0 && id < (int)descs.size()) c.desc = descs[id];
        int type = -1; bool hm = false;
        const int mi = Cart3ds::MachineOfItem(id, cd.family);
        if (mi >= 0 && mi < (int)cd.machines.size())
        {
            const int mv = cd.machines[mi];
            type = mv > 0 && mv < (int)cd.moveTypes.size() && cd.moveTypes[mv] < 18 ? cd.moveTypes[mv] : 0;
            hm = Cart3ds::IsHm(cd.family, mv);
        }
        static std::map<int, std::vector<uint32_t>> icons;
        static const void* iconsOf = nullptr;
        if (iconsOf != &cd) { icons.clear(); iconsOf = &cd; }
        const int key = type >= 0 ? -1 - type - (hm ? 100 : 0) : id;
        auto ic = icons.find(key);
        if (ic == icons.end()) ic = icons.emplace(key, Cart3ds::ItemIcon(cd, id, type, hm)).first;
        c.icon = ic->second;
        return c;
    };
    auto pocketName = [&](int k) { return std::string(k == K_MEDICINE ? "MEDICINE" : k == K_BERRIES ? "BERRIES" : k == K_TM ? "TMS AND HMS" : "ITEMS"); };
    auto partyRows = [&]()
    {
        // (each a tall row with its icon: the name, then its level and HP under it)
        g.tall = true;
        for (int i = 0; i < (int)st.order.size(); i++)
        {
            Raw p;
            if (!st.mon(i, p)) continue;
            g.mons.push_back(card(p));
            const GbaGlass::MonCard& c = g.mons.back();
            auto it = item(monName(p), GbaGlass::LINK, -1, c.egg ? std::string("EGG") : "LV " + std::to_string(c.level));
            if (!c.egg) it.sub = std::to_string(c.hp) + " / " + std::to_string(c.maxHp) + " HP";
            it.info = false;
            it.monCard = (int)g.mons.size() - 1;
            g.items.push_back(it);
            g.items.back().keyCol = 1000 + (i); // (which one: an index, not shown)
        }
    };
    if (!m.fsOk && m.page != P_FIELD) { g.title = "POKEMON"; g.headerNote = "COULD NOT READ THE PARTY"; return; }
    Raw mon{};
    const bool haveMon = m.fsOk && st.mon(m.fSlot, mon);
    switch (m.page)
    {
    case P_FIELD:
    {
        g.title = "POKEMON";
        if (m.inBattle) g.headerNote = "NOT DURING A BATTLE";
        else if (!m.fsOk) g.headerNote = "COULD NOT READ THE PARTY";
        const bool off = m.inBattle || !m.fsOk;
        auto heal = item("POKEMON CENTER", GbaGlass::LINK, GbaGlass::IC_SPARKLE);
        heal.desc = "Heals your party as a Pokémon Center does: HP, status and every move's PP. Not during a battle.";
        heal.disabled = off; g.items.push_back(heal);
        auto party = item("PARTY", GbaGlass::LINK, GbaGlass::IC_PEOPLE, m.fsOk ? std::to_string(st.order.size()) : std::string());
        party.disabled = off; g.items.push_back(party);
        auto bag = item("BAG", GbaGlass::LINK, GbaGlass::IC_LOAD);
        bag.disabled = off; g.items.push_back(bag);
        const int egg = m.fsOk ? FirstEgg(st) : -1;
        auto hatch = item("QUICK HATCH", GbaGlass::LINK, GbaGlass::IC_REWIND);
        hatch.desc = "Hatch on your next step";
        hatch.disabled = off || egg < 0; g.items.push_back(hatch);
        // (the challenges: noted as the battles start, kept beside the save states)
        const Challenge3ds::Notes& n = Challenge3ds::N();
        auto hunt = item("SHINY HUNT", GbaGlass::LINK, GbaGlass::IC_SPARKLE, std::to_string(n.encounters));
        g.items.push_back(hunt);
        auto nuz = item("NUZLOCKE TRACKER", GbaGlass::LINK, GbaGlass::IC_TROPHY, std::to_string(n.areas.size()));
        nuz.desc = "Notes a Nuzlocke run as you play: the first wild Pokémon met in each area, and each one that faints.";
        g.items.push_back(nuz);
        auto boss = item("BOSS RETRY", GbaGlass::LINK, GbaGlass::IC_REWIND);
        boss.disabled = !m.bossReady;
        g.items.push_back(boss);
        break;
    }
    case P_HUNT:
    {
        const Challenge3ds::Notes& n = Challenge3ds::N();
        g.title = "SHINY HUNT";
        auto enc = item("ENCOUNTERS", GbaGlass::PLAIN, -1, std::to_string(n.encounters)); enc.info = true; g.items.push_back(enc);
        auto sh = item("SHINY POKEMON", GbaGlass::PLAIN, -1, std::to_string(n.shinies) + (n.lastShiny ? "   " + Species(n.lastShiny) : std::string()));
        sh.info = true; withIcon(sh, n.lastShiny); g.items.push_back(sh);
        g.items.push_back(item("RESET COUNT", GbaGlass::LINK, -1));
        break;
    }
    case P_NUZLOCKE:
    {
        const Challenge3ds::Notes& n = Challenge3ds::N();
        g.title = "NUZLOCKE TRACKER";
        const Cart3ds::Places& pl = Cart3ds::LoadPlaces(m.fieldRom, m.fieldTitle, m.lang);
        g.items.push_back(item("AREAS", GbaGlass::SECTION, -1));
        for (const auto& a : n.areas)
        {
            std::string place = Cart3ds::PlaceOf(pl, a.first);
            if (place.empty()) place = "#" + std::to_string(a.first);
            auto it = item(place, GbaGlass::PLAIN, -1, Species(a.second)); it.info = true; withIcon(it, a.second); g.items.push_back(it);
        }
        if (!n.gone.empty())
        {
            g.items.push_back(item("FAINTED", GbaGlass::SECTION, -1));
            for (const auto& x : n.gone)
            {
                auto it = item(asWritten(x.second), GbaGlass::PLAIN, -1); it.info = true;
                const auto sp = n.goneSpecies.find(x.first);
                if (sp != n.goneSpecies.end()) withIcon(it, sp->second);
                g.items.push_back(it);
            }
        }
        g.items.push_back(item("RESET", GbaGlass::LINK, -1));
        break;
    }
    case P_PARTY:
    case P_TARGET:
        g.title = m.page == P_PARTY ? "PARTY" : Item(m.fItem);
        if (m.page == P_TARGET) g.headerNote = m.fGive ? "GIVE" : "USE";
        partyRows();
        if (m.page == P_TARGET && m.fKind == K_TM)
        {
            // (a machine: only those that can learn it and don't know it yet)
            const Cart3ds::Data& cd = Cart3ds::Load(m.fieldRom, m.fieldTitle);
            const int mi = Cart3ds::MachineOfItem(m.fItem, cd.family);
            const int mv = mi >= 0 && mi < (int)cd.machines.size() ? cd.machines[mi] : 0;
            for (auto& it : g.items)
            {
                if (it.keyCol < 1000) continue;
                Raw p;
                bool can = mv && st.mon(it.keyCol - 1000, p) && !IsEgg(p) && Cart3ds::CanLearnMachine(cd, U16(p.data(), O_SPECIES), p[O_FORM] >> 3, mi);
                for (int k = 0; can && k < 4; k++) if (U16(p.data(), O_MOVES + 2 * k) == mv) can = false;
                it.disabled = !can;
            }
        }
        break;
    case P_RELEARN:
    {
        if (!haveMon) { g.headerNote = "THE PARTY CHANGED"; break; }
        g.title = monName(mon);
        const Cart3ds::Data& cd = Cart3ds::Load(m.fieldRom, m.fieldTitle);
        const int pi = Cart3ds::PersonalIndex(cd, U16(mon.data(), O_SPECIES), mon[O_FORM] >> 3);
        std::vector<int> seen;
        if (pi >= 0 && pi < (int)cd.levelUp.size())
            for (const auto& lm : cd.levelUp[pi])
            {
                bool known = false;
                for (int k = 0; k < 4; k++) known = known || U16(mon.data(), O_MOVES + 2 * k) == lm.move;
                if (lm.level > mon[O_LEVEL] || !lm.move || known || std::find(seen.begin(), seen.end(), lm.move) != seen.end()) continue;
                seen.push_back(lm.move);
                g.items.push_back(item(Move(lm.move), GbaGlass::LINK, -1, lm.level ? "Lv. " + std::to_string(lm.level) : std::string()));
                g.items.back().keyCol = 1000 + lm.move; // (which one: an index, not shown)
            }
        if (seen.empty()) g.headerNote = "NO MOVES TO RELEARN";
        break;
    }
    case P_NICK:
    {
        // (FullDex's keyboard page: the name typed in its box, ten keys to a row)
        if (!haveMon) { g.headerNote = "THE PARTY CHANGED"; break; }
        g.title = "NICKNAME";
        g.keyGrid = true;
        g.keyText = m.fNick;
        g.keyPrompt = Species(U16(mon.data(), O_SPECIES));
        static const char* const layers[2][4] = { { "1234567890", "QWERTYUIOP", "ASDFGHJKL-", "ZXCVBNM.,'" },
                                                  { "1234567890", "qwertyuiop", "asdfghjkl-", "zxcvbnm.,'" } };
        auto key = [&](const std::string& label, int row, int col, int span)
        {
            auto it = item(label, GbaGlass::KEY, -1);
            it.keyRow = row; it.keyCol = col; it.keySpan = span;
            g.items.push_back(it);
        };
        for (int r = 0; r < 4; r++)
        {
            const char* row = layers[m.fNickLayer & 1][r];
            const int n = (int)strlen(row);
            for (int i = 0; i < n; i++) key(std::string(1, row[i]), r, 10 - n + i * 2, 2);
        }
        key(m.fNickLayer ? "ABC" : "abc", 4, 0, 3);
        // (the male and female signs, as the games' own keyboards have them: the menus' Japanese font draws them)
        key("\xE2\x99\x82", 4, 3, 2);
        key("\xE2\x99\x80", 4, 5, 2);
        key("SPACE", 4, 7, 4);
        key("DELETE", 4, 11, 4);
        key("OK", 4, 15, 5);
        break;
    }
    case P_FORGETFOR:
    {
        if (!haveMon) { g.headerNote = "THE PARTY CHANGED"; break; }
        g.title = "CHOOSE A MOVE TO FORGET";
        g.headerNote = Move(m.fTeach);
        const Cart3ds::Family fam = Cart3ds::Get().family;
        for (int k = 0; k < 4; k++)
        {
            const int id = U16(mon.data(), O_MOVES + 2 * k);
            if (!id) continue;
            auto it = item(Move(id), GbaGlass::LINK, -1, "PP " + std::to_string(mon[O_PP + k]) + " / " + std::to_string(MaxPp(st.c->gen7, id, mon[O_PPUPS + k])));
            it.disabled = Cart3ds::IsHm(fam, id);
            g.items.push_back(it);
            g.items.back().keyCol = 1000 + k; // (which one: an index, not shown)
        }
        break;
    }
    case P_MON:
    {
        if (!haveMon) { g.title = "PARTY"; g.headerNote = "THE PARTY CHANGED"; break; }
        g.title = monName(mon);
        const int n = (int)st.order.size();
        auto up = item("MOVE UP", GbaGlass::LINK, -1); up.disabled = m.fSlot <= 0; g.items.push_back(up);
        auto down = item("MOVE DOWN", GbaGlass::LINK, -1); down.disabled = m.fSlot >= n - 1; g.items.push_back(down);
        if (IsEgg(mon)) { g.items.push_back(item("QUICK HATCH", GbaGlass::LINK, -1)); withCard(mon); break; }
        g.items.push_back(item("MOVES", GbaGlass::LINK, -1));
        {
            const Cart3ds::Data& cd = Cart3ds::Load(m.fieldRom, m.fieldTitle);
            auto re = item("RELEARN", GbaGlass::LINK, -1);
            re.desc = "Teach it again, as the Move Reminder does. With four moves already, you choose one to forget next.";
            re.disabled = !cd.ok; g.items.push_back(re);
        }
        auto nick = item("NICKNAME", GbaGlass::LINK, -1, asWritten(Nickname(mon)));
        nick.disabled = Traded(st, m.fieldRead, mon);
        g.items.push_back(nick);
        const int held = U16(mon.data(), O_HELD);
        auto take = item("TAKE", GbaGlass::LINK, -1, held ? Item(held) : std::string());
        take.disabled = !held || !CanHold(held); g.items.push_back(take);
        withCard(mon);
        break;
    }
    case P_MOVES:
    case P_TMOVE:
    {
        if (!haveMon) { g.headerNote = "THE PARTY CHANGED"; break; }
        g.title = monName(mon);
        if (m.page == P_TMOVE) g.headerNote = Item(m.fItem);
        for (int k = 0; k < 4; k++)
        {
            const int id = U16(mon.data(), O_MOVES + 2 * k);
            if (!id) continue;
            g.items.push_back(item(Move(id), GbaGlass::LINK, -1, "PP " + std::to_string(mon[O_PP + k]) + " / " + std::to_string(MaxPp(st.c->gen7, id, mon[O_PPUPS + k]))));
            g.items.back().keyCol = 1000 + (k); // (which one: an index, not shown)
        }
        withCard(mon);
        break;
    }
    case P_MOVE:
    {
        if (!haveMon) { g.headerNote = "THE PARTY CHANGED"; break; }
        const int id = U16(mon.data(), O_MOVES + 2 * m.fMove);
        g.title = Move(id);
        int known = 0;
        for (int k = 0; k < 4; k++) known += U16(mon.data(), O_MOVES + 2 * k) != 0;
        auto up = item("MOVE UP", GbaGlass::LINK, -1); up.disabled = m.fMove <= 0; g.items.push_back(up);
        auto down = item("MOVE DOWN", GbaGlass::LINK, -1); down.disabled = m.fMove >= known - 1; g.items.push_back(down);
        auto forget = item("FORGET", GbaGlass::LINK, -1); forget.disabled = known <= 1; g.items.push_back(forget);
        break;
    }
    case P_BAG:
    {
        g.title = "BAG";
        const Bag bag(st);
        const Cart3ds::Data& cd = Cart3ds::Load(m.fieldRom, m.fieldTitle);
        for (int k : { K_MEDICINE, K_BERRIES, K_TM, K_ITEMS })
        {
            // (each pocket with a picture of what it holds, from the cart: a Potion, an Oran Berry, a disc, a Poke Ball)
            auto it = item(pocketName(k), GbaGlass::LINK, -1, std::to_string(bag.list(k).size()));
            it.thumb = k == K_TM ? Cart3ds::ItemIcon(cd, 0, 0) : Cart3ds::ItemIcon(cd, k == K_MEDICINE ? 17 : k == K_BERRIES ? 155 : 4);
            if (!it.thumb.empty()) { it.thumbW = it.thumbH = 32; }
            it.disabled = bag.list(k).empty(); // (an empty pocket: nothing to open)
            g.items.push_back(it);
            g.items.back().keyCol = 1000 + (k); // (which one: an index, not shown)
        }
        break;
    }
    case P_POCKET:
    {
        g.title = m.fKind == K_MEDICINE ? "MEDICINE" : m.fKind == K_BERRIES ? "BERRIES" : m.fKind == K_TM ? "TMS AND HMS" : "ITEMS";
        const Bag bag(st);
        if (m.fKind == K_TM)
        {
            // (a machine: its item's name and the move it teaches; they never run out in these games)
            const Cart3ds::Data& cd = Cart3ds::Load(m.fieldRom, m.fieldTitle);
            for (const auto& e : bag.list(K_TM))
            {
                const int mi = Cart3ds::MachineOfItem(e.first, cd.family);
                const int mv = mi >= 0 && mi < (int)cd.machines.size() ? cd.machines[mi] : 0;
                auto it = item(Item(e.first), GbaGlass::LINK, -1, mv ? Move(mv) : std::string());
                it.disabled = !mv;
                g.bag.push_back(itemCard(e.first, e.second, pocketName(K_TM)));
                it.itemCard = (int)g.bag.size() - 1;
                g.items.push_back(it);
                g.items.back().keyCol = 1000 + e.first; // (which one: an index, not shown)
            }
            break;
        }
        for (const auto& e : bag.list(m.fKind))
        {
            const bool use = EffectOf(e.first, st.c->gen7).ok, give = CanHold(e.first);
            if (!use && !give) continue;
            auto it = item(Item(e.first), GbaGlass::LINK, -1, "x" + std::to_string(e.second));
            g.bag.push_back(itemCard(e.first, e.second, pocketName(m.fKind)));
            it.itemCard = (int)g.bag.size() - 1;
            g.items.push_back(it);
            g.items.back().keyCol = 1000 + (e.first); // (which one: an index, not shown)
        }
        break;
    }
    case P_ITEM:
    {
        g.title = Item(m.fItem);
        const Bag bag(st);
        g.headerNote = "x" + std::to_string(bag.has(m.fItem));
        const bool machine = m.fKind == K_TM;
        auto use = item("USE", GbaGlass::LINK, -1); use.disabled = !machine && !EffectOf(m.fItem, st.c->gen7).ok; g.items.push_back(use);
        if (!machine) { auto give = item("GIVE", GbaGlass::LINK, -1); give.disabled = !CanHold(m.fItem); g.items.push_back(give); }
        // (the item's card beside its rows)
        g.bag.push_back(itemCard(m.fItem, bag.has(m.fItem), pocketName(m.fKind)));
        for (auto& r : g.items) if (r.kind != GbaGlass::BACK) { r.itemCard = 0; r.noArt = true; r.cardName = g.bag[0].name; }
        break;
    }
    default: break;
    }
    // (what the last change did, over the page)
    if (!m.note.empty()) g.headerNote = m.note;
}

inline void Build(const std::function<std::string(int)>& slotPath)
{
    MenuState& m = M();
    const Settings& s = S();
    GbaGlass::Page& g = m.glass;
    const int keep = m.sel[m.page];
    g = GbaGlass::Page();
    using I = GbaGlass::Item;
    auto item = [](const std::string& label, int kind, int icon, const std::string& value = std::string())
    {
        I it; it.label = label; it.kind = kind; it.icon = icon; it.value = value;
        if (kind == GbaGlass::TOGGLE) it.choice = value == "ON" ? 1 : 0; // (the Off / On pills: which is lit)
        return it;
    };
    switch (m.page)
    {
    case P_ROOT:
        g.style = GbaGlass::TILES;
        g.items.push_back(item("RESUME", GbaGlass::PLAIN, GbaGlass::IC_PLAY));
        // (SAVE and LOAD share a tile, as the built games' pause menu: SAVE STATE's pill goes to LOAD STATE and back)
        g.items.push_back(item("SAVE / LOAD", GbaGlass::PLAIN, GbaGlass::IC_SAVE));
        g.items.push_back(item("FAST FORWARD", GbaGlass::TOGGLE, GbaGlass::IC_FAST, OnOff(g_fastLock)));
        g.items.push_back(item("CHEATS", GbaGlass::PLAIN, GbaGlass::IC_CHEATS, CheatsOn() ? std::to_string(CheatsOn()) + " ON" : std::string()));
        g.items.push_back(item("FREE CAMERA", GbaGlass::TOGGLE, GbaGlass::IC_EXPAND, OnOff(s.freeCam)));
        g.items.back().disabled = !m.hasFreeCam;
        // (2 x 5 tiles: TOUCH SCREEN is on the SETTINGS page)
        if (m.fieldCfg) g.items.push_back(item("POKEMON", GbaGlass::PLAIN, GbaGlass::IC_POKEBALL));
        g.items.push_back(item("SETTINGS", GbaGlass::PLAIN, GbaGlass::IC_GEAR));
        g.items.push_back(item("RESET GAME", GbaGlass::PLAIN, GbaGlass::IC_REWIND));
        g.items.push_back(item("QUIT", GbaGlass::PLAIN, GbaGlass::IC_POWER));
        g.title = Title();
        g.note = m.note;
        break;
    case P_SAVE:
    case P_LOAD:
    {
        const bool saving = m.page == P_SAVE;
        g.style = GbaGlass::PAGE;
        g.slotGrid = true;
        g.icon = saving ? GbaGlass::IC_SAVE : GbaGlass::IC_LOAD;
        g.title = saving ? "SAVE STATE" : "LOAD STATE";
        g.items.push_back(item("BACK", GbaGlass::BACK, -1));
        for (int i = 1; i <= 8; i++)
        {
            I it = item("SLOT " + std::to_string(i), GbaGlass::SLOT, -1, GbaGlass::SlotWhen(slotPath(i)));
            GbaGlass::LoadSlotPicture(slotPath(i), it.thumb, it.thumbW, it.thumbH);
            if (!saving && it.value.empty()) it.disabled = true;
            g.items.push_back(it);
        }
        if (!saving && !GbaGlass::SlotWhen(slotPath(0)).empty())
            g.items.push_back(item("AUTO SAVE STATE", GbaGlass::SLOT, -1, GbaGlass::SlotWhen(slotPath(0))));
        // (UNDO LAST LOAD: the game as it was before the last load; UNDO LAST SAVE: the slot last saved over, as it was)
        if (!saving && !GbaGlass::SlotWhen(slotPath(-1)).empty())
        {
            I it = item("UNDO LAST LOAD", GbaGlass::SLOT, -1, GbaGlass::SlotWhen(slotPath(-1)));
            GbaGlass::LoadSlotPicture(slotPath(-1), it.thumb, it.thumbW, it.thumbH);
            g.items.push_back(it);
        }
        if (saving)
        {
            std::error_code ec;
            if (std::filesystem::exists(std::filesystem::u8path(slotPath(-2) + ".slot"), ec))
            {
                I it = item("UNDO LAST SAVE", GbaGlass::SLOT, -1, GbaGlass::SlotWhen(slotPath(-2)));
                GbaGlass::LoadSlotPicture(slotPath(-2), it.thumb, it.thumbW, it.thumbH);
                g.items.push_back(it);
            }
        }
        // (a pill over the slots: the other of SAVE and LOAD)
        g.items.push_back(item(saving ? "LOAD" : "SAVE", GbaGlass::LINK, saving ? GbaGlass::IC_LOAD : GbaGlass::IC_SAVE));
        g.items.back().desc = saving ? "Shows the slots to load from." : "Shows the slots to save into.";
        break;
    }
    case P_CHEATS:
        g.style = GbaGlass::PAGE;
        g.icon = GbaGlass::IC_CHEATS;
        g.title = "CHEATS";
        g.headerNote = std::to_string(CheatsOn()) + " ON";
        g.items.push_back(item("BACK", GbaGlass::BACK, -1));
        for (const Cheat& c : m.cheats) g.items.push_back(item(c.name, GbaGlass::TOGGLE, -1, OnOff(c.on)));
        break;
    case P_SETTINGS:
    {
        g.style = GbaGlass::PAGE;
        g.icon = GbaGlass::IC_GEAR;
        g.title = "SETTINGS";
        g.items.push_back(item("BACK", GbaGlass::BACK, -1));
        g.items.push_back(item("DISPLAY", GbaGlass::SECTION, -1));
        I lay = item("SCREEN LAYOUT", GbaGlass::PICKER, GbaGlass::IC_GRID);
        lay.choices = { "MERGED", "LARGE SCREEN", "STACKED", "SIDE BY SIDE" };
        lay.choice = s.layout; lay.value = lay.choices[s.layout];
        g.items.push_back(lay);
        g.items.push_back(item("SWAP SCREENS", GbaGlass::TOGGLE, GbaGlass::IC_RATIO, OnOff(s.swap)));
        I sm = item("SMALL SCREEN SIZE", GbaGlass::PICKER, GbaGlass::IC_EXPAND);
        sm.choices = { "25%", "33%", "40%" };
        sm.choice = s.small; sm.value = sm.choices[s.small];
        g.items.push_back(sm);
        I res = item("3D RESOLUTION", GbaGlass::PICKER, GbaGlass::IC_MONITOR);
        res.choices = { "1x", "2x", "3x", "4x", "5x", "6x" };
        res.choice = s.res - 1; res.value = res.choices[s.res - 1];
        g.items.push_back(res);
        g.items.push_back(item("SMOOTH SCALING", GbaGlass::TOGGLE, GbaGlass::IC_SPARKLE, OnOff(s.smooth)));
        g.items.push_back(item("FPS COUNTER", GbaGlass::TOGGLE, GbaGlass::IC_GAUGE, OnOff(s.fps)));
        g.items.push_back(item("BORDERLESS FULLSCREEN", GbaGlass::TOGGLE, GbaGlass::IC_FULLSCREEN, OnOff(s.fullscreen)));
        g.items.push_back(item("TOUCH SCREEN", GbaGlass::TOGGLE, GbaGlass::IC_PAD, OnOff(T().cursor)));
        g.items.push_back(item("BATTLE BUTTONS", GbaGlass::TOGGLE, GbaGlass::IC_PAD, OnOff(s.battleButtons)));
        g.items.push_back(item("MENU LAYOUTS", GbaGlass::TOGGLE, GbaGlass::IC_GRID, OnOff(s.menuLayouts)));
        if (m.hasDexNav) g.items.push_back(item("SHOW DexNav SEARCH", GbaGlass::TOGGLE, GbaGlass::IC_POKEBALL, OnOff(s.navInSearch)));
        g.items.push_back(item("WIDESCREEN WORLD", GbaGlass::TOGGLE, GbaGlass::IC_RATIO, OnOff(s.wide)));
        I bz = item("BATTLE ZOOM", GbaGlass::PICKER, GbaGlass::IC_SPARKLE);
        bz.choices = { "OFF", "1.25X", "1.5X" };
        bz.choice = s.battleZoom; bz.value = bz.choices[s.battleZoom];
        g.items.push_back(bz);
        g.items.push_back(item("SOUND", GbaGlass::SECTION, -1));
        I vol = item("VOLUME", GbaGlass::PICKER, GbaGlass::IC_SPEAKER);
        for (int v = 0; v <= 100; v += 10) vol.choices.push_back(v ? std::to_string(v) + "%" : "OFF");
        vol.choice = s.volume / 10; vol.value = vol.choices[vol.choice]; vol.slider = s.volume / 10;
        g.items.push_back(vol);
        g.items.push_back(item("GAMEPLAY", GbaGlass::SECTION, -1));
        I fast = item("FAST FORWARD SPEED", GbaGlass::PICKER, GbaGlass::IC_FAST);
        for (int v = 2; v <= 8; v++) fast.choices.push_back(std::to_string(v) + "x");
        fast.choice = s.fastSpeed - 2; fast.value = fast.choices[fast.choice];
        g.items.push_back(fast);
        g.items.push_back(item("AUTO SAVE STATE", GbaGlass::TOGGLE, GbaGlass::IC_SAVE, OnOff(s.autoState)));
        break;
    }
    case P_RESET:
    case P_QUIT:
        g.style = GbaGlass::DIALOG;
        g.icon = m.page == P_RESET ? GbaGlass::IC_REWIND : GbaGlass::IC_POWER;
        g.title = m.page == P_RESET ? "RESET GAME" : "QUIT GAME";
        g.items.push_back(item(m.page == P_RESET ? "RESET GAME" : "QUIT GAME", GbaGlass::PLAIN, -1));
        g.items.push_back(item("CANCEL", GbaGlass::PLAIN, -1));
        break;
    default:
        BuildField(g, item);
        break;
    }
    g.selected = std::clamp(keep, 0, std::max(0, (int)g.items.size() - 1));
    while (g.selected < (int)g.items.size() - 1 && (g.items[g.selected].kind == GbaGlass::SECTION || g.items[g.selected].disabled)) g.selected++;
    m.dirty = true;
}

inline void Note(const std::string& words) { M().note = words; M().noteAt = SDL_GetTicks(); }
} // namespace Fd
