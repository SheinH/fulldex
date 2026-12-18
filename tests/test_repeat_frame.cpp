// A repeated vblank (FD_ViewRepeat: the game drew nothing new) draws the picture composed last from a kept
// texture, one copy, instead of composing the scene again. The picture must be the one the last composed frame
// showed, the picture drawn into that texture must be the same as drawing straight to the window, and a build
// whose renderer has no render targets must still compose every frame.
#include <SDL.h>
#include <cassert>
#include <cstdio>
#include <vector>

static SDL_Renderer* withoutTargets = nullptr;
static SDL_bool TargetsForTest(SDL_Renderer* r) { return r == withoutTargets ? SDL_FALSE : SDL_RenderTargetSupported(r); }
#define SDL_RenderTargetSupported TargetsForTest
#include "gpucompose.h"
#undef SDL_RenderTargetSupported

static std::vector<uint32_t> Capture(SDL_Renderer* r, int w, int h)
{
    std::vector<uint32_t> p((size_t)w * h);
    assert(SDL_RenderReadPixels(r, nullptr, SDL_PIXELFORMAT_ARGB8888, p.data(), w * 4) == 0);
    return p;
}

static void Fill(std::vector<uint32_t>& pixels, uint32_t colour) { std::fill(pixels.begin(), pixels.end(), colour); }

int main()
{
    assert(SDL_Init(0) == 0);
    SDL_Surface* a = SDL_CreateRGBSurfaceWithFormat(0, 640, 360, 32, SDL_PIXELFORMAT_ARGB8888);
    SDL_Surface* b = SDL_CreateRGBSurfaceWithFormat(0, 640, 360, 32, SDL_PIXELFORMAT_ARGB8888);
    assert(a && b);
    SDL_Renderer* ra = SDL_CreateSoftwareRenderer(a);
    SDL_Renderer* rb = SDL_CreateSoftwareRenderer(b);
    assert(ra && rb && SDL_RenderTargetSupported(ra));
    std::vector<uint32_t> pixels(256 * 192);
    std::vector<uint8_t> flags(256 * 192, 0x10);
    ScreenImage screens[2] = { { pixels.data(), flags.data() }, { pixels.data(), flags.data() } };
    Scene scene;
    scene.items = { FullScreen(0) };
    scene.bgColor = 0x123456;
    GpuCompositor kept(ra), cold(rb);
    kept.KeepFrame = cold.KeepFrame = true;

    // The first frame composes and keeps its picture; a repeat copies that picture, pixel for pixel.
    Fill(pixels, 0xFF336699);
    kept.Draw(scene, screens, 640, 360, false, nullptr);
    const std::vector<uint32_t> first = Capture(ra, 640, 360);
    assert(kept.ReusedFrames == 0);
    kept.Draw(scene, screens, 640, 360, false, nullptr, true);
    assert(kept.ReusedFrames == 1);
    assert(Capture(ra, 640, 360) == first);

    // A new frame with new pixels composes again, and a repeat after it shows that picture, not the old one.
    Fill(pixels, 0xFF993366);
    kept.Draw(scene, screens, 640, 360, false, nullptr);
    const std::vector<uint32_t> second = Capture(ra, 640, 360);
    assert(second != first);
    kept.Draw(scene, screens, 640, 360, false, nullptr, true);
    assert(kept.ReusedFrames == 2);
    assert(Capture(ra, 640, 360) == second);

    // A compositor that keeps no picture composes straight to the window every vblank, as before.
    {
        GpuCompositor plain(ra);
        plain.Draw(scene, screens, 640, 360, false, nullptr, true);
        assert(plain.ReusedFrames == 0);
        assert(Capture(ra, 640, 360) == second);
    }

    // Composing into the kept texture is the same picture as drawing straight to the window (a renderer with
    // no render targets: the kept picture is dropped and every frame composed, as before).
    withoutTargets = rb;
    cold.Draw(scene, screens, 640, 360, false, nullptr);
    assert(Capture(rb, 640, 360) == second);
    cold.Draw(scene, screens, 640, 360, false, nullptr, true);
    assert(cold.ReusedFrames == 0);
    assert(Capture(rb, 640, 360) == second);
    withoutTargets = nullptr;

    // Another window size composes at that size, and a repeat there copies it.
    kept.Draw(scene, screens, 320, 180, false, nullptr);
    const std::vector<uint32_t> small = Capture(ra, 640, 360);
    kept.Draw(scene, screens, 320, 180, false, nullptr, true);
    assert(kept.ReusedFrames == 3);
    assert(Capture(ra, 640, 360) == small);

    // A wide battle picture drawn to the window's edges (the battle's own path) repeats the same way.
    std::vector<uint32_t> widePixels((size_t)342 * 192, 0xFF204020);
    WideImage wide;
    wide.pixels = widePixels.data();
    wide.w = 342;
    wide.h = 192;
    wide.placed = true;
    wide.baseX = -43;
    kept.Draw(scene, screens, 640, 360, false, &wide);
    const std::vector<uint32_t> battle = Capture(ra, 640, 360);
    kept.Draw(scene, screens, 640, 360, false, &wide, true);
    assert(kept.ReusedFrames == 4);
    assert(Capture(ra, 640, 360) == battle);

    SDL_DestroyRenderer(ra);
    SDL_DestroyRenderer(rb);
    SDL_FreeSurface(a);
    SDL_FreeSurface(b);
    SDL_Quit();
    puts("Repeat frame: a repeated vblank copies the picture composed last, a new frame recomposes, and a "
         "renderer without targets composes every frame as before.");
    return 0;
}
