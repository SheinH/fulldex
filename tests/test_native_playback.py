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


if __name__ == "__main__":
    unittest.main()
