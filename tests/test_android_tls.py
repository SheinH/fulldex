from pathlib import Path
import os
import platform
import re
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


def find_ndk_clang_and_readelf():
    candidates = []
    if os.environ.get('ANDROID_NDK_HOME'):
        candidates.append(Path(os.environ['ANDROID_NDK_HOME']))
    for sdk_env in ('ANDROID_SDK', 'ANDROID_SDK_ROOT', 'ANDROID_HOME'):
        if os.environ.get(sdk_env):
            candidates.append(Path(os.environ[sdk_env]) / 'ndk' / '27.2.12479018')
    candidates.append(Path('/opt/homebrew/share/android-commandlinetools/ndk/27.2.12479018'))
    candidates.append(Path.home() / 'android-sdk' / 'ndk' / '27.2.12479018')
    host = 'darwin-x86_64' if platform.system() == 'Darwin' else 'linux-x86_64'
    for ndk in candidates:
        bin_dir = ndk / 'toolchains' / 'llvm' / 'prebuilt' / host / 'bin'
        clang = bin_dir / 'aarch64-linux-android24-clang++'
        readelf = bin_dir / 'llvm-readelf'
        if clang.is_file() and readelf.is_file():
            return clang, readelf
    return None, None


class AndroidTlsAndBuildHygieneTests(unittest.TestCase):
    def test_gpu3d_wide_preserves_emulated_tls_and_no_lto_on_android(self):
        melon_cmake = (ROOT / 'melonDS/src/CMakeLists.txt').read_text(encoding='utf-8')
        self.assertIn('list(APPEND SSR_WIDE_FLAGS -femulated-tls -fno-lto)', melon_cmake)
        self.assertIn('set_source_files_properties(GPU3D_Wide.cpp PROPERTIES COMPILE_OPTIONS "${SSR_WIDE_FLAGS}")', melon_cmake)

    def test_root_cmake_android_visibility_thinlto_version_and_depends(self):
        cmake = (ROOT / 'CMakeLists.txt').read_text(encoding='utf-8')
        # Hidden visibility and ThinLTO scoped to Android arm64-v8a only (not x86_64).
        self.assertIn('if(ANDROID AND ANDROID_ABI STREQUAL "arm64-v8a")', cmake)
        self.assertIn('set(CMAKE_C_VISIBILITY_PRESET hidden)', cmake)
        self.assertIn('set(CMAKE_CXX_VISIBILITY_PRESET hidden)', cmake)
        self.assertIn('set(CMAKE_VISIBILITY_INLINES_HIDDEN ON)', cmake)
        self.assertIn('set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE TRUE)', cmake)
        self.assertIn('SDL_main;', cmake)
        self.assertIn('-Wl,--version-script=', cmake)
        self.assertIn('-Wl,--icf=safe', cmake)
        # No full-tree source glob in CMAKE_CONFIGURE_DEPENDS.
        self.assertNotIn('SSR_BUILD_VERSION_INPUTS', cmake)
        # SSR_RA_VERSION reads frontend/version.h instead of stale CHANGELOG.md.
        ra_block = cmake[cmake.index('set(SSR_RA_VERSION'):cmake.index('target_compile_definitions(ssrecomp PRIVATE SSR_RA_VERSION=')]
        self.assertIn('frontend/version.h', ra_block)
        # prepare_gba.py watches all GBA frontend/PokeDaisy sources.
        gba_block = cmake[cmake.index('set(SSR_GBA_DIR'):cmake.index('target_compile_definitions(ssrecomp PRIVATE SSR_GBA)')]
        self.assertIn('${SSR_GBA_DIR}/frontend/*.c', gba_block)
        self.assertIn('${SSR_GBA_DIR}/frontend/*.cpp', gba_block)
        self.assertIn('${SSR_GBA_DIR}/frontend/*.h', gba_block)

    def test_ndk_no_lto_overrides_thinlto_for_emulated_tls(self):
        clang, readelf = find_ndk_clang_and_readelf()
        if not clang:
            self.skipTest('Android NDK 27 toolchain not installed')
        with tempfile.TemporaryDirectory() as folder:
            src = Path(folder) / 'tls_probe.cpp'
            obj = Path(folder) / 'tls_probe.o'
            src.write_text('thread_local int wide_scratch[16];\nint read_wide(int i) { return wide_scratch[i & 15]; }\n', encoding='utf-8')
            subprocess.run([
                str(clang), '-std=gnu++17', '-O3', '-flto=thin', '-fPIC', '-fvisibility=hidden',
                '-O3', '-ffast-math', '-femulated-tls', '-fno-lto', '-c', str(src), '-o', str(obj),
            ], check=True)
            magic = obj.read_bytes()[:4]
            self.assertEqual(magic, b'\x7fELF', 'Expected native ELF object, not LLVM bitcode')
            sections = subprocess.check_output([str(readelf), '-S', str(obj)], text=True)
            self.assertNotRegex(sections, r'\.(tdata|tbss)\b')
            syms = subprocess.check_output([str(readelf), '-s', str(obj)], text=True)
            self.assertIn('__emutls_get_address', syms)

    def test_build_scripts_and_hygiene(self):
        android_sh = (ROOT / 'tools/android/build_all.sh').read_text(encoding='utf-8')
        self.assertNotIn('mapfile', android_sh)
        mac_sh = (ROOT / 'tools/mac/build_all.sh').read_text(encoding='utf-8')
        self.assertIn('frontend/version.h', mac_sh)
        self.assertNotIn('<key>CFBundleShortVersionString</key><string>1.0</string>', mac_sh)

        # Stray Android test scripts deleted.
        for removed in (
            'tools/android/build_all_daisytest.sh',
            'tools/android/build_all_launchertest.sh',
            'tools/android/build_all_reviewtest.sh',
        ):
            self.assertFalse((ROOT / removed).exists(), f'{removed} should be removed')


if __name__ == '__main__':
    unittest.main()
