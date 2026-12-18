// gba_glass.h's functions: the GBA player's pause menu drawn by the DS games' Menu.
// Included once, by main.cpp, after ui.h.
#pragma once
#include "gba_glass.h"
#include "state_slots.h"
#include "state_when.h"
#include "menu_drag.h"

namespace GbaGlass
{
static_assert(IC_PLAY == Glass::I_PLAY && IC_SAVE == Glass::I_SAVE && IC_LOAD == Glass::I_LOAD && IC_CHEATS == Glass::I_CHEATS &&
              IC_FAST == Glass::I_FAST && IC_TROPHY == Glass::I_TROPHY && IC_GEAR == Glass::I_GEAR && IC_POWER == Glass::I_POWER &&
              IC_MONITOR == Glass::I_MONITOR && IC_RATIO == Glass::I_RATIO && IC_EXPAND == Glass::I_EXPAND &&
              IC_FULLSCREEN == Glass::I_FULLSCREEN && IC_GRID == Glass::I_GRID && IC_PAD == Glass::I_PAD && IC_GAUGE == Glass::I_GAUGE &&
              IC_SPARKLE == Glass::I_SPARKLE && IC_INFO == Glass::I_INFO && IC_SPEAKER == Glass::I_SPEAKER && IC_REWIND == Glass::I_REWIND &&
              IC_PEOPLE == Glass::I_PEOPLE && IC_POKEBALL == Glass::I_POKEBALL && IC_NOTE == Glass::I_NOTE &&
              IC_GLOBE == Glass::I_GLOBE && IC_CHIP == Glass::I_CHIP,
              "gba_glass.h's icon numbers are Glass::Icon's");

namespace
{
struct State
{
    MenuDrag drag;
    int64_t finger = 0;
    Canvas canvas;
    Menu menu;
    std::vector<uint32_t> shot; // the paused game, w x h
    int shotW = 0, shotH = 0;
    bool shotNew = false;
    std::string key, pageKey;
};
State& S() { static State s; return s; }

void Sync(const Page& p)
{
    State& s = S();
    Menu& m = s.menu;
    m.open = true;
    m.columns = p.style == TILES ? (p.items.size() > 8 ? 5 : 4) : 0; // (the DS games' two rows of five)
    m.style = p.style == PAGE ? 1 : p.style == DIALOG ? 2 : 0;
    m.pageIcon = p.style == PAGE ? p.icon : -1;
    m.dialogIcon = p.style == DIALOG ? p.icon : -1;
    m.tallRows = p.style == PAGE && p.tall;
    m.slotGrid = p.style == PAGE && p.slotGrid;
    m.keyGrid = p.style == PAGE && p.keyGrid;
    m.keyText = p.keyText;
    m.keyPrompt = p.keyPrompt;
    m.keySecret = false;
    m.headerNote = p.headerNote;
    m.touchRows = p.touchRows;
    m.items.resize(p.items.size());
    for (size_t i = 0; i < p.items.size(); i++)
    {
        const Item& a = p.items[i];
        MenuItem& b = m.items[i];
        b.label = a.label;
        b.value = a.value;
        b.sub = a.sub;
        b.desc = a.desc;
        b.tip = a.tip;
        b.previewName = a.cardName;
        b.noArt = a.noArt;
        b.kind = a.kind == TOGGLE ? Menu::K_TOGGLE : a.kind == PICKER ? Menu::K_PICKER : a.kind == LINK ? Menu::K_LINK
               : a.kind == SECTION ? Menu::K_SECTION : a.kind == BACK ? Menu::K_BACK : a.kind == SLOT ? Menu::K_SLOT : a.kind == KEY ? Menu::K_KEY : Menu::K_PLAIN;
        b.keyRow = a.keyRow; b.keyCol = a.keyCol; b.keySpan = a.keySpan;
        b.thumb = a.thumb;
        b.thumbW = a.thumbW;
        b.thumbH = a.thumbH;
        b.icon = a.icon;
        b.slider = a.slider;
        b.disabled = a.disabled;
        b.info = a.info;
        b.choices = a.choices;
        b.choice = a.choice;
        b.preview = Menu::P_NONE;
        if (a.dexCard >= 0 && a.dexCard < (int)p.dex.size()) { b.preview = Menu::P_CDEXMON; b.choice = a.dexCard; }
        if (a.monCard >= 0 && a.monCard < (int)p.mons.size()) { b.preview = Menu::P_CMON; b.choice = a.monCard; }
        if (a.itemCard >= 0 && a.itemCard < (int)p.bag.size()) { b.preview = Menu::P_CITEM; b.choice = a.itemCard; }
        if (a.placeCard) b.preview = Menu::P_CPLACE;
    }
    // (POKEDEX's cards, as the DS games' entries; seen and caught from the save where it was read.)
    m.companion.dex.clear();
    for (const DexCard& d : p.dex)
    {
        Menu::CompanionView::DexEntry e;
        e.id = d.id; e.type1 = d.type1; e.type2 = d.type2;
        for (int i = 0; i < 6; i++) e.base[i] = d.base[i];
        e.name = d.name; e.desc = d.desc; e.abilities = d.abilities; e.evolutions = d.evolutions;
        e.pic = d.pic; e.shinyPic = d.shinyPic; e.picW = d.picW; e.picH = d.picH;
        e.stateKnown = d.state >= 0; e.seen = d.state != 0; e.caught = d.state == 2;
        m.companion.dex.push_back(std::move(e));
    }
    m.companion.place = p.place; m.companion.area.clear();
    m.companion.map = p.map; m.companion.mapW = p.mapW; m.companion.mapH = p.mapH;
    m.companion.markerX = p.markerX; m.companion.markerY = p.markerY;
    // (a bag's items, when the page has its own: those the GBA games read live are left as they are otherwise)
    if (!p.bag.empty())
    {
        m.companion.bag.clear();
        for (const ItemCard& d : p.bag) { Menu::CompanionView::BagItem e; e.name = d.name; e.desc = d.desc; e.pocket = d.pocket; e.quantity = d.quantity; e.icon = d.icon; e.usable = d.usable; m.companion.bag.push_back(std::move(e)); }
    }
    m.companion.party.clear();
    for (const MonCard& d : p.mons)
    {
        Menu::CompanionView::Mon e;
        e.name = d.name; e.item = d.item; e.level = d.level; e.hp = d.hp; e.maxHp = d.maxHp; e.status = d.status; e.egg = d.egg;
        e.icon = d.icon; e.iconW = d.iconW; e.iconH = d.iconH; e.type1 = d.type1; e.type2 = d.type2; e.nature = d.nature; e.ability = d.ability; e.pokerus = d.pokerus;
        for (int i = 0; i < 6; i++) { e.stats[i] = d.stats[i]; e.iv[i] = d.iv[i]; e.ev[i] = d.ev[i]; }
        e.eggSteps = d.eggSteps;
        for (const auto& mv : d.moves) e.moves.push_back({ mv.name, mv.type, mv.pp, mv.maxPp });
        m.companion.party.push_back(std::move(e));
    }
    // (Another page: its list from the top.)
    const std::string pk = std::to_string(p.style) + "|" + p.title;
    if (pk != s.pageKey)
    {
        s.drag.active = false;
        s.pageKey = pk;
        m.scroll = 0;
        m.scrollPx = 0;
        m.freeScroll = false;
        m.pickWanted = -1;
    }
    m.selected = std::max(0, std::min(p.selected, (int)m.items.size() - 1));
}
}

namespace
{
Menu::CompanionView::Mon LiveMon(const MonCard& d)
{
    Menu::CompanionView::Mon e;
    e.name = d.name; e.item = d.item; e.level = d.level; e.hp = d.hp; e.maxHp = d.maxHp; e.status = d.status; e.egg = d.egg;
    e.icon = d.icon; e.iconW = d.iconW; e.iconH = d.iconH; e.type1 = d.type1; e.type2 = d.type2; e.nature = d.nature; e.ability = d.ability; e.pokerus = d.pokerus;
    for (int i = 0; i < 6; i++) { e.stats[i] = d.stats[i]; e.iv[i] = d.iv[i]; e.ev[i] = d.ev[i]; }
    for (const auto& mv : d.moves) e.moves.push_back({ mv.name, mv.type, mv.pp, mv.maxPp });
    return e;
}
}

const uint32_t* LiveDraw(const Live& l, int w, int h, int tab, int (*tabRects)[4])
{
    static Canvas c;
    Menu::CompanionView cv;
    cv.battleMapped = true;
    for (const MonCard& m : l.mons) cv.party.push_back(LiveMon(m));
    for (const Live::Pocket& p : l.pockets) cv.pockets.push_back({ p.name, p.stacks, p.total });
    cv.money = l.money;
    cv.place = l.place; cv.map = l.map; cv.mapW = l.mapW; cv.mapH = l.mapH; cv.markerX = l.markerX; cv.markerY = l.markerY;
    cv.seen = l.seen; cv.caught = l.caught; cv.dexTotal = l.dexTotal;
    for (const MonCard& m : l.battle) cv.battle.push_back(LiveMon(m));
    c.Resize(w, h);
    c.x0d = 0; c.y0d = 0; c.x1d = w; c.y1d = h;
    c.backdrop.clear(); // (dark glass, as the DS games' second screen with FROSTED GLASS off)
    Glass::Backdrop(c);
    CompanionWindow(c, cv, std::clamp(tab, 0, 5), tabRects, nullptr, true, !cv.battle.empty());
    for (uint32_t& px : c.px) px |= 0xFF000000u;
    return c.px.data();
}

std::string SlotWhen(const std::string& statePath) { return StateSlots::Local(StateSlots::Friendly(statePath)); }

bool SaveSlotPicture(const std::string& statePath, const uint32_t* argb, int w, int h)
{
    if (!argb || w <= 0 || h <= 0) return false;
    // (256 wide, as the DS games' pictures are; the height by the picture's shape.)
    const int tw = 256, th = std::max(1, std::min(192, (int)((long long)h * tw / w)));
    SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, tw, th, 32, SDL_PIXELFORMAT_ARGB8888);
    if (!s) return false;
    for (int y = 0; y < th; y++)
    {
        uint32_t* row = (uint32_t*)((uint8_t*)s->pixels + (size_t)y * s->pitch);
        const uint32_t* from = argb + (size_t)std::min(h - 1, (int)((long long)y * h / th)) * w;
        for (int x = 0; x < tw; x++) row[x] = from[std::min(w - 1, (int)((long long)x * w / tw))] | 0xFF000000u;
    }
    const bool ok = SDL_SaveBMP(s, (statePath + ".bmp").c_str()) == 0;
    SDL_FreeSurface(s);
    return ok;
}

bool LoadSlotPicture(const std::string& statePath, std::vector<uint32_t>& argb, int& w, int& h)
{
    argb.clear();
    w = h = 0;
    if (!StateSlots::PreviewCurrent(statePath)) return false;
    SDL_Surface* bmp = SDL_LoadBMP((statePath + ".bmp").c_str());
    if (!bmp) return false;
    SDL_Surface* s = SDL_ConvertSurfaceFormat(bmp, SDL_PIXELFORMAT_ARGB8888, 0);
    SDL_FreeSurface(bmp);
    if (!s) return false;
    w = std::min(s->w, 256);
    h = std::min(s->h, 192);
    argb.resize((size_t)w * h);
    for (int y = 0; y < h; y++) memcpy(&argb[(size_t)y * w], (const uint8_t*)s->pixels + (size_t)y * s->pitch, (size_t)w * 4);
    SDL_FreeSurface(s);
    return true;
}

void Frame(const uint32_t* argb, int w, int h)
{
    S().drag.active = false; // a newly opened pause menu starts a new gesture
    State& s = S();
    if (!argb || w <= 0 || h <= 0)
    {
        s.shot.clear();
        s.shotW = s.shotH = 0;
    }
    else
    {
        s.shot.assign(argb, argb + (size_t)w * h);
        for (uint32_t& px : s.shot) px |= 0xFF000000u;
        s.shotW = w;
        s.shotH = h;
    }
    s.shotNew = true;
}

int Update(Page& page, const Input& in, int& dir)
{
    Sync(page);
    MenuInput mi;
    mi.up = in.up; mi.down = in.down; mi.left = in.left; mi.right = in.right; mi.accept = in.accept; mi.back = in.back;
    const int hit = S().menu.Update(mi, dir);
    page.selected = S().menu.selected;
    return hit;
}

void Tap(Page& page, int x, int y, Input& out, int& slider, int& pick)
{
    Sync(page);
    Menu& m = S().menu;
    MenuInput mi;
    slider = -1;
    m.pickWanted = -1;
    m.Tap(x, y, mi, slider);
    pick = m.pickWanted;
    m.pickWanted = -1;
    page.selected = m.selected;
    out.up = mi.up; out.down = mi.down; out.left = mi.left; out.right = mi.right; out.accept = mi.accept; out.back = mi.back;
}

void CancelTouch() { S().drag.active = false; }

void Touch(Page& page, TouchPhase phase, int64_t finger, int x, int y, Input& out, int& slider, int& pick)
{
    Sync(page);
    State& s = S();
    Menu& m = s.menu;
    slider = pick = -1;
    if (s.drag.active)
    {
        if (finger != s.finger) return;
        const int threshold = std::max(12, s.canvas.h / 60);
        if (m.style == 1)
        {
            if (s.drag.Move(y, threshold, m.scrollPx)) m.freeScroll = true;
        }
        else
        {
            int pixels = 0;
            if (s.drag.Move(y, threshold, pixels) && m.drawnLineH > 0)
            {
                m.scroll = std::max(0, pixels / m.drawnLineH);
                m.freeScroll = true;
            }
        }
        if (phase == TOUCH_UP && s.drag.End()) Tap(page, x, y, out, slider, pick);
        return;
    }
    if (phase != TOUCH_DOWN) return;
    const bool settingsRows = m.style == 1 && !m.keyGrid && !m.slotGrid;
    const bool plainList = m.style == 0 && m.columns == 0 && m.drawnLineH > 0 && m.ItemAt(x, y) != -2;
    if (settingsRows || plainList)
    {
        s.drag.Begin(y, m.style == 1 ? m.scrollPx : m.scroll * m.drawnLineH);
        s.finger = finger;
    }
    else Tap(page, x, y, out, slider, pick);
}

const uint32_t* Draw(const Page& page, int w, int h, bool& changed)
{
    State& s = S();
    Sync(page);
    Canvas& c = s.canvas;
    const bool resized = c.w != w || c.h != h;
    c.Resize(w, h);
    if (resized || s.shotNew)
    {
        s.shotNew = false;
        if (s.shotW == w && s.shotH == h && !s.shot.empty())
        {
            Glass::MakeBackdrop(c.backdrop, s.shot.data(), w, h);
            c.sharp = s.shot;
        }
        else
        {
            c.backdrop.assign(1, 0); // (nothing to blur: the game darkened)
            c.sharp.clear();
        }
        s.key.clear();
    }
    std::string key = std::to_string(w) + "x" + std::to_string(h) + "|" + std::to_string(page.style) + "|" + std::to_string(page.icon) + "|" +
        std::to_string(page.tall) + "|" + page.title + "|" + page.hint + "|" + page.note + "|" + page.headerNote + "|" +
        std::to_string(s.menu.selected) + "|" + std::to_string(s.menu.scrollPx) + "|" + std::to_string(UiLang::lang) + "|" + std::to_string(page.touchRows) + "|k" + page.keyText;
    for (const Item& it : page.items)
        key += "|" + it.label + "=" + it.value + "," + std::to_string(it.kind) + "," + std::to_string(it.choice) + "," + std::to_string(it.slider) + "," +
               std::to_string(it.disabled) + "," + it.sub + "," + it.desc + "," + std::to_string(it.thumb.size()) + "," +
               std::to_string(it.thumb.empty() ? 0u : it.thumb[it.thumb.size() / 2]) + "," + std::to_string(it.dexCard) + "," + std::to_string(it.monCard);
    for (const DexCard& d : page.dex) key += "|d" + std::to_string(d.id) + "," + std::to_string(d.pic.size());
    key += "|p" + page.place + std::to_string(page.map.size()) + "," + std::to_string(page.markerX);
    for (const MonCard& d : page.mons) key += "|m" + d.name + "," + std::to_string(d.hp) + "," + std::to_string(d.level);
    for (const ItemCard& d : page.bag) key += "|i" + d.name + "," + std::to_string(d.quantity);
    changed = key != s.key;
    if (changed)
    {
        s.key = key;
        std::fill(c.px.begin(), c.px.end(), 0u);
        c.x0d = 0; c.y0d = 0; c.x1d = w; c.y1d = h;
        s.menu.Draw(c, page.title, page.hint, page.note);
        // (Drawing can move the list to keep the chosen row in view: the next key then says so.)
    }
    return c.px.data();
}
}

// FULLDEX NAV for the GBA games (gba_glass.h): the DS games' own drawing, kept until something on it changes.
#include "fulldex_nav.h"
namespace GbaGlass
{
namespace
{
struct NavPicture { Canvas c; std::string key; };
NavPicture& NavWatch() { static NavPicture p; return p; }
NavPicture& NavCounter() { static NavPicture p; return p; }
// Where the watch goes: as the DS games place it (FdNav::Place; centre: the touch controls are up).
FdNav::Geo NavPlace(const Nav& nav, int w, int h) { return FdNav::Place(w, h, nav.centre, nav.style); }
}
const uint32_t* NavDraw(const Nav& nav, int w, int h, bool& changed)
{
    NavPicture& p = NavWatch();
    const FdNav::Geo g = NavPlace(nav, w, h);
    FdNav::State s;
    s.open = true;
    s.sel = nav.sel;
    s.count = nav.count;
    char clock[8] = "--:--";
    const time_t now = time(nullptr);
    if (const tm* t = localtime(&now)) snprintf(clock, sizeof clock, "%02d:%02d", t->tm_hour, t->tm_min);
    std::string key = std::to_string(w) + "x" + std::to_string(h) + "|" + std::to_string(nav.style) + "|" + std::to_string(nav.centre) + "|" +
                      std::to_string(nav.sel) + "|" + std::to_string(nav.count) + "|" + clock + "|" + nav.hint + "|" + std::to_string(UiLang::lang);
    for (int i = 0; i < FdNav::APPS; i++) { key += nav.dim[i] ? "|1" : "|0"; key += nav.label[i]; }
    changed = key != p.key || p.c.w != w || p.c.h != h;
    if (changed)
    {
        p.c.Resize(w, h);
        p.c.Clear();
        FdNav::Draw(p.c, g, s, nav.dim, nav.label, nav.hint, nav.style);
        p.key = key;
    }
    return p.c.px.data();
}
int NavHit(const Nav& nav, int w, int h, int x, int y)
{
    return FdNav::Hit(NavPlace(nav, w, h), x, y);
}
const uint32_t* NavCount(int count, int w, int h, bool& changed, const char* unit)
{
    NavPicture& p = NavCounter();
    const std::string key = std::to_string(w) + "x" + std::to_string(h) + "|" + std::to_string(count);
    changed = key != p.key || p.c.w != w || p.c.h != h;
    if (changed)
    {
        p.c.Resize(w, h);
        p.c.Clear();
        FdNav::DrawCount(p.c, w, h, count, 0, unit);
        p.key = key;
    }
    return p.c.px.data();
}
}
