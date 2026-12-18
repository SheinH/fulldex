// Synthetic HGSS engine snapshots, using only the native compositor interface.
#define FULLDEX_NO_MELONDS
#include <cassert>
#include <cstdio>
#include "battlewide.h"

namespace {
constexpr int extra = 43;
constexpr int width = 256 + 2 * extra;
BattleWide battle;
BattleWide::Engine engine;
ScreenImage screen;
WideImage view;
uint8_t bg[128 * 1024], obj[128 * 1024], priority[256 * 192], flags[256 * 192];
uint16_t palette[512], oam[128][4], scroll[192][4][2], blend[192][3];
uint32_t pixels[256 * 192];

void clear()
{
    for (auto& sprite : oam) sprite[0] = 0x200;
    std::fill_n(flags, 256 * 192, 4); // BG2
    std::fill_n(pixels, 256 * 192, 0);
    for (int y = 0; y < 144; y++) pixels[y * 256 + 120] = 1;
}

void sprite(int index, int x, int y, int prio, int size = 3)
{
    oam[index][0] = y;
    oam[index][1] = (size << 14) | (x & 511);
    oam[index][2] = prio << 10;
}

void draw(unsigned frame)
{
    engine.frame = frame;
    assert(battle.GrabEngine(engine, screen, extra, nullptr, width, 0));
    battle.Render(view);
}

uint32_t at(int x, int y) { return view.pixels[y * width + x + extra] & 0xFFFFFF; }
}

int main()
{
    engine.dispcnt = 0x11410;
    engine.bgcnt[2] = 0x4003;
    engine.bgVram = bg;
    engine.bgVramSize = sizeof(bg);
    engine.objVram = obj;
    engine.objVramSize = sizeof(obj);
    engine.objPrio = priority;
    engine.oam = (uint8_t*)oam;
    engine.pal = (uint8_t*)palette;
    engine.lineScroll = scroll;
    engine.lineBlend = blend;
    screen.flags = flags;
    screen.pixels = pixels;
    std::fill_n(obj, sizeof(obj), 0x11);
    palette[257] = 31;

    // The first visible trainer rows lie outside the DS. One flat sky
    // stripe through the sprite must not erase the corresponding row.
    clear();
    pixels[40 * 256 + 120] = 0;
    sprite(0, -72, 10, 2);
    sprite(1, -96, 56, 3);
    sprite(2, -32, 56, 3);
    draw(1);
    assert(at(-20, 39) && at(-20, 40) && at(-20, 41));

    // The trainer and the platform must finish the slide together.
    clear();
    sprite(0, 152, 10, 2);
    sprite(1, 128, 56, 3);
    sprite(2, 192, 56, 3);
    draw(35);
    assert(!battle.Opening());
    assert(!at(160, 40) && at(250, 40) && at(288, 90));

    // An opponent leaving the far edge has no extra distance to travel.
    for (int i = 0; i < 3; i++)
    {
        clear();
        sprite(0, 216 + i * 5, 10, 2);
        draw(40 + 2 * i);
    }
    clear();
    draw(46);
    assert(!at(272, 40));

    // Once separated, the six party balls still travel with the bar.
    clear();
    for (int i = 0; i < 6; i++)
    {
        sprite(i, 12 + i * 40, 106, 0, 1);
        const int p = 110 * 256 + 16 + i * 40;
        pixels[p] = 0xFF;
        flags[p] = 0x10;
    }
    draw(47);
    assert(at(16 + extra, 110) == 0xFF && !at(16, 110));

    // A translucent ray overlaps both platforms. It moves as a layer
    // with the opponent, leaving the waiting trainer at native width.
    sprite(6, 24, 72, 2);
    sprite(7, 128, 56, 3);
    sprite(8, 192, 56, 3);
    uint32_t world[192 * width] = {};
    WideImage effect;
    effect.pixels = world;
    effect.w = width;
    effect.h = 192;
    for (int x = 90; x < 210; x++)
    {
        flags[90 * 256 + x] = 0x50;
        pixels[90 * 256 + x] = 0x00FF00;
        world[90 * width + x + extra] = 0x8000FF00;
    }
    engine.frame = 48;
    engine.dispcnt |= 0x108;
    assert(battle.GrabEngine(engine, screen, extra, &effect, width, 0));
    battle.Render(view);
    assert(at(87, 90) && !at(88, 90));
    assert(!at(132, 90) && (at(133, 90) & 0x00FF00));
    engine.dispcnt &= ~0x108;

    // Repeated presentations of one vblank must not slow or advance
    // the player's exit beyond the left edge.
    for (int i = 0; i < 5; i++)
    {
        clear();
        sprite(0, -42 - i * 5, 72, 1);
        for (int repeat = 0; repeat < 3; repeat++) draw(50 + i * 2);
    }
    clear();
    draw(60);
    assert(at(-15, 100));
    for (int repeat = 0; repeat < 10; repeat++) draw(60);
    assert(at(-15, 100));
    draw(90);
    assert(!at(-15, 100));
}
