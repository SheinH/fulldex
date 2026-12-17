#!/usr/bin/env python3
"""plat_build_ios.py -- FullDex's native Pokemon Platinum for iPhones and iPads (Put On My iPhone), built on the
player's PC from their ROM.

The same game as plat_build_mac.py makes for the Mac, from the same parts (the player's ROM, cybervisi0n's
pokeplatinum at the pin with FullDex's changes, the headers plat_gen.py makes), compiled for arm64 iOS with no Apple
SDK: LLVM's clang (the Windows kit's llvm-mingw), the compiler's own headers, FullDex's iOS declarations and LLVM's
libc++ headers (ios-kit: include/, cxx/, v1/), and linked by ld64.lld with the iPhone kit (ios-kit/plat: libntr and
its libraries for iOS, on OpenGL ES with the on-screen buttons, built on GitHub's Macs by tools/mac/mac_ntr_kit.py)
into a bundle against FullDex for iPhone's own program (--loader, from the player's .ipa), which holds the SDL2 it
uses; iOS's own libraries through the link stubs in ios-kit (libSystem.tbd, libc++.tbd).

    plat_build_ios.py --rom PATH --work DIR --kit DIR --ios-kit DIR --clang EXE --lld EXE --loader FILE
                      [--tgz F] [--metang-tgz F] [--jobs N] [--out DIR]

The game is a folder, the framework's: fulldex-native-platinum (the bundle; FullDex calls its ntr_main), header.bin,
language.csv, firmware.bin, roms.txt. Prints "step: <name>" before each step and "done <folder>" at the end;
"error: <what>" and a non-zero exit when something fails.
"""
import re, argparse, concurrent.futures, json, os, shutil, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from plat_build import check_rom, source, gen          # (the same ROM check, source and headers as the Switch's)
try:                                                    # (tools/native/plat_fixes.py: the introduction's A and B)
    sys.path.insert(0, os.path.join(os.path.dirname(HERE), "native"))
    import plat_fixes
except ImportError:
    plat_fixes = None
from hgss_build import code_fingerprint, step, fail, run

NAME = "fulldex-native-platinum"
TARGET = "--target=arm64-apple-ios14.0"
DEFS = ["-DSDK_AARCH64", "-DSDK_BUILD_MACOS", "-DSDK_BUILD_IOS", "-DSIM_GLES", "-DFD_TOUCHPAD"]
EXE = ".exe" if os.name == "nt" else ""


def headers(clang, ios_kit):
    """the include order with no Apple SDK: (C++: the libc++ settings for iOS and LLVM's libc++ headers,) FullDex's
    iOS declarations, the compiler's own headers"""
    res = subprocess.run([clang, "-print-resource-dir"], stdout=subprocess.PIPE, universal_newlines=True).stdout.strip()
    c = ["-nostdinc", "-isystem", os.path.join(ios_kit, "include"), "-isystem", os.path.join(res, "include")]
    cxx = ["-nostdinc", "-nostdinc++", "-isystem", os.path.join(ios_kit, "cxx"), "-isystem", os.path.join(ios_kit, "v1"),
           "-isystem", os.path.join(ios_kit, "include"), "-isystem", os.path.join(res, "include")]
    return c, cxx


def flag_sets(tree, kit):
    """the Linux build's compile flags (plat_flags_linux.json, tree-relative), pointed at this tree and the iPhone kit;
    each set's archive (the game's lib/ parts) or None for the program's own objects"""
    P = os.path.join(kit, "inc"); D = os.path.join(kit, "inc", "deps")
    base = [TARGET, "-w", "-g0", "-O2"] + DEFS
    out = []
    for fs in json.load(open(os.path.join(HERE, "plat_flags_linux.json"))):
        f = list(base); archive = None
        for x in fs:
            if x in ("-g", "-DSDK_X86", "-DSDK_CODE_X86", "-fno-sanitize=undefined") or x.startswith("-O"):
                continue
            if x.startswith("-I@T/"):
                rel = x[5:]
                if rel.startswith("build_nx/lib/") and rel.endswith(".a.p") and archive is None:
                    archive = os.path.basename(rel)[:-4]   # (libspl.a.p: libspl)
                if rel.startswith("subprojects/"):
                    x = "-I" + os.path.join(P, rel)
                elif rel.startswith("build_nx/subprojects/"):
                    x = "-I" + os.path.join(P, "build", rel[len("build_nx/"):])
                else:
                    x = "-I" + os.path.join(tree, rel)
            elif x.startswith("-I@X/"):
                x = "-I" + (os.path.join(D, "SDL2") if x.rstrip("/").endswith("SDL2") else D)
            elif x == "@PCH":
                x = os.path.join(tree, "include", "pch", "global_pch.h")
            f.append(x)
        out.append((f, archive))
    return out


def apple_local_labels(t):
    """the trainer AI script for Apple's assembler: its labels made assembler-local (L...), so that differences of
    them, divided as the script's tables do ((X - FlagTable) / 4), come out as numbers: Apple's object files take each
    non-local label as the start of a piece the linker may move, and such a difference has no number there. The
    script's global names (gTrainerAITable) stay as they are."""
    import re
    glob = set(re.findall(r"^\s*\.glob(?:a)?l\s+([A-Za-z_][\w.]*)", t, re.M))
    names = [n for n in set(re.findall(r"^\s*([A-Za-z_][\w.]*):", t, re.M)) if n not in glob and not n.startswith("L")]
    if not names:
        return t
    pat = re.compile(r"(?<![\w.])(" + "|".join(re.escape(n) for n in sorted(names, key=len, reverse=True)) + r")(?![\w])")
    return pat.sub(lambda m: "L_" + m.group(1), t)


def compile_game(work, tree, kit, ios_kit, clang, jobs):
    step("compile")
    hc, hcxx = headers(clang, ios_kit)
    clangxx = os.path.join(os.path.dirname(clang), "clang++" + EXE)
    if not os.path.exists(clangxx):
        clangxx = clang
    srcs = [l.split(None, 1) for l in open(os.path.join(HERE, "plat_sources_linux.txt")) if l.strip()]
    srcs = [(int(k), r.strip()) for k, r in srcs]
    sets = flag_sets(tree, kit)
    # (FullDex's glue file: shipped beside this builder, compiled with the game's own flags)
    glue = os.path.join(HERE, "fd_ppw_linux.c")
    main = next(k for k, s in enumerate(sets) if s[1] is None)
    out = os.path.join(work, "obj_ios"); os.makedirs(out, exist_ok=True)
    log = os.path.join(work, "compile_ios.log")
    def one(item):
        k, rel = item
        src = rel if os.path.isabs(rel) else os.path.join(tree, rel)
        obj = os.path.join(out, os.path.basename(rel) if os.path.isabs(rel) else rel.replace("/", "_")) + ".o"
        if os.path.exists(obj) and os.path.getmtime(obj) > os.path.getmtime(src):
            return rel, 0, b"", obj
        cpp = rel.endswith(".cpp")
        cc = [clangxx, "-x", "c++", "-std=c++17"] + hcxx if cpp else [clang] + hc
        extra = ["-DLINK_PPWLOBBY", "-std=c99"] if src == glue else []
        r = subprocess.run(cc + sets[k][0] + extra + ["-c", src, "-o", obj], cwd=os.path.join(tree, "build_nx"),
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        return rel, r.returncode, r.stdout, obj
    items = srcs + [(main, glue)]
    bad = []; groups = {}; kof = dict((r, k) for k, r in items)
    with concurrent.futures.ThreadPoolExecutor(max(1, jobs)) as ex, open(log, "wb") as lg:
        for n, (rel, rc, msg, obj) in enumerate(ex.map(one, items), 1):
            if msg: lg.write(("--- %s\n" % rel).encode() + msg)
            if rc: bad.append(rel)
            groups.setdefault(sets[kof[rel]][1], []).append(obj)
            if n % 10 == 0 or n == len(items):
                print("compiled %d of %d" % (n, len(items)), flush=True)
    if bad:
        fail("the game's code did not compile (%d files, first %s), see %s" % (len(bad), bad[0], log))
    # the trainer AI's script: the C preprocessor over it, then the assembler; Apple's symbols start with _ and it
    # has no ELF stack note
    ss = os.path.join(out, "trainer_ai_script.ss"); ai = os.path.join(out, "trainer_ai_script.o")
    if not os.path.exists(ai):
        inc = ["-I" + os.path.join(tree, d) for d in ("asm", "build_nx", "include")]
        run([clang, TARGET, "-E", "-x", "c", "-D__ASSEMBLER__", "-DgTrainerAITable=_gTrainerAITable"] + hc + inc +
            [os.path.join(tree, "src", "battle", "trainer_ai", "script.s"), "-o", ss], log)
        t = open(ss).read()
        t = "\n".join(l for l in t.split("\n") if "GNU-stack" not in l)
        open(ss, "w").write(apple_local_labels(t))
        run([clang, TARGET, "-c", "-x", "assembler", ss, "-o", ai] + inc, log)
    return groups, ai


def run_env(cmd, log, env):
    """run(), with PATH where ld64.lld is"""
    cmd = [str(c) for c in cmd]
    with open(log, "a") as out:
        out.write("+ " + " ".join(cmd) + "\n"); out.flush()
        rc = subprocess.call(cmd, stdout=out, stderr=subprocess.STDOUT, env=env)
    if rc != 0:
        fail("%s failed (%d), see %s" % (os.path.basename(cmd[0]), rc, log))


def ld64(work, lld):
    """lld links Apple's files when it is called ld64.lld: a copy of it by that name, beside it when it can be (the
    Windows kit's needs its DLLs beside it)"""
    for d in (os.path.dirname(lld), os.path.join(work, "bin")):
        p = os.path.join(d, "ld64.lld" + EXE)
        if os.path.exists(p):
            return d
        try:
            os.makedirs(d, exist_ok=True)
            shutil.copyfile(lld, p); os.chmod(p, 0o755)
            return d
        except OSError:
            continue
    fail("could not make ld64.lld from %s" % lld)


def angle_obj(work, clang, ios_kit):
    """fd_angle.c (beside this builder, or in ../plat for the HeartGold/SoulSilver one): the game's OpenGL ES through
    ANGLE when iOS's own can't make a context. [] when it isn't there (an older kit)."""
    for d in (HERE, os.path.join(os.path.dirname(HERE), "plat")):
        src = os.path.join(d, "fd_angle.c")
        if os.path.isfile(src):
            obj = os.path.join(work, "fd_angle.o")
            c, _ = headers(clang, ios_kit)
            run([clang, TARGET, "-O2", "-g0"] + c + ["-c", src, "-o", obj], os.path.join(work, "fd_angle.log"))
            return [obj]
    return []


# FullDex's save states (the kit's fdx_ntr_state.c): from the link's map, the game's writable memory (fdstate.ranges:
# the variables of the game's code, of the SDK's libraries, and the DS's memory: libsim's sim_vars.c and ntr_io.s)
# and its code (fdstate.text: whose allocations are the game's), "address size what" at the map's addresses. Not the
# host's: the rest of libsim (the renderer, the menu, the sound output), the network's libraries, FullDex's own.
STATE_HOST_LIBS = {"libsim.a", "libSDL2.a", "libenet.a", "libssl.a", "libsoc.a", "libcps.a", "libwm.a", "libwvr.a",
                   "libmb.a", "libwbt.a", "libwcm.a", "libfdapple.a", "libfdstate.a"}
STATE_FROM_SIM = ("sim_vars", "ntr_io")
STATE_DATA = {("__DATA", "__data"), ("__DATA", "__bss"), ("__DATA", "__common"), ("__DATA", "__ntr_io")}
# (the host's, in the SDK's libraries: libos's table of the threads and its lock, FullDex's list of them, the
# threads' exit flags; libfs's ROM index and block cache)
STATE_LEFT_OUT = {"osiThreadMutex", "s_threadList", "s_curThreadListIdx", "s_fdOsThreads", "s_fdOsEnded",
                  "exitThreadStatus", "killThreadStatus"}
STATE_LEFT_OUT_PREFIX = ("s_fdRom", "s_fdRc", "g_fdRc")


def state_keep(src):
    m = re.match(r"(.*?)([^/\\]+\.a)\((.*)\)$", src)
    if m:
        lib, member = m.group(2), m.group(3)
        if lib.startswith("libdwc"):
            return False
        if lib == "libsim.a":
            return any(k in member for k in STATE_FROM_SIM)
        return lib not in STATE_HOST_LIBS
    base = re.split(r"[/\\]", src)[-1]
    return base.endswith(".o") and not base.startswith(("fd_angle", "fdx_")) and "linker synthesized" not in src


def state_ranges(mapfile, out):
    files, sects, syms, mode = {}, [], [], None
    for l in open(mapfile, errors="replace"):
        l = l.strip()
        if l.startswith("# Object files:"): mode = "f"; continue
        if l.startswith("# Sections:"): mode = "s"; continue
        if l.startswith("# Symbols:"): mode = "y"; continue
        if l.startswith("# Dead Stripped"): mode = None; continue
        if not l or l.startswith("#"): continue
        if mode == "f":
            m = re.match(r"\[\s*(\d+)\]\s+(.*)$", l)
            if m: files[int(m.group(1))] = m.group(2)
        elif mode == "s":
            f = l.split()
            if len(f) >= 4 and f[0].startswith("0x"): sects.append((int(f[0], 16), int(f[1], 16), f[2], f[3]))
        elif mode == "y":
            m = re.match(r"0x([0-9A-Fa-f]+)\s+0x([0-9A-Fa-f]+)\s+\[\s*(\d+)\]\s+(.*)$", l)
            if m: syms.append((int(m.group(1), 16), int(m.group(2), 16), files.get(int(m.group(3)), "?"), m.group(4)))
    def sect_of(a):
        for lo, n, seg, sec in sects:
            if lo <= a < lo + n: return (seg, sec), lo + n
        return None, 0
    data, text = [], []
    syms.sort()
    for i, (a, n, src, name) in enumerate(syms):
        sec, end = sect_of(a)
        bare = name[1:] if name.startswith("_") else name
        if sec in STATE_DATA:
            if not state_keep(src) or bare in STATE_LEFT_OUT or bare.startswith(STATE_LEFT_OUT_PREFIX):
                continue
            # (up to the next name, when it is the same object's: its unnamed data too)
            nxt = syms[i + 1] if i + 1 < len(syms) else None
            if nxt and nxt[2] == src and a + n < nxt[0] <= min(end, a + n + 4096): n = nxt[0] - a
            if n: data.append((a, n))
        elif sec == ("__TEXT", "__text"):
            if state_keep(src) and not bare.startswith(("FD_Rom", "FD_Rc")) and n: text.append((a, n))
    # (the game's save, for FullDex's companion: the decomp's sSaveDataPtr, the game's own)
    save = [a for a, n, src, name in syms if name == "_sSaveDataPtr" and state_keep(src)]
    # (and its buttons, for the cheats' conditions: libsim's KEYINPUT)
    keys = [a for a, n, src, name in syms if name == "_s_reg_PAD_KEYINPUT"]
    with open(os.path.join(out, "fdstate.save"), "w") as o:
        if save: o.write("%x\n%x\n" % (save[0], keys[0] if keys else 0))
    print("fdstate.save: %s" % ("%x" % save[0] if save else "not found"), flush=True)
    for what, regs in (("fdstate.ranges", data), ("fdstate.text", text)):
        regs.sort(); merged = []
        for a, n in regs:
            if merged and a <= merged[-1][0] + merged[-1][1]:
                merged[-1] = (merged[-1][0], max(merged[-1][0] + merged[-1][1], a + n) - merged[-1][0])
            else:
                merged.append((a, n))
        with open(os.path.join(out, what), "w") as o:
            for a, n in merged: o.write("%x %x\n" % (a, n))
        print("%s: %d regions, %d KiB" % (what, len(merged), sum(n for _, n in merged) >> 10), flush=True)


def link(work, tree, groups, ai, kit, ios_kit, clang, lld, loader):
    step("link")
    if not os.path.isfile(loader):
        fail("no FullDex for iPhone program to build against: %s" % loader)
    out = os.path.join(work, "out-ios", NAME); os.makedirs(out, exist_ok=True)
    log = os.path.join(work, "link_ios.log")
    # (the game's lib/ parts linked as objects, not archives: an archive's index leaves common symbols out, and
    # -dead_strip drops what nothing uses anyway)
    libs = [os.path.join(kit, "lib", n) for n in open(os.path.join(kit, "lib", "order.txt")).read().split() if not n.startswith("GAME:")]
    rsp = os.path.join(work, "obj_ios", "objs.rsp")
    allobjs = sorted(o for objs in groups.values() for o in objs)
    open(rsp, "w").write("\n".join('"%s"' % o.replace("\\", "/") for o in allobjs) + "\n")
    made = os.path.join(out, NAME)
    bindir = ld64(work, lld)
    env = dict(os.environ, PATH=bindir + os.pathsep + os.environ.get("PATH", ""))
    # (a .tbd for the program: GitHub's check, which has no FullDex for iPhone, links against its names only)
    ldr = [loader] if loader.endswith(".tbd") else ["-Wl,-bundle_loader," + loader]
    mapfile = os.path.join(work, "link_ios.map")
    run_env([clang, TARGET, "-fuse-ld=lld", "-nostdlib", "-bundle", "-Wl,-dead_strip", "-Wl,-map," + mapfile, "-o", made,
             os.path.join(kit, "obj", "ntr_crt0.o"), "@" + rsp, ai] + angle_obj(work, clang, ios_kit) + libs +
            [os.path.join(kit, "lib", "libenet.a"), os.path.join(ios_kit, "libSystem.tbd"), os.path.join(ios_kit, "libc++.tbd")] + ldr,
            log, env)
    strip = os.path.join(os.path.dirname(clang), "llvm-strip" + EXE)
    if os.path.exists(strip):
        run([strip, "-x", made], log)
    if os.path.exists(os.path.join(kit, "lib", "libfdstate.a")):
        state_ranges(mapfile, out)
    shutil.copyfile(os.path.join(tree, "res", "pc_port", "header.bin"), os.path.join(out, "header.bin"))
    shutil.copyfile(os.path.join(tree, "language.csv"), os.path.join(out, "language.csv"))
    shutil.copyfile(os.path.join(tree, "res", "pc_port", "dwc_nv.bin"), os.path.join(out, "firmware.bin"))
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--rom", required=True); ap.add_argument("--work", required=True); ap.add_argument("--kit", required=True)
    ap.add_argument("--ios-kit", required=True); ap.add_argument("--clang", required=True); ap.add_argument("--lld", required=True)
    ap.add_argument("--loader", required=True, help="FullDex for iPhone's own program, from the player's .ipa")
    ap.add_argument("--tgz", help="pokeplatinum at the pin, already downloaded (GitHub's archive)")
    ap.add_argument("--metang-tgz", help="metang at its tag, already downloaded (GitHub's archive)")
    ap.add_argument("--jobs", type=int, default=os.cpu_count() or 2)
    ap.add_argument("--out", help="the folder to put the game's folder in")
    a = ap.parse_args()
    work = os.path.abspath(a.work); os.makedirs(work, exist_ok=True); kit = os.path.abspath(a.kit)
    if not os.path.exists(os.path.join(kit, "lib", "order.txt")):
        fail("no iPhone kit at %s" % kit)
    code = check_rom(os.path.abspath(a.rom))
    tree = source(work, os.path.abspath(a.tgz) if a.tgz else None, os.path.abspath(a.metang_tgz) if a.metang_tgz else None)
    if plat_fixes:
        plat_fixes.apply_all(tree, fail=fail)
    gen(tree)
    groups, ai = compile_game(work, tree, kit, os.path.abspath(a.ios_kit), a.clang, a.jobs)
    made = link(work, tree, groups, ai, kit, os.path.abspath(a.ios_kit), a.clang, a.lld, os.path.abspath(a.loader))
    if a.out:
        dst = os.path.join(os.path.abspath(a.out), NAME); os.makedirs(dst, exist_ok=True)
        for f in os.listdir(made):
            shutil.copy2(os.path.join(made, f), os.path.join(dst, f))
        made = dst
    open(os.path.join(made, "roms.txt"), "w").write("%s %s\n" % (code, code_fingerprint(os.path.abspath(a.rom))))
    print("done %s" % made, flush=True)


if __name__ == "__main__":
    main()
