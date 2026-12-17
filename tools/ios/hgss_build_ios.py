#!/usr/bin/env python3
"""hgss_build_ios.py -- FullDex's native Pokemon HeartGold / SoulSilver for iPhones and iPads (Put On My iPhone),
built on the player's PC from their own ROM.

The same game as hgss_build_mac.py makes for the Mac, from the same parts (the player's ROM, Pokemon-PC's
pokeheartgold-pc at the pin laid out as FullDex's tree with FullDex's changes, the headers hgss_gen.py makes),
compiled for arm64 iOS with no Apple SDK as plat_build_ios.py does (LLVM's clang, FullDex's iOS declarations,
ios-kit) and linked by ld64.lld with the iPhone kit (ios-kit/hgss-<game>: libntr and its libraries for iOS as that
game's build has them, on OpenGL ES with the on-screen buttons, built on GitHub's Macs by mac_ntr_kit.py) into a
bundle against FullDex for iPhone's own program (--loader).

    hgss_build_ios.py --rom PATH --work DIR --kit DIR --ios-kit DIR --clang EXE --lld EXE --loader FILE
                      [--tgz F] [--jobs N] [--out DIR]

KIT: the folder holding hgss-heartgold/ and hgss-soulsilver/. The game is a folder, the framework's:
fulldex-native-heartgold (or -soulsilver: the bundle; FullDex calls its ntr_main), firmware.bin, roms.txt.
"""
import argparse, concurrent.futures, os, shutil, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(os.path.dirname(HERE), "plat"))
from hgss_build import check_rom, source, gen, code_fingerprint, step, fail, run
from plat_build_ios import TARGET, DEFS, EXE, headers, ld64, run_env, angle_obj, state_ranges
try:                                                    # (tools/native/hgss_fixes.py: the 64-bit fixes and the layouts' watch)
    sys.path.insert(0, os.path.join(os.path.dirname(HERE), "native"))
    import hgss_fixes
except ImportError:
    hgss_fixes = None


def flags(tree, pin, K, game):
    """the flags of the tree's own Linux build, pointed at this tree and the iPhone kit (K: hgss-<game>)"""
    S = os.path.join(K, "inc", "subprojects"); B = os.path.join(K, "inc", "build", "subprojects"); D = os.path.join(K, "inc", "deps")
    f = [TARGET, "-O2", "-g0", "-Wno-everything", "-Werror=return-type", "-I" + tree]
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


def compile_game(work, tree, pin, K, ios_kit, clang, game, jobs):
    step("compile")
    hc, _ = headers(clang, ios_kit)
    srcs = [l.strip() for l in open(os.path.join(HERE, "hgss_sources_%s.txt" % game)) if l.strip()]
    out = os.path.join(work, "obj_ios_" + game); os.makedirs(out, exist_ok=True)
    fl = hc + flags(tree, pin, K, game); log = os.path.join(work, "compile_ios_%s.log" % game)
    def one(rel):
        src = os.path.join(tree, rel); obj = os.path.join(out, rel.replace("/", "_") + ".o")
        if os.path.exists(obj) and os.path.getmtime(obj) > os.path.getmtime(src):
            return rel, 0, b"", obj
        r = subprocess.run([clang] + fl + ["-c", src, "-o", obj], cwd=tree, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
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
    # (the GBA cartridge's header and save counter, gPmAgbRomHeader and gPmAgbSaveCounter, come with the iPhone kit:
    # built without common symbols, it defines them, as Android's does)
    return objs


def link(work, objs, K, ios_kit, clang, lld, loader, game):
    step("link")
    if not os.path.isfile(loader):
        fail("no FullDex for iPhone program to build against: %s" % loader)
    name = "fulldex-native-" + game
    ntr = [os.path.join(K, "lib", n) for n in open(os.path.join(K, "lib", "order.txt")).read().split() if not n.startswith("GAME:")]
    out = os.path.join(work, "out-ios", name); os.makedirs(out, exist_ok=True)
    log = os.path.join(work, "link_ios_%s.log" % game)
    rsp = os.path.join(work, "objs_ios_%s.rsp" % game)
    open(rsp, "w").write("\n".join('"%s"' % o.replace("\\", "/") for o in objs) + "\n")
    made = os.path.join(out, name)
    bindir = ld64(work, lld)
    env = dict(os.environ, PATH=bindir + os.pathsep + os.environ.get("PATH", ""))
    ldr = [loader] if loader.endswith(".tbd") else ["-Wl,-bundle_loader," + loader]
    mapfile = os.path.join(work, "link_ios_%s.map" % game)
    run_env([clang, TARGET, "-fuse-ld=lld", "-nostdlib", "-bundle", "-Wl,-dead_strip", "-Wl,-map," + mapfile, "-o", made,
             os.path.join(K, "obj", "ntr_crt0.o"), "@" + rsp] + angle_obj(work, clang, ios_kit) + ntr +
            [os.path.join(K, "lib", "libenet.a"), os.path.join(ios_kit, "libSystem.tbd"), os.path.join(ios_kit, "libc++.tbd")] + ldr,
            log, env)
    strip = os.path.join(os.path.dirname(clang), "llvm-strip" + EXE)
    if os.path.exists(strip):
        run([strip, "-x", made], log)
    if os.path.exists(os.path.join(K, "lib", "libfdstate.a")):
        state_ranges(mapfile, out)   # (FullDex's save states: the game's memory, from the map)
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--rom", required=True); ap.add_argument("--work", required=True); ap.add_argument("--kit", required=True)
    ap.add_argument("--ios-kit", required=True); ap.add_argument("--clang", required=True); ap.add_argument("--lld", required=True)
    ap.add_argument("--loader", required=True, help="FullDex for iPhone's own program, from the player's .ipa")
    ap.add_argument("--tgz", help="pokeheartgold-pc at the pin, already downloaded (GitHub's archive)")
    ap.add_argument("--jobs", type=int, default=os.cpu_count() or 2)
    ap.add_argument("--out", help="the folder to put the game's folder in")
    a = ap.parse_args()
    work = os.path.abspath(a.work); os.makedirs(work, exist_ok=True)
    game, code = check_rom(os.path.abspath(a.rom))
    K = os.path.join(os.path.abspath(a.kit), "hgss-" + game)
    if not os.path.exists(os.path.join(K, "lib", "order.txt")):
        fail("no iPhone kit at %s" % K)
    tree, pin = source(work, os.path.abspath(a.tgz) if a.tgz else None)
    if hgss_fixes:
        hgss_fixes.apply_all(tree, kit_dir=K, fail=fail)
    gen(work, tree, pin)
    objs = compile_game(work, tree, pin, K, os.path.abspath(a.ios_kit), a.clang, game, a.jobs)
    made = link(work, objs, K, os.path.abspath(a.ios_kit), a.clang, a.lld, os.path.abspath(a.loader), game)
    name = os.path.basename(made)
    if a.out:
        dst = os.path.join(os.path.abspath(a.out), name); os.makedirs(dst, exist_ok=True)
        for f in os.listdir(made):
            shutil.copy2(os.path.join(made, f), os.path.join(dst, f))
        made = dst
    fw = os.path.join(made, "firmware.bin")
    if not os.path.exists(fw):
        for src in (os.path.join(K, "firmware.bin"), os.path.join(tree, "res", "pc_port", "dwc_nv.bin")):
            if os.path.exists(src):
                shutil.copyfile(src, fw); break
    open(os.path.join(made, "roms.txt"), "w").write("%s %s\n" % (code, code_fingerprint(os.path.abspath(a.rom))))
    print("done %s" % made, flush=True)


if __name__ == "__main__":
    main()
