from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/android/native"))
from collection import install


class NativeLibraryTests(unittest.TestCase):
    @unittest.skipUnless(shutil.which("c++"), "C++ compiler required")
    def test_selection(self):
        with tempfile.TemporaryDirectory() as folder:
            exe = Path(folder) / "library"
            subprocess.run(["c++", "-std=c++17", "-I" + str(ROOT / "frontend"),
                            str(Path(__file__).with_suffix(".cpp")), "-o", str(exe)], check=True)
            subprocess.run([str(exe), folder], check=True)

    def test_collection(self):
        with tempfile.TemporaryDirectory() as folder:
            game = Path(folder) / "fulldex-native-platinum"
            game.mkdir()
            out = Path(folder) / "out"
            for fp in ("1234567890abcdef", "0000000000000001"):
                (game / "roms.txt").write_text("CPUE " + fp)
                (game / "header.bin").write_text(fp)
                install(game, out)
            for child in (out / game.name).iterdir():
                self.assertEqual((child / "header.bin").read_text(), child.name)
            self.assertEqual(len(list((out / game.name).iterdir())), 2)
