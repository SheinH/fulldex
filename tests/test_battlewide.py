import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class BattleWideTests(unittest.TestCase):
    @unittest.skipUnless(shutil.which("c++"), "C++ compiler required")
    def test_trainer_intro(self):
        with tempfile.TemporaryDirectory() as folder:
            exe = Path(folder) / "battlewide"
            subprocess.run([
                "c++", "-std=c++20", "-O1", "-Ifrontend", "-ImelonDS/src",
                "-Itools/android/native/fdx_sdl", "-I.", "tests/local_battlewide.cpp",
                "-o", exe,
            ], cwd=ROOT, check=True)
            subprocess.run([exe], check=True)
