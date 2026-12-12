from pathlib import Path
import sys
import subprocess
import shlex
import shutil
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/android/native"))
import gen4_watch as watch


class NativePlaybackTests(unittest.TestCase):
    def test_smart_fast_probes_survive_rebuilds(self):
        for platinum in (False, True):
            with self.subTest(platinum=platinum), tempfile.TemporaryDirectory() as work:
                tree = Path(work)
                (tree / "src").mkdir()
                source = tree / "src/steps.c"
                functions = ["FieldInput_Update"]
                if platinum:
                    functions += ["Battle_Main", "BattleSystem_MenuInput", "SysTask_RunTextPrinter", "StartMenu_Main"]
                else:
                    functions += ["Battle_BattleMain", "BattleInput_CheckTouch", "RunTextPrinter", "Task_StartMenu"]
                source.write_text("".join(f"void {name}(void) {{}}\n" for name in functions))
                hits = {name: [i] for i, name in enumerate(functions)}
                watch.instrument(tree, hits, platinum)
                first = source.read_text()
                watch.instrument(tree, hits, platinum)
                self.assertEqual(first, source.read_text())
                for line, event in zip(first.splitlines(), (1, 1, 2, 2, 2)):
                    self.assertEqual(line.count(f"g_fdPlaybackEvents |= {event};"), 1)
                    self.assertEqual(line.count(watch.MARK), 1)
                # A changed layout table must replace old IDs and keep Smart Fast intact.
                watch.instrument(tree, {"FieldInput_Update": [99]}, platinum)
                updated = source.read_text()
                self.assertIn("g_fdWatchLast[99]", updated)
                self.assertEqual(updated.count(watch.MARK), 1)
                self.assertEqual(updated.count("g_fdPlaybackEvents |="), len(functions))

    @unittest.skipUnless(shutil.which("sdl2-config") and shutil.which("c++"), "SDL2 and C++ required")
    def test_settings_input_and_schedule(self):
        with tempfile.TemporaryDirectory() as work:
            exe = Path(work) / "native_playback"
            flags = shlex.split(subprocess.check_output(["sdl2-config", "--cflags"], text=True))
            subprocess.run(["c++", *flags, "-std=c++17", "-I", ROOT, Path(__file__).with_suffix(".cpp"), "-o", exe], check=True)
            subprocess.run([exe, work], check=True)


if __name__ == "__main__":
    unittest.main()
