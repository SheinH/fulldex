#!/usr/bin/env python3
"""libntr on OpenGL ES 3.0 (FullDex for iPhone; Linux to check it), when built with SIM_GLES defined: an OpenGL ES 3.0
context, the shaders turned into OpenGL ES 3.00's language when they are compiled, glProgramUniform* (OpenGL ES 3.1)
done as glUniform* on the program, CLAMP_TO_BORDER (OpenGL ES 3.2) as CLAMP_TO_EDGE (the DS clamps to its edge
texels anyway), and ImGui's OpenGL ES 3 path. Without SIM_GLES nothing changes. Idempotent.

    ntr_gles.py LIBNTR_DIR
"""
import os, sys

L = os.path.abspath(sys.argv[1])
def rd(p): return open(p, encoding="utf-8", newline="").read()
def wr(p, s): open(p, "w", encoding="utf-8", newline="").write(s)
def patch(rel, old, new, mark):
    p = os.path.join(L, rel)
    s = rd(p)
    if mark in s:
        return
    if s.count(old) != 1:
        sys.exit("%s: %d matches for %r" % (rel, s.count(old), old[:60]))
    wr(p, s.replace(old, new))
    print("%s: OpenGL ES" % rel)

GLES_H = r'''// simulator/sim_gles.h -- libntr on OpenGL ES 3.0 (SIM_GLES: FullDex for iPhone). Included by sim_opengl.h after the
// OpenGL declarations.
#ifndef SIM_GLES_H
#define SIM_GLES_H
#if defined(SIM_GLES)

// (OpenGL ES 3.0 has no glProgramUniform*: track the current program through glUseProgram to avoid per-uniform glGetIntegerv)
#ifdef __cplusplus
extern "C" {
#endif
__attribute__((weak)) GLuint g_sim_gles_prog = 0;
#ifdef __cplusplus
}
#endif
static inline void sim_gles_use_program(GLuint p) { g_sim_gles_prog = p; glad_glUseProgram(p); }
#undef glUseProgram
#define glUseProgram sim_gles_use_program
#define SIM_GLES_ON(_p) GLuint _c = g_sim_gles_prog; if (_c != (_p)) glad_glUseProgram(_p)
#define SIM_GLES_OFF(_p) if (_c != (_p)) glad_glUseProgram(_c)
static inline void sim_gles_pu1i(GLuint p, GLint l, GLint v) { SIM_GLES_ON(p); glUniform1i(l, v); SIM_GLES_OFF(p); }
static inline void sim_gles_pu1f(GLuint p, GLint l, GLfloat v) { SIM_GLES_ON(p); glUniform1f(l, v); SIM_GLES_OFF(p); }
static inline void sim_gles_pu4f(GLuint p, GLint l, GLfloat a, GLfloat b, GLfloat c, GLfloat d) { SIM_GLES_ON(p); glUniform4f(l, a, b, c, d); SIM_GLES_OFF(p); }
static inline void sim_gles_pu1iv(GLuint p, GLint l, GLsizei n, const GLint *v) { SIM_GLES_ON(p); glUniform1iv(l, n, v); SIM_GLES_OFF(p); }
static inline void sim_gles_pu1fv(GLuint p, GLint l, GLsizei n, const GLfloat *v) { SIM_GLES_ON(p); glUniform1fv(l, n, v); SIM_GLES_OFF(p); }
static inline void sim_gles_pu3fv(GLuint p, GLint l, GLsizei n, const GLfloat *v) { SIM_GLES_ON(p); glUniform3fv(l, n, v); SIM_GLES_OFF(p); }
static inline void sim_gles_pu4fv(GLuint p, GLint l, GLsizei n, const GLfloat *v) { SIM_GLES_ON(p); glUniform4fv(l, n, v); SIM_GLES_OFF(p); }
#undef glProgramUniform1i
#undef glProgramUniform1f
#undef glProgramUniform4f
#undef glProgramUniform1iv
#undef glProgramUniform1fv
#undef glProgramUniform3fv
#undef glProgramUniform4fv
#define glProgramUniform1i sim_gles_pu1i
#define glProgramUniform1f sim_gles_pu1f
#define glProgramUniform4f sim_gles_pu4f
#define glProgramUniform1iv sim_gles_pu1iv
#define glProgramUniform1fv sim_gles_pu1fv
#define glProgramUniform3fv sim_gles_pu3fv
#define glProgramUniform4fv sim_gles_pu4fv
#undef GL_CLAMP_TO_BORDER
#define GL_CLAMP_TO_BORDER GL_CLAMP_TO_EDGE
#undef glDebugMessageInsert
#define glDebugMessageInsert(...) ((void)0)

// (desktop glad counts these as OpenGL 3.1 to 3.3, which an OpenGL ES 3.0 context's version string does not reach;
// OpenGL ES 3.0 has them: loaded after gladLoadGLLoader)
static inline void SIM_GlesLoad(void *(*load)(const char *))
{
#define SIM_GLES_LOAD(_f) if (!glad_##_f) glad_##_f = (decltype(glad_##_f))load(#_f)
    SIM_GLES_LOAD(glGenSamplers); SIM_GLES_LOAD(glDeleteSamplers); SIM_GLES_LOAD(glBindSampler);
    SIM_GLES_LOAD(glSamplerParameteri); SIM_GLES_LOAD(glSamplerParameterf); SIM_GLES_LOAD(glVertexAttribDivisor);
    SIM_GLES_LOAD(glDrawArraysInstanced); SIM_GLES_LOAD(glDrawElementsInstanced); SIM_GLES_LOAD(glCopyBufferSubData);
    SIM_GLES_LOAD(glGetUniformBlockIndex); SIM_GLES_LOAD(glUniformBlockBinding); SIM_GLES_LOAD(glFenceSync);
    SIM_GLES_LOAD(glClientWaitSync); SIM_GLES_LOAD(glDeleteSync); SIM_GLES_LOAD(glGetInteger64v);
#undef SIM_GLES_LOAD
}

// (a shader that did not compile, or the context's version: written to fdgl.txt in the game's folder)
#include <stdio.h>
static inline void SIM_GlesNote(const char *what, const char *text)
{
    FILE *f = fopen("fdgl.txt", "a");
    if (f) { fprintf(f, "%s: %s\n", what, text ? text : "(none)"); fclose(f); }
}
static inline void SIM_GlesCheck(GLuint id)
{
    GLint ok = 0;
    glGetShaderiv(id, GL_COMPILE_STATUS, &ok);
    if (ok) return;
    char log[2048] = { 0 };
    glGetShaderInfoLog(id, sizeof log - 1, NULL, log);
    SIM_GlesNote("shader did not compile", log);
}

#ifdef __cplusplus
#include <string>
#include <map>
// The shaders in OpenGL ES 3.00's language: the version line, the precisions, and the sampler arrays indexed by
// variables (OpenGL ES 3.00 takes constants only) read through functions that index them with constants.
static inline const char *SIM_GlesShader(const char *src)
{
    static std::map<const char *, std::string> made;
    auto it = made.find(src);
    if (it != made.end()) return it->second.c_str();
    std::string s = src;
    size_t v = s.find("#version");
    if (v != std::string::npos) s.erase(v, s.find('\n', v) - v);
    // (the version line first of all: some drivers, Mali's, take nothing before it, not even a blank line)
    s.erase(0, s.find_first_not_of(" \t\r\n"));
    s.insert(0, "#version 300 es\nprecision highp float;\nprecision highp int;\nprecision highp sampler2D;\n");
    struct Arr { const char *name; int n; };
    for (Arr a : { Arr{ "bgTexture", 4 }, Arr{ "objTexture", 5 } }) {
        const std::string decl = std::string("uniform sampler2D ") + a.name + "[" + std::to_string(a.n) + "]";
        size_t d = s.find(decl);
        if (d == std::string::npos) continue;
        std::string fn = std::string("vec4 sim_") + a.name + "(int i, vec2 c) {";
        for (int k = 0; k < a.n - 1; k++)
            fn += " if (i == " + std::to_string(k) + ") return texture(" + a.name + "[" + std::to_string(k) + "], c);";
        fn += " return texture(" + std::string(a.name) + "[" + std::to_string(a.n - 1) + "], c); }\n";
        // (after the last uniform sampler declaration, so every array is declared above the functions)
        size_t after = s.find('\n', s.rfind("uniform sampler2D")) + 1;
        // texture(name[expr], ...) with expr not a number: sim_name(expr, ...)
        const std::string pre = std::string("texture(") + a.name + "[";
        for (size_t p = s.find(pre); p != std::string::npos; p = s.find(pre, p + 1)) {
            if (p < after) continue;
            size_t e = s.find(']', p + pre.size());
            std::string idx = s.substr(p + pre.size(), e - p - pre.size());
            if (idx.find_first_not_of("0123456789") == std::string::npos) continue;
            size_t comma = s.find(',', e);
            s.replace(p, comma + 1 - p, std::string("sim_") + a.name + "(" + idx + ",");
        }
        s.insert(after, fn);
    }
    return (made[src] = s).c_str();
}
#endif
#endif
#endif
'''
p = os.path.join(L, "include", "simulator", "sim_gles.h")
if not os.path.exists(p) or rd(p) != GLES_H:
    wr(p, GLES_H); print("include/simulator/sim_gles.h")

patch("include/simulator/sim_opengl.h", "#include <simulator/glad/glad.h>\n#endif\n",
      "#include <simulator/glad/glad.h>\n#endif\n#include <simulator/sim_gles.h> /* SIM_GLES: OpenGL ES 3.0 */\n", "sim_gles.h")
if os.path.exists(os.path.join(L, "libraries/sim/include/sim_ShaderCompiler.hpp")):
    patch("libraries/sim/include/sim_ShaderCompiler.hpp",
          "static inline void CompileShaderCommon(int id, const char * source) {\n"
          "    glShaderSource(id, 1, &source, NULL);                                      \\\n"
          "    glCompileShader(id);\n}",
          "static inline void CompileShaderCommon(int id, const char * source) {\n"
          "#if defined(SIM_GLES)\n"
          "    const char *_es = SIM_GlesShader(source);\n"
          "    glShaderSource(id, 1, &_es, NULL);\n"
          "    glCompileShader(id);\n"
          "    SIM_GlesCheck(id);\n"
          "#else\n"
          "    glShaderSource(id, 1, &source, NULL);\n"
          "    glCompileShader(id);\n"
          "#endif\n}",
          "SIM_GlesShader")
else:
    patch("libraries/sim/include/sim_internal.hpp",
          "#define CompileShaderCommon(_id, _source)                                      \\\nglShaderSource(_id, 1, &_source, NULL);",
          "#if defined(SIM_GLES)\n#define CompileShaderCommon(_id, _source)                                      \\\n"
          "{ const char *_es = SIM_GlesShader(_source); glShaderSource(_id, 1, &_es, NULL); } \\\nglCompileShader(_id); SIM_GlesCheck(_id);\n#else\n"
          "#define CompileShaderCommon(_id, _source)                                      \\\nglShaderSource(_id, 1, &_source, NULL);",
          "SIM_GlesShader")
    # (the #else above needs its #endif after the original macro's last line)
    p = os.path.join(L, "libraries/sim/include/sim_internal.hpp")
    s = rd(p)
    if "SIM_GlesShader" in s and "#endif /* SIM_GLES */" not in s:
        i = s.index("#else\n#define CompileShaderCommon")
        j = s.index("glCompileShader(_id);", i) + len("glCompileShader(_id);")
        s = s[:j] + "\n#endif /* SIM_GLES */" + s[j:]
        wr(p, s)
patch("libraries/sim/src/sim_main.cpp",
      "  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);\n",
      "#if defined(SIM_GLES)\n  SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);\n"
      "  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);\n  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);\n#else\n"
      "  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);\n", "SDL_GL_CONTEXT_PROFILE_ES")
p = os.path.join(L, "libraries/sim/src/sim_main.cpp")
s = rd(p)
if "#endif /* SIM_GLES context */" not in s:
    i = s.index("SDL_GL_CONTEXT_PROFILE_ES")
    j = s.index("SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);", i)
    j = s.index("\n", j) + 1
    s = s[:j] + "#endif /* SIM_GLES context */\n" + s[j:]
    wr(p, s)
patch("libraries/sim/src/sim_main.cpp", "  gladLoadGLLoader(SDL_GL_GetProcAddress);\n",
      "  gladLoadGLLoader(SDL_GL_GetProcAddress);\n#if defined(SIM_GLES)\n  SIM_GlesLoad(SDL_GL_GetProcAddress);\n  fprintf(stderr, \"sim: %s\\n\", (const char *)glGetString(GL_VERSION));\n  SIM_GlesNote(\"version\", (const char *)glGetString(GL_VERSION)); SIM_GlesNote(\"renderer\", (const char *)glGetString(GL_RENDERER));\n  SIM_GlesNote(\"context\", SDL_GL_GetCurrentContext() ? \"current\" : SDL_GetError());\n#endif\n", "SIM_GlesLoad(")
patch("libraries/sim/src/sim_main.cpp", "  glEnable(GL_DEBUG_OUTPUT);\n  glDebugMessageCallback(MessageCallback, 0);\n",
      "  if (glDebugMessageCallback) {\n    glEnable(GL_DEBUG_OUTPUT);\n    glDebugMessageCallback(MessageCallback, 0);\n  }\n",
      "if (glDebugMessageCallback)")
patch("libraries/sim/src/sim_gui.cpp", '	const char * glsl_version = "#version 420";',
      '#if defined(SIM_GLES)\n	const char * glsl_version = "#version 300 es";\n#else\n	const char * glsl_version = "#version 420";\n#endif',
      '"#version 300 es"')
patch("libraries/sim/src/imgui/imgui_impl_opengl3.cpp", '#include "simulator/imgui/imgui.hpp"\n',
      '#if defined(SIM_GLES) && !defined(IMGUI_IMPL_OPENGL_ES3)\n#define IMGUI_IMPL_OPENGL_ES3 /* SIM_GLES */\n#endif\n#if defined(SIM_GLES) && !defined(IMGUI_IMPL_OPENGL_LOADER_CUSTOM)\n#define IMGUI_IMPL_OPENGL_LOADER_CUSTOM /* SIM_GLES: the OpenGL declarations of libntr */\n#endif\n#include "simulator/imgui/imgui.hpp"\n',
      "/* SIM_GLES */")
patch("libraries/sim/src/imgui/imgui_impl_opengl3.cpp", "#elif defined(IMGUI_IMPL_OPENGL_ES3)\n#if (defined(__APPLE__)",
      "#elif defined(IMGUI_IMPL_OPENGL_ES3) && !defined(IMGUI_IMPL_OPENGL_LOADER_CUSTOM) /* SIM_GLES: libntr's own loader */\n#if (defined(__APPLE__)",
      "SIM_GLES: libntr's own loader")
# (FULLDEX_SHOT's picture: OpenGL ES reads RGBA)
p = os.path.join(L, "libraries/sim/src/sim_main.cpp")
s = rd(p)
old = "  glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, px);\n"
if old in s and "SIM_GLES shot" not in s:
    s = s.replace(old, "#if defined(SIM_GLES) /* SIM_GLES shot */\n  { unsigned char *rgba = (unsigned char *)malloc((size_t)w * h * 4); if (rgba) {\n"
                       "    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rgba);\n"
                       "    for (size_t i = 0; i < (size_t)w * h; i++) { px[i * 3] = rgba[i * 4]; px[i * 3 + 1] = rgba[i * 4 + 1]; px[i * 3 + 2] = rgba[i * 4 + 2]; }\n"
                       "    free(rgba); } }\n#else\n" + old + "#endif\n")
    wr(p, s); print("sim_main.cpp: the picture in RGBA")
