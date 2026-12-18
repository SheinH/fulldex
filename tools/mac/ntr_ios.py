#!/usr/bin/env python3
"""libntr in FullDex for iPhone and iPad (Put On My iPhone: Platinum, HeartGold, SoulSilver). Two parts, each only
where its macro is defined, so nothing changes in any other build. Idempotent.

FD_TOUCHPAD: on-screen buttons over the game (the D-pad, A B X Y, L R, START SELECT and the pause menu's button),
drawn with the pause menu's ImGui, hidden while a controller is attached or the menu is open; fingers on them press
the DS's buttons, every other finger is the touch screen (the Switch's finger path). Defined for iPhones and iPads,
and for Linux to take pictures of it.

SDK_BUILD_IOS, SDK_BUILD_ANDROID: the program's main() is ntr_main() (FullDex for iPhone or Android calls it: such an app starts
no other program), a full-screen window, and no mouse made from fingers.

    ntr_ios.py LIBNTR_DIR
"""
import os, sys

L = os.path.abspath(sys.argv[1])
def rd(p): return open(p, encoding="utf-8", newline="").read()
def wr(p, s): open(p, "w", encoding="utf-8", newline="").write(s)
def patch(rel, old, new, mark, count=1):
    p = os.path.join(L, rel)
    s = rd(p)
    if mark in s:
        return
    if s.count(old) != count:
        sys.exit("%s: %d matches for %r (wanted %d)" % (rel, s.count(old), old[:60], count))
    wr(p, s.replace(old, new))
    print("%s: iPhone" % rel)

# --- sim_Input.cpp: the finger path for the touch screen; the DS's buttons pressed by the on-screen ones
NX = "defined(SDK_BUILD_NX) || defined(SDK_BUILD_OUNCE)"
patch("libraries/sim/src/sim_Input.cpp", NX, NX + " || defined(FD_TOUCHPAD)", "defined(FD_TOUCHPAD)", 5)
p = os.path.join(L, "libraries/sim/src/sim_Input.cpp")
s = rd(p)
if "FD_PadBit" not in s:
    s += r'''
#if defined(FD_TOUCHPAD) /* FULLDEX_TOUCHPAD: a DS button held or let go by the on-screen buttons (sim_gui.cpp) */
// (bit: 0 A, 1 B, 2 SELECT, 3 START, 4 right, 5 left, 6 up, 7 down, 8 R, 9 L, as KEYINPUT; 10 X, 11 Y)
extern "C" void FD_PadBit(int bit, int down) {
  if (bit < 0 || bit > 11) return;
  if (bit < 10) {
    const u16 m = (u16)(1u << bit);
    s_reg_PAD_KEYINPUT = down ? (u16)(s_reg_PAD_KEYINPUT & ~m) : (u16)(s_reg_PAD_KEYINPUT | m);
  } else {
    const u16 m = (u16)(1u << bit);
    *(vu16 *)HW_BUTTON_XY_BUF = down ? (u16)(*(vu16 *)HW_BUTTON_XY_BUF & ~m) : (u16)(*(vu16 *)HW_BUTTON_XY_BUF | m);
  }
}
#endif
'''
    wr(p, s); print("sim_Input.cpp: FD_PadBit")

# --- sim_gui.cpp: the on-screen buttons
TOUCHPAD = r'''
#if defined(FD_TOUCHPAD) /* FULLDEX_TOUCHPAD: on-screen buttons (iPhone, iPad) */
extern "C" void FD_PadBit(int bit, int down);
// (what: 0 to 11 a DS button, as FD_PadBit's bits; TP_DPAD the D-pad, its directions in dirs; TP_MENU the pause menu; TP_TOUCH toggle 2nd screen)
enum { TP_A, TP_B, TP_SEL, TP_START, TP_RIGHT, TP_LEFT, TP_UP, TP_DOWN, TP_R, TP_L, TP_X, TP_Y, TP_DPAD, TP_MENU, TP_TOUCH, TP_FAST };
extern "C" void FD_ToggleBottomOverlay(void) __attribute__((weak));
extern "C" int FD_IsSingleLayout(void) __attribute__((weak));
extern "C" int FD_BottomOverlayOn(void) __attribute__((weak));
struct FdTpFinger { SDL_FingerID id; int what; unsigned dirs; };
static FdTpFinger s_fdTp[10];
static int s_fdTpCount = 0;
static unsigned s_fdTpHeld = 0;   // (the DS buttons held, bit per FD_PadBit's bit: for the drawing)

// The layout, in the window's points: H its height; the sides kept clear of an iPhone's rounded corners and notch.
struct FdTpLayout { float W, H, u, side, dx, dy, dr, ax, ay, ar, ao, lw, lh, ly, sw, sh, sy, mw, mh; };
static FdTpLayout FD_TpLayout() {
  ImGuiIO &io = ImGui::GetIO();
  FdTpLayout l;
  l.W = io.DisplaySize.x; l.H = io.DisplaySize.y; l.u = l.H < l.W ? l.H : l.W;
  l.side = l.u * 0.10f;
  l.dr = l.u * 0.17f; l.dx = l.side + l.dr; l.dy = l.H - l.u * 0.34f;        // (D-pad: centre and reach)
  l.ar = l.u * 0.068f; l.ao = l.u * 0.115f;                                   // (A B X Y: each one's size, their spread)
  l.ax = l.W - l.side - l.ao - l.ar; l.ay = l.dy;
  l.lw = l.u * 0.27f; l.lh = l.u * 0.10f; l.ly = l.u * 0.05f;                 // (L and R, at the top corners)
  l.sw = l.u * 0.20f; l.sh = l.u * 0.075f; l.sy = l.H - l.u * 0.06f - l.sh;   // (SELECT and START, under them)
  l.mw = l.u * 0.15f; l.mh = l.u * 0.075f;                                    // (the menu's button, top middle)
  return l;
}
static bool FD_TpIn(float x, float y, float x0, float y0, float x1, float y1) { return x >= x0 && x <= x1 && y >= y0 && y <= y1; }
// What is under a point (points): a button, TP_DPAD (dirs set) or -1.
static int FD_TpHit(float x, float y, unsigned *dirs) {
  const FdTpLayout l = FD_TpLayout();
  const float ddx = x - l.dx, ddy = y - l.dy;
  if (ddx * ddx + ddy * ddy <= (l.dr * 1.3f) * (l.dr * 1.3f)) {
    unsigned d = 0;
    const float dead = l.dr * 0.22f, k = 0.41f;   // (tan 22.5 degrees: eight directions)
    if (ddx * ddx + ddy * ddy > dead * dead) {
      const float ax = ddx < 0 ? -ddx : ddx, ay = ddy < 0 ? -ddy : ddy;
      if (ax > ay * k) d |= ddx > 0 ? 1u << TP_RIGHT : 1u << TP_LEFT;
      if (ay > ax * k) d |= ddy > 0 ? 1u << TP_DOWN : 1u << TP_UP;
    }
    *dirs = d;
    return TP_DPAD;
  }
  const struct { int b; float ox, oy; } face[4] = { { TP_A, 1, 0 }, { TP_B, 0, 1 }, { TP_X, 0, -1 }, { TP_Y, -1, 0 } };
  int best = -1; float bestD = (l.ar * 1.45f) * (l.ar * 1.45f);
  for (const auto &f : face) {
    const float cx = l.ax + f.ox * l.ao, cy = l.ay + f.oy * l.ao, d = (x - cx) * (x - cx) + (y - cy) * (y - cy);
    if (d <= bestD) { bestD = d; best = f.b; }
  }
  if (best >= 0) return best;
  if (FD_TpIn(x, y, l.side * 0.5f, 0, l.side + l.lw, l.ly + l.lh + l.u * 0.04f)) return TP_L;
  if (FD_TpIn(x, y, l.W - l.side - l.lw, 0, l.W - l.side * 0.5f, l.ly + l.lh + l.u * 0.04f)) return TP_R;
  if (FD_TpIn(x, y, l.side, l.sy - l.u * 0.03f, l.side + l.sw + l.u * 0.03f, l.H)) return TP_SEL;
  if (FD_TpIn(x, y, l.W - l.side - l.sw - l.u * 0.03f, l.sy - l.u * 0.03f, l.W - l.side, l.H)) return TP_START;
  if (FD_TpIn(x, y, (l.W - l.mw) / 2 - l.u * 0.03f, 0, (l.W + l.mw) / 2 + l.u * 0.03f, l.ly + l.mh + l.u * 0.04f)) return TP_MENU;
#if defined(FD_NATIVE_PLAYBACK)
  const float fx = (l.W - l.mw) / 2 - l.u * 0.03f;
  if (FD_TpIn(x, y, fx - l.mw - l.u * 0.03f, 0, fx, l.ly + l.mh + l.u * 0.04f)) return TP_FAST;
#endif
  if (FD_IsSingleLayout && FD_IsSingleLayout()) {
    const float tx = (l.W + l.mw) / 2 + l.u * 0.03f;
    if (FD_TpIn(x, y, tx, 0, tx + l.mw + l.u * 0.03f, l.ly + l.mh + l.u * 0.04f)) return TP_TOUCH;
  }
  return -1;
}
// Keep short taps through one game step. The wide kit can skip the repeated vblank.
#if defined(FD_NATIVE_PLAYBACK)
static const unsigned FD_TP_HOLD = 4;
#else
static const unsigned FD_TP_HOLD = 2;
#endif
static unsigned s_fdTpFrame = 0, s_fdTpLate = 0, s_fdTpLateAt = 0, s_fdTpDownAt[12];
static void FD_TpSet(unsigned held) {
  for (int b = 0; b < 12; b++) {
    const unsigned m = 1u << b;
    if (held & m) {
      s_fdTpLate &= ~m;
      if (!(s_fdTpHeld & m)) { FD_PadBit(b, 1); s_fdTpHeld |= m; s_fdTpDownAt[b] = s_fdTpFrame; }
    } else if (s_fdTpHeld & m) {
      if (s_fdTpFrame - s_fdTpDownAt[b] < FD_TP_HOLD) { s_fdTpLate |= m; s_fdTpLateAt = s_fdTpFrame; }
      else { FD_PadBit(b, 0); s_fdTpHeld &= ~m; }
    }
  }
}
static void FD_TpLateRelease(bool now) {
  if (!s_fdTpLate || (!now && s_fdTpFrame - s_fdTpLateAt < FD_TP_HOLD)) return;
  for (int b = 0; b < 12; b++)
    if ((s_fdTpLate >> b) & 1) { FD_PadBit(b, 0); s_fdTpHeld &= ~(1u << b); }
  s_fdTpLate = 0;
}
static void FD_TpUpdate() {
  unsigned held = 0;
  for (int i = 0; i < s_fdTpCount; i++)
    held |= s_fdTp[i].what == TP_DPAD ? s_fdTp[i].dirs : s_fdTp[i].what < 12 ? 1u << s_fdTp[i].what : 0;
#if defined(FD_NATIVE_PLAYBACK)
  bool fast = false;
  for (int i = 0; i < s_fdTpCount; i++) fast |= s_fdTp[i].what == TP_FAST;
  FD_FastTouch(fast);
#endif
  FD_TpSet(held);
}
static void FD_TpReleaseAll() {
#if defined(FD_NATIVE_PLAYBACK)
  FD_FastTouch(false);
#endif
  s_fdTpCount = 0;
  for (int b = 0; b < 12; b++) if ((s_fdTpHeld >> b) & 1) FD_PadBit(b, 0);
  s_fdTpHeld = 0; s_fdTpLate = 0;
}
// (hidden while a real controller is attached: Android's accelerometer counts as a joystick, not as one)
static int s_fdTpPadDirty = 1;
static bool s_fdTpHasPad = false;
static void FD_TouchPadDeviceEvent(const SDL_Event *e) {
  if (e->type == SDL_CONTROLLERDEVICEADDED || e->type == SDL_CONTROLLERDEVICEREMOVED ||
      e->type == SDL_JOYDEVICEADDED || e->type == SDL_JOYDEVICEREMOVED)
    s_fdTpPadDirty = 1;
}
static bool FD_TpPad() {
  if (s_fdTpPadDirty) {
    s_fdTpPadDirty = 0;
    s_fdTpHasPad = false;
    for (int i = 0; i < SDL_NumJoysticks(); i++)
      if (SDL_IsGameController(i)) { s_fdTpHasPad = true; break; }
  }
  return s_fdTpHasPad;
}
static bool FD_TpShown() { return !s_fdMenuOpen && !FD_TpPad(); }
static void FD_MenuSet(bool open);
// A finger on a button: pressed, and the event kept from the touch screen. true when it was the buttons'.
static bool FD_TouchPadEvent(SDL_Event *e) {
  if (e->type != SDL_FINGERDOWN && e->type != SDL_FINGERUP && e->type != SDL_FINGERMOTION) return false;
  if (!FD_TpShown()) { if (s_fdTpCount) FD_TpReleaseAll(); return false; }
  ImGuiIO &io = ImGui::GetIO();
  const float x = e->tfinger.x * io.DisplaySize.x, y = e->tfinger.y * io.DisplaySize.y;
  int k = -1;
  for (int i = 0; i < s_fdTpCount; i++) if (s_fdTp[i].id == e->tfinger.fingerId) k = i;
  if (e->type == SDL_FINGERDOWN) {
    unsigned dirs = 0;
    const int what = FD_TpHit(x, y, &dirs);
    if (what < 0) return false;                                   // (the touch screen's)
    if (what == TP_MENU) { FD_TpReleaseAll(); FD_MenuSet(true); return true; }
    if (what == TP_TOUCH) { if (FD_ToggleBottomOverlay) FD_ToggleBottomOverlay(); return true; }
    if (k < 0 && s_fdTpCount < 10) k = s_fdTpCount++;
    if (k >= 0) { s_fdTp[k].id = e->tfinger.fingerId; s_fdTp[k].what = what; s_fdTp[k].dirs = dirs; }
    FD_TpUpdate();
    return true;
  }
  if (k < 0) return false;                                        // (a finger the touch screen has)
  if (e->type == SDL_FINGERUP) {
    s_fdTp[k] = s_fdTp[--s_fdTpCount];
  } else if (s_fdTp[k].what == TP_DPAD) {                         // (sliding round the D-pad)
    unsigned dirs = 0;
    if (FD_TpHit(x, y, &dirs) == TP_DPAD) s_fdTp[k].dirs = dirs;
  }
  FD_TpUpdate();
  return true;
}
static void FD_TouchPadDraw() {
  s_fdTpFrame++;
  FD_TpLateRelease(false);
  if (!FD_TpShown()) { if (s_fdTpCount || s_fdTpHeld) FD_TpReleaseAll(); return; }
  const FdTpLayout l = FD_TpLayout();
  ImDrawList *dl = ImGui::GetForegroundDrawList();
  const ImU32 cFill = IM_COL32(255, 255, 255, 46), cDown = IM_COL32(255, 255, 255, 120), cEdge = IM_COL32(255, 255, 255, 110);
  const ImU32 cText = IM_COL32(255, 255, 255, 215), cShade = IM_COL32(0, 0, 0, 70);
  auto held = [&](int b) { return (s_fdTpHeld >> b) & 1; };
  auto label = [&](const char *t, float cx, float cy, float size) {
    ImFont *f = s_fdFont ? s_fdFont : ImGui::GetFont();
    const ImVec2 ts = f->CalcTextSizeA(size, 10000.0f, 0.0f, t);
    dl->AddText(f, size, ImVec2(cx - ts.x / 2, cy - ts.y / 2), cText, t);
  };
  auto pill = [&](float x0, float y0, float w, float h, bool down, const char *t, float size) {
    dl->AddRectFilled(ImVec2(x0, y0 + 2), ImVec2(x0 + w, y0 + h + 2), cShade, h / 2);
    dl->AddRectFilled(ImVec2(x0, y0), ImVec2(x0 + w, y0 + h), down ? cDown : cFill, h / 2);
    dl->AddRect(ImVec2(x0, y0), ImVec2(x0 + w, y0 + h), cEdge, h / 2, 0, 2.0f);
    if (t) label(t, x0 + w / 2, y0 + h / 2, size);
  };
  // the D-pad: a cross, each arm lit while held
  const float arm = l.dr * 0.36f, len = l.dr;
  dl->AddCircleFilled(ImVec2(l.dx, l.dy + 2), len * 1.02f, IM_COL32(0, 0, 0, 30), 48);
  dl->AddRectFilled(ImVec2(l.dx - len, l.dy - arm), ImVec2(l.dx + len, l.dy + arm), cFill, arm * 0.5f);
  dl->AddRectFilled(ImVec2(l.dx - arm, l.dy - len), ImVec2(l.dx + arm, l.dy + len), cFill, arm * 0.5f);
  const struct { int b; float ox, oy; } dir[4] = { { TP_RIGHT, 1, 0 }, { TP_LEFT, -1, 0 }, { TP_UP, 0, -1 }, { TP_DOWN, 0, 1 } };
  for (const auto &d : dir) {
    const float cx = l.dx + d.ox * len * 0.62f, cy = l.dy + d.oy * len * 0.62f, t = arm * 0.55f;
    if (held(d.b)) dl->AddCircleFilled(ImVec2(cx, cy), arm * 1.05f, cDown, 32);
    // (an arrow pointing out)
    const ImVec2 tip(cx + d.ox * t, cy + d.oy * t), b1(cx - d.ox * t * 0.6f + d.oy * t, cy - d.oy * t * 0.6f + d.ox * t),
                 b2(cx - d.ox * t * 0.6f - d.oy * t, cy - d.oy * t * 0.6f - d.ox * t);
    dl->AddTriangleFilled(tip, b1, b2, cText);
  }
  dl->AddRect(ImVec2(l.dx - len, l.dy - arm), ImVec2(l.dx + len, l.dy + arm), cEdge, arm * 0.5f, 0, 2.0f);
  dl->AddRect(ImVec2(l.dx - arm, l.dy - len), ImVec2(l.dx + arm, l.dy + len), cEdge, arm * 0.5f, 0, 2.0f);
  // A B X Y, where the DS has them
  const struct { int b; float ox, oy; const char *t; } face[4] = { { TP_A, 1, 0, "A" }, { TP_B, 0, 1, "B" }, { TP_X, 0, -1, "X" }, { TP_Y, -1, 0, "Y" } };
  for (const auto &f : face) {
    const ImVec2 c(l.ax + f.ox * l.ao, l.ay + f.oy * l.ao);
    dl->AddCircleFilled(ImVec2(c.x, c.y + 2), l.ar, cShade, 40);
    dl->AddCircleFilled(c, l.ar, held(f.b) ? cDown : cFill, 40);
    dl->AddCircle(c, l.ar, cEdge, 40, 2.0f);
    label(f.t, c.x, c.y, l.ar * 1.05f);
  }
  pill(l.side, l.ly, l.lw, l.lh, held(TP_L), "L", l.lh * 0.7f);
  pill(l.W - l.side - l.lw, l.ly, l.lw, l.lh, held(TP_R), "R", l.lh * 0.7f);
  pill(l.side, l.sy, l.sw, l.sh, held(TP_SEL), "SELECT", l.sh * 0.6f);
  pill(l.W - l.side - l.sw, l.sy, l.sw, l.sh, held(TP_START), "START", l.sh * 0.6f);
  // the pause menu's button: three lines
  const float mx = (l.W - l.mw) / 2;
#if defined(FD_NATIVE_PLAYBACK)
  const auto &play = NativePlayback::Current();
  pill(mx - l.mw - l.u * 0.03f, l.ly, l.mw, l.mh, play.fastLock || play.held, "FAST", l.mh * 0.55f);
#endif
  pill(mx, l.ly, l.mw, l.mh, false, nullptr, 0);
  for (int i = -1; i <= 1; i++) {
    const float y = l.ly + l.mh / 2 + i * l.mh * 0.2f;
    dl->AddLine(ImVec2(mx + l.mw * 0.32f, y), ImVec2(mx + l.mw * 0.68f, y), cText, 2.5f);
  }
  if (FD_IsSingleLayout && FD_IsSingleLayout()) {
    const float tx = (l.W + l.mw) / 2 + l.u * 0.03f;
    const bool on = FD_BottomOverlayOn && FD_BottomOverlayOn();
    pill(tx, l.ly, l.mw, l.mh, on, "2ND", l.mh * 0.55f);
  }
}
#endif
'''
p = os.path.join(L, "libraries/sim/src/sim_gui.cpp")
s = rd(p)
if "FULLDEX_TOUCHPAD" not in s:
    a = "\nnamespace SIM::GUI {\n"
    if s.count(a) != 1: sys.exit("sim_gui.cpp: no namespace SIM::GUI")
    s = s.replace(a, TOUCHPAD + a)
    wr(p, s); print("sim_gui.cpp: the on-screen buttons")
patch("libraries/sim/src/sim_gui.cpp", "    ImGui_ImplSDL2_NewFrame();\n    ImGui::NewFrame();\n",
      "    ImGui_ImplSDL2_NewFrame();\n#if defined(FD_TOUCHPAD)\n"
      "    { /* FULLDEX_TOUCHPAD: the pause menu and the buttons laid out on a screen 720 lines high, whatever the phone's: drawn at its full sharpness */\n"
      "      ImGuiIO &io = ImGui::GetIO(); const float s = io.DisplaySize.y > 0 ? io.DisplaySize.y / 720.0f : 1.0f;\n"
      "      io.DisplaySize.x /= s; io.DisplaySize.y /= s; io.DisplayFramebufferScale.x *= s; io.DisplayFramebufferScale.y *= s; }\n#endif\n"
      "    ImGui::NewFrame();\n", "laid out on a screen 720 lines high")
patch("libraries/sim/src/sim_gui.cpp", "    FD_MenuDraw(); /* FULLDEX_MENU */\n",
      "    FD_MenuDraw(); /* FULLDEX_MENU */\n#if defined(FD_TOUCHPAD)\n    FD_TouchPadDraw(); /* FULLDEX_TOUCHPAD */\n#endif\n", "FD_TouchPadDraw(); /*")
patch("libraries/sim/src/sim_gui.cpp", "bool ProcessEvent(SDL_Event * event) {\n",
      "bool ProcessEvent(SDL_Event * event) {\n#if defined(FD_TOUCHPAD)\n    FD_TouchPadDeviceEvent(event);\n    if (!s_fdMenuOpen && FD_TouchPadEvent(event)) return true; /* FULLDEX_TOUCHPAD */\n#endif\n",
      "FD_TouchPadEvent(event)) return true;")

# --- sim_main.cpp: ntr_main, the window, fingers not a mouse
patch("libraries/sim/src/sim_main.cpp", "int main(int argc, char *argv[]) {\n",
      "#if defined(SDK_BUILD_IOS) || defined(SDK_BUILD_ANDROID) /* FullDex for iPhone's program calls it */\n"
      "extern \"C\" __attribute__((visibility(\"default\"))) int ntr_main(int argc, char *argv[]);\n#define main ntr_main\n#endif\n"
      "int main(int argc, char *argv[]) {\n", "int ntr_main(int argc")
patch("libraries/sim/src/sim_main.cpp", "  FD_LaunchEnv(argc, argv); /* FULLDEX_LAUNCH */\n",
      "  FD_LaunchEnv(argc, argv); /* FULLDEX_LAUNCH */\n#if defined(SDK_BUILD_IOS) || defined(SDK_BUILD_ANDROID)\n"
      "  SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, \"0\"); /* (fingers are the touch screen and the buttons, never a mouse) */\n"
      "  SDL_SetHint(SDL_HINT_ORIENTATIONS, \"LandscapeLeft LandscapeRight\");\n#endif\n", "SDL_HINT_TOUCH_MOUSE_EVENTS")
patch("libraries/sim/src/sim_main.cpp", "      SDL_WINDOW_SHOWN | SDL_WINDOW_OPENGL\n",
      "      SDL_WINDOW_SHOWN | SDL_WINDOW_OPENGL\n      #if defined(SDK_BUILD_IOS) || defined(SDK_BUILD_ANDROID)\n"
      "      | SDL_WINDOW_FULLSCREEN | SDL_WINDOW_ALLOW_HIGHDPI | SDL_WINDOW_BORDERLESS\n      #endif\n", "SDL_WINDOW_BORDERLESS")













# --- sim_gui.cpp: FullDex's own pause menu (the app's: fdx_ntr_pause, in the eidos kit's host), when the program
# this game is played in has it (FullDex for iPhone and Android); else libntr's own list as before
FDXPAUSE = r'''
#if defined(SDK_BUILD_IOS) || defined(SDK_BUILD_ANDROID) /* FULLDEX_PAUSE */
#include <dlfcn.h>
#include <atomic>
#include <stdint.h>
#include <stdlib.h>
typedef struct FdxMenuIn { int up, down, left, right, accept, back; int touch, tx, ty; int quit; } FdxMenuIn;
typedef struct FdxMenuPlatform {
  void *user; void (*input)(void *, FdxMenuIn *); void (*swap)(void *); unsigned window_fbo;
  int (*fast)(void *, int); void (*reset)(void *); void (*quit)(void *); const char *a_name, *b_name;
} FdxMenuPlatform;
namespace SIM::GUI { SDL_Window *FdWindow(); }
#if defined(SDK_BUILD_IOS)
extern "C" int fdx_ntr_state_copy(unsigned char **, size_t *); // (the kit's fdx_ntr_state.c)
extern "C" int fdx_ntr_state_put(const unsigned char *, size_t);
#endif
static std::atomic_flag s_fdxMu = ATOMIC_FLAG_INIT; // (a spin lock: no libc++ symbol the game's link has not got)
struct FdxLock { FdxLock() { while (s_fdxMu.test_and_set(std::memory_order_acquire)) {} } ~FdxLock() { s_fdxMu.clear(std::memory_order_release); } };
static FdxMenuIn s_fdxIn;                 // (what the screen, keys and controller did since the menu last asked)
static int s_fdxW = 0, s_fdxH = 0;        // (the window's pixels, for a finger's place)
static void FD_FdxEvent(const SDL_Event *e);
// (the game's loop polls the events on this thread, stopped while the menu runs: the menu polls them itself)
static void FDX_Input(void *, FdxMenuIn *in) {
  SDL_Event e;
  while (SDL_PollEvent(&e)) FD_FdxEvent(&e);
  FdxLock l; *in = s_fdxIn; s_fdxIn = FdxMenuIn();
}
static void FDX_Swap(void *) { SDL_GL_SwapWindow(SIM::GUI::FdWindow()); }
static int FDX_Fast(void *, int set) { if (set >= 0) s_fdFfLock = set != 0; return s_fdFfLock ? 1 : 0; }
static void FDX_Reset(void *) { g_fdRestartReq = 1; g_fdQuitReq = 1; }
static void FDX_Quit(void *) { g_fdQuitReq = 1; }
// An event while FullDex's menu is open (the game's thread polls them; the menu runs on the render thread).
static void FD_FdxEvent(const SDL_Event *e) {
  FdxLock l;
  FdxMenuIn &in = s_fdxIn;
  switch (e->type) {
  case SDL_FINGERDOWN: in.touch = 1; in.tx = (int)(e->tfinger.x * s_fdxW); in.ty = (int)(e->tfinger.y * s_fdxH); break;
  case SDL_MOUSEBUTTONDOWN: if (e->button.which != SDL_TOUCH_MOUSEID) {
      int ww = 0, wh = 0; SDL_GetWindowSize(SIM::GUI::FdWindow(), &ww, &wh);
      if (ww > 0 && wh > 0) { in.touch = 1; in.tx = e->button.x * s_fdxW / ww; in.ty = e->button.y * s_fdxH / wh; } }
    break;
  case SDL_KEYDOWN:
    switch (e->key.keysym.sym) {
    case SDLK_UP: in.up = 1; break; case SDLK_DOWN: in.down = 1; break;
    case SDLK_LEFT: in.left = 1; break; case SDLK_RIGHT: in.right = 1; break;
    case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_SPACE: case SDLK_x: in.accept = 1; break;
    case SDLK_ESCAPE: case SDLK_BACKSPACE: case SDLK_AC_BACK: case SDLK_z: in.back = 1; break;
    default: break; }
    break;
  case SDL_CONTROLLERBUTTONDOWN:
    switch (e->cbutton.button) {
    case SDL_CONTROLLER_BUTTON_DPAD_UP: in.up = 1; break; case SDL_CONTROLLER_BUTTON_DPAD_DOWN: in.down = 1; break;
    case SDL_CONTROLLER_BUTTON_DPAD_LEFT: in.left = 1; break; case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: in.right = 1; break;
    case SDL_CONTROLLER_BUTTON_A: in.accept = 1; break;
    case SDL_CONTROLLER_BUTTON_B: case SDL_CONTROLLER_BUTTON_START: case SDL_CONTROLLER_BUTTON_GUIDE: in.back = 1; break;
    default: break; }
    break;
  case SDL_JOYHATMOTION:
    if (e->jhat.value & SDL_HAT_UP) in.up = 1; if (e->jhat.value & SDL_HAT_DOWN) in.down = 1;
    if (e->jhat.value & SDL_HAT_LEFT) in.left = 1; if (e->jhat.value & SDL_HAT_RIGHT) in.right = 1;
    break;
  case SDL_QUIT: in.quit = 1; break;
  default: break;
  }
}
// FullDex's menu wanted (libntr's menu opened): run by Render once the frame is drawn, the game's picture under it.
static bool s_fdxWanted = false, s_fdxBroken = false;
// The program's entry points (FullDex for iPhone's and Android's): by name where the program's names are seen (an
// iPhone's), else as FULLDEX_NTR_PAUSE hands them over ("run,setting,lock,states", addresses: an Android app's library's
// names are not seen from the game's).
static void *s_fdxFn[4];
static void FD_FdxFns() {
  static bool done = false;
  if (done) return;
  done = true;
  static const char *const names[4] = { "fdx_ntr_pause", "fdx_ntr_setting", "fdx_fast_lock", "fdx_ntr_states" };
  for (int i = 0; i < 4; i++) s_fdxFn[i] = dlsym(RTLD_DEFAULT, names[i]);
  if (const char *e = getenv("FULLDEX_NTR_PAUSE")) {
    // (read here, hex: the game's link has no strtoull)
    for (int i = 0; i < 4 && *e; i++) {
      unsigned long long a = 0;
      for (; *e && *e != ','; e++) {
        const char c = *e;
        a = a * 16 + (c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : 0);
      }
      if (!s_fdxFn[i] && a) s_fdxFn[i] = (void *)(uintptr_t)a;
      if (*e == ',') e++;
    }
  }
}
static bool FD_FullDexWanted() {
  FD_FdxFns();
  void *run = s_fdxFn[0];
  if (!run || s_fdxBroken || getenv("FULLDEX_NTR_MENU")) return false;
  s_fdxWanted = true;
  return true;
}
// FullDex's menu over the game's last frame, until it is closed. false: the program has none (libntr's list then).
static bool FD_FullDexMenu() {
  typedef int (*RunFn)(int, int, const FdxMenuPlatform *, void *(*)(const char *));
  typedef int (*IntFn)(const char *);
  typedef int (*LockFn)(int);
  FD_FdxFns();
  RunFn run = (RunFn)s_fdxFn[0];
  IntFn setting = (IntFn)s_fdxFn[1];
  LockFn lock = (LockFn)s_fdxFn[2];
  if (!run || getenv("FULLDEX_NTR_MENU")) return false;
  SDL_Window *win = SIM::GUI::FdWindow();
  int w = 0, h = 0;
  SDL_GL_GetDrawableSize(win, &w, &h);
  if (w <= 0 || h <= 0) { s_fdxBroken = true; return false; } // (libntr's list from now on)
  typedef void (*GetIv)(unsigned, int *);
  static GetIv getIv = (GetIv)SDL_GL_GetProcAddress("glGetIntegerv");
  int fbo = 0;
  if (getIv) getIv(0x8CA6 /* GL_FRAMEBUFFER_BINDING */, &fbo);
  { FdxLock l; s_fdxW = w; s_fdxH = h; s_fdxIn = FdxMenuIn(); }
  if (lock) lock(s_fdFfLock ? 1 : 0);
  FdxMenuPlatform p = {};
  p.input = FDX_Input; p.swap = FDX_Swap; p.window_fbo = (unsigned)fbo;
  p.fast = FDX_Fast; p.reset = FDX_Reset; p.quit = FDX_Quit; p.a_name = "A"; p.b_name = "B";
#if defined(SDK_BUILD_IOS)
  // (the game's save states: the kit's fdx_ntr_state.c, handed to the menu's SAVE STATE and LOAD STATE)
  typedef void (*StatesFn)(void *, void *);
  if (StatesFn states = (StatesFn)s_fdxFn[3]) states((void *)fdx_ntr_state_copy, (void *)fdx_ntr_state_put);
#endif
  run(w, h, &p, (void *(*)(const char *))SDL_GL_GetProcAddress);
  if (lock) s_fdFfLock = lock(-1) != 0;
  if (setting) {
    const int fps = setting("fps60"), wide = setting("wide");
    bool changed = false;
    if (fps >= 0 && fps != g_fdInterpOn) { g_fdInterpOn = fps; changed = true; }
    if (wide >= 0 && wide != s_fdWideWant) { s_fdWideWant = wide; changed = true; }
    if (changed) FD_SaveIni();
  }
  FD_MenuSet(false);
  return true;
}
#endif
'''
patch("libraries/sim/src/sim_gui.cpp", "static void FD_MenuDraw() {\n", FDXPAUSE + "static void FD_MenuDraw() {\n", "FULLDEX_PAUSE */")
patch("libraries/sim/src/sim_gui.cpp", "  if (s_fdWideStart < 0) s_fdWideStart = s_fdWideWant = g_fdLayoutWide ? 1 : 0;\n",
      "  if (s_fdWideStart < 0) s_fdWideStart = s_fdWideWant = g_fdLayoutWide ? 1 : 0;\n"
      "#if defined(SDK_BUILD_IOS) || defined(SDK_BUILD_ANDROID)\n  if (s_fdMenuOpen && FD_FullDexWanted()) return; /* FULLDEX_PAUSE: FullDex's own menu, once this frame is drawn */\n#endif\n",
      "FD_FullDexWanted()) return;")
patch("libraries/sim/src/sim_gui.cpp", "void Render() {\n    ImGui::Render();\n    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());\n",
      "void Render() {\n    ImGui::Render();\n    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());\n"
      "#if defined(SDK_BUILD_IOS) || defined(SDK_BUILD_ANDROID)\n    if (s_fdxWanted) { s_fdxWanted = false; FD_FullDexMenu(); } /* FULLDEX_PAUSE: over the frame just drawn */\n#endif\n",
      "s_fdxWanted = false; FD_FullDexMenu();")
patch("libraries/sim/src/sim_gui.cpp", "    if (s_fdMenuOpen) { /* FULLDEX_MENU: the menu has the controller and the screen */\n",
      "    if (s_fdMenuOpen) { /* FULLDEX_MENU: the menu has the controller and the screen */\n"
      "#if defined(SDK_BUILD_IOS) || defined(SDK_BUILD_ANDROID)\n        FD_FdxEvent(event); /* FULLDEX_PAUSE */\n#endif\n",
      "FD_FdxEvent(event);")
p = os.path.join(L, "libraries/sim/src/sim_gui.cpp")
s = rd(p)
if "SDL_Window *FdWindow() { return sWindow; }" not in s:
    s += "\n#if defined(SDK_BUILD_IOS) || defined(SDK_BUILD_ANDROID) /* FULLDEX_PAUSE: the window, for FullDex's menu */\nnamespace SIM::GUI { SDL_Window *FdWindow() { return sWindow; } }\n#endif\n"
    wr(p, s); print("sim_gui.cpp: FullDex's pause menu")

# --- FULLDEX_STATES: save states (the kit's fdx_ntr_state.c, an iPhone's for now): what it needs of libntr --------
# libfs's ROM index and its windows are the host's: their allocations not the game's heap; a window noted when
# opened, and opened again by name after a LOAD. libos's message queues and mutexes noted when made. The game's
# thread parked at the frame's end said (the menu's SAVE STATE and LOAD STATE wait for it), and the test hooks there.
patch("libraries/fs/src/fs_file.c", "typedef struct { FILE *f; unsigned off, size; long pos; } FdRomWin;\n",
      "typedef struct { FILE *f; unsigned off, size; long pos; } FdRomWin;\n"
      "#if defined(SDK_BUILD_IOS) /* FULLDEX_STATES: the ROM's index and windows are the host's (fdx_ntr_state.c) */\n"
      "extern void *fd_host_malloc(size_t), *fd_host_calloc(size_t, size_t), *fd_host_realloc(void *, size_t);\n"
      "extern void fd_host_free(void *); extern char *fd_host_strdup(const char *);\n"
      "#define malloc fd_host_malloc\n#define calloc fd_host_calloc\n#define realloc fd_host_realloc\n#define free fd_host_free\n#define strdup fd_host_strdup\n"
      "#endif\n", "FULLDEX_STATES: the ROM's index")
patch("libraries/fs/src/fs_file.c", "    FILE *r = fopencookie(w, \"rb\", io);\n",
      "    FILE *r = fopencookie(w, \"rb\", io);\n"
      "#if defined(SDK_BUILD_IOS)\n    if (r) { extern void FD_StateNoteRom(FILE *, const char *); FD_StateNoteRom(r, path); } /* FULLDEX_STATES */\n#endif\n",
      "FD_StateNoteRom(r, path)")
patch("libraries/fs/src/fs_file.c", "\n#if SDK_VERSION_MAJOR == 5\n#define FS_DEBUG_TRACE(...) (void)0\n",
      "\n#if defined(SDK_BUILD_IOS) /* FULLDEX_STATES: the host's allocations end with FullDex's ROM code */\n#undef malloc\n#undef calloc\n#undef realloc\n#undef free\n#undef strdup\n"
      "FILE *FD_RomOpenAgain(const char *path) { return FD_RomOpen(path); }\n#endif\n"
      "\n#if SDK_VERSION_MAJOR == 5\n#define FS_DEBUG_TRACE(...) (void)0\n", "FD_RomOpenAgain")
patch("libraries/os/src/os_message.c", "    mq->semaphore = SDL_CreateSemaphore(0);\n",
      "    mq->semaphore = SDL_CreateSemaphore(0);\n"
      "    #if defined(SDK_BUILD_IOS)\n    { extern void FD_StateNoteQueue(void *); FD_StateNoteQueue(mq); } /* FULLDEX_STATES */\n    #endif\n", "FD_StateNoteQueue")
patch("libraries/os/src/os_mutex.c", "    mutex->sdlMutex = SDL_CreateMutex();\n",
      "    mutex->sdlMutex = SDL_CreateMutex();\n"
      "    #if defined(SDK_BUILD_IOS)\n    { extern void FD_StateNoteMutex(void *); FD_StateNoteMutex(mutex); } /* FULLDEX_STATES */\n    #endif\n", "FD_StateNoteMutex")
patch("libraries/sim/src/sim_main.cpp", "void *SIM_Render(void *arg) {\n  g_fdFrameNo++;\n",
      "#if defined(SDK_BUILD_IOS) /* FULLDEX_STATES (fdx_ntr_state.c) */\nextern \"C\" volatile int g_fdGameParked;\nextern \"C\" void FD_StateFrame(void);\n#endif\n"
      "void *SIM_Render(void *arg) {\n  g_fdFrameNo++;\n#if defined(SDK_BUILD_IOS)\n  FD_StateFrame();\n#endif\n", "FD_StateFrame();")
patch("libraries/sim/src/sim_main.cpp", "  Uint64 fdW0 = fdNs();\n  SDL_SemWait(s_fdDone);\n",
      "  Uint64 fdW0 = fdNs();\n#if defined(SDK_BUILD_IOS)\n  g_fdGameParked = 1; /* FULLDEX_STATES: the menu's SAVE STATE and LOAD STATE wait for this */\n#endif\n"
      "  SDL_SemWait(s_fdDone);\n#if defined(SDK_BUILD_IOS)\n  g_fdGameParked = 0;\n#endif\n", "g_fdGameParked = 1;")
patch("libraries/sim/src/sim_audio.cpp", "void SIM_Audio_Callback(void *userdata, Uint8 *stream, int len)\n{\n",
      "#if defined(SDK_BUILD_IOS) /* FULLDEX_STATES: held out while a state is taken or put back (fdx_ntr_state.c) */\n"
      "extern \"C\" volatile int g_fdAudioHold, g_fdAudioIn;\n"
      "struct FdAudioIn { FdAudioIn() { __atomic_store_n(&g_fdAudioIn, 1, __ATOMIC_SEQ_CST); } ~FdAudioIn() { __atomic_store_n(&g_fdAudioIn, 0, __ATOMIC_SEQ_CST); } };\n"
      "#endif\n"
      "void SIM_Audio_Callback(void *userdata, Uint8 *stream, int len)\n{\n"
      "#if defined(SDK_BUILD_IOS)\n    FdAudioIn fdAudioIn;\n"
      "    if (__atomic_load_n(&g_fdAudioHold, __ATOMIC_SEQ_CST)) { memset(stream, 0, len); return; }\n#endif\n", "g_fdAudioHold")
