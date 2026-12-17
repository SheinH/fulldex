#include <SDL.h>

static int targetSwitches = 0;
static SDL_Renderer* trackedRenderer = nullptr;
static int SetTargetForTest(SDL_Renderer* r, SDL_Texture* t)
{
    if (r == trackedRenderer && t != nullptr) targetSwitches++;
    return SDL_SetRenderTarget(r, t);
}

#define SDL_SetRenderTarget SetTargetForTest
#include "gpucompose.h"
#undef SDL_SetRenderTarget

#include <cassert>
#include <iostream>
#include <vector>

static std::vector<uint32_t> Capture(SDL_Renderer* r, int w, int h)
{
    std::vector<uint32_t> p((size_t)w * h);
    assert(SDL_RenderReadPixels(r, nullptr, SDL_PIXELFORMAT_ARGB8888, p.data(), w * 4) == 0);
    return p;
}

int main()
{
    assert(SDL_Init(0) == 0);
    for (int alpha : { 255, 160 })
    {
        int w = 640, h = 360;
        SDL_Surface* sa = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);
        SDL_Surface* sb = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);
        SDL_Renderer* ra = SDL_CreateSoftwareRenderer(sa);
        SDL_Renderer* rb = SDL_CreateSoftwareRenderer(sb);
        assert(sa && sb && ra && rb);
        assert(SDL_RenderTargetSupported(ra));

        trackedRenderer = ra;
        GpuCompositor reused(ra);

        std::vector<uint32_t> pixels(256 * 192, 0xFF224466);
        std::vector<uint8_t> flags(256 * 192, 0x10);
        ScreenImage screens[2] = { { pixels.data(), flags.data() }, { pixels.data(), flags.data() } };
        Scene scene;
        scene.items = { FullScreen(0) };
        scene.items[0].alpha = alpha;

        auto drawCold = [&](int cw, int ch) {
            SDL_Surface* sc = SDL_CreateRGBSurfaceWithFormat(0, cw, ch, 32, SDL_PIXELFORMAT_ARGB8888);
            SDL_Renderer* rc = SDL_CreateSoftwareRenderer(sc);
            assert(sc && rc);
            GpuCompositor cold(rc);
            cold.Draw(scene, screens, cw, ch, false, nullptr);
            auto out = Capture(rc, cw, ch);
            SDL_DestroyRenderer(rc);
            SDL_FreeSurface(sc);
            return out;
        };

        // Frame 1: builds the integer-upscaled sharp target once.
        targetSwitches = 0;
        reused.Draw(scene, screens, w, h, false, nullptr);
        assert(targetSwitches == 1);
        assert(Capture(ra, w, h) == drawCold(w, h));

        // Frame 2: unchanged piece reuses the cached sharp target with zero render-target switches.
        targetSwitches = 0;
        reused.Draw(scene, screens, w, h, false, nullptr);
        assert(targetSwitches == 0);
        assert(Capture(ra, w, h) == drawCold(w, h));

        // Frame 3: changed pixels invalidate the cached sharp target and rebuild it once.
        std::fill(pixels.begin(), pixels.end(), 0xFFCC6633);
        targetSwitches = 0;
        reused.Draw(scene, screens, w, h, false, nullptr);
        assert(targetSwitches == 1);
        assert(Capture(ra, w, h) == drawCold(w, h));

        // Frame 4: unchanged new pixels again reuse with zero switches.
        targetSwitches = 0;
        reused.Draw(scene, screens, w, h, false, nullptr);
        assert(targetSwitches == 0);
        assert(Capture(ra, w, h) == drawCold(w, h));

        // Frame 5: resize to a larger integer scale factor recreates and redraws the target once.
        SDL_DestroyRenderer(ra);
        SDL_FreeSurface(sa);
        SDL_DestroyRenderer(rb);
        SDL_FreeSurface(sb);
        w = 1280; h = 720;
        sa = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);
        ra = SDL_CreateSoftwareRenderer(sa);
        assert(sa && ra);
        trackedRenderer = ra;
        GpuCompositor resized(ra);
        targetSwitches = 0;
        resized.Draw(scene, screens, 640, 360, false, nullptr);
        assert(targetSwitches == 1);
        targetSwitches = 0;
        resized.Draw(scene, screens, w, h, false, nullptr);
        assert(targetSwitches == 1);
        assert(Capture(ra, w, h) == drawCold(w, h));

        trackedRenderer = nullptr;
        SDL_DestroyRenderer(ra);
        SDL_FreeSurface(sa);
    }

    // Invisible alpha == 0 touch-only hitboxes skip upload/draw/target-switches, while
    // border-only FillRect (border=true, alpha=0) still draws its border and matches MergedCompose.
    {
        const int w = 640, h = 360;
        SDL_Surface* sa = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);
        SDL_Renderer* ra = SDL_CreateSoftwareRenderer(sa);
        assert(sa && ra);
        trackedRenderer = ra;
        GpuCompositor comp(ra);

        std::vector<uint32_t> px(256 * 192, 0xFF335577);
        std::vector<uint8_t> fl(256 * 192, 0x01); // BG0 (crisp text layer)
        ScreenImage screens[2] = { { px.data(), fl.data() }, { px.data(), fl.data() } };

        Scene scene;
        scene.bgColor = 0x102030;
        Element hitbox = Crop(1, 10, 10, 80, 40);
        hitbox.dx = 20; hitbox.dy = 20; hitbox.alpha = 0; hitbox.crisp = true;
        Element borderOnly = FillRect(140, 40, 60, 30, 0xFF00FF);
        borderOnly.alpha = 0;
        borderOnly.border = true;
        borderOnly.borderColor = 0xFFEEAA;
        borderOnly.borderWidth = 8;
        scene.items = { hitbox, borderOnly };

        targetSwitches = 0;
        comp.Draw(scene, screens, w, h, false, nullptr);
        assert(comp.Uploads == 0);
        assert(targetSwitches == 0);

        std::vector<uint32_t> cpuOut;
        MergedCompose(scene, screens, w, h, cpuOut, false, nullptr);
        assert(Capture(ra, w, h) == cpuOut);

        // Verify a crisp piece reuses cached pieceSig across unchanged frames and updates on change.
        Element textBox = Crop(0, 0, 0, 64, 32);
        textBox.dx = 10; textBox.dy = 10; textBox.crisp = true; textBox.drop = LAYER_OBJ;
        scene.items = { textBox, hitbox, borderOnly };
        comp.Uploads = 0;
        targetSwitches = 0;
        comp.Draw(scene, screens, w, h, false, nullptr);
        assert(comp.Uploads == 1);
        assert(targetSwitches == 1);
        const auto firstCrisp = Capture(ra, w, h);

        comp.Uploads = 0;
        targetSwitches = 0;
        comp.Draw(scene, screens, w, h, false, nullptr);
        assert(comp.Uploads == 0);
        assert(targetSwitches == 0);
        assert(Capture(ra, w, h) == firstCrisp);

        comp.Reset();
        trackedRenderer = nullptr;
        SDL_DestroyRenderer(ra);
        SDL_FreeSurface(sa);
    }
    SDL_Quit();
    std::cout << "Sharp target cache reuses unchanged pieces and invalidates on pixel or scale change.\n";
    return 0;
}
