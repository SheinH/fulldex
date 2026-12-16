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
