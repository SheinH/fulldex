"""Exercise native HGSS window and projection fixes without a ROM or Android device."""
from pathlib import Path
import runpy
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
ANDROID = ROOT / "tools/android/native"


class NativeTransitions(unittest.TestCase):
    def test_wipe_patch(self):
        patch = runpy.run_path(ROOT / "tools/native/hgss_fixes.py")["patch_wipe_scanlines"]
        with tempfile.TemporaryDirectory() as tmp:
            source = Path(tmp) / "src/screen_fade_effects.c"
            source.parent.mkdir()
            source.write_text("""    ScreenWipeScanlines_FreeBuffer(scanlines);
        memcpy(buffer->left, buffer->nextLeft, sizeof(buffer->left) + sizeof(buffer->right));
""")
            patch(tmp)
            body = source.read_text()
            self.assertLess(body.index("NULL, NULL"), body.index("FreeBuffer"))
            self.assertLess(body.index("memcpy"), body.index("buffer->window, buffer->left"))
            patch(tmp)
            self.assertEqual(source.read_text(), body)

    @unittest.skipUnless(shutil.which("c++"), "needs a host C++ compiler")
    def test_native_transitions(self):
        view = (ANDROID / "ntr_view.cpp").read_text()
        masks = view[view.index("struct WipeRows"):view.index("struct Effects")]
        shutter = view[view.index("    std::vector<uint32_t> presentation;"):view.index("    void PickScene(")]
        patch = runpy.run_path(ANDROID / "build_android_ntr_kit.py")["patch_g3_clip_w"]
        with tempfile.TemporaryDirectory() as tmp:
            source = Path(tmp) / "test.cpp"
            source.write_text("""
#include "fd_view.h"
#include <algorithm>
#include <cassert>
#include <vector>
""" + masks + """
struct ScreenImage { const uint32_t *pixels; const uint8_t *flags; };
constexpr int LAYER_OBJ = 16;
int LayerClass(int value) { return value; }
struct View {
    struct { bool wide, edgeFill; } scene;
    std::vector<uint32_t> px[1];
    std::vector<uint8_t> fl[1];
""" + shutter + """
};
using s32 = int32_t;
struct Vertex { uint32_t w; };
bool submitted;
void submit(Vertex *mPolygonVerts, int numVerts) {
    for(int i=0; i < numVerts; i++) {
        mPolygonVerts[i].w &= 0xffffff;
    }
    submitted = true;
}
int main() {
    FdEngineLayers e{};
    e.topScreen = 1;
    e.dispcnt = 0x13f18;
    e.win0h = 255;
    e.win0v = 160;
    e.winin = 31;
    e.winout = 18;
    int16_t l[192]{}, r[192]{};
    // Original DS Hiker circle at radius 256, center (128,288).
    l[33] = 106; r[33] = 150;
    l[48] = 39; r[48] = 217;
    FD_WipeRows(0, 0, l, r);
    l[33] = 0;
    for (int x = 0; x < 256; ++x) {
        assert(WindowMask(e,0,x,33,0) == (x >= 106 && x < 150 ? 31 : 18));
        assert(WindowMask(e,0,x,48,0) == (x >= 39 && x < 217 ? 31 : 18));
        assert(WindowMask(e,1,x,33,0) == (x < 255 ? 31 : 18));
    }
    e.dispcnt &= ~0x2000;
    assert(WindowMask(e,0,0,33,0) == 63);
    e.dispcnt |= 0x2000;
    FD_WipeRows(0,0,nullptr,nullptr);
    assert(WindowMask(e,0,0,33,0) == 31);
    assert(WindowMask(e,0,255,33,0) == 18);

    View v{};
    v.px[0].resize(256*192);
    v.fl[0].resize(256*192);
    for (int y=0; y<192; ++y) v.px[0][256*y+254] = 42;
    for (bool wide : {false,true}) {
        v.scene = {wide,!wide};
        ScreenImage top{};
        v.ContinueShutter(e,top);
        for (int y=0; y<192; ++y) {
            assert(top.pixels[256*y+255] == (y < 160 ? 42 : 0));
            assert(v.px[0][256*y+255] == 0);
        }
    }
    e.win0h = 254;
    ScreenImage top{};
    v.ContinueShutter(e,top);
    assert(!top.pixels);

    // The first presentation after skipped VBlanks can already contain
    // the battle shutter while the scene picker still sees the field.
    v.scene = {true,false};
    std::fill(v.px[0].begin(), v.px[0].end(), 0);
    std::fill_n(v.px[0].begin(), 183*256, 0x282838);
    assert(!v.SpriteShutter()); // no sprite at either edge
    v.fl[0][140*256+255] = LAYER_OBJ; // only the right edge is a sprite
    assert(v.SpriteShutter());
    v.px[0][140*256+128] = 1;
    assert(!v.SpriteShutter()); // a real picture between matching edges
    v.px[0][140*256+128] = 0x282838;
    v.px[0][140*256+255] = 0;
    assert(!v.SpriteShutter());

    Vertex verts[] = {{0xffffffff}, {0xfffffffe}, {0}, {1}};
    submit(verts,3);
    assert(!submitted && verts[0].w == 0xffffffff);
    submit(verts,4);
    assert(submitted);
}
""")
            patch(source)
            patch(source)
            exe = Path(tmp) / "test"
            subprocess.run(["c++", "-std=c++17", "-I", ANDROID, source, "-o", exe], check=True)
            subprocess.run([exe], check=True)


if __name__ == "__main__":
    unittest.main()
