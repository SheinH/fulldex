"""tools/3ds/check_engine.py: a 3DS engine folder or archive passes only with the pinned engine-commit.txt."""
import subprocess, sys, tempfile, unittest, zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CHECK = ROOT / "tools" / "3ds" / "check_engine.py"


def pin():
    for line in (ROOT / "tools" / "3ds" / "engine.txt").read_text().splitlines():
        if line.strip() and not line.startswith("#"):
            return line.split()[0]


def run(*paths):
    return subprocess.run([sys.executable, str(CHECK), *map(str, paths)], capture_output=True, text=True).returncode


class EngineCheck(unittest.TestCase):
    def test_pin_is_a_full_commit(self):
        self.assertRegex(pin(), r"^[0-9a-f]{40}$")

    def test_folder_with_the_pinned_stamp_passes(self):
        with tempfile.TemporaryDirectory() as d:
            (Path(d) / "engine-commit.txt").write_text(pin() + "\n")
            self.assertEqual(run(d), 0)

    def test_folder_with_another_engine_fails(self):
        with tempfile.TemporaryDirectory() as d:
            (Path(d) / "engine-commit.txt").write_text("0" * 40 + "\n")
            self.assertEqual(run(d), 1)

    def test_unstamped_folder_fails(self):
        with tempfile.TemporaryDirectory() as d:
            (Path(d) / "pokemon-oras").write_text("x")
            self.assertEqual(run(d), 1)

    def test_builder_archive_stamped_inside_passes(self):
        with tempfile.TemporaryDirectory() as d:
            z = Path(d) / "FullDex-Builder.zip"
            with zipfile.ZipFile(z, "w") as f:
                f.writestr("FullDex Builder/tools/engine-commit.txt", pin() + "\n")
            self.assertEqual(run(z), 0)


if __name__ == "__main__":
    unittest.main()
