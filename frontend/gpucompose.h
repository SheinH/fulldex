// Draws a merged-view scene with the SDL renderer: every piece is uploaded at DS
// resolution and the graphics card does the scaling, so the cost no longer depends on
// the size of the window. MergedCompose in merged.h draws the same picture on the CPU
// and is what the headless tests use; the two have to be kept in step.
#pragma once

#include <chrono>
#include <cstdio>
#include <vector>
#include <SDL.h>
#include "merged.h"
#include "widezc.h"

class GpuCompositor
{
public:
    explicit GpuCompositor(SDL_Renderer* renderer) : R(renderer)
    {
        // Filtered pieces with holes in them are drawn with premultiplied alpha, so that
        // the colour of a pixel that is left out does not bleed into its neighbours.
        Premultiplied = SDL_ComposeCustomBlendMode(SDL_BLENDFACTOR_ONE, SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,
            SDL_BLENDOPERATION_ADD, SDL_BLENDFACTOR_ONE, SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA, SDL_BLENDOPERATION_ADD);
    }

    // Collect per-piece / upload steady_clock timings only when profiling is enabled.
    bool Profile = false;

    // Destroy all owned SDL textures while the renderer R is still alive. Call before
    // SDL_DestroyRenderer / SDL_Quit; ~GpuCompositor does not destroy textures because
    // SDL_DestroyRenderer frees them itself and callers/tests may destroy R first.
    void Reset()
    {
        auto drop = [](Tex& x) {
            if (x.t) SDL_DestroyTexture(x.t);
            x = Tex{};
        };
        for (Tex& x : Slots) drop(x);
        Slots.clear();
        for (Tex& x : Sharp) drop(x);
        Sharp.clear();
        for (Tex& x : Crisp) drop(x);
        Crisp.clear();
        CrispAny.clear();
        CachedPremul.clear();
        drop(WideTex);
        drop(LiveTex);
        for (int i = 0; i < 2; i++)
        {
            drop(EdgeTex[i]);
            drop(EdgeInTex[i]);
            drop(FillTex[i]);
            drop(CoverTex[i]);
            drop(NarrowTex[i]);
            drop(BackdropWingTex[i]);
        }
        drop(WeatherTex);
        drop(BoxTex);
        drop(Frame);
        WideFillX0 = WideFillX1 = 0;
    }

    // Kept: the picture is composed into a texture of the window's size, so that a vblank which shows the last
    // picture again (FD_ViewRepeat) copies it in one draw instead of composing the scene a second time. The
    // picture is the same: the same scene drawn the same way into a texture, then copied one pixel to one pixel.
    // (Off: composed straight to the window, as before; the view sets it where it repeats pictures.)
    bool KeepFrame = false;
    void Draw(const Scene& scene, const ScreenImage screens[2], int outW, int outH, bool smooth, const WideImage* wide,
        bool reuse = false)
    {
        if (!KeepFrame)
        {
            Compose(scene, screens, outW, outH, smooth, wide);
            return;
        }
        if (reuse && Frame.t && Frame.w == outW && Frame.h == outH)
        {
            PresentFrame();
            ReusedFrames++;
            return;
        }
        SDL_Texture* const previous = SDL_GetRenderTarget(R);
        if (SDL_RenderTargetSupported(R) && MakeTarget(Frame, outW, outH) && Frame.t &&
            SDL_SetRenderTarget(R, Frame.t) == 0)
        {
            Compose(scene, screens, outW, outH, smooth, wide);
            SDL_SetRenderTarget(R, previous);
            PresentFrame();
            return;
        }
        // (No render targets: drawn straight to the window, as before, and nothing kept to repeat.)
        if (Frame.t) { SDL_DestroyTexture(Frame.t); Frame.t = nullptr; Frame.w = Frame.h = 0; }
        Compose(scene, screens, outW, outH, smooth, wide);
    }

    // Frames drawn from the kept picture (FD_ViewRepeat's vblanks), for the frontend's timing line.
    unsigned ReusedFrames = 0;
    // The kept picture, copied to the window.
    void PresentFrame()
    {
        if (!Frame.t) return;
        SDL_SetRenderTarget(R, nullptr);
        SDL_SetTextureBlendMode(Frame.t, SDL_BLENDMODE_NONE);
        SDL_SetTextureScaleMode(Frame.t, SDL_ScaleModeNearest);
        SDL_RenderCopy(R, Frame.t, nullptr, nullptr);
    }

private:
    void Compose(const Scene& scene, const ScreenImage screens[2], int outW, int outH, bool smooth, const WideImage* wide)
    {
        uint32_t bg = 0;
        if (scene.bgScreen >= 0) bg = screens[scene.bgScreen].pixels[scene.bgY * 256 + scene.bgX] & 0xFFFFFF;
        else if (scene.bgColor) bg = scene.bgColor & 0xFFFFFF;
        const bool useWide = scene.wide && !scene.narrow && wide && wide->pixels && wide->w > 0 && wide->h > 0;
        const MergedView v = MergedMakeView(outW, outH);
#if defined(__ANDROID__) && defined(SSR_GPU3D)
        // (SSR_WIDE_ZEROCOPY: the world's picture only in its texture. The piece over the world
        // leaves out its backdrop where the world has something, MergedWideCovers, which reads
        // the picture; liveOver likewise reads the picture on CPU in DrawWide / DrawLiveOver.
        // Read back first when needed. The frontend does this before the frame is drawn,
        // widezc.h; this is in case it did not.)
        WideImage zcWide;
        const bool needLiveOver = wide && wide->liveOver && !wide->held && !wide->placed && !wide->centerOnly &&
            wide->pixels && wide->w > 0 && wide->h > 0 &&
            (useWide || (scene.wide && scene.narrow && !scene.items.empty() && scene.items[0].screen >= 0 && v.originX > 0));
        if (wide && wide->zcTex && wide->zcStale && !wide->placed &&
            ((useWide && GpuTopHasBackdrop(scene, screens)) || needLiveOver))
        {
            zcWide = *wide;
            zcWide.zcStale = false;
            if (!GpuReadTexture(R, static_cast<SDL_Texture*>(wide->zcTex), const_cast<uint32_t*>(wide->pixels), wide->w, wide->h))
            {
                static int reported = 0;
                if (reported++ < 5) fprintf(stderr, "[wide] zero copy: the picture could not be read back: %s\n", SDL_GetError());
            }
            wide = &zcWide;
            WideReadBacks++;
        }
#endif

        SDL_SetRenderDrawBlendMode(R, SDL_BLENDMODE_NONE);
        SDL_SetRenderDrawColor(R, useWide ? 0 : (bg >> 16) & 0xFF, useWide ? 0 : (bg >> 8) & 0xFF, useWide ? 0 : bg & 0xFF, 255);
        SDL_RenderClear(R);

        if (useWide) DrawWide(scene, screens, outW, outH, v, smooth, *wide);
        else if (scene.edgeFill && !scene.items.empty() && scene.items[0].screen >= 0) DrawEdgeFill(screens[scene.items[0].screen], outW, v);
        else if ((scene.softBars || (scene.wide && scene.narrow)) && !scene.items.empty() && scene.items[0].screen >= 0 && v.originX > 0)
        {
            const bool held = scene.wide && scene.narrow && wide && MergedHeldWorld(*wide, screens[scene.items[0].screen], outW, outH);
            if (held) DrawWide(scene, screens, outW, outH, v, smooth, *wide);
            DrawNarrowBars(scene, screens[scene.items[0].screen], outW, outH, v, scene.wide && scene.narrow, held);
            // (Otherwise the 3D in front of the picture over the bars: WideImage::liveOver.)
            if (!held && scene.wide && scene.narrow && wide && wide->liveOver && !wide->held && !wide->placed && !wide->centerOnly && wide->pixels &&
                wide->w > 0 && wide->h > 0)
                DrawLiveOver(outW, outH, v, smooth, *wide);
        }

        int slot = 0;
        bool first = true;
        for (const Element& item : scene.items)
        {
            Element el = item;
            const bool isFirst = first;
            first = false;
            if (useWide && isFirst && wide->placed) continue;
            if (useWide && isFirst) el.drop |= LAYER_3D;
            // (Over the world, its backdrop where the world has something is left out: see
            // MergedWideCovers.)
            const bool overWorld = useWide && isFirst && !wide->placed;
            if (el.wideOnly && (!useWide || wide->centerOnly)) continue;
            if (!useWide || wide->centerOnly) el.holeCount = 0;
            const float s = v.unit * el.scale;
            SDL_Rect dst;
            dst.x = MergedPixel(v.originX + el.dx * v.unit);
            dst.y = MergedPixel(v.originY + el.dy * v.unit);
            dst.w = (int)(el.sw * s * el.stretchX + 0.5f);
            dst.h = (int)(el.sh * s + 0.5f);
            if (dst.w <= 0 || dst.h <= 0 || el.sw <= 0 || el.sh <= 0) continue;
            // The outline first, for a plain rectangle as for a piece (the chosen battle button's
            // outline is drawn around its backing rectangle: here it was left out, so the Switch
            // showed no outline on the chosen button).
            if (el.border)
            {
                int t = (int)(v.unit * (el.borderWidth ? el.borderWidth : 6) / 8.0f + 0.5f);
                if (t < 1) t = 1;
                SDL_SetRenderDrawBlendMode(R, SDL_BLENDMODE_NONE);
                SDL_SetRenderDrawColor(R, (el.borderColor >> 16) & 0xFF, (el.borderColor >> 8) & 0xFF, el.borderColor & 0xFF, 255);
                if (el.borderRadius <= 0)
                {
                    const SDL_Rect frame[4] = {
                        { dst.x - t, dst.y - t, dst.w + 2 * t, t }, { dst.x - t, dst.y + dst.h, dst.w + 2 * t, t },
                        { dst.x - t, dst.y, t, dst.h }, { dst.x + dst.w, dst.y, t, dst.h },
                    };
                    SDL_RenderFillRects(R, frame, 4);
                }
                else
                {
                    // A rounded outline, one row of spans at a time.
                    Spans.clear();
                    const float r = el.borderRadius * v.unit;
                    for (int y = dst.y - t; y < dst.y + dst.h + t; y++)
                        OutlineRow(dst.x, dst.y, dst.w, dst.h, t, r, y, [&](int xa, int xb) { Spans.push_back({ xa, y, xb - xa, 1 }); });
                    SDL_RenderFillRects(R, Spans.data(), (int)Spans.size());
                }
            }
            // Invisible touch-only hitboxes (alpha == 0): border was drawn above if set, skip fill/upload/draw.
            if (el.alpha == 0) continue;

            if (el.screen < 0)
            {
                SDL_SetRenderDrawBlendMode(R, el.alpha == 255 ? SDL_BLENDMODE_NONE : SDL_BLENDMODE_BLEND);
                SDL_SetRenderDrawColor(R, (el.keys[0] >> 16) & 0xFF, (el.keys[0] >> 8) & 0xFF, el.keys[0] & 0xFF, el.alpha);
                if (el.borderRadius <= 0)
                    SDL_RenderFillRect(R, &dst);
                else
                {
                    // With its corners rounded like its outline (as MergedCompose draws it): filled
                    // square, it covered the outline's corners.
                    Spans.clear();
                    const float r = el.borderRadius * v.unit;
                    for (int y = dst.y; y < dst.y + dst.h; y++)
                    {
                        int xa = dst.x, xb = dst.x + dst.w;
                        RoundedRowExtent(dst.x, dst.y, dst.w, dst.h, r, y, xa, xb);
                        if (xb > xa) Spans.push_back({ xa, y, xb - xa, 1 });
                    }
                    SDL_RenderFillRects(R, Spans.data(), (int)Spans.size());
                }
                continue;
            }
            const ScreenImage& src = screens[el.screen];

            const bool nearest = MergedNearest(el, v.unit * el.scale, smooth);
            // (Sharp pixels at an uneven scale: MergedSharp.)
            const bool sharp = nearest && MergedSharp(s * el.stretchX, s);
            const bool keyed = el.keys[0] != 0xFFFFFFFF || el.keyGrey;
            const bool spriteKey = el.dropSpriteCorner > 0 && src.flags;
            const bool plain = !(el.drop && src.flags) && !keyed && !spriteKey && el.alpha == 255 && el.cutX >= 256 && !el.holeCount;
            const int slotIndex = slot++;
            SDL_Texture* tex = Slot(slotIndex, el.sw, el.sh);
            if (!tex) continue;
            SDL_SetTextureScaleMode(tex, nearest ? SDL_ScaleModeNearest : SDL_ScaleModeLinear);
            // Uploading every piece every frame cost the Switch 13 ms a frame in a Gen 4
            // battle waiting for a command (the strip's thirty-odd pieces, none of them
            // changing): a piece the same as last frame keeps its texture. (Not the piece under
            // the widescreen world, whose holes follow the world's picture.)
            Tex& cached = Slots[slotIndex];
            const auto tp = Profile ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};
            const uint64_t sig = overWorld ? 0 : Signature(el, src, plain, nearest, sharp);
            if (Profile) SignatureMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - tp).count();
            if (!overWorld && cached.hasSig && cached.sig == sig)
            {
                SDL_SetTextureBlendMode(tex, plain ? SDL_BLENDMODE_NONE : (!nearest && slotIndex < (int)CachedPremul.size() && CachedPremul[slotIndex]) ? Premultiplied : SDL_BLENDMODE_BLEND);
                DrawPiece(tex, dst, el, sharp ? slotIndex : -1, &sig);
                if (sharp) DrawCrisp(el, src, dst, slotIndex, keyed, &sig);
                continue;
            }
            cached.hasSig = false;
            cached.sig = sig;
            const auto tu = Profile ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};
            bool uploaded = false;
            if (plain)
            {
                SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_NONE);
                uploaded = SDL_UpdateTexture(tex, nullptr, src.pixels + el.sy * 256 + el.sx, 256 * 4) == 0;
            }
            else
            {
                // Pixels that are left out get alpha 0.
                bool premul = !nearest && SDL_SetTextureBlendMode(tex, Premultiplied) == 0;
                if (!premul) SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
                if ((int)CachedPremul.size() <= slotIndex) CachedPremul.resize(slotIndex + 1);
                CachedPremul[slotIndex] = premul;
                Buf.resize((size_t)el.sw * el.sh);
                const uint32_t al = el.alpha;
                bool worldMapReady = false;
                auto worldPixel = [&](int x, int y) -> uint32_t {
                    // (Only backdrop pixels, and see-through 3D over a picture, need the mapping. Build it once if
                    // any occur; each column/row then reuses exactly the original sample coordinate.)
                    if (!worldMapReady)
                    {
                        WorldColumns.resize(el.sw); WorldRows.resize(el.sh);
                        for (int i = 0; i < el.sw; i++)
                            WorldColumns[i] = (int)std::floor(MergedWideX(v.originX + (el.sx + i + 0.5f) * v.unit, wide->w, outW, outH, wide->centerOnly));
                        for (int i = 0; i < el.sh; i++)
                            WorldRows[i] = wide->centerOnly
                                ? (int)((el.sy + i + 0.5f) * wide->h / 192.0f)
                                : (int)((v.originY + (el.sy + i + 0.5f) * v.unit) * wide->h / outH);
                        worldMapReady = true;
                    }
                    const int wx = WorldColumns[x], wy = WorldRows[y];
                    return wx >= 0 && wx < wide->w && wy >= 0 && wy < wide->h ? wide->pixels[(size_t)wy * wide->w + wx] : 0u;
                };
                auto worldCovers = [&](int x, int y) { return (worldPixel(x, y) >> 24) != 0; };
                for (int y = 0; y < el.sh; y++)
                {
                    const int sy = el.sy + y;
                    const uint32_t* row = src.pixels + sy * 256 + el.sx;
                    const uint8_t* frow = src.flags ? src.flags + sy * 256 + el.sx : nullptr;
                    uint32_t* out = &Buf[(size_t)y * el.sw];
                    for (int x = 0; x < el.sw; x++)
                    {
                        uint32_t c = row[x] & 0xFFFFFF;
                        bool skip = el.Skips(el.sx + x, sy) ||
                            (el.drop && frow && (LayerClass(frow[x]) & el.drop) &&
                                !(overWorld && wide->liveOver && MergedKeepSeeThrough(*wide, frow[x], worldPixel(x, y), el.sx + x, sy))) ||
                            (overWorld && frow && LayerClass(frow[x]) == LAYER_BACKDROP &&
                                worldCovers(x, y)) ||
                            (spriteKey && LayerClass(frow[x]) == LAYER_OBJ && std::min(x, el.sw - 1 - x) < el.dropSpriteCorner &&
                                std::min(y, el.sh - 1 - y) < el.dropSpriteCorner) ||
                            (keyed && MergedKeyed(el, c) &&
                                (!el.keyRing || std::min({ x, el.sw - 1 - x, y, el.sh - 1 - y }) < el.keyRing));
                        if (skip)
                            out[x] = premul ? 0 : c;
                        else if (premul && al != 255)
                            out[x] = (al << 24) | ((((c >> 16) & 0xFF) * al / 255) << 16) |
                                ((((c >> 8) & 0xFF) * al / 255) << 8) | ((c & 0xFF) * al / 255);
                        else
                            out[x] = (al << 24) | c;
                    }
                }
                uploaded = SDL_UpdateTexture(tex, nullptr, Buf.data(), el.sw * 4) == 0;
            }
            cached.hasSig = uploaded && !overWorld; // (A failed upload retries next frame.)
            if (Profile) (overWorld ? UnderWorldMs : UploadMs) += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - tu).count();
            Uploads++;
            DrawPiece(tex, dst, el, sharp ? slotIndex : -1, cached.hasSig ? &sig : nullptr);
            if (sharp) DrawCrisp(el, src, dst, slotIndex, keyed, !overWorld ? &sig : nullptr);
        }
        if (!useWide && scene.edgeFill && !scene.items.empty() && scene.items[0].screen >= 0)
        {
            DrawEdgeCover(screens[scene.items[0].screen], v);
            if (scene.wideBox[0] >= 0) DrawWideBox(screens[scene.items[0].screen], v, scene.wideBox[0], scene.wideBox[1], smooth);
        }
    }

private:
    // A texture, and for the pieces' slots what was last uploaded to it (Signature): a piece
    // whose pixels and settings are as last frame's is not uploaded again.
    struct Tex { SDL_Texture* t = nullptr; int w = 0, h = 0; uint64_t sig = 0; bool hasSig = false; uint64_t pieceSig = 0; bool hasPieceSig = false; };

    SDL_Texture* Make(Tex& x, int w, int h)
    {
        if (x.t && x.w == w && x.h == h) return x.t;
        if (x.t) SDL_DestroyTexture(x.t);
        x.t = SDL_CreateTexture(R, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, w, h);
        x.hasSig = false;
        x.hasPieceSig = false;
        x.w = w;
        x.h = h;
        return x.t;
    }

    // A texture to compose a whole picture into (SDL's render targets), kept at the window's size.
    SDL_Texture* MakeTarget(Tex& x, int w, int h)
    {
        if (x.t && x.w == w && x.h == h) return x.t;
        if (x.t) SDL_DestroyTexture(x.t);
        x.t = SDL_CreateTexture(R, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, w, h);
        x.hasSig = false;
        x.w = w;
        x.h = h;
        return x.t;
    }

    // TEXT STAYS SHARP (GitHub #183): a piece drawn with MergedSharp's even pixels has its
    // seams blended, which softened the text of message boxes and menus. Its 2D background
    // layers (the game's text boxes, menus and windows: they do not move with the camera, so
    // they cannot shimmer) are drawn again over it with nearest pixels, as before 1.6.
    void DrawCrisp(const Element& el, const ScreenImage& src, const SDL_Rect& dst, int slotIndex, bool keyed,
        const uint64_t* pieceSig = nullptr)
    {
        if (!src.flags || el.alpha != 255) return;
        if ((int)Crisp.size() <= slotIndex) { Crisp.resize(slotIndex + 1); CrispAny.resize(slotIndex + 1, 0); }
        Tex& x = Crisp[slotIndex];
        SDL_Texture* t = Make(x, el.sw, el.sh);
        if (!t) return;
        if (!(pieceSig && x.hasSig && x.hasPieceSig && x.pieceSig == *pieceSig))
        {
            uint64_t h = 1469598103934665603ull;
            auto mix = [&h](uint64_t v) { h = (h ^ v) * 1099511628211ull; };
            mix((uint64_t)(el.screen + 1) << 48 | (uint64_t)el.sx << 32 | (uint64_t)el.sy << 16 | (uint64_t)el.sw);
            mix((uint64_t)el.sh << 32 | (uint64_t)el.drop << 16 | (keyed ? 1u : 0u));
            for (uint32_t k : el.keys) mix(k);
            mix((uint64_t)el.keyTolerance << 32 | (uint32_t)el.keyRing);
            mix((uint64_t)(uint32_t)el.keyGrey);
            mix((uint64_t)el.cutX << 32 | (uint32_t)el.cutY);
            mix((uint32_t)el.holeCount);
            for (int i = 0; i < el.holeCount; i++)
                for (int j = 0; j < 4; j++) mix((uint32_t)el.holes[i][j]);
            for (int y = 0; y < el.sh; y++)
            {
                const uint32_t* row = src.pixels + (el.sy + y) * 256 + el.sx;
                const uint8_t* f = src.flags + (el.sy + y) * 256 + el.sx;
                for (int i = 0; i < el.sw; i++) mix((uint64_t)f[i] << 32 | row[i]);
            }
            if (!x.hasSig || x.sig != h)
            {
                x.hasSig = false;
                x.hasPieceSig = false;
                x.sig = h;
                CrispBuf.assign((size_t)el.sw * el.sh, 0);
                bool any = false;
                for (int y = 0; y < el.sh; y++)
                    for (int i = 0; i < el.sw; i++)
                    {
                        const int sx = el.sx + i, sy = el.sy + y;
                        const uint8_t lc = LayerClass(src.flags[sy * 256 + sx]);
                        if (lc < 1 || lc > 0x0F || (el.drop & lc) || el.Skips(sx, sy)) continue;
                        const uint32_t c = src.pixels[sy * 256 + sx] & 0xFFFFFF;
                        if (keyed && MergedKeyed(el, c) &&
                            (!el.keyRing || std::min({ i, el.sw - 1 - i, y, el.sh - 1 - y }) < el.keyRing))
                            continue;
                        CrispBuf[(size_t)y * el.sw + i] = 0xFF000000 | c;
                        any = true;
                    }
                if (SDL_UpdateTexture(t, nullptr, CrispBuf.data(), el.sw * 4) != 0) return;
                x.hasSig = true;
                CrispAny[slotIndex] = any;
            }
            if (pieceSig) { x.pieceSig = *pieceSig; x.hasPieceSig = true; }
            else x.hasPieceSig = false;
        }
        if (!CrispAny[slotIndex]) return;
        SDL_SetTextureScaleMode(t, SDL_ScaleModeNearest);
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
        if (el.flipX || el.flipY)
            SDL_RenderCopyEx(R, t, nullptr, &dst, 0.0, nullptr,
                (SDL_RendererFlip)((el.flipX ? SDL_FLIP_HORIZONTAL : 0) | (el.flipY ? SDL_FLIP_VERTICAL : 0)));
        else
            SDL_RenderCopy(R, t, nullptr, &dst);
    }

    // sig: the piece's Signature, when its texture holds just that (nullptr: a piece uploaded anew every frame).
    void DrawPiece(SDL_Texture* tex, const SDL_Rect& dst, const Element& el, int sharpSlot = -1, const uint64_t* sig = nullptr)
    {
        // SHARP PIXELS AT AN UNEVEN SCALE (MergedSharp): the piece is first blown up a whole
        // number of times with nearest pixels, into a texture of its own, and that is drawn
        // filtered to its place, so that only the seams between pixels are blended.
        int tw = 0, th = 0;
        if (sharpSlot >= 0 && SDL_RenderTargetSupported(R) &&
            SDL_QueryTexture(tex, nullptr, nullptr, &tw, &th) == 0 && tw > 0 && th > 0)
        {
            const int k = std::clamp((int)std::ceil(std::max((float)dst.w / tw, (float)dst.h / th)), 1, 8);
            if ((int)Sharp.size() <= sharpSlot) Sharp.resize(sharpSlot + 1);
            Tex& x = Sharp[sharpSlot];
            if (!x.t || x.w != tw * k || x.h != th * k)
            {
                if (x.t) SDL_DestroyTexture(x.t);
                x.t = SDL_CreateTexture(R, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, tw * k, th * k);
                x.w = tw * k;
                x.h = th * k;
                x.hasSig = false;
            }
            SDL_BlendMode mode = SDL_BLENDMODE_BLEND;
            SDL_GetTextureBlendMode(tex, &mode);
            SDL_Texture* was = SDL_GetRenderTarget(R);
            // Reuse the integer-upscaled target when the piece's signature is unchanged, avoiding
            // a render-target switch per static UI piece on tiled mobile GPUs.
            if (x.t && sig && x.hasSig && x.sig == *sig)
            {
                SDL_SetTextureScaleMode(x.t, SDL_ScaleModeLinear);
                SDL_SetTextureBlendMode(x.t, mode);
                tex = x.t;
            }
            else if (x.t && SDL_SetRenderTarget(R, x.t) == 0)
            {
                x.hasSig = false;
                SDL_SetTextureScaleMode(tex, SDL_ScaleModeNearest);
                SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_NONE);
                const bool copied = SDL_RenderCopy(R, tex, nullptr, nullptr) == 0;
                SDL_SetTextureBlendMode(tex, mode);
                SDL_SetRenderTarget(R, was);
                // (An enhancement failure must not replace fresh source pixels with an old target.)
                if (copied)
                {
                    SDL_SetTextureScaleMode(x.t, SDL_ScaleModeLinear);
                    SDL_SetTextureBlendMode(x.t, mode);
                    tex = x.t;
                    if (sig) { x.sig = *sig; x.hasSig = true; }
                }
            }
        }
        // (A mirrored piece, as MergedCompose draws it: the message box's closing edge in
        // the battle strip was drawn the wrong way round here, a dark line beside the text.)
        if (el.flipX || el.flipY)
            SDL_RenderCopyEx(R, tex, nullptr, &dst, 0.0, nullptr,
                (SDL_RendererFlip)((el.flipX ? SDL_FLIP_HORIZONTAL : 0) | (el.flipY ? SDL_FLIP_VERTICAL : 0)));
        else
            SDL_RenderCopy(R, tex, nullptr, &dst);
    }

    // What a piece's texture is made from: its source pixels (and their layers, when they
    // decide what is left out or DrawCrisp reads them) and everything else that goes into the upload.
    static uint64_t Signature(const Element& el, const ScreenImage& src, bool plain, bool nearest, bool sharp = false)
    {
        uint64_t h = 1469598103934665603ull;
        auto mix = [&h](uint64_t v) { h = (h ^ v) * 1099511628211ull; };
        const bool flags = (!plain || sharp) && src.flags;
        mix((uint64_t)(el.screen + 1) << 48 | (uint64_t)el.sx << 32 | (uint64_t)el.sy << 16 | (uint64_t)el.sw);
        mix((uint64_t)el.sh << 32 | (uint64_t)el.alpha << 24 | (uint64_t)el.drop << 16 | (plain ? 1u : 0u) | (nearest ? 2u : 0u) | (flags ? 4u : 0u));
        for (uint32_t k : el.keys) mix(k);
        mix((uint64_t)el.keyTolerance << 32 | (uint32_t)el.keyRing);
        mix((uint64_t)(uint32_t)el.keyGrey);
        mix((uint64_t)el.cutX << 32 | (uint32_t)el.cutY);
        mix((uint64_t)el.dropSpriteCorner << 32 | (uint32_t)el.holeCount);
        for (int i = 0; i < el.holeCount; i++)
            for (int j = 0; j < 4; j++) mix((uint32_t)el.holes[i][j]);
        for (int y = 0; y < el.sh; y++)
        {
            const uint32_t* row = src.pixels + (el.sy + y) * 256 + el.sx;
            // (Two pixels a step: the words of a row are mixed as 64-bit values.)
            int x = 0;
            for (; x + 1 < el.sw; x += 2) mix((uint64_t)row[x] << 32 | row[x + 1]);
            if (x < el.sw) mix(row[x]);
            if (flags)
            {
                const uint8_t* f = src.flags + (el.sy + y) * 256 + el.sx;
                uint64_t acc = 0;
                for (int i = 0; i < el.sw; i++)
                {
                    acc = acc << 8 | f[i];
                    if ((i & 7) == 7) { mix(acc); acc = 0; }
                }
                mix(acc);
            }
        }
        return h;
    }

    SDL_Texture* Slot(int i, int w, int h)
    {
        if ((int)Slots.size() <= i) Slots.resize(i + 1);
        return Make(Slots[i], w, h);
    }

    void DrawBackdropWing(const Scene& scene, const ScreenImage& top, const WideImage& wide,
        int outW, int outH, const MergedView& v, bool smooth, int side, bool handled[192])
    {
        if (!scene.keepWideOverBackdrop || !wide.transparentRear) return;
        const int wingStart = side ? std::max(0, (int)(v.originX + 255 * v.unit)) : 0;
        const int wingEnd = side ? outW : std::min(outW, (int)std::ceil(v.originX + v.unit - 0.5f));
        const int seam = side ? (int)(v.originX + 256 * v.unit) : (int)std::ceil(v.originX - 0.5f);
        const int width = wingEnd - wingStart;
        if ((side ? seam >= outW : seam <= 0) || width <= 0) return;

        BackdropWing.clear();
        BackdropCoverage.resize(width);
        for (int y = 0; y < 192; ++y)
        {
            if (!top.edgeFlat || !(top.edgeFlat[y * 2 + side] & melonDS::SsrEdge3DGap)) continue;
            const auto c = MergedEdgeContinuation(scene, top, y, side);
            const int col = MergedEdgeColumn(top, y, side);
            if (!MergedBackdropGap(scene, top, wide, y, col, side, c) || MergedBlankRow(top, y)) continue;
            const MergedWingCoverage coverage(wide, v, outW, outH, y, smooth);
            const int start = side && col == 255 ? seam : wingStart;
            const int end = !side && col == 0 ? seam : wingEnd;
            int covered = 0;
            for (int x = start; x < end; ++x)
            {
                BackdropCoverage[x - wingStart] = coverage.Opaque(x);
                covered += BackdropCoverage[x - wingStart];
            }
            if (!covered) continue;
            handled[y] = true;
            if (covered == end - start) continue;
            for (int x = start; x < end; ++x)
            {
                if (BackdropCoverage[x - wingStart]) continue;
                if (BackdropWing.empty()) BackdropWing.assign((size_t)width * 192, 0);
                BackdropWing[(size_t)y * width + x - wingStart] = 0xFF000000u | c.rgb;
            }
        }

        // Reuse a small texture spanning only the margin. A fully covered wing needs no upload.
        if (!BackdropWing.empty())
        {
            SDL_Texture* tex = Make(BackdropWingTex[side], width, 192);
            const SDL_Rect dst = { wingStart, (int)v.originY, width, (int)(192 * v.unit + 0.5f) };
            if (!tex || SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND) != 0 ||
                SDL_SetTextureScaleMode(tex, SDL_ScaleModeNearest) != 0 ||
                SDL_UpdateTexture(tex, nullptr, BackdropWing.data(), width * 4) != 0 ||
                SDL_RenderCopy(R, tex, nullptr, &dst) != 0)
            {
                std::fill_n(handled, 192, false);
                return;
            }
        }
    }

    // The widescreen 3D picture with the game's fade, and the continuation of whatever 2D
    // reaches the left or right edge of the top screen (a wipe closing in, a flash).
    void DrawWide(const Scene& scene, const ScreenImage screens[2], int outW, int outH, const MergedView& v, bool smooth,
        const WideImage& wide)
    {
        const int fillX0 = (int)std::floor(MergedWideX(v.originX, wide.w, outW, outH, wide.centerOnly));
        const int fillX1 = (int)std::ceil(MergedWideX(v.originX + 256 * v.unit, wide.w, outW, outH, wide.centerOnly));
        const uint32_t* px = nullptr;
        // (Not with the 3D in front of a picture (liveOver): its see-through pixels are changed here first.)
        if (wide.zcTex && !wide.placed && !wide.liveOver)
        {
            // (zcStale: every row has something drawn at both ends, so there is nothing to fill.)
            px = wide.zcStale ? wide.pixels : MergedFillWideHoles(wide, fillX0, fillX1, WideFilled);
        }
        SDL_Texture* tex = nullptr;
        if (px && px == wide.pixels)
        {
            const auto t0 = Profile ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};
            // (SSR_WIDE_ZEROCOPY: drawn by the graphics chip into this texture, nothing to upload.
            // Bound once by hand and let go of, so that SDL binds it again for its draw: what
            // another context drew into a texture is seen where it is bound after that finished.)
            tex = static_cast<SDL_Texture*>(wide.zcTex);
            SDL_GL_BindTexture(tex, nullptr, nullptr);
            SDL_GL_UnbindTexture(tex);
            WideZeroCopies++;
            if (Profile) WideUploadMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        }
        else
        {
            tex = Make(WideTex, wide.w, wide.h);
            if (!tex) return;
            // (A game can publish its world every other frame. Keep the uploaded picture while
            // the producer's serial and the hole-fill boundaries stay the same. Fades and 2D
            // pieces still draw every frame; untracked/battle pictures always upload.)
            if (wide.placed || !wide.serial || !WideTex.hasSig || WideTex.sig != wide.serial ||
                fillX0 != WideFillX0 || fillX1 != WideFillX1 || wide.liveOver)
            {
                const auto t0 = Profile ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};
                if (!px) px = wide.placed ? wide.pixels : MergedFillWideHoles(wide, fillX0, fillX1, WideFilled);
                // (With the 3D in front of a picture, its see-through pixels over black: MergedSeeThroughOverBlack.)
                if (wide.liveOver && !wide.placed)
                {
                    WideOver.resize((size_t)wide.w * wide.h);
                    for (size_t i = 0; i < WideOver.size(); i++) WideOver[i] = MergedSeeThroughOverBlack(px[i]);
                    px = WideOver.data();
                }
                const bool uploaded = SDL_UpdateTexture(tex, nullptr, px, wide.w * 4) == 0;
                WideTex.hasSig = uploaded && !wide.placed && wide.serial != 0 && !wide.liveOver;
                WideTex.sig = wide.serial;
                WideFillX0 = fillX0; WideFillX1 = fillX1;
                if (Profile) WideUploadMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
                WideUploads++;
            }
        }
        SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_NONE);
        SDL_SetTextureScaleMode(tex, smooth ? SDL_ScaleModeLinear : SDL_ScaleModeNearest);
        if (wide.placed)
        {
            // The widened top screen, at its place in the view.
            SDL_SetTextureColorMod(tex, 255, 255, 255);
            const SDL_FRect dst = { v.originX + wide.baseX * v.unit, v.originY, wide.w * v.unit, wide.h * v.unit };
            SDL_RenderCopyF(R, tex, nullptr, &dst);
            return;
        }
        int k = 255;
        if (wide.fadeMode == 2) k = 255 * (16 - wide.fade) / 16;
        SDL_SetTextureColorMod(tex, k, k, k);
        SDL_Rect worldRect;
        if (wide.centerOnly)
        {
            worldRect = { (int)std::lround(v.originX), (int)std::lround(v.originY),
                (int)std::lround(256 * v.unit), (int)std::lround(192 * v.unit) };
        }
        else
        {
            int x0, x1;
            MergedViewColumns(outW, outH, x0, x1);
            worldRect = { x0, 0, x1 - x0, outH };
        }
        SDL_RenderCopy(R, tex, nullptr, &worldRect);
        if (wide.fadeMode == 1 && wide.fade)
        {
            SDL_SetRenderDrawBlendMode(R, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(R, 255, 255, 255, 255 * wide.fade / 16);
            SDL_RenderFillRect(R, wide.centerOnly ? &worldRect : nullptr);
        }

        const ScreenImage& top = screens[scene.items[0].screen];
        if (!top.flags) return;
        const int left = (int)v.originX, right = (int)(v.originX + 256 * v.unit);
        const int y0 = (int)v.originY, h = (int)(192 * v.unit + 0.5f);
        // Rows of the top screen that are only black backdrop (a door's wipe): black across the view.
        {
            SDL_SetRenderDrawBlendMode(R, SDL_BLENDMODE_NONE);
            SDL_SetRenderDrawColor(R, 0, 0, 0, 255);
            for (int y = 0; y < 192;)
            {
                if (!MergedBlankRow(top, y)) { y++; continue; }
                int e = y;
                while (e < 192 && MergedBlankRow(top, e)) e++;
                const SDL_Rect r = { wide.centerOnly ? worldRect.x : 0, y0 + (int)(y * v.unit),
                    wide.centerOnly ? worldRect.w : outW, (int)(e * v.unit + 0.5f) - (int)(y * v.unit) };
                SDL_RenderFillRect(R, &r);
                y = e;
            }
        }
        if (wide.centerOnly) return;
        // Each row's continuation is rgb * eva / 16 + world * evb / 16 (see EdgeContinuation):
        // drawn premultiplied, with evb / 16 as the alpha that the world below is multiplied
        // by. Where the renderer can't blend that way, the usual blending comes close.
        if (EdgeMode == SDL_BLENDMODE_INVALID)
            EdgeMode = SDL_ComposeCustomBlendMode(SDL_BLENDFACTOR_ONE, SDL_BLENDFACTOR_SRC_ALPHA, SDL_BLENDOPERATION_ADD,
                SDL_BLENDFACTOR_ZERO, SDL_BLENDFACTOR_ONE, SDL_BLENDOPERATION_ADD);
        bool edgeNone[2][192];
        for (int side = 0; side < 2; side++)
        {
            bool backdropHandled[192] = {};
            DrawBackdropWing(scene, top, wide, outW, outH, v, smooth, side, backdropHandled);
            // A 16-pixel-wide texture per side, repeated outwards from the screen's edge: a
            // row that goes on as a pattern has its 16 edge pixels in it, any other row its
            // one colour 16 times.
            bool any = false, anyInner = false;
            for (int y = 0; y < 192; y++)
            {
                const EdgeContinuation c = backdropHandled[y] ? EdgeContinuation{0, 0, 16}
                    : MergedEdgeContinuation(scene, top, y, side);
                edgeNone[side][y] = !backdropHandled[y] && c.none();
                any |= !c.none();
                // (Continued from the next column in: the outermost column, the 3D world alone,
                // is covered by the same, or a slit shows at the screen's edge. Elsewhere: left as it is.)
                const bool inner = !c.none() && MergedEdgeColumn(top, y, side) != (side ? 255 : 0);
                anyInner |= inner;
                EdgeIn[y] = EdgeCustomFailed ? 0u : 0xFF000000u;
                uint32_t* row = &Edge[y * 16];
                if (c.pattern)
                {
                    const int from = c.row >= 0 ? c.row : y; // (another of the band's rows where a sprite is over this one's edge)
                    if (inner) EdgeIn[y] = (EdgeCustomFailed ? 0xFF000000u : 0u) | (top.pixels[from * 256 + (side ? 239 : 16)] & 0xFFFFFF);
                    for (int k = 0; k < 16; k++)
                        row[k] = (EdgeCustomFailed ? 0xFF000000u : 0u) | (top.pixels[from * 256 + (side ? 240 : 0) + k] & 0xFFFFFF);
                    continue;
                }
                uint32_t r = (c.rgb >> 16) & 0xFF, g = (c.rgb >> 8) & 0xFF, b = c.rgb & 0xFF;
                uint32_t px;
                if (!EdgeCustomFailed)
                {
                    r = std::min(255u, r * c.eva / 16);
                    g = std::min(255u, g * c.eva / 16);
                    b = std::min(255u, b * c.eva / 16);
                    px = (uint32_t)std::min(255, c.evb * 255 / 16) << 24 | r << 16 | g << 8 | b;
                }
                else
                {
                    // src * a + world * (1 - a), with a = 1 - evb / 16 and src scaled to match.
                    const int a = 16 - std::min(c.evb, 16);
                    if (a > 0)
                    {
                        r = std::min(255u, r * c.eva / a);
                        g = std::min(255u, g * c.eva / a);
                        b = std::min(255u, b * c.eva / a);
                    }
                    px = (uint32_t)(a * 255 / 16) << 24 | r << 16 | g << 8 | b;
                }
                std::fill(row, row + 16, px);
                if (inner) EdgeIn[y] = px;
            }
            if (!any) continue;
            const float barW = side == 0 ? (float)left : (float)(outW - right);
            if (barW <= 0) continue;
            SDL_Texture* e = Make(EdgeTex[side], 16, 192);
            if (!e) continue;
            if (EdgeCustomFailed || SDL_SetTextureBlendMode(e, EdgeMode) != 0)
            {
                if (!EdgeCustomFailed)
                {
                    EdgeCustomFailed = true;
                    side--; // the same side again, with the colours for the usual blending
                    continue;
                }
                SDL_SetTextureBlendMode(e, SDL_BLENDMODE_BLEND);
            }
            SDL_SetTextureScaleMode(e, SDL_ScaleModeNearest);
            SDL_UpdateTexture(e, nullptr, Edge, 16 * 4);
            // Copies 16 base pixels wide, outwards from the screen's edge (the last one cut at
            // the edge of the view).
            const float tw = 16 * v.unit;
            for (int k = 0; k * tw < barW; k++)
            {
                const float x = side == 0 ? v.originX - (k + 1) * tw : v.originX + 256 * v.unit + k * tw;
                const float x0 = std::max(x, 0.0f), x1 = std::min(x + tw, (float)outW);
                if (x1 <= x0) continue;
                const SDL_Rect src = { (int)std::lround((x0 - x) / v.unit), 0,
                    std::max(1, (int)std::lround((x1 - x0) / v.unit)), 192 };
                const SDL_FRect dst = { x0, (float)y0, x1 - x0, (float)h };
                SDL_RenderCopyF(R, e, &src, &dst);
            }
            if (anyInner)
                if (SDL_Texture* in = Make(EdgeInTex[side], 1, 192))
                {
                    SDL_SetTextureBlendMode(in, EdgeCustomFailed ? SDL_BLENDMODE_BLEND : EdgeMode);
                    SDL_SetTextureScaleMode(in, SDL_ScaleModeNearest);
                    SDL_UpdateTexture(in, nullptr, EdgeIn, 4);
                    const SDL_FRect dst = { side ? v.originX + 255 * v.unit : v.originX, (float)y0, v.unit, (float)h };
                    SDL_RenderCopyF(R, in, nullptr, &dst);
                }
        }
        // The weather's particles beside the screen (Scene::weatherObj, weatherRepeat): the top
        // screen's sprites (or the backgrounds named), drawn again one screen width to the left
        // and to the right. Built and uploaded once into a single shared texture, then drawn on
        // both sides.
        if (const uint8_t classes = scene.WeatherClasses(); classes && (left > 0 || right < outW))
        {
            if (SDL_Texture* w = Make(WeatherTex, 256, 192))
            {
                // (Rows where 2D is continued beside the screen are left out, reusing edgeNone from above.)
                bool anyWeather = false;
                for (int y = 0; y < 192; y++)
                {
                    uint32_t* row = &Weather[y * 256];
                    if (!(edgeNone[0][y] && edgeNone[1][y]))
                    {
                        std::fill(row, row + 256, 0u);
                        continue;
                    }
                    for (int x = 0; x < 256; x++)
                    {
                        const int i = y * 256 + x;
                        const uint8_t lc = LayerClass(top.flags[i]);
                        const uint32_t px = (lc & classes) ? 0xFF000000u | (top.pixels[i] & 0xFFFFFF)
                            : scene.weatherBg && lc == scene.weatherBg ? 0xC0000000u | (top.pixels[i] & 0xFFFFFF) : 0u; // (see Scene::weatherBg)
                        row[x] = px;
                        anyWeather |= px != 0;
                    }
                }
                if (anyWeather)
                {
                    SDL_SetTextureBlendMode(w, SDL_BLENDMODE_BLEND);
                    SDL_SetTextureScaleMode(w, SDL_ScaleModeNearest);
                    SDL_UpdateTexture(w, nullptr, Weather, 256 * 4);
                    for (int side = 0; side < 2; side++)
                    {
                        const SDL_FRect dst = { v.originX + (side ? 256 : -256) * v.unit, (float)y0, 256 * v.unit, (float)h };
                        SDL_RenderCopyF(R, w, nullptr, &dst);
                    }
                }
            }
        }
        (void)outH;
    }

    // The bars beside a 4:3 picture on a wide view (MergedNarrowBars): a colour per row.
    // The 3D drawn now beside a 4:3 picture, over the bars there as over the picture: blended by its alpha (where
    // it draws nothing, the bars). As it is: not with the holes beside the world filled, which would be opaque.
    void DrawLiveOver(int outW, int outH, const MergedView& v, bool smooth, const WideImage& wide)
    {
        SDL_Texture* tex = Make(LiveTex, wide.w, wide.h);
        if (!tex || SDL_UpdateTexture(tex, nullptr, wide.pixels, wide.w * 4) != 0) return;
        SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(tex, smooth ? SDL_ScaleModeLinear : SDL_ScaleModeNearest);
        const int k = wide.fadeMode == 2 ? 255 * (16 - wide.fade) / 16 : 255;
        SDL_SetTextureColorMod(tex, k, k, k);
        int x0, x1;
        MergedViewColumns(outW, outH, x0, x1);
        const SDL_Rect worldRect = { x0, 0, x1 - x0, outH };
        const int left = (int)v.originX, right = (int)(v.originX + 256 * v.unit);
        const SDL_Rect sides[2] = { { x0, 0, left - x0, outH }, { right, 0, x1 - right, outH } };
        for (const SDL_Rect& clip : sides)
        {
            if (clip.w <= 0) continue;
            SDL_RenderSetClipRect(R, &clip);
            SDL_RenderCopy(R, tex, nullptr, &worldRect);
        }
        SDL_RenderSetClipRect(R, nullptr);
    }

    void DrawNarrowBars(const Scene& scene, const ScreenImage& top, int outW, int outH, const MergedView& v, bool calm, bool held = false)
    {
        uint32_t bars[2][192];
        MergedNarrowBars(top, bars[0], bars[1], calm);
        // (Over the held world only the band's rows: see MergedHeldWorld.)
        if (held) std::fill(&bars[0][0], &bars[0][0] + 2 * 192, 0u);
        if (calm) MergedNarrowBands(scene, top, bars[0], bars[1]);
        const int left = (int)v.originX, right = (int)(v.originX + 256 * v.unit);
        const float y0 = v.originY, h = 192 * v.unit;
        for (int side = 0; side < 2; side++)
        {
            SDL_Texture* t = Make(NarrowTex[side], 1, 192);
            if (!t) continue;
            SDL_SetTextureBlendMode(t, held ? SDL_BLENDMODE_BLEND : SDL_BLENDMODE_NONE);
            SDL_SetTextureScaleMode(t, SDL_ScaleModeNearest);
            SDL_UpdateTexture(t, nullptr, bars[side], 4);
            const SDL_FRect dst = side == 0 ? SDL_FRect { 0, y0, (float)left, h } : SDL_FRect { (float)right, y0, (float)(outW - right), h };
            if (dst.w > 0) SDL_RenderCopyF(R, t, nullptr, &dst);
        }
        (void)outH;
    }

    // The bars beside a battle: each row's outermost pixel that isn't black (EdgeFillColour),
    // darkening outwards (see Scene::edgeFill). The darkening is baked into a 16-pixel-wide texture per side.
    void DrawEdgeFill(const ScreenImage& top, int outW, const MergedView& v)
    {
        const int left = (int)v.originX, right = (int)(v.originX + 256 * v.unit);
        if (left <= 0) return;
        const int y0 = (int)v.originY, h = (int)(192 * v.unit + 0.5f);
        for (int side = 0; side < 2; side++)
        {
            for (int y = 0; y < 192; y++)
            {
                const uint32_t c = EdgeFillColour(top, y, side);
                for (int x = 0; x < 16; x++)
                {
                    // Column 0 is the outer edge on the left side, the inner one on the right.
                    const int d = side ? x : 15 - x;
                    const uint32_t k = 256 - (256 - EdgeFillOuter) * d / 15;
                    Fill[y * 16 + x] = 0xFF000000 | ((((c >> 16) & 0xFF) * k >> 8) << 16) | ((((c >> 8) & 0xFF) * k >> 8) << 8) | ((c & 0xFF) * k >> 8);
                }
            }
            SDL_Texture* t = Make(FillTex[side], 16, 192);
            if (!t) continue;
            SDL_SetTextureBlendMode(t, SDL_BLENDMODE_NONE);
            SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear);
            SDL_UpdateTexture(t, nullptr, Fill, 16 * 4);
            const SDL_Rect dst = side == 0 ? SDL_Rect { 0, y0, left, h } : SDL_Rect { right, y0, outW - right, h };
            SDL_RenderCopy(R, t, nullptr, &dst);
        }
    }

    // After the screen: its own black outermost columns beside an edge fill take the bar's
    // colour (EdgeFillInset, as MergedCompose does), two columns a side, the rest left clear.
    void DrawEdgeCover(const ScreenImage& top, const MergedView& v)
    {
        const int left = (int)v.originX, right = (int)(v.originX + 256 * v.unit);
        if (left <= 0) return;
        const int y0 = (int)v.originY, h = (int)(192 * v.unit + 0.5f), w = (int)(2 * v.unit + 0.5f);
        for (int side = 0; side < 2; side++)
        {
            bool any = false;
            for (int y = 0; y < 192; y++)
            {
                const int inset = EdgeFillInset(top, y, side);
                const uint32_t c = EdgeFillColour(top, y, side) & 0xFFFFFF;
                for (int x = 0; x < 2; x++)
                {
                    // Column 0 is the screen's column 0 on the left side, its column 254 on the right.
                    const bool on = side ? x >= 2 - inset : x < inset;
                    Cover[y * 2 + x] = on ? 0xFF000000 | c : 0;
                    any |= on;
                }
            }
            if (!any) continue;
            SDL_Texture* t = Make(CoverTex[side], 2, 192);
            if (!t) continue;
            SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
            SDL_SetTextureScaleMode(t, SDL_ScaleModeNearest);
            SDL_UpdateTexture(t, nullptr, Cover, 2 * 4);
            const SDL_Rect dst = side == 0 ? SDL_Rect { left, y0, w, h } : SDL_Rect { right - w, y0, w, h };
            SDL_RenderCopy(R, t, nullptr, &dst);
        }
    }

    // A text box widened to the view (Scene::wideBox), over the screen: its rows as WideBoxPixel
    // gives them, one texture from `shift` columns left of the screen to as far right of it.
    void DrawWideBox(const ScreenImage& top, const MergedView& v, int y0, int y1, bool smooth)
    {
        const int shift = WideBoxShift(v.originX, v.unit);
        if (shift <= 0 || y0 < 0 || y1 >= 192 || y1 < y0) return;
        const int w = 256 + 2 * shift, h = y1 - y0 + 1;
        BoxBuf.resize((size_t)w * h);
        for (int y = 0; y < h; y++)
        {
            const WideBoxRow f = WideBoxFill(top, y0 + y);
            for (int x = 0; x < w; x++)
                BoxBuf[(size_t)y * w + x] = 0xFF000000 | WideBoxPixel(top, y0 + y, x - shift, shift, f);
        }
        SDL_Texture* t = Make(BoxTex, w, h);
        if (!t) return;
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_NONE);
        SDL_SetTextureScaleMode(t, smooth ? SDL_ScaleModeLinear : SDL_ScaleModeNearest);
        SDL_UpdateTexture(t, nullptr, BoxBuf.data(), w * 4);
        const SDL_Rect dst = { (int)(v.originX - shift * v.unit), (int)(v.originY + y0 * v.unit),
                               (int)(w * v.unit + 0.5f), (int)(h * v.unit + 0.5f) };
        SDL_RenderCopy(R, t, nullptr, &dst);
    }

public:
    // Time spent handing the widescreen picture to the renderer (for the frontend's timing line).
    double WideUploadMs = 0;
    unsigned WideUploads = 0;
    // (SSR_WIDE_ZEROCOPY: pictures drawn from the graphics chip's texture without an upload, and
    // read back here for the piece over the world.)
    unsigned WideZeroCopies = 0, WideReadBacks = 0;
    // (For SSR_EMU_PROF: the pieces' signatures, the piece under the world, the other pieces
    // that were uploaded, and how many were.)
    double SignatureMs = 0, UnderWorldMs = 0, UploadMs = 0;
    unsigned Uploads = 0;

private:
    SDL_Renderer* R;
    SDL_BlendMode Premultiplied;
    std::vector<Tex> Slots;
    std::vector<Tex> Sharp; // (each slot's piece blown up for MergedSharp)
    std::vector<Tex> Crisp;          // (each sharp slot's 2D layers, nearest: DrawCrisp)
    std::vector<uint8_t> CrispAny;
    std::vector<uint32_t> CrispBuf;
    std::vector<bool> CachedPremul; // (each slot's last blend mode, for a texture not uploaded again)
    Tex Frame; // (the composed picture kept for a repeated vblank)
    Tex WideTex, LiveTex, EdgeTex[2], EdgeInTex[2], FillTex[2], CoverTex[2], NarrowTex[2], WeatherTex;
    Tex BackdropWingTex[2];
    std::vector<uint32_t> BackdropWing;
    std::vector<uint8_t> BackdropCoverage;
    int WideFillX0 = 0, WideFillX1 = 0;
    uint32_t Fill[16 * 192];
    uint32_t Cover[2 * 192];
    Tex BoxTex;
    std::vector<uint32_t> BoxBuf;
    std::vector<SDL_Rect> Spans;
    std::vector<uint32_t> Buf, WideFilled, WideOver;
    std::vector<int> WorldColumns, WorldRows;
    uint32_t Edge[16 * 192];
    uint32_t EdgeIn[192]; // the screen's own outermost column, where a row is continued from the next one in
    uint32_t Weather[256 * 192];
    SDL_BlendMode EdgeMode = SDL_BLENDMODE_INVALID;
    bool EdgeCustomFailed = false;
};
