// tools/native/ntr_render.h -- the simulator's side of FullDex's single-screen layouts (tools/native/ntr_view.h),
// included by libntr's sim_main.cpp after DrawEngine (tools/native/ntr_scenes.py puts it there).
//
// Each frame of the wide view: the top screen drawn as before (the widened world, its 2D over it) into a picture the
// view's size, both screens drawn again at the DS's own 256x192 and read back for the layouts (a frame late, through
// pixel buffers, so the game never waits for the graphics chip), the layout picked (NtrView::Frame), and its pieces
// drawn into the window: the top screen's from the wide picture, the touch screen's from its own, a screen without
// some of its layers (Element::drop) drawn again without them; plain rectangles with their rounded corners and
// outlines; the colours a piece leaves out (Element::keys) left out. Touches go where the layout put the touch
// screen (MergedTouch). A layout of the top screen alone is drawn as before, straight into the window.
#pragma once
#include "ntr_view.h"
#include "sm_words.h"
#include "touch_hint.h"
#include <chrono>
#include <string>
#include <utility>
#include <vector>

// Lines for files on the SD card written by a thread of their own, never by the game's or the drawing thread: on the
// Switch an fsync or even a plain append there can take 100 ms or more, a frame or several missed (the boot trace's
// line every 600 frames was a stutter every 10 seconds). file nullptr: a line of the boot trace (FD_Boot).
static SDL_mutex *s_lwMu = nullptr; static SDL_sem *s_lwSem = nullptr; static SDL_SpinLock s_lwInit = 0;
static std::vector<std::pair<std::string, std::string>> s_lwQ;
static SDL_Thread *s_lwThread = nullptr;
static bool s_lwStop = false;
static int FD_LaterThread(void *) {
  SDL_SetThreadPriority(SDL_THREAD_PRIORITY_LOW);
  for (;;) {
    SDL_SemWait(s_lwSem);
    std::vector<std::pair<std::string, std::string>> q;
    SDL_LockMutex(s_lwMu);
    q.swap(s_lwQ);
    const bool stop = s_lwStop;
    SDL_UnlockMutex(s_lwMu);
    for (auto &e : q) {
      if (e.first.empty()) FD_Boot(e.second.c_str());
      else if (FILE *f = fopen(e.first.c_str(), "a")) { fputs(e.second.c_str(), f); fclose(f); }
    }
    if (stop) return 0;
  }
}
static void FD_WriteLater(const char *file, const char *text) {
  SDL_AtomicLock(&s_lwInit);
  if (!s_lwSem) {
    s_lwMu = SDL_CreateMutex(); s_lwSem = SDL_CreateSemaphore(0);
    if (s_lwMu && s_lwSem) s_lwThread = SDL_CreateThread(FD_LaterThread, "fdx-write", nullptr);
  }
  SDL_AtomicUnlock(&s_lwInit);
  if (!s_lwThread) { /* (no thread: written here, as before) */
    if (!file) FD_Boot(text); else if (FILE *f = fopen(file, "a")) { fputs(text, f); fclose(f); }
    return;
  }
  SDL_LockMutex(s_lwMu); s_lwQ.emplace_back(file ? file : "", text); SDL_UnlockMutex(s_lwMu);
  SDL_SemPost(s_lwSem);
}

// (s_fdViewOn, s_fdDrop, s_fdQuadMode, s_fdFrameNo and s_fdSunMoon are declared with FD_BuildQuad: ntr_scenes.py)
static NtrView *s_fdView = nullptr;
static bool s_fdViewTried = false;
static float s_fdViewRect[4];        // the view in the window (x, y from the window's bottom, w, h)
static int s_fdWinH = 0;             // the window's height
extern TPData s_tpData;

extern "C" void FD_Watch(const char *name, int *slot) { FD_WatchImpl(name, slot); }

namespace FdR {
struct Target { GLuint fbo = 0, tex = 0; int w = 0, h = 0; };
static Target s_small3d; /* the top screen's 3D alone (which pixels are 3D) */
static Target s_extra[4]; /* HeartGold's and SoulSilver's Pokedex: its cover and pages as kept (screens 2 to 5) */
static double s_tDraw[3]; /* (FULLDEX_SCENE_TIMES: targets made ready, engines drawn, the 3D read back) */
static Target s_shoes; /* HeartGold's and SoulSilver's Running Shoes bar and its label (NtrView::kShoes) */
static unsigned s_shoesMade = 0;
static Target s_wide, s_wideVar, s_wide3d, s_small[2], s_var[2][4], s_sm, s_bars, s_weather[2]; /* s_sm: SUN AND MOON's words */
static uint8_t s_varDrop[2][4];
static int s_varCount[2];
static GLuint s_pbo3d[3]; /* the 3D alone, read back into a ring of three: the one two frames old is mapped */
static int s_pbo3dAt = 0, s_pbo3dN = 0;
static std::vector<uint32_t> s_px3d; /* (its colours, 0xAABBGGRR, the right way up) */
static std::vector<uint32_t> s_px[2];
static std::vector<uint8_t> s_fl[2];
static bool s_havePx = false;
static std::vector<uint32_t> s_smPx(256 * 192, 0); /* SUN AND MOON's words, 0xRRGGBB (for the reference pictures) */
static GLuint s_prog = 0, s_vao = 0, s_vbo = 0;
static GLint u_mode, u_tex, u_col, u_alpha, u_keys, u_keyN, u_keyTol, u_keyGrey, u_keyRing, u_src, u_size, u_radius, u_cut, u_holes, u_holeN;
static GLuint s_fill = 0; /* 1x1 white */
static const char *EnvLang() { static const char *v = getenv("FULLDEX_LANG"); return v; }

static void Make(Target &t, int w, int h, bool linear) {
  if (t.fbo && t.w == w && t.h == h) return;
  if (!t.fbo) { glGenFramebuffers(1, &t.fbo); glGenTextures(1, &t.tex); }
  t.w = w; t.h = h;
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, t.tex);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, linear ? GL_LINEAR : GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, linear ? GL_LINEAR : GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glBindFramebuffer(GL_FRAMEBUFFER, t.fbo);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t.tex, 0);
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

static GLuint Shader(GLenum kind, const std::string &src) {
  GLuint s = glCreateShader(kind);
  const char *p = src.c_str();
  glShaderSource(s, 1, &p, NULL);
  glCompileShader(s);
  GLint ok = 0; glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
  if (!ok) { char log[1024]; glGetShaderInfoLog(s, sizeof log, NULL, log); fprintf(stderr, "[fdx-scenes] shader: %s\n", log); }
  return s;
}

// (The simulator's own shaders' #version line, so this one is for the same OpenGL: desktop or ES.)
static std::string Version() {
  std::string v = SIM::G2VertexShader ? SIM::G2VertexShader : "";
  size_t at = v.find("#version");
  if (at == std::string::npos) return "#version 330 core\n";
  return v.substr(at, v.find('\n', at) - at) + "\n#ifdef GL_ES\nprecision highp float;\n#endif\n";
}

static bool Init() {
  const std::string ver = Version();
  const std::string vs = ver + R"(
layout (location = 0) in vec2 pos;
layout (location = 1) in vec2 uv;
out vec2 vUv;
out vec2 vLocal;
void main() { vUv = uv; vLocal = pos; gl_Position = vec4(pos, 0.0, 1.0); }
)";
  // mode 0: a picture (src: its rectangle in the texture's pixels; keys left out), 3: the same with its own cover, 1: a plain rectangle (radius:
  // its corners; size: its size in window pixels), 2: an outline round a rectangle (radius, width in u_cut.x)
  const std::string fs = ver + R"(
in vec2 vUv;
in vec2 vLocal;
out vec4 color;
uniform int mode;
uniform sampler2D tex;
uniform vec3 col;
uniform float alpha;
uniform vec3 keys[4];
uniform int keyN;
uniform float keyTol;
uniform float keyGrey;
uniform float keyRing;
uniform vec4 src;     // the piece's source rectangle (x, y, w, h: texture pixels)
uniform vec4 size;    // mode 1, 2: the rectangle (x, y, w, h: window pixels, y up)
uniform float radius; // window pixels
uniform vec2 cut;     // mode 0: texture pixels right of x and below y (y up) are left out; mode 2: the outline's width
uniform vec4 holes[2]; // mode 0: texture pixel rectangles left out (x0, y0, x1, y1; y up)
uniform int holeN;
float box(vec2 p, vec2 h, float r) { vec2 q = abs(p) - h + vec2(r); return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r; }
void main() {
  if (mode == 0 || mode == 3) {
    vec2 tsz = vec2(textureSize(tex, 0));
    vec2 sp = vUv * tsz;  // source pixel
    if (sp.x >= cut.x && sp.y <= cut.y) discard;
    for (int i = 0; i < 2; i++) if (i < holeN && sp.x >= holes[i].x && sp.y >= holes[i].y && sp.x < holes[i].z && sp.y < holes[i].w) discard;
    vec4 c = texture(tex, vUv);
    if (c.a < 0.01) discard;
    vec3 rgb = floor(c.rgb * 255.0 + 0.5);
    bool ring = keyRing <= 0.0 || min(min(sp.x - src.x, src.x + src.z - sp.x), min(sp.y - src.y, src.y + src.w - sp.y)) < keyRing;
    if (ring) {
      for (int i = 0; i < 4; i++) if (i < keyN && all(equal(rgb, keys[i]))) discard;
      if (keyTol > 0.0 && keyN > 0 && all(lessThanEqual(abs(rgb - keys[0]), vec3(keyTol)))) discard;
      if (keyGrey > 0.0) { float hi = max(rgb.r, max(rgb.g, rgb.b)), lo = min(rgb.r, min(rgb.g, rgb.b)); if (hi <= keyGrey && hi - lo <= 28.0) discard; }
    }
    color = vec4(c.rgb, mode == 3 ? c.a * alpha : alpha);
    return;
  }
  vec2 p = gl_FragCoord.xy - (size.xy + size.zw * 0.5);
  float d = box(p, size.zw * 0.5, radius);
  if (mode == 1) {
    float a = clamp(0.5 - d, 0.0, 1.0);
    if (a <= 0.0) discard;
    color = vec4(col, alpha * a);
  } else {
    float a = clamp(0.5 - (d - cut.x), 0.0, 1.0) * clamp(0.5 + d, 0.0, 1.0);
    if (a <= 0.0) discard;
    color = vec4(col, alpha * a);
  }
}
)";
  s_prog = glCreateProgram();
  GLuint v = Shader(GL_VERTEX_SHADER, vs), f = Shader(GL_FRAGMENT_SHADER, fs);
  glAttachShader(s_prog, v); glAttachShader(s_prog, f);
  glLinkProgram(s_prog);
  glDeleteShader(v); glDeleteShader(f);
  GLint ok = 0; glGetProgramiv(s_prog, GL_LINK_STATUS, &ok);
  if (!ok) { glDeleteProgram(s_prog); s_prog = 0; fprintf(stderr, "[fdx-scenes] the compositor's shader did not link: layouts off\n"); return false; }
  u_mode = glGetUniformLocation(s_prog, "mode"); u_tex = glGetUniformLocation(s_prog, "tex");
  u_col = glGetUniformLocation(s_prog, "col"); u_alpha = glGetUniformLocation(s_prog, "alpha");
  u_keys = glGetUniformLocation(s_prog, "keys"); u_keyN = glGetUniformLocation(s_prog, "keyN");
  u_keyTol = glGetUniformLocation(s_prog, "keyTol"); u_keyGrey = glGetUniformLocation(s_prog, "keyGrey");
  u_keyRing = glGetUniformLocation(s_prog, "keyRing"); u_src = glGetUniformLocation(s_prog, "src");
  u_size = glGetUniformLocation(s_prog, "size"); u_radius = glGetUniformLocation(s_prog, "radius");
  u_cut = glGetUniformLocation(s_prog, "cut");
  u_holes = glGetUniformLocation(s_prog, "holes"); u_holeN = glGetUniformLocation(s_prog, "holeN");
  glGenVertexArrays(1, &s_vao); glGenBuffers(1, &s_vbo);
  glBindVertexArray(s_vao);
  glBindBuffer(GL_ARRAY_BUFFER, s_vbo);
  glBufferData(GL_ARRAY_BUFFER, 24 * sizeof(float), NULL, GL_STREAM_DRAW);
  glEnableVertexAttribArray(0); glEnableVertexAttribArray(1);
  glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 16, (void *)0);
  glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 16, (void *)8);
  glBindVertexArray(0);
  glBindBuffer(GL_ARRAY_BUFFER, 0);
  s_px3d.assign(256 * 192, 0);
  for (int s = 0; s < 2; s++) { s_px[s].assign(256 * 192, 0); s_fl[s].assign(256 * 192, 0x01); }
  return true;
}

static void EnsurePbo3d() {
  if (s_pbo3d[0]) return;
  glGenBuffers(3, s_pbo3d);
  for (int i = 0; i < 3; i++) {
    glBindBuffer(GL_PIXEL_PACK_BUFFER, s_pbo3d[i]);
    glBufferData(GL_PIXEL_PACK_BUFFER, 256 * 192 * 4, NULL, GL_STREAM_READ);
  }
  glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
}

// a quad at window rectangle (x, y, w, h; y down) with texture coordinates (s0, t0) top left to (s1, t1)
static void Quad(float x, float y, float w, float h, float s0, float t0, float s1, float t1,
                 float vpX, float vpY, float vpW, float vpH) {
  const float vpTop = (float)s_fdWinH - vpY - vpH; /* (the viewport's top, y down) */
  const float x0 = (x - vpX) / vpW * 2 - 1, x1 = (x + w - vpX) / vpW * 2 - 1;
  const float y0 = 1 - (y - vpTop) / vpH * 2, y1 = 1 - (y + h - vpTop) / vpH * 2;
  const float d[24] = { x0, y0, s0, t0, x1, y0, s1, t0, x0, y1, s0, t1, x1, y0, s1, t0, x1, y1, s1, t1, x0, y1, s0, t1 };
  glBindVertexArray(s_vao);
  glBindBuffer(GL_ARRAY_BUFFER, s_vbo);
  glBufferSubData(GL_ARRAY_BUFFER, 0, sizeof d, d);
  glDrawArrays(GL_TRIANGLES, 0, 6);
}

// SUN AND MOON's words (sm_words.h, made from sm_buttons_art.h): the picture the buttons' words are cut from
// (SmButtons::kScreen), in the game's language, and their labels.
static void SmWordsMake() {
  const char *lang = EnvLang();
  const SmWords *w = &kSmWords[0];
  for (const SmWords &k : kSmWords) if (lang && !strncmp(lang, k.lang, 2)) w = &k;
  std::vector<uint8_t> cov(256 * 192, 0);
  for (int i = 0, at = 0; i < w->coverLen && at < 256 * 192; i++) {
    if (w->cover[i] == 0 && i + 1 < w->coverLen) { at += w->cover[++i]; continue; }
    cov[at++] = w->cover[i];
  }
  std::vector<uint32_t> px(256 * 192, 0);
  SmButtons::State &st = SmButtons::S();
  for (int b = 0; b < SmButtons::COUNT; b++) {
    const int *l = w->label[b];
    st.label[b].x = l[0]; st.label[b].y = l[1]; st.label[b].w = l[2]; st.label[b].h = l[3];
    st.label[b].capTop = w->cap[b][0]; st.label[b].capH = w->cap[b][1];
    const uint32_t fill = SmButtons::LookOf(b).fill, ink = 0x100E12;
    for (int y = std::max(0, l[1] - 2); y < std::min(192, l[1] + l[3] + 2); y++)
      for (int x = std::max(0, l[0] - 2); x < std::min(256, l[0] + l[2] + 2); x++) {
        const float a = cov[y * 256 + x] / 255.0f;
        uint32_t c = 0;
        for (int sh = 0; sh <= 16; sh += 8) c |= (uint32_t)std::lround(((fill >> sh) & 0xFF) * (1 - a) + ((ink >> sh) & 0xFF) * a) << sh;
        /* (RGBA bytes, the DS's top row last: as the screens' pictures are, t up) */
        px[(191 - y) * 256 + x] = 0xFF000000u | (c & 0xFF) << 16 | (c & 0xFF00) | (c >> 16 & 0xFF);
        s_smPx[y * 256 + x] = c;
      }
  }
  Make(s_sm, 256, 192, true);
  glBindTexture(GL_TEXTURE_2D, s_sm.tex);
  glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 256, 192, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
}
} // namespace FdR

// The card for a screen played only by touch (touch_hint.h): how the stick's touch cursor is used, FullDex's glass card
// (main.cpp's achievement card) with each control as a chip, for five seconds from when such a screen comes up, where
// there is no touch screen to tap instead (on the Switch: docked). At the bottom of the game's view, sliding up and
// fading in as the achievement card does, fading out over its last half second. The card's and the chips' rounded
// shapes are drawn here; the letters and the icon come from touch_hint.h (720p and 1080p), in the game's language.
// FULLDEX_TOUCH_HINT=0: never, 1: wherever; FULLDEX_TOUCH_HINT_AT=n: also at frame n (for the tests).
static unsigned s_hintUntil = 0;
static const TouchHint *s_hintMade = nullptr;
static FdR::Target s_hintPic;
static bool FD_TouchHintWanted() {
  const char *e = getenv("FULLDEX_TOUCH_HINT");
  if (e && *e) return *e != '0';
#if defined(SDK_BUILD_NX)
  return appletGetOperationMode() == AppletOperationMode_Console;
#else
  return SDL_GetNumTouchDevices() == 0;
#endif
}
static void FD_TouchHintDraw() {
  using namespace FdR;
  if (s_fdFrameNo >= s_hintUntil || !s_prog) return;
  const float vx = s_fdViewRect[0], vw = s_fdViewRect[2], vh = s_fdViewRect[3], vtop = s_fdWinH - s_fdViewRect[1] - vh; /* (window pixels, y down) */
  if (vh <= 0) return;
  const float k = std::max(0.5f, vh / 720.0f); /* (the card's sizes are at 720p, as main.cpp's: max(0.5, outH / 720)) */
  const float want = k < 1.25f ? 1.0f : 1.5f;
  const char *lang = EnvLang();
  const TouchHint *h = nullptr;
  for (const TouchHint &c : kTouchHints) if (c.scale == want && (!h || (lang && !strncmp(lang, c.lang, 2)))) h = &c;
  if (!h) return;
  if (s_hintMade != h) { // (the ink as a picture: the heading's in the accent, the chips' their own, the rest white)
    s_hintMade = h;
    std::vector<uint8_t> cov((size_t)h->w * h->h, 0);
    for (int i = 0, at = 0; i < h->coverLen && at < h->w * h->h; i++) {
      if (h->cover[i] == 0 && i + 1 < h->coverLen) { at += h->cover[++i]; continue; }
      cov[at++] = h->cover[i];
    }
    std::vector<uint32_t> px((size_t)h->w * h->h, 0);
    for (int y = 0; y < h->h; y++)
      for (int x = 0; x < h->w; x++) {
        const uint8_t a = cov[(size_t)y * h->w + x]; /* (the colour kept where there is no ink too: no dark fringe when scaled) */
        uint32_t c = kTouchHintActInk;
        if (y < h->headBottom) c = kTouchHintAccent;
        for (const int *r : h->chip) if (x >= r[0] && x < r[0] + r[2] && y >= r[1] && y < r[1] + r[3]) c = kTouchHintChipInk;
        /* (RGBA bytes, the top row last, t up) */
        px[(size_t)(h->h - 1 - y) * h->w + x] = (uint32_t)a << 24 | (c & 0xFF) << 16 | (c & 0xFF00) | (c >> 16 & 0xFF);
      }
    Make(s_hintPic, h->w, h->h, true);
    glBindTexture(GL_TEXTURE_2D, s_hintPic.tex);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, h->w, h->h, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
  }
  const float f = k / h->scale; /* (the picture's pixels to the window's) */
  const unsigned e = 300 - (s_hintUntil - s_fdFrameNo), left = s_hintUntil - s_fdFrameNo;
  float fade = 1.0f;
  if (e < 13) fade = e / 13.0f;                 /* (in over 220 ms, as the achievement card) */
  else if (left < 30) fade = left / 30.0f;      /* (out over 500 ms) */
  const float lift = e < 13 ? (13 - e) / 13.0f * 18.0f * vh / 240.0f : 0.0f;
  const float cw = std::round(h->w * f), ch = std::round(h->h * f);
  const float cx = std::round(vx + (vw - cw) / 2), cy = std::round(vtop + vh - ch - 28 * k + lift);
  const float line = std::max(1.0f, k);
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  glViewport((GLint)s_fdViewRect[0], (GLint)s_fdViewRect[1], (GLsizei)s_fdViewRect[2], (GLsizei)s_fdViewRect[3]);
  glUseProgram(s_prog);
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  // (a rounded rectangle, filled, and its outline inside its edge: Glass::Round)
  auto round = [&](float x, float y, float w, float hh, float r, uint32_t fill, float fa, float oa) {
    glUniform1i(u_mode, 1); glUniform3f(u_col, ((fill >> 16) & 0xFF) / 255.0f, ((fill >> 8) & 0xFF) / 255.0f, (fill & 0xFF) / 255.0f);
    glUniform1f(u_alpha, fa * fade); glUniform4f(u_size, x, s_fdWinH - y - hh, w, hh); glUniform1f(u_radius, r);
    Quad(x - 2, y - 2, w + 4, hh + 4, 0, 0, 1, 1, s_fdViewRect[0], s_fdViewRect[1], s_fdViewRect[2], s_fdViewRect[3]);
    glUniform1i(u_mode, 2); glUniform3f(u_col, 1, 1, 1); glUniform1f(u_alpha, oa * fade);
    glUniform4f(u_size, x + line, s_fdWinH - y - hh + line, w - 2 * line, hh - 2 * line); glUniform1f(u_radius, std::max(0.0f, r - line));
    glUniform2f(u_cut, line, 0);
    Quad(x - 2, y - 2, w + 4, hh + 4, 0, 0, 1, 1, s_fdViewRect[0], s_fdViewRect[1], s_fdViewRect[2], s_fdViewRect[3]);
  };
  round(cx, cy, cw, ch, 20 * k, 0x1E222B, 0xEB / 255.0f, 0x3D / 255.0f);
  for (const int *r : h->chip) {
    const float rh = std::round(r[3] * f);
    round(cx + std::round(r[0] * f), cy + std::round(r[1] * f), std::round(r[2] * f), rh, rh / 2, 0x0E1219, 1.0f, 0x30 / 255.0f);
  }
  glUniform1i(u_mode, 3); glUniform1f(u_alpha, fade); glUniform1i(u_keyN, 0); glUniform1f(u_keyTol, 0); glUniform1f(u_keyGrey, 0);
  glUniform1f(u_keyRing, 0); glUniform1i(u_holeN, 0); glUniform2f(u_cut, 1e9f, -1e9f); glUniform1i(u_tex, 0);
  glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, s_hintPic.tex);
  Quad(cx, cy, cw, ch, 0, 1, 1, 0, s_fdViewRect[0], s_fdViewRect[1], s_fdViewRect[2], s_fdViewRect[3]);
  glUseProgram(g2shaderProgramID);
  glBindVertexArray(g2vertexArray);
}

static const bool s_fdSceneTimes = getenv("FULLDEX_SCENE_TIMES") != nullptr;
static const bool s_fdTimes = s_fdSceneTimes && strcmp(getenv("FULLDEX_SCENE_TIMES"), "2") != 0; /* (2: the processor time alone, no glFinish) */ /* (FULLDEX_SCENE_TIMES=1: the cost of each part) */

// DrawEngine for one screen (0 top, 1 touch) into target t, drawn with quad mode `mode`, without the layers `drop`.
static void FD_DrawScreenTo(FdR::Target &t, int screen, int mode, uint8_t drop) {
  const int mainTop = (int)(s_reg_GX_POWCNT >> 15) ? 1 : 0;
  const BOOL sub = (screen == 0) ? (mainTop ? FALSE : TRUE) : (mainTop ? TRUE : FALSE);
  std::chrono::steady_clock::time_point t0, t1;
  if (s_fdSceneTimes) t0 = std::chrono::steady_clock::now();
  glBindFramebuffer(GL_FRAMEBUFFER, t.fbo);
  glViewport(0, 0, t.w, t.h);
  glClearColor(0, 0, 0, 0);
  glClear(GL_COLOR_BUFFER_BIT);
  glUseProgram(g2shaderProgramID);
  if (s_fdSceneTimes) t1 = std::chrono::steady_clock::now();
  s_fdQuadMode = mode; s_fdDrop = drop;
  DrawEngine(sub);
  s_fdQuadMode = 0; s_fdDrop = 0;
  if (s_fdSceneTimes) {
    const auto t2 = std::chrono::steady_clock::now();
    FdR::s_tDraw[0] += std::chrono::duration<double, std::milli>(t1 - t0).count(); /* (FULLDEX_SCENE_TIMES: the target made ready, the engine drawn) */
    FdR::s_tDraw[1] += std::chrono::duration<double, std::milli>(t2 - t1).count();
  }
}

// The weather beside the top screen (Scene::weatherObj, weatherBg): its sprites, and the dust of a sandstorm's
// background three quarters over the world, repeated one screen to the left and right (merged.h's
// MergedWeatherPixel, MergedWeatherBgPixel).
template <class WX, class WY>
static void FD_ViewWeather(const Scene &sc, WX wx, WY wy, float unit) {
  using namespace FdR;
  for (int k = 0; k < 2; k++) {
    if (!(k ? sc.weatherBg : sc.weatherObj)) continue;
    const uint8_t keep = k ? sc.weatherBg : LAYER_OBJ;
    Make(s_weather[k], 256, 192, false);
    FD_DrawScreenTo(s_weather[k], 0, 2, (uint8_t)((LAYER_BG0 | LAYER_BG1 | LAYER_BG2 | LAYER_BG3 | LAYER_OBJ | LAYER_BACKDROP | LAYER_3D) & ~keep));
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport((GLint)s_fdViewRect[0], (GLint)s_fdViewRect[1], (GLsizei)s_fdViewRect[2], (GLsizei)s_fdViewRect[3]);
    glUseProgram(s_prog);
    glUniform1i(u_mode, 0); glUniform1f(u_alpha, k ? 0.75f : 1.0f); glUniform1i(u_keyN, 0); glUniform1f(u_keyTol, 0);
    glUniform1f(u_keyGrey, 0); glUniform1f(u_keyRing, 0); glUniform1i(u_holeN, 0); glUniform2f(u_cut, 1e9f, -1e9f);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, s_weather[k].tex);
    Quad(wx(-256), wy(0), 256 * unit, 192 * unit, 0, 1, 1, 0, s_fdViewRect[0], s_fdViewRect[1], s_fdViewRect[2], s_fdViewRect[3]);
    Quad(wx(256), wy(0), 256 * unit, 192 * unit, 0, 1, 1, 0, s_fdViewRect[0], s_fdViewRect[1], s_fdViewRect[2], s_fdViewRect[3]);
  }
}
static double s_tAll = 0, s_tPart[5];
static std::chrono::steady_clock::time_point s_tMark;
static void tMark(int k) { const auto n = std::chrono::steady_clock::now(); if (k >= 0) s_tPart[k] += std::chrono::duration<double, std::milli>(n - s_tMark).count(); s_tMark = n; }
static void tAllAdd(double ms) { s_tAll += ms; }
// The emulator's way (melonDS's SoftRenderer, which hands the layouts each screen and each pixel's layer as it draws):
// a screen's 256x192 picture and its per-pixel layers put together on the processor from the layers DrawEngine made
// this frame, by shaders/g2_fragment.glsl's own rules (layer order, sprite window, blending, master brightness),
// instead of the screen being drawn again and read back from the graphics chip. Only the 3D is the graphics chip's:
// its colours from a small read-back two frames old (px3d, 0xAABBGGRR as the layers are; null: none yet).
// (y0, y1: the rows put together, so a screen can be split between threads; slot: whose scratch rows, one a thread)
static void FD_Compose(int screen, uint32_t *out, uint8_t *fl, const uint32_t *px3d, int y0 = 0, int y1 = 192, int slot = -1) {
  const int mainTop = (s_reg_GX_POWCNT >> 15) ? 1 : 0;
  const bool sub = screen == 0 ? !mainTop : mainTop;
  const size_t half = screen == 0 ? 192 * 256 : 0; /* (the top screen's rows are the buffers' upper half) */
  const u32 dispcnt = sub ? s_reg_GXS_DB_DISPCNT : s_reg_GX_DISPCNT;
  const bool bg0as3d = (dispcnt >> 3) & 1;
  bool bgOn[4];
  for (int n = 0; n < 4; n++) bgOn[n] = (dispcnt >> (8 + n)) & 1;
  const u16 cnt[4] = { sub ? s_reg_G2S_DB_BG0CNT : s_reg_G2_BG0CNT, sub ? s_reg_G2S_DB_BG1CNT : s_reg_G2_BG1CNT,
                       sub ? s_reg_G2S_DB_BG2CNT : s_reg_G2_BG2CNT, sub ? s_reg_G2S_DB_BG3CNT : s_reg_G2_BG3CNT };
  int pri[4], order[4];
  { int p[4]; for (int n = 0; n < 4; n++) p[n] = pri[n] = cnt[n] & 3;
    for (int i = 0; i < 4; i++) { int best = 0, bp = 0; for (int j = 0; j < 4; j++) { if (p[j] == 0xFF) continue; if (p[j] >= bp) { best = j; bp = p[j]; } } order[i] = best; p[best] = 0xFF; } }
  const int bldcnt = sub ? s_reg_G2S_DB_BLDCNT : s_reg_G2_BLDCNT, bldalpha = sub ? s_reg_G2S_DB_BLDALPHA : s_reg_G2_BLDALPHA;
  const int bldy = sub ? s_reg_G2S_DB_BLDY : s_reg_G2_BLDY, winout = sub ? s_reg_G2S_DB_WINOUT : s_reg_G2_WINOUT;
  const bool winOn = (dispcnt >> 15) & 1;
  const int bmode = (bldcnt >> 6) & 3;
  const int eva = std::min(16, bldalpha & 31), evb = std::min(16, (bldalpha >> 8) & 31), evy = std::min(16, bldy & 31);
  const u32 mb = sub ? s_reg_GXS_DB_MASTER_BRIGHT : s_reg_GX_MASTER_BRIGHT;
  const int mbMode = (mb >> 14) & 3, mbF = std::min(16, (int)(mb & 31));
  u8 br, bgc, bb; SIM_u16ToRGB(sub ? *(u16 *)&s_HW_DB_BG_PLTT[0] : *(u16 *)&s_HW_BG_PLTT[0], &br, &bgc, &bb);
  const u32 backdrop = 0xFF000000u | (u32)bb << 16 | (u32)bgc << 8 | br;
  const u32 *bg[4] = { (const u32 *)(sub ? bg0stex : bg0tex) + half, (const u32 *)(sub ? bg1stex : bg1tex) + half,
                       (const u32 *)(sub ? bg2stex : bg2tex) + half, (const u32 *)(sub ? bg3stex : bg3tex) + half };
  const u32 *obj[4] = { (const u32 *)(sub ? oam0sTex : oam0Tex) + half, (const u32 *)(sub ? oam1sTex : oam1Tex) + half,
                        (const u32 *)(sub ? oam2sTex : oam2Tex) + half, (const u32 *)(sub ? oam3sTex : oam3Tex) + half };
  const u32 *win = (const u32 *)(sub ? objWindowsTex : objWindowTex) + half;
  const bool use3d = bg0as3d && bgOn[0] && px3d && !sub; /* (px3d: given for the main engine's screen alone) */
  auto opaque = [](u32 c) { return (c >> 24) >= 26; }; /* (the shader's alpha > 0.1) */
  auto mix = [](u32 a, int fa, u32 b, int fb) -> u32 { /* a * fa/16 + b * fb/16, each channel at most 255 */
    const int r = std::min(255, (int)((a & 255) * fa + (b & 255) * fb) >> 4), g = std::min(255, (int)(((a >> 8) & 255) * fa + ((b >> 8) & 255) * fb) >> 4);
    const int bl = std::min(255, (int)(((a >> 16) & 255) * fa + ((b >> 16) & 255) * fb) >> 4);
    return 0xFF000000u | (u32)bl << 16 | (u32)g << 8 | (u32)r; };
  // (Row by row: each layer's row copied into a small buffer first, as the full-size layer buffers all line up in the
  // processor's cache and read side by side push one another out of it. Layers that are off are not read at all.)
  static u32 rowsBoth[3][10][256]; /* (one set a thread: the screens are put together on up to three) */
  u32 (&rows)[10][256] = rowsBoth[slot >= 0 ? slot % 3 : screen & 1];
  u32 *L[5] = { rows[0], rows[1], rows[2], rows[3], nullptr }; /* the backgrounds (BG0: the 3D when it is), then the window */
  u32 *O[4] = { rows[5], rows[6], rows[7], rows[8] };
  bool objOn[4]; for (int j = 0; j < 4; j++) objOn[j] = (dispcnt & 0x1000) != 0;
  bool layerOn[4]; for (int n = 0; n < 4; n++) layerOn[n] = bgOn[n] && (n != 0 || !bg0as3d || use3d);
  const bool plain = !winOn && (bmode == 0 || !(bldcnt & 0x1F)) && mbMode == 0; /* (no window, no blending: the topmost wins) */
  // (No window, no blending: the layers from the front, the first solid one wins: sprites of a priority in front of
  // the backgrounds of the same priority, a lower background in front of a higher one of the same priority, as the
  // back-to-front drawing below has them; usually one or two looked at instead of all eight.)
  int front[8], nFront = 0;
  for (int p = 0; p < 4; p++) {
    if (objOn[p]) front[nFront++] = 4 + p;
    for (int n = 0; n < 4; n++) if (layerOn[n] && pri[n] == p) front[nFront++] = n;
  }
  for (int y = std::max(0, y0); y < std::min(192, y1); y++) {
    const size_t row = (size_t)(191 - y) * 256;
    for (int n = 0; n < 4; n++) if (layerOn[n]) memcpy(L[n], (n == 0 && bg0as3d) ? (const void *)(px3d + y * 256) : (const void *)(bg[n] + row), 1024);
    for (int j = 0; j < 4; j++) if (objOn[j]) memcpy(O[j], obj[j] + row, 1024);
    if (winOn) { L[4] = rows[4]; memcpy(L[4], win + row, 1024); }
    uint32_t *po = out + y * 256; uint8_t *pf = fl + y * 256;
    for (int x = 0; x < 256; x++) {
      auto layer = [&](int n) -> u32 { return layerOn[n] ? L[n][x] : 0; };
      u32 color = 0; int cur = 5, oamsDrawn = 0;
      if (plain) {
        for (int i = 0; i < nFront; i++) {
          const int f = front[i];
          const u32 c = f >= 4 ? O[f - 4][x] : L[f][x];
          if (opaque(c)) { color = c; cur = f >= 4 ? 4 : f; break; }
        }
        (void)oamsDrawn; (void)layer;
      } else {
        const bool inWin = winOn && opaque(L[4][x]);
        for (int k = 0; k < 4; k++) {
          const int n = order[k];
          for (int j = 3 - oamsDrawn; j > pri[n]; j--) { if (objOn[j] && opaque(O[j][x])) { color = O[j][x]; cur = 4; } oamsDrawn++; }
          if (winOn && !((winout >> (n + (inWin ? 8 : 0))) & 1)) continue;
          const u32 c = layer(n);
          if (!opaque(c)) continue;
          const bool t1 = (bldcnt >> n) & 1;
          if (bmode == 1 && t1) {
            int fa = eva, fb = evb;
            if (n == 0 && bg0as3d) { fa = (int)((c >> 24) * 16 + 127) / 255; fb = 16 - fa; }
            if (cur < 4 && ((bldcnt >> (8 + cur)) & 1)) { color = mix(c, fa, layer(cur), fb); cur = n; }
            else if (cur == 4 && ((bldcnt >> 12) & 1)) color = mix(c, fa, color, fb);
            else if (cur == 5 && ((bldcnt >> 13) & 1)) color = mix(c, fa, backdrop, fb); /* (the shader leaves it the backdrop's) */
            else { color = c; cur = n; }
          } else if (bmode == 2 && t1) { color = mix(c, 16 - evy, 0xFFFFFFFFu, evy); cur = n; }
          else if (bmode == 3 && t1) { color = mix(c, 16 - evy, 0, 0); cur = n; }
          else { color = c | 0xFF000000u; cur = n; }
        }
        for (int j = 3 - oamsDrawn; j >= 0; j--) if (objOn[j] && opaque(O[j][x])) { color = O[j][x]; cur = 4; }
      }
      if (cur == 5) color = backdrop;
      if (mbMode == 1) color = mix(color, 16 - mbF, 0xFFFFFFFFu, mbF);
      else if (mbMode == 2) color = mix(color, 16 - mbF, 0, 0);
      po[x] = (color & 255) << 16 | (color & 0xFF00) | ((color >> 16) & 255);
      pf[x] = cur == 4 ? LAYER_OBJ : cur == 5 ? LAYER_BACKDROP : (cur == 0 && bg0as3d) ? LAYER_3D : (uint8_t)(1 << cur);
    }
  }
}

// The touch screen put together on a thread of its own while this one does the top screen (SDL's threads: every
// platform the simulator is built for). FULLDEX_COMPOSE_THREAD=0: both on this thread.
// (FULLDEX_COMPOSE_ASYNC=1: both screens put together on the two threads while the frame goes on, and waited for at
// the start of the next frame's work, before anything changes the layers they read; the layouts then pick from the
// screens of the frame before. Off by default: on the Switch it took the 3 ms off this thread but the frame rate stayed
// 40.5 (three cores for the game, this thread and the two workers), not worth a frame late in the layouts.)
namespace FdR {
struct Cw { SDL_Thread *thread = nullptr; SDL_sem *go = nullptr, *done = nullptr; int screen = 1; uint32_t *out = nullptr; uint8_t *fl = nullptr; const uint32_t *px3d = nullptr; bool busy = false; int y0 = 0, y1 = 192, slot = -1; bool jobs = false; SDL_atomic_t stop{}; };
static Cw s_cw[2];
// (Both screens put together as six strips of 64 rows, taken in turn by this thread and the two workers as each is
// free: the battle's touch screen alone was 6.3 ms on one core. slot: the thread's own scratch rows.)
static SDL_atomic_t s_jobNext; static uint32_t *s_jobOut[2]; static uint8_t *s_jobFl[2]; static const uint32_t *s_jobP3[2];
static void RunJobs(int slot) {
  for (;;) {
    const int j = SDL_AtomicAdd(&s_jobNext, 1);
    if (j >= 6) return;
    const int sc = j / 3, y0 = (j % 3) * 64;
    FD_Compose(sc, s_jobOut[sc], s_jobFl[sc], s_jobP3[sc], y0, y0 + 64, slot);
  }
}
static int CwMain(void *p) {
  Cw &c = *(Cw *)p;
#if defined(SDK_BUILD_NX)
  /* (each on a core of its own: left to the default both ran on core 0, one after the other (the drawing thread is on
     core 1, the game on 0 and mostly waiting): the touch screen's on core 2, the top's other half on core 0) */
  { const int core = &c == &s_cw[1] ? 2 : 0; svcSetThreadCoreMask(CUR_THREAD_HANDLE, core, 1u << core); }
#endif
  for (;;) {
    SDL_SemWait(c.go);
    if (SDL_AtomicGet(&c.stop)) return 0;
    if (c.jobs) RunJobs(&c == &s_cw[1] ? 2 : 1);
    else FD_Compose(c.screen, c.out, c.fl, c.px3d, c.y0, c.y1, c.slot);
    SDL_SemPost(c.done);
  }
}
static bool CwReady() {
  static int tried = 0;
  if (!tried) {
    tried = 1;
    const char *e = getenv("FULLDEX_COMPOSE_THREAD");
    if (e && !strcmp(e, "0")) return false;
    for (int i = 0; i < 2; i++) {
      s_cw[i].go = SDL_CreateSemaphore(0); s_cw[i].done = SDL_CreateSemaphore(0);
      if (s_cw[i].go && s_cw[i].done) s_cw[i].thread = SDL_CreateThread(CwMain, i ? "fdx-compose1" : "fdx-compose0", &s_cw[i]);
    }
  }
  return s_cw[0].thread && s_cw[1].thread;
}
static void CwStart(int i, int screen, uint32_t *out, uint8_t *fl, const uint32_t *px3d, int y0 = 0, int y1 = 192, int slot = -1) {
  Cw &c = s_cw[i]; c.screen = screen; c.out = out; c.fl = fl; c.px3d = px3d; c.y0 = y0; c.y1 = y1; c.slot = slot; c.jobs = false; c.busy = true; SDL_SemPost(c.go);
}
static void CwStartJobs(int i) { Cw &c = s_cw[i]; c.jobs = true; c.busy = true; SDL_SemPost(c.go); }
static void CwWait(int i) { if (s_cw[i].busy) { SDL_SemWait(s_cw[i].done); s_cw[i].busy = false; } }
static std::vector<uint32_t> s_pxNext[2]; static std::vector<uint8_t> s_flNext[2]; static bool s_asyncPending = false;
} // namespace FdR

// The render thread is joined before this call, so it cannot submit more work.
static void FD_StopSceneWorkers() {
  for (FdR::Cw &worker : FdR::s_cw) {
    if (worker.thread) {
      SDL_AtomicSet(&worker.stop, 1);
      SDL_SemPost(worker.go);
      SDL_WaitThread(worker.thread, nullptr);
      worker.thread = nullptr;
    }
    if (worker.go) SDL_DestroySemaphore(worker.go);
    if (worker.done) SDL_DestroySemaphore(worker.done);
  }

  if (s_lwThread) {
    SDL_LockMutex(s_lwMu);
    s_lwStop = true;
    SDL_UnlockMutex(s_lwMu);
    SDL_SemPost(s_lwSem);
    SDL_WaitThread(s_lwThread, nullptr);
    s_lwThread = nullptr;
  }
  if (s_lwSem) SDL_DestroySemaphore(s_lwSem);
  if (s_lwMu) SDL_DestroyMutex(s_lwMu);
}

// How the 3D alone is read back (FULLDEX_3D_READ, 1 unless set): 0 into the ring of pixel buffers after it is drawn (the
// Switch's driver waits there for all the drawing before it: 26.6 fps), 1 last frame's, read at the start of the frame
// before the frame's 3D is sent (FD_ViewFrameEarly), 2 the same only once its fence says the chip is done with it, 3 not
// read; "cycle": each in turn for 600 frames, the frame rate and the read's cost written to fdx-scenes-times.txt.
namespace FdR {
static bool TfInit(); static void TfCollect();
static int readMode = -1; static bool rmCycle = false;
static unsigned rmN = 0, rmSkip = 0; static double rmRead = 0;
static std::chrono::steady_clock::time_point rmT0;
static Target s_small3dAB[2]; static GLsync s_fence3d[2] = {}; static int s_ab = 0; static bool s_abHave[2] = {}, s_px3dFresh = false;
static bool s_readEarly = false;
static void ReadModeInit() {
  if (readMode >= 0) return;
  const char *e = getenv("FULLDEX_3D_READ");
  rmCycle = e && !strcmp(e, "cycle");
  readMode = e && !rmCycle ? atoi(e) : 4;
  if (readMode == 4 && !TfInit()) readMode = 1;
  rmT0 = std::chrono::steady_clock::now();
}
static void AsyncJoin() { /* (screens put together in the background: waited for before their layers or the 3D change) */
  if (!s_asyncPending) return;
  CwWait(0); CwWait(1);
  for (int i = 0; i < 2; i++) { s_px[i].swap(s_pxNext[i]); s_fl[i].swap(s_flNext[i]); }
  s_asyncPending = false; s_havePx = true;
}
static void Read3dLast() { /* (last frame's 3D alone into s_px3d; mode 4: the newest finished copy) */
  if (readMode == 4) { TfCollect(); return; }
  if (!((readMode == 1 || readMode == 2) && s_abHave[s_ab ^ 1])) return;
  const int pv = s_ab ^ 1;
  bool ready = true;
  if (readMode == 2 && s_fence3d[pv]) { const GLenum r = glClientWaitSync(s_fence3d[pv], 0, 0); ready = r == GL_ALREADY_SIGNALED || r == GL_CONDITION_SATISFIED; }
  if (!ready) { rmSkip++; return; }
  static std::vector<uint32_t> rd(256 * 192);
  GLint was = 0; glGetIntegerv(GL_FRAMEBUFFER_BINDING, &was);
  const auto r0 = std::chrono::steady_clock::now();
  glBindFramebuffer(GL_FRAMEBUFFER, s_small3dAB[pv].fbo);
  glReadPixels(0, 0, 256, 192, GL_RGBA, GL_UNSIGNED_BYTE, rd.data());
  rmRead += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - r0).count();
  for (int y = 0; y < 192; y++) memcpy(&s_px3d[y * 256], &rd[(191 - y) * 256], 256 * 4);
  s_px3dFresh = true;
  glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)was);
}
} // namespace FdR

// (Read mode 4, the default where it builds: the graphics chip itself copies the 3D alone into a buffer (a point a
// pixel, transform feedback: OpenGL 3, every platform), a fence after it, and the buffer is read a frame or more later
// once the fence says the copy is done: nothing waits. On the Switch glReadPixels waits for all the drawing before it
// (and at the start of a frame for the last frame's: 9 ms), so no read of the graphics chip is made each frame at all.
// FULLDEX_3D_TF_CHECK=1: the same picture also read with glReadPixels and the pixels that differ counted.)
namespace FdR {
static GLuint s_tfProg = 0, s_tfVao = 0, s_tfBuf[3] = {}; static GLint s_tfSrc = -1;
static GLsync s_tfFence[3] = {}; static unsigned s_tfSeq[3] = {}, s_tfNext = 1, s_tfGot = 0; static int s_tfAt = 0;
static bool s_tfTried = false, s_tfOk = false;
static std::vector<uint32_t> s_tfCheck[3]; static unsigned long s_tfChecked = 0, s_tfDiffer = 0;
static bool TfInit() {
  if (s_tfTried) return s_tfOk;
  s_tfTried = true;
  if (getenv("FULLDEX_3D_TF") && !strcmp(getenv("FULLDEX_3D_TF"), "0")) return false;
  const std::string vs = Version() + R"(
#ifdef GL_ES
precision highp int;
precision highp sampler2D;
#endif
uniform sampler2D u_src;
flat out uint v_col;
void main() {
  ivec2 p = ivec2(gl_VertexID % 256, gl_VertexID / 256);
  uvec4 c = uvec4(texelFetch(u_src, p, 0) * 255.0 + 0.5);
  v_col = c.r | (c.g << 8) | (c.b << 16) | (c.a << 24);
  gl_Position = vec4(0.0, 0.0, 0.0, 1.0);
}
)";
  const std::string fs = Version() + "out vec4 fdTfOut;\nvoid main() { fdTfOut = vec4(0.0); }\n";
  const GLuint v = Shader(GL_VERTEX_SHADER, vs), f = Shader(GL_FRAGMENT_SHADER, fs);
  GLint okv = 0, okf = 0; glGetShaderiv(v, GL_COMPILE_STATUS, &okv); glGetShaderiv(f, GL_COMPILE_STATUS, &okf);
  if (!okv || !okf) { glDeleteShader(v); glDeleteShader(f); fprintf(stderr, "[fdx-scenes] 3D copy shader did not build: the 3D read as before\n"); return false; }
  s_tfProg = glCreateProgram(); glAttachShader(s_tfProg, v); glAttachShader(s_tfProg, f);
  const char *names[1] = { "v_col" };
  glTransformFeedbackVaryings(s_tfProg, 1, names, GL_INTERLEAVED_ATTRIBS);
  glLinkProgram(s_tfProg);
  glDeleteShader(v); glDeleteShader(f);
  GLint ok = 0; glGetProgramiv(s_tfProg, GL_LINK_STATUS, &ok);
  if (!ok) { char log[512]; glGetProgramInfoLog(s_tfProg, sizeof log, NULL, log); glDeleteProgram(s_tfProg); s_tfProg = 0; fprintf(stderr, "[fdx-scenes] 3D copy did not link (%s): the 3D read as before\n", log); return false; }
  s_tfSrc = glGetUniformLocation(s_tfProg, "u_src");
  glGenVertexArrays(1, &s_tfVao);
  GLint wasBuf = 0; glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &wasBuf);
  glGenBuffers(3, s_tfBuf);
  for (int i = 0; i < 3; i++) { glBindBuffer(GL_ARRAY_BUFFER, s_tfBuf[i]); glBufferData(GL_ARRAY_BUFFER, 256 * 192 * 4, NULL, GL_STREAM_READ); }
  glBindBuffer(GL_ARRAY_BUFFER, (GLuint)wasBuf);
  s_tfOk = true;
  fprintf(stderr, "[fdx-scenes] 3D copied by the graphics chip (transform feedback), read when done\n");
  return true;
}
static void TfCapture(GLuint tex) { /* (after the 3D alone was drawn into tex this frame) */
  const int slot = s_tfAt;
  if (s_tfFence[slot]) { glDeleteSync(s_tfFence[slot]); s_tfFence[slot] = 0; } /* (not read in three frames: written over) */
  GLint wasProg = 0, wasVao = 0, wasTex = 0, wasActive = 0;
  glGetIntegerv(GL_CURRENT_PROGRAM, &wasProg); glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &wasVao);
  glGetIntegerv(GL_ACTIVE_TEXTURE, &wasActive); glActiveTexture(GL_TEXTURE0); glGetIntegerv(GL_TEXTURE_BINDING_2D, &wasTex);
  glUseProgram(s_tfProg); glBindVertexArray(s_tfVao);
  glBindTexture(GL_TEXTURE_2D, tex); glUniform1i(s_tfSrc, 0);
  glEnable(GL_RASTERIZER_DISCARD);
  glBindBufferBase(GL_TRANSFORM_FEEDBACK_BUFFER, 0, s_tfBuf[slot]);
  glBeginTransformFeedback(GL_POINTS);
  glDrawArrays(GL_POINTS, 0, 256 * 192);
  glEndTransformFeedback();
  glBindBufferBase(GL_TRANSFORM_FEEDBACK_BUFFER, 0, 0);
  glDisable(GL_RASTERIZER_DISCARD);
  s_tfFence[slot] = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
  s_tfSeq[slot] = s_tfNext++;
  static const bool check = getenv("FULLDEX_3D_TF_CHECK") != nullptr;
  if (check) { /* (the same picture read the old way, waiting, to hold the copy against) */
    GLint was = 0; glGetIntegerv(GL_FRAMEBUFFER_BINDING, &was);
    GLuint fb = 0; glGenFramebuffers(1, &fb); glBindFramebuffer(GL_FRAMEBUFFER, fb);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    s_tfCheck[slot].resize(256 * 192);
    glReadPixels(0, 0, 256, 192, GL_RGBA, GL_UNSIGNED_BYTE, s_tfCheck[slot].data());
    glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)was); glDeleteFramebuffers(1, &fb);
  }
  glBindTexture(GL_TEXTURE_2D, (GLuint)wasTex); glActiveTexture((GLenum)wasActive);
  glUseProgram((GLuint)wasProg); glBindVertexArray((GLuint)wasVao);
  s_tfAt = (slot + 1) % 3;
}
static void TfCollect() { /* (the newest copy the chip has finished, if any: nothing waits) */
  int best = -1;
  for (int i = 0; i < 3; i++) {
    if (!s_tfFence[i] || s_tfSeq[i] <= s_tfGot) continue;
    const GLenum r = glClientWaitSync(s_tfFence[i], 0, 0);
    if (r != GL_ALREADY_SIGNALED && r != GL_CONDITION_SATISFIED) continue;
    if (best < 0 || s_tfSeq[i] > s_tfSeq[best]) best = i;
  }
  if (best < 0) { rmSkip++; return; }
  GLint wasBuf = 0; glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &wasBuf);
  glBindBuffer(GL_ARRAY_BUFFER, s_tfBuf[best]);
  const auto r0 = std::chrono::steady_clock::now();
  if (const uint32_t *p = (const uint32_t *)glMapBufferRange(GL_ARRAY_BUFFER, 0, 256 * 192 * 4, GL_MAP_READ_BIT)) {
    for (int y = 0; y < 192; y++) memcpy(&s_px3d[y * 256], p + (191 - y) * 256, 256 * 4);
    if (!s_tfCheck[best].empty()) {
      for (int k = 0; k < 256 * 192; k++) if (p[k] != s_tfCheck[best][k]) s_tfDiffer++;
      if (++s_tfChecked % 300 == 0) {
        char line[128]; snprintf(line, sizeof line, "[fdx-scenes] 3D copy check: %lu pictures, %lu pixels differ\n", s_tfChecked, s_tfDiffer);
        fputs(line, stderr); FD_WriteLater("fdx-scenes-times.txt", line);
      }
    }
    glUnmapBuffer(GL_ARRAY_BUFFER);
    s_px3dFresh = true;
  }
  rmRead += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - r0).count();
  glBindBuffer(GL_ARRAY_BUFFER, (GLuint)wasBuf);
  s_tfGot = s_tfSeq[best];
  for (int i = 0; i < 3; i++) if (s_tfFence[i] && s_tfSeq[i] <= s_tfGot) { glDeleteSync(s_tfFence[i]); s_tfFence[i] = 0; }
}
} // namespace FdR

// At the start of the render frame, before the frame's 3D is sent to the graphics chip: last frame's 3D alone read back
// then, so the read waits for nothing new (after the 3D was sent it waited for it: 3.1 ms a frame on the Switch).
static void FD_ViewFrameEarly() {
  using namespace FdR;
  if (!s_fdView || !g_fdLayoutWide) return;
  ReadModeInit();
  AsyncJoin();
  Read3dLast();
  s_readEarly = true;
}

// libsim's G2SIM_DrawBG with its text layers (16 colours, and 256 colours without extended palettes) made a tile row at a
// time, a row of a tile that is all transparent passed over with one read: the same pixels (FULLDEX_BG_CHECK=1 makes both
// and counts the pixels that differ), libsim's line-by-line making being about half of DrawEngine's time on the Switch.
// Every other layer, and FULLDEX_BG_FAST=0: libsim's own.
static void FD_TextLines(u8 bgNum, u8 isSub) {
  u32 ofs; u16 bgcnt; u8 *pixelBuf;
  switch (bgNum) {
  case 0: ofs = isSub ? s_reg_G2S_DB_BG0OFS : s_reg_G2_BG0OFS; bgcnt = isSub ? s_reg_G2S_DB_BG0CNT : s_reg_G2_BG0CNT; pixelBuf = isSub ? bg0stex : bg0tex; break;
  case 1: ofs = isSub ? s_reg_G2S_DB_BG1OFS : s_reg_G2_BG1OFS; bgcnt = isSub ? s_reg_G2S_DB_BG1CNT : s_reg_G2_BG1CNT; pixelBuf = isSub ? bg1stex : bg1tex; break;
  case 2: ofs = isSub ? s_reg_G2S_DB_BG2OFS : s_reg_G2_BG2OFS; bgcnt = isSub ? s_reg_G2S_DB_BG2CNT : s_reg_G2_BG2CNT; pixelBuf = isSub ? bg2stex : bg2tex; break;
  default: ofs = isSub ? s_reg_G2S_DB_BG3OFS : s_reg_G2_BG3OFS; bgcnt = isSub ? s_reg_G2S_DB_BG3CNT : s_reg_G2_BG3CNT; pixelBuf = isSub ? bg3stex : bg3tex; break;
  }
  const u32 dispcnt = isSub ? s_reg_GXS_DB_DISPCNT : s_reg_GX_DISPCNT;
  const u8 *bgvram = isSub ? (const u8 *)s_HW_DB_BG_VRAM : (const u8 *)s_HW_BG_VRAM;
  const u32 bgvrammask = isSub ? 0x1FFFF : 0x7FFFF;
  const u16 *pal = isSub ? (const u16 *)&s_HW_DB_BG_PLTT[0] : (const u16 *)&s_HW_BG_PLTT[0];
  const u32 widexmask = (bgcnt & 0x4000) ? 0x100 : 0;
  u32 tilesetaddr, tilemapbase;
  if (isSub) { tilesetaddr = ((bgcnt & 0x003C) << 12); tilemapbase = ((bgcnt & 0x1F00) << 3); }
  else { tilesetaddr = ((dispcnt & 0x07000000) >> 8) + ((bgcnt & 0x003C) << 12); tilemapbase = ((dispcnt & 0x38000000) >> 11) + ((bgcnt & 0x1F00) << 3); }
  const bool c256 = (bgcnt & 0x0080) != 0;
  const bool win0 = (dispcnt >> 13) & 1;
  const u16 w0h = isSub ? s_reg_G2S_DB_WIN0H : s_reg_G2_WIN0H, w0v = isSub ? s_reg_G2S_DB_WIN0V : s_reg_G2_WIN0V;
  const u16 winIn = isSub ? s_reg_G2S_DB_WININ : s_reg_G2_WININ, winOut = isSub ? s_reg_G2S_DB_WINOUT : s_reg_G2_WINOUT;
  const u32 wR = w0h & 0xFF, wL = (w0h >> 8) & 0xFF, wB = w0v & 0xFF, wT = (w0v >> 8) & 0xFF;
  const bool passIn = (winIn >> bgNum) & 1, passOut = (winOut >> bgNum) & 1;
  FD_InitRgbaLut();
  const bool top = (s_reg_GX_POWCNT >> 15) ? !isSub : isSub;
  for (u32 line = 0; line < 192; line++) {
    const u32 yoff = line + ((ofs >> 16) & 0x1ff);
    u32 tm = tilemapbase;
    if (bgcnt & 0x8000) { tm += ((yoff & 0x1F8) << 3); if (bgcnt & 0x4000) tm += ((yoff & 0x100) << 3); }
    else tm += ((yoff & 0xF8) << 3);
    const u32 fineY = yoff & 7;
    u32 *row = (u32 *)pixelBuf + (top ? (383 - line) : (191 - line)) * 256;
    const bool inV = line >= wT && line < wB;
    u32 xpos = ofs & 0x1ff;
    int i = 0;
    while (i < 256) {
      u16 tile; memcpy(&tile, &bgvram[(tm + ((xpos & 0xF8) >> 2) + ((xpos & widexmask) << 3)) & bgvrammask], 2);
      const u32 ty = (tile & 0x0800) ? 7 - fineY : fineY;
      const int at = (int)(xpos & 7);
      int n = 8 - at; if (n > 256 - i) n = 256 - i;
      const bool hf = (tile & 0x0400) != 0;
      if (!c256) {
        u32 bits; memcpy(&bits, &bgvram[(tilesetaddr + ((tile & 0x03FF) << 5) + (ty << 2)) & bgvrammask], 4);
        if (bits) {
          const u16 *cp = pal + ((tile & 0xF000) >> 8);
          for (int k = 0; k < n; k++) {
            const u32 t = (u32)(at + k), tx = hf ? 7 - t : t;
            const u32 c = (bits >> (tx * 4)) & 0xF;
            if (!c) continue;
            const int x = i + k;
            if (win0 && !((inV && (u32)x >= wL && (u32)x < wR) ? passIn : passOut)) continue;
            row[x] = g_fdRgba[cp[c] & 0x7FFF];
          }
        }
      } else {
        uint64_t bits; memcpy(&bits, &bgvram[(tilesetaddr + ((tile & 0x03FF) << 6) + (ty << 3)) & bgvrammask], 8);
        if (bits) {
          for (int k = 0; k < n; k++) {
            const u32 t = (u32)(at + k), tx = hf ? 7 - t : t;
            const u32 c = (u32)(bits >> (tx * 8)) & 0xFF;
            if (!c) continue;
            const int x = i + k;
            if (win0 && !((inV && (u32)x >= wL && (u32)x < wR) ? passIn : passOut)) continue;
            row[x] = g_fdRgba[pal[c] & 0x7FFF];
          }
        }
      }
      i += n; xpos += (u32)n;
    }
  }
}
// (A layer or sprite picture sent to the graphics chip only where it changed: what was sent is kept here, each half of
// each texture (0-3 backgrounds, 4-7 sprites, 8 the sprite window), and only the rows from the first to the last that
// differ are sent. A menu that stays still sends nothing. FULLDEX_SEND_ALL=1: every row sent each time as before.
// The texture must be bound.)
// (Each engine draws with its own set of layer and sprite textures (set 0 the main engine's: the ones libsim made; set
// 1 the sub engine's, made here the same way), so a screen's pictures are never sent into a texture the other screen has
// just drawn from in the same frame: on the Switch that waits for the graphics chip to finish that drawing.
// FULLDEX_ENGINE_TEX=0: both engines share libsim's as before (each its half).)
static GLuint s_engTex[2][10]; static bool s_engTexMade = false, s_engTexOn = true; static int s_engSet = 0;
static void FD_EngineTextures(int isSub) {
  if (!s_engTexMade) {
    s_engTexMade = true;
    s_engTexOn = !(getenv("FULLDEX_ENGINE_TEX") && !strcmp(getenv("FULLDEX_ENGINE_TEX"), "0"));
    for (int i = 0; i < 4; i++) s_engTex[0][i] = s_bgTextureId[i];
    for (int i = 0; i < 5; i++) s_engTex[0][4 + i] = s_objTextureId[i];
    s_engTex[0][9] = objWindowTextureId;
    if (s_engTexOn) {
      GLint wasActive = 0, wasTex = 0;
      glGetIntegerv(GL_ACTIVE_TEXTURE, &wasActive); glActiveTexture(GL_TEXTURE0); glGetIntegerv(GL_TEXTURE_BINDING_2D, &wasTex);
      glGenTextures(10, s_engTex[1]);
      for (int i = 0; i < 10; i++) { /* (as libsim makes its own) */
        glBindTexture(GL_TEXTURE_2D, s_engTex[1][i]);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, SIM_NDS_SCREEN_WIDTH, SIM_NDS_SCREEN_HEIGHT * 2, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
      }
      glBindTexture(GL_TEXTURE_2D, (GLuint)wasTex); glActiveTexture((GLenum)wasActive);
    }
  }
  s_engSet = s_engTexOn && isSub ? 1 : 0;
  for (int i = 0; i < 4; i++) s_bgTextureId[i] = s_engTex[s_engSet][i];
  for (int i = 0; i < 5; i++) s_objTextureId[i] = s_engTex[s_engSet][4 + i];
  objWindowTextureId = s_engTex[s_engSet][9];
}
static std::vector<uint32_t> s_sentPic[2][9][2]; static bool s_sentOk[2][9][2] = {}; /* (per texture set) */
static unsigned long s_sentRows = 0, s_sentSkip = 0;
static void FD_TexHalfSend(int key, bool top, const void *srcv) {
  static const bool all = getenv("FULLDEX_SEND_ALL") != nullptr;
  const uint32_t *src = (const uint32_t *)srcv;
  const int base = top ? SIM_NDS_SCREEN_HEIGHT : 0;
  std::vector<uint32_t> &was = s_sentPic[s_engSet][key][top ? 1 : 0];
  int y0 = 0, y1 = 191;
  if (!all && s_sentOk[s_engSet][key][top ? 1 : 0]) {
    while (y0 < 192 && !memcmp(src + y0 * 256, was.data() + y0 * 256, 256 * 4)) y0++;
    if (y0 == 192) { s_sentSkip++; return; }
    while (y1 > y0 && !memcmp(src + y1 * 256, was.data() + y1 * 256, 256 * 4)) y1--;
  }
  glTexSubImage2D(GL_TEXTURE_2D, 0, 0, base + y0, SIM_NDS_SCREEN_WIDTH, y1 - y0 + 1, GL_RGBA, GL_UNSIGNED_BYTE, src + y0 * 256);
  s_sentRows += y1 - y0 + 1;
  if (all) return;
  if (was.size() != 256 * 192) was.assign(256 * 192, 0);
  memcpy(was.data() + y0 * 256, src + y0 * 256, (size_t)(y1 - y0 + 1) * 256 * 4);
  s_sentOk[s_engSet][key][top ? 1 : 0] = true;
}
static void FD_TexSentLost(int key) { s_sentOk[s_engSet][key][0] = s_sentOk[s_engSet][key][1] = false; } /* (written another way: sent whole next time) */

// (Which layers were sent to the graphics chip this frame: the touch screen's are made on the processor every frame for
// the layouts, and sent only when a piece shows that screen.)
static unsigned s_bgSentFrame[2][4] = { { ~0u, ~0u, ~0u, ~0u }, { ~0u, ~0u, ~0u, ~0u } };
static bool FD_BGSent(u8 bgNum, u8 isSub) { return s_bgSentFrame[isSub ? 1 : 0][bgNum & 3] == s_fdFrameNo; }
static void FD_UploadBG(u8 bgNum, u8 isSub) {
  u8 *buf = isSub ? (bgNum == 0 ? bg0stex : bgNum == 1 ? bg1stex : bgNum == 2 ? bg2stex : bg3stex)
                  : (bgNum == 0 ? bg0tex : bgNum == 1 ? bg1tex : bgNum == 2 ? bg2tex : bg3tex);
  const bool top = (s_reg_GX_POWCNT >> 15) ? !isSub : isSub;
  glActiveTexture(GL_TEXTURE0 + s_bgTexUnits[bgNum]);
  glBindTexture(GL_TEXTURE_2D, s_bgTextureId[bgNum]);
  FD_TexHalfSend(bgNum & 3, top, (u32 *)buf + (top ? 192 * 256 : 0));
  s_bgSentFrame[isSub ? 1 : 0][bgNum & 3] = s_fdFrameNo;
}
static void FD_DrawBG(u8 bgNum, u8 bgMode, u8 bg03D, u8 isSub) {
  static const bool fast = !(getenv("FULLDEX_BG_FAST") && !strcmp(getenv("FULLDEX_BG_FAST"), "0"));
  static const bool check = getenv("FULLDEX_BG_CHECK") != nullptr;
  const u32 dispcnt = isSub ? s_reg_GXS_DB_DISPCNT : s_reg_GX_DISPCNT;
  u16 bgcnt;
  switch (bgNum) {
  case 0: bgcnt = isSub ? s_reg_G2S_DB_BG0CNT : s_reg_G2_BG0CNT; break;
  case 1: bgcnt = isSub ? s_reg_G2S_DB_BG1CNT : s_reg_G2_BG1CNT; break;
  case 2: bgcnt = isSub ? s_reg_G2S_DB_BG2CNT : s_reg_G2_BG2CNT; break;
  default: bgcnt = isSub ? s_reg_G2S_DB_BG3CNT : s_reg_G2_BG3CNT; break;
  }
  /* (as G2SIM_DrawBG picks: BG0 text in modes 0-5 unless the main engine's 3D, BG1 in 0-5, BG2 in 0-1, BG3 in 0) */
  const bool text = (bgNum == 0 && bgMode <= 5 && !(bg03D && !isSub)) || (bgNum == 1 && bgMode <= 5) || (bgNum == 2 && bgMode <= 1) ||
                    (bgNum == 3 && bgMode == 0);
  const bool extpal256 = (bgcnt & 0x0080) && (dispcnt & 0x40000000);
  const bool shown = isSub ? s_SIM_DBG_BGSenable[bgNum] : s_SIM_DBG_BGenable[bgNum];
  if (!fast || !text || extpal256 || !shown) { /* (libsim's: made and sent) */
    G2SIM_DrawBG(bgNum, bgMode, bg03D, isSub); s_bgSentFrame[isSub ? 1 : 0][bgNum & 3] = s_fdFrameNo; FD_TexSentLost(bgNum & 3); return;
  }
  u8 *buf = isSub ? (bgNum == 0 ? bg0stex : bgNum == 1 ? bg1stex : bgNum == 2 ? bg2stex : bg3stex)
                  : (bgNum == 0 ? bg0tex : bgNum == 1 ? bg1tex : bgNum == 2 ? bg2tex : bg3tex);
  const bool top = (s_reg_GX_POWCNT >> 15) ? !isSub : isSub;
  u32 *half = (u32 *)buf + (top ? 192 * 256 : 0);
  if (check) { /* (both made from the same layer, every pixel compared; libsim's kept) */
    static std::vector<u32> before(192 * 256), mine(192 * 256);
    static unsigned long layers = 0, differ = 0;
    memcpy(before.data(), half, 192 * 256 * 4);
    FD_TextLines(bgNum, isSub);
    memcpy(mine.data(), half, 192 * 256 * 4);
    memcpy(half, before.data(), 192 * 256 * 4);
    G2SIM_DrawBG(bgNum, bgMode, bg03D, isSub); s_bgSentFrame[isSub ? 1 : 0][bgNum & 3] = s_fdFrameNo; FD_TexSentLost(bgNum & 3);
    for (int k = 0; k < 192 * 256; k++) if (half[k] != mine[k]) differ++;
    if (++layers % 2000 == 0) {
      char line[128]; snprintf(line, sizeof line, "[fdx-scenes] bg check: %lu layers, %lu pixels differ\n", layers, differ);
      fputs(line, stderr); FD_WriteLater("fdx-scenes-times.txt", line);
    }
    return;
  }
  FD_TextLines(bgNum, isSub);
  if (s_fdNoGL) return; /* (made, not sent: FD_UploadBG sends it if a piece needs this screen) */
  FD_UploadBG(bgNum, isSub);
}

// The view of a layout: false when the layouts are off (the caller draws as before).
// (FULLDEX_SCENE_TIMES: a part of a frame over 20 ms written to fdx-scenes-times.txt (sim_main's parts: 0 the game, 1 the
// game waiting for the drawing thread, 2 the 3D sent, 3 the swap), the first 300)
static void FD_SlowPart(int which, Uint64 ns) {
  static const bool on = getenv("FULLDEX_SCENE_TIMES") != nullptr;
  static int n = 0;
  if (!on || ns < 20000000ull || n >= 300 || s_fdFrameNo < 600) return;
  n++;
  static const char *names[4] = { "the game", "waiting for the drawing", "the 3D sent", "the swap" };
  char line[128]; snprintf(line, sizeof line, "[fdx-scenes] slow part near frame %u: %s took %.1f ms\n", s_fdFrameNo, names[which & 3], ns / 1e6);
  FD_WriteLater("fdx-scenes-times.txt", line);
}

// (FULLDEX_SCENE_TIMES: the last frame's parts, for the slow-frame lines: making the screens, picking the scene,
// drawing the pieces, and whether the wide top had to be drawn again)
static double s_lastMake = 0, s_lastPick = 0, s_lastPieces = 0; static int s_lastRedraw = 0;
static std::chrono::steady_clock::time_point s_tvA, s_tvB, s_tvC;
static bool FD_ViewFrameInner(int viewX, int viewY, int viewWidth, int viewHeight, int windowHeight);
static bool FD_ViewFrame(int viewX, int viewY, int viewWidth, int viewHeight, int windowHeight) {
  s_tvA = s_tvB = s_tvC = std::chrono::steady_clock::now(); s_lastRedraw = 0;
  const bool r = FD_ViewFrameInner(viewX, viewY, viewWidth, viewHeight, windowHeight);
  if (r) FD_TouchHintDraw();
  const auto d = std::chrono::steady_clock::now();
  auto ms = [](std::chrono::steady_clock::duration x) { return std::chrono::duration<double, std::milli>(x).count(); };
  s_lastMake = ms(s_tvB - s_tvA); s_lastPick = ms(s_tvC - s_tvB); s_lastPieces = ms(d - s_tvC);
  return r;
}
static bool FD_ViewFrameInner(int viewX, int viewY, int viewWidth, int viewHeight, int windowHeight) {
  using namespace FdR;
  // (FULLDEX_SCENE_TIMES: each frame that came over 25 ms after the one before (a missed vsync) written to
  // fdx-scenes-times.txt with the scene the frame before showed, the first 200 after frame 600)
  static const char *s_lastScene = "";
  {
    static const bool slowLog = getenv("FULLDEX_SCENE_TIMES") != nullptr;
    static std::chrono::steady_clock::time_point last; static bool have = false; static int slowN = 0;
    const auto now = std::chrono::steady_clock::now();
    if (slowLog && have && s_fdFrameNo > 600 && slowN < 200) {
      const double iv = std::chrono::duration<double, std::milli>(now - last).count();
      if (iv > 25) {
        slowN++;
        char line[220]; snprintf(line, sizeof line, "[fdx-scenes] slow frame %u: %.1f ms after the last (scene %s; it took %.1f ms making the screens, %.1f picking, %.1f the pieces%s)\n",
                                 s_fdFrameNo, iv, s_lastScene, s_lastMake, s_lastPick, s_lastPieces, s_lastRedraw ? ", the wide top drawn again" : "");
        FD_WriteLater("fdx-scenes-times.txt", line);
      }
    }
    last = now; have = true;
  }
  if (!g_fdLayoutWide) return false;
  if (!s_fdViewTried) {
    s_fdViewTried = true;
    const char *code = FD_GameCode();
    if (!code) fprintf(stderr, "[fdx-scenes] the game has no FD_GameCode (built without the fixes): layouts off\n");
    else if (!getenv("FULLDEX_NO_SCENES")) {
      // (BATTLE BUTTONS: FullDex's own setting, ssrecomp.cfg beside the save as eidos reads it, or the ini's)
      bool sunMoon = s_fdSunMoon != 0;
      {
        std::string cfg;
        if (const char *c = getenv("FDX_CONFIG")) cfg = c;
        else if (const char *sv = getenv("FULLDEX_SAVE")) {
          cfg = sv; const size_t sl = cfg.find_last_of("/\\");
          cfg = (sl == std::string::npos ? std::string(".") : cfg.substr(0, sl)) + "/ssrecomp.cfg";
        }
        if (FILE *f = cfg.empty() ? nullptr : fopen(cfg.c_str(), "r")) {
          char line[256];
          while (fgets(line, sizeof line, f)) if (!strncmp(line, "battle_buttons=", 15)) sunMoon = !strncmp(line + 15, "sunmoon", 7);
          fclose(f);
        }
      }
      NtrView *v = new NtrView();
      if (v->Init(code, ".", sunMoon) && FdR::Init()) s_fdView = v; else delete v;
      if (s_fdView && sunMoon) FdR::SmWordsMake();
      if (s_fdView) { /* (the Running Shoes label's key: Y on a pad, else the keyboard's key for Y) */
        std::string k = SDL_NumJoysticks() > 0 ? "Y" : SDL_GetKeyName((SDL_Keycode)s_SIM_config.padSettings.yKey);
        for (char &c : k) c = (char)toupper((unsigned char)c);
        if (k.empty() || k.size() > 10) k = "Y";
        s_fdView->shoesKey = k;
      }
    }
  }
  if (!s_fdView) return false;
  // (FULLDEX_SCENE_BISECT=1, for timing on a device: every 600 frames the next way of making the screens, and the frame
  // rate of each written to fdx-scenes-times.txt. 0 all, 1 no touch screen, 2 no 3D alone, 3 not put together, 4 the
  // wide top alone, 5 the layouts off (as before them), 6 the touch screen and the 3D drawn before the wide top)
  static const bool bisect = getenv("FULLDEX_SCENE_BISECT") != nullptr;
  static int bPhase = 0; static unsigned bN = 0;
  static std::chrono::steady_clock::time_point bT0 = std::chrono::steady_clock::now();
  if (bisect && ++bN == 600) {
    const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - bT0).count();
    char line[96]; snprintf(line, sizeof line, "[fdx-scenes] bisect way %d: %.1f fps\n", bPhase, 600 / s);
    fputs(line, stderr); FD_WriteLater("fdx-scenes-times.txt", line);
    bPhase = (bPhase + 1) % 7; bN = 0; bT0 = std::chrono::steady_clock::now();
  }
  const bool bNoTouch = bisect && (bPhase == 1 || bPhase == 4), bNo3d = bisect && (bPhase == 2 || bPhase == 4);
  // (bFirst: the touch screen and the 3D alone drawn before the wide top. Both screens' layers share textures (a half
  // each): sending the touch screen's after the big wide top was queued made the Switch's driver wait for that draw.
  // Measured on the Switch with the 3D read a frame later it was slower (35.5 fps against 40.5), so the wide top
  // comes first unless FULLDEX_SCENE_ORDER=1; bisect way 0 is that order too.)
  static const bool wideFirst = !(getenv("FULLDEX_SCENE_ORDER") && !strcmp(getenv("FULLDEX_SCENE_ORDER"), "1")); /* (Switch 11 Dec: 40.5 fps wide first, 35.5 touch first) */
  const bool bNoCompose = bisect && (bPhase == 3 || bPhase == 4), bFirst = bisect ? bPhase == 6 : !wideFirst;
  if (bisect && bPhase == 5) { AsyncJoin(); s_fdViewOn = 0; return false; }
  NtrView &V = *s_fdView;
  const float W = (float)FD_W3D;
  s_fdWinH = windowHeight;
  g_fdShowBottom = 0; /* (the layout says which screen shows) */
  s_fdViewRect[0] = viewX; s_fdViewRect[1] = windowHeight - viewY - viewHeight; s_fdViewRect[2] = viewWidth; s_fdViewRect[3] = viewHeight;

  const auto tStart = std::chrono::steady_clock::now();
  // Both screens for the layouts as the emulator has them: each engine's layers drawn once this frame by DrawEngine
  // (the wide top for the view, the touch screen at 256x192 for its pieces), then each screen and its per-pixel layers
  // put together on the processor (FD_Compose). The 3D alone is drawn small and read back into a ring of pixel buffers,
  // the one from two frames ago mapped, so neither the game nor the graphics chip waits for the other.
  ReadModeInit();
  if (rmCycle && ++rmN == 600) {
    const double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - rmT0).count();
    char line[160]; snprintf(line, sizeof line, "[fdx-scenes] 3D read %d: %.1f fps, read %.2f ms a frame, %u not ready\n", readMode, 600 / sec, rmRead / 600, rmSkip);
    fputs(line, stderr); FD_WriteLater("fdx-scenes-times.txt", line);
    readMode = (readMode + 1) % 5; if (readMode == 4 && !TfInit()) readMode = 0;
    rmN = 0; rmSkip = 0; rmRead = 0; rmT0 = std::chrono::steady_clock::now();
  }
  AsyncJoin();
  if (!s_readEarly) Read3dLast(); /* (when the frame's start had no hook: read here) */
  s_readEarly = false;
  Make(s_small[1], 256, 192, false);
  tMark(-1);
  Make(s_wide, viewWidth, viewHeight, true);
  // (The wide top drawn once a frame at the view's size: without the layers last frame's scene left out of it (the X
  // menu's widened top without the save's strip), so that scene does not draw the whole wide top a second time, which
  // made the Switch's graphics chip miss every other frame (45 fps). A scene that wants other layers draws them again
  // (the frame a scene changes). FULLDEX_WIDE_PREDICT=0, the compose check or a bisect: the whole wide top, as before.)
  static uint8_t s_wideDropPred = 0;
  static const bool widePredOn = !(getenv("FULLDEX_WIDE_PREDICT") && !strcmp(getenv("FULLDEX_WIDE_PREDICT"), "0")) && !getenv("FULLDEX_COMPOSE_CHECK");
  const uint8_t wd = widePredOn && !bisect ? s_wideDropPred : 0;
  if (bFirst) FD_DrawScreenTo(s_small[1], 1, 3, 0);
  if (!bFirst) FD_DrawScreenTo(s_wide, 0, 1, wd);
  if (s_fdTimes) glFinish(); tMark(0);
  // (The touch screen made on the processor only, for the layouts and putting together: sent and drawn below when a
  // piece shows it. FULLDEX_TOUCH_LAZY=0, the compose check or a bisect: drawn here as before.)
  static const bool touchLazyOn = !(getenv("FULLDEX_TOUCH_LAZY") && !strcmp(getenv("FULLDEX_TOUCH_LAZY"), "0")) && !getenv("FULLDEX_COMPOSE_CHECK");
  bool touchPending = false;
  if (!bNoTouch && !bFirst) {
    if (touchLazyOn && !bisect) {
      glUseProgram(g2shaderProgramID);
      const auto e0 = std::chrono::steady_clock::now();
      const int mainTop = (int)(s_reg_GX_POWCNT >> 15) ? 1 : 0;
      s_fdNoGL = 1; DrawEngine(mainTop ? TRUE : FALSE); s_fdNoGL = 0;
      FdR::s_tDraw[1] += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - e0).count();
      touchPending = true;
    } else FD_DrawScreenTo(s_small[1], 1, 3, 0);
  }
  if (s_fdTimes) glFinish(); tMark(1);
  // (The 3D is the main engine's, on whichever screen the game shows that engine: the touch screen when it swaps them,
  // as Platinum's title screen does with Giratina. No 3D there: no 3D alone to draw or read back.)
  const int screen3d = (s_reg_GX_POWCNT >> 15) ? 0 : 1;
  const bool top3d = ((s_reg_GX_DISPCNT >> 3) & 1) && ((s_reg_GX_DISPCNT >> 8) & 1);
  if (!bNo3d && top3d && readMode == 4) { /* (drawn now, copied by the chip into a buffer read once it is done) */
    Make(s_small3d, 256, 192, false);
    FD_DrawScreenTo(s_small3d, screen3d, screen3d ? 3 : 2, 0x80 | LAYER_BG1 | LAYER_BG2 | LAYER_BG3 | LAYER_OBJ | LAYER_BACKDROP);
    TfCapture(s_small3d.tex);
  }
  if (!bNo3d && top3d && (readMode == 1 || readMode == 2)) { /* (drawn now, read at the start of the next frame) */
    Make(s_small3dAB[s_ab], 256, 192, false);
    FD_DrawScreenTo(s_small3dAB[s_ab], screen3d, screen3d ? 3 : 2, 0x80 | LAYER_BG1 | LAYER_BG2 | LAYER_BG3 | LAYER_OBJ | LAYER_BACKDROP);
    if (s_fence3d[s_ab]) glDeleteSync(s_fence3d[s_ab]);
    s_fence3d[s_ab] = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    s_abHave[s_ab] = true; s_ab ^= 1;
  } else if (readMode == 1 || readMode == 2) s_abHave[0] = s_abHave[1] = false;
  if (readMode != 0) s_pbo3dN = 0;
  if (readMode == 3) s_px3dFresh = false;
  if (!bNo3d && top3d && readMode == 0) {
    EnsurePbo3d();
    Make(s_small3d, 256, 192, false);
    FD_DrawScreenTo(s_small3d, screen3d, screen3d ? 3 : 2, 0x80 | LAYER_BG1 | LAYER_BG2 | LAYER_BG3 | LAYER_OBJ | LAYER_BACKDROP);
    glBindFramebuffer(GL_FRAMEBUFFER, s_small3d.fbo);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, s_pbo3d[s_pbo3dAt]);
    { const auto r0 = std::chrono::steady_clock::now();
      glReadPixels(0, 0, 256, 192, GL_RGBA, GL_UNSIGNED_BYTE, 0);
      const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - r0).count();
      s_tDraw[2] += ms; rmRead += ms; }
    s_pbo3dAt = (s_pbo3dAt + 1) % 3;
    if (s_pbo3dN < 3) s_pbo3dN++;
  }
  if (s_fdTimes) glFinish(); tMark(2);
  if (bFirst) FD_DrawScreenTo(s_wide, 0, 1, wd);
  if (s_pbo3dN == 3 && !bNo3d && top3d) { /* (the oldest of the three: written two frames ago) */
    glBindBuffer(GL_PIXEL_PACK_BUFFER, s_pbo3d[s_pbo3dAt]);
    if (const uint32_t *p = (const uint32_t *)glMapBufferRange(GL_PIXEL_PACK_BUFFER, 0, 256 * 192 * 4, GL_MAP_READ_BIT)) {
      for (int y = 0; y < 192; y++) memcpy(&s_px3d[y * 256], p + (191 - y) * 256, 256 * 4);
      glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
    }
  }
  if (readMode == 0) glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  tMark(3);
  const bool have3d = readMode == 0 ? s_pbo3dN == 3 : (readMode != 3 && s_px3dFresh);
  static const bool asyncOn = getenv("FULLDEX_COMPOSE_ASYNC") && !strcmp(getenv("FULLDEX_COMPOSE_ASYNC"), "1") && !getenv("FULLDEX_COMPOSE_CHECK");
  if (!bNoCompose) {
    const uint32_t *p3[2] = { have3d && screen3d == 0 ? s_px3d.data() : nullptr, have3d && screen3d == 1 ? s_px3d.data() : nullptr };
    if (CwReady() && asyncOn && s_havePx) {
      for (int i = 0; i < 2; i++) {
        if (s_pxNext[i].size() != 256 * 192) { s_pxNext[i].assign(256 * 192, 0); s_flNext[i].assign(256 * 192, 0x01); }
        CwStart(i, i, s_pxNext[i].data(), s_flNext[i].data(), p3[i]);
      }
      s_asyncPending = true;
    } else if (CwReady()) {
      // (the screens in strips on this thread and the two workers (RunJobs). FULLDEX_COMPOSE_SPLIT=0: the touch screen
      // on a worker and the top here, as before.)
      static const bool split = !(getenv("FULLDEX_COMPOSE_SPLIT") && !strcmp(getenv("FULLDEX_COMPOSE_SPLIT"), "0"));
      if (split) {
        for (int i = 0; i < 2; i++) { s_jobOut[i] = s_px[i].data(); s_jobFl[i] = s_fl[i].data(); s_jobP3[i] = p3[i]; }
        SDL_AtomicSet(&s_jobNext, 0);
        CwStartJobs(0); CwStartJobs(1);
        RunJobs(0);
        CwWait(0); CwWait(1);
      } else {
        CwStart(1, 1, s_px[1].data(), s_fl[1].data(), p3[1], 0, 192, 1);
        FD_Compose(0, s_px[0].data(), s_fl[0].data(), p3[0], 0, 192, 0);
        CwWait(1);
      }
      s_havePx = true;
    } else { for (int s = 0; s < 2; s++) FD_Compose(s, s_px[s].data(), s_fl[s].data(), p3[s]); s_havePx = true; }
  }
  { /* (FULLDEX_COMPOSE_CHECK=1: each screen also read back from the graphics chip, waiting for it, and the pixels where the
     two differ counted, the 3D's aside: the processor's picture held against the graphics chip's) */
    static const bool check = getenv("FULLDEX_COMPOSE_CHECK") != nullptr;
    static long diff[2], seen = 0;
    if (check) {
      Make(s_small[0], 256, 192, false);
      const float x0 = (W - 256) / 2 / W * viewWidth, x1 = x0 + 256 / W * viewWidth;
      glBindFramebuffer(GL_READ_FRAMEBUFFER, s_wide.fbo); glBindFramebuffer(GL_DRAW_FRAMEBUFFER, s_small[0].fbo);
      glBlitFramebuffer((GLint)(x0 + 0.5f), 0, (GLint)(x1 + 0.5f), viewHeight, 0, 0, 256, 192, GL_COLOR_BUFFER_BIT, GL_NEAREST);
      static std::vector<uint8_t> rb(256 * 192 * 4);
      for (int sc = 0; sc < 2; sc++) {
        glBindFramebuffer(GL_FRAMEBUFFER, s_small[sc].fbo);
        glReadPixels(0, 0, 256, 192, GL_RGBA, GL_UNSIGNED_BYTE, rb.data());
        long here = 0;
        for (int y = 0; y < 192; y++)
          for (int x = 0; x < 256; x++) {
            const uint8_t *q = &rb[((191 - y) * 256 + x) * 4];
            const uint32_t g = (uint32_t)q[0] << 16 | (uint32_t)q[1] << 8 | q[2], c = s_px[sc][y * 256 + x];
            if (s_fl[sc][y * 256 + x] == LAYER_3D) continue;
            int d = 0; for (int k = 0; k < 24; k += 8) d = std::max(d, std::abs((int)((g >> k) & 255) - (int)((c >> k) & 255)));
            if (d > 8) { diff[sc]++; here++; }
          }
        // (FULLDEX_COMPOSE_DUMP=1: the first 4 frames with over 500 pixels differing, both pictures as cmp-<frame>-<screen>-{cpu,gpu}.ppm)
        static const bool dump = getenv("FULLDEX_COMPOSE_DUMP") != nullptr;
        static int dumped = 0;
        if (dump && here > 500 && dumped < 4) {
          dumped++;
          for (int w = 0; w < 2; w++) {
            char fn[64]; snprintf(fn, sizeof fn, "cmp-%05u-%d-%s.ppm", s_fdFrameNo, sc, w ? "gpu" : "cpu");
            if (FILE *f = fopen(fn, "wb")) {
              fprintf(f, "P6 256 192 255\n");
              for (int y = 0; y < 192; y++)
                for (int x = 0; x < 256; x++) {
                  const uint8_t *q = &rb[((191 - y) * 256 + x) * 4];
                  const uint32_t c = s_px[sc][y * 256 + x];
                  const unsigned char rgb[3] = { w ? q[0] : (unsigned char)(c >> 16), w ? q[1] : (unsigned char)(c >> 8), w ? q[2] : (unsigned char)c };
                  fwrite(rgb, 1, 3, f);
                }
              fclose(f);
            }
          }
          const u32 dc = sc == 1 ? ((s_reg_GX_POWCNT >> 15) ? s_reg_GXS_DB_DISPCNT : s_reg_GX_DISPCNT) : 0;
          fprintf(stderr, "[fdx-scenes] frame %u: screen %d differs in %ld pixels (dispcnt %08x bldcnt %04x/%04x mb %08x/%08x)\n", s_fdFrameNo, sc, here,
                  (unsigned)dc, s_reg_G2_BLDCNT, s_reg_G2S_DB_BLDCNT, (unsigned)s_reg_GX_MASTER_BRIGHT, (unsigned)s_reg_GXS_DB_MASTER_BRIGHT);
        }
      }
      glBindFramebuffer(GL_FRAMEBUFFER, 0);
      if (++seen == 60) {
        char line[160]; snprintf(line, sizeof line, "[fdx-scenes] put together vs drawn: top %ld, touch %ld pixels differ a frame\n", diff[0] / seen, diff[1] / seen);
        fputs(line, stderr); FD_WriteLater("fdx-scenes-times.txt", line);
        diff[0] = diff[1] = 0; seen = 0;
      }
    }
  }
  tMark(4);
  if (s_fdSceneTimes) tAllAdd(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - tStart).count());
  ScreenImage screens[2] = {};
  for (int s = 0; s < 2; s++) { screens[s].pixels = s_px[s].data(); screens[s].flags = s_fl[s].data(); }
  {
    const u32 mb = s_reg_GX_POWCNT >> 15 ? s_reg_GX_MASTER_BRIGHT : s_reg_GXS_DB_MASTER_BRIGHT;
    V.topFaded = ((mb >> 14) & 3) && (mb & 0x1F) >= 16;
  }
  const bool times = s_fdSceneTimes; /* (the layouts' cost, every 120 frames) */
  static double tPick = 0, tAll = 0; static int tN = 0;
  const auto t0 = std::chrono::steady_clock::now();
  s_tvB = std::chrono::steady_clock::now();
  const Scene &sc = V.Frame(W, screens, (s_reg_GX_POWCNT >> 15) != 0, s_fdUserBottom != 0);
  s_tvC = std::chrono::steady_clock::now();
  s_lastScene = sc.name;
  { // (a screen played only by touch: the simulator's stick touch cursor on, as the emulator's comes on there)
    // (the player's own setting kept: a value other than the one written here is theirs, changed in the menus)
    static int user = -1, wrote = -1;
    if (user < 0 || (s_SIM_config.useTouchCursor ? 1 : 0) != wrote) user = s_SIM_config.useTouchCursor ? 1 : 0;
    wrote = (user || V.touchOnlyNow) ? 1 : 0;
    s_SIM_config.useTouchCursor = wrote;
    static bool wasOnly = false; /* (the hint, as such a screen comes up) */
    if (V.touchOnlyNow && !wasOnly) {
      const bool want = FD_TouchHintWanted();
      if (want) s_hintUntil = s_fdFrameNo + 300;
      fprintf(stderr, "[fdx-scenes] frame %u: a screen played only by touch, the hint %s\n", s_fdFrameNo, want ? "shown" : "not wanted here");
    }
    wasOnly = V.touchOnlyNow;
    static const unsigned testAt = getenv("FULLDEX_TOUCH_HINT_AT") ? (unsigned)atoi(getenv("FULLDEX_TOUCH_HINT_AT")) : 0; /* (for the tests: the hint at that frame) */
    if (testAt && s_fdFrameNo == testAt) s_hintUntil = s_fdFrameNo + 300;
  }
  if (times) tPick += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
  { // (FULLDEX_SCENE_REF=1 with FULLDEX_SHOT: at those frames the emulator's own compositor (merged.h) draws the same
    // layout from the same two screens, ref-<frame>.ppm, to hold the picture drawn here against)
    static unsigned n = 0;
    n++;
    static const char *ref = getenv("FULLDEX_SCENE_REF"), *shots = getenv("FULLDEX_SHOT");
    char key[24]; snprintf(key, sizeof key, ",%u,", n);
    if (ref && shots && strstr((std::string(",") + shots + ",").c_str(), key) && s_havePx) {
      std::vector<uint32_t> out;
      ScreenImage all[NtrView::kShoes + 1] = {};
      all[0] = screens[0]; all[1] = screens[1];
      for (int k = 2; k <= SmButtons::kScreen; k++) all[k].pixels = s_smPx.data();
      all[2].pixels = g_dexCover[0]; all[3].pixels = g_dexCover[1]; all[4].pixels = g_dexPages[0]; all[5].pixels = g_dexPages[1];
      all[NtrView::kShoes].pixels = V.shoesPic.data();
      MergedCompose(sc, all, viewWidth, viewHeight, out);
      char fn[64]; snprintf(fn, sizeof fn, "ref-%05u.ppm", n);
      if (FILE *f = fopen(fn, "wb")) {
        fprintf(f, "P6 %d %d 255\n", viewWidth, viewHeight);
        for (uint32_t c : out) { unsigned char rgb[3] = { (unsigned char)(c >> 16), (unsigned char)(c >> 8), (unsigned char)c }; fwrite(rgb, 1, 3, f); }
        fclose(f);
      }
      fprintf(stderr, "[fdx-scenes] frame %u: %s, the emulator's picture in %s\n", n, sc.name, fn);
    }
  }

  if (times && ++tN == 120) {
    char line[600];
    snprintf(line, sizeof line, "[fdx-scenes] layout %.2f ms, screens read %.2f ms a frame (top %.2f, touch %.2f, 3D %.2f, 3D read %.2f, put together %.2f)\n", tPick / tN, s_tAll / tN,
      s_tPart[0] / tN, s_tPart[1] / tN, s_tPart[2] / tN, s_tPart[3] / tN, s_tPart[4] / tN);
    snprintf(line + strlen(line) - 1, sizeof line - strlen(line) + 1, "; targets %.2f, engines %.2f, 3D readPixels %.2f\n", s_tDraw[0] / tN, s_tDraw[1] / tN, s_tDraw[2] / tN);
    snprintf(line + strlen(line) - 1, sizeof line - strlen(line) + 1, "; DrawEngine: sprites %.2f, backgrounds %.2f, sprites sent %.2f, rest %.2f, draw %.2f\n",
             s_fdDE[0] / tN, s_fdDE[1] / tN, s_fdDE[2] / tN, s_fdDE[3] / tN, s_fdDE[4] / tN);
    for (double &d : s_fdDE) d = 0;
    s_tDraw[0] = s_tDraw[1] = s_tDraw[2] = 0;
    fputs(line, stderr);
    FD_WriteLater("fdx-scenes-times.txt", line); /* (the Switch keeps no stderr) */
    for (double &d : s_tPart) d = 0;
    tPick = tAll = 0; s_tAll = 0; tN = 0;
  }
  // The top screen alone over the widened world (the overworld, a battle): drawn as before. (Otherwise the top
  // screen alone is the DS's picture at full height with bars beside it, as the emulator shows it.)
  const bool whole0 = !sc.items.empty() && sc.items[0].screen == 0 && sc.items[0].sx == 0 && sc.items[0].sw == 256 &&
                      sc.items[0].sy == 0 && sc.items[0].sh == 192 && sc.items[0].dx == 0 && sc.items[0].dy == 0 &&
                      sc.items[0].scale == 1.0f && (sc.wide || sc.edgeFill);
  const bool topOnly = sc.items.size() == 1 && whole0 && !sc.weatherObj && !sc.weatherBg && !sc.items[0].holeCount;
  s_fdViewOn = !topOnly;
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  glViewport(viewX, viewY, viewWidth, viewHeight);
  if (topOnly) { /* (the widened top as drawn above, as the simulator drew it before) */
    if (wd) { FD_DrawScreenTo(s_wide, 0, 1, 0); s_lastRedraw = 1; } /* (drawn without some layers for last frame's scene: all of them now) */
    s_wideDropPred = 0;
    glBindFramebuffer(GL_READ_FRAMEBUFFER, s_wide.fbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    glBlitFramebuffer(0, 0, viewWidth, viewHeight, viewX, viewY, viewX + viewWidth, viewY + viewHeight, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glUseProgram(g2shaderProgramID);
    return true;
  }

  // The pictures the pieces come from: the wide top, each screen without the layers a piece leaves out.
  bool wantWide = false;
  s_varCount[0] = s_varCount[1] = 0;
  auto touchPic = [&]() -> Target * { /* (the touch screen as drawn: sent and drawn the first time a piece needs it) */
    if (touchPending) { FD_DrawScreenTo(s_small[1], 1, 3, 0); touchPending = false; }
    return &s_small[1];
  };
  auto variant = [&](int s, uint8_t drop) -> Target * {
    for (int i = 0; i < s_varCount[s]; i++) if (s_varDrop[s][i] == drop) return &s_var[s][i];
    if (s_varCount[s] >= 4) return s ? touchPic() : &s_small[s];
    const int i = s_varCount[s]++;
    s_varDrop[s][i] = drop;
    Make(s_var[s][i], 256, 192, false);
    FD_DrawScreenTo(s_var[s][i], s, s ? 3 : 2, drop);
    return &s_var[s][i];
  };
  for (const Element &el : sc.items) if (el.screen == 0 && !el.drop) wantWide = true;
  (void)wantWide; /* (s_wide: drawn above) */
  // (a hole in the first piece shows the world through it: the top screen's 3D alone, under it)
  const bool world = wantWide && !sc.items.empty() && sc.items[0].screen == 0 && sc.items[0].holeCount > 0;
  int worldBox[4] = { 0, 0, 0, 0 }; /* (the holes' box in the view's pixels, y up: 0 wide when not cut) */
  if (world) {
    Make(s_wide3d, viewWidth, viewHeight, true);
    // (Only the holes of the first piece show it, the rest of it under that piece: drawn there alone (a scissor round
    // them, 2 pixels more each way), not over the whole view a second time a frame, which the Switch's graphics chip
    // could not keep up with (Platinum's X menu at 43 fps). FULLDEX_HOLE_SCISSOR=0: all of it, as before.)
    static const bool holeScissor = !(getenv("FULLDEX_HOLE_SCISSOR") && !strcmp(getenv("FULLDEX_HOLE_SCISSOR"), "0"));
    const Element &e0 = sc.items[0];
    const float hk = (float)viewWidth / W, hl = 128 - W / 2, hv = (float)viewHeight / 192.0f;
    float bx0 = 1e9f, by0 = 1e9f, bx1 = -1e9f, by1 = -1e9f;
    for (int h = 0; h < std::min(e0.holeCount, 2); h++) {
      bx0 = std::min(bx0, (e0.holes[h][0] - hl) * hk); bx1 = std::max(bx1, (e0.holes[h][2] - hl) * hk);
      by0 = std::min(by0, viewHeight - e0.holes[h][3] * hv); by1 = std::max(by1, viewHeight - e0.holes[h][1] * hv);
    }
    const int sx0 = std::max(0, (int)std::floor(bx0) - 2), sy0 = std::max(0, (int)std::floor(by0) - 2);
    const int sx1 = std::min(viewWidth, (int)std::ceil(bx1) + 2), sy1 = std::min(viewHeight, (int)std::ceil(by1) + 2);
    const bool cut = holeScissor && sx1 > sx0 && sy1 > sy0;
    if (cut) { worldBox[0] = sx0; worldBox[1] = sy0; worldBox[2] = sx1 - sx0; worldBox[3] = sy1 - sy0; }
    if (cut) { glEnable(GL_SCISSOR_TEST); glScissor(sx0, sy0, sx1 - sx0, sy1 - sy0); }
    FD_DrawScreenTo(s_wide3d, 0, 1, LAYER_BG1 | LAYER_BG2 | LAYER_BG3 | LAYER_OBJ | LAYER_BACKDROP);
    if (cut) glDisable(GL_SCISSOR_TEST);
  }
  std::vector<Target *> src(sc.items.size(), nullptr);
  // (the whole wide top for a piece that wants it: s_wide if it was drawn whole, else drawn whole once, into s_wide when
  // the first piece did not take s_wide as it is, otherwise into s_wideVar)
  bool wideWhole = wd == 0, item0Wide = false; uint8_t wideDropNow = 0; Target *wholeT = nullptr;
  auto wholeWide = [&]() -> Target * {
    if (wideWhole) return &s_wide;
    if (!wholeT) {
      if (item0Wide) { Make(s_wideVar, viewWidth, viewHeight, true); FD_DrawScreenTo(s_wideVar, 0, 1, 0); wholeT = &s_wideVar; }
      else { FD_DrawScreenTo(s_wide, 0, 1, 0); wideWhole = true; wholeT = &s_wide; }
      s_lastRedraw = 1;
    }
    return wholeT;
  };
  for (size_t i = 0; i < sc.items.size(); i++) {
    const Element &el = sc.items[i];
    if (el.screen == SmButtons::kScreen) { src[i] = s_sm.tex ? &s_sm : nullptr; continue; }
    if (el.screen >= 2 && el.screen <= 5) {
      const int k = el.screen - 2;
      static uint64_t hashMade[4] = {};
      static bool hashValid[4] = {};
      const uint32_t *p = k < 2 ? g_dexCover[k] : g_dexPages[k - 2];
      uint64_t h = 0x9E3779B97F4A7C15ull;
      for (int idx = 0; idx < 256 * 192; idx += 2) {
        const uint64_t w64 = (uint64_t)p[idx] | ((uint64_t)p[idx + 1] << 32);
        h ^= w64 + 0x9E3779B97F4A7C15ull + (h << 6) + (h >> 2);
      }
      if (!s_extra[k].tex || !hashValid[k] || hashMade[k] != h) {
        hashMade[k] = h;
        hashValid[k] = true;
        static std::vector<uint32_t> up(256 * 192);
        for (int y = 0; y < 192; y++)
          for (int x = 0; x < 256; x++) {
            const uint32_t c = p[y * 256 + x];
            up[(191 - y) * 256 + x] = 0xFF000000u | (c & 0xFF) << 16 | (c & 0xFF00) | (c >> 16 & 0xFF);
          }
        Make(s_extra[k], 256, 192, false);
        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, s_extra[k].tex);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 256, 192, GL_RGBA, GL_UNSIGNED_BYTE, up.data());
      }
      src[i] = &s_extra[k];
      continue;
    }
    if (el.screen == NtrView::kShoes) {
      if (s_shoesMade != V.shoesPicSerial || !s_shoes.tex) {
        s_shoesMade = V.shoesPicSerial;
        static std::vector<uint32_t> up(256 * 192);
        for (int y = 0; y < 192; y++)
          for (int x = 0; x < 256; x++) {
            const uint32_t c = V.shoesPic[y * 256 + x];
            up[(191 - y) * 256 + x] = 0xFF000000u | (c & 0xFF) << 16 | (c & 0xFF00) | (c >> 16 & 0xFF);
          }
        Make(s_shoes, 256, 192, false);
        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, s_shoes.tex);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 256, 192, GL_RGBA, GL_UNSIGNED_BYTE, up.data());
      }
      src[i] = &s_shoes;
      continue;
    }
    if (el.screen < 0 || el.screen > 1) continue;
    const uint8_t drop = el.drop & (LAYER_BG0 | LAYER_BG1 | LAYER_BG2 | LAYER_BG3 | LAYER_OBJ | LAYER_BACKDROP | LAYER_3D);
    if (i == 0 && whole0 && drop) { /* (the widened top without some layers: the save's strip, as in the X menu) */
      wideDropNow = drop;
      if (drop == wd) { src[i] = &s_wide; item0Wide = true; continue; } /* (drawn so above) */
      Make(s_wideVar, viewWidth, viewHeight, true); FD_DrawScreenTo(s_wideVar, 0, 1, drop); src[i] = &s_wideVar; s_lastRedraw = 1; continue;
    }
    src[i] = drop ? variant(el.screen, drop) : el.screen == 0 ? wholeWide() : touchPic();
  }
  s_wideDropPred = wideDropNow;

  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  glViewport(viewX, viewY, viewWidth, viewHeight);
  {
    const uint32_t bg = sc.bgScreen >= 0 && s_havePx ? s_px[sc.bgScreen & 1][(sc.bgY & 191) * 256 + (sc.bgX & 255)] : sc.bgColor;
    glClearColor(((bg >> 16) & 0xFF) / 255.0f, ((bg >> 8) & 0xFF) / 255.0f, (bg & 0xFF) / 255.0f, 1);
    glEnable(GL_SCISSOR_TEST);
    glScissor(viewX, viewY, viewWidth, viewHeight);
    glClear(GL_COLOR_BUFFER_BIT);
    glDisable(GL_SCISSOR_TEST);
  }
  glUseProgram(s_prog);
  glUniform1i(u_tex, 0);
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  const float unit = viewHeight / 192.0f, left = 128 - W / 2;
  // a base-pixel rectangle in the window (x, y down from the view's top)
  auto wx = [&](float bx) { return viewX + (bx - left) * unit; };
  const float wTop = (float)(windowHeight - viewY - viewHeight); /* the view's top in window pixels, y down */
  auto wy = [&](float by) { return wTop + by * unit; };
  glUniform1i(u_holeN, 0);
  glUniform2f(u_cut, 1e9f, -1e9f);
  if (world) {
    glUniform1i(u_mode, 0); glUniform1f(u_alpha, 1); glUniform1i(u_keyN, 0); glUniform1f(u_keyTol, 0); glUniform1f(u_keyGrey, 0); glUniform1f(u_keyRing, 0);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, s_wide3d.tex);
    /* (only the holes' box of it shows: the first piece covers the rest) */
    if (worldBox[2] > 0) { glEnable(GL_SCISSOR_TEST); glScissor(viewX + worldBox[0], viewY + worldBox[1], worldBox[2], worldBox[3]); }
    Quad(wx(left), wy(0), W * unit, 192 * unit, 0, 1, 1, 0, (float)viewX, (float)viewY, (float)viewWidth, (float)viewHeight);
    if (worldBox[2] > 0) glDisable(GL_SCISSOR_TEST);
  }
  // (A screen alone at full height: the bars beside it in colours from its edges, MergedNarrowBars.)
  if (sc.softBars && s_havePx && !whole0) {
    static uint32_t bars[192 * 2];
    uint32_t l[192], r[192];
    MergedNarrowBars(screens[sc.items.empty() || sc.items[0].screen != 1 ? 0 : 1], l, r);
    for (int y = 0; y < 192; y++)
      for (int sd = 0; sd < 2; sd++) {
        const uint32_t c = sd ? r[y] : l[y];
        bars[(191 - y) * 2 + sd] = 0xFF000000u | (c & 0xFF) << 16 | (c & 0xFF00) | (c >> 16 & 0xFF);
      }
    Make(s_bars, 2, 192, false);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, s_bars.tex);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 2, 192, GL_RGBA, GL_UNSIGNED_BYTE, bars);
    glUniform1i(u_mode, 0); glUniform1f(u_alpha, 1); glUniform1i(u_keyN, 0); glUniform1f(u_keyTol, 0); glUniform1f(u_keyGrey, 0); glUniform1f(u_keyRing, 0);
    Quad(wx(left), wy(0), (0 - left) * unit, 192 * unit, 0.25f, 1, 0.25f, 0, (float)viewX, (float)viewY, (float)viewWidth, (float)viewHeight);
    Quad(wx(256), wy(0), (left + W - 256) * unit, 192 * unit, 0.75f, 1, 0.75f, 0, (float)viewX, (float)viewY, (float)viewWidth, (float)viewHeight);
  }
  for (size_t i = 0; i < sc.items.size(); i++) {
    const Element &el = sc.items[i];
    if (i == 1 && whole0 && (sc.weatherObj || sc.weatherBg)) FD_ViewWeather(sc, wx, wy, unit);
    if (el.screen > 5 && el.screen != SmButtons::kScreen && el.screen != NtrView::kShoes) continue;
    const float w = el.sw * el.scale * el.stretchX, h = el.sh * el.scale;
    const float x = wx(el.dx), y = wy(el.dy), pw = w * unit, ph = h * unit;
    const float a = el.alpha / 255.0f;
    const float gy = windowHeight - (y + ph); /* (gl_FragCoord: y up) */
    if (el.border && el.screen >= -1) {
      const float bw = (el.borderWidth ? el.borderWidth : 6) / 8.0f * unit, r = el.borderRadius * unit;
      glUniform1i(u_mode, 2);
      glUniform3f(u_col, ((el.borderColor >> 16) & 0xFF) / 255.0f, ((el.borderColor >> 8) & 0xFF) / 255.0f, (el.borderColor & 0xFF) / 255.0f);
      glUniform1f(u_alpha, a);
      glUniform4f(u_size, x, gy, pw, ph);
      glUniform1f(u_radius, r);
      glUniform2f(u_cut, bw, 0);
      Quad(x - bw - 1, y - bw - 1, pw + 2 * bw + 2, ph + 2 * bw + 2, 0, 0, 0, 0, (float)viewX, (float)viewY, (float)viewWidth, (float)viewHeight);
    }
    if (el.screen < 0) {
      if (el.alpha == 0) continue;
      const uint32_t c = el.keys[0];
      glUniform1i(u_mode, 1);
      glUniform3f(u_col, ((c >> 16) & 0xFF) / 255.0f, ((c >> 8) & 0xFF) / 255.0f, (c & 0xFF) / 255.0f);
      glUniform1f(u_alpha, a);
      glUniform4f(u_size, x, gy, pw, ph);
      glUniform1f(u_radius, el.borderRadius * unit);
      Quad(x, y, pw, ph, 0, 0, 0, 0, (float)viewX, (float)viewY, (float)viewWidth, (float)viewHeight);
      continue;
    }
    if (el.alpha == 0 || !src[i]) continue; /* (a touch area laid over a button, not drawn) */
    const Target &t = *src[i];
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, t.tex);
    float s0, s1, t0, t1, qx = x, qw = pw;
    if (&t == &s_wide || &t == &s_wideVar) {
      // (the wide picture spans the view: base x left..left+W, y 0..192; the first piece of a layout over the top
      // screen at its place shows the whole width)
      const bool whole = i == 0 && whole0;
      float sx0 = el.sx - left, sx1 = el.sx + el.sw - left;
      if (whole) { sx0 = 0; sx1 = W; qx = wx(left); qw = W * unit; }
      s0 = sx0 / W; s1 = sx1 / W;
      t0 = 1 - el.sy / 192.0f; t1 = 1 - (el.sy + el.sh) / 192.0f;
    } else {
      s0 = el.sx / 256.0f; s1 = (el.sx + el.sw) / 256.0f;
      t0 = 1 - el.sy / 192.0f; t1 = 1 - (el.sy + el.sh) / 192.0f;
    }
    if (el.flipX) std::swap(s0, s1);
    if (el.flipY) std::swap(t0, t1);
    glUniform1i(u_mode, 0);
    glUniform1f(u_alpha, a);
    int n = 0;
    float keys[12] = {};
    for (int k = 0; k < 4; k++) if (el.keys[k] != 0xFFFFFFFFu) {
      keys[n * 3] = (float)((el.keys[k] >> 16) & 0xFF); keys[n * 3 + 1] = (float)((el.keys[k] >> 8) & 0xFF); keys[n * 3 + 2] = (float)(el.keys[k] & 0xFF); n++;
    }
    glUniform3fv(u_keys, 4, keys);
    glUniform1i(u_keyN, n);
    glUniform1f(u_keyTol, (float)el.keyTolerance);
    glUniform1f(u_keyGrey, (float)el.keyGrey);
    // (in the texture's pixels: the ring and the cut corner, measured from the piece's source rectangle, y up)
    const float k = (float)t.w / (&t == &s_wide || &t == &s_wideVar ? W : 256.0f);
    glUniform1f(u_keyRing, el.keyRing * k);
    glUniform4f(u_src, std::min(s0, s1) * t.w, std::min(t0, t1) * t.h, std::fabs(s1 - s0) * t.w, std::fabs(t1 - t0) * t.h);
    // (a DS pixel of this screen in the texture's pixels: x across, y up)
    const float ox = &t == &s_wide || &t == &s_wideVar ? -left : 0.0f;
    auto px = [&](float dsx) { return (dsx + ox) * k; };
    auto py = [&](float dsy) { return t.h - dsy * (float)t.h / 192.0f; };
    if (el.cutX < 256 || el.cutY < 192) glUniform2f(u_cut, px((float)el.cutX), py((float)el.cutY));
    else glUniform2f(u_cut, 1e9f, -1e9f);
    float hv[8] = {0};
    const int hn = world && i == 0 ? std::min(el.holeCount, 2) : 0;
    for (int h = 0; h < hn; h++) {
      hv[h * 4] = px((float)el.holes[h][0]); hv[h * 4 + 1] = py((float)el.holes[h][3]);
      hv[h * 4 + 2] = px((float)el.holes[h][2]); hv[h * 4 + 3] = py((float)el.holes[h][1]);
    }
    glUniform4fv(u_holes, 2, hv);
    glUniform1i(u_holeN, hn);
    Quad(qx, y, qw, ph, s0, t0, s1, t1, (float)viewX, (float)viewY, (float)viewWidth, (float)viewHeight);
  }
  if (sc.items.size() == 1 && whole0 && (sc.weatherObj || sc.weatherBg)) FD_ViewWeather(sc, wx, wy, unit);
  glUseProgram(g2shaderProgramID);
  glBindVertexArray(g2vertexArray);
  return true;
}

// A touch at window pixel (x, y): where the layout put the touch screen; false: not on it.
extern "C" int FD_ViewTouch(int x, int y, int *tx, int *ty) {
  if (!s_fdView) return -1;
  if (!s_fdViewOn) return 0; /* (the top screen alone: nothing to touch) */
  const float W = (float)FD_W3D, unit = s_fdViewRect[3] / 192.0f;
  /* (s_fdViewRect: x, y from the window's bottom; touches: y down) */
  int wh = 0, ww = 0; SDL_GetWindowSize(window, &ww, &wh);
  const float top = wh - s_fdViewRect[1] - s_fdViewRect[3];
  const float bx = 128 - W / 2 + (x - s_fdViewRect[0]) / unit, by = (y - top) / unit;
  int ox = 0, oy = 0;
  if (s_fdView->ShoesHit(bx, by)) { /* (the Running Shoes bar under the X menu: a new press toggles it) */
    static unsigned last = 0;
    if (last + 2 < s_fdView->frame || !last) s_fdView->ShoesStart();
    last = s_fdView->frame;
    return 0;
  }
  if (!MergedTouch(s_fdView->scene, bx, by, ox, oy)) return 0;
  *tx = std::clamp(ox, 0, 255); *ty = std::clamp(oy, 0, 191);
  return 1;
}

// The battle strip's keys (NtrView::Keys): the keys it takes from the game, and its touches.
static void FD_ViewKeys() {
  if (!s_fdView) return;
  const u16 held = (u16)(~s_reg_PAD_KEYINPUT & 0x3FF);
  bool touching = false; int tx = 0, ty = 0;
  static bool was = false;
  const uint32_t hide = s_fdView->Keys(held, FdR::s_havePx ? FdR::s_px[1].data() : nullptr, touching, tx, ty);
  s_reg_PAD_KEYINPUT = (u16)(s_reg_PAD_KEYINPUT | (hide & 0x3FF));
  { /* (HeartGold's and SoulSilver's Running Shoes under the X menu: Y, and the steps that toggle it) */
    vu16 *xy = (vu16 *)HW_BUTTON_XY_BUF;
    bool hideY = false;
    const uint32_t press = s_fdView->ShoesKeys(!(*xy & 0x800), hideY, touching, tx, ty);
    if (hideY) *xy = (u16)(*xy | 0x800);
    /* (the keys pressed for it are let go again after: the simulator's own keys only change on a key's event) */
    static uint32_t pressed = 0;
    if ((pressed & 2) && !(press & 2)) s_reg_PAD_KEYINPUT = (u16)(s_reg_PAD_KEYINPUT | 2);
    if ((pressed & (1u << 10)) && !(press & (1u << 10))) *xy = (u16)(*xy | 0x400);
    if (press & 2) s_reg_PAD_KEYINPUT = (u16)(s_reg_PAD_KEYINPUT & ~2);
    if (press & (1u << 10)) *xy = (u16)(*xy & ~0x400);
    pressed = press;
  }
  if (touching) { s_tpData.x = (u16)tx; s_tpData.y = (u16)ty; s_tpData.touch = 1; s_tpData.validity = 0; }
  else if (was) s_tpData.touch = 0;
  was = touching;
}
