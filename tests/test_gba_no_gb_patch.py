# A GBA ROM hack never takes a Game Boy wide patch (gold-wide.ips and the rest): builds
# tests/test_gba_no_gb_patch.cpp against gba/frontend/games.h with the build's patches.h and mGBA.
# GBAW_MGBA: mGBA's source with gba/patches/mgba-wide.patch applied (setup.sh's ~/pokemon-gba-wide/mgba);
# GBAW_MGBA_BUILD: the folder with its libmgba.a and generated include folder; GBAW_PATCHES_H: the
# folder holding the patches.h that tools/embed_patches.py made.
from pathlib import Path
import os, shutil, subprocess, tempfile, unittest

ROOT = Path(__file__).resolve().parents[1]
MGBA = Path(os.environ.get('GBAW_MGBA', str(Path.home() / 'pokemon-gba-wide/mgba')))
BUILD = Path(os.environ.get('GBAW_MGBA_BUILD', str(MGBA / 'build')))
PATCHES_H = Path(os.environ.get('GBAW_PATCHES_H', str(Path.home() / 'pokemon-gba-wide/build-player/gen')))


def sdl_flags(which):
    try:
        return subprocess.run(['sdl2-config', which], check=True, capture_output=True, text=True).stdout.split()
    except (OSError, subprocess.CalledProcessError):
        return []


class GbaNoGbPatchTests(unittest.TestCase):
    @unittest.skipUnless(shutil.which('c++') and (BUILD / 'libmgba.a').exists() and (PATCHES_H / 'patches.h').exists()
                         and sdl_flags('--cflags'), 'patched mGBA, patches.h and SDL2 required')
    def test_gba_hack_never_takes_game_boy_patch(self):
        with tempfile.TemporaryDirectory() as folder:
            exe = Path(folder) / 'gba-no-gb-patch'
            subprocess.run(['c++', '-std=c++17', '-O1', '-DBUILD_STATIC', '-DENABLE_VFS', '-DENABLE_DIRECTORIES',
                            '-I' + str(ROOT / 'gba/frontend'), '-I' + str(PATCHES_H),
                            '-I' + str(MGBA / 'include'), '-I' + str(BUILD / 'include')] + sdl_flags('--cflags') +
                           [str(ROOT / 'tests/test_gba_no_gb_patch.cpp'), str(BUILD / 'libmgba.a')] +
                           sdl_flags('--libs') + ['-lz', '-lpthread', '-o', str(exe)], check=True)
            subprocess.run([str(exe)], check=True)


if __name__ == '__main__':
    unittest.main()
