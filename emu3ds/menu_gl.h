// emu3ds: draws the in-game menus' pieces (menus3ds.h) with omega-nx's menu program (zakuro_gpu gles.rs MENU_SOURCE,
// ported): a part of the top or bottom screen read from the core's frame, cut to a rounded shape, a colour left out
// (or only what is near it kept), shaded or a plain fill. Its own program, beside the battle buttons' (battle_gl.h),
// whose GL functions it borrows.
#pragma once
#include <vector>
#include "battle_gl.h"

namespace MenuGL {

// a piece's look, as omega-nx's Look: corner radius (window pixels), a colour and how near (less than nothing: only
// what is near it kept), a shade (colours multiplied), a plain fill
struct Look
{
    float radius = 0;
    float key[4] = { 0, 0, 0, 0 };
    float shade = 1;
    float fill[4] = { 0, 0, 0, 0 };
};
// a piece: from the top screen (400 x 240) or the bottom one (320 x 240), the part of it (x, y, w, h in its pixels),
// where on the window (x, y, w, h from the top left)
struct Piece { bool top; float from[4]; int to[4]; Look look; };
// where a screen is in the core's frame (texture tex): left, its top row + 1 as GL counts rows up, its size in texels
struct Screen { GLuint tex; int ox, oy, w, h; };

static const char* kMenuShader = R"(#version 330 core
uniform sampler2D source;
uniform ivec4 area;
uniform ivec2 screen;
uniform ivec2 origin;
uniform int smooth_scale;
uniform ivec4 cut;
uniform float radius;
uniform vec4 key;
uniform float shade;
uniform vec4 fill;
uniform vec4 window;
out vec4 color;
ivec2 to_texture(ivec2 s) { return ivec2(origin.x + s.x, origin.y - 1 - s.y); }
vec3 fetch(ivec2 s) { return texelFetch(source, to_texture(clamp(s, ivec2(0), screen - 1)), 0).rgb; }
vec3 bilinear(vec2 at) {
    vec2 q = at - 0.5;
    vec2 b = floor(q);
    vec2 f = q - b;
    ivec2 i = ivec2(b);
    return mix(mix(fetch(i), fetch(i + ivec2(1, 0)), f.x), mix(fetch(i + ivec2(0, 1)), fetch(i + ivec2(1, 1)), f.x), f.y);
}
void main() {
    vec3 c;
    if (fill.a > 0.5) {
        c = fill.rgb;
    } else if (smooth_scale != 0) {
        vec2 origin2 = window.xy;
        vec2 span = window.zw;
        vec2 s = span / vec2(area.zw);
        vec2 pixel = vec2(gl_FragCoord.x - float(area.x), float(area.y + area.w) - gl_FragCoord.y) - 0.5;
        vec2 start = origin2 + pixel * s;
        if (s.x > 1.0 || s.y > 1.0) {
            ivec2 n = ivec2(min(ceil(s), vec2(4.0)));
            vec3 sum = vec3(0.0);
            for (int j = 0; j < 4; j++)
                for (int i = 0; i < 4; i++)
                    if (i < n.x && j < n.y) {
                        vec2 at = clamp(start + (vec2(float(i), float(j)) + 0.5) * s / vec2(n), origin2 + 0.5, origin2 + max(span, vec2(1.0)) - 0.5);
                        sum += bilinear(at);
                    }
            c = sum / float(n.x * n.y);
        } else {
            vec2 first = floor(start);
            vec2 past = clamp(((origin2 + (pixel + 1.0) * s) - first - 1.0) / s, 0.0, 1.0);
            vec2 at = clamp(mix(first + 0.5 + past, start + 0.5 * s, step(1.0, s)), origin2 + 0.5, origin2 + max(span, vec2(1.0)) - 0.5);
            c = bilinear(at);
        }
    } else {
        int sx = int(floor(window.x + (gl_FragCoord.x - float(area.x)) * window.z / float(area.z)));
        int sy = int(floor(window.y + (float(area.y + area.w) - gl_FragCoord.y) * window.w / float(area.w)));
        c = fetch(ivec2(sx, sy));
    }
    float a = 1.0;
    if (radius > 0.0) {
        vec2 h = vec2(cut.zw) * 0.5;
        vec2 q = abs(gl_FragCoord.xy - vec2(cut.xy) - h) - (h - radius);
        float d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - radius;
        a = clamp(0.5 - d, 0.0, 1.0);
    }
    if (key.w != 0.0) {
        float t = smoothstep(abs(key.w), abs(key.w) * 1.6, distance(c, key.rgb));
        a *= key.w > 0.0 ? t : 1.0 - t;
    }
    if (a <= 0.0) discard;
    color = vec4(c * shade, a);
}
)";

struct State
{
    bool ok = false, tried = false;
    GLuint prog = 0;
    GLint uSource = -1, uArea = -1, uScreen = -1, uOrigin = -1, uSmooth = -1, uCut = -1, uRadius = -1, uKey = -1, uShade = -1, uFill = -1, uWindow = -1, uRect = -1;
    void (APIENTRYP Uniform2i)(GLint, GLint, GLint) = nullptr;
};
inline State& S() { static State s; return s; }

inline bool Init(void (*log)(const char*, ...))
{
    State& st = S();
    if (st.tried) return st.ok;
    st.tried = true;
    if (!BattleGL::Init(log)) return false;
    BattleGL::Fn& f = BattleGL::S().f;
    static const char* vs = "#version 330 core\nuniform vec4 rect;\n"
        "void main() { vec2 c = vec2(gl_VertexID & 1, gl_VertexID >> 1); gl_Position = vec4(mix(rect.xy, rect.zw, c), 0.0, 1.0); }\n";
    auto compile = [&](GLenum type, const char* src) {
        const GLuint sh = f.CreateShader(type);
        f.ShaderSource(sh, 1, &src, nullptr);
        f.CompileShader(sh);
        GLint good = 0;
        f.GetShaderiv(sh, 0x8B81, &good);
        if (!good) { char msg[4096] = ""; f.GetShaderInfoLog(sh, sizeof msg, nullptr, msg); log("[emu3ds] menus: the menu program did not compile: %s\n", msg); return 0u; }
        return sh;
    };
    const GLuint v = compile(0x8B31, vs), fr = compile(0x8B30, kMenuShader);
    if (!v || !fr) return false;
    st.prog = f.CreateProgram();
    f.AttachShader(st.prog, v); f.AttachShader(st.prog, fr); f.LinkProgram(st.prog);
    GLint linked = 0;
    f.GetProgramiv(st.prog, 0x8B82, &linked);
    if (!linked) { char msg[4096] = ""; f.GetProgramInfoLog(st.prog, sizeof msg, nullptr, msg); log("[emu3ds] menus: the menu program did not link: %s\n", msg); return false; }
    auto at = [&](const char* n) { return f.GetUniformLocation(st.prog, n); };
    st.uSource = at("source"); st.uArea = at("area"); st.uScreen = at("screen"); st.uOrigin = at("origin"); st.uSmooth = at("smooth_scale");
    st.uCut = at("cut"); st.uRadius = at("radius"); st.uKey = at("key"); st.uShade = at("shade"); st.uFill = at("fill"); st.uWindow = at("window"); st.uRect = at("rect");
    st.ok = true;
    log("[emu3ds] menus: the menu program is ready\n");
    return true;
}

// the pieces over a drawable of dw x dh; top and bottom: the two screens in the core's frame; k: texels to a screen pixel
inline void Draw(int dw, int dh, const std::vector<Piece>& pieces, const Screen& top, const Screen& bottom, float k, bool smooth)
{
    State& st = S();
    if (!st.ok || pieces.empty()) return;
    BattleGL::Fn& f = BattleGL::S().f;
    f.BindFramebuffer(0x8CA9 /* GL_DRAW_FRAMEBUFFER */, 0);
    glViewport(0, 0, dw, dh);
    glDisable(GL_DEPTH_TEST); glDisable(GL_STENCIL_TEST); glDisable(GL_CULL_FACE); glDisable(GL_SCISSOR_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    f.UseProgram(st.prog);
    f.BindVertexArray(BattleGL::S().vao);
    f.ActiveTexture(GL_TEXTURE0);
    if (f.BindSampler) f.BindSampler(0, 0);
    f.Uniform1i(st.uSource, 0);
    f.Uniform1i(st.uSmooth, smooth ? 1 : 0);
    glBindTexture(GL_TEXTURE_2D, top.tex);
    for (const Piece& pc : pieces)
    {
        const Screen& sc = pc.top ? top : bottom;
        const int x = pc.to[0], y = pc.to[1], w = pc.to[2], h = pc.to[3];
        if (w <= 0 || h <= 0) continue;
        f.Uniform2i(st.uScreen, sc.w, sc.h);
        f.Uniform2i(st.uOrigin, sc.ox, sc.oy);
        f.Uniform4i(st.uArea, x, dh - y - h, w, h);
        f.Uniform4i(st.uCut, x, dh - y - h, w, h);
        f.Uniform4f(st.uRect, (float)x / dw * 2 - 1, 1 - (float)(y + h) / dh * 2, (float)(x + w) / dw * 2 - 1, 1 - (float)y / dh * 2);
        f.Uniform4f(st.uWindow, pc.from[0] * k, pc.from[1] * k, pc.from[2] * k, pc.from[3] * k);
        f.Uniform1f(st.uRadius, pc.look.radius);
        f.Uniform4f(st.uKey, pc.look.key[0], pc.look.key[1], pc.look.key[2], pc.look.key[3]);
        f.Uniform1f(st.uShade, pc.look.shade);
        f.Uniform4f(st.uFill, pc.look.fill[0], pc.look.fill[1], pc.look.fill[2], pc.look.fill[3]);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }
    f.BindVertexArray(0);
    f.UseProgram(0);
    glDisable(GL_BLEND);
}

} // namespace MenuGL
