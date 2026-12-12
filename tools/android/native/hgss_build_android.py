#!/usr/bin/env python3
"""hgss_build_android.py -- FullDex's native Pokemon HeartGold / SoulSilver for Android phones and tablets (Put On My
Phone), built on the player's PC from their own ROM.

The same game as hgss_build_ios.py makes for iPhones, from the same parts (the player's ROM, Pokemon-PC's
pokeheartgold-pc at the pin laid out as FullDex's tree with FullDex's changes, the headers hgss_gen.py makes),
compiled for arm64 Android as plat_build_android.py does (LLVM's clang with the NDK's headers and libraries) and
linked by ld.lld with the Android kit (android-kit/hgss-<game>) into a shared library that uses FullDex for
Android's own SDL2.

    hgss_build_android.py --rom PATH --work DIR --kit DIR --ndk DIR --clang EXE --lld EXE [--tgz F] [--jobs N] [--out DIR]
                          [--hack]

--hack: the ROM is a hack of HeartGold or SoulSilver whose code is the clean game's except for its Poke Mart lists
(and anti-piracy patches, which the native game does not need), such as Sacred Gold and Storm Silver 1.05. The clean
check is left out, the Poke Mart lists and badge shelf come from the ROM's ARM9 (tools/native/hacks/hgss/hgss_hack.py),
and the game's other data comes from the ROM's files at run time.

KIT: the folder holding hgss-heartgold/ and hgss-soulsilver/. The game is a folder: fulldex-native-heartgold.so (or
-soulsilver: FullDex calls its ntr_main), firmware.bin, roms.txt.
"""
import argparse, concurrent.futures, hashlib, os, shutil, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(os.path.dirname(HERE), "plat"))
sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(HERE)), "native"))                  # hgss_fixes.py
sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(HERE)), "native", "hacks", "hgss"))   # hgss_hack.py
import hgss_build
import hgss_fixes
import hgss_hack
from hgss_build import check_rom, source, gen, code_fingerprint, step, fail, run
from plat_build_android import TARGET, DEFS, ndk_parts, kit_inc_hash, link_so, wide_kit
HGSS_DATA = HERE if os.path.exists(os.path.join(HERE, "hgss_sources_soulsilver.txt")) else os.path.dirname(os.path.abspath(hgss_build.__file__))


def flags(tree, pin, K, game, ndk):
    """the flags of the tree's own Linux build, pointed at this tree and the Android kit (K: hgss-<game>)"""
    S = os.path.join(K, "inc", "subprojects"); B = os.path.join(K, "inc", "build", "subprojects"); D = os.path.join(K, "inc", "deps")
    f = [TARGET, "--sysroot=" + ndk_parts(ndk)["sysroot"], "-O2", "-g0", "-Wno-everything", "-Werror=return-type", "-I" + tree]
    for d in ("port", "port/shim", "gen", "src", "include", "include/library"):
        f.append("-I" + os.path.join(tree, d))
    f.append("-I" + os.path.join(pin, "files"))
    f.append("-I" + os.path.join(tree, "libinc"))
    f += ["-I" + os.path.join(B, "libntr", "gen"), "-I" + os.path.join(S, "libntr", "gen"),
          "-I" + os.path.join(S, "libntr", "include"), "-I" + os.path.join(S, "libntrsystem", "include"),
          "-I" + os.path.join(S, "libntrwifi", "include"), "-I" + os.path.join(S, "libntrdwc", "include"),
          "-I" + os.path.join(S, "libntrdwc", "include", "gs"), "-I" + os.path.join(S, "libntrdwc", "include", "base"),
          "-I" + os.path.join(S, "libvct", "include"), "-I" + os.path.join(B, "libntr", "gen", "nitro", "fx"),
          "-I" + D, "-I" + os.path.join(D, "SDL2")]
    f += ("-D_FILE_OFFSET_BITS=64 -D_REENTRANT -DLINK_PPWLOBBY -DSDK_CW_FORCE_EXPORT_SUPPORT -DSDK_TS -DSDK_4M "
          "-DSDK_FINALROM -DNNS_FINALROM -DSDK_VERSION_MAJOR=4UL -DSDK_PORT -DSDK_BUILD_LINUX "
          "-DSDK_64BIT -D_NITRO -DPLATFORM_PC=1 -DFULLDEX_NTR=1 -DENGLISH -DGAME_REMASTER=0 -DPM_KEEP_ASSERTS "
          "-std=gnu11").split() + DEFS
    f.append("-DHEARTGOLD" if game == "heartgold" else "-DSOULSILVER")
    f += ["-include", os.path.join(tree, "port", "fd_hg_prefix.h"), "-fsigned-char", "-fms-extensions",
          "-fno-strict-aliasing", "-fwrapv"]
    return f


def patch_game(tree):
    """FullDex's changes to the game's code for Android, made in the tree hgss_build.source laid out.

    The game's main loop waits for two vblanks a frame: the first after the frame's work, the second after its 3D
    buffer swap request and print tasks. It sets sprites, scroll and palettes for the next picture only after the
    second wait (its vblank callback), so the two vblanks show nearly the same picture, and libsim drew all of the 2D
    and FullDex's view composed it for each. After the first wait the game now tells libsim (FD_RepeatNextVBlank, the
    Android kit's sim_main.cpp) that the next vblank shows the picture again. Text a print task writes between the two
    waits then shows a vblank later.
    """
    p = os.path.join(tree, "src", "main.c")
    with open(p) as f:
        s = f.read()
    if "FULLDEX_DRAW_ONCE" in s:
        return
    decl = "FS_EXTERN_OVERLAY(intro_title);\n"
    first = ("            if (!gSystem.frameCounter) {\n"
             "                OS_WaitIrq(TRUE, OS_IE_VBLANK);\n"
             "                gSystem.vblankCounter++;\n")
    if s.count(decl) != 1 or s.count(first) != 1:
        fail("src/main.c is not as FullDex's Android changes expect (the main loop's first vblank wait)")
    s = s.replace(decl, "void FD_RepeatNextVBlank(void); /* FULLDEX_DRAW_ONCE: libsim, the Android kit */\n\n" + decl)
    s = s.replace(first, first + "                FD_RepeatNextVBlank(); /* the next vblank shows this picture again */\n")
    with open(p, "w") as f:
        f.write(s)


def compile_game(work, tree, pin, K, ndk, clang, game, jobs):
    step("compile")
    wide = wide_kit(K)
    watch_key = ""
    if wide:
        import hgss_watch
        # FullDex's function watch for its layouts (hgss_watch.py): lines in the watched functions, a hook per overlay.
        watch_c = os.path.join(work, "fd_watch.c")
        names, sections, missing = hgss_watch.patch(tree, watch_c)
        hgss_watch.patch_playback(tree, watch_c)
        print("function watch: %d entries%s" % (len(names), (", not in this tree: " + " ".join(missing)) if missing else ""),
              flush=True)
        watch_key = "\0".join(names) + hgss_watch.HOOK_H
    srcs = [l.strip() for l in open(os.path.join(HGSS_DATA, "hgss_sources_%s.txt" % game)) if l.strip()]
    fl = flags(tree, pin, K, game, ndk); log = os.path.join(work, "compile_android_%s.log" % game)
    key = hashlib.sha1(("\0".join(fl) + "\0" + watch_key + kit_inc_hash(K)).encode()).hexdigest()[:10]
    out = os.path.join(work, "obj_android_%s_%s" % (game, key)); os.makedirs(out, exist_ok=True)
    def one(rel):
        src = os.path.join(tree, rel); obj = os.path.join(out, rel.replace("/", "_") + ".o")
        if os.path.exists(obj) and os.path.getmtime(obj) > os.path.getmtime(src):
            return rel, 0, b"", obj
        extra = hgss_watch.watch_flags(work, names, sections, rel) if wide else []
        r = subprocess.run([clang] + fl + extra + ["-c", src, "-o", obj], cwd=tree, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        return rel, r.returncode, r.stdout, obj
    bad = []; objs = []
    with concurrent.futures.ThreadPoolExecutor(max(1, jobs)) as ex, open(log, "wb") as lg:
        for n, (rel, rc, msg, obj) in enumerate(ex.map(one, srcs), 1):
            if msg: lg.write(("--- %s\n" % rel).encode() + msg)
            if rc: bad.append(rel)
            objs.append(obj)
            if n % 10 == 0 or n == len(srcs):
                print("compiled %d of %d" % (n, len(srcs)), flush=True)
    if bad:
        fail("the game's code did not compile (%d files, first %s), see %s" % (len(bad), bad[0], log))
    if wide:
        watch_o = os.path.join(out, "fd_watch.o")
        r = subprocess.run([clang] + fl + ["-c", watch_c, "-o", watch_o], stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        if r.returncode:
            fail("fd_watch.c did not compile: %s" % r.stdout.decode(errors="replace"))
        objs.append(watch_o)
    return objs


def hack_rom(path):
    """check_rom without the clean check: the game and header code of a hack's ROM (hgss_hack.hack_rom), and whether
    its code outside the Poke Mart lists matches the clean game (hgss_hack.code_check: a warning, not a stop)"""
    game, code = hgss_hack.hack_rom(path, hgss_build, fail)
    known, text = hgss_hack.code_check(path)
    print("hack code check: %s%s" % (text, "" if known else " (warning: built anyway)"), flush=True)
    return game, code


def patch_marts(tree, rom):
    """Patch a hack's Poke Mart lists and badge shelf from the ROM's ARM9 (hgss_hack.patch_marts).
    rom None restores the clean lists in a reused work folder."""
    hgss_hack.patch_marts(tree, rom, fail)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--rom", required=True); ap.add_argument("--work", required=True); ap.add_argument("--kit", required=True)
    ap.add_argument("--ndk", required=True); ap.add_argument("--clang", required=True); ap.add_argument("--lld", required=True)
    ap.add_argument("--tgz"); ap.add_argument("--jobs", type=int, default=os.cpu_count() or 2)
    ap.add_argument("--out", help="the folder to put the game's folder in")
    ap.add_argument("--hack", action="store_true", help="the ROM is a hack: no clean check, its Poke Mart lists")
    a = ap.parse_args()
    work = os.path.abspath(a.work); os.makedirs(work, exist_ok=True)
    game, code = (hack_rom if a.hack else check_rom)(os.path.abspath(a.rom))
    K = os.path.join(os.path.abspath(a.kit), "hgss-" + game)
    if not os.path.exists(os.path.join(K, "lib", "order.txt")):
        fail("no Android kit at %s" % K)
    tree, pin = source(work, os.path.abspath(a.tgz) if a.tgz else None)
    if wide_kit(K):
        patch_game(tree)
    hgss_fixes.apply_all(tree, kit_dir=K, fail=fail, watch=not wide_kit(K))
    patch_marts(tree, os.path.abspath(a.rom) if a.hack else None)
    gen(work, tree, pin)
    objs = compile_game(work, tree, pin, K, os.path.abspath(a.ndk), a.clang, game, a.jobs)
    step("link")
    name = "fulldex-native-" + game
    made = link_so(work, objs, K, os.path.abspath(a.ndk), a.clang, a.lld, name, os.path.join(work, "link_android_%s.log" % game))
    for src in (os.path.join(K, "firmware.bin"), os.path.join(tree, "res", "pc_port", "dwc_nv.bin")):
        if os.path.exists(src):
            shutil.copyfile(src, os.path.join(made, "firmware.bin")); break
    if a.out:
        dst = os.path.join(os.path.abspath(a.out), name); os.makedirs(dst, exist_ok=True)
        for f in os.listdir(made):
            shutil.copy2(os.path.join(made, f), os.path.join(dst, f))
        made = dst
    open(os.path.join(made, "roms.txt"), "w").write("%s %s\n" % (code, code_fingerprint(os.path.abspath(a.rom))))
    print("done %s" % made, flush=True)


if __name__ == "__main__":
    main()
