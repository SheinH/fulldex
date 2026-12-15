// On-screen controls for touch screens without a controller (Android): a D-pad, the four
// face buttons, L and R, Start, Select, a menu button and fast forward, drawn over the picture. Each
// finger is followed on its own, so a direction can be held while a button is pressed.
// Fingers that start anywhere else touch the game's touch screen (see main.cpp).
#pragma once
#include <cmath>
#include <cstdint>
#include <map>
#include <string>
#include <vector>
#include <SDL.h>
#include "ui.h"
#include "touchlayout.h"
#ifdef SSR_IOS
#include "ios_orient.h" // (IosTapBuzz)
#endif

struct TouchPad
{
    // What a finger is on. The values of the buttons are the PAD_* controller buttons
    // they act as (by label: the button marked A is A).
    enum { NONE = -1, DPAD = -2, MENU = -3, SCREEN = -4, FAST = -5, NAV = -6 };

    struct Button
    {
        int pad;           // PAD_* index, MENU or FAST
        float x, y, r;     // centre and radius in output pixels (pills use w/h)
        float w, h;        // non-zero: a rounded rectangle instead of a circle
        const char* label;
        bool hidden = false; // (taken off in the touch controls editor)
    };

    TouchLayout::Profile profile;
    bool visible = true;
    int look = 0;           // (BUTTON LOOK: 0 glass, 1 solid, 2 outline)
    bool buzz = false;      // (TOUCH VIBRATION: a short buzz as a finger lands on a button, phones)
    bool fadeIdle = false;  // (FADE WHEN IDLE: down to a quarter after a few seconds with no press; any press brings them back)
    Uint32 lastUse = 0;
    mutable bool navHeld = false; // (a finger on NAV: FULLDEX NAV; set by Apply)
    std::vector<Button> buttons;
    float dpadX = 0, dpadY = 0, dpadR = 0;
    bool dpadHidden = false;
    int w = 0, h = 0;

    std::map<SDL_FingerID, int> fingerOn;          // what each finger went down on
    std::map<SDL_FingerID, SDL_FPoint> fingerAt;   // where each finger is, in output pixels
    std::map<SDL_FingerID, int> lifted;            // up, frames left to count as held (see Up)

    // A portrait phone's controls fit its width and occupy a separate lower panel.
    static int PortraitHeight(int width, int height) { return height > width ? width / 2 : 0; }

    SDL_Texture* labels = nullptr;
    int labelsLanguage = -1;
    std::map<std::string, SDL_Rect> labelRect;

    void Layout(int outW, int outH, bool customise = true)
    {
        if (outW == w && outH == h) return;
        w = outW;
        h = outH;
        dpadHidden = false;
        const bool portrait = outH > outW;
        const float u = portrait ? outW / 12.0f : outH / 10.0f;
        dpadR = 1.55f * u;
        dpadX = 0.35f * u + dpadR;
        dpadY = outH - 0.45f * u - dpadR;
        const float fx = outW - 0.35f * u - 1.75f * u, fy = dpadY, d = 1.05f * u, br = 0.62f * u;
        buttons = {
            { PAD_A, fx + d, fy, br, 0, 0, "A" },
            { PAD_B, fx, fy + d, br, 0, 0, "B" },
            { PAD_X, fx, fy - d, br, 0, 0, "X" },
            { PAD_Y, fx - d, fy, br, 0, 0, "Y" },
            { PAD_LB, 0.35f * u + 1.3f * u, 0.3f * u + 0.45f * u, 0, 2.6f * u, 0.9f * u, "L" },
            { PAD_RB, outW - 0.35f * u - 1.3f * u, 0.3f * u + 0.45f * u, 0, 2.6f * u, 0.9f * u, "R" },
            { PAD_BACK, outW / 2.0f - 1.25f * u, outH - 0.55f * u, 0, 2.2f * u, 0.7f * u, "SELECT" },
            { PAD_START, outW / 2.0f + 1.25f * u, outH - 0.55f * u, 0, 2.2f * u, 0.7f * u, "START" },
            { MENU, outW / 2.0f, 0.55f * u, 0, 1.6f * u, 0.7f * u, "MENU" },
            // Fast forward while held, beside R: the DS's R stays the game's own button, as on
            // a controller, where fast forward is the right trigger.
            { FAST, outW - 0.35f * u - 2.6f * u - 0.3f * u - 0.8f * u, 0.3f * u + 0.45f * u, 0, 1.6f * u, 0.9f * u, ">>" },
            // FULLDEX NAV's watch, beside L as fast forward is beside R (last, so the layouts people saved
            // keep their places).
            { NAV, 0.35f * u + 2.6f * u + 0.3f * u + 0.8f * u, 0.3f * u + 0.45f * u, 0, 1.6f * u, 0.9f * u, "NAV" },
        };
        // SELECT and START either side of MENU, off the bottom edge where the games put their
        // touch screen's buttons (the Pokedex's, the bag's, a battle's), if they fit there
        // between L and fast forward; on narrower screens (a 4:3 tablet) along the bottom.
        if (outW / 2.0f + 2.75f * u < outW - 4.95f * u)
            for (Button& b : buttons)
                if (b.pad == PAD_BACK || b.pad == PAD_START)
                {
                    b.x = outW / 2.0f + (b.pad == PAD_BACK ? -1.85f : 1.85f) * u;
                    b.y = 0.55f * u;
                    b.w = 1.8f * u;
                }
        if (portrait)
            for (Button& b : buttons)
                if (b.pad == PAD_LB || b.pad == PAD_RB || b.pad == MENU || b.pad == FAST || b.pad == NAV)
                    b.y = outH - 5.3f * u;
        if (customise)
        {
            const auto controls = profile.Apply(Geometry(), w, h);
            dpadX = controls[0].x; dpadY = controls[0].y; dpadR = controls[0].rx; dpadHidden = controls[0].hidden;
            for (size_t i = 0; i < buttons.size(); ++i)
            {
                auto& b = buttons[i]; const auto& c = controls[i + 1];
                b.x = c.x; b.y = c.y; b.hidden = c.hidden;
                if (b.w > 0) { b.w = c.rx * 2; b.h = c.ry * 2; }
                else b.r = c.rx;
            }
        }
    }

    std::vector<TouchLayout::Control> Geometry() const
    {
        std::vector<TouchLayout::Control> out = { { "DPAD", "D-PAD", dpadX, dpadY, dpadR, dpadR, false } };
        for (const auto& b : buttons)
            out.push_back({ b.label, b.label, b.x, b.y, b.w > 0 ? b.w / 2 : b.r, b.w > 0 ? b.h / 2 : b.r, b.w == 0 });
        return out;
    }
    static std::vector<TouchLayout::Control> Defaults(int width, int height)
    {
        TouchPad pad;
        pad.Layout(width, height, false);
        return pad.Geometry();
    }
    bool EditLayout(SDL_Renderer* renderer, const std::string& path)
    {
        const bool saved = TouchLayout::Edit<Canvas>(renderer, profile, path, Defaults);
        w = h = 0;
        fingerOn.clear(); fingerAt.clear(); lifted.clear();
        return saved;
    }

#ifdef SSR_IOS
    // An iPhone's own tap under the finger (UIImpactFeedbackGenerator: ios_orient.mm).
    static void TapBuzz() { IosTapBuzz(); }
#endif
#ifdef __ANDROID__
    // The phone's own vibrator (SDL lists it as a haptic device where the app may use it): a tick.
    static void TapBuzz()
    {
        static SDL_Haptic* h = nullptr;
        static bool tried = false;
        if (!tried)
        {
            tried = true;
            if (SDL_InitSubSystem(SDL_INIT_HAPTIC) == 0)
                for (int i = 0; i < SDL_NumHaptics() && !h; i++)
                    if (SDL_Haptic* o = SDL_HapticOpen(i))
                    {
                        if (SDL_HapticRumbleInit(o) == 0) h = o;
                        else SDL_HapticClose(o);
                    }
            if (!h) fprintf(stderr, "[touch] no vibrator to buzz with\n");
        }
        if (h) SDL_HapticRumblePlay(h, 0.5f, 15);
    }
#endif
    int HitButton(float x, float y) const
    {
        for (const Button& b : buttons)
        {
            if (b.hidden) continue;
            if (b.w > 0)
            {
                // A little slack around the small pills.
                const float slack = std::min(w, h) * 0.02f;
                if (fabsf(x - b.x) <= b.w / 2 + slack && fabsf(y - b.y) <= b.h / 2 + slack) return b.pad;
            }
            else if ((x - b.x) * (x - b.x) + (y - b.y) * (y - b.y) <= b.r * b.r * 1.3f) return b.pad;
        }
        float dx = x - dpadX, dy = y - dpadY;
        if (!dpadHidden && dx * dx + dy * dy <= dpadR * dpadR * 1.2f) return DPAD;
        return NONE;
    }

    // A finger went down; returns what it landed on (SCREEN when it is not a control).
    int Down(SDL_FingerID id, float x, float y)
    {
        lastUse = SDL_GetTicks();
        int on = visible ? HitButton(x, y) : NONE;
        if (on == NONE) on = SCREEN;
#ifdef SSR_PHONE
        if (buzz && on != SCREEN) TapBuzz();
#endif
        // Android reuses finger ids: a new touch is not the release of the last one.
        lifted.erase(id);
        fingerOn[id] = on;
        fingerAt[id] = { x, y };
        return on;
    }
    void Move(SDL_FingerID id, float x, float y)
    {
        if (fingerOn.count(id)) fingerAt[id] = { x, y };
    }
    // A lifted finger still counts for a few frames, so that a quick tap still presses its
    // button: some screens of the game read the buttons only every other frame.
    void Up(SDL_FingerID id)
    {
        if (fingerOn.count(id) && !lifted.count(id)) lifted[id] = 3;
    }
    void NextFrame()
    {
        for (auto it = lifted.begin(); it != lifted.end();)
        {
            if (--it->second > 0)
            {
                ++it;
                continue;
            }
            fingerOn.erase(it->first);
            fingerAt.erase(it->first);
            it = lifted.erase(it);
        }
    }

    // The finger on the game's touch screen, if any (the first one that went down there).
    bool ScreenFinger(float& x, float& y) const
    {
        for (auto& f : fingerOn)
            if (f.second == SCREEN)
            {
                const SDL_FPoint& p = fingerAt.at(f.first);
                x = p.x;
                y = p.y;
                return true;
            }
        return false;
    }

    // The buttons held, written into a controller state (button names by label).
    void Apply(bool btn[], bool& menu) const
    {
        menu = false;
        navHeld = false;
        for (auto& f : fingerOn)
        {
            const int on = f.second;
            const SDL_FPoint& p = fingerAt.at(f.first);
            if (on == DPAD)
            {
                // Eight directions; the centre is a dead zone.
                float dx = p.x - dpadX, dy = p.y - dpadY;
                if (dx * dx + dy * dy < dpadR * dpadR * 0.06f) continue;
                float a = atan2f(dy, dx);
                const float pi = 3.14159265f;
                int sector = (int)lroundf(a / (pi / 4)) & 7;   // 0 = right, 2 = down, 4 = left, 6 = up
                if (sector == 7 || sector == 0 || sector == 1) btn[PAD_RIGHT] = true;
                if (sector >= 1 && sector <= 3) btn[PAD_DOWN] = true;
                if (sector >= 3 && sector <= 5) btn[PAD_LEFT] = true;
                if (sector >= 5 && sector <= 7) btn[PAD_UP] = true;
            }
            else if (on == MENU) menu = true;
            else if (on == NAV) navHeld = true;
            else if (on >= 0) btn[on] = true;
        }
    }

    // A finger on fast forward.
    bool FastHeld() const
    {
        for (auto& f : fingerOn)
            if (f.second == FAST) return true;
        return false;
    }

    void MakeLabels(SDL_Renderer* r)
    {
        if (labels && labelsLanguage == UiLang::lang) return;
        if (labels) SDL_DestroyTexture(labels);
        labels=nullptr;labelRect.clear();labelsLanguage=UiLang::lang;
        const char* names[] = { "A", "B", "X", "Y", "L", "R", "SELECT", "START", "MENU", ">>", "NAV" };
        const int scale = 3;
        Canvas c;
        int x = 0;
        for (const char* n : names)
        {
            int tw = Canvas::TextWidth(n, scale);
            const auto text=UiLang::Tr(n);int height=7;
            for(size_t at=0;at<text.size();) {auto code=UiLang::Next(text,at);if(code>=0x1100)height=14;else if(code>=128)height=std::max(height,10);}
            labelRect[n] = { x, 0, tw, height * scale };
            x += tw + 2;
        }
        c.Resize(x, 14 * scale);
        x = 0;
        for (const char* n : names)
        {
            c.Text(labelRect[n].x, labelRect[n].h > 7*scale ? 3*scale : 0, n, scale, 0xFFFFFFFF);
        }
        labels = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, c.w, c.h);
        SDL_UpdateTexture(labels, nullptr, c.px.data(), c.w * 4);
        SDL_SetTextureBlendMode(labels, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(labels, SDL_ScaleModeLinear);
    }

    static void Disc(std::vector<SDL_Vertex>& v, float cx, float cy, float rx, float ry, SDL_Color col)
    {
        const int n = 28;
        for (int i = 0; i < n; i++)
        {
            float a0 = 6.2831853f * i / n, a1 = 6.2831853f * (i + 1) / n;
            v.push_back({ { cx, cy }, col, { 0, 0 } });
            v.push_back({ { cx + rx * cosf(a0), cy + ry * sinf(a0) }, col, { 0, 0 } });
            v.push_back({ { cx + rx * cosf(a1), cy + ry * sinf(a1) }, col, { 0, 0 } });
        }
    }
    static void Quad(std::vector<SDL_Vertex>& v, float x0, float y0, float x1, float y1, SDL_Color col)
    {
        v.push_back({ { x0, y0 }, col, { 0, 0 } });
        v.push_back({ { x1, y0 }, col, { 0, 0 } });
        v.push_back({ { x1, y1 }, col, { 0, 0 } });
        v.push_back({ { x0, y0 }, col, { 0, 0 } });
        v.push_back({ { x1, y1 }, col, { 0, 0 } });
        v.push_back({ { x0, y1 }, col, { 0, 0 } });
    }
    // (OUTLINE: a ring of thickness t inside the disc's edge; a pill's edge the same.)
    static void Ring(std::vector<SDL_Vertex>& v, float cx, float cy, float r, float t, SDL_Color col, float from = 0, float span = 6.2831853f, int n = 28)
    {
        for (int i = 0; i < n; i++)
        {
            const float a0 = from + span * i / n, a1 = from + span * (i + 1) / n, ri = std::max(0.0f, r - t);
            const SDL_FPoint o0 = { cx + r * cosf(a0), cy + r * sinf(a0) }, o1 = { cx + r * cosf(a1), cy + r * sinf(a1) };
            const SDL_FPoint i0 = { cx + ri * cosf(a0), cy + ri * sinf(a0) }, i1 = { cx + ri * cosf(a1), cy + ri * sinf(a1) };
            v.push_back({ o0, col, { 0, 0 } }); v.push_back({ o1, col, { 0, 0 } }); v.push_back({ i1, col, { 0, 0 } });
            v.push_back({ o0, col, { 0, 0 } }); v.push_back({ i1, col, { 0, 0 } }); v.push_back({ i0, col, { 0, 0 } });
        }
    }
    static void PillRing(std::vector<SDL_Vertex>& v, float cx, float cy, float pw, float ph, float t, SDL_Color col)
    {
        const float r = ph / 2;
        Quad(v, cx - pw / 2 + r, cy - r, cx + pw / 2 - r, cy - r + t, col);
        Quad(v, cx - pw / 2 + r, cy + r - t, cx + pw / 2 - r, cy + r, col);
        Ring(v, cx - pw / 2 + r, cy, r, t, col, 1.5707963f, 3.14159265f, 14);
        Ring(v, cx + pw / 2 - r, cy, r, t, col, -1.5707963f, 3.14159265f, 14);
    }
    static void Pill(std::vector<SDL_Vertex>& v, float cx, float cy, float pw, float ph, SDL_Color col)
    {
        float r = ph / 2;
        Quad(v, cx - pw / 2 + r, cy - r, cx + pw / 2 - r, cy + r, col);
        // Half discs at the ends (whole discs: the overlap is hidden by the alpha being even).
        const int n = 14;
        for (int side = 0; side < 2; side++)
        {
            float ex = side ? cx + pw / 2 - r : cx - pw / 2 + r;
            for (int i = 0; i < n; i++)
            {
                float a0 = 3.14159265f * i / n + (side ? -1.5707963f : 1.5707963f);
                float a1 = 3.14159265f * (i + 1) / n + (side ? -1.5707963f : 1.5707963f);
                v.push_back({ { ex, cy }, col, { 0, 0 } });
                v.push_back({ { ex + r * cosf(a0), cy + r * sinf(a0) }, col, { 0, 0 } });
                v.push_back({ { ex + r * cosf(a1), cy + r * sinf(a1) }, col, { 0, 0 } });
            }
        }
    }

    void Draw(SDL_Renderer* r, const bool held[], bool menuHeld)
    {
        if (!visible) return;
        MakeLabels(r);
        std::vector<SDL_Vertex> v;
        // (Visibility, from the touch controls editor: every alpha scaled by it.)
        float idleK = 1.0f;
        {
            bool any = menuHeld || FastHeld() || navHeld;
            for (const Button& b : buttons) if (!b.hidden && b.pad >= 0 && b.pad < PAD_COUNT && held[b.pad]) any = true;
            if (held[PAD_LEFT] || held[PAD_RIGHT] || held[PAD_UP] || held[PAD_DOWN]) any = true;
            const Uint32 now = SDL_GetTicks();
            if (any || !lastUse) lastUse = now;
            const Uint32 quiet = now - lastUse;
            if (fadeIdle && quiet > 5000) idleK = std::max(0.25f, 1.0f - (quiet - 5000) / 800.0f * 0.75f);
        }
        auto fade = [&](Uint8 a) { return (Uint8)(a * profile.visible / 100 * idleK); };
        SDL_Color idle = { 255, 255, 255, fade(46) }, down = { 255, 255, 255, fade(110) }, dark = { 0, 0, 0, fade(70) };
        if (look == 1) { idle = { 46, 52, 64, fade(215) }; down = { 150, 165, 190, fade(235) }; dark = { 10, 12, 16, fade(200) }; } // (SOLID)
        const SDL_Color line = { 255, 255, 255, fade(150) }, lineDark = { 0, 0, 0, fade(90) };
        const float lw = std::max(2.0f, dpadR * 0.04f); // (OUTLINE: the lines' width)
        // D-pad: a cross on a faint disc.
        if (!dpadHidden && look == 2) {
            // (OUTLINE: the cross's edge, a dark line under a white one so it shows on light and dark scenery.)
            const float a = dpadR * 0.36f, L = dpadR * 0.92f;
            const float px[12] = { -a, a, a, L, L, a, a, -a, -a, -L, -L, -a }, py[12] = { -L, -L, -a, -a, a, a, L, L, a, a, -a, -a };
            for (int pass = 0; pass < 2; pass++)
                for (int i = 0; i < 12; i++)
                {
                    const float w = pass ? lw : lw * 2.2f;
                    const float x0 = dpadX + px[i], y0 = dpadY + py[i], x1 = dpadX + px[(i + 1) % 12], y1 = dpadY + py[(i + 1) % 12];
                    Quad(v, std::min(x0, x1) - w / 2, std::min(y0, y1) - w / 2, std::max(x0, x1) + w / 2, std::max(y0, y1) + w / 2, pass ? line : lineDark);
                }
            auto armLit = [&](float x0, float y0, float x1, float y1) { Quad(v, x0, y0, x1, y1, down); };
            if (held[PAD_LEFT]) armLit(dpadX - L, dpadY - a, dpadX - a, dpadY + a);
            if (held[PAD_RIGHT]) armLit(dpadX + a, dpadY - a, dpadX + L, dpadY + a);
            if (held[PAD_UP]) armLit(dpadX - a, dpadY - L, dpadX + a, dpadY - a);
            if (held[PAD_DOWN]) armLit(dpadX - a, dpadY + a, dpadX + a, dpadY + L);
        }
        else if (!dpadHidden) {
        Disc(v, dpadX, dpadY, dpadR, dpadR, { 0, 0, 0, fade(look == 1 ? 90 : 40) });
        const float arm = dpadR * 0.36f;
        // (A dark edge around the cross, as around the buttons, so that it shows on light
        // scenery too: towns and snow.)
        const float edge = dpadR * 0.05f;
        Quad(v, dpadX - dpadR * 0.92f - edge, dpadY - arm - edge, dpadX + dpadR * 0.92f + edge, dpadY + arm + edge, dark);
        Quad(v, dpadX - arm - edge, dpadY - dpadR * 0.92f - edge, dpadX + arm + edge, dpadY - arm - edge, dark);
        Quad(v, dpadX - arm - edge, dpadY + arm + edge, dpadX + arm + edge, dpadY + dpadR * 0.92f + edge, dark);
        Quad(v, dpadX - dpadR * 0.92f, dpadY - arm, dpadX + dpadR * 0.92f, dpadY + arm, idle);
        Quad(v, dpadX - arm, dpadY - dpadR * 0.92f, dpadX + arm, dpadY - arm, idle);
        Quad(v, dpadX - arm, dpadY + arm, dpadX + arm, dpadY + dpadR * 0.92f, idle);
        auto armLit = [&](float x0, float y0, float x1, float y1) { Quad(v, x0, y0, x1, y1, down); };
        if (held[PAD_LEFT]) armLit(dpadX - dpadR * 0.92f, dpadY - arm, dpadX - arm, dpadY + arm);
        if (held[PAD_RIGHT]) armLit(dpadX + arm, dpadY - arm, dpadX + dpadR * 0.92f, dpadY + arm);
        if (held[PAD_UP]) armLit(dpadX - arm, dpadY - dpadR * 0.92f, dpadX + arm, dpadY - arm);
        if (held[PAD_DOWN]) armLit(dpadX - arm, dpadY + arm, dpadX + arm, dpadY + dpadR * 0.92f);
        }
        for (const Button& b : buttons)
        {
            if (b.hidden) continue;
            bool on = b.pad == MENU ? menuHeld : b.pad == FAST ? FastHeld() : b.pad == NAV ? navHeld : held[b.pad];
            if (look == 2)
            {
                // (OUTLINE: a ring, dark then white; filled faintly while held.)
                if (b.w > 0) { if (on) Pill(v, b.x, b.y, b.w * 0.94f, b.h * 0.84f, down); PillRing(v, b.x, b.y, b.w, b.h, lw * 2.2f, lineDark); PillRing(v, b.x, b.y, b.w * 0.97f, b.h * 0.92f, lw, line); }
                else { if (on) Disc(v, b.x, b.y, b.r * 0.9f, b.r * 0.9f, down); Ring(v, b.x, b.y, b.r, lw * 2.2f, lineDark); Ring(v, b.x, b.y, b.r * 0.97f, lw, line); }
            }
            else if (b.w > 0)
            {
                Pill(v, b.x, b.y, b.w, b.h, dark);
                Pill(v, b.x, b.y, b.w * 0.94f, b.h * 0.84f, on ? down : idle);
            }
            else
            {
                Disc(v, b.x, b.y, b.r, b.r, dark);
                Disc(v, b.x, b.y, b.r * 0.9f, b.r * 0.9f, on ? down : idle);
            }
        }
        SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
        SDL_RenderGeometry(r, nullptr, v.data(), (int)v.size(), nullptr, 0);
        // Labels.
        for (const Button& b : buttons)
        {
            if (b.hidden) continue;
            const SDL_Rect& src = labelRect[b.label];
            float s = (b.w > 0 ? b.h * 0.42f : b.r * 0.7f) / src.h;
            SDL_FRect dst = { b.x - src.w * s / 2, b.y - src.h * s / 2, src.w * s, src.h * s };
            SDL_SetTextureAlphaMod(labels, fade(170));
            SDL_RenderCopyF(r, labels, &src, &dst);
        }
    }
};
