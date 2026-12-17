// Boundless Black 2 in a battle, in the overworld and in the Companion, ROM-free: synthetic screens
// (pixels and layer flags) and a synthetic memory. Build with C++17 and SDL2, run with
// SDL_VIDEODRIVER=dummy.
#include "gpucompose.h"
#include "gen5strip.h"
#include "companion_rom.h"
#include "gamecode.h"
#include "bb2_mega_camera.h"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <vector>

using namespace Companion;

struct Screen
{
    std::vector<uint32_t> px = std::vector<uint32_t>(256 * 192, 0xFF383838);
    std::vector<uint8_t> fl = std::vector<uint8_t>(256 * 192, 0x00); // (the backdrop)
    void Fill(int x0, int y0, int x1, int y1, uint32_t c, uint8_t layer)
    {
        for (int y = y0; y <= y1; y++)
            for (int x = x0; x <= x1; x++) { px[y * 256 + x] = 0xFF000000 | c; fl[y * 256 + x] = layer; }
    }
    ScreenImage Image() const { return { px.data(), fl.data() }; }
};

static int Count(const Scene& sc, int screen, int sx, int sy, int sw, int sh)
{
    int n = 0;
    for (const Element& e : sc.items) n += e.screen == screen && e.sx == sx && e.sy == sy && e.sw == sw && e.sh == sh && e.alpha;
    return n;
}
// (A drawn piece: not a TouchArea, which is laid over its button not drawn.)
static const Element* Find(const Scene& sc, int screen, int sx, int sy, int sw, int sh)
{
    for (const Element& e : sc.items)
        if (e.screen == screen && e.sx == sx && e.sy == sy && e.sw == sw && e.sh == sh && e.alpha) return &e;
    return nullptr;
}

// The hack's Mega Evolution button: its Key Stone on BG2 below the moves, at the right end of them.
static void MegaButton()
{
    Screen top, touch;
    // The moves two by two (BG1) with the backdrop between them and at the sides; back below (BG0).
    touch.Fill(2, 34, 125, 77, 0x303030, LAYER_BG1);
    touch.Fill(130, 34, 253, 77, 0x303030, LAYER_BG1);
    touch.Fill(2, 82, 125, 125, 0x303030, LAYER_BG1);
    touch.Fill(130, 82, 253, 125, 0x303030, LAYER_BG1);
    touch.Fill(176, 150, 255, 190, 0x20A2FB, LAYER_BG0);
    ScreenImage none[2] = { top.Image(), touch.Image() };
    assert(Gen5Strip::Black2Mega(none[1]) == -1);
    Scene plain;
    Gen5Strip::Black2(plain, 290, none, true, {});
    assert(!Count(plain, 1, 112, 144, 32, 32) && !plain.black2MegaShown);
    touch.Fill(114, 146, 141, 173, 0x9A9A9A, LAYER_BG2);
    ScreenImage screens[2] = { top.Image(), touch.Image() };
    assert(Gen5Strip::Black2Mega(screens[1]) == 112);
    Scene sc;
    Gen5Strip::Black2(sc, 290, screens, true, {});
    const Element* key = Find(sc, 1, 112, 144, 32, 32);
    assert(sc.black2MegaShown);
    assert(key && !(key->drop & LAYER_BG2) && (key->drop & LAYER_BACKDROP) && (key->drop & LAYER_BG1));
    const Element* moves = Find(sc, 1, 0, 32, 256, 96);
    assert(moves);
    // (Right of the moves, inside the view.)
    assert(key->dx > moves->dx + 256 * moves->scale && key->dx + 32 * key->scale <= 290);
    // (Keep the move/target geometry the same when the game is already polling for a target:
    // the prior move menu's stone can still be present in the background.)
    Scene targeting;
    Gen5Strip::Black2(targeting, 290, screens, true, {}, true, true);
    assert(!Count(targeting, 1, 112, 144, 32, 32) && !targeting.black2MegaShown);
    const Element* targets = Find(targeting, 1, 0, 32, 256, 96);
    const Element* plainMoves = Find(plain, 1, 0, 32, 256, 96);
    assert(targets && plainMoves && targets->dx == plainMoves->dx && targets->scale == plainMoves->scale);
    // A double battle's: 32 pixels right.
    Screen twin = touch;
    twin.Fill(114, 146, 141, 173, 0x383838, 0x00);
    twin.Fill(146, 146, 173, 173, 0x9A9A9A, LAYER_BG2);
    assert(Gen5Strip::Black2Mega(twin.Image()) == 144);
}

static void MegaNavigation()
{
    using Nav = Gen5Strip::Black2MegaNav;
    Screen touch;
    auto rightEdge = [&] { return Gen5Strip::Black2MegaAtRightEdge(touch.px.data()); };
    assert(!rightEdge());
    touch.Fill(2, 34, 4, 44, 0xC31028, LAYER_OBJ); // The left move's brackets.
    touch.Fill(157, 47, 167, 50, 0xEFEFEF, LAYER_OBJ); // A move exists to the right.
    assert(!rightEdge());
    touch.Fill(157, 47, 167, 50, 0x383838, LAYER_BG1); // No right move in this row.
    assert(rightEdge());
    touch.Fill(2, 34, 4, 44, 0x383838, LAYER_BG1);
    touch.Fill(251, 82, 253, 92, 0xC31028, LAYER_OBJ);
    assert(rightEdge()); // Bottom row's rightmost move.

    Nav nav;
    assert(nav.Update(Nav::Right, false, true, false) == Nav::Right);
    assert(nav.Update(Nav::Right, true, true, false) == Nav::Right); // Not a fresh press.
    nav.Update(0, true, true, false);
    assert(nav.Update(Nav::Right, true, false, false) == Nav::Right && !nav.focused);
    nav.Update(0, true, true, false);
    assert(nav.Update(Nav::Right, true, true, false) == 0 && nav.focused);
    assert(nav.Update(Nav::A, true, true, false) == Nav::Y);
    assert(nav.Update(Nav::A, true, true, false) == 0);
    assert(nav.Update(Nav::Left | Nav::A, true, true, false) == 0 && !nav.focused);
    assert(nav.Update(Nav::Left | Nav::A, false, false, false) == 0);
    nav.Update(0, true, true, false);
    assert(nav.Update(Nav::A, true, true, false) == Nav::A);
    assert(nav.Update(Nav::Y, true, true, false) == Nav::Y);
    assert(nav.Update(Nav::Right, true, true, false) == 0 && nav.focused);
    assert(nav.Update(Nav::B, true, true, false) == Nav::B && !nav.focused);
    assert(nav.Update(Nav::Right, true, true, false) == 0 && nav.focused);
    assert(nav.Update(0, true, true, true) == 0 && !nav.focused);
}

// TERRAIN and WEATHER: sprites over the command menu's Ball, in the view's corner instead; the right
// one's tab end, under the cursor's bracket on FIGHT!, from the copy kept without it.
static void FieldEffects()
{
    Screen touch;
    touch.Fill(0, 16, 255, 191, 0xA21020, LAYER_BG1);
    touch.Fill(163, 20, 202, 52, 0xE3D361, LAYER_OBJ);
    touch.Fill(211, 20, 250, 52, 0x204979, LAYER_OBJ);
    touch.Fill(239, 20, 248, 27, 0xF3F3FB, LAYER_OBJ); // (the end of the right one's word)
    std::vector<uint32_t> keptPixels(256 * 192, 0);
    Gen5Strip::KeptTab kept{ keptPixels.data(), 7 };
    Scene sc;
    const float w = Gen5Strip::Black2FieldEffects(sc, touch.Image(), -20, 2, 0.75f, &kept);
    assert(std::abs(w - 88 * 0.75f) < 0.01f);
    const Element* left = Find(sc, 1, 163, 20, 40, 33);
    const Element* right = Find(sc, 1, 211, 20, 40, 33);
    assert(left && right && left->dx == -20 && std::abs(right->dx - (-20 + 48 * 0.75f)) < 0.01f);
    assert(left->drop & LAYER_BG1 && !(left->drop & LAYER_OBJ));
    assert(kept.valid && (keptPixels[24 * 256 + 245] & 0xFFFFFF) == 0xF3F3FB && keptPixels[24 * 256 + 205] == 0);
    // The bracket over it: the tab's end from the kept copy (screen 7), the rest live; the corner below
    // the end from the kept copy too, the tab's own there, the kept one's where the bracket's outline
    // (0x282828) is over it.
    touch.Fill(241, 22, 255, 28, 0xC31028, LAYER_OBJ);
    touch.Fill(248, 29, 250, 31, 0x282828, LAYER_OBJ);
    touch.Fill(246, 40, 246, 40, 0x123456, LAYER_OBJ);
    Scene over;
    Gen5Strip::Black2FieldEffects(over, touch.Image(), 0, 2, 1.0f, &kept);
    assert(Find(over, 1, 211, 20, 28, 33) && Find(over, 1, 239, 29, 7, 24) && !Find(over, 1, 246, 29, 5, 24));
    const Element* corner = Find(over, 7, 246, 29, 5, 24);
    assert(corner && corner->keys[0] == 0xFF00FF);
    assert((keptPixels[30 * 256 + 249] & 0xFFFFFF) == 0x204979 && (keptPixels[40 * 256 + 246] & 0xFFFFFF) == 0x123456);
    const Element* end = Find(over, 7, 239, 20, 12, 9);
    assert(end && end->keys[0] == 0xFF00FF && !Find(over, 1, 211, 20, 40, 33));
    // Drawn from that image by both compositors: its white, not the bracket's red.
    Screen top;
    ScreenImage screens[8] = { top.Image(), touch.Image(), {}, {}, {}, {}, {}, { keptPixels.data(), nullptr } };
    Scene shown;
    shown.items = { FillRect(0, 0, 256, 192, 0x000000), *end };
    const MergedView view = MergedMakeView(512, 384);
    std::vector<uint32_t> cpu;
    MergedCompose(shown, screens, 512, 384, cpu, false, nullptr);
    const int x = (int)(view.originX + (end->dx + 6.5f * end->scale) * view.unit), y = (int)(view.originY + (end->dy + 4.5f * end->scale) * view.unit);
    assert((cpu[y * 512 + x] & 0xFFFFFF) == 0xF3F3FB);
    SDL_Surface* surface = SDL_CreateRGBSurfaceWithFormat(0, 512, 384, 32, SDL_PIXELFORMAT_ARGB8888);
    SDL_Renderer* renderer = SDL_CreateSoftwareRenderer(surface);
    assert(surface && renderer);
    {
        GpuCompositor compositor(renderer);
        compositor.Draw(shown, screens, 512, 384, false, nullptr);
        SDL_RenderPresent(renderer);
        const auto* row = reinterpret_cast<const uint32_t*>(static_cast<const uint8_t*>(surface->pixels) + y * surface->pitch);
        assert((row[x] & 0xFFFFFF) == 0xF3F3FB);
    }
    SDL_DestroyRenderer(renderer);
    SDL_FreeSurface(surface);
    // Another word there than the one kept: its end left dark, the bracket not drawn.
    touch.Fill(214, 21, 220, 26, 0x616161, LAYER_OBJ);
    Scene other;
    Gen5Strip::Black2FieldEffects(other, touch.Image(), 0, 2, 1.0f, &kept);
    assert(!Find(other, 7, 239, 20, 12, 9));
    bool dark = false;
    for (const Element& e : other.items) dark |= e.screen == -1 && e.keys[0] == 0x202020;
    assert(dark);
    // Nothing there (Black 2's own command menu): nothing drawn.
    Screen plain;
    plain.Fill(0, 16, 255, 191, 0xA21020, LAYER_BG1);
    Scene empty;
    assert(Gen5Strip::Black2FieldEffects(empty, plain.Image(), 0, 2, 1.0f, &kept) == 0 && empty.items.empty());
}

// The strip's FIGHT! brackets: the right ones turned over from the left ones while a box is under them.
static void FightBrackets()
{
    Screen top, touch;
    touch.Fill(30, 140, 50, 175, 0xFBCB28, LAYER_BG0);
    touch.Fill(118, 150, 136, 185, 0x20A2FB, LAYER_BG0);
    touch.Fill(206, 140, 226, 175, 0x71DB30, LAYER_BG0);
    for (int x : { 2, 253 })
        for (int y : { 22, 138 }) touch.Fill(x, y, x, y, 0xC31028, LAYER_OBJ);
    auto bracketAt = [](const Scene& sc, int sx, bool flipped) {
        for (const Element& e : sc.items)
            if (e.screen == 1 && e.sx == sx && e.sy == 21 && e.sw == 16 && e.sh == 16 && e.flipX == flipped) return true;
        return false;
    };
    ScreenImage plain[2] = { top.Image(), touch.Image() };
    Scene before;
    Gen5Strip::Black2(before, 290, plain, false, {});
    assert(bracketAt(before, 1, false) && bracketAt(before, 239, false));
    touch.Fill(211, 20, 250, 52, 0x204979, LAYER_OBJ);
    ScreenImage withBox[2] = { top.Image(), touch.Image() };
    Scene after;
    Gen5Strip::Black2(after, 290, withBox, false, {});
    assert(bracketAt(after, 1, false) && bracketAt(after, 1, true) && !bracketAt(after, 239, false));
}

// Pokestar Studios: the command menu's SCENARIO and RETIRE (longer labels than BAG's and RUN's, told
// by SCENARIO's purple), a film's SCENE banner (sprites across the screen) not taken for a double
// battle's boxes, the choice of lines whole, and a film played in the theater told by its letterbox.
static void PokestarStudios()
{
    // The command menu as FightBrackets has it, with BAG's yellow or SCENARIO's purple.
    for (bool studio : { false, true })
    {
        Screen top, touch;
        touch.Fill(30, 140, 50, 175, studio ? 0xC371FB : 0xFBCB28, LAYER_BG0);
        touch.Fill(118, 150, 136, 185, 0x20A2FB, LAYER_BG0);
        touch.Fill(206, 140, 226, 175, 0x71DB30, LAYER_BG0);
        assert(Gen5Strip::Black2IsStudio(touch.Image()) == studio);
        ScreenImage screens[2] = { top.Image(), touch.Image() };
        Scene sc;
        Gen5Strip::Black2(sc, 290, screens, false, {});
        // SCENARIO's label (x 7-67) and RETIRE's (x 109-147) whole, where BAG's and RUN's are shorter
        // (they came out as "ENAR" and "RETIRI").
        assert((Find(sc, 1, 7, 163, 61, 10) != nullptr) == studio && (Find(sc, 1, 109, 175, 39, 10) != nullptr) == studio);
        assert((Find(sc, 1, 23, 163, 32, 10) != nullptr) != studio && (Find(sc, 1, 112, 175, 32, 10) != nullptr) != studio);
    }
    // (Its own words even with BATTLE BUTTONS: SUN AND MOON, which has no SCENARIO.)
    assert(Gen5Strip::Black2StudioCommands().ownWords && !Gen5Strip::Black2Commands().ownWords);

    // A single battle told by its boxes when its setup was not seen (a snapshot loaded mid-battle):
    // the film strip above the foe's box left out, and the SCENE banner across the screen too. It
    // made a double battle of the shoot, the banner and the film strip cut up with the boxes' pieces.
    Screen one;
    std::fill(one.fl.begin(), one.fl.end(), LAYER_3D);
    one.Fill(4, 30, 109, 51, 0x303030, LAYER_BG1);       // the foe's box
    one.Fill(142, 110, 255, 138, 0x303030, LAYER_BG1);   // the player's
    one.Fill(5, 2, 130, 14, 0xF8F8F8, LAYER_OBJ);        // the film strip
    assert(Gen5Strip::BattleKindByBoxes(one.fl.data()) == 1);
    one.Fill(0, 88, 255, 103, 0x000000, LAYER_OBJ);      // SCENE 01
    one.Fill(100, 92, 150, 99, 0xF8F8F8, LAYER_OBJ);
    assert(Gen5Strip::BattleKindByBoxes(one.fl.data()) == 1);
    Screen two;
    std::fill(two.fl.begin(), two.fl.end(), LAYER_3D);
    two.Fill(4, 8, 120, 30, 0x303030, LAYER_BG1);        // a double battle's foes' boxes
    two.Fill(4, 38, 120, 60, 0x303030, LAYER_BG1);
    two.Fill(142, 84, 255, 106, 0x303030, LAYER_BG1);    // and the player's two
    two.Fill(142, 116, 255, 140, 0x303030, LAYER_BG1);
    assert(Gen5Strip::BattleKindByBoxes(two.fl.data()) == 2);

    // The choice of lines is laid out once its bubbles are there: not over the battle's idle Poke
    // Ball (dark, the status bar's white numbers above row 16), black, or bubbles still grey as they
    // fade in from black.
    Screen idle, grey, bubbles;
    idle.Fill(60, 30, 196, 170, 0x404040, LAYER_BG1);
    idle.Fill(4, 2, 120, 12, 0xF8F8F8, LAYER_BG0);
    grey.Fill(0, 0, 255, 191, 0x000000, LAYER_BG0);
    for (int y : { 8, 48, 88, 128 })
    {
        grey.Fill(24, y + 4, 236, y + 27, 0x747880, LAYER_BG1);
        bubbles.Fill(24, y + 4, 236, y + 27, 0xE8F0F8, LAYER_BG1);
    }
    assert(!Gen5Strip::StudioBubblesShown(idle.Image()) && !Gen5Strip::StudioBubblesShown(grey.Image()));
    assert(Gen5Strip::StudioBubblesShown(bubbles.Image()));
    // Two bubbles are enough.
    Screen pair;
    pair.Fill(24, 48, 236, 75, 0xE8F0F8, LAYER_BG1);
    pair.Fill(24, 89, 236, 116, 0xE8F0F8, LAYER_BG1);
    assert(Gen5Strip::StudioBubblesShown(pair.Image()));
    // Once shown, the line picked flashing blue and the others grey still count; the idle Ball not.
    Screen picked;
    picked.Fill(24, 12, 236, 39, 0x60E0F8, LAYER_BG1);
    for (int y : { 50, 91, 130 }) picked.Fill(24, y, 236, y + 27, 0x9098A0, LAYER_BG1);
    assert(!Gen5Strip::StudioBubblesShown(picked.Image()) && Gen5Strip::StudioBubblesShown(picked.Image(), true));
    assert(!Gen5Strip::StudioBubblesShown(idle.Image(), true));

    // The choice of lines: four speech bubbles down the touch screen (rows 8-39, 48-79, 88-119 and
    // 128-159), each whole and a click on it going to it, below the message box they answer. (A
    // battle's question showed rows 33-79 and 80-126 of them: the middle two, cut.)
    for (float width : { 256.0f, 307.2f, 341.3f })
    {
        const Scene lines = StudioLinesScene(width);
        const Element* box = nullptr;
        const Element* bubbles = nullptr;
        for (const Element& e : lines.items)
        {
            if (e.screen == 0) box = &e;
            if (e.screen == 1) bubbles = &e;
        }
        assert(box && bubbles && box->sy == 147 && box->sh == 43 && bubbles->sy == 0 && bubbles->sh == 192);
        assert(box->dy >= -0.01f && box->dy + box->sh * box->scale <= bubbles->dy + 0.01f);
        assert(bubbles->dy + 192 * bubbles->scale <= 192.01f && bubbles->scale >= 0.75f);
        assert(bubbles->dx >= 128 - width / 2 - 0.01f && bubbles->dx + 256 * bubbles->scale <= 128 + width / 2 + 0.01f);
        for (int row : { 8, 39, 48, 79, 88, 119, 128, 159 })
            for (int col : { 30, 128, 230 })
            {
                int tx, ty;
                assert(MergedTouch(lines, bubbles->dx + (col + 0.5f) * bubbles->scale, bubbles->dy + (row + 0.5f) * bubbles->scale, tx, ty));
                assert(tx == col && ty == row);
            }
    }

    // A film played in the theater, letterboxed (Gen5Strip::FilmLetterbox): the backdrop's black over
    // rows 0-7 and 158-191, the scene in 3D between (not its last column, as the game draws it), the
    // subtitles on the lower band; with a cut-in's portraits (sprites) over the scene too. Not a
    // battle (its arena on the top rows, the message box over the bottom ones), nor a fade to black.
    Screen film;
    film.Fill(0, 0, 255, 191, 0x000000, 0x00);
    film.Fill(0, 8, 254, 157, 0x406080, LAYER_3D);
    film.Fill(40, 165, 200, 176, 0xF8F8F8, LAYER_BG1);
    int top = 0, bottom = 0;
    assert(Gen5Strip::FilmLetterbox(film.Image(), top, bottom) && top == 8 && bottom == 158);
    film.Fill(0, 40, 120, 157, 0xE08040, LAYER_OBJ);
    film.Fill(150, 8, 254, 150, 0x60A040, LAYER_OBJ);
    assert(Gen5Strip::FilmLetterbox(film.Image(), top, bottom) && top == 8 && bottom == 158);
    Screen arena, black;
    arena.Fill(0, 0, 255, 191, 0x40A040, LAYER_3D);
    arena.Fill(0, 147, 255, 189, 0x204020, LAYER_BG1);
    black.Fill(0, 0, 255, 191, 0x000000, 0x00);
    assert(!Gen5Strip::FilmLetterbox(arena.Image(), top, bottom) && !Gen5Strip::FilmLetterbox(black.Image(), top, bottom));
}

// The DexNav's search on the touch screen: a panel in the overworld's upper right corner.
static void DexNavSearch()
{
    Screen touch;
    touch.Fill(0, 0, 255, 15, 0x181818, LAYER_BG0);
    touch.Fill(0, 16, 255, 167, 0x303030, LAYER_BG1);
    touch.Fill(4, 17, 251, 87, 0xCBCBCB, LAYER_BG1);
    touch.Fill(5, 18, 250, 86, 0x202020, LAYER_BG1);
    touch.Fill(0, 168, 255, 191, 0x181818, LAYER_BG0);
    Screen top;
    ScreenImage screens[2] = { top.Image(), touch.Image() };
    assert(DexNavSearchShown(screens[1]));
    Scene sc;
    sc.items = { FullScreen(0) };
    DexNavSearchPieces(sc, true, 300, screens);
    assert(sc.items.size() == 6 && sc.items[1].screen == -1 && sc.items[1].border);
    for (int i = 2; i < 6; i++) assert(sc.items[i].screen == 1 && sc.items[i].sw == 256 && sc.items[i].dx + 256 * sc.items[i].scale <= 300);
    // The C-Gear (or anything else): nothing added.
    Screen gear;
    gear.Fill(0, 0, 255, 191, 0x103850, LAYER_BG0);
    screens[1] = gear.Image();
    assert(!DexNavSearchShown(screens[1]));
    Scene world;
    world.items = { FullScreen(0) };
    DexNavSearchPieces(world, true, 300, screens);
    assert(world.items.size() == 1);
}

static void Put16(Bytes& b, size_t at, uint16_t v) { b[at] = (uint8_t)v; b[at + 1] = (uint8_t)(v >> 8); }
static void Put32(Bytes& b, size_t at, uint32_t v) { Put16(b, at, (uint16_t)v); Put16(b, at + 2, (uint16_t)(v >> 16)); }

// A Black 2 hack's later Pokemon in the Companion: the national order, the party and the Pokedex.
static void LaterPokemon()
{
    assert(std::string(OwnCodeHackBase("IMWE")) == "IREO");
    Profile p = ProfileFor(OwnCodeHackBase("IMWE"), 0);
    assert(p.supported && p.gen5 && p.maxSpecies == 649);
    Metadata m;
    m.gen5 = true;
    for (int n = 1; n <= 649; n++) m.gen5National.push_back(n);
    for (int n = 650; n <= 660; n++) m.gen5National.push_back(709 + (n - 649)); // (710-720)
    m.gen5NationalOf.assign(721, 0);
    for (size_t i = 0; i < m.gen5National.size(); i++) m.gen5NationalOf[m.gen5National[i]] = (int)i + 1;
    m.gen5Max = 720;
    m.gen5First = 710;
    assert(m.DexCount(649) == 660 && m.DexSpecies(650) == 710 && m.DexNumber(713) == 653 && m.DexNumber(25) == 25);
    assert(m.InDex(713, 720) && !m.InDex(650, 720) && !m.InDex(700, 720));
    // (Their icons and Pokedex texts where Black 2's end: none while that is not known.)
    std::vector<uint32_t> icon;
    assert(!m.MonIcon(713, false, icon) && m.Description(713).empty());
    m.descriptions.assign(Metadata::black2Texts + 20, "");
    m.descriptions[Metadata::black2Texts + 3] = "LATER";
    m.descriptions[713] = "NOT THIS ONE";
    m.gen5IconBase = Metadata::black2Icons;
    assert(m.Description(713) == "LATER");

    p.maxSpecies = 720;
    p.dexExtra = 0x02208904;
    p.dexExtraState = 0x022087DC;
    p.dexExtraFirst = 710;
    p.dexExtraBytes = 0x9A;
    Bytes ram(4 * 1024 * 1024);
    const uint32_t base = 0x02100000;
    const size_t at = base - 0x02000000;
    Put32(ram, at + p.party, 6);
    Put32(ram, at + p.party + 4, 1);
    {
        // A Pokemon, species 713, unencrypted (as local_companion_data.cpp makes them).
        Bytes b(220);
        Put16(b, 4, 3);
        Put16(b, 8, 713);
        Put16(b, 10, 4);
        Put32(b, 16, 1000);
        Put16(b, 40, 33);
        for (int i = 0; i < 11; i++) Put16(b, 72 + i * 2, 65535);
        Put32(b, 136, 16);
        b[140] = 12;
        Put16(b, 142, 30);
        Put16(b, 144, 40);
        uint16_t sum = 0;
        for (size_t i = 8; i < 136; i += 2) sum += (uint16_t)(b[i] | b[i + 1] << 8);
        Put16(b, 6, sum);
        std::copy(b.begin(), b.end(), ram.begin() + at + p.party + 8);
    }
    Put32(ram, at + p.dex, 0xBEEFCAFE);
    ram[at + p.dex + 8 + (25 - 1) / 8] |= 1 << ((25 - 1) % 8); // (Pikachu caught: Black 2's Pokedex)
    const size_t flags = p.dexExtra - 0x02000000, state = p.dexExtraState - 0x02000000;
    ram[flags + 713 / 8] |= 1 << (713 % 8);                       // (713 caught)
    ram[flags + 2 * 0x9A + 716 / 8] |= 1 << (716 % 8);            // (716 seen, as a female)
    auto reader = [&](uint32_t a, void* out, size_t n) {
        if (!MainRange(a, n)) return false;
        memcpy(out, ram.data() + a - 0x02000000, n);
        return true;
    };
    // (Not loaded: the later Pokemon's flags not read.)
    Snapshot s = Read(p, reader);
    assert(s.ready && s.party.size() == 1 && s.party[0].species == 713);
    assert(s.dexReady && s.caught[25] && !s.caught[713] && !s.seen[716]);
    Put32(ram, state + 4, 1);
    s = Read(p, reader);
    assert(s.caught[25] && s.caught[713] && s.seen[713] && s.seen[716] && !s.caught[716] && !s.seen[714]);
    Put32(ram, state + 8, 1); // (the hack's own error: not read)
    s = Read(p, reader);
    assert(!s.caught[713] && !s.seen[716]);
}

// The Mega Evolution's camera in a triple battle: a synthetic memory with a triple battle's matrices and the
// player's left Pokemon where the turn's camera has it past the screen's left edge (taken from a battle).
struct FakeMemory : Bb2Memory
{
    std::map<uint32_t, uint32_t> words;
    uint32_t stack[64] = {};               // (the processor's stack, at 0x02FE3600)
    uint32_t regs[16] = {};
    uint32_t Read(uint32_t a) override { auto it = words.find(a); return it == words.end() ? 0 : it->second; }
    void Write(uint32_t a, uint32_t v) override { words[a] = v; }
    uint32_t* At(uint32_t a) override { return a >= 0x02FE3600 && a < 0x02FE3700 ? &stack[(a - 0x02FE3600) / 4] : nullptr; }
    uint32_t Reg(int r) override { return regs[r]; }
};

static void MegaCamera()
{
    constexpr uint32_t g = 0x022DA3A8, cam = 0x022E2C90, table = 0x022DC058, work = Bb2MegaCamera::HackWork;
    auto battle = [&](uint32_t style, uint32_t pos) {
        FakeMemory m;
        size_t n;
        const Bb2MegaCamera::CodeWord* code = Bb2MegaCamera::Code(n);
        for (size_t i = 0; i < n; i++) m.words[code[i].at] = code[i].word;
        m.words[Bb2MegaCamera::BtlvGlobal] = g;
        m.words[g + 0x1BC] = style;
        m.words[g + 0x19C] = cam;
        m.words[g + 0x190] = table;
        const uint32_t mtx[12] = { 0xEEC, 0xFFFFFEC1, 0x5A4, 0, 0xFA0, 0x374, 0xFFFFFA39, 0xFFFFFCC8, 0xE92, 0xFFFFFFF9, 0xFFFFD759, 0xFFFEC701 };
        const uint32_t proj[16] = { 0x335A, 0, 0, 0, 0, 0x4555, 0, 0, 0, 0, 0xFFFFEFF0, 0xFFFFF000, 0, 0, 0xFFFFDFF0, 0 };
        for (int i = 0; i < 12; i++) m.words[Bb2MegaCamera::CameraMtx + 4 * i] = mtx[i];
        for (int i = 0; i < 16; i++) m.words[Bb2MegaCamera::ProjMtx + 4 * i] = proj[i];
        // The player's left Pokemon (position 2) and middle one (4): their sprites' places in the arena.
        const uint32_t sprites[2][4] = { { 2, 0xFFFFC000, 0x666, 0x7000 }, { 4, 0xC00, 0x666, 0x4C00 } };
        for (int i = 0; i < 2; i++)
        {
            const uint32_t entry = table + 8 + 0x5C * i, mcss = 0x0231CCC4 + 0x1000 * i;
            m.words[entry] = mcss;
            m.words[entry + 0x48] = sprites[i][0];
            for (int k = 0; k < 3; k++) m.words[mcss + 0xE0 + 4 * k] = sprites[i][1 + k];
        }
        // The game's camera for position 2 in a triple battle and in a double one.
        const uint32_t triple[6] = { 0x1B33, 0x6333, 0x144CD, 0xFFFFB000, 0x219A, 0x3000 }, dbl[6] = { 0x2B33, 0x5333, 0x114CD, 0xFFFFC000, 0x119A, 0 };
        for (int k = 0; k < 6; k++)
        {
            m.words[Bb2MegaCamera::TripleCameras[k / 3] + 4 * (k % 3)] = triple[k];
            m.words[Bb2MegaCamera::DoubleCameras[k / 3] + 4 * (k % 3)] = dbl[k];
        }
        // The camera where every turn starts, still.
        const uint32_t start[6] = { 0x6B33, 0x6B33, 0x114CD, 0, 0x299A, 0 };
        for (int k = 0; k < 6; k++) m.words[cam + 0x18 + 4 * k] = m.words[cam + 0x30 + 4 * k] = start[k];
        m.words[work + 0x14] = pos;
        return m;
    };

    // A triple battle, the player's left Pokemon: the camera moves to it as the effect starts, and the place kept
    // for the sphere is forgotten while it moves.
    FakeMemory m = battle(2, 2);
    Bb2MegaCamera fix;
    fix.Init("IMWE", &m);
    fix.DoFrame();
    assert(m.Read(cam + 0x14) == 0);
    m.words[work + 0x10] = 1;
    m.words[work + 0x20] = 1;
    fix.DoFrame();
    assert((m.Read(cam + 0x14) & 3) == 3);
    assert(m.Read(cam + 0x30) == 0x1B33 && m.Read(cam + 0x3C) == 0xFFFFB000 && m.Read(cam + 0x44) == 0x3000);
    assert((int32_t)m.Read(cam + 0x48) == (0x1B33 - 0x6B33) / 24 && (int32_t)m.Read(cam + 0x5C) == 0x3000 / 24);
    assert(m.Read(work + 0x20) == 0);
    // Once it has stopped, the place worked out then is kept.
    m.words[cam + 0x14] = 0;
    m.words[work + 0x20] = 1;
    fix.DoFrame();
    assert(m.Read(work + 0x20) == 1);
    // The hack's move back meanwhile stays where the camera is, and is made once the effect is over.
    m.regs[1] = 0x02FE3684;
    m.regs[2] = 0x02FE3678;
    const uint32_t back[6] = { 0x6B33, 0x6B33, 0x114CD, 0, 0x299A, 0 };
    for (int k = 0; k < 3; k++) { *m.At(0x02FE3684 + 4 * k) = back[k]; *m.At(0x02FE3678 + 4 * k) = back[3 + k]; }
    Bb2MegaCamera::MoveTo(&fix);
    assert(*m.At(0x02FE3684) == 0x1B33 && *m.At(0x02FE3688) == 0x6333 && *m.At(0x02FE3678) == 0xFFFFB000 && *m.At(0x02FE3680) == 0x3000);
    m.words[work + 0x10] = 0;
    fix.DoFrame();
    assert((m.Read(cam + 0x14) & 3) == 3 && m.Read(cam + 0x30) == 0x6B33 && m.Read(cam + 0x38) == 0x114CD && m.Read(cam + 0x40) == 0x299A);
    // After it, a move of the hack's is its own.
    m.words[cam + 0x14] = 0;
    *m.At(0x02FE3684) = 0x1234;
    Bb2MegaCamera::MoveTo(&fix);
    assert(*m.At(0x02FE3684) == 0x1234);

    // A double battle, the player's left Pokemon (16 pixels in from the edge there): moved to with the double battle's camera.
    FakeMemory d = battle(1, 2);
    Bb2MegaCamera fixD;
    fixD.Init("IMWE", &d);
    d.words[work + 0x10] = 1;
    fixD.DoFrame();
    assert((d.Read(cam + 0x14) & 3) == 3 && d.Read(cam + 0x30) == 0x2B33 && d.Read(cam + 0x3C) == 0xFFFFC000);

    // Nothing is done: for the middle Pokemon (near the screen's middle), in a single battle, without the hack's
    // code, or for another game.
    for (int c = 0; c < 4; c++)
    {
        FakeMemory o = battle(c == 1 ? 0 : 2, c == 0 ? 4 : 2);
        if (c == 2) o.words[0x023CF8E8] = 0;
        Bb2MegaCamera other;
        other.Init(c == 3 ? "IREO" : "IMWE", &o);
        o.words[work + 0x10] = 1;
        o.words[work + 0x20] = 1;
        other.DoFrame();
        assert(o.Read(cam + 0x14) == 0 && o.Read(cam + 0x30) == 0x6B33 && o.Read(work + 0x20) == 1);
    }
}

// Black 2's trainer cut-ins: the room as a still picture, darkened (or washed out), a band in 3D across it. Beside
// the screen, the held room changed as the picture is, and on the band's rows the band the 3D draws across the view.
static void CutInSides()
{
    const int outW = 1280, outH = 800, w = 307, h = 192;
    std::vector<uint32_t> held((size_t)w * h), live((size_t)w * h, 0), top(256 * 192);
    std::vector<uint8_t> flags(256 * 192, LAYER_BG2);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            held[(size_t)y * w + x] = 0xFF000000u | (uint32_t)(90 + x % 120) << 16 | (uint32_t)(60 + y % 100) << 8 | 140;
    const MergedView v = MergedMakeView(outW, outH);
    auto worldAt = [&](int sx, int sy) {
        const int wx = std::clamp((int)MergedWideX(v.originX + (sx + 0.5f) * v.unit, w, outW, outH), 0, w - 1);
        const int wy = std::clamp((int)((v.originY + (sy + 0.5f) * v.unit) * h / outH), 0, h - 1);
        return held[(size_t)wy * w + wx];
    };
    // Each colour a share f of the way to black (dark) or to white.
    auto change = [](uint32_t c, double f, bool dark) {
        uint32_t o = c & 0xFF000000u;
        for (int sh = 0; sh <= 16; sh += 8)
        {
            const double ch = (c >> sh) & 0xFF;
            o |= (uint32_t)std::lround(dark ? ch * (1 - f) : ch + (255 - ch) * f) << sh;
        }
        return o;
    };
    auto near = [](uint32_t a, uint32_t b) {
        for (int sh = 0; sh <= 24; sh += 8)
            if (std::abs((int)((a >> sh) & 0xFF) - (int)((b >> sh) & 0xFF)) > 3) return false;
        return true;
    };
    WideImage heldImage, liveImage;
    heldImage.pixels = held.data();
    heldImage.w = liveImage.w = w;
    heldImage.h = liveImage.h = h;
    heldImage.held = 1;
    liveImage.pixels = live.data();
    const ScreenImage topImage = { top.data(), flags.data() };
    std::vector<uint32_t> out;

    // Darkened to 40%, the band on rows 80 to 111 (opaque 3D, across the whole view as the 3D draws it), sparks on
    // rows 130 to 133 (see-through 3D, half way).
    for (int y = 0; y < 192; y++)
        for (int x = 0; x < 256; x++)
            top[y * 256 + x] = change(worldAt(x, y), 0.6, true);
    for (int y = 80; y < 112; y++)
        for (int x = 0; x < 256; x++)
        {
            top[y * 256 + x] = 0xFFD02020u;
            flags[y * 256 + x] = LAYER_3D;
        }
    for (int x = 0; x < w; x++)
        for (int y = 80; y < 112; y++) live[(size_t)y * w + x] = 0xFFD02020u;
    for (int y = 130; y < 134; y++)
    {
        for (int x = 0; x < 256; x++) flags[y * 256 + x] = LAYER_3D;
        for (int x = 0; x < w; x++) live[(size_t)y * w + x] = 0x80FFFF00u;
    }
    const uint32_t* px = MergedHeldWorldSides(heldImage, liveImage, topImage, true, outW, outH, out);
    assert(px);
    for (int y : { 20, 170 })
        for (int x : { 5, 300 }) assert(near(px[(size_t)y * w + x], change(held[(size_t)y * w + x], 0.6, true)));
    assert(px[90 * w + 5] == 0xFFD02020u && px[90 * w + 300] == 0xFFD02020u);
    // (The sparks blended over the darkened room: half way to their yellow.)
    for (int x : { 5, 300 })
    {
        const uint32_t d = change(held[(size_t)131 * w + x], 0.6, true);
        uint32_t want = 0xFF000000u;
        for (int sh = 0; sh <= 16; sh += 8) want |= ((((0xFFFF00u >> sh) & 0xFF) * 0x80 + ((d >> sh) & 0xFF) * 0x7F + 127) / 255) << sh;
        assert(near(px[(size_t)131 * w + x], want));
    }
    // With the 3D behind the picture, none of it beside the screen.
    px = MergedHeldWorldSides(heldImage, liveImage, topImage, false, outW, outH, out);
    assert(px && near(px[90 * w + 5], change(held[90 * w + 5], 0.6, true)));

    // Washed out halfway to white, without a band.
    std::fill(flags.begin(), flags.end(), LAYER_BG2);
    for (int y = 0; y < 192; y++)
        for (int x = 0; x < 256; x++)
            top[y * 256 + x] = change(worldAt(x, y), 0.5, false);
    px = MergedHeldWorldSides(heldImage, liveImage, topImage, true, outW, outH, out);
    assert(px && near(px[50 * w + 10], change(held[50 * w + 10], 0.5, false)));

    // The picture as the world is (a door's, as it zooms): the held world as it is.
    for (int y = 0; y < 192; y++)
        for (int x = 0; x < 256; x++)
            top[y * 256 + x] = worldAt(x, y);
    assert(!MergedHeldWorldSides(heldImage, liveImage, topImage, false, outW, outH, out));
}

// Black 2's badge: the badge, its glow and rings in see-through 3D over a picture of the field. The view stays 4:3
// while the rings cross the screen's edges (and while the picture's edges are one colour, once 4:3); the bars beside
// it are the picture's, not the 3D's; over the world, the screen's see-through 3D is the screen's own (blended with
// the picture) where the world's is see-through too, and the world's is shown over black.
static void BadgeSeeThrough()
{
    std::vector<uint32_t> px(256 * 192, 0xFF000000u);
    std::vector<uint8_t> flags(256 * 192, LAYER_BG2);
    std::vector<uint8_t> flat(192 * 2, 2);
    std::vector<uint16_t> blend(192 * 2, 16);
    std::vector<uint32_t> edge(192 * 2, 0);
    Scene scene;
    scene.wide = true;
    scene.items = { FullScreen(0) };
    ScreenImage screens[2] = { { px.data(), flags.data(), edge.data(), blend.data(), flat.data() }, { px.data(), flags.data() } };
    // A ring over the picture's edges on every row: see-through 3D (alpha 10) over it.
    for (int y = 0; y < 192; y++)
        for (int side = 0; side < 2; side++)
        {
            flags[y * 256 + (side ? 255 : 0)] = 0x40 | 10;
            flat[y * 2 + side] = melonDS::SsrEdgeSeeThrough;
            blend[y * 2 + side] = 16 << 8;
        }
    assert(MergedEdgesArePicture(scene, screens));
    // The picture's edges all of one colour (the dark gym): a picture only once the view is 4:3 for it.
    for (int y = 0; y < 192; y++)
        for (int side = 0; side < 2; side++)
        {
            flags[y * 256 + (side ? 255 : 0)] = LAYER_BG2;
            flat[y * 2 + side] = 3;
            blend[y * 2 + side] = 16;
        }
    assert(!MergedEdgesArePicture(scene, screens) && MergedEdgesArePicture(scene, screens, false, false, true));

    // The calm bars: the picture's black, not the white 3D over half of each edge's columns.
    for (int y = 0; y < 192; y++)
        for (int k = 0; k < 4; k++)
            for (int x : { k, 255 - k })
            {
                px[y * 256 + x] = 0xFFFFFFFFu;
                flags[y * 256 + x] = 0x40 | 31;
            }
    uint32_t left[192], right[192];
    MergedNarrowBars(screens[0], left, right, true);
    assert(left[96] == 0xFF000000u && right[10] == 0xFF000000u);
    MergedNarrowBars(screens[0], left, right, false); // (not calm: as the screen shows them)
    assert(left[96] != 0xFF000000u);

    // Over the world.
    WideImage wide;
    wide.liveOver = true;
    assert(MergedKeepSeeThrough(wide, 0x40 | 10, 0x80FFFFFFu, 100, 100));
    assert(MergedKeepSeeThrough(wide, 0x40 | 10, 0, 100, 100));
    assert(!MergedKeepSeeThrough(wide, 0x40 | 10, 0xFFFFFFFFu, 100, 100)); // (the world's opaque there: its own)
    assert(!MergedKeepSeeThrough(wide, 0x40 | 31, 0x80FFFFFFu, 100, 100)); // (opaque on the screen)
    assert(!MergedKeepSeeThrough(wide, LAYER_BG2, 0x80FFFFFFu, 100, 100));
    assert(!MergedKeepSeeThrough(wide, 0x40 | 10, 0x80FFFFFFu, 0, 100) && !MergedKeepSeeThrough(wide, 0x40 | 10, 0x80FFFFFFu, 100, 191));
    wide.liveOver = false;
    assert(!MergedKeepSeeThrough(wide, 0x40 | 10, 0x80FFFFFFu, 100, 100));
    const uint32_t half = MergedSeeThroughOverBlack(0x80FF4000u);
    assert(half >> 24 == 0xFF && std::abs((int)((half >> 16) & 0xFF) - 128) <= 1 && std::abs((int)((half >> 8) & 0xFF) - 32) <= 1 && (half & 0xFF) == 0);
    assert(MergedSeeThroughOverBlack(0xFF123456u) == 0xFF123456u && MergedSeeThroughOverBlack(0) == 0);
}

// The hack's Definitive Edition (a player's build of it with patches of their choosing): its Options' JUKEBOX
// panel over the other screen, its BATTLE INFO's types beside the HP boxes, and the banners that announce
// abilities.
static void DefinitiveEdition()
{
    // Options: the grid (BG1) and the explanation's box (BG0, rows 146-188); the JUKEBOX's list of songs or its
    // keyboard (BG0) over x 8-247, rows 8-130, while it is up.
    Screen options;
    options.Fill(0, 0, 255, 191, 0x0C1414, LAYER_BG1);
    options.Fill(4, 146, 251, 188, 0x383838, LAYER_BG0);
    assert(!Gen5Strip::OptionsPanel(options.Image()));
    options.Fill(8, 8, 247, 130, 0x383838, LAYER_BG0);
    assert(Gen5Strip::OptionsPanel(options.Image()));
    options.Fill(8, 8, 247, 70, 0x0C1414, LAYER_BG1); // (half of it: not that panel)
    assert(!Gen5Strip::OptionsPanel(options.Image()));
    assert(!Gen5Strip::OptionsPanel(ScreenImage{ options.px.data(), nullptr }));

    // A single battle with BATTLE INFO on: the foe's box (x 6-109, rows 30-51) and its type's icon right of
    // its level (x 110-119, rows 29-41); the player's box (x 142-255, rows 112-137) and its two types' icons
    // above each other left of it (x 131-141, rows 110-134). All sprites.
    Screen battle;
    std::fill(battle.fl.begin(), battle.fl.end(), LAYER_3D);
    battle.Fill(6, 30, 109, 51, 0x303030, LAYER_OBJ);
    battle.Fill(142, 112, 255, 137, 0x303030, LAYER_OBJ);
    // The pieces' edges as the battle has them (the foe's ends at 116, the player's starts at 134) stay
    // without icons...
    assert(Gen5Strip::SpritesBeside(battle.fl.data(), 116, 1, 26, 56, 16) == 116);
    assert(Gen5Strip::SpritesBeside(battle.fl.data(), 134, -1, 106, 142, 16) == 134);
    battle.Fill(110, 29, 119, 41, 0xC8A068, LAYER_OBJ);
    battle.Fill(131, 110, 141, 121, 0x60C060, LAYER_OBJ);
    battle.Fill(131, 123, 141, 134, 0xE05030, LAYER_OBJ);
    // ... and take the icons in with them.
    assert(Gen5Strip::SpritesBeside(battle.fl.data(), 116, 1, 26, 56, 16) == 120);
    assert(Gen5Strip::SpritesBeside(battle.fl.data(), 134, -1, 106, 142, 16) == 131);
    // (Over other rows only: nothing. A gap of two columns is crossed, of three not; at most `most` columns.)
    assert(Gen5Strip::SpritesBeside(battle.fl.data(), 116, 1, 60, 100, 16) == 116);
    battle.Fill(122, 29, 125, 41, 0xC8A068, LAYER_OBJ);
    assert(Gen5Strip::SpritesBeside(battle.fl.data(), 116, 1, 26, 56, 16) == 126);
    assert(Gen5Strip::SpritesBeside(battle.fl.data(), 116, 1, 26, 56, 5) == 120);
    battle.Fill(122, 29, 125, 41, 0, LAYER_3D);
    battle.Fill(123, 29, 125, 41, 0xC8A068, LAYER_OBJ);
    assert(Gen5Strip::SpritesBeside(battle.fl.data(), 116, 1, 26, 56, 16) == 120);
    battle.Fill(123, 29, 125, 41, 0, LAYER_3D);
    assert(Gen5Strip::SpritesBeside(nullptr, 116, 1, 26, 56, 16) == 116);
    assert(Gen5Strip::BattleKindByBoxes(battle.fl.data()) == 1);

    // The banners that announce an ability: the player's (BG2) from the left edge over rows 120-140 to x 135,
    // the foe's (BG3) from the right edge over rows 61-76. Neither makes the single battle a double one (the
    // foe's made the player's side 77 rows high), nor is taken in with the icons (they are not sprites).
    battle.Fill(0, 120, 135, 140, 0x202020, LAYER_BG2);
    battle.Fill(128, 61, 255, 76, 0x202020, LAYER_BG3);
    assert(Gen5Strip::BattleKindByBoxes(battle.fl.data()) == 1);
    battle.Fill(131, 110, 141, 134, 0x60C060, LAYER_OBJ);
    assert(Gen5Strip::SpritesBeside(battle.fl.data(), 134, -1, 106, 142, 16) == 131);

    // A double battle's FIGHT! (Gen5Strip::Commands, Boundless's icons bounded to x 78-176): its Pokemon's
    // icons (sprites) from row 97, over the label's foot, to row 124, x 92-115 and 141-160. The icons beside
    // the label are whole, from row 97: from row 109 they had no heads.
    Screen touch;
    touch.Fill(0, 0, 255, 191, 0x303030, LAYER_BG0);
    touch.Fill(92, 97, 115, 124, 0xE06030, LAYER_OBJ);
    touch.Fill(141, 97, 160, 124, 0x808080, LAYER_OBJ);
    touch.Fill(80, 128, 174, 134, 0xF0F0F0, LAYER_OBJ); // (the party's balls, below: not icons)
    Scene fight;
    Gen5Strip::Commands(fight, touch.Image(), Gen5Strip::Black2Commands(), 152.0f, 140.0f, 0.44f, false, true);
    const Element* icons = nullptr;
    for (const Element& e : fight.items)
        if (e.screen == 1 && e.sx == 92 && e.sw == 69) icons = &e;
    assert(icons && icons->sy == 97 && icons->sh == 28);

    // The level-up window (BG3, x 162-253, rows 34-141, over the player's box), two columns short of the
    // screen's right edge: found whole, and widened by those two columns between its stats' names and their
    // numbers (x 209-228 alike top to bottom), not inside its border or its words.
    int win[4] = {};
    uint8_t layer = 0;
    assert(!Gen5Strip::LevelUpWindow(battle.fl.data(), win, layer)); // (the foe's banner: too low)
    battle.Fill(128, 61, 255, 76, 0, LAYER_3D);
    assert(!Gen5Strip::LevelUpWindow(battle.fl.data(), win, layer));
    battle.Fill(162, 34, 253, 141, 0xFBFBFB, LAYER_BG3);
    battle.Fill(162, 34, 253, 34, 0, LAYER_BG3);
    battle.Fill(162, 141, 253, 141, 0, LAYER_BG3);
    battle.Fill(162, 34, 162, 141, 0, LAYER_BG3);
    battle.Fill(253, 34, 253, 141, 0, LAYER_BG3);
    for (int row = 0; row < 6; row++) // (letters: a column of ink in every other column)
        for (int x = 168; x <= 247; x += 2)
            if (x <= 208 || x >= 229) battle.Fill(x, 40 + row * 16, x, 50 + row * 16, 0x404040, LAYER_BG3);
    assert(Gen5Strip::LevelUpWindow(battle.fl.data(), win, layer));
    assert(win[0] == 162 && win[1] == 34 && win[2] == 254 && win[3] == 142 && layer == LAYER_BG3);
    const int split = Gen5Strip::PlainColumns(battle.px.data(), win, 256 - win[2]);
    assert(split >= 210 && split + 2 <= 228);
    assert(Gen5Strip::PlainColumns(battle.px.data(), win, 30) == -1);
    // (A window with something else over it, or none of that size, is not one.)
    battle.Fill(200, 100, 205, 105, 0xFFFFFF, LAYER_OBJ);
    assert(!Gen5Strip::LevelUpWindow(battle.fl.data(), win, layer));
    assert(!Gen5Strip::LevelUpWindow(nullptr, win, layer));
}

// Black 2's X menu (Boundless Black 2's too) on one view: Gen5Strip::FieldMenu.
static void XMenu()
{
    // The touch screen: the grid pattern (0x494949, lines 0x383838 every 8 pixels), six buttons in their slots
    // (126 x 44 from x 2 and 130, rows 48 apart from y 22: an outline 0x303030 around a light frame, dark inside),
    // the bar along its foot (rows 165-191) with the red cross at x 229-242, rows 174-185.
    Screen touch;
    for (int y = 0; y < 192; y++)
        for (int x = 0; x < 256; x++) touch.Fill(x, y, x, y, x % 8 == 4 || y % 8 == 4 ? 0x383838 : 0x494949, LAYER_BG3);
    auto button = [&](int row, int col, uint32_t frame) {
        const int bx = col ? 130 : 2, by = 22 + row * 48;
        touch.Fill(bx, by + 2, bx + 124, by + 42, 0x303030, LAYER_BG1);
        touch.Fill(bx + 1, by + 3, bx + 123, by + 41, frame, LAYER_BG1);
        touch.Fill(bx + 4, by + 6, bx + 120, by + 38, 0x202020, LAYER_BG1);
    };
    for (int row = 0; row < 3; row++)
        for (int col = 0; col < 2; col++) button(row, col, row == 1 && col == 0 ? 0xF3F3F3 : 0xCBCBCB); // (BAG chosen)
    for (int y = 165; y < 192; y++) touch.Fill(0, y, 255, y, y < 169 ? 0x282828 : 0x101010 * std::max(0, 6 - (y - 169) / 2), LAYER_BG0);
    touch.Fill(229, 174, 242, 185, 0xFB3820, LAYER_OBJ);

    const MergedView view = MergedMakeView(1280, 800); // (a Steam Deck)
    const float left = 128 - view.width / 2, right = 128 + view.width / 2;
    Gen5Strip::FieldMenuNow() = {};
    Scene sc;
    for (uint32_t now = 100; now <= 112; now++) // (the buttons slide in over the first frames)
    {
        sc = Scene();
        sc.items = { FullScreen(0) };
        assert(Gen5Strip::FieldMenu(sc, touch.Image(), left, right, view.unit, now));
    }
    // Twice the DS's own pixels, in whole output pixels: the buttons cut out of the pattern, flush in the view's
    // bottom right corner on the bar, which runs across the foot of the view (drawn over them), its cross at the
    // right end; the overworld darker behind them.
    const float s = 2 / view.unit;
    std::vector<const Element*> buttons;
    const Element *bar = nullptr, *cross = nullptr, *dim = nullptr;
    for (const Element& e : sc.items)
    {
        if (e.screen == 1 && e.sw == 126 && e.sh == 44) buttons.push_back(&e);
        if (e.screen == 1 && e.sw == 1) bar = &e;
        if (e.screen == 1 && e.sx == 220) cross = &e;
        if (e.screen < 0 && e.sw > 256) dim = &e;
    }
    assert(buttons.size() == 6 && bar && cross && dim && dim->alpha == 77);
    for (const Element* b : buttons)
    {
        assert(std::fabs(b->scale - s) < 1e-4f && b->crisp && b->alpha == 255);
        assert(b->keys[0] == 0x494949 && b->keys[1] == 0x383838 && b->keyRing == 8);
        if (b->sx == 130) assert(std::fabs(b->dx + 125 * s - right) < 0.01f); // (its frame, ending at x 254, at the view's edge)
    }
    assert(std::fabs(bar->dy - (192 - 27 * s)) < 0.01f && std::fabs(bar->dx - left) < 0.01f &&
           std::fabs(bar->sw * bar->scale * bar->stretchX - (right - left)) < 0.01f);
    assert(std::fabs(cross->dx + 36 * s - right) < 0.01f && cross->dy == bar->dy);
    const Element* last = nullptr;
    for (const Element* b : buttons) if (b->sy == 118) last = b;
    assert(last && std::fabs(last->dy + 43 * s - bar->dy) < 0.01f); // (on the bar)
    // Touched, a button is its own slot on the touch screen and the cross closes the menu.
    int tx, ty;
    for (const Element* b : buttons)
    {
        assert(MergedTouch(sc, b->dx + 70 * s, b->dy + 24 * s, tx, ty));
        assert(tx >= b->sx && tx < b->sx + 126 && ty >= b->sy && ty < b->sy + 44);
    }
    assert(MergedTouch(sc, cross->dx + 15 * s, cross->dy + 15 * s, tx, ty) && tx >= 229 && tx <= 242 && ty >= 174 && ty <= 185);

    // The menu with its names (BG2 over the buttons, from x 48 of each slot, rows 18-28, as the game writes them)
    // and icons (sprites from x 3, cut off there): each icon 2 in from its button's inside (x 4), the name 8
    // after it, a column's buttons narrower by the columns that leaves 2 left of its widest and 5 right of it
    // (out of the plain face from x 82). An icon known by its size (FieldMenuIcons) is completed by hand at its
    // left in its own colours; others are drawn as they are.
    Screen named = touch;
    const int widths[6] = { 42, 42, 17, 39, 24, 42 };
    for (int slot = 0; slot < 6; slot++)
    {
        const int bx = slot % 2 ? 130 : 2, by = 22 + slot / 2 * 48;
        for (int x = 0; x < widths[slot]; x += 2) named.Fill(bx + 48 + x, by + 18, bx + 48 + x, by + 28, 0xFBFBFB, LAYER_BG2);
        named.Fill(bx + 3, by + 10, bx + 22, by + 34, 0x30A0F0, LAYER_OBJ); // (a block 20 x 25: not one known)
    }
    // POKEMON's the Poke Ball's size (20 x 24, rows 11-34), its colours where FieldMenuIcons reads them.
    named.Fill(2 + 3, 22 + 10, 2 + 22, 22 + 10, 0x202020, LAYER_BG1);
    named.Fill(2 + 3, 22 + 10, 2 + 3, 22 + 10, 0xCBCBCB, LAYER_BG1);
    const Gen5Strip::FieldMenuIcon& ballArt = Gen5Strip::FieldMenuIcons[0];
    const uint32_t ballColours[4] = { 0x181818, 0xFB7900, 0x713800, 0xCB6128 };
    for (int c = 0; c < 4; c++)
    {
        const int x = 2 + 3 + ballArt.colours[c][0], y = 22 + 11 + ballArt.colours[c][1];
        named.Fill(x, y, x, y, ballColours[c], LAYER_OBJ);
    }
    // BAG's icon 16 x 20 (rows 11-30): not one known.
    named.Fill(2 + 3, 70 + 10, 2 + 3, 70 + 34, 0xF3F3F3, LAYER_BG1); // (its frame's column and face back)
    named.Fill(2 + 4, 70 + 10, 2 + 22, 70 + 34, 0x202020, LAYER_BG1);
    named.Fill(2 + 3, 70 + 11, 2 + 18, 70 + 30, 0xFB8020, LAYER_OBJ);
    Gen5Strip::FieldMenuPlan plan;
    int8_t kept = -1;
    assert(Gen5Strip::FieldMenuPlanFor(named.Image(), 2, 70, kept, plan));
    assert(plan.x == 48 && plan.y == 18 && plan.w == 17 && plan.h == 11 && plan.bands == 2);
    assert(plan.band[0][0] == 18 && plan.band[0][1] == 8 && plan.band[0][2] == 11);
    assert(plan.band[1][0] == 26 && plan.band[1][1] == 3 && plan.band[1][2] == 8);
    assert(plan.icon && !plan.chosen && plan.iy == 11 && plan.iw == 16 && plan.ih == 20 && plan.kind == -1 && plan.missing == 0);
    assert(plan.Width() == 16 + 8 + 17 && plan.Lead() == 16 + 8);
    Gen5Strip::FieldMenuPlan ball;
    int8_t keptBall = -1;
    assert(Gen5Strip::FieldMenuPlanFor(named.Image(), 2, 22, keptBall, ball) && ball.iw == 20 && ball.ih == 24 && ball.iy == 11);
    assert(ball.kind == 0 && ball.missing == 4 && keptBall == 0); // (kept for when it is chosen)
    // How far right each can start: its top two rows higher (as when chosen) inside the tab, the face there
    // reaching x 32 + row: the block's x 18 on row 9 for BAG, the ball's x 22 (4 further right) for POKEMON.
    assert(plan.most == 35 + 9 - 18 && ball.most == 35 + 9 - 4 - 22);
    // The left column's widest: the Poke Ball's 4 + 20 + 8 + 41 = 73, so 117 - 73 - 2 - 5 = 37 columns go from
    // it; the right column's: a block's 20 + 8 + 41 = 69, so 38 (the most) from it.
    assert(ball.Width() == 73);
    Gen5Strip::FieldMenuNow() = {};
    for (uint32_t now = 100; now <= 112; now++)
    {
        sc = Scene();
        sc.items = { FullScreen(0) };
        assert(Gen5Strip::FieldMenu(sc, named.Image(), left, right, view.unit, now));
    }
    const int trim = 37, trimRight = 38, cut = Gen5Strip::FieldMenuCut;
    const Element *bagLeft = nullptr, *bagRight = nullptr, *dexRight = nullptr, *word = nullptr, *icon = nullptr;
    const Element *ballLeft = nullptr, *ballIcon = nullptr, *ballLight = nullptr;
    int patches = 0, faces = 0;
    for (const Element& e : sc.items)
    {
        if (e.screen != 1)
        {
            faces += e.screen < 0 && e.sh == 20;
            if (e.screen < 0 && e.keys[0] == 0xFB7900 && !ballLight) ballLight = &e;
            continue;
        }
        if (e.sx == 2 && e.sy == 70 && e.sw == cut) bagLeft = &e;
        if (e.sx == 2 + cut + trim && e.sy == 70) bagRight = &e;
        if (e.sx == 130 + cut + trimRight && e.sy == 22) dexRight = &e;
        if (e.sx == 50 && e.sy == 88 && e.drop == (uint8_t)~LAYER_BG2) word = &e;
        if (e.sx == 5 && e.sy == 81 && e.drop == (uint8_t)~LAYER_OBJ) icon = &e;
        if (e.sx == 2 && e.sy == 22 && e.sw == cut) ballLeft = &e;
        if (e.sx == 5 && e.sy == 33 && e.drop == (uint8_t)~LAYER_OBJ) ballIcon = &e;
        if (e.sw == 17 && e.drop == 0 && e.sx < 128) patches++;
    }
    assert(bagLeft && bagRight && dexRight && word && icon && patches == 2);
    assert(bagLeft->drop == LAYER_BG2 && bagRight->sw == 126 - cut - trim && std::fabs(bagRight->dx - (bagLeft->dx + cut * s)) < 0.01f);
    // (The right column's frame still ends at the view's edge, the left column 3 left of it.)
    assert(std::fabs(dexRight->dx + (126 - cut - trimRight - 1) * s - right) < 0.01f);
    assert(std::fabs(bagLeft->dx - (right - (125 - trimRight) * s - (128 - trim) * s)) < 0.01f);
    const int start = 4 + 2; // (as every icon of the column, BAG's short name leaving the button's right to it)
    assert(std::fabs(icon->dx - (bagLeft->dx + start * s)) < 0.01f && icon->sw == 16);
    assert(std::fabs(word->dx - (bagLeft->dx + (start + 16 + 8) * s)) < 0.01f);
    assert(faces >= 2); // (where the icon was: the frame's column x 3, then the dark face)
    assert(bagLeft < word && word < icon);
    // The Poke Ball: from 4 columns further right, the 4 at its left drawn in its own colours, and its own first
    // column again (its first light pixel there: row 4 of it, x 3).
    const int ballStart = 4 + 2;
    assert(ballLeft && ballIcon && std::fabs(ballIcon->dx - (ballLeft->dx + (ballStart + 4) * s)) < 0.01f);
    assert(ballLight && std::fabs(ballLight->dx - (ballLeft->dx + (ballStart + 4) * s)) < 0.01f &&
           std::fabs(ballLight->dy - (ballLeft->dy + 15 * s)) < 0.01f && ballLight > ballIcon);
    assert(ballArt.rows[4][4] == 'L' && ballArt.rows[4][3] == '#'); // (as the game has it, x 3 and left of it)
    // An icon whose top reaches as far right as the tab's edge (x 35 on row 7, so row 5 when chosen) goes no
    // further right than that: 5 in rather than 6, its name after it.
    Screen tall = named;
    tall.Fill(2 + 3, 70 + 7, 2 + 35, 70 + 30, 0xFB8020, LAYER_OBJ);
    assert(Gen5Strip::FieldMenuPlanFor(tall.Image(), 2, 70, kept, plan) && plan.iw == 33 && plan.iy == 7 && plan.most == 5);
    Gen5Strip::FieldMenuNow() = {};
    Scene tallScene;
    for (uint32_t now = 100; now <= 112; now++)
    {
        tallScene = Scene();
        tallScene.items = { FullScreen(0) };
        assert(Gen5Strip::FieldMenu(tallScene, tall.Image(), left, right, view.unit, now));
    }
    const Element *tallLeft = nullptr, *tallIcon = nullptr, *tallWord = nullptr;
    for (const Element& e : tallScene.items)
    {
        if (e.screen == 1 && e.sx == 2 && e.sy == 70 && e.sw == cut) tallLeft = &e;
        if (e.screen == 1 && e.sx == 5 && e.sy == 77 && e.drop == (uint8_t)~LAYER_OBJ) tallIcon = &e;
        if (e.screen == 1 && e.sx == 50 && e.sy == 88 && e.drop == (uint8_t)~LAYER_BG2) tallWord = &e;
    }
    assert(tallLeft && tallIcon && tallWord && std::fabs(tallIcon->dx - (tallLeft->dx + 5 * s)) < 0.01f);
    assert(std::fabs(tallWord->dx - (tallLeft->dx + (5 + 33 + 8) * s)) < 0.01f);
    // A piece placed a hair short of a whole output pixel (as the sums of the buttons' sizes come out in floats)
    // starts at that pixel, not the one before (where a face drawn over the icon's place covered half the
    // frame's inner line, and the name's face left a line of the shadow); elsewhere as it was.
    assert(MergedPixel(899.9999f) == 900 && MergedPixel(899.5f) == 899 && MergedPixel(899.0f) == 899);
    assert(MergedPixel(-0.5f) == 0 && MergedPixel(-1.004f) == -1 && MergedPixel(-0.004f) == 0);
    // Touched, any piece of a button is its own slot.
    int tx2, ty2;
    assert(MergedTouch(sc, bagRight->dx + 2 * s, bagRight->dy + 24 * s, tx2, ty2) && tx2 >= 2 && tx2 < 128 && ty2 >= 70 && ty2 < 114);
    assert(MergedTouch(sc, word->dx + 2 * s, word->dy + 4 * s, tx2, ty2) && tx2 >= 2 && tx2 < 128 && ty2 >= 70 && ty2 < 114);

    // The chosen button: the game draws its highlight as a sprite over the whole button, so its icon (another
    // sprite, two rows higher) is told from it by colour, the face's colours left out of the icon's piece; which
    // icon it is is the one kept from when it was not chosen.
    Screen chosen = touch;
    for (int y = 24; y <= 64; y++)
        for (int x = 2; x <= 126; x++) chosen.fl[y * 256 + x] = 0x90; // (a sprite)
    chosen.Fill(6, 32, 22, 52, 0xFBCBB2, 0x90);
    for (int x = 50; x <= 91; x += 2) chosen.Fill(x, 40, x, 50, 0xFBFBFB, LAYER_BG2);
    int8_t keptChosen = 3;
    assert(Gen5Strip::FieldMenuPlanFor(chosen.Image(), 2, 22, keptChosen, plan) && plan.w == 41 && plan.bands == 2);
    assert(plan.icon && plan.chosen && plan.iy == 10 && plan.iw == 18 && plan.kind == 3 && plan.missing == 8 && keptChosen == 3);
    assert(plan.keys[0] == 0xCBCBCB && plan.keys[1] == 0x202020 && plan.keys[2] == 0xFFFFFFFF); // (the frame's column x 3, the face)
    // (Never seen otherwise: known by its size as it shows, not kept; 18 x 21 is none of them.)
    keptChosen = -1;
    assert(Gen5Strip::FieldMenuPlanFor(chosen.Image(), 2, 22, keptChosen, plan) && keptChosen == -1 && plan.kind == -1);
    // The chosen icon bobs, down to two rows below where it is otherwise: the Pokedex's (the tallest) over the
    // face's last row (38) and the frame's line below it (39). The face is read beside the icon, not under it:
    // the icon found to row 39, keyed by the frame and face only, the face drawn again in the frame's colour on
    // row 39 where it was.
    Screen bobbed = chosen;
    bobbed.Fill(2 + 8, 22 + 31, 2 + 12, 22 + 39, 0xFBCBB2, 0x90);
    keptChosen = 3;
    assert(Gen5Strip::FieldMenuPlanFor(bobbed.Image(), 2, 22, keptChosen, plan) && plan.icon && plan.chosen);
    assert(plan.iy == 10 && plan.ih == 30 && plan.iw == 18 && plan.kind == 3);
    assert(plan.keys[0] == 0xCBCBCB && plan.keys[1] == 0x202020 && plan.keys[2] == 0xFFFFFFFF);
    assert(Gen5Strip::FieldMenuFace(bobbed.Image(), 2, 22, 10, 38) == 0x202020 && Gen5Strip::FieldMenuFace(bobbed.Image(), 2, 22, 10, 39) == 0xCBCBCB);
    Gen5Strip::FieldMenuNow() = {};
    Scene bobScene;
    for (uint32_t now = 100; now <= 112; now++)
    {
        bobScene = Scene();
        bobScene.items = { FullScreen(0) };
        assert(Gen5Strip::FieldMenu(bobScene, bobbed.Image(), left, right, view.unit, now));
    }
    const Element* bobLeft = nullptr;
    for (const Element& e : bobScene.items)
        if (e.screen == 1 && e.sx == 2 && e.sy == 22 && e.sw == 126) bobLeft = &e; // (untrimmed: the other names unfound)
    assert(bobLeft);
    int frameRow = 0, faceRow = 0;
    for (const Element& e : bobScene.items)
        if (e.screen < 0 && std::fabs(e.dy - (bobLeft->dy + 39 * s)) < 0.01f && e.dx >= bobLeft->dx && e.dx < bobLeft->dx + 40 * s)
            frameRow += (e.keys[0] & 0xFFFFFF) == 0xCBCBCB, faceRow += (e.keys[0] & 0xFFFFFF) == 0x202020;
    assert(frameRow == 1 && faceRow == 0);
    // A name with no room below it for the face, or too long to go beside its icon inside the button (its icon's
    // 16 + 8 and 96 of name over 113), is left as it is; one that only reaches past x 82 is not.
    Screen low = touch;
    low.Fill(50, 104, 60, 108, 0xFBFBFB, LAYER_BG2);
    assert(!Gen5Strip::FieldMenuPlanFor(low.Image(), 2, 70, kept, plan));
    Screen longName = named;
    longName.Fill(2 + 10, 70 + 18, 2 + 105, 70 + 28, 0xFBFBFB, LAYER_BG2);
    assert(!Gen5Strip::FieldMenuPlanFor(longName.Image(), 2, 70, kept, plan));
    Screen pastCut = named;
    pastCut.Fill(2 + 48, 70 + 18, 2 + 100, 70 + 28, 0xFBFBFB, LAYER_BG2);
    assert(Gen5Strip::FieldMenuPlanFor(pastCut.Image(), 2, 70, kept, plan) && plan.w == 53);
    // ... and then no button is narrower.
    Gen5Strip::FieldMenuNow() = {};
    Screen mixed = named;
    mixed.Fill(2 + 48, 70 + 18, 2 + 50, 70 + 37, 0xFBFBFB, LAYER_BG2); // (no room below it)
    sc = Scene();
    sc.items = { FullScreen(0) };
    assert(Gen5Strip::FieldMenu(sc, mixed.Image(), left, right, view.unit, 100));
    for (const Element& e : sc.items) assert(!(e.screen == 1 && e.sw == cut));
    Gen5Strip::FieldMenuNow() = {};
    for (uint32_t now = 100; now <= 112; now++)
    {
        sc = Scene();
        sc.items = { FullScreen(0) };
        assert(Gen5Strip::FieldMenu(sc, touch.Image(), left, right, view.unit, now));
    }

    // A button out of its place (the game sliding them in or out) is not drawn...
    Screen moved = touch;
    for (int y = 191; y >= 26; y--)
        for (int x = 2; x < 128; x++) { moved.px[y * 256 + x] = moved.px[(y - 4) * 256 + x]; moved.fl[y * 256 + x] = moved.fl[(y - 4) * 256 + x]; }
    for (int y = 165; y < 192; y++) moved.Fill(0, y, 128, y, touch.px[y * 256] & 0xFFFFFF, LAYER_BG0); // (the bar as it was)
    sc = Scene();
    sc.items = { FullScreen(0) };
    assert(Gen5Strip::FieldMenu(sc, moved.Image(), left, right, view.unit, 113));
    int shown = 0;
    for (const Element& e : sc.items) shown += e.screen == 1 && e.sw == 126;
    assert(shown == 3);
    // ... nor while the bar is flat (the game putting it away, its cross still on it for a frame) ...
    Screen flat = touch;
    for (int y = 166; y < 192; y++)
        for (int x = 0; x < 256; x++)
            if (!(x >= 229 && x <= 242 && y >= 174 && y <= 185)) flat.Fill(x, y, x, y, 0x282828, LAYER_BG0);
    sc = Scene();
    sc.items = { FullScreen(0) };
    assert(!Gen5Strip::FieldMenu(sc, flat.Image(), left, right, view.unit, 113));
    // ... and once the bar's cross is gone (as the menu closes) nothing is, the darkening fading out.
    Screen closing = touch;
    closing.Fill(229, 174, 242, 185, closing.px[180 * 256] & 0xFFFFFF, LAYER_BG0);
    uint8_t fade = 255;
    for (uint32_t now = 114; now < 124; now++)
    {
        sc = Scene();
        sc.items = { FullScreen(0) };
        assert(!Gen5Strip::FieldMenu(sc, closing.Image(), left, right, view.unit, now));
        uint8_t a = 0;
        for (const Element& e : sc.items)
        {
            assert(e.screen != 1);
            if (e.screen < 0) a = e.alpha;
        }
        assert(a < fade || a == 0);
        fade = a;
    }
    assert(fade == 0);
}

int main()
{
    assert(SDL_Init(SDL_INIT_VIDEO) == 0);
    MegaButton();
    MegaNavigation();
    FieldEffects();
    FightBrackets();
    PokestarStudios();
    DexNavSearch();
    LaterPokemon();
    MegaCamera();
    CutInSides();
    BadgeSeeThrough();
    DefinitiveEdition();
    XMenu();
    std::printf("PASS: Boundless Black 2's mega button, terrain and weather, Pokestar Studios' shoots and theater, DexNav search, later Pokemon, "
                "Mega Evolution's camera, the trainer cut-ins' sides, the badge's see-through 3D, the Definitive Edition's "
                "JUKEBOX, BATTLE INFO icons, ability banners and level-up window, and the X menu\n");
    return 0;
}
