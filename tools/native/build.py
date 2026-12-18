#!/usr/bin/env python3
"""Build the Android arm64 kit and a native DS game from a clean or supported hack ROM.

    python3 tools/native/build.py --target android --rom /path/to/game.nds
"""
import argparse
import glob
import hashlib
import os
import shutil
import subprocess
import sys
import tarfile
import urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", ".."))
ANDROID_DIR = os.path.join(REPO, "tools", "android", "native")
BUILDER_NAME = "FullDex-Native-Builder-1.9.1-mac"
BUILDER_URL = f"https://github.com/mamesj/fulldex/releases/download/fulldex-native-builder-1.9.1/{BUILDER_NAME}.tar.xz"
BUILDER_SHA256 = "f33f90b1cc69bfd62285a6401a4b3675f19b08f9be0de52674b6b62f219c9cbb"
GAMES_BY_CODE = {
    "IRBO": ("eidos", "black", "fulldex-native-black"),
    "IPKE": ("hgss", "heartgold", "fulldex-native-heartgold"),
    "IPGE": ("hgss", "soulsilver", "fulldex-native-soulsilver"),
    "CPUE": ("plat", "platinum", "fulldex-native-platinum"),
}


def die(msg):
    sys.exit(f"error: {msg}")


def run(cmd, env=None):
    print("== " + " ".join(cmd), flush=True)
    r = subprocess.run(cmd, env=env)
    if r.returncode != 0:
        sys.exit(r.returncode)


def detect_rom(rom_path):
    if not os.path.isfile(rom_path):
        die(f"no ROM at {rom_path}")
    hdr = open(rom_path, "rb").read(0x10)
    code = hdr[0x0C:0x10].decode("ascii", "replace") if len(hdr) >= 0x10 else ""
    if code not in GAMES_BY_CODE:
        die(f"unsupported DS game code {code!r} (supported: IPKE, IPGE, CPUE, IRBO)")
    return (code,) + GAMES_BY_CODE[code]


def find_ndk(given):
    candidates = [given, os.environ.get("ANDROID_NDK_HOME"), os.environ.get("ANDROID_NDK_ROOT"), os.environ.get("NDK")]
    for root in (os.environ.get("ANDROID_HOME"), os.environ.get("ANDROID_SDK_ROOT"),
                 os.path.expanduser("~/Library/Android/sdk"), os.path.expanduser("~/Android/Sdk"),
                 "/opt/homebrew/share/android-commandlinetools"):
        if root and os.path.isdir(os.path.join(root, "ndk")):
            candidates.extend(sorted(glob.glob(os.path.join(root, "ndk", "*")), reverse=True))
    for c in candidates:
        if c and glob.glob(os.path.join(c, "toolchains", "llvm", "prebuilt", "*", "bin", "clang*")):
            return os.path.abspath(c)
    die("Android NDK not found; pass --ndk or set ANDROID_NDK_HOME")


def find_android_sdl2(sdl2_so, sdl2_inc):
    if sdl2_so and sdl2_inc:
        return os.path.abspath(sdl2_so), os.path.abspath(sdl2_inc)
    roots = [r for r in (os.environ.get("FULLDEX_ANDROID_SDL2"), os.path.join(REPO, "build-android-deps", "sdl2-arm64-v8a")) if r]
    try:
        common = subprocess.check_output(["git", "-C", REPO, "rev-parse", "--git-common-dir"], stderr=subprocess.DEVNULL, text=True).strip()
        if common:
            roots.append(os.path.join(os.path.abspath(os.path.join(REPO, common, "..")), "build-android-deps", "sdl2-arm64-v8a"))
    except Exception:
        pass
    for r in roots:
        so, inc = sdl2_so or os.path.join(r, "lib", "libSDL2.so"), sdl2_inc or os.path.join(r, "include", "SDL2")
        if os.path.isfile(so) and os.path.isfile(os.path.join(inc, "SDL.h")):
            return os.path.abspath(so), os.path.abspath(inc)
    die("Android SDL2 not found (need libSDL2.so and include/SDL2/SDL.h); pass --sdl2-so/--sdl2-inc or set FULLDEX_ANDROID_SDL2")


def _sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for b in iter(lambda: f.read(1 << 20), b""):
            h.update(b)
    return h.hexdigest()


def download_resumable(url, dst, tries=12):
    total = None
    for _ in range(tries):
        have = os.path.getsize(dst) if os.path.exists(dst) else 0
        try:
            with urllib.request.urlopen(urllib.request.Request(url, headers={"Range": f"bytes={have}-"} if have else {}), timeout=120) as r:
                if have and r.status != 206: have = 0
                total = (int(r.headers.get("Content-Range", "/0").rsplit("/", 1)[1] or 0) if r.status == 206
                         else int(r.headers.get("Content-Length", 0))) or total
                with open(dst, "ab" if have else "wb") as f:
                    for block in iter(lambda: r.read(1 << 20), b""): f.write(block)
                if not total: return True
        except Exception as e:
            print(f"download stopped ({e}), retrying", flush=True)
        if total and os.path.exists(dst) and os.path.getsize(dst) >= total:
            return True
    return False


def get_builder(work, given=None, *, eidos=False):
    given = given or os.environ.get("FULLDEX_NATIVE_BUILDER")
    if given:
        b = os.path.abspath(given)
        for rel in ("plat/plat_build.py", "plat/plat_flags_linux.json", "plat/plat_sources_linux.txt", "hgss/hgss_build.py"):
            if not os.path.exists(os.path.join(b, rel)): die(f"no {rel} in builder {b}")
        return b
    b = os.path.join(work, BUILDER_NAME)
    if (os.path.exists(os.path.join(b, "plat", "plat_flags_linux.json")) and os.path.exists(os.path.join(b, "hgss", "hgss_build.py"))
            and (not eidos or os.path.isfile(os.path.join(b, "eidos", "host", "fulldex_hosted.c")))):
        return b
    print("step: builder", flush=True)
    tar = os.path.join(work, BUILDER_NAME + ".tar.xz")
    if not os.path.exists(tar) or _sha256(tar) != BUILDER_SHA256:
        part = tar + ".part"
        print(f"downloading {BUILDER_URL}", flush=True)
        if not download_resumable(BUILDER_URL, part): die(f"builder download did not finish ({part})")
        os.replace(part, tar)
    if _sha256(tar) != BUILDER_SHA256: die(f"builder archive SHA-256 mismatch for {tar}")
    tmp = os.path.join(work, "builder-unpack")
    shutil.rmtree(tmp, ignore_errors=True); os.makedirs(tmp)
    with tarfile.open(tar) as t:
        top = t.getmembers()[0].name.split("/")[0]
        parts = (["plat"], ["hgss"], ["eidos"]) if eidos else (["plat"], ["hgss"])
        t.extractall(tmp, members=[m for m in t.getmembers() if m.name.split("/")[1:2] in parts], filter="data")
    shutil.rmtree(b, ignore_errors=True); os.rename(os.path.join(tmp, top), b); shutil.rmtree(tmp, ignore_errors=True)
    return b


def build_android(args, rom, kind, kit_game, out_name):
    base = os.environ.get("XDG_CACHE_HOME") or os.path.join(os.path.expanduser("~"), ".cache")
    work = os.path.abspath(args.work or os.path.join(base, "fulldex-native", "android-" + kit_game))
    out_dir = os.path.abspath(args.out or os.path.join(work, "out"))
    os.makedirs(work, exist_ok=True)
    ndk = find_ndk(args.ndk)
    tc_bin = sorted(glob.glob(os.path.join(ndk, "toolchains", "llvm", "prebuilt", "*", "bin")))[0]
    sys.path.insert(0, ANDROID_DIR)
    from collection import install
    target = os.path.join(work, "staging") if args.collection else out_dir
    if kind == "eidos":
        from eidos.build import build
        game = build(get_builder(work, args.builder, eidos=True), work, rom, tc_bin, args.jobs, target)
        print("done " + str(install(game, out_dir) if args.collection else game), flush=True)
        return
    sdl2_so, sdl2_inc = find_android_sdl2(args.sdl2_so, args.sdl2_inc)
    builder = get_builder(work, args.builder)
    kit_work = os.path.join(work, "kit-work")
    os.makedirs(kit_work, exist_ok=True)
    if args.enet_tgz and not os.path.isdir(os.path.join(kit_work, "enet-1.3.18")):
        shutil.copyfile(os.path.abspath(args.enet_tgz), os.path.join(kit_work, "enet.tar.gz"))
    kit_cmd = [sys.executable, os.path.join(ANDROID_DIR, "build_android_ntr_kit.py"),
               "--ndk", ndk, "--sdl2-so", sdl2_so, "--sdl2-inc", sdl2_inc,
               "--out", os.path.join(work, "kit"), "--work", kit_work, "--games", kit_game]
    if args.subprojects: kit_cmd += ["--reuse-subprojects", os.path.abspath(args.subprojects)]
    if args.firmware: kit_cmd += ["--firmware", os.path.abspath(args.firmware)]
    run(kit_cmd)

    env = dict(os.environ, PYTHONDONTWRITEBYTECODE="1")
    py_path = os.pathsep.join([os.path.join(builder, "plat"), os.path.join(builder, "hgss")])
    env["PYTHONPATH"] = py_path + (os.pathsep + env["PYTHONPATH"] if env.get("PYTHONPATH") else "")
    game_cmd = [sys.executable, os.path.join(ANDROID_DIR, "hgss_build_android.py" if kind == "hgss" else "plat_build_android.py"),
                "--rom", rom, "--work", os.path.join(work, "game"),
                "--kit", os.path.join(work, "kit") if kind == "hgss" else os.path.join(work, "kit", "plat"),
                "--ndk", ndk, "--clang", os.path.join(tc_bin, "clang"), "--lld", os.path.join(tc_bin, "ld.lld"),
                "--jobs", str(args.jobs), "--out", target]
    if not args.clean_only: game_cmd.append("--hack")
    if args.tgz: game_cmd += ["--tgz", os.path.abspath(args.tgz)]
    if kind == "plat" and args.metang_tgz: game_cmd += ["--metang-tgz", os.path.abspath(args.metang_tgz)]
    run(game_cmd, env=env)
    done = install(os.path.join(target, out_name), out_dir) if args.collection else os.path.join(out_dir, out_name)
    print("done " + str(done), flush=True)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--target", choices=("android",), default="android")
    ap.add_argument("--rom", required=True)
    ap.add_argument("--work"); ap.add_argument("--out")
    ap.add_argument("--collection", action="store_true"); ap.add_argument("--clean-only", action="store_true")
    ap.add_argument("--jobs", type=int, default=os.cpu_count() or 2)
    ap.add_argument("--builder", default=os.environ.get("FULLDEX_NATIVE_BUILDER"))
    ap.add_argument("--subprojects", default=os.environ.get("FULLDEX_SUBPROJECTS"))
    ap.add_argument("--firmware", default=os.environ.get("FULLDEX_FIRMWARE"))
    ap.add_argument("--enet-tgz", default=os.environ.get("FULLDEX_ENET_TGZ"))
    ap.add_argument("--tgz"); ap.add_argument("--metang-tgz")
    ap.add_argument("--ndk"); ap.add_argument("--sdl2-so"); ap.add_argument("--sdl2-inc")
    args = ap.parse_args()
    rom = os.path.abspath(args.rom)
    code, kind, kit_game, out_name = detect_rom(rom)
    print(f"ROM {code} -> {kit_game} ({'clean-only' if args.clean_only else 'hack-enabled'}, output {out_name})", flush=True)
    build_android(args, rom, kind, kit_game, out_name)


if __name__ == "__main__":
    main()
