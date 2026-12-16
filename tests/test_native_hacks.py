#!/usr/bin/env python3
"""Unit tests for native Gen 4 ROM hack ports, shared 64-bit HGSS fixes, and Android --hack helpers."""
import importlib.util
import os
import re
import struct
import sys
import tempfile
import types
import unittest

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def _load_module(name, path, pkg_dir=None):
    kw = {"submodule_search_locations": [pkg_dir]} if pkg_dir else {}
    spec = importlib.util.spec_from_file_location(name, path, **kw)
    mod = importlib.util.module_from_spec(spec)
    sys.modules[name] = mod
    spec.loader.exec_module(mod)
    return mod


def _rd(path):
    with open(path) as f:
        return f.read()


def _wr(path, text):
    with open(path, "w") as f:
        f.write(text)


def _wrb(path, data):
    with open(path, "wb") as f:
        f.write(data)


def _build_synthetic_nds(code, arm9):
    """Build a minimal uncompressed NDS image with a 0x200-byte header and ARM9 payload."""
    hdr = bytearray(0x200)
    hdr[0x0C:0x10] = code.encode("ascii")
    arm9_off = 0x200
    struct.pack_into("<I", hdr, 0x20, arm9_off)
    struct.pack_into("<I", hdr, 0x2C, len(arm9))
    arm7_off = arm9_off + len(arm9)
    struct.pack_into("<I", hdr, 0x30, arm7_off)
    struct.pack_into("<I", hdr, 0x3C, 0)
    return bytes(hdr) + arm9


class TestHgssFixes(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.hf = _load_module("test_hgss_fixes", os.path.join(REPO, "tools", "native", "hgss_fixes.py"))

    def test_choice_cursor_views(self):
        with tempfile.TemporaryDirectory() as tree:
            folder = os.path.join(tree, "gensrc", "asm_data")
            os.makedirs(folder)
            path = os.path.join(folder, "touchscreen_menu_data_raw.c")
            labels = {
                "YesNoCursorX": [128, 0],
                "YesNoCursorY": [72, 0, 128, 0, 120, 0],
                "ListCursorX": [0],
                "ListCursorY": [1],
                "ListCursorAnim": list(range(2, 168)),
            }
            with open(path, "w") as f:
                for name, data in labels.items():
                    body = ", ".join(f"0x{v:02X}" for v in data)
                    f.write(f"const unsigned char gTouchscreenChoiceMenu{name}[{len(data)}] = {{{body}}};\n")
            self.hf.patch_choice_cursors(tree)
            patched = _rd(path)
            self.hf.patch_choice_cursors(tree)
            self.assertEqual(_rd(path), patched)

            def view(name):
                body = patched.split(name + "[")[1].split("}")[0]
                return bytes(int(v, 16) for v in re.findall(r"0x[0-9A-F]{2}", body))

            self.assertEqual(view("YesNoCursorX")[::4], bytes([128, 128]))
            self.assertEqual(view("YesNoCursorY")[::4], bytes([72, 120]))
            for offset, column in enumerate(("X", "Y", "Anim")):
                data = view("ListCursor" + column)
                for count in range(2, 9):
                    for selection in range(count):
                        index = (count - 2) * 24 + selection * 3
                        self.assertEqual(data[index], index + offset)

    def test_level_up_window(self):
        with tempfile.TemporaryDirectory() as tree:
            folder = os.path.join(tree, "src", "battle")
            os.makedirs(folder)
            path = os.path.join(folder, "battle_command.c")
            _wr(path, """case STATE_GET_EXP_LEVEL_UP_SUMMARY_INIT:
    AddWindowParameterized(bgConfig, window, GF_BG_LYR_MAIN_2, 0x11, 0x7, 14, 12, 11, 9 + 1);
    print(&msg, 0, 16 * i, 0);
    print(&msg, 80, 16 * i, 0);
    FillWindowPixelRect(window, 0xF, 80, 0, 36, 96);
    print(&msg, 72, 16 * i, 2);
case STATE_GET_EXP_CHECK_LEARN_MOVE:
    print(&msg, 0, 16 * i, 0);
""")
            self.hf.patch_level_up_stats(tree)
            result = _rd(path)
            self.assertIn("0x10, 0x7, 15, 10, 11", result)
            self.assertEqual(result.count("13 * i"), 3)
            self.assertIn("88, 0, 32, 80", result)
            self.assertIn("&msg, 88, 13 * i", result)
            self.assertIn("&msg, 80, 13 * i", result)
            self.assertEqual(result.count("16 * i"), 1)
            self.hf.patch_level_up_stats(tree)
            self.assertEqual(_rd(path), result)

    def test_summary_watch_in_reused_tree(self):
        with tempfile.TemporaryDirectory() as tree:
            os.makedirs(os.path.join(tree, "src"))
            main = os.path.join(tree, "src", "main.c")
            summary = os.path.join(tree, "src", "pokemon_summary.c")
            _wr(main, 'const char *FD_GameCode(void) { return "IPKE"; }\n'
                      'const char *FD_AppSections(void) { return "Battle=main"; }\n'
                      'const OverlayManagerTemplate gOverlayTemplate_Battle = '
                      '{ Battle_Init, Battle_Main, Battle_Exit, FS_OVERLAY_ID_NONE };\n')
            _wr(summary, "".join("BOOL PokemonSummary_%s(void) {\n    return TRUE;\n}\n"
                                 % step for step in ("Init", "Main", "Exit")))
            data = os.path.join(tree, "gensrc", "asm_data")
            os.makedirs(data)
            _wr(os.path.join(data, "pokemon_summary_data_typed.c"), "")
            self.assertTrue(self.hf.patch_watch(tree))
            self.assertIn("Battle=main;PokemonSummary=main", _rd(main))
            self.assertEqual(_rd(summary).count('FD_Watch("app:PokemonSummary"'), 3)
            self.assertEqual(_rd(summary).count('FD_Watch("appmain:PokemonSummary"'), 1)
            self.assertFalse(self.hf.patch_watch(tree))

    def _make_tree(self, root, wm_native_size=0x1E00):
        for rel, content in [
            ("src/sound.c", "typedef struct { u8 heap_buf[SND_HEAP_SIZE]; } SND_WORK;\n"),
            ("port/fd_hg_pc.c", "void MIi_CpuClearFast(u32 data, void *dest, u32 size) {\n"
                                "    u32 *d = dest;\n"
                                "    for (u32 i = 0; i < size / 4; i++) d[i] = data;\n}\n"),
            ("src/field/field_move_cut_in.c",
             "BOOL FieldMoveCutIn_StepFreeMonGraphics(FieldMoveCutIn *cutIn) {\n"
             "    FieldMoveCutIn_FreeMonResources(cutIn);\n"
             "    return TRUE;\n}\n"),
            ("src/bg_window.c",
             "static void LoadBgVramScr(u8 bgId, const void *data, u32 offset, u32 size) {\n"
             "    DC_FlushRange(data, size);\n}\n"
             "static void LoadBgVramChar(u8 bgId, const void *data, u32 offset, u32 size) {\n"
             "    DC_FlushRange(data, size);\n}\n"),
            ("src/wireless_manager.c", "struct { u8 systemBuffer[0xF00]; };\n"),
            ("src/pokemon_summary_scene.c", "G3_SwapBuffers(GX_SORTMODE_AUTO, GX_BUFFERMODE_Z);\n"
                                            "reg_G3_SWAP_BUFFERS = 1; /* FULLDEX_NTR */\n"),
            ("src/main.c", "int main(void) { return 0; }\n"),
            ("src/application/main_menu/mystery_gift_beacon.c", "struct { u8 wmBuffer[0xF00]; };\n"),
            ("include/wifi_setup/wifi_setup_access_points.h", "struct { u8 wmWork[0xF00]; };\n"),
            ("include/wifi_setup/wifi_setup_share.h", "struct { u8 wmWork[0xF00]; };\n"),
            ("include/wifi_setup/wifi_setup_local_wireless.h", "struct { u8 wmBuf[0xF00]; };\n"),
        ]:
            p = os.path.join(root, "tree", rel)
            os.makedirs(os.path.dirname(p), exist_ok=True)
            _wr(p, content)

        wm_h = os.path.join(root, "kit", "inc", "subprojects", "libntr", "include", "nitro", "wm", "common", "wm.h")
        os.makedirs(os.path.dirname(wm_h), exist_ok=True)
        fifo = 0x100
        rem = wm_native_size - 2 * fifo
        arm9 = rem // 2
        arm7 = rem // 4
        status = rem - arm9 - arm7
        _wr(
            wm_h,
            "#ifdef SDK_ARM9\n"
            "#define WM_ARM9WM_BUF_SIZE 0x100\n"
            "#else\n"
            "#define WM_ARM9WM_BUF_SIZE 0x%X\n"
            "#define WM_ARM7WM_BUF_SIZE 0x%X\n"
            "#define WM_STATUS_BUF_SIZE 0x%X\n"
            "#define WM_FIFO_BUF_SIZE 0x%X\n"
            "#endif\n" % (arm9, arm7, status, fifo),
        )
        return os.path.join(root, "tree"), os.path.join(root, "kit")

    def test_apply_all_and_idempotent(self):
        with tempfile.TemporaryDirectory() as d:
            tree, kit = self._make_tree(d, wm_native_size=0x1E00)
            self.hf.apply_all(tree, kit_dir=kit)

            self.assertIn("SND_HEAP_SIZE + 0x80000", _rd(os.path.join(tree, "src/sound.c")))
            self.assertIn("FD_GameCode", _rd(os.path.join(tree, "src/main.c")))
            portrait = _rd(os.path.join(tree, "src/pokemon_summary_scene.c"))
            self.assertIn("G3_SwapBuffers(GX_SORTMODE_AUTO, GX_BUFFERMODE_Z);", portrait)
            self.assertIn("G3_SwapBuffers(GX_SORTMODE_MANUAL, GX_BUFFERMODE_Z);", portrait)
            self.assertNotIn("reg_G3_SWAP_BUFFERS", portrait)
            self.assertIn("(size + 3) / 4", _rd(os.path.join(tree, "port/fd_hg_pc.c")))
            self.assertIn("Sprite_Delete(cutIn->monSprite);",
                          _rd(os.path.join(tree, "src/field/field_move_cut_in.c")))
            bg = _rd(os.path.join(tree, "src/bg_window.c"))
            self.assertIn("FULLDEX_HGSS_BG_SCR_GUARD", bg)
            self.assertIn("FULLDEX_HGSS_BG_CHAR_GUARD", bg)
            for rel, _ in self.hf.WM_BUFFERS:
                self.assertIn("[0x1E00]", _rd(os.path.join(tree, rel)))

            snap = {rel: _rd(os.path.join(tree, rel)) for rel in (
                "src/sound.c", "port/fd_hg_pc.c", "src/field/field_move_cut_in.c",
                "src/bg_window.c", "src/wireless_manager.c", "src/pokemon_summary_scene.c")}
            self.hf.apply_all(tree, kit_dir=kit)
            for rel, before in snap.items():
                self.assertEqual(_rd(os.path.join(tree, rel)), before)

    def test_wm_buffers_skipped_when_kit_is_ds_size(self):
        with tempfile.TemporaryDirectory() as d:
            tree, kit = self._make_tree(d, wm_native_size=0xF00)
            self.hf.patch_wm_buffers(tree, kit)
            for rel, _ in self.hf.WM_BUFFERS:
                self.assertIn("[0xF00]", _rd(os.path.join(tree, rel)))

    def test_parse_c_int_expr_safe(self):
        self.assertEqual(self.hf._parse_c_int_expr("0x400UL /* comment */"), 0x400)
        self.assertEqual(self.hf._parse_c_int_expr("(WM_BASE + 0x100) * 2", {"WM_BASE": 0x200}), 0x600)
        self.assertEqual(self.hf._parse_c_int_expr("1 << 11 // shift"), 2048)
        for bad in ("__import__('os').system('true')", "open('/etc/passwd')", "1.5", "'str'"):
            with self.assertRaises((ValueError, SyntaxError)):
                self.hf._parse_c_int_expr(bad)

    def test_missing_anchor_calls_fail(self):
        with tempfile.TemporaryDirectory() as d:
            os.makedirs(os.path.join(d, "src"))
            _wr(os.path.join(d, "src/sound.c"), "/* unrelated */\n")
            errors = []
            with self.assertRaises(RuntimeError):
                def _fail(msg):
                    errors.append(msg)
                    raise RuntimeError(msg)
                self.hf.patch_sound_heap(d, fail=_fail)
            self.assertTrue(errors)


class TestHgssHack(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.hh = _load_module(
            "test_hgss_hack",
            os.path.join(REPO, "tools", "native", "hacks", "hgss", "hgss_hack.py"),
        )

    def test_hack_rom_codes(self):
        with tempfile.TemporaryDirectory() as d:
            for code, want_game in (("IPKE", "heartgold"), ("IPGE", "soulsilver")):
                p = os.path.join(d, code + ".nds")
                _wrb(p, _build_synthetic_nds(code, b"\x00" * 16))
                self.assertEqual(self.hh.hack_rom(p), (want_game, code))

            bad = os.path.join(d, "CPUE.nds")
            _wrb(bad, _build_synthetic_nds("CPUE", b"\x00" * 16))
            with self.assertRaises(RuntimeError):
                self.hh.hack_rom(bad, fail=lambda m: (_ for _ in ()).throw(RuntimeError(m)))

    def test_patch_marts_apply_idempotent_and_restore(self):
        with tempfile.TemporaryDirectory() as d:
            arm9_len = (self.hh.BADGE_MART[0] - self.hh.ARM9_BASE) + 4 * self.hh.BADGE_MART[1] + 16
            arm9 = bytearray(arm9_len)
            src_lines = []
            addr = 0x020FBA54
            for i in range(30):
                off = addr - self.hh.ARM9_BASE
                struct.pack_into("<3H", arm9, off, 100 + i, 200 + i, 0xFFFF)
                src_lines.append("const u16 _%08X[] = { 1, 2, 0xFFFF };" % addr)
                addr += 6

            badge_off = self.hh.BADGE_MART[0] - self.hh.ARM9_BASE
            src_lines.append("const struct BadgeMartItems _%08X[] = {" % self.hh.BADGE_MART[0])
            for i in range(self.hh.BADGE_MART[1]):
                struct.pack_into("<2H", arm9, badge_off + 4 * i, 10 + i, (i % 9) + 1)
                src_lines.append("    { 1, 1 },")
            src_lines.append("};")
            clean_src = "\n".join(src_lines) + "\n"

            rom_path = os.path.join(d, "hack.nds")
            _wrb(rom_path, _build_synthetic_nds("IPKE", bytes(arm9)))

            tree = os.path.join(d, "tree")
            os.makedirs(os.path.join(tree, "src"))
            mart_c = os.path.join(tree, "src", "scrcmd_mart.c")
            _wr(mart_c, clean_src)

            self.hh.patch_marts(tree, rom_path)
            patched = _rd(mart_c)
            self.assertIn("const u16 _020FBA54[] = { 100, 200, 0xFFFF };", patched)
            self.assertIn("    { 10, 1 },", patched)
            self.assertTrue(os.path.exists(mart_c + ".fulldex-clean"))

            self.hh.patch_marts(tree, rom_path)
            self.assertEqual(_rd(mart_c), patched)

            self.hh.patch_marts(tree, None)
            self.assertEqual(_rd(mart_c), clean_src)

    def test_patch_marts_rejects_unterminated_list(self):
        with tempfile.TemporaryDirectory() as d:
            arm9 = bytearray(0x020FC000 - self.hh.ARM9_BASE)
            rom_path = os.path.join(d, "bad.nds")
            _wrb(rom_path, _build_synthetic_nds("IPKE", bytes(arm9)))
            tree = os.path.join(d, "tree")
            os.makedirs(os.path.join(tree, "src"))
            _wr(os.path.join(tree, "src", "scrcmd_mart.c"), "const u16 _020FBA54[] = { 1, 0xFFFF };\n")
            with self.assertRaises(RuntimeError):
                self.hh.patch_marts(tree, rom_path, fail=lambda m: (_ for _ in ()).throw(RuntimeError(m)))


class TestPlatCodeEdits(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        plat_dir = os.path.join(REPO, "tools", "native", "hacks", "plat")
        cls.plat = _load_module("test_fd_hack_plat", os.path.join(plat_dir, "__init__.py"), pkg_dir=plat_dir)
        cls.tce = _load_module("test_plat_tce", os.path.join(plat_dir, "test_code_edits.py"))

    def test_find_and_port_typematchup_limit(self):
        ce = self.plat.code_edits
        ram = self.tce.RAM
        pad = b"\x00\x00" * 8
        one = pad + self.tce.fake_function(112) + pad
        self.assertEqual(ce.find_typematchup_limit(one, ram), (ram + 16 + 4, 112))
        self.assertEqual(ce.find_typematchup_limit(pad + self.tce.fake_function(144) + pad, ram)[1], 144)
        self.assertIsNone(ce.find_typematchup_limit(one + self.tce.fake_function(112), ram))
        nopool = pad + self.tce.fake_function(112)[:-12] + b"\x00" * 12 + pad
        self.assertIsNone(ce.find_typematchup_limit(nopool, ram))

        with tempfile.TemporaryDirectory() as d:
            os.makedirs(os.path.join(d, "src", "battle"))
            rel = ce.BATTLE_LIB
            src = (
                "static const u8 sTypeMatchupMultipliersBuiltin[][3] = {\n    { 0, 5, 5 },\n    { 0xFF, 0xFF, 0 },\n};\n"
                + ce.ROWS_DECL
                + "    if (idx >= (%s)) {\n        idx = r %% (%s);\n" % (ce.UPSTREAM_LIMIT, ce.UPSTREAM_LIMIT)
            )
            _wr(os.path.join(d, rel), src)
            tree = self.plat.tables.Tree(d)

            class FakeRom:
                overlays = [None] * 17
                def area(self, k):
                    return ram, one

            r = ce.port_typematchup_limit(tree, FakeRom())
            text = _rd(os.path.join(d, rel))
            self.assertEqual(r["status"], "ported")
            self.assertEqual(text.count("FD_HACK_TYPEMATCHUP_ROWS(sFdTypeChartRows)"), 2)
            self.assertIn("#define FD_HACK_TYPEMATCHUP_ROWS(r) ((r) < 112 ? (r) : 112)", text)
            self.assertTrue(os.path.exists(os.path.join(d, rel) + ".fdclean"))

            r2 = ce.port_typematchup_limit(tree, FakeRom())
            self.assertEqual(r2["status"], "ported")
            self.assertEqual(_rd(os.path.join(d, rel)), text)

            back = ce.restore(tree, [rel])
            self.assertEqual(back, [rel])
            self.assertEqual(_rd(os.path.join(d, rel)), src)
            self.assertFalse(os.path.exists(os.path.join(d, rel) + ".fdclean"))


class TestAndroidBuilderHelpers(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls._saved = {k: sys.modules.get(k) for k in ("plat_build", "hgss_build")}
        pb = types.ModuleType("plat_build")
        pb.__file__ = os.path.join(REPO, "tools", "android", "native", "plat_build.py")
        pb.CODES = {"CPUE": "us"}
        pb.check_rom = lambda p: "CPUE"
        pb.source = lambda *a, **kw: ""
        pb.gen = lambda *a, **kw: None
        hb = types.ModuleType("hgss_build")
        hb.__file__ = os.path.join(REPO, "tools", "android", "native", "hgss_build.py")
        hb.GAMES = {"IPKE": ("heartgold",), "IPGE": ("soulsilver",)}
        hb.code_fingerprint = lambda p: "0000000000000000"
        hb.step = lambda s: None
        hb.fail = lambda m: (_ for _ in ()).throw(RuntimeError(m))
        hb.run = lambda *a, **kw: None
        sys.modules["plat_build"] = pb
        sys.modules["hgss_build"] = hb
        cls.pba = _load_module(
            "test_plat_build_android",
            os.path.join(REPO, "tools", "android", "native", "plat_build_android.py"),
        )

    @classmethod
    def tearDownClass(cls):
        for k, v in cls._saved.items():
            if v is None:
                sys.modules.pop(k, None)
            else:
                sys.modules[k] = v

    def test_ndk_parts_stripped_and_full_layout(self):
        with tempfile.TemporaryDirectory() as d:
            stripped = os.path.join(d, "stripped")
            os.makedirs(os.path.join(stripped, "sysroot", "usr", "lib", "aarch64-linux-android", "24"))
            os.makedirs(os.path.join(stripped, "rt"))
            parts = self.pba.ndk_parts(stripped)
            self.assertEqual(parts["sysroot"], os.path.join(stripped, "sysroot"))
            self.assertEqual(parts["unwind"], os.path.join(stripped, "rt", "libunwind.a"))
            self.assertEqual(parts["builtins"], os.path.join(stripped, "rt", "libclang_rt.builtins-aarch64-android.a"))

            full = os.path.join(d, "full-ndk")
            tc = os.path.join(full, "toolchains", "llvm", "prebuilt", "darwin-x86_64")
            os.makedirs(os.path.join(tc, "sysroot", "usr", "lib", "aarch64-linux-android", "24"))
            os.makedirs(os.path.join(tc, "lib", "clang", "18", "lib", "linux", "aarch64"))
            fparts = self.pba.ndk_parts(full)
            self.assertEqual(fparts["sysroot"], os.path.join(tc, "sysroot"))
            self.assertTrue(fparts["unwind"].endswith(os.path.join("linux", "aarch64", "libunwind.a")))
            self.assertTrue(fparts["builtins"].endswith(os.path.join("linux", "libclang_rt.builtins-aarch64-android.a")))

    def test_kit_inc_hash_changes_on_header_edit(self):
        with tempfile.TemporaryDirectory() as d:
            inc = os.path.join(d, "inc")
            os.makedirs(inc)
            h = os.path.join(inc, "backup.h")
            _wr(h, "int v = 1;\n")
            h1 = self.pba.kit_inc_hash(d)
            _wr(h, "int v = 2;\n")
            h2 = self.pba.kit_inc_hash(d)
            self.assertNotEqual(h1, h2)

    def test_hack_rom_and_clean_tree_isolation(self):
        with tempfile.TemporaryDirectory() as d:
            ok_rom = os.path.join(d, "rp.nds")
            _wrb(ok_rom, _build_synthetic_nds("CPUE", b"\x00" * 16))
            self.assertEqual(self.pba.hack_rom(ok_rom), "CPUE")

            bad_rom = os.path.join(d, "hg.nds")
            _wrb(bad_rom, _build_synthetic_nds("IPKE", b"\x00" * 16))
            with self.assertRaises(RuntimeError):
                self.pba.hack_rom(bad_rom)

            tree = os.path.join(d, "tree")
            os.makedirs(tree)
            _wr(os.path.join(tree, self.pba.HACK_MARK), "rom deadbeef\n")
            with self.assertRaises(RuntimeError):
                self.pba.apply_hack(tree, None)

    def test_needs_rebuild_checks_depfile_headers(self):
        with tempfile.TemporaryDirectory() as d:
            src = os.path.join(d, "unit.c")
            hdr = os.path.join(d, "inc", "my hdr.h")
            obj = os.path.join(d, "unit.o")
            dep = obj + ".d"
            os.makedirs(os.path.dirname(hdr))
            _wr(src, "int x;\n")
            _wr(hdr, "#define X 1\n")
            _wr(obj, "obj")
            os.utime(src, (1000, 1000))
            os.utime(hdr, (1000, 1000))
            os.utime(obj, (2000, 2000))
            # Missing depfile forces rebuild.
            self.assertTrue(self.pba.needs_rebuild(obj, src, dep, d))
            _wr(dep, "unit.o: unit.c \\\n  inc/my\\ hdr.h\n")
            self.assertFalse(self.pba.needs_rebuild(obj, src, dep, d))
            # Touching an included header triggers rebuild even when source mtime is unchanged.
            os.utime(hdr, (3000, 3000))
            self.assertTrue(self.pba.needs_rebuild(obj, src, dep, d))
            # Missing dependency forces rebuild.
            os.remove(hdr)
            self.assertTrue(self.pba.needs_rebuild(obj, src, dep, d))


if __name__ == "__main__":
    unittest.main()
