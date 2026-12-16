from pathlib import Path
import shlex
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/native"))
import hgss_fixes
import plat_fixes


class NativePlaybackTests(unittest.TestCase):
    def test_smart_fast_probes_survive_rebuilds(self):
        cases = (
            (False, hgss_fixes.patch_watch, "src/main.c",
             ["FieldInput_Update", "Battle_BattleMain", "BattleInput_CheckTouch", "RunTextPrinter", "Task_StartMenu"]),
            (True, plat_fixes.patch_watch, "src/applications/rowan_intro/rowan_intro_app.c",
             ["FieldInput_Update", "Battle_Main", "BattleSystem_MenuInput", "SysTask_RunTextPrinter", "StartMenu_Main"]),
        )
        for platinum, patch_watch, code_rel, functions in cases:
            with self.subTest(platinum=platinum), tempfile.TemporaryDirectory() as work:
                tree = Path(work)
                code_file = tree / code_rel
                code_file.parent.mkdir(parents=True, exist_ok=True)
                code_file.write_text("int main(void) { return 0; }\n")
                source = tree / "src/steps.c"
                source.write_text("".join(f"void {name}(void) {{\n}}\n" for name in functions))
                self.assertTrue(patch_watch(str(tree)))
                first = source.read_text()
                self.assertFalse(patch_watch(str(tree)))
                self.assertEqual(first, source.read_text())
                for name in functions:
                    self.assertEqual(first.count(f'FD_Watch("{name}"'), 1)

    @unittest.skipUnless(shutil.which("sdl2-config") and shutil.which("c++"), "SDL2 and C++ required")
    def test_settings_input_and_schedule(self):
        with tempfile.TemporaryDirectory() as work:
            exe = Path(work) / "native_playback"
            flags = shlex.split(subprocess.check_output(["sdl2-config", "--cflags"], text=True))
            subprocess.run(["c++", *flags, "-std=c++17", "-I", ROOT, Path(__file__).with_suffix(".cpp"), "-o", exe], check=True)
            subprocess.run([exe, work], check=True)

    @unittest.skipUnless(shutil.which("sdl2-config") and shutil.which("c++"), "SDL2 and C++ required")
    def test_native_menu_input_while_dirty_and_texture_reuse(self):
        with tempfile.TemporaryDirectory() as work:
            w = Path(work)
            sim = w / "simulator"
            sim.mkdir()
            (sim / "sim_opengl.h").write_text(r"""#pragma once
#include <cstdint>
#include <SDL.h>
typedef unsigned int GLuint, GLenum;
typedef int GLint, GLsizei;
enum {
    GL_TEXTURE_2D = 1, GL_TEXTURE_BINDING_2D = 2, GL_RGBA = 3, GL_UNSIGNED_BYTE = 4,
    GL_TEXTURE_MIN_FILTER = 5, GL_TEXTURE_MAG_FILTER = 6, GL_LINEAR = 7,
    GL_TEXTURE_SWIZZLE_R = 8, GL_TEXTURE_SWIZZLE_B = 9, GL_BLUE = 10, GL_RED = 11
};
inline int g_texImageCalls = 0, g_texSubImageCalls = 0, g_genTexCalls = 0, g_delTexCalls = 0;
inline void glGetIntegerv(GLenum, GLint* v) { *v = 0; }
inline void glGenTextures(GLsizei, GLuint* t) { *t = ++g_genTexCalls; }
inline void glDeleteTextures(GLsizei, const GLuint*) { ++g_delTexCalls; }
inline void glBindTexture(GLenum, GLuint) {}
inline void glTexParameteri(GLenum, GLenum, GLint) {}
inline void glTexImage2D(GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void*) { ++g_texImageCalls; }
inline void glTexSubImage2D(GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void*) { ++g_texSubImageCalls; }
inline void glReadPixels(GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void*) {}
struct ImVec2 { float x, y; ImVec2(float a = 0, float b = 0) : x(a), y(b) {} };
typedef uintptr_t ImTextureID;
struct ImDrawList { void AddImage(ImTextureID, ImVec2, ImVec2) {} };
struct ImGuiIO { ImVec2 DisplaySize{320, 180}, DisplayFramebufferScale{1, 1}; };
namespace ImGui {
inline ImGuiIO& GetIO() { static ImGuiIO io; return io; }
inline ImDrawList* GetForegroundDrawList() { static ImDrawList dl; return &dl; }
}
extern const unsigned char kCjkJp[] = {0};
extern const unsigned int kCjkJpSize = 0;
extern const unsigned char kCjkKr[] = {0};
extern const unsigned int kCjkKrSize = 0;
extern const unsigned char kCjkSc[] = {0};
extern const unsigned int kCjkScSize = 0;
enum SIM_config_screen_layout_type { SIM_CONFIG_SCREEN_LAYOUT_VERT, SIM_CONFIG_SCREEN_LAYOUT_HORIZ, SIM_CONFIG_SCREEN_LAYOUT_LARGE, SIM_CONFIG_SCREEN_LAYOUT_SINGLE };
struct SIM_pad_settings { int frameCapKey = 0; };
struct SIM_config_type { SIM_config_screen_layout_type screenLayout = SIM_CONFIG_SCREEN_LAYOUT_SINGLE; bool swapScreens = false; int internalResolutionScale = 2; SIM_pad_settings padSettings; };
inline SIM_config_type s_SIM_config;
inline void SIM_Config_SaveConfigFile(SIM_config_type*) {}
inline void SIM_SetInternalResolutionAfterRender(int) {}
namespace SIM::GUI { inline void SetGameLogicPaused(bool) {} }
extern "C" {
inline void FD_ReleaseInputs(bool) {}
inline void FD_FastTouch(bool) {}
inline void FD_ToggleBottomOverlay(void) {}
inline int FD_BottomOverlayOn(void) { return 0; }
}
""")
            src = w / "test_menu.cpp"
            src.write_text(r"""
#include <cassert>
#include <cstdlib>
#include "tools/android/native/native_menu.h"

int main(int argc, char** argv)
{
    assert(argc == 2);
    std::string cfg = std::string(argv[1]) + "/settings.cfg";
    setenv("FDX_CONFIG", cfg.c_str(), 1);
    NativeMenu::Open(true);
    assert(NativeMenu::menu.open && NativeMenu::dirty && NativeMenu::layoutDirty);
    const int initialSel = NativeMenu::menu.selected;
    // Touch tap before first Draw() is ignored safely while layoutDirty is true.
    NativeMenu::Input({}, 10, 10);
    assert(NativeMenu::menu.selected == initialSel);
    // Directional/button inputs while dirty == true before Draw() MUST NOT be dropped.
    MenuInput right{};
    right.right = true;
    NativeMenu::Input(right);
    assert(NativeMenu::menu.selected != initialSel);
    // First Draw() allocates texture once via glTexImage2D.
    NativeMenu::Draw();
    assert(!NativeMenu::dirty && !NativeMenu::layoutDirty);
    assert(g_texImageCalls == 1 && g_texSubImageCalls == 0);
    // Subsequent menu press updates in-place via glTexSubImage2D without reallocating.
    MenuInput left{};
    left.left = true;
    NativeMenu::Input(left);
    NativeMenu::Draw();
    assert(g_texImageCalls == 1 && g_texSubImageCalls == 1);
    // Resize reallocates once via glTexImage2D.
    ImGui::GetIO().DisplaySize = ImVec2(400, 200);
    NativeMenu::Draw();
    assert(g_texImageCalls == 2 && g_texSubImageCalls == 1);
    NativeMenu::Open(false);
    assert(g_delTexCalls == 1);
    return 0;
}
""")
            exe = w / "test_menu"
            flags = shlex.split(subprocess.check_output(["sdl2-config", "--cflags"], text=True))
            subprocess.run(["c++", *flags, "-std=c++17", "-I", w, "-I", ROOT, src, "-o", exe], check=True)
            subprocess.run([exe, work], check=True)

    @unittest.skipUnless(shutil.which("c++"), "C++ required")
    def test_fdx_sdl_shim_clip_state_and_shader_cleanup(self):
        with tempfile.TemporaryDirectory() as work:
            w = Path(work)
            src = w / "test_sdl_shim.cpp"
            src.write_text(r"""
#include <cassert>
#include <cstring>
#include "tools/android/native/fdx_sdl/SDL.h"

namespace {
int g_delShader = 0, g_useProg = 0, g_bindVao = 0, g_bindTex = 0, g_texParam = 0;
int g_uTexCalls = 0, g_drawArrays = 0, g_colorMaskCalls = 0, g_pixelStoreCalls = 0;
float g_lastRect[4] = {};
fdxgl::GLboolean g_lastMask[4] = {};
fdxgl::GLuint g_nextId = 1;

fdxgl::GLuint mCreateShader(fdxgl::GLenum) { return g_nextId++; }
void mDeleteShader(fdxgl::GLuint) { ++g_delShader; }
void mShaderSource(fdxgl::GLuint, fdxgl::GLsizei, const fdxgl::GLchar* const*, const fdxgl::GLint*) {}
void mCompileShader(fdxgl::GLuint) {}
void mGetShaderiv(fdxgl::GLuint, fdxgl::GLenum, fdxgl::GLint* v) { *v = 1; }
void mGetShaderInfoLog(fdxgl::GLuint, fdxgl::GLsizei, fdxgl::GLsizei*, fdxgl::GLchar*) {}
fdxgl::GLuint mCreateProgram() { return g_nextId++; }
void mDeleteProgram(fdxgl::GLuint) {}
void mAttachShader(fdxgl::GLuint, fdxgl::GLuint) {}
void mLinkProgram(fdxgl::GLuint) {}
void mGetProgramiv(fdxgl::GLuint, fdxgl::GLenum, fdxgl::GLint* v) { *v = 1; }
fdxgl::GLint mGetUniformLocation(fdxgl::GLuint, const fdxgl::GLchar* n) {
    if (!strcmp(n, "uTex")) return 10;
    if (!strcmp(n, "uRect")) return 11;
    if (!strcmp(n, "uRects")) return 12;
    return 1;
}
void mUseProgram(fdxgl::GLuint) { ++g_useProg; }
void mUniform1i(fdxgl::GLint loc, fdxgl::GLint) { if (loc == 10) ++g_uTexCalls; }
void mUniform3f(fdxgl::GLint, fdxgl::GLfloat, fdxgl::GLfloat, fdxgl::GLfloat) {}
void mUniform4f(fdxgl::GLint loc, fdxgl::GLfloat a, fdxgl::GLfloat b, fdxgl::GLfloat c, fdxgl::GLfloat d) {
    if (loc == 11) { g_lastRect[0] = a; g_lastRect[1] = b; g_lastRect[2] = c; g_lastRect[3] = d; }
}
void mUniform4fv(fdxgl::GLint, fdxgl::GLsizei, const fdxgl::GLfloat*) {}
void mGenVertexArrays(fdxgl::GLsizei, fdxgl::GLuint* v) { *v = g_nextId++; }
void mBindVertexArray(fdxgl::GLuint) { ++g_bindVao; }
void mBindBuffer(fdxgl::GLenum, fdxgl::GLuint) {}
void mGenTextures(fdxgl::GLsizei, fdxgl::GLuint* v) { *v = g_nextId++; }
void mDeleteTextures(fdxgl::GLsizei, const fdxgl::GLuint*) {}
void mBindTexture(fdxgl::GLenum, fdxgl::GLuint) { ++g_bindTex; }
void mActiveTexture(fdxgl::GLenum) {}
void mBindSampler(fdxgl::GLuint, fdxgl::GLuint) {}
void mTexImage2D(fdxgl::GLenum, fdxgl::GLint, fdxgl::GLint, fdxgl::GLsizei, fdxgl::GLsizei, fdxgl::GLint, fdxgl::GLenum, fdxgl::GLenum, const void*) {}
void mTexSubImage2D(fdxgl::GLenum, fdxgl::GLint, fdxgl::GLint, fdxgl::GLint, fdxgl::GLsizei, fdxgl::GLsizei, fdxgl::GLenum, fdxgl::GLenum, const void*) {}
void mTexParameteri(fdxgl::GLenum, fdxgl::GLenum, fdxgl::GLint) { ++g_texParam; }
void mPixelStorei(fdxgl::GLenum, fdxgl::GLint) { ++g_pixelStoreCalls; }
void mGenFramebuffers(fdxgl::GLsizei, fdxgl::GLuint* v) { *v = g_nextId++; }
void mDeleteFramebuffers(fdxgl::GLsizei, const fdxgl::GLuint*) {}
void mBindFramebuffer(fdxgl::GLenum, fdxgl::GLuint) {}
void mFramebufferTexture2D(fdxgl::GLenum, fdxgl::GLenum, fdxgl::GLenum, fdxgl::GLuint, fdxgl::GLint) {}
void mViewport(fdxgl::GLint, fdxgl::GLint, fdxgl::GLsizei, fdxgl::GLsizei) {}
void mClearColor(fdxgl::GLfloat, fdxgl::GLfloat, fdxgl::GLfloat, fdxgl::GLfloat) {}
void mClear(fdxgl::GLbitfield) {}
void mEnable(fdxgl::GLenum) {}
void mDisable(fdxgl::GLenum) {}
fdxgl::GLboolean mIsEnabled(fdxgl::GLenum) { return 0; }
void mBlendEquation(fdxgl::GLenum) {}
void mBlendEquationSeparate(fdxgl::GLenum, fdxgl::GLenum) {}
void mBlendFuncSeparate(fdxgl::GLenum, fdxgl::GLenum, fdxgl::GLenum, fdxgl::GLenum) {}
void mDrawArrays(fdxgl::GLenum, fdxgl::GLint, fdxgl::GLsizei) { ++g_drawArrays; }
void mGetIntegerv(fdxgl::GLenum e, fdxgl::GLint* v) {
    if (e == fdxgl::VIEWPORT) { v[0] = 0; v[1] = 0; v[2] = 100; v[3] = 100; }
    else *v = 4;
}
void mGetBooleanv(fdxgl::GLenum e, fdxgl::GLboolean* v) {
    if (e == fdxgl::COLOR_WRITEMASK) { v[0] = 1; v[1] = 0; v[2] = 1; v[3] = 0; }
}
void mColorMask(fdxgl::GLboolean r, fdxgl::GLboolean g, fdxgl::GLboolean b, fdxgl::GLboolean a) {
    ++g_colorMaskCalls; g_lastMask[0] = r; g_lastMask[1] = g; g_lastMask[2] = b; g_lastMask[3] = a;
}
const unsigned char* mGetString(fdxgl::GLenum) { return (const unsigned char*)"OpenGL ES 3.0"; }
void mReadPixels(fdxgl::GLint, fdxgl::GLint, fdxgl::GLsizei, fdxgl::GLsizei, fdxgl::GLenum, fdxgl::GLenum, void*) {}
} // namespace

extern "C" void* fdx_gl_proc(const char* name) {
#define M(n) if (!strcmp(name, "gl" #n)) return (void*)&m##n;
    M(CreateShader) M(DeleteShader) M(ShaderSource) M(CompileShader) M(GetShaderiv) M(GetShaderInfoLog)
    M(CreateProgram) M(DeleteProgram) M(AttachShader) M(LinkProgram) M(GetProgramiv) M(GetUniformLocation)
    M(UseProgram) M(Uniform1i) M(Uniform3f) M(Uniform4f) M(Uniform4fv) M(GenVertexArrays) M(BindVertexArray)
    M(BindBuffer) M(GenTextures) M(DeleteTextures) M(BindTexture) M(ActiveTexture) M(BindSampler)
    M(TexImage2D) M(TexSubImage2D) M(TexParameteri) M(PixelStorei) M(GenFramebuffers) M(DeleteFramebuffers)
    M(BindFramebuffer) M(FramebufferTexture2D) M(Viewport) M(ClearColor) M(Clear) M(Enable) M(Disable)
    M(IsEnabled) M(BlendEquation) M(BlendEquationSeparate) M(BlendFuncSeparate) M(DrawArrays)
    M(GetIntegerv) M(GetBooleanv) M(ColorMask) M(GetString) M(ReadPixels)
#undef M
    return nullptr;
}

int main() {
    SDL_Renderer r;
    r.outW = 100; r.outH = 100;
    SDL_Texture* t = SDL_CreateTexture(&r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, 16, 16);
    assert(t != nullptr);
    // 2 programs linked (prog + fillProg) -> 4 shaders deleted, uTex set once in Setup().
    assert(g_delShader == 4);
    assert(g_uTexCalls == 1);
    const int useProgAfterSetup = g_useProg;
    const int texParamAfterCreate = g_texParam;
    // Two identical RenderCopy calls reuse cached program, VAO, texture, and filter.
    assert(SDL_RenderCopy(&r, t, nullptr, nullptr) == 0);
    assert(SDL_RenderCopy(&r, t, nullptr, nullptr) == 0);
    assert(g_uTexCalls == 1);
    assert(g_useProg == useProgAfterSetup);
    assert(g_bindVao == 1);
    assert(g_texParam == texParamAfterCreate);
    // SDL_RenderFillRects honors r.clipOn: fully outside rect produces no draw.
    SDL_Rect clip = {10, 10, 20, 20};
    SDL_RenderSetClipRect(&r, &clip);
    const int drawsBefore = g_drawArrays;
    SDL_Rect outside = {50, 50, 10, 10};
    SDL_RenderFillRect(&r, &outside);
    assert(g_drawArrays == drawsBefore);
    // Partially overlapping rect is clipped to [10..20, 10..20] -> w=10, h=10 -> NDC w=0.2, h=-0.2.
    SDL_Rect partial = {0, 0, 20, 20};
    SDL_RenderFillRect(&r, &partial);
    assert(g_drawArrays == drawsBefore + 1);
    assert(std::fabs(g_lastRect[2] - 0.2f) < 1e-4f && std::fabs(g_lastRect[3] + 0.2f) < 1e-4f);
    // FdxGlState saves and restores COLOR_WRITEMASK and pixel store alignment.
    FdxGlState st;
    st.Save();
    const int psBefore = g_pixelStoreCalls;
    st.Load();
    assert(g_colorMaskCalls == 1 && g_lastMask[0] == 1 && g_lastMask[1] == 0 && g_lastMask[2] == 1 && g_lastMask[3] == 0);
    assert(g_pixelStoreCalls == psBefore + 3);
    SDL_DestroyTexture(t);
    return 0;
}
""")
            exe = w / "test_sdl_shim"
            subprocess.run(["c++", "-std=c++17", "-I", ROOT, src, "-o", exe], check=True)
            subprocess.run([exe], check=True)

    def test_kit_patch_marks_idempotent_and_unique(self):
        import ast
        script = ROOT / "tools/android/native/build_android_ntr_kit.py"
        tree = ast.parse(script.read_text(), filename=str(script))
        # Inspect every patch_once / insert_before / insert_after / wrap_once call with literal args.
        marks_by_fn = {}
        for fn in [n for n in ast.walk(tree) if isinstance(n, ast.FunctionDef)]:
            marks = []
            for node in ast.walk(fn):
                if not isinstance(node, ast.Call) or not isinstance(node.func, ast.Name):
                    continue
                name = node.func.id
                if name not in ("patch_once", "insert_before", "insert_after", "wrap_once"):
                    continue
                args = node.args
                if name in ("patch_once", "insert_before", "insert_after") and len(args) == 4:
                    code_arg, mark_arg = args[2], args[3]
                elif name == "wrap_once" and len(args) == 5:
                    code_arg, mark_arg = None, args[4]
                else:
                    continue
                if not isinstance(mark_arg, ast.Constant) or not isinstance(mark_arg.value, str):
                    continue
                mark = mark_arg.value
                marks.append((node.lineno, mark))
                if name == "wrap_once":
                    parts = [a.value for a in args[1:4] if isinstance(a, ast.Constant) and isinstance(a.value, str)]
                    if len(parts) == 3:
                        combined = parts[1] + parts[0] + parts[2]
                        self.assertIn(mark, combined, f"{fn.name}:{node.lineno} mark {mark!r} missing from wrapped text")
                elif isinstance(code_arg, ast.Constant) and isinstance(code_arg.value, str):
                    if name == "patch_once":
                        combined = code_arg.value
                    elif name == "insert_before" and isinstance(args[1], ast.Constant) and isinstance(args[1].value, str):
                        combined = code_arg.value + args[1].value
                    elif name == "insert_after" and isinstance(args[1], ast.Constant) and isinstance(args[1].value, str):
                        combined = args[1].value + code_arg.value
                    else:
                        combined = None
                    if combined is not None:
                        ok = (mark in combined) or (
                            name == "patch_once" and any(combined.endswith(mark[:k]) for k in range(12, len(mark)))
                        )
                        self.assertTrue(ok, f"{fn.name}:{node.lineno} mark {mark!r} missing from replacement")
            marks_by_fn[fn.name] = marks
        self.assertIn("FD_OAM_PARTIAL_CLEAR", [m for _, m in marks_by_fn.get("patch_sim_main_cpp", [])])
        # Verify no two marks in patch_sim_main_cpp are identical or substring-colliding.
        sm_marks = marks_by_fn.get("patch_sim_main_cpp", [])
        for i, (li, mi) in enumerate(sm_marks):
            for j, (lj, mj) in enumerate(sm_marks):
                if i == j:
                    continue
                self.assertNotIn(mi, mj, f"patch_sim_main_cpp mark collision: {mi!r} (L{li}) in {mj!r} (L{lj})")

    def test_eidos_host_patch_hunks_valid(self):
        import re
        lines = (ROOT / "tools/android/native/eidos/host.patch").read_text().splitlines()
        i = 0
        hunks = 0
        while i < len(lines):
            m = re.match(r"^@@ -(\d+),(\d+) \+(\d+),(\d+) @@", lines[i])
            if m:
                hunks += 1
                _, oc, _, nc = map(int, m.groups())
                i += 1
                old_n = new_n = 0
                while i < len(lines) and not lines[i].startswith(("@@ ", "--- ", "+++ ")):
                    hl = lines[i]
                    if hl.startswith("+"):
                        new_n += 1
                    elif hl.startswith("-"):
                        old_n += 1
                    else:
                        old_n += 1
                        new_n += 1
                    i += 1
                self.assertEqual((old_n, new_n), (oc, nc))
                continue
            i += 1
        self.assertGreater(hunks, 0)


if __name__ == "__main__":
    unittest.main()
