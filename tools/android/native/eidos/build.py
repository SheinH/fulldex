"""Build the Android Eidos host and game with the same wasm2c interface."""
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tarfile
import urllib.request

HERE = Path(__file__).resolve().parent
MOBILE = "FullDex-Native-MobileKit-1.9.1-linux"
SHA256 = "cee1b9e463fba3a0ab225470eb60092d43070548b56ada68330a8f90244922dc"


def module_source(builder, work):
    # The Mac builder has the hosted SDL bridge but omits building.c. Take
    # that file from the corresponding public mobile kit. Never edit a kit.
    source = work / "eidos"
    if not (builder / "eidos/host/fulldex_hosted.c").is_file():
        sys.exit("Black needs the FullDex Native Builder 1.9.1 Mac sources. Omit --builder to download them.")
    missing = "engine/world/remade/building.c"
    if not (source / missing).is_file():
        shutil.copytree(builder / "eidos", source, dirs_exist_ok=True)
        if not (source / missing).is_file():
            archive = work / (MOBILE + ".tar.xz")
            if not archive.is_file():
                url = "https://github.com/mamesj/fulldex/releases/download/fulldex-native-builder-1.9.1/"
                part = archive.with_suffix(".part")
                urllib.request.urlretrieve(url + archive.name, part)
                part.replace(archive)
            if hashlib.sha256(archive.read_bytes()).hexdigest() != SHA256:
                sys.exit("Mobile kit checksum failed: " + str(archive))
            with tarfile.open(archive) as kit:
                data = kit.extractfile(MOBILE + "/eidos/" + missing).read()
                (source / missing).write_bytes(data)
    return source


def build(builder, work, rom, tc, jobs, out):
    work, tc = Path(work), Path(tc)
    source = module_source(Path(builder), work)
    game = Path(out) / "fulldex-native-black"
    game.mkdir(exist_ok=True, parents=True)
    name = game / (game.name + ".so")
    env = dict(os.environ, EIDOS_SDL_CACHE=str(work / "cache/sdl"))
    subprocess.run([sys.executable, source / "fulldex/native_build.py", "--target", "android",
                    "--rom", rom, "--work", work, "--jobs", str(jobs), "--ndk", tc.parent,
                    "--clang", tc / "clang", "--lld", tc / "ld.lld", "--out", name], env=env, check=True)
    name.with_suffix(".roms.txt").replace(game / "roms.txt")
    prepare_host(source, work)
    return game


def prepare_host(source, work):
    host = work / "kit/host"
    gen = work / "gen"
    shutil.copytree(source / "host", host, dirs_exist_ok=True)
    with (HERE / "host.patch").open("rb") as diff:
        subprocess.run(["patch", "-p1", "-f"], cwd=host, stdin=diff, check=True)
    subprocess.run([sys.executable, host / "gamedl/gen_game_dl.py", gen / "game.h", gen / "game_dl.c"], check=True)
    sdl_dir = work / "cache/sdl"
    sdl = next(sdl_dir.glob("*/x86_64-w64-mingw32/include/SDL3/SDL.h"), None)
    if sdl is None:
        sys.exit(f"SDL3 headers not found under {sdl_dir} (expected */x86_64-w64-mingw32/include/SDL3/SDL.h)")
    paths = dict(EIDOS=source, GEN=gen, WABT=work / "cache/wasm/wabt-1.0.37/wasm2c", SDL3=sdl.parents[1])
    shutil.copy2(HERE / "host.cmake", host.parent)
    with (host.parent / "CMakeLists.txt").open("w") as cmake:
        for key, path in paths.items():
            print(f'set({key} "{path.as_posix()}")', file=cmake)
        print('include("${CMAKE_CURRENT_SOURCE_DIR}/host.cmake")', file=cmake)
    print("Build the APK with SSR_ANDROID_DS_KIT=" + str(host.parent), flush=True)
