// FullDex 3DS Emulator: pictures drawn over the game with OpenGL 4.3 (core profile): FullDex's glass menu,
// the FPS counter, the touch cursor and the frame round the small screen. One textured quad, or a plain one.
#pragma once
#include <SDL.h>
#include <SDL_opengl.h>
#include <cstdint>

namespace Overlay
{
typedef GLuint (APIENTRY* PFN_CreateShader)(GLenum);
typedef void (APIENTRY* PFN_ShaderSource)(GLuint, GLsizei, const char* const*, const GLint*);
typedef void (APIENTRY* PFN_CompileShader)(GLuint);
typedef GLuint (APIENTRY* PFN_CreateProgram)();
typedef void (APIENTRY* PFN_AttachShader)(GLuint, GLuint);
typedef void (APIENTRY* PFN_LinkProgram)(GLuint);
typedef void (APIENTRY* PFN_UseProgram)(GLuint);
typedef GLint (APIENTRY* PFN_GetUniformLocation)(GLuint, const char*);
typedef void (APIENTRY* PFN_Uniform4f)(GLint, float, float, float, float);
typedef void (APIENTRY* PFN_Uniform1i)(GLint, GLint);
typedef void (APIENTRY* PFN_GenVertexArrays)(GLsizei, GLuint*);
typedef void (APIENTRY* PFN_BindVertexArray)(GLuint);
typedef void (APIENTRY* PFN_ActiveTexture)(GLenum);
typedef void (APIENTRY* PFN_BindSampler)(GLuint, GLuint);
typedef void (APIENTRY* PFN_BindFramebufferO)(GLenum, GLuint);

struct GL
{
    PFN_CreateShader CreateShader; PFN_ShaderSource ShaderSource; PFN_CompileShader CompileShader;
    PFN_CreateProgram CreateProgram; PFN_AttachShader AttachShader; PFN_LinkProgram LinkProgram;
    PFN_UseProgram UseProgram; PFN_GetUniformLocation GetUniformLocation; PFN_Uniform4f Uniform4f;
    PFN_Uniform1i Uniform1i; PFN_GenVertexArrays GenVertexArrays; PFN_BindVertexArray BindVertexArray;
    PFN_ActiveTexture ActiveTexture; PFN_BindSampler BindSampler; PFN_BindFramebufferO BindFramebuffer;
    GLuint prog = 0, vao = 0;
    GLint uRect = -1, uColour = -1, uUseTex = -1, uTex = -1, uUv = -1;
};
inline GL& G() { static GL g; return g; }

// A picture of the overlay's own: ARGB (FullDex's canvases), uploaded when it changes.
struct Picture
{
    GLuint tex = 0;
    int w = 0, h = 0;
    void Upload(const uint32_t* argb, int pw, int ph)
    {
        if (!argb || pw <= 0 || ph <= 0) return;
        if (!tex) glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_2D, tex);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        if (pw != w || ph != h)
        {
            w = pw; h = ph;
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_BGRA, GL_UNSIGNED_BYTE, argb); // (ARGB in memory on a little-endian machine: B, G, R, A)
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        }
        else glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_BGRA, GL_UNSIGNED_BYTE, argb);
    }
};

inline bool Init()
{
    GL& g = G();
#define P(n) *(void**)&g.n = SDL_GL_GetProcAddress("gl" #n)
    P(CreateShader); P(ShaderSource); P(CompileShader); P(CreateProgram); P(AttachShader); P(LinkProgram);
    P(UseProgram); P(GetUniformLocation); P(Uniform4f); P(Uniform1i); P(GenVertexArrays); P(BindVertexArray);
    P(ActiveTexture); P(BindSampler); P(BindFramebuffer);
#undef P
    if (!g.CreateShader || !g.GenVertexArrays) return false;
    // (a quad from four vertices with no buffer: rect is its place in the window, -1 to 1, the picture's
    // first row at the top)
    static const char* vs = "#version 330 core\n"
        "uniform vec4 rect; uniform vec4 uvr; out vec2 uv;\n"
        "void main() { vec2 c = vec2(gl_VertexID & 1, gl_VertexID >> 1); uv = vec2(mix(uvr.x, uvr.z, c.x), mix(uvr.w, uvr.y, c.y));\n"
        "  gl_Position = vec4(mix(rect.xy, rect.zw, c), 0.0, 1.0); }\n";
    static const char* fs = "#version 330 core\n"
        "uniform sampler2D tex; uniform vec4 colour; uniform int useTex; in vec2 uv; out vec4 o;\n"
        "void main() { o = useTex != 0 ? texture(tex, uv) * colour : colour; }\n";
    const GLuint v = g.CreateShader(GL_VERTEX_SHADER), f = g.CreateShader(GL_FRAGMENT_SHADER);
    g.ShaderSource(v, 1, &vs, nullptr); g.CompileShader(v);
    g.ShaderSource(f, 1, &fs, nullptr); g.CompileShader(f);
    g.prog = g.CreateProgram();
    g.AttachShader(g.prog, v); g.AttachShader(g.prog, f); g.LinkProgram(g.prog);
    g.uRect = g.GetUniformLocation(g.prog, "rect");
    g.uColour = g.GetUniformLocation(g.prog, "colour");
    g.uUseTex = g.GetUniformLocation(g.prog, "useTex");
    g.uTex = g.GetUniformLocation(g.prog, "tex");
    g.uUv = g.GetUniformLocation(g.prog, "uvr");
    g.GenVertexArrays(1, &g.vao);
    return g.prog != 0;
}

// Draws at (x, y, w, h) in the drawable's pixels, from its top-left: a texture's part (uv: left, top, right,
// bottom, 0 to 1 as GL has them), or a plain colour (rgba 0 to 1) when tex is 0. smooth: linear filtering.
inline void Quad(int dw, int dh, float x, float y, float w, float h, GLuint tex, const float uv[4], float r = 1, float gr = 1,
                 float b = 1, float a = 1, bool smooth = true)
{
    GL& g = G();
    if (!g.prog || dw <= 0 || dh <= 0) return;
    g.BindFramebuffer(0x8CA9 /* GL_DRAW_FRAMEBUFFER */, 0);
    glViewport(0, 0, dw, dh);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_STENCIL_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_SCISSOR_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    g.UseProgram(g.prog);
    g.BindVertexArray(g.vao);
    const float x0 = x / dw * 2 - 1, x1 = (x + w) / dw * 2 - 1;
    const float y0 = 1 - (y + h) / dh * 2, y1 = 1 - y / dh * 2;
    g.Uniform4f(g.uRect, x0, y0, x1, y1);
    g.Uniform4f(g.uColour, r, gr, b, a);
    g.Uniform1i(g.uUseTex, tex ? 1 : 0);
    static const float whole[4] = { 0, 0, 1, 1 };
    const float* u = uv ? uv : whole;
    g.Uniform4f(g.uUv, u[0], u[1], u[2], u[3]);
    if (tex)
    {
        g.ActiveTexture(GL_TEXTURE0);
        if (g.BindSampler) g.BindSampler(0, 0);
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, smooth ? GL_LINEAR : GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, smooth ? GL_LINEAR : GL_NEAREST);
        g.Uniform1i(g.uTex, 0);
    }
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    g.BindVertexArray(0);
    g.UseProgram(0);
    glDisable(GL_BLEND);
}
// A picture of the overlay's own (ARGB, first row at the top) over the whole of (x, y, w, h).
inline void Draw(int dw, int dh, float x, float y, float w, float h, const Picture& pic, float alpha = 1)
{
    static const float top[4] = { 0, 0, 1, 1 }; // (its first row uploaded first: v 0 is its top)
    Quad(dw, dh, x, y, w, h, pic.tex, top, 1, 1, 1, alpha);
}
inline void Fill(int dw, int dh, float x, float y, float w, float h, float r, float g, float b, float a)
{
    Quad(dw, dh, x, y, w, h, 0, nullptr, r, g, b, a);
}
} // namespace Overlay
