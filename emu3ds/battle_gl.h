// emu3ds: draws the battle buttons (battle_look.h's pieces) with omega-nx's battle program (battle_shader.h), reading
// the bottom screen from the core's frame; reads the bottom screen back at 320 x 240 for Ultra Sun and Moon's scene,
// and keeps a saved copy of it (the moves' back button behind a move's details).
#pragma once
#include <SDL.h>
#include <SDL_opengl.h>
#include <cstdio>
#include <cstring>
#include <vector>
#include "battle_look.h"
#include "battle_shader.h"

namespace BattleGL {

#ifndef APIENTRYP
#define APIENTRYP APIENTRY *
#endif
struct Fn
{
    GLuint (APIENTRYP CreateShader)(GLenum);
    void (APIENTRYP ShaderSource)(GLuint, GLsizei, const GLchar* const*, const GLint*);
    void (APIENTRYP CompileShader)(GLuint);
    void (APIENTRYP GetShaderiv)(GLuint, GLenum, GLint*);
    void (APIENTRYP GetShaderInfoLog)(GLuint, GLsizei, GLsizei*, GLchar*);
    GLuint (APIENTRYP CreateProgram)();
    void (APIENTRYP AttachShader)(GLuint, GLuint);
    void (APIENTRYP LinkProgram)(GLuint);
    void (APIENTRYP GetProgramiv)(GLuint, GLenum, GLint*);
    void (APIENTRYP GetProgramInfoLog)(GLuint, GLsizei, GLsizei*, GLchar*);
    void (APIENTRYP UseProgram)(GLuint);
    GLint (APIENTRYP GetUniformLocation)(GLuint, const GLchar*);
    void (APIENTRYP Uniform1i)(GLint, GLint);
    void (APIENTRYP Uniform1f)(GLint, GLfloat);
    void (APIENTRYP Uniform2i)(GLint, GLint, GLint);
    void (APIENTRYP Uniform4i)(GLint, GLint, GLint, GLint, GLint);
    void (APIENTRYP Uniform4f)(GLint, GLfloat, GLfloat, GLfloat, GLfloat);
    void (APIENTRYP Uniform1fv)(GLint, GLsizei, const GLfloat*);
    void (APIENTRYP GenVertexArrays)(GLsizei, GLuint*);
    void (APIENTRYP BindVertexArray)(GLuint);
    void (APIENTRYP ActiveTexture)(GLenum);
    void (APIENTRYP BindSampler)(GLuint, GLuint);
    void (APIENTRYP GenFramebuffers)(GLsizei, GLuint*);
    void (APIENTRYP BindFramebuffer)(GLenum, GLuint);
    void (APIENTRYP FramebufferTexture2D)(GLenum, GLenum, GLenum, GLuint, GLint);
    void (APIENTRYP BlitFramebuffer)(GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum);
};

struct State
{
    Fn f {};
    bool ok = false, tried = false;
    GLuint prog = 0, vao = 0;
    GLint uSource = -1, uArea = -1, uScreen = -1, uOrigin = -1, uP = -1, uScale = -1, uRect = -1;
    GLuint readFbo = 0, smallFbo = 0, smallTex = 0, savedFbo = 0, savedTex = 0;
    int savedW = 0, savedH = 0;
    bool haveSaved = false;
    std::vector<uint8_t> rgb, rows;
};
inline State& S() { static State s; return s; }

inline bool Init(void (*log)(const char*, ...))
{
    State& st = S();
    if (st.tried) return st.ok;
    st.tried = true;
    Fn& f = st.f;
#define P(n) *(void**)&f.n = SDL_GL_GetProcAddress("gl" #n)
    P(CreateShader); P(ShaderSource); P(CompileShader); P(GetShaderiv); P(GetShaderInfoLog); P(CreateProgram); P(AttachShader);
    P(LinkProgram); P(GetProgramiv); P(GetProgramInfoLog); P(UseProgram); P(GetUniformLocation); P(Uniform1i); P(Uniform1f); P(Uniform2i);
    P(Uniform4i); P(Uniform4f); P(Uniform1fv); P(GenVertexArrays); P(BindVertexArray); P(ActiveTexture); P(BindSampler); P(GenFramebuffers);
    P(BindFramebuffer); P(FramebufferTexture2D); P(BlitFramebuffer);
#undef P
    if (!f.CreateShader || !f.BlitFramebuffer || !f.Uniform1fv) { log("[emu3ds] battle buttons: GL functions missing\n"); return false; }
    // (a quad over the piece's place, from four vertices and no buffer)
    static const char* vs = "#version 330 core\nuniform vec4 rect;\n"
        "void main() { vec2 c = vec2(gl_VertexID & 1, gl_VertexID >> 1); gl_Position = vec4(mix(rect.xy, rect.zw, c), 0.0, 1.0); }\n";
    auto compile = [&](GLenum type, const char* src) {
        const GLuint sh = f.CreateShader(type);
        f.ShaderSource(sh, 1, &src, nullptr);
        f.CompileShader(sh);
        GLint good = 0;
        f.GetShaderiv(sh, 0x8B81 /* GL_COMPILE_STATUS */, &good);
        if (!good) { char msg[4096] = ""; f.GetShaderInfoLog(sh, sizeof msg, nullptr, msg); log("[emu3ds] battle buttons: the battle program did not compile: %s\n", msg); return 0u; }
        return sh;
    };
    const GLuint v = compile(0x8B31 /* GL_VERTEX_SHADER */, vs), fr = compile(0x8B30 /* GL_FRAGMENT_SHADER */, kBattleShader);
    if (!v || !fr) return false;
    st.prog = f.CreateProgram();
    f.AttachShader(st.prog, v); f.AttachShader(st.prog, fr); f.LinkProgram(st.prog);
    GLint linked = 0;
    f.GetProgramiv(st.prog, 0x8B82 /* GL_LINK_STATUS */, &linked);
    if (!linked) { char msg[4096] = ""; f.GetProgramInfoLog(st.prog, sizeof msg, nullptr, msg); log("[emu3ds] battle buttons: the battle program did not link: %s\n", msg); return false; }
    st.uSource = f.GetUniformLocation(st.prog, "source");
    st.uArea = f.GetUniformLocation(st.prog, "area");
    st.uScreen = f.GetUniformLocation(st.prog, "screen");
    st.uOrigin = f.GetUniformLocation(st.prog, "origin");
    st.uP = f.GetUniformLocation(st.prog, "p");
    st.uScale = f.GetUniformLocation(st.prog, "scale");
    st.uRect = f.GetUniformLocation(st.prog, "rect");
    f.GenVertexArrays(1, &st.vao);
    st.ok = true;
    log("[emu3ds] battle buttons: the battle program is ready\n");
    return true;
}

// the bottom screen's place in the core's frame (texture tex): left, top (its top row's y + 1, as GL counts rows
// up), and its size in texels
struct Source { GLuint tex; int ox, oy, w, h; };

// the pieces over a drawable of dw x dh (window pixels, from the top left)
inline void Draw(int dw, int dh, const std::vector<Look::Piece>& pieces, const Source& live)
{
    State& st = S();
    if (!st.ok || pieces.empty()) return;
    Fn& f = st.f;
    f.BindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    glViewport(0, 0, dw, dh);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_STENCIL_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_SCISSOR_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    f.UseProgram(st.prog);
    f.BindVertexArray(st.vao);
    f.ActiveTexture(GL_TEXTURE0);
    if (f.BindSampler) f.BindSampler(0, 0);
    f.Uniform1i(st.uSource, 0);
    f.Uniform1f(st.uScale, 1.0f);
    GLuint bound = 0;
    for (const Look::Piece& pc : pieces)
    {
        const bool saved = pc.saved && st.haveSaved;
        const Source src = saved ? Source { st.savedTex, 0, st.savedH, st.savedW, st.savedH } : live;
        if (src.tex != bound) { glBindTexture(GL_TEXTURE_2D, src.tex); bound = src.tex; }
        f.Uniform4i(st.uScreen, src.w, src.h, 0, 0);
        f.Uniform2i(st.uOrigin, src.ox, src.oy);
        const int x = pc.to[0], y = pc.to[1], w = pc.to[2], h = pc.to[3];
        if (w <= 0 || h <= 0) continue;
        f.Uniform4i(st.uArea, x, dh - y - h, w, h);
        f.Uniform4f(st.uRect, (float)x / dw * 2 - 1, 1 - (float)(y + h) / dh * 2, (float)(x + w) / dw * 2 - 1, 1 - (float)y / dh * 2);
        f.Uniform1fv(st.uP, Look::PARAMS, pc.p.data());
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }
    f.BindVertexArray(0);
    f.UseProgram(0);
    glDisable(GL_BLEND);
}

inline void MakeTex(GLuint& tex, GLuint& fbo, int w, int h)
{
    State& st = S();
    if (!tex) glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    if (!fbo) st.f.GenFramebuffers(1, &fbo);
    st.f.BindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo);
    st.f.FramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    st.f.BindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
}

inline void BindRead(const Source& live)
{
    State& st = S();
    if (!st.readFbo) st.f.GenFramebuffers(1, &st.readFbo);
    st.f.BindFramebuffer(GL_READ_FRAMEBUFFER, st.readFbo);
    st.f.FramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, live.tex, 0);
}

// the bottom screen at 320 x 240, RGB from its top left (nullptr: not possible)
inline const uint8_t* ReadBack(const Source& live)
{
    State& st = S();
    if (!st.ok) return nullptr;
    if (!st.smallTex) MakeTex(st.smallTex, st.smallFbo, 320, 240);
    BindRead(live);
    st.f.BindFramebuffer(GL_DRAW_FRAMEBUFFER, st.smallFbo);
    st.f.BlitFramebuffer(live.ox, live.oy - live.h, live.ox + live.w, live.oy, 0, 0, 320, 240, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    st.f.BindFramebuffer(GL_READ_FRAMEBUFFER, st.smallFbo);
    st.rows.resize(320 * 240 * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, 320, 240, GL_RGB, GL_UNSIGNED_BYTE, st.rows.data());
    st.f.BindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    st.f.BindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    st.rgb.resize(st.rows.size());
    for (int y = 0; y < 240; y++) memcpy(&st.rgb[y * 320 * 3], &st.rows[(239 - y) * 320 * 3], 320 * 3);
    return st.rgb.data();
}

// the bottom screen as it is now, kept (the back button lit behind a move's details)
inline void SaveBottom(const Source& live)
{
    State& st = S();
    if (!st.ok) return;
    if (!st.savedTex || st.savedW != live.w || st.savedH != live.h) { st.savedW = live.w; st.savedH = live.h; MakeTex(st.savedTex, st.savedFbo, live.w, live.h); }
    BindRead(live);
    st.f.BindFramebuffer(GL_DRAW_FRAMEBUFFER, st.savedFbo);
    st.f.BlitFramebuffer(live.ox, live.oy - live.h, live.ox + live.w, live.oy, 0, 0, live.w, live.h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    st.f.BindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    st.f.BindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    st.haveSaved = true;
}

} // namespace BattleGL
