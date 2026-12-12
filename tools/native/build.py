#!/usr/bin/env python3
"""Build the Android arm64 kit and a native DS game from a clean or supported hack ROM.

    python3 tools/native/build.py --target android --rom /path/to/game.nds
"""
import argparse
import glob
import os
import hashlib
import tarfile
import urllib.request
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", ".."))
ANDROID_DIR = os.path.join(REPO, "tools", "android", "native")

BUILDER_NAME = "FullDex-Native-Builder-1.9.1-mac"
BUILDER_URL = "https://github.com/mamesj/fulldex/releases/download/fulldex-native-builder-1.9.1/" + BUILDER_NAME + ".tar.xz"
BUILDER_SHA256 = "f33f90b1cc69bfd62285a6401a4b3675f19b08f9be0de52674b6b62f219c9cbb"

GAMES_BY_CODE = {
    "IRBO": ("eidos", "black", "fulldex-native-black"),
    "IPKE": ("hgss", "heartgold", "fulldex-native-heartgold"),
    "IPGE": ("hgss", "soulsilver", "fulldex-native-soulsilver"),
    "CPUE": ("plat", "platinum", "fulldex-native-platinum"),
}


def say(msg):
    print(msg, flush=True)


def die(msg):
    print("error: %s" % msg, file=sys.stderr, flush=True)
    sys.exit(1)


def detect_rom(rom_path):
    if not os.path.isfile(rom_path):
        die("no ROM at %s" % rom_path)
    with open(rom_path, "rb") as f:
        hdr = f.read(0x10)
    if len(hdr) < 0x10:
        die("ROM is too small to read DS header: %s" % rom_path)
    code = hdr[0x0C:0x10].decode("ascii", "replace")
    if code not in GAMES_BY_CODE:
        die("unsupported DS game code %r (supported: IPKE HeartGold, IPGE SoulSilver, CPUE Platinum, IRBO Black on Android)" % code)
    kind, kit_game, out_name = GAMES_BY_CODE[code]
    return code, kind, kit_game, out_name


def default_cache_root():
    base = os.environ.get("XDG_CACHE_HOME") or os.path.join(os.path.expanduser("~"), ".cache")
    return os.path.join(base, "fulldex-native")


def run(cmd, env=None, cwd=None):
    say("== " + " ".join(cmd))
    r = subprocess.run(cmd, env=env, cwd=cwd)
    if r.returncode != 0:
        sys.exit(r.returncode)


def find_ndk(given):
    candidates = [
        given,
        os.environ.get("ANDROID_NDK_HOME"),
        os.environ.get("ANDROID_NDK_ROOT"),
        os.environ.get("NDK"),
    ]
    for c in candidates:
        if c and os.path.isdir(c):
            return os.path.abspath(c)
    sdk_roots = [
        os.environ.get("ANDROID_HOME"),
        os.environ.get("ANDROID_SDK_ROOT"),
        os.path.expanduser("~/Library/Android/sdk"),
        os.path.expanduser("~/Android/Sdk"),
        "/opt/homebrew/share/android-commandlinetools",
    ]
    found = []
    for root in sdk_roots:
        if root and os.path.isdir(os.path.join(root, "ndk")):
            found.extend(sorted(glob.glob(os.path.join(root, "ndk", "*")), reverse=True))
    for c in found:
        if glob.glob(os.path.join(c, "toolchains", "llvm", "prebuilt", "*", "bin", "clang*")):
            return os.path.abspath(c)
    die("Android NDK not found; pass --ndk or set ANDROID_NDK_HOME")


def find_android_sdl2(sdl2_so, sdl2_inc):
    if sdl2_so and sdl2_inc:
        return os.path.abspath(sdl2_so), os.path.abspath(sdl2_inc)
    roots = []
    if os.environ.get("FULLDEX_ANDROID_SDL2"):
        roots.append(os.environ["FULLDEX_ANDROID_SDL2"])
    roots.append(os.path.join(REPO, "build-android-deps", "sdl2-arm64-v8a"))
    # Support git worktrees by checking the main checkout's build-android-deps
    try:
        common = subprocess.check_output(
            ["git", "-C", REPO, "rev-parse", "--git-common-dir"], stderr=subprocess.DEVNULL, text=True
        ).strip()
        if common:
            main_repo = os.path.abspath(os.path.join(REPO, common, ".."))
            roots.append(os.path.join(main_repo, "build-android-deps", "sdl2-arm64-v8a"))
    except Exception:
        pass
    for r in roots:
        so = sdl2_so or os.path.join(r, "lib", "libSDL2.so")
        inc = sdl2_inc or os.path.join(r, "include", "SDL2")
        if os.path.isfile(so) and os.path.isfile(os.path.join(inc, "SDL.h")):
            return os.path.abspath(so), os.path.abspath(inc)
    die("Android SDL2 not found (need libSDL2.so and include/SDL2/SDL.h); pass --sdl2-so/--sdl2-inc or set FULLDEX_ANDROID_SDL2")


def download_resumable(url, dst, tries=12):
    """Download url to dst using HTTP Range requests to resume partial transfers. Returns True on completion."""
    total = None
    for _ in range(tries):
        have = os.path.getsize(dst) if os.path.exists(dst) else 0
        req = urllib.request.Request(url, headers={"Range": "bytes=%d-" % have} if have else {})
        try:
            with urllib.request.urlopen(req, timeout=120) as r:
                if have and r.status != 206:
                    have = 0
                if r.status == 206:
                    total = int(r.headers.get("Content-Range", "/0").rsplit("/", 1)[1] or 0) or total
                else:
                    total = int(r.headers.get("Content-Length", 0)) or total
                with open(dst, "ab" if have else "wb") as f:
                    while True:
                        block = r.read(1 << 20)
                        if not block:
                            break
                        f.write(block)
                if not total:
                    return True
        except Exception as e:
            print("download stopped at %d bytes (%s), retrying" % (os.path.getsize(dst) if os.path.exists(dst) else 0, e),
                  flush=True)
        if total and os.path.exists(dst) and os.path.getsize(dst) >= total:
            return True
    return False


def _sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for b in iter(lambda: f.read(1 << 20), b""):
            h.update(b)
    return h.hexdigest()


def get_builder(work, given=None, *, eidos=False):
    """Return a FullDex Native Builder directory holding hgss/ and plat/.
    Uses given, FULLDEX_NATIVE_BUILDER, or downloads FullDex-Native-Builder-1.9.1-mac into work (hgss/, plat/ and optionally eidos/
    are extracted, with SHA-256 verification and HTTP Range resume)."""
    given = given or os.environ.get("FULLDEX_NATIVE_BUILDER")
    if given:
        b = os.path.abspath(given)
        for rel in ("plat/plat_build.py", "plat/plat_flags_linux.json", "plat/plat_sources_linux.txt", "hgss/hgss_build.py"):
            if not os.path.exists(os.path.join(b, rel)):
                sys.exit("error: no %s in builder %s" % (rel, b))
        return b
    b = os.path.join(work, BUILDER_NAME)
    if (os.path.exists(os.path.join(b, "plat", "plat_flags_linux.json"))
            and os.path.exists(os.path.join(b, "hgss", "hgss_build.py"))
            and (not eidos or os.path.isfile(os.path.join(b, "eidos", "host", "fulldex_hosted.c")))):
        return b
    print("step: builder", flush=True)
    tar = os.path.join(work, BUILDER_NAME + ".tar.xz")
    if not os.path.exists(tar) or _sha256(tar) != BUILDER_SHA256:
        part = tar + ".part"
        print("downloading %s" % BUILDER_URL, flush=True)
        if not download_resumable(BUILDER_URL, part):
            sys.exit("error: builder download did not finish (%s)" % part)
        os.replace(part, tar)
    got = _sha256(tar)
    if got != BUILDER_SHA256:
        sys.exit("error: builder archive SHA-256 is %s, expected %s" % (got, BUILDER_SHA256))
    tmp = os.path.join(work, "builder-unpack")
    shutil.rmtree(tmp, ignore_errors=True)
    os.makedirs(tmp)
    with tarfile.open(tar) as t:
        top = t.getmembers()[0].name.split("/")[0]
        parts = (["plat"], ["hgss"], ["eidos"]) if eidos else (["plat"], ["hgss"])
        want = [m for m in t.getmembers() if m.name.split("/")[1:2] in parts]
        t.extractall(tmp, members=want, filter="data")
    shutil.rmtree(b, ignore_errors=True)
    os.rename(os.path.join(tmp, top), b)
    shutil.rmtree(tmp, ignore_errors=True)
    return b


def build_android(args, rom, kind, kit_game, out_name):
    work = os.path.abspath(args.work or os.path.join(default_cache_root(), "android-" + kit_game))
    out_dir = os.path.abspath(args.out or os.path.join(work, "out"))
    os.makedirs(work, exist_ok=True)
    ndk = find_ndk(args.ndk)
    tc_bins = sorted(glob.glob(os.path.join(ndk, "toolchains", "llvm", "prebuilt", "*", "bin")))
    if not tc_bins:
        die("no LLVM toolchain under NDK %s" % ndk)
    tc_bin = tc_bins[0]
    sys.path.insert(0, ANDROID_DIR)
    from collection import install
    target = os.path.join(work, "staging") if args.collection else out_dir
    if kind == "eidos":
        from eidos.build import build
        builder = get_builder(work, args.builder, eidos=True)
        game = build(builder, work, rom, tc_bin, args.jobs, target)
        say("done %s" % (install(game, out_dir) if args.collection else game))
        return
    sdl2_so, sdl2_inc = find_android_sdl2(args.sdl2_so, args.sdl2_inc)
    builder = get_builder(work, args.builder)

    kit_work = os.path.join(work, "kit-work")
    os.makedirs(kit_work, exist_ok=True)
    if args.enet_tgz and not os.path.isdir(os.path.join(kit_work, "enet-1.3.18")):
        shutil.copyfile(os.path.abspath(args.enet_tgz), os.path.join(kit_work, "enet.tar.gz"))

    kit_cmd = [
        sys.executable, os.path.join(ANDROID_DIR, "build_android_ntr_kit.py"),
        "--ndk", ndk,
        "--sdl2-so", sdl2_so,
        "--sdl2-inc", sdl2_inc,
        "--out", os.path.join(work, "kit"),
        "--work", kit_work,
        "--games", kit_game,
    ]
    if args.subprojects:
        kit_cmd += ["--reuse-subprojects", os.path.abspath(args.subprojects)]
    if args.firmware:
        kit_cmd += ["--firmware", os.path.abspath(args.firmware)]
    run(kit_cmd)

    env = os.environ.copy()
    py_path = os.pathsep.join([os.path.join(builder, "plat"), os.path.join(builder, "hgss")])
    env["PYTHONPATH"] = py_path + (os.pathsep + env["PYTHONPATH"] if env.get("PYTHONPATH") else "")
    env["PYTHONDONTWRITEBYTECODE"] = "1"

    script = "hgss_build_android.py" if kind == "hgss" else "plat_build_android.py"
    kit_arg = os.path.join(work, "kit") if kind == "hgss" else os.path.join(work, "kit", "plat")
    game_cmd = [
        sys.executable, os.path.join(ANDROID_DIR, script),
        "--rom", rom,
        "--work", os.path.join(work, "game"),
        "--kit", kit_arg,
        "--ndk", ndk,
        "--clang", os.path.join(tc_bin, "clang"),
        "--lld", os.path.join(tc_bin, "ld.lld"),
        "--jobs", str(args.jobs),
        "--out", target,
    ]
    if not args.clean_only:
        game_cmd.append("--hack")
    if args.tgz:
        game_cmd += ["--tgz", os.path.abspath(args.tgz)]
    if kind == "plat" and args.metang_tgz:
        game_cmd += ["--metang-tgz", os.path.abspath(args.metang_tgz)]
    run(game_cmd, env=env)
    if args.collection:
        say("done %s" % install(os.path.join(target, out_name), out_dir))
        return
    say("done %s" % os.path.join(out_dir, out_name))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--target", choices=("android",), default="android")
    ap.add_argument("--rom", required=True, help="path to the DS ROM (clean or hack)")
    ap.add_argument("--work", help="working/cache directory (default: ~/.cache/fulldex-native/<target>-<game>)")
    ap.add_argument("--out", help="output directory for fulldex-native-<game>/ (default: WORK/out)")
    ap.add_argument("--collection", action="store_true",
                    help="Android: put each variant in a fingerprint subfolder under --out")
    ap.add_argument("--clean-only", action="store_true", help="enforce upstream clean-ROM checksum (reject hacks)")
    ap.add_argument("--jobs", type=int, default=os.cpu_count() or 2, help="parallel compile jobs")
    ap.add_argument("--builder", default=os.environ.get("FULLDEX_NATIVE_BUILDER"),
                    help="unpacked FullDex Native Builder directory (hgss/, plat/); downloaded if omitted")
    ap.add_argument("--subprojects", default=os.environ.get("FULLDEX_SUBPROJECTS"),
                    help="cached checkout dir containing libntr, libntrsystem, libntrwifi, libntrdwc, libvct")
    ap.add_argument("--firmware", default=os.environ.get("FULLDEX_FIRMWARE"), help="optional firmware.bin")
    ap.add_argument("--enet-tgz", default=os.environ.get("FULLDEX_ENET_TGZ"), help="cached enet source tarball")
    ap.add_argument("--tgz", help="cached decomp source tarball (pokeheartgold-pc or pokeplatinum)")
    ap.add_argument("--metang-tgz", help="cached metang source tarball (Platinum only)")
    ap.add_argument("--ndk", help="Android NDK directory (android target)")
    ap.add_argument("--sdl2-so", help="Android arm64 libSDL2.so (android target)")
    ap.add_argument("--sdl2-inc", help="Android SDL2 include dir containing SDL.h (android target)")
    args = ap.parse_args()

    rom = os.path.abspath(args.rom)
    code, kind, kit_game, out_name = detect_rom(rom)
    say("ROM %s -> %s (%s, output %s)" % (code, kit_game, "clean-only" if args.clean_only else "hack-enabled", out_name))

    build_android(args, rom, kind, kit_game, out_name)


if __name__ == "__main__":
    main()
