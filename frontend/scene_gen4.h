// frontend/scene_gen4.h -- written by tools/native/make_scene_gen4.py from main.cpp: do not edit, run it again.
//
// HeartGold's and SoulSilver's layouts as main.cpp's pickScene chooses them, for a program with no melonDS (the native
// HeartGold and SoulSilver on libntr: tools/native/ntr_scenes.py). The probes are the game functions of the same
// names, told by the game (Gen4Watch); what pickScene reads of main.cpp's state is the picker's own, or handed in.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

#include "merged.h"
#include "scene_gen4_env.h"
#include "platinum.h"

struct Gen4ScenePicker : Gen4PickerEnv
{
    int probeStartMenu = -1;
    int probeStartMenuWait = -1;
    int probeBattleInput = -1;
    std::vector<int> probeSave;
    std::vector<int> probeChoice;
    int probeMart = -1;
    std::vector<int> probeTouch;
    int probeFieldMap = -1;
    int probeEvolution = -1;
    int probeLeaves = -1;
    std::vector<int> probeSaveWrite;

    // (main.cpp's probes, found by name once the watch has the names)
    void FindProbes()
    {
        probeStartMenu = focusProbe("Task_StartMenu");
        probeStartMenuWait = focusProbe("Task_StartMenu_WaitApp");
        probeBattleInput = focusProbe("BattleInput_CheckTouch");
        probeSave = { focusProbe("sub_0203D264"), focusProbe("sub_0203D288"), focusProbe("sub_0203D2CC"), focusProbe("sub_0203D2EC"), focusProbe("sub_0203D304"), focusProbe("TouchSaveApp_HandleSaveConfirmation") };
        probeChoice = { focusProbe("ov27_0225C434") };
        probeMart = focusProbe("ov31_0225D7A0");
        probeTouch = { focusProbe("TouchscreenHitbox_FindRectAtTouchHeld"), focusProbe("TouchscreenHitbox_FindRectAtTouchNew"), focusProbe("TouchscreenHitbox_FindHitboxAtTouchNew"), focusProbe("TouchscreenHitbox_FindHitboxAtTouchHeld"), focusProbe("TouchscreenHitbox_TouchHeldIsIn"), focusProbe("TouchscreenHitbox_TouchNewIsIn") };
        probeFieldMap = focusProbe("FieldMap_Main");
        probeEvolution = focusProbe("EvolutionScene_Task");
        probeLeaves = focusProbe("Task_LeavesEffect");
        probeSaveWrite = { focusProbe("HandleWriteSaveAsync_NormalData"), focusProbe("HandleWriteSaveAsync_PCBoxes") };
        envProbeFieldMap = probeFieldMap;
        probeStartMenuWaitEnv = probeStartMenuWait;
    }

    Scene Pick(bool cursorInUse, float viewWidth, const ScreenImage* screens)
    {
        Scene sc;
        g_dexShown = 0;
        auto only = [&](const char* name, int screen) {
            sc.name = name;
            sc.items = { FullScreen(screen) };
        };
        if (singleView())
        {
            // The game has put everything on the visible screen: the world is widened on a wide
            // view, a battle's edges are continued, and any other screen's bars take its colours.
            only("single", 0);
            if (sectionActive("OVY_12"))
            {
                sc.name = "battle";
                // The bag and party screens are 4:3 pages: no scene to continue past their edges.
                sc.edgeFill = viewWidth >= 300 && !singleScreenFlag[3];
                // The ROM says which command panel is up (1 main, 2 fight only, 4 moves) and what
                // is chosen. On a wide view they stand as a strip along the bottom, as in the
                // recomp of the original game, with the scene above left alone.
                const int menu = singleScreenFlag[1], sel = singleScreenFlag[2];
                if (menu != stripPubMenu || sel != stripPubSel) { stripPubMenu = menu; stripPubSel = sel; stripSel = sel; }
                // Same moves as the ROM's main menu: left/right along the row, up/down between rows of 2.
                if (menu == 1 || menu == 2)
                    for (char k : stripNav)
                        stripSel = k == 'L' ? std::max(0, stripSel - 1) : k == 'R' ? std::min(3, stripSel + 1)
                                 : k == 'U' ? (stripSel >= 2 ? stripSel - 2 : stripSel)
                                            : (stripSel < 2 ? stripSel + 2 : stripSel);
                stripNav.clear();
                const int shown = (menu == 1 || menu == 2) ? stripSel : sel;
                if (viewWidth >= 300 && (menu == 1 || menu == 2 || menu == 4))
                {
                    const float L = 128 - viewWidth / 2;
                    sc.name = menu == 4 ? "battle-moves" : "battle-cmd";
                    sc.items.push_back(FillRect(L, 137, (int)viewWidth + 1, 55, 0x20242C));
                    sc.items.push_back(FillRect(L, 137, (int)viewWidth + 1, 1, 0x5A6270));
                    Element label = { 0, 16, 153, 62, 16, L + 4.5f, 139.5f, 1.0f, 0, 255, false };
                    Element label2 = { 0, 16, 169, 80, 16, L + 64.5f, 139.5f, 1.0f, 0, 255, false };
                    if (menu != 4) {
                        sc.items.push_back(FillRect(L + 4, 139, 141, 16, 0xFFFFFF));
                        sc.items.push_back(label);
                        sc.items.push_back(label2);
                    }
                    const size_t firstButton = sc.items.size();
                    const float gap = 6;
                    const bool moves = menu == 4;
                    const int bw = moves ? 78 : 50, bh = moves ? 22 : 18;
                    const float sb = std::min(33.0f / bh, (viewWidth - 8 - 3 * gap) / (4 * bw));
                    float x = 128 - (4 * bw * sb + 3 * gap) / 2;
                    const float y = 156.5f + (33 - bh * sb) / 2;
                    for (int i = 0; i < 4; i++)
                    {
                        const int sx = moves ? 5 + (i & 1) * 80 : 133 + (i & 1) * 52;
                        const int sy = moves ? 141 + (i >> 1) * 24 : 149 + (i >> 1) * 20;
                        Element b = { 0, sx, sy, bw, bh, x, y, sb, 0, 255, false };
                        b.border = true;
                        b.borderColor = i == shown ? 0xF04040 : 0x101218;
                        b.borderWidth = i == shown ? 16 : 6;
                        sc.items.push_back(b);
                        x += bw * sb + gap;
                    }
                    (void)firstButton;
                }
            }
            else
            {
                if (sectionActive("field")) singleFieldFrame = frame;
                sc.wide = viewWidth > 256.5f && (fieldActive() || (singleFieldFrame && frame - singleFieldFrame < 20));
                if (sc.wide && screens) sc.weatherObj = MergedParticleWeather(screens[0]);
                if (sc.wide && probeActive(probeLeaves)) sc.weatherRepeat = LAYER_BG2 | LAYER_BG3; // (as below)
            }
            return sc;
        }
        auto startMenu = [&]() {
            // (SAVE chosen: its screen, the saved game's orange card, is up on the touch screen
            // while the start menu's task still runs, for a second or two before the save's own
            // functions do: that screen whole, not cut to the menu's panel.)
            if (screens && screens[1].pixels)
            {
                auto orange = [&](int x, int y) {
                    const uint32_t c = screens[1].pixels[y * 256 + x];
                    const int r = (c >> 16) & 0xFF, g = (c >> 8) & 0xFF, b = c & 0xFF;
                    return r > 200 && g > 100 && g < 190 && b < 110;
                };
                if (orange(40, 20) && orange(20, 60) && orange(236, 20))
                {
                    only("save", 1);
                    return;
                }
            }
            only("start-menu", 0);
            // (Not while the touch screen is black, the menu closing into an application or
            // the save: it was a black box over the world for a few frames.)
            if (screens && screens[1].pixels && ScreenBlank(screens[1].pixels)) return;
            // On a wide view the panel stands at the right edge, mostly beside the overworld.
            // On the touch screen the panel is x 3-164, y 0-187: a grey frame two pixels wide at
            // its sides and foot, rounded at the foot's corners, round a dark green edge, with the
            // screen's background beside and below it. It is cut inside the frame (x 5-162, y 0-185),
            // the outline standing in for the frame all round, on a backing of the edge's colour
            // that squares off the corners (the frame's grey in them left out): no background
            // under the panel and the same edge on all four sides.
            const uint32_t* tb = screens && screens[1].pixels ? screens[1].pixels : nullptr;
            const uint32_t edge = tb ? (tb[100 * 256 + 5] & 0xFFFFFF) : 0x188241;
            const uint32_t frame = tb ? (tb[100 * 256 + 3] & 0xFFFFFF) : 0x494949;
            const int px0 = 5, pw = 158, ph = 186;
            // Flush with the view's right edge. With the Running Shoes button (a bar as wide as the
            // panel under it, its key and state under that: see shoesPix) the two stand as one
            // column in the middle of the view's height, a little smaller to fit.
            const float menuScale = shoesSeen || viewWidth < 300 ? 0.75f : 0.8f;
            const float menuX = 128 + viewWidth / 2 - pw * menuScale;
            const float below = shoesSeen ? SHOES_GAP + (SHOES_H - 4) * menuScale + SHOES_LABEL : 0;
            const float menuY = (192 - ph * menuScale - below) / 2;
            // (The backing runs on past the view's edge, so the panel meets it whatever the
            // rounding to whole pixels, the outline there off the view.)
            Element back{ -1, 0, 0, pw + 2, ph, menuX, menuY, menuScale, 0, 255, false };
            back.keys[0] = edge;
            back.border = true;
            sc.items.push_back(back);
            Element panel{ 1, px0, 0, pw, ph, menuX, menuY, menuScale, 0, 255, false };
            panel.keys[0] = frame;
            panel.keyRing = 2;
            sc.items.push_back(panel);
            // Its heading (the X button's sign and MENU, on the bar along the top, rows 0-15) is
            // left of the panel's middle: moved to the middle, the bar's colour where it was.
            if (!tb) return;
            bool bar = true;
            for (int x = px0; x < px0 + pw && bar; x++) bar = (tb[x] & 0xFFFFFF) == edge && (tb[15 * 256 + x] & 0xFFFFFF) == edge;
            int x0 = 256, x1 = -1, y0 = 192, y1 = -1;
            for (int y = 1; y < 15 && bar; y++)
                for (int x = px0; x < px0 + pw; x++)
                    if ((tb[y * 256 + x] & 0xFFFFFF) != edge)
                    {
                        x0 = std::min(x0, x); x1 = std::max(x1, x);
                        y0 = std::min(y0, y); y1 = std::max(y1, y);
                    }
            if (!bar || x1 < x0 || x1 - x0 > pw - 20) return;
            x0--; x1++; y0--; y1++; // (a pixel of the bar round it)
            const float shift = px0 + pw / 2.0f - (x0 + x1 + 1) / 2.0f;
            if (std::fabs(shift) < 1) return;
            Element cover{ -1, 0, 0, x1 - x0 + 1, y1 - y0 + 1, menuX + (x0 - px0) * menuScale, menuY + y0 * menuScale, menuScale, 0, 255, false };
            cover.keys[0] = edge;
            sc.items.push_back(cover);
            sc.items.push_back({ 1, x0, y0, x1 - x0 + 1, y1 - y0 + 1, menuX + (x0 - px0 + shift) * menuScale, menuY + y0 * menuScale,
                menuScale, 0, 255, false });
        };

        // The safety net below must not flash up for the few frames in which the field map is
        // not running during a door transition, so its condition has to hold for a while.
        static int spreadFrames = 0;
        const bool topFading = screens && screens[0].pixels && ScreenBlank(screens[0].pixels);
        // Fly lands with the X menu's task gone quiet and the field map not yet running for about a
        // second, the world already drawn on the top screen: that is not a screen without a layout
        // (the two screens joined at 4:3 flashed up for a second after every Fly).
        static unsigned lastMenuTask = 0;
        if (probeActive(probeStartMenu)) lastMenuTask = frame;
        const bool worldAfterMenu = lastMenuTask && frame - lastMenuTask < 900 && screens && screens[0].flags &&
            LayerClass(screens[0].flags[60 * 256 + 128]) == LAYER_3D && LayerClass(screens[0].flags[100 * 256 + 20]) == LAYER_3D;
        // (A hack rebuilt with the overworld's code changed (Origin HeartGold), whose field map
        // function was never found: its overworld is told by the 3D world on the top screen, or
        // the two screens stood joined the whole time it was walked about, its touch menu waiting.)
        const bool blindWorld = (probeFieldMap < 0 || !ProbeLast(probeFieldMap)) && screens && screens[0].flags &&
            LayerClass(screens[0].flags[60 * 256 + 128]) == LAYER_3D && LayerClass(screens[0].flags[100 * 256 + 20]) == LAYER_3D;
        if (std::any_of(std::begin(probeTouch), std::end(probeTouch), probeActive) && !fieldActive() && !topFading && !worldAfterMenu &&
            !blindWorld && !gen4BattleIdleBlind(screens) &&
            !appActive("Battle") && !appActive("TitleScreen") && !appActive("IntroMovie") && !appActive("Credits"))
            spreadFrames++;
        else
            spreadFrames = 0;
        if (manualFlip)
            only("manual", wantBottom ? 0 : 1);
        else if (appActive("MainMenu") && viewWidth >= 300)
        {
            // The start menu (CONTINUE with the saved game, NEW GAME, ...) is all on the touch
            // screen; the top one is black. That screen at full height, its plain blue continued
            // to the view's edges instead of black bars.
            only("launch-menu", 1);
            sc.bgScreen = 1;
            sc.bgX = 2;
            sc.bgY = 96;
        }
        else if (appActive("TitleScreen") && !ScreenBlank(screens[0].pixels) && !ScreenBlank(screens[1].pixels))
            // The title screen (the logo above, Ho-Oh or Lugia flying below): the two side by
            // side, as the other games show theirs, instead of the logo alone. (Not the opening
            // movie: its two screens are one tall picture, the sky above the sea.)
            sc = Stack("title", { Crop(0, 0, 0, 256, 192), Crop(1, 0, 0, 256, 192) }, true, viewWidth);
        else if (appActive("IntroMovie") && !ScreenBlank(screens[1].pixels))
            // The opening movie: its two screens are one tall picture (the night sky above, the
            // sea with the moon and the legendary bird below, where most of it happens), shown
            // as on a DS, one above the other; the bottom one alone while the top is one colour.
            sc = ScreenBlank(screens[0].pixels) ? Stack("movie", { Crop(1, 0, 0, 256, 192) }, false, viewWidth)
                                                      : Stack("movie", { Crop(0, 0, 0, 256, 192), Crop(1, 0, 0, 256, 192) }, false, viewWidth);
        else if (appActive("PokemonSummary") && ScreenBlank(screens[0].pixels))
            // Fading in or out: black, not the card's empty frames on black.
            only("summary", 0);
        else if (appActive("PokemonSummary"))
        {
            // The page's card is one tall card split across the screens; its two halves stand
            // side by side after the column with the page's name and the Pokemon's name,
            // picture and item, on the page's colour. The page tabs and the party grid are
            // left out; the D-pad does both. The game frames the card on its right only (it
            // runs off the screen on the left), so the halves are cut from inside that frame
            // and each gets an even frame of its own, with what is drawn on it centred (the
            // moves list, for one, stands left of the middle).
            const uint32_t page = screens[0].pixels[100 * 256 + 1] & 0xFFFFFF;
            const uint32_t frame = 0x414141;
            Element side = Crop(0, 152, 8, 104, 184), upper = Crop(0, 0, 22, 147, 170), lower = Crop(1, 0, 0, 147, 160);
            // The lower half keeps the EXP bar, which overlaps the frame's bottom edge: the
            // edge's shading and its rounded corner are left out around it.
            lower.keys[0] = screens[1].pixels[158 * 256 + 1] & 0xFFFFFF;
            lower.keyRing = 2;
            lower.cutX = 143;
            lower.cutY = 154;
            // A move chosen on the moves page: its category, power, accuracy and description
            // come up beside the list on the lower screen, where the page tabs and the party
            // grid were (GitHub #11). They run off the screen at the right. The stats stay;
            // the details are a fourth panel. On a wide view the four sit in one row, shrunk
            // to fit. On a narrow view two rows are larger: the Pokemon and its stats above,
            // the moves and the details below.
            const uint32_t* lpx = screens[1].pixels;
            const bool moveDetails = (lpx[5 * 256 + 140] & 0xFFFFFF) == frame &&
                (lpx[6 * 256 + 200] & 0xFFFFFF) == frame && (lpx[161 * 256 + 140] & 0xFFFFFF) == frame;
            // Choosing a move to forget for a new one (a TM, a level-up): the new move has a
            // panel of its own below the list and the details have a Cancel button under them,
            // both beyond the card's usual bottom edge.
            // The selection outline covers row 185 on the new move and Forget!
            // button. The outer border at 186 stays visible in both states.
            const bool learning = moveDetails && (lpx[186 * 256 + 60] & 0xFFFFFF) == frame &&
                (lpx[186 * 256 + 10] & 0xFFFFFF) == frame;
            if (moveDetails)
                lower.sw = 130; // the list and its right edge, not the details beside it
            if (learning)
                lower.sh = 190;
            const float pad = 4, gap = 6, margin = 6, h = 189;
            const int cardW = upper.sw;
            const float card = cardW + 2 * pad;
            const int rowCards = moveDetails ? 3 : 2;
            const float rowW = side.sw + rowCards * card + rowCards * gap;
            const float rowScale = std::min((192 - 2 * margin) / h, (viewWidth - 2 * margin) / rowW);
            const float gridW = card + gap + card;
            const float gridH = h + gap + h;
            const float gridScale = std::min((192 - 2 * margin) / gridH, (viewWidth - 2 * margin) / gridW);
            const bool grid = moveDetails && gridScale > rowScale;
            const float scale = grid ? gridScale : rowScale;
            const float spanW = grid ? gridW : rowW;
            const float spanH = grid ? gridH : h;
            const float left = 128 - spanW * scale / 2;
            const float top = 96 - spanH * scale / 2;
            const float sideX = grid ? left + (card - side.sw) * scale / 2.0f : left;
            const float statsX = grid ? left + (card + gap) * scale : left + (side.sw + gap) * scale;
            const float movesX = grid ? left : statsX + (card + gap) * scale;
            const float detailsX = grid ? statsX : movesX + (card + gap) * scale;
            const float row2 = grid ? top + (h + gap) * scale : top;
            float x = sideX;
            float y = top;
            sc.name = "summary";
            {
                // The name and item boxes run off the screen at the right, and the item box
                // off its bottom too: they are closed with mirrored copies of their left and
                // top edges, and the column's shaded strip at the right is painted over
                // beside them, as is the header's shaded end.
                const uint32_t* px = screens[0].pixels;
                const uint32_t column = px[100 * 256 + 154] & 0xFFFFFF;
                Element back = FillRect(x, y, side.sw, (int)h, column);
                back.scale = scale;
                back.border = true;
                back.borderColor = frame;
                back.borderRadius = 3;
                sc.items.push_back(back);
                auto at = [&](Element e, int sx, int sy) {
                    e.scale = scale;
                    e.dx = x + (sx - 152) * scale;
                    e.dy = y + (sy - 8) * scale;
                    sc.items.push_back(e);
                };
                at(side, 152, 8);
                at(FillRect(0, 0, 10, 16, px[15 * 256 + 153] & 0xFFFFFF), 246, 8);
                auto inBox = [&](int sy) {
                    for (int sx = 156; sx <= 158; sx++)
                        if ((px[sy * 256 + sx] & 0xFFFFFF) == frame) return true;
                    return false;
                };
                for (int sy = 26; sy < 192;)
                {
                    int end = sy;
                    while (end < 192 && inBox(end) == inBox(sy)) end++;
                    if (!inBox(sy)) at(FillRect(0, 0, 4, end - sy, column), 246, sy);
                    sy = end;
                }
                Element right = Crop(0, 152, 26, 6, 166);
                right.flipX = true;
                at(right, 250, 26);
                Element bottom = Crop(0, 152, 156, 98, 2);
                bottom.flipY = true;
                at(bottom, 152, 192);
                Element corner = Crop(0, 152, 156, 6, 2);
                corner.flipX = corner.flipY = true;
                at(corner, 250, 192);
            }
            const float cardX[2] = { statsX, movesX };
            const float cardY[2] = { top, row2 };
            Element* halves[2] = { &upper, &lower };
            for (int half = 0; half < 2; half++)
            {
                Element* e = halves[half];
                x = cardX[half];
                y = cardY[half];
                Element back = FillRect(x, y, cardW + 2 * (int)pad, (int)h, page);
                back.scale = scale;
                back.border = true;
                back.borderColor = frame;
                back.borderRadius = 3;
                sc.items.push_back(back);
                // What is drawn on the card comes in blocks, one above the other with the page's
                // colour between them; each block is centred across the panel, and all of them
                // together top to bottom.
                const uint32_t* px = screens[e->screen].pixels;
                const uint32_t edge = e->keys[0];
                auto drawn = [&](int sx, int sy) {
                    const uint32_t c = px[sy * 256 + sx] & 0xFFFFFF;
                    return c != page && !(sy >= e->sy + e->sh - e->keyRing && c == edge) &&
                        !e->Skips(sx, sy);
                };
                struct Block { int y0, y1, x0, x1; };
                std::vector<Block> blocks;
                int blank = 2;
                for (int sy = e->sy; sy < e->sy + e->sh; sy++)
                {
                    int r0 = cardW, r1 = -1;
                    for (int sx = 0; sx < e->sw; sx++)
                        if (drawn(sx, sy))
                        {
                            r0 = std::min(r0, sx);
                            r1 = sx;
                        }
                    if (r1 < 0)
                    {
                        blank++;
                        continue;
                    }
                    if (blank >= 2 || blocks.empty())
                        blocks.push_back({ sy, sy, r0, r1 });
                    Block& bl = blocks.back();
                    bl.y1 = sy;
                    bl.x0 = std::min(bl.x0, r0);
                    bl.x1 = std::max(bl.x1, r1);
                    blank = 0;
                }
                if (!blocks.empty())
                {
                    const float top = y + (pad + (h - 2 * pad - (blocks.back().y1 + 1 - blocks[0].y0)) / 2.0f) * scale;
                    for (const Block& bl : blocks)
                    {
                        Element piece = *e;
                        piece.sx = bl.x0;
                        piece.sw = bl.x1 - bl.x0 + 1;
                        piece.sy = bl.y0;
                        piece.sh = bl.y1 - bl.y0 + 1;
                        piece.scale = scale;
                        piece.dx = x + (pad + (cardW - piece.sw) / 2.0f) * scale;
                        piece.dy = top + (bl.y0 - blocks[0].y0) * scale;
                        sc.items.push_back(piece);
                        // A box the game runs off the screen or into the card's frame (the
                        // ability, the number of ribbons) gets sides of its own.
                        if (bl.x0 == 0 || bl.x1 == cardW - 1)
                            for (float bx : { piece.dx - 2 * scale, piece.dx + piece.sw * scale })
                            {
                                Element side = FillRect(bx, piece.dy, 2, piece.sh, frame);
                                side.scale = scale;
                                sc.items.push_back(side);
                            }
                    }
                }
            }
            if (moveDetails)
            {
                x = detailsX;
                y = row2;
                Element back = FillRect(x, y, cardW + 2 * (int)pad, (int)h, page);
                back.scale = scale;
                back.border = true;
                back.borderColor = frame;
                back.borderRadius = 3;
                sc.items.push_back(back);
                Element details = Crop(1, 128, 5, 128, learning ? 186 : 158);
                details.scale = scale;
                details.dx = x + (pad + (cardW - details.sw - 2) / 2.0f) * scale;
                details.dy = y + (h - details.sh) / 2.0f * scale;
                sc.items.push_back(details);
                // The panel's right edge is past the screen, so the card closes it.
                Element edge = FillRect(details.dx + details.sw * scale, details.dy, 2, details.sh, frame);
                edge.scale = scale;
                sc.items.push_back(edge);
            }
            sc.bgScreen = 0;
            sc.bgX = 1;
            sc.bgY = 100;
        }
        else if (appActive("Bag"))
            // The bag screen with the description of the chosen item above it (the box at the
            // bottom of the other screen, rows 142-191; the picture of the bag above it is left
            // out).
            sc = Stack("bag", { Crop(0, 0, 142, 256, 50), Crop(1, 0, 0, 256, 192) }, false, viewWidth);
        else if (appActive("PCBox"))
            // The selected Pokemon's info card from the other screen beside the box.
        {
            sc = SideBySide("pc-box", Crop(0, 0, 34, 216, 156), Crop(1, 0, 0, 256, 192), viewWidth);
            sc.bgScreen = 0;
            sc.bgX = 236;
            sc.bgY = 100;
        }
        else if (appActive("Pokedex"))
        {
            // Every Pokedex page fills both screens, so they are joined into one page: as one
            // tall picture for the closed cover (red at both left edges), otherwise as a spread
            // with the entry on the left and the list or controls on the right.
            auto red = [&](int screen) {
                uint32_t c = screens[screen].pixels[100 * 256 + 10];
                return ((c >> 16) & 0xFF) > 180 && ((c >> 8) & 0xFF) < 100 && (c & 0xFF) < 100;
            };
            bool cover = red(0) && red(1);
            uint32_t title = screens[0].pixels[8 * 256 + 200];
            auto light = [](uint32_t c) { return ((c >> 16) & 0xFF) > 235 && ((c >> 8) & 0xFF) > 235 && (c & 0xFF) > 235; };
            // The list page has a red title bar and, once the cover has slid away, bare paper
            // between the picture and the description.
            int bare = 0;
            for (int y = 127; y < 131; y++)
                for (int x = 4; x < 96; x++) bare += light(screens[0].pixels[y * 256 + x]);
            bool listPage = ((title >> 16) & 0xFF) > 200 && ((title >> 8) & 0xFF) < 90 && (title & 0xFF) < 90 && bare > 280;
            // The detail pages have a coloured title bar on the top screen and a blue tab bar
            // at the foot of the bottom screen.
            uint32_t tab = screens[1].pixels[176 * 256 + 63];
            bool tabPage = !light(title) && (tab & 0xFF) > 150 && ((tab >> 16) & 0xFF) < 120 && !listPage &&
                (((title >> 16) & 0xFF) < 200 || ((title >> 8) & 0xFF) > 90);
            // The cover is one picture over both screens that slides away to the left as the
            // Pokedex opens (and back as it closes, the screens fading out meanwhile). While it
            // is still at the bottom screen's left edge the tall picture stays: as a spread its
            // two halves beside the pages looked like the Pokedex twice (GitHub #12).
            {
                static uint32_t coverFrame = 0;
                const uint32_t now = frame;
                const uint32_t e = screens[1].pixels[100 * 256 + 10];
                const int er = (e >> 16) & 0xFF, eg = (e >> 8) & 0xFF, eb = e & 0xFF;
                const bool coverEdge = er >= 60 && er * 2 > eg * 5 && er * 2 > eb * 5; // (red, or darkened by a fade)
                if (cover)
                    coverFrame = now;
                else if (!listPage && !tabPage && coverEdge && coverFrame && now - coverFrame < 40)
                    cover = true;
            }
            auto put = [&](Element e, float x, float y, float scale) {
                e.dx = x;
                e.dy = y;
                e.scale = scale;
                sc.items.push_back(e);
            };
            const float W = viewWidth, L = 128 - W / 2;
            // The list as one page: the pieces of the entry on the top screen are laid out
            // again around the number grid. A title bar runs across the top; on the left are
            // the name, the picture and the type and size card; on the right the description
            // sits above the grid and its buttons. From screens `top` and `bot`, moved right by
            // `off`.
            auto listPieces = [&](int top, int bot, float off) {
                auto putKeyed = [&](Element e, float x, float y, float scale) {
                    for (size_t k = 0; k < 4 && k < g_dexRuling.size(); k++) e.keys[k] = g_dexRuling[k];
                    put(e, x, y, scale);
                };
                const float l = L + off, t = 0.77f, barH = 17 * t;
                for (float x = l; x < l + W; x += 100 * t) put(Crop(top, 140, 0, 100, 17), x, 0, t);
                put(Crop(top, 0, 0, 80, 17), l, 0, t);
                const float leftW = W * 0.43f, rightW = W - leftW, rx = l + leftW;
                const float nameW = 156 * t;
                putKeyed(Crop(top, 100, 21, 156, 39), l + (leftW - nameW) / 2, barH + 3, t);
                const float statsY = 192 - 64 * t - 2;
                putKeyed(Crop(top, 100, 62, 156, 64), l + (leftW - nameW) / 2, statsY, t);
                const float picTop = barH + 3 + 39 * t, picS = std::min((statsY - picTop) / 102, leftW / 96);
                putKeyed(Crop(top, 4, 24, 96, 102), l + (leftW - 96 * picS) / 2, picTop + (statsY - picTop - 102 * picS) / 2, picS);
                const float descS = std::min(t, (rightW - 4) / 248), descH = 56 * descS;
                putKeyed(Crop(top, 4, 132, 248, 56), rx + (rightW - 248 * descS) / 2, barH + 2, descS);
                const float gridTop = barH + 2 + descH + 1, gridS = std::min((192 - gridTop) / 192, rightW / 256);
                put(Crop(bot, 0, 0, 256, 192), rx + (rightW - 256 * gridS) / 2, 192 - 192 * gridS, gridS);
            };
            // The screens show a strip of the cover 256 pixels wide followed by the pages,
            // scrolled left by `shift` as the Pokedex opens (8 pixels a frame) and back as it
            // closes. It is found by matching the kept cover, allowing for the fade that ends
            // the closing.
            const auto& unit = topUnitOf() == 0 ? engA : engB;
            const int fadeMode = (unit.MasterBrightness >> 14) & 3;
            const int fade = (fadeMode == 1 || fadeMode == 2) ? std::min<int>(unit.MasterBrightness & 0x1F, 16) : 0;
            auto faded = [&](uint32_t c) {
                uint32_t out = 0;
                for (int sh = 0; sh < 24; sh += 8)
                {
                    int v = (c >> sh) & 0xFF;
                    v = fadeMode == 1 ? v + (255 - v) * fade / 16 : v - v * fade / 16;
                    out |= (uint32_t)v << sh;
                }
                return out;
            };
            auto alike = [&](uint32_t a, uint32_t b) {
                if (!fade) return (a & 0xFFFFFF) == (b & 0xFFFFFF);
                for (int sh = 0; sh < 24; sh += 8)
                    if (std::abs((int)((a >> sh) & 0xFF) - (int)((b >> sh) & 0xFF)) > 12) return false;
                return true;
            };
            int shift = -1;
            for (int d = 0; g_dexCoverKept && d <= 240 && shift < 0; d++)
            {
                bool same = true;
                for (int y : { 20, 150 })
                    for (int x = 0; x + d < 256 && same; x += 3)
                        same = alike(screens[0].pixels[y * 256 + x], faded(g_dexCover[0][y * 256 + x + d]));
                if (same) shift = d;
            }
            // Kept while it is shown closed (red at both left edges, the green slot in its
            // circle, no fade), unless it has already started to move.
            const uint32_t slot = screens[0].pixels[95 * 256 + 128];
            const bool closedNow = !fade && (screens[0].pixels[100 * 256 + 10] & 0xFFFFFF) == 0xEB3030 &&
                (screens[1].pixels[100 * 256 + 10] & 0xFFFFFF) == 0xEB3030 && ((slot >> 8) & 0xFF) > 180 && ((slot >> 16) & 0xFF) < 100;
            if (closedNow && shift <= 0)
            {
                memcpy(g_dexCover[0], screens[0].pixels, sizeof g_dexCover[0]);
                memcpy(g_dexCover[1], screens[1].pixels, sizeof g_dexCover[1]);
                g_dexCoverKept = true;
                shift = 0;
            }
            if (W >= 300 && (shift >= 0 || cover))
            {
                // A wide view: the cover fills it, the edge of the pages under it (a dark line
                // and an arrow) at the view's right edge and its button bar continued to both
                // edges, and it slides across the whole view in step with the screens, the
                // pages coming in behind it where the screens show them (GitHub #12).
                const int d = std::max(shift, 0);
                const bool live = d == 0; // (the screens show the whole cover)
                const int st = live ? 0 : 2, sb = live ? 1 : 3;
                const float k = 0.5f, T = d / 256.0f * W, right = L + W - T;
                sc.name = "pokedex-cover";
                sc.items.clear();
                if (live) g_dexShown = 1;
                auto add = [&](Element e, float x, float y, float stretch) {
                    e.dx = x;
                    e.dy = y;
                    e.scale = k;
                    e.stretchX = stretch;
                    sc.items.push_back(e);
                };
                if (!live)
                {
                    // The list page beside it, joined to its edge: as last shown, or before
                    // it has been, the part that the screens show (the pages stay still under
                    // the sliding cover, so that is their right `d` columns; while it closes
                    // the bottom screen's are not quite the list page's).
                    sc.items.push_back(FillRect(L - 1, -1, (int)W + 3, 194, g_dexPaper));
                    if (g_dexPagesKept) listPieces(4, 5, right - L);
                    const size_t first = sc.items.size();
                    if (!g_dexPagesKept && !fade) listPieces(0, 1, right - L);
                    for (size_t i = first; i < sc.items.size();)
                    {
                        Element& e = sc.items[i];
                        const int cut = 256 - d - e.sx;
                        if (cut >= e.sw)
                        {
                            sc.items.erase(sc.items.begin() + i);
                            continue;
                        }
                        if (cut > 0)
                        {
                            e.sx += cut;
                            e.sw -= cut;
                            e.dx += cut * e.scale;
                        }
                        i++;
                    }
                }
                const uint32_t red = live ? screens[0].pixels[100 * 256 + 10] & 0xFFFFFF : 0xEB3030;
                sc.items.push_back(FillRect(L - 1, -1, (int)std::ceil(right - L) + 1, 194, red));
                add(Crop(st, 0, 0, 240, 192), 64 - T, 0, 1);
                add(Crop(sb, 0, 0, 240, 20), 64 - T, 96, 1);
                add(Crop(sb, 0, 20, 256, 132), 64 - T, 96 + 20 * k, 1);
                add(Crop(sb, 0, 189, 256, 3), 64 - T, 96 + 189 * k, 1);
                // The pages' edge: the line down the top screen and the arrow at the top of the
                // bottom one (the rest of the bottom screen's right edge is the cover's red).
                add(Crop(st, 240, 0, 16, 192), right - 8, 0, 1);
                add(Crop(sb, 240, 0, 16, 20), right - 8, 96, 1);
                // (The bar's end columns are plain: they are stretched to the view's edges.)
                add(Crop(sb, 0, 152, 1, 37), L - T, 96 + 152 * k, (64 - L) / k);
                add(Crop(sb, 0, 152, 256, 37), 64 - T, 96 + 152 * k, 1);
                add(Crop(sb, 255, 152, 1, 37), 192 - T, 96 + 152 * k, (L + W - 192) / k);
                if (!live && fade)
                {
                    // The kept cover and page have no fade of their own.
                    Element f = FillRect(L - 1, -1, (int)W + 3, 194, fadeMode == 1 ? 0xFFFFFF : 0);
                    f.alpha = (uint8_t)(fade * 255 / 16);
                    sc.items.push_back(f);
                }
            }
            else if (cover || W < 300)
            {
                sc = Stack(cover ? "pokedex-cover" : "pokedex", { Crop(0, 0, 0, 256, 192), Crop(1, 0, 0, 256, 192) }, !cover, viewWidth);
                if (cover) g_dexShown = 1;
                // The view beside the tall cover in its red, not black bars: from wherever the
                // cover is in a row of the bottom screen (its edge, light at times, moves while
                // it slides; the red darkens with a fade).
                for (int x = 0; cover && x < 256; x++)
                {
                    const uint32_t c = screens[1].pixels[100 * 256 + x];
                    const int r = (c >> 16) & 0xFF, g = (c >> 8) & 0xFF, b = c & 0xFF;
                    if (r >= 60 && r * 2 > g * 5 && r * 2 > b * 5)
                    {
                        sc.bgScreen = 1;
                        sc.bgX = x;
                        sc.bgY = 100;
                        break;
                    }
                }
            }
            else if (listPage)
            {
                sc.name = "pokedex-list";
                sc.items.clear();
                // The page is drawn on plain paper: the two most common colours in an empty
                // strip of the top screen are the paper and its ruling, and the ruling is
                // left out of the rearranged pieces so that they do not show as patches.
                uint32_t paper = 0;
                std::vector<std::pair<int, uint32_t>> ruling;
                {
                    // Sampled from the empty area between the picture and the description.
                    // Flat open-addressed histogram (18 * 92 = 1656 pixels max) instead of std::map.
                    static constexpr int TabMask = 4095;
                    uint32_t tabKey[TabMask + 1];
                    int tabVal[TabMask + 1] = {};
                    uint16_t used[18 * 92];
                    int nUsed = 0;
                    for (int y = 113; y < 131; y++)
                        for (int x = 4; x < 96; x++)
                        {
                            const uint32_t c = screens[0].pixels[y * 256 + x] & 0xFFFFFF;
                            int h = (int)((c * 2654435761u) >> 20) & TabMask;
                            while (tabVal[h] && tabKey[h] != c) h = (h + 1) & TabMask;
                            if (!tabVal[h]) { tabKey[h] = c; used[nUsed++] = (uint16_t)h; }
                            tabVal[h]++;
                        }
                    int best = 0;
                    for (int i = 0; i < nUsed; i++)
                    {
                        const uint32_t col = tabKey[used[i]];
                        const int n = tabVal[used[i]];
                        if (n > best || (n == best && col < paper))
                        {
                            best = n;
                            paper = col;
                        }
                    }
                    uint32_t line = paper;
                    int lineCount = 0;
                    for (int i = 0; i < nUsed; i++)
                    {
                        const uint32_t col = tabKey[used[i]];
                        const int n = tabVal[used[i]];
                        if (col != paper && (n > lineCount || (n == lineCount && col < line)))
                        {
                            lineCount = n;
                            line = col;
                        }
                    }
                    // The ruling also has lighter greys where lines cross; those are between
                    // the line colour and the paper, and losing one inside a picture would
                    // hardly show.
                    const uint32_t lo = line & 0xFF, hi = paper & 0xFF;
                    int greyCount[256] = {};
                    for (int y = 24; y < 126; y++)
                        for (int x = 4; x < 100; x++)
                        {
                            const uint32_t c = screens[0].pixels[y * 256 + x] & 0xFFFFFF;
                            const uint32_t r = (c >> 16) & 0xFF, g = (c >> 8) & 0xFF, bl = c & 0xFF;
                            if (r == g && g == bl && r > lo && r < hi) greyCount[r]++;
                        }
                    for (uint32_t v = lo + 1; v < hi; v++)
                        if (greyCount[v]) ruling.push_back({ -greyCount[v], (v << 16) | (v << 8) | v });
                    std::sort(ruling.begin(), ruling.end());
                    if (ruling.size() > 3) ruling.resize(3);
                    if (line != paper) ruling.push_back({ 0, line });
                    sc.bgScreen = 0;
                    for (int i = 127 * 256 + 4; i < 131 * 256; i++)
                        if ((screens[0].pixels[i] & 0xFFFFFF) == paper)
                        {
                            sc.bgX = i % 256;
                            sc.bgY = i / 256;
                            break;
                        }
                }
                g_dexPaper = paper;
                g_dexRuling.clear();
                for (auto& r : ruling) g_dexRuling.push_back(r.second);
                if (!fade && shift < 0)
                {
                    memcpy(g_dexPages[0], screens[0].pixels, sizeof g_dexPages[0]);
                    memcpy(g_dexPages[1], screens[1].pixels, sizeof g_dexPages[1]);
                    g_dexPagesKept = true;
                }
                g_dexShown = 2;
                listPieces(0, 1, 0);
            }
            else if (!tabPage)
            {
                // Search and anything else: both screens as the two columns of a page.
                sc = Stack("pokedex", { Crop(0, 0, 0, 256, 192), Crop(1, 0, 0, 256, 192) }, true, viewWidth);
                if (light(screens[0].pixels[2 * 256 + 250]))
                {
                    sc.bgScreen = 0;
                    sc.bgX = 250;
                    sc.bgY = 2;
                }
            }
            else
            {
                // The other pages (area, size, forms): the title bar of the top screen and the
                // tab bar of the bottom screen frame the whole view, with the two bodies as
                // the columns of one page between them.
                sc.name = "pokedex-page";
                sc.items.clear();
                for (int i = 24 * 256; i < 192 * 256; i++)
                {
                    uint32_t c = screens[0].pixels[i];
                    if (((c >> 16) & 0xFF) > 235 && ((c >> 8) & 0xFF) > 235 && (c & 0xFF) > 235)
                    {
                        sc.bgScreen = 0;
                        sc.bgX = i % 256;
                        sc.bgY = i / 256;
                        break;
                    }
                }
                const float headH = 18, footH = 28, room = 192 - headH - footH;
                const float b = std::min(W / 512, room / 170);
                put(Crop(0, 0, 21, 256, 169), L + (W / 2 - 256 * b) / 2, headH + (room - 169 * b) / 2, b);
                put(Crop(1, 0, 0, 256, 162), 128 + (W / 2 - 256 * b) / 2, headH + (room - 162 * b) / 2, b);
                for (float x = L + 200; x < L + W; x += 40) put(Crop(0, 100, 0, 40, 18), x, 0, 1);
                put(Crop(0, 0, 0, 220, 18), L, 0, 1);
                for (float x = L; x < L + W; x += 6) put(Crop(1, 61, 162, 6, 28), x, 192 - footH, 1);
                put(Crop(1, 0, 162, 256, 28), 0, 192 - footH, 1);
            }
        }
        else if (appActive("GearMap") || appActive("TownMap"))
        {
        {
            // The game's panel runs from the top screen (region, place, description) on into
            // the bottom one (the map and the prompt): the info above the map, as one panel,
            // fits any width (side by side, neither filled the height at 16:9). Fly's map
            // leaves out the marking bars (only the Pokegear map edits them; they are empty
            // here unless the player made notes, and cost a third of the size).
            const int infoRows = appActive("TownMap") ? 82 : 128;
            sc = Stack("map", { Crop(0, 0, 64, 256, infoRows), Crop(1, 0, 3, 256, 189) }, false, viewWidth);
            // The panel's own blue at the sides (taken from its left edge, so it follows fades)
            // instead of the grey around other scenes.
            if (screens[1].pixels)
                sc.items.insert(sc.items.begin(), FillRect(128 - viewWidth / 2 - 1, -1, (int)std::ceil(viewWidth) + 3, 194,
                                                           screens[1].pixels[100 * 256 + 4] & 0xFFFFFF));
        }
            sc.bgScreen = 0;
            sc.bgX = 128;
            sc.bgY = 58;
        }
        else if (appActive("GearRadio"))
            // The radio: who is speaking and what they say are in a box at the foot of the other
            // screen (rows 120 to 191); shown above the radio, as the phone's clock is.
            sc = Stack("radio", { Crop(0, 0, 120, 256, 72), Crop(1, 0, 0, 256, 192) }, false, viewWidth);
        else if (appActive("GearPhone") && screens[1].flags &&
            LayerClass(screens[1].flags[170 * 256 + 30]) == LAYER_OBJ)
            // A call in progress (the contact list is inactive and a sprite panel covers its
            // tab bar): the caller's words are in a box on the top screen.
            only("call", 0);
        else if (appActive("GearPhone"))
            // The clock and call text from the other screen above the contact list.
            sc = Stack("phone", { Crop(0, 0, 16, 256, 58), Crop(1, 0, 0, 256, 192) }, false, viewWidth);
        else if (appActive("TrainerCard"))
            // The Trainer Card: the Badge Case (the top screen) beside the card, as Platinum's.
            // Only the card was shown, so the badges needed the dual-screen layout.
            sc = Stack("trainer-card", { Crop(0, 0, 0, 256, 192), Crop(1, 0, 0, 256, 192) }, true, viewWidth);
        else if (appActive("ChooseStarter"))
        {
            // The Pokemon preview and the professor's text, with the Poke Balls from the
            // other screen inset in a corner.
            only("starter", 0);
            Element balls = Crop(1, 0, 0, 256, 150);
            if (viewWidth >= 300)
            {
                // Wide view: the preview moves to the left edge and the tray of Poke Balls
                // stands in the space that frees up on the right.
                const float L = 128 - viewWidth / 2, R = 128 + viewWidth / 2;
                sc.items[0].dx = L;
                balls.scale = std::min(0.62f, (viewWidth - 256 + 36) / 256);
                balls.dx = R - 256 * balls.scale;
                balls.dy = 72 - 75 * balls.scale;
            }
            else
            {
                balls.dx = 3;
                balls.dy = 3;
                balls.scale = 0.42f;
            }
            balls.border = viewWidth >= 300 && !ScreenBlank(screens[1].pixels);
            sc.items.push_back(balls);
        }
        else if (appActive("NamingScreen"))
            only("naming", 1);
        else if (appActive("OakSpeech") && ScreenBlank(screens[0].pixels) && !ScreenBlank(screens[1].pixels))
            // Pages of the intro that use the bottom screen alone.
            only("bottom", 1);
        else if (appActive("OakSpeech"))
        {
            // The professor on the top screen; choices from the bottom screen (its backdrop art
            // dropped) are placed where they hide the least text.
            only("intro", 0);
            Element el;
            const uint8_t drop = LAYER_BG3 | LAYER_BACKDROP;
            if (viewWidth >= 300)
            {
                // Wide view: the professor's screen moves to the left edge and its backdrop,
                // which is the same all the way across, is continued to the right edge. The
                // choices from the bottom screen (buttons, the boy and the girl) stand in
                // that extra space instead of on top of the professor.
                const float L = 128 - viewWidth / 2, R = 128 + viewWidth / 2, free = viewWidth - 256;
                // Everything on the bottom screen that is not its plain background colour is a
                // choice: buttons, or the cards of the boy and the girl. The cards and the red
                // frame around the selected one are part of the background layer, so the
                // pieces are found and cut out by colour rather than by layer.
                const uint32_t plain = screens[1].pixels[96 * 256 + 2] & 0xFFFFFF;
                // A faint Poke Ball is sometimes drawn into that background in nearly the
                // same blue; it counts as background too.
                auto nearPlain = [&](uint32_t c) {
                    return std::abs((int)((c >> 16) & 0xFF) - (int)((plain >> 16) & 0xFF)) <= 56 &&
                        std::abs((int)((c >> 8) & 0xFF) - (int)((plain >> 8) & 0xFF)) <= 56 &&
                        std::abs((int)(c & 0xFF) - (int)(plain & 0xFF)) <= 56;
                };
                int bx0 = 256, by0 = 192, bx1 = -1, by1 = -1;
                for (int y = 8; y < 184; y++)
                    for (int x = 0; x < 256; x++)
                        if (!nearPlain(screens[1].pixels[y * 256 + x] & 0xFFFFFF))
                        {
                            bx0 = std::min(bx0, x);
                            bx1 = std::max(bx1, x);
                            by0 = std::min(by0, y);
                            by1 = std::max(by1, y);
                        }
                // Alone in the lower right corner there is only a "touch to continue" hint.
                const bool found = bx1 >= bx0 && bx1 - bx0 < 250 && !(bx0 >= 144 && by0 >= 128);
                // The box around the choices only ever grows while they are up: a button that
                // flashes when pressed must not make the whole group jump about.
                static int cx0, cy0, cx1, cy1, cedge;
                static unsigned choiceSeen = 0;
                const unsigned now = frame;
                const bool fresh = !choiceSeen || now - choiceSeen > 40;
                if (found)
                {
                    int edge = 0;
                    if (screens[0].flags)
                        for (int y = 8; y < 140; y++)
                            for (int x = 255; x > edge; x--)
                                if (!(LayerClass(screens[0].flags[y * 256 + x]) & drop))
                                {
                                    edge = x;
                                    break;
                                }
                    cx0 = fresh ? bx0 : std::min(cx0, bx0);
                    cy0 = fresh ? by0 : std::min(cy0, by0);
                    cx1 = fresh ? bx1 : std::max(cx1, bx1);
                    cy1 = fresh ? by1 : std::max(cy1, by1);
                    cedge = fresh ? edge : std::max(cedge, edge);
                    choiceSeen = now;
                }
                const bool showing = choiceSeen && now - choiceSeen <= 40;
                // While he only talks, his screen is in the middle. For a choice it slides to
                // the left edge and the choices stand in the space that frees up beside him,
                // instead of on top of him. His backdrop is the same all the way across, so it
                // is continued to both edges of the view.
                static float slide = 0;
                static unsigned slideFrame = 0;
                if (now != slideFrame)
                {
                    slide += std::clamp((showing ? 1.0f : 0.0f) - slide, -1.0f / 14, 1.0f / 14);
                    slideFrame = now;
                }
                const float ease = slide * slide * (3 - 2 * slide);
                const float picX = L * ease;
                sc.items[0].dx = picX;
                if (picX > L)
                {
                    Element strip = Crop(0, 0, 0, 2, 192);
                    strip.dx = L;
                    strip.stretchX = (picX - L) / 2.0f;
                    strip.crisp = true;
                    sc.items.push_back(strip);
                }
                if (picX + 256 < R)
                {
                    Element strip = Crop(0, 0, 0, 2, 192);
                    strip.dx = picX + 256;
                    strip.stretchX = (R - (picX + 256)) / 2.0f;
                    strip.crisp = true;
                    sc.items.push_back(strip);
                }
                if (showing)
                {
                    int x0 = std::max(0, cx0 - 2), y0 = std::max(0, cy0 - 2);
                    el = Crop(1, x0, y0, std::min(255, cx1 + 2) - x0 + 1, std::min(191, cy1 + 2) - y0 + 1);
                    el.keys[0] = plain;
                    el.keyTolerance = 56;
                    // They may reach over the right of the professor's screen as far as
                    // there is nothing but backdrop there (above the message box).
                    float room = R - 3 - (L + cedge + 6);
                    if (room < free) room = free;
                    el.scale = std::min({ 1.25f, room / el.sw, 136.0f / el.sh });
                    float w = el.sw * el.scale, h = el.sh * el.scale;
                    el.dx = R - 3 - room + (room - w) / 2;
                    el.dy = 4 + (136 - h) / 2;
                    el.alpha = (uint8_t)(255 * ease);
                    sc.items.push_back(el);
                }
            }
            else if (SmartOverlay(screens, 1, 160, 144, drop, 180, 120, LAYER_BG0, 255, el) &&
                SmartOverlay(screens, 1, 200, 152, drop, 180, 120, LAYER_BG0, 255, el))
                // The lower right corner only ever holds a "touch to continue" hint.
                sc.items.push_back(el);
        }
        else if (std::any_of(std::begin(probeSave), std::end(probeSave), probeActive) &&
                 // Closing, the X menu's save step runs on for a few frames after the save
                 // screen is gone and the menu is back.
                 (sectionActive("touch_save_app") || !probeActive(probeStartMenu)))
            only("save", 1);
        else if (probeActive(probeMart))
            // Poke Mart: the item's description from the other screen above the list of goods.
        {
            sc = Stack("mart", { Crop(0, 0, 141, 256, 51), Crop(1, 0, 0, 256, 192) }, false, viewWidth);
            sc.bgScreen = 1;
            sc.bgX = 6;
            sc.bgY = 100;
        }
        else if (std::any_of(std::begin(probeChoice), std::end(probeChoice), probeActive))
        {
            // A question asked in the overworld: the answer buttons are on the bottom screen.
            // They are drawn, without that screen's background, at the right above the message box.
            only("choice", 0);
            Element el;
            if (SmartOverlay(screens, 1, 256, 192, LAYER_BG2 | LAYER_BG3 | LAYER_BACKDROP, 168, 136, 0, 255, el))
            {
                // Keep the piece the same while the question is up, growing it if needed, so
                // that a button flashing does not move or resize the group.
                static Element held;
                static unsigned heldAt = 0;
                const unsigned now = frame;
                if (heldAt && now - heldAt <= 8)
                {
                    int x0 = std::min(held.sx, el.sx), y0 = std::min(held.sy, el.sy);
                    int x1 = std::max(held.sx + held.sw, el.sx + el.sw), y1 = std::max(held.sy + held.sh, el.sy + el.sh);
                    el.sx = x0;
                    el.sy = y0;
                    el.sw = x1 - x0;
                    el.sh = y1 - y0;
                    el.scale = std::min({ 1.0f, 168.0f / el.sw, 136.0f / el.sh });
                }
                held = el;
                heldAt = now;
                el.dx = (viewWidth >= 300 ? 128 + viewWidth / 2 - 3 : 252) - el.sw * el.scale;
                el.dy = 142 - el.sh * el.scale;
                sc.items.push_back(el);
            }
        }
        else if (sectionActive("OVY_108"))
            // The Safari Zone's Area Customizer and the placing of its objects (overlay 108, theirs
            // alone): the chosen area on the top screen, the areas to arrange on the touch screen.
            // Both side by side the whole time. (The top screen's card stood there alone, and what
            // was being arranged could not be seen.)
            sc = Stack("safari-areas", { Crop(0, 0, 0, 256, 192), Crop(1, 0, 0, 256, 192) }, true, viewWidth);
        else if (sectionActive("OVY_29"))
            // Mom's savings (overlay 29, the overworld's touch screen while money goes into or out
            // of the bank): the saved and the held money on the top screen, the keypad for the
            // amount on the touch screen. Both side by side. (The overworld stood alone with the
            // money windows, and the keypad could not be seen.)
            sc = Stack("bank", { Crop(0, 0, 0, 256, 192), Crop(1, 0, 0, 256, 192) }, true, viewWidth);
        else if (athlonNow)
        {
            // The Pokeathlon: both screens side by side, as the SIDE layout shows them (the
            // announcer and the scores are on the top screen while the events are played on
            // the touch screen; one of them alone always hid something).
            sc = Stack("pokeathlon", { Crop(0, 0, 0, 256, 192), Crop(1, 0, 0, 256, 192) }, true, viewWidth);
        }
        else if (sectionActive("OVY_68"))
            // The move relearner and the move tutors (overlay 68, theirs alone): the Pokemon's
            // moves on the top screen, the moves to teach and what each does on the touch screen.
            // Both side by side the whole time. (Left to the safety net below, the list showed only
            // while the game waited on the touch screen, and every press of the d-pad down the
            // list put the top screen back alone.)
            sc = Stack("relearner", { Crop(0, 0, 0, 256, 192), Crop(1, 0, 0, 256, 192) }, true, viewWidth);
        else if (menuReturn > 0)
            startMenu();
        else if (probeActive(probeStartMenuWait) && !appBottomNow)
        {
            // An application chosen in the start menu is loading (the field prepares it for a
            // while before it starts): the menu while it fades, then the bottom screen,
            // where these applications appear, instead of the top screen and both.
            if (!ScreenBlank(screens[1].pixels))
                startMenu();
            else
                only("bottom", 1);
        }
        else if (wantBottom || appBottomNow)
            only("bottom", 1);
        else if ((battleSubmenuLast && battleSubmenuLast + 3 >= frame) ||
                 // (Opening or closing the in-battle Bag or party pauses overlay 8 for up to ~65
                 // frames while resources load or unload, with neither it nor OVY_12 running: keep
                 // battle-submenu until OVY_12, the field or an evolution resumes so the battle does
                 // not flash up at 4:3 in between.)
                 (battleSubmenuLast && battleSubmenuLast + 150 >= frame &&
                  !sectionActive("OVY_12") && !fieldActive() && !probeActive(probeEvolution)))
            // In-battle bag and party screens (overlay 8) fill the bottom screen.
            only("battle-submenu", 1);
        else if (probeActive(probeBattleInput) ||
            // While the commands slide out and the moves in, the game stops reading the touch
            // screen for a few frames; the strip stays up meanwhile (see battleStripUntil).
            (frame < battleStripUntil && sectionActive("OVY_12") && !ScreenBlank(screens[1].pixels)))
        {
            // Battle, choosing a command or a move. On a wide view the buttons are taken off
            // the touch screen one by one and laid out as a strip along the bottom, in place
            // of the message box (which only says "What will X do?" at that point): nothing
            // of the scene is covered. Which menu is up is read from the colours of its
            // buttons; while they slide in or out neither is recognised and no buttons are
            // shown. Anything else the battle asks on the touch screen (a target, yes or no)
            // has no strip of its own and is shown whole, as a card at the lower left.
            sc = gen4BattleInput(viewWidth, screens);
        }
        else if (gen4BattleBlind(viewWidth, screens, sc))
            ;
        else if (probeActive(probeStartMenu) && fieldActive() &&
                 !(lastFlyMapFrame && frame >= lastFlyMapFrame && frame - lastFlyMapFrame < 90))
            startMenu();
        else if (spreadFrames >= 40)
            // Safety net for screens without a layout of their own: something is waiting for a
            // touch, so both screens are shown joined as one spread rather than hiding either.
            sc = Stack("spread", { Crop(0, 0, 0, 256, 192), Crop(1, 0, 0, 256, 192) }, true, viewWidth);
        else if (cursorInUse)
            // Nothing on screen maps to the touchscreen, so show it while the cursor is out.
            only("bottom", 1);
        else
        {
            only("top", 0);
            if (sectionActive("OVY_12") || gen4BattleIdleBlind(screens))
            {
                // A battle outside its menus: messages and animations.
                sc.name = "battle";
                sc.edgeFill = true;
            }
            else if (probeActive(probeEvolution))
            {
                // An evolution (from a Rare Candy in the Bag it runs with no battle overlay):
                // its bars are the scene's colours too, and its text box reaches across the view.
                sc.edgeFill = true;
                int y0, y1;
                if (screens && screens[0].pixels && WideBoxFind(screens[0], y0, y1))
                {
                    sc.wideBox[0] = y0;
                    sc.wideBox[1] = y1;
                }
            }
        }
        // The overworld is drawn across the whole wide view by the widescreen 3D renderer.
        sc.wide = viewWidth > 256.5f && (fieldActive() || menuReturn > 0) && !sc.items.empty() && sc.items[0].screen == 0 &&
            sc.items[0].sw == 256 && sc.items[0].sh == 192 && sc.items[0].dx == 0 && sc.items[0].scale == 1.0f;
        sc.suppressIsolatedRightBackdrop = fixHeartGoldWideEdges && UseDSGpu && sc.wide && !sc.edgeFill &&
            !strcmp(sc.name, "top") && fieldActive();
        sc.keepWideOverBackdrop = sc.suppressIsolatedRightBackdrop && !fieldHeldByFade && !fieldHeldBySave && menuReturn == 0;
        // (Origin HeartGold's overworld shows such gaps on every renderer: a short black line at the
        // screen's right edge, drawn across the whole wide view on the right while standing still.)
        if (hackProbes && sc.wide && !sc.edgeFill && !strcmp(sc.name, "top") && fieldActive())
        {
            sc.suppressIsolatedRightBackdrop = true;
            sc.isolatedBackdropRows = 3;
        }
        // Snow, rain and sand are sprites. Repeat them beside the screen, as Platinum and the
        // Black games do from their weather functions (see Scene::weatherObj).
        if (sc.wide && screens) sc.weatherObj = MergedParticleWeather(screens[0]);
        // HeartGold's leaves falling on the Bell Tower while the Kimono Girls dance for Ho-Oh are
        // backgrounds 2 and 3, a screen wide and scrolled across it: repeated beside the screen
        // too, instead of each leaf at its edge drawn out into a streak to the view's edge.
        if (sc.wide && probeActive(probeLeaves)) sc.weatherRepeat = LAYER_BG2 | LAYER_BG3;
        // Wild encounter shutter wipes (overlay 120): bands of a 2D background that come in from
        // the screen's left or right side over the 3D world, each behind a row of teeth that get
        // narrower towards its front. Beside the screen a band goes on to the view's edge on the
        // side it comes from, and the world shows on the other side until the band is across:
        // the band then comes in from the view's side, as it does from the screen's on a DS.
        // (Decided from the edge column alone, a band whose first teeth were on the screen with
        // a gap at that column had the world beside it; repeated beside the screen, the bands
        // did not meet the screen's own.) Wipes with one opening have no such rows, and go on
        // from the edge column as usual.
        if (sc.wide && sectionActive("OVY_120") && screens && screens[0].flags && screens[0].pixels)
        {
            const uint8_t* fl = screens[0].flags;
            const auto isBg = [&](int x, int y) { return (LayerClass(fl[y * 256 + x]) & 0x0F) != 0; };
            int toothRows = 0;
            for (int y = 0; y < 192; y += 2)
            {
                int runs = 0;
                bool inBg = false;
                for (int x = 0; x < 256; x++)
                    if (isBg(x, y) != inBg) { inBg = !inBg; runs++; }
                if (runs >= 4) toothRows++;
            }
            if (toothRows >= 8)
                for (int y = 0; y < 192; y++)
                {
                    int first = 0, last = 255;
                    while (first < 256 && !isBg(first, y)) first++;
                    if (first == 256) continue; // no band in this row
                    while (!isBg(last, y)) last--;
                    // The runs at the band's two ends: the wider one is its body, the other a tooth.
                    int firstEnd = first, lastStart = last;
                    while (firstEnd < 255 && isBg(firstEnd + 1, y)) firstEnd++;
                    while (lastStart > 0 && isBg(lastStart - 1, y)) lastStart--;
                    const bool whole = first == 0 && firstEnd == 255;
                    bool fromLeft;
                    if (first != 255 - last) fromLeft = first < 255 - last;
                    else fromLeft = firstEnd - first >= last - lastStart;
                    sc.edgeBand[0][y] = whole || fromLeft ? 2 : 1;
                    sc.edgeBand[1][y] = whole || !fromLeft ? 2 : 1;
                    sc.edgeBandColor[0][y] = screens[0].pixels[y * 256 + first];
                    sc.edgeBandColor[1][y] = screens[0].pixels[y * 256 + last];
                }
        }
        return sc;
    }
};
