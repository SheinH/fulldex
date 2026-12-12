from pathlib import Path
import importlib.util
import subprocess
import shlex
import shutil
import tempfile
import unittest


class NativePlaybackTests(unittest.TestCase):
    def test_smart_fast_probes_survive_rebuilds(self):
        path = Path(__file__).resolve().parents[1] / "tools/android/native/hgss_watch.py"
        spec = importlib.util.spec_from_file_location("hgss_watch", path)
        watch = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(watch)
        for platinum in (False, True):
            with self.subTest(platinum=platinum), tempfile.TemporaryDirectory() as work:
                tree = Path(work)
                (tree / "src").mkdir()
                source = tree / "src/steps.c"
                output = tree / "fd_watch.c"
                functions = ["FieldInput_Update"]
                if platinum:
                    functions += ["Battle_Main", "BattleSystem_MenuInput", "SysTask_RunTextPrinter", "StartMenu_Main"]
                else:
                    functions += ["Battle_BattleMain", "BattleInput_CheckTouch", "RunTextPrinter", "Task_StartMenu"]
                source.write_text("".join(f"void {name}(void) {{}}\n" for name in functions))
                watch.patch_playback(tree, output, platinum)
                # Layout instrumentation can put its stamp before the playback probe.
                stamp = " { extern unsigned g_fdWatchLast[], g_fdWatchFrame; g_fdWatchLast[0] = g_fdWatchFrame; } " + watch.MARK
                first = source.read_text().replace("(void) {", "(void) {" + stamp)
                source.write_text(first)
                output.write_text("")
                watch.patch_playback(tree, output, platinum)
                self.assertEqual(first, source.read_text())
                for line, event in zip(first.splitlines(), (1, 1, 2, 2, 2)):
                    self.assertIn(f"g_fdPlaybackEvents |= {event};", line)

    @unittest.skipUnless(shutil.which("sdl2-config") and shutil.which("c++"), "SDL2 and C++ required")
    def test_settings_input_and_schedule(self):
        root = Path(__file__).resolve().parents[1]
        with tempfile.TemporaryDirectory() as work:
            exe = Path(work) / "native_playback"
            flags = shlex.split(subprocess.check_output(["sdl2-config", "--cflags"], text=True))
            subprocess.run(["c++", *flags, "-std=c++17", "-I", root, Path(__file__).with_suffix(".cpp"), "-o", exe], check=True)
            subprocess.run([exe, work], check=True)


if __name__ == "__main__":
    unittest.main()
