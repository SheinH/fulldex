#!/usr/bin/env python3
"""plat_build_android.py -- FullDex's native Pokemon Platinum for Android phones and tablets (Put On My Phone), built on
the player's PC from their ROM.

The same game as plat_build_ios.py makes for iPhones, from the same parts (the player's ROM, cybervisi0n's
pokeplatinum at the pin with FullDex's changes, the headers plat_gen.py makes), compiled for arm64 Android with
LLVM's clang (the Windows kit's llvm-mingw) and the Android NDK's headers and libraries (the kit's android-ndk: its
sysroot's include, the C++ library and the system libraries' link stubs), and linked by ld.lld with the Android kit
(android-kit/plat: libntr and its libraries for Android on OpenGL ES with the on-screen buttons, made with the NDK by
mac_ntr_kit.py's android mode) into a shared library that uses FullDex for Android's own SDL2 (libSDL2.so).

    plat_build_android.py --rom PATH --work DIR --kit DIR --ndk DIR --clang EXE --lld EXE
                          [--tgz F] [--metang-tgz F] [--jobs N] [--out DIR] [--hack]

--hack: the ROM is a hack of Platinum, such as Renegade Platinum 1.3.0. The clean check is left out. The game's data
comes from the ROM's files at run time (and its type chart, map headers and shiny odds through FD_HackDataInit); the
tables and code edits compiled into the binary come from the ROM at build time via tools/native/hacks/plat.

The game is a folder: fulldex-native-platinum.so (FullDex calls its ntr_main), header.bin, language.csv,
firmware.bin, roms.txt. Prints "step: <name>" before each step and "done <folder>" at the end; "error: <what>" and a
non-zero exit when something fails.
"""
import argparse, concurrent.futures, glob, hashlib, json, os, shutil, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(HERE)), "native"))                  # plat_fixes.py
import plat_fixes
import plat_build
from plat_build import check_rom, source, gen          # (the same ROM check, source and headers as the Switch's)
from hgss_build import code_fingerprint, step, fail, run
PLAT_DATA = HERE if os.path.exists(os.path.join(HERE, "plat_flags_linux.json")) else os.path.dirname(os.path.abspath(plat_build.__file__))

NAME = "fulldex-native-platinum"
API = "24"
TARGET = "--target=aarch64-linux-android" + API
DEFS = ["-DSDK_AARCH64", "-DSDK_BUILD_ANDROID", "-DSIM_GLES", "-DFD_TOUCHPAD", "-fPIC"]
EXE = ".exe" if os.name == "nt" else ""


def ndk_parts(ndk):
    """the NDK's parts the build takes: its sysroot (headers, C++ library, link stubs) and runtime archives;
    works with both the stripped Windows-kit layout (ndk/sysroot, ndk/rt) and a full Android NDK installation"""
    sysroot = os.path.join(ndk, "sysroot")
    if os.path.isdir(sysroot):
        rt = os.path.join(ndk, "rt")
        unwind = os.path.join(rt, "libunwind.a")
        builtins = os.path.join(rt, "libclang_rt.builtins-aarch64-android.a")
    else:
        tcs = glob.glob(os.path.join(ndk, "toolchains", "llvm", "prebuilt", "*"))
        if not tcs:
            fail("no NDK sysroot or LLVM toolchain under %s" % ndk)
        tc = tcs[0]
        sysroot = os.path.join(tc, "sysroot")
        clang_linux = glob.glob(os.path.join(tc, "lib", "clang", "*", "lib", "linux"))
        if not clang_linux:
            fail("no clang runtime libraries under %s" % tc)
        rt = os.path.join(clang_linux[0], "aarch64")
        unwind = os.path.join(rt, "libunwind.a")
        builtins = os.path.join(clang_linux[0], "libclang_rt.builtins-aarch64-android.a")
    lib = os.path.join(sysroot, "usr", "lib", "aarch64-linux-android")
    return {"sysroot": sysroot, "lib": lib, "api": os.path.join(lib, API), "rt": rt,
            "unwind": unwind, "builtins": builtins}


def flag_sets(tree, kit, ndk):
    """the Linux build's compile flags (plat_flags_linux.json, tree-relative), pointed at this tree and the Android kit;
    each set's archive (the game's lib/ parts) or None for the program's own objects"""
    P = os.path.join(kit, "inc"); D = os.path.join(kit, "inc", "deps")
    base = [TARGET, "--sysroot=" + ndk_parts(ndk)["sysroot"], "-w", "-g0", "-O2"] + DEFS
    out = []
    for fs in json.load(open(os.path.join(PLAT_DATA, "plat_flags_linux.json"))):
        f = list(base); archive = None
        for x in fs:
            if x in ("-g", "-DSDK_X86", "-DSDK_CODE_X86", "-fno-sanitize=undefined") or x.startswith("-O"):
                continue
            if x.startswith("-I@T/"):
                rel = x[5:]
                if rel.startswith("build_nx/lib/") and rel.endswith(".a.p") and archive is None:
                    archive = os.path.basename(rel)[:-4]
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


def kit_inc_hash(kit):
    """the kit's headers, names and contents: they hold code too (backup.h's save writes), so objects compiled
    against other headers must not be reused"""
    kh = hashlib.sha1()
    inc = os.path.join(kit, "inc")
    for d, dirs, files in sorted(os.walk(inc)):
        dirs.sort()
        for n in sorted(files):
            p = os.path.join(d, n)
            kh.update(os.path.relpath(p, inc).encode() + b"\0")
            with open(p, "rb") as fh:
                kh.update(fh.read())
    return kh.hexdigest()


def hack_rom(path):
    """check_rom without the clean check: the header code of a hack's ROM"""
    step("rom")
    if not os.path.isfile(path):
        fail("no ROM at %s" % path)
    with open(path, "rb") as f:
        code = f.read(0x10)[0x0C:0x10].decode("ascii", "replace")
    if code not in plat_build.CODES:
        fail("this ROM is %s; the native game is Platinum (CPU*)" % code)
    return code


HACK_MARK = ".fulldex-hack-plat"


def apply_hack(tree, rom):
    """apply a Platinum hack's code changes (tools/native/hacks/plat) after plat-fulldex.patch and before plat_gen.py.
    The mark file records the ROM and module hash so object caches stay isolated between clean and hack builds.
    rom None (a clean build): refuses a tree that still carries hack edits."""
    mark = os.path.join(tree, HACK_MARK)
    if rom is None:
        if os.path.exists(mark):
            fail("%s holds a hack's code changes; build the clean game in another --work folder" % tree)
        return
    pkg = os.environ.get("FD_PLAT_HACKS") or os.path.join(os.path.dirname(os.path.dirname(HERE)), "native", "hacks", "plat")
    if not os.path.exists(os.path.join(pkg, "__init__.py")):
        print("hack: no tools/native/hacks/plat; only what the game reads from the ROM (FD_HackDataInit)", flush=True)
        open(mark, "w").write("rom %s\nno module\n" % code_fingerprint(rom))
        return
    step("hack")
    try:
        import importlib.util
        spec = importlib.util.spec_from_file_location("fulldex_plat_hack", os.path.join(pkg, "__init__.py"),
                                                      submodule_search_locations=[pkg])
        plat_hack = importlib.util.module_from_spec(spec)
        sys.modules["fulldex_plat_hack"] = plat_hack
        spec.loader.exec_module(plat_hack)
    except Exception as e:
        print("hack: tools/native/hacks/plat could not be imported (%s); only FD_HackDataInit" % e, flush=True)
        open(mark, "w").write("rom %s\nno module\n" % code_fingerprint(rom))
        return
    r = plat_hack.apply(tree, rom, log=lambda *m: print("hack:", *m, flush=True)) or {}
    changed = sorted(r.get("changed") or ())
    print("hack: %s, %d files changed" % (r.get("hack"), len(changed)), flush=True)
    mh = hashlib.sha1()
    for d, dirs, files in sorted(os.walk(pkg)):
        dirs[:] = sorted(x for x in dirs if x != "__pycache__")
        for n in sorted(f for f in files if f.endswith(".py")):
            mh.update(n.encode() + b"\0" + open(os.path.join(d, n), "rb").read())
    before = open(mark).read() if os.path.exists(mark) else None
    now = "rom %s\nmodule %s\n" % (code_fingerprint(rom), mh.hexdigest())
    if now != before or changed:
        open(mark, "w").write(now)
        done = os.path.join(tree, "build_nx", ".done")
        if os.path.exists(done):
            os.remove(done)


# Stub entry points for the Wi-Fi Plaza lobby library when fd_ppw_linux.c is not shipped beside plat_build.py.
PPW_GLUE = r"""#include <nitro.h>
#include <ppwlobby/ppw_lobby.h>
#define NO PPW_LOBBY_RESULT_ERROR_STATE
PPW_LOBBY_RESULT PPW_LobbyInitializeAsync(const char *a, const char *b, DWC_LOBBY_CHANNEL_PREFIX c, const PPW_LobbyCallbacks *d, const DWCUserData *e, const u8 *f, u32 g) { return NO; }
PPW_LOBBY_RESULT PPW_LobbyInitializePidAsync(const char *a, const char *b, DWC_LOBBY_CHANNEL_PREFIX c, const PPW_LobbyCallbacks *d, s32 e, const u8 *f, u32 g) { return NO; }
PPW_LOBBY_RESULT PPW_LobbyShutdownAsync() { return NO; }
PPW_LOBBY_STATE PPW_LobbyProcess() { return PPW_LOBBY_STATE_ERROR; }
PPW_LOBBY_ERROR PPW_LobbyGetLastError() { return PPW_LOBBY_ERROR_SESSION; }
s32 PPW_LobbyToErrorCode(PPW_LOBBY_ERROR err) { return PPW_LOBBY_ERROR_CODE_BASE + (s32)err; }
PPW_LOBBY_ERROR ov66_02237134(PPW_LOBBY_RESULT result) { return result == PPW_LOBBY_RESULT_SUCCESS ? PPW_LOBBY_ERROR_NONE : PPW_LOBBY_ERROR_SESSION; }
PPW_LOBBY_RESULT PPW_LobbyJoinSubChannelAsync(PPW_LOBBY_CHANNEL_KIND a) { return NO; }
PPW_LOBBY_RESULT PPW_LobbyLeaveSubChannel() { return NO; }
PPW_LOBBY_RESULT PPW_LobbyGetTimeInfo(PPW_LobbyTimeInfo *a) { return NO; }
PPW_LOBBY_RESULT PPW_LobbySetSchedule(const PPW_LobbySchedule *a, u32 b) { return NO; }
PPW_LOBBY_RESULT PPW_LobbyGetSchedule(PPW_LobbySchedule *a, u32 *b) { return NO; }
PPW_LOBBY_CHANNEL_STATE PPW_LobbyGetSubChannelState() { return PPW_LOBBY_CHANNEL_STATE_NONE; }
PPW_LOBBY_RESULT PPW_LobbySetChannelData(s32 a, PPW_LOBBY_CHANNEL_KIND b, const char *c, const u8 *d, u32 e) { return NO; }
PPW_LOBBY_RESULT PPW_LobbyGetChannelDataAsync(s32 a, PPW_LOBBY_CHANNEL_KIND b, const char *c, void *d) { return NO; }
PPW_LOBBY_RESULT PPW_LobbySendChannelStringMessage(PPW_LOBBY_CHANNEL_KIND a, s32 b, const char *c) { return NO; }
PPW_LOBBY_RESULT PPW_LobbySendPlayerStringMessage(s32 a, s32 b, const char *c) { return NO; }
PPW_LOBBY_RESULT PPW_LobbySendChannelBinaryMessage(PPW_LOBBY_CHANNEL_KIND a, s32 b, const u8 *c, u32 d) { return NO; }
PPW_LOBBY_RESULT PPW_LobbySendPlayerBinaryMessage(s32 a, s32 b, const u8 *c, u32 d) { return NO; }
s32 PPW_LobbyGetMyUserId() { return -1; }
PPW_LOBBY_RESULT PPW_LobbyEnumUserId(s32 *a, u32 *n) { if (n) *n = 0; return NO; }
PPW_LOBBY_RESULT PPW_LobbyGetProfile(s32 a, u8 *b, u32 *c) { return NO; }
PPW_LOBBY_RESULT PPW_LobbyUpdateMyProfile(const u8 *a, u32 b, BOOL c) { return NO; }
PPW_LOBBY_RESULT PPW_LobbyStartRecruit(PPW_LobbyRecruitInfo *a) { return NO; }
PPW_LOBBY_RESULT PPW_LobbyUpdateRecruitInfo(const PPW_LobbyRecruitInfo *a) { return NO; }
PPW_LOBBY_RESULT PPW_LobbyStopRecruit() { return NO; }
PPW_LOBBY_RESULT PPW_LobbySubmitQuestionnaire(s32 a) { return NO; }
BOOL PPW_IsConnectedUserId(const DWCFriendsMatchControl *a, s32 b) { return FALSE; }
void PPW_LobbySetEncInitData(const char *a) { }
"""


def ppw_glue(work):
    """the builder's fd_ppw_linux.c, or this script's copy written into the work folder"""
    glue = os.path.join(PLAT_DATA, "fd_ppw_linux.c")
    if os.path.exists(glue):
        return glue
    glue = os.path.join(work, "fd_ppw_linux.c")
    if not os.path.exists(glue) or open(glue).read() != PPW_GLUE:
        open(glue, "w").write(PPW_GLUE)
    return glue


def wide_kit(kit):
    """True for source-built kits that export the wide renderer and DS register layout."""
    return os.path.isfile(os.path.join(kit, "wide-kit"))


def parse_depfile(dep):
    """Parse a clang -MMD Makefile depfile into a list of prerequisite paths."""
    with open(dep, encoding="utf-8", errors="replace") as fh:
        text = fh.read()
    text = text.replace("\\\r\n", " ").replace("\\\n", " ")
    colon = text.find(":")
    if colon < 0:
        return None
    rest = text[colon + 1:]
    deps, cur, i, n = [], [], 0, len(rest)
    while i < n:
        ch = rest[i]
        if ch == "\\" and i + 1 < n and rest[i + 1] in (" ", "\t", "#", "$"):
            cur.append(rest[i + 1])
            i += 2
        elif ch in (" ", "\t", "\r", "\n"):
            if cur:
                deps.append("".join(cur))
                cur = []
            i += 1
        else:
            cur.append(ch)
            i += 1
    if cur:
        deps.append("".join(cur))
    return deps


def needs_rebuild(obj, src, dep, cwd=None):
    """Return True when obj must be rebuilt based on src and all headers recorded in dep."""
    if not os.path.exists(obj) or not os.path.exists(dep):
        return True
    obj_mtime = os.path.getmtime(obj)
    if not os.path.exists(src) or os.path.getmtime(src) >= obj_mtime:
        return True
    deps = parse_depfile(dep)
    if deps is None:
        return True
    for d in deps:
        p = d if os.path.isabs(d) or not cwd else os.path.join(cwd, d)
        if not os.path.exists(p) or os.path.getmtime(p) >= obj_mtime:
            return True
    return False


def compile_game(work, tree, kit, ndk, clang, jobs):
    step("compile")
    clangxx = os.path.join(os.path.dirname(clang), "clang++" + EXE)
    if not os.path.exists(clangxx):
        clangxx = clang
    srcs = [l.split(None, 1) for l in open(os.path.join(PLAT_DATA, "plat_sources_linux.txt")) if l.strip()]
    srcs = [(int(k), r.strip()) for k, r in srcs]
    sets = flag_sets(tree, kit, ndk)
    glue = ppw_glue(work)
    main = next(k for k, s in enumerate(sets) if s[1] is None)
    mark = os.path.join(tree, HACK_MARK)
    hk = open(mark).read() if os.path.exists(mark) else ""
    key = hashlib.sha1(("\0".join("\0".join(f) for f, _ in sets) + "\0" + kit_inc_hash(kit) + "\0" + hk).encode()).hexdigest()[:10]
    out = os.path.join(work, "obj_android_" + key); os.makedirs(out, exist_ok=True)
    log = os.path.join(work, "compile_android.log")
    build_cwd = os.path.join(tree, "build_nx")
    def one(item):
        k, rel = item
        src = rel if os.path.isabs(rel) else os.path.join(tree, rel)
        obj = os.path.join(out, os.path.basename(rel) if os.path.isabs(rel) else rel.replace("/", "_")) + ".o"
        dep = obj + ".d"
        if not needs_rebuild(obj, src, dep, build_cwd):
            return rel, 0, b"", obj
        cc = [clangxx, "-x", "c++", "-std=c++17", "-stdlib=libc++"] if rel.endswith(".cpp") else [clang]
        extra = ["-DLINK_PPWLOBBY", "-std=c99"] if src == glue else []
        r = subprocess.run(cc + sets[k][0] + extra + ["-MMD", "-MF", dep, "-c", src, "-o", obj], cwd=build_cwd,
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        return rel, r.returncode, r.stdout, obj
    items = srcs + [(main, glue)]
    bad = []; objs = []
    with concurrent.futures.ThreadPoolExecutor(max(1, jobs)) as ex, open(log, "wb") as lg:
        for n, (rel, rc, msg, obj) in enumerate(ex.map(one, items), 1):
            if msg: lg.write(("--- %s\n" % rel).encode() + msg)
            if rc: bad.append(rel)
            objs.append(obj)
            if n % 10 == 0 or n == len(items):
                print("compiled %d of %d" % (n, len(items)), flush=True)
    if bad:
        fail("the game's code did not compile (%d files, first %s), see %s" % (len(bad), bad[0], log))
    # the trainer AI's script: the C preprocessor over it, then the assembler
    ss = os.path.join(out, "trainer_ai_script.ss"); ai = os.path.join(out, "trainer_ai_script.o")
    ai_src = os.path.join(tree, "src", "battle", "trainer_ai", "script.s")
    ai_dep = ai + ".d"
    if needs_rebuild(ai, ai_src, ai_dep):
        inc = ["-I" + os.path.join(tree, d) for d in ("asm", "build_nx", "include")]
        run([clang, TARGET, "-E", "-x", "c", "-D__ASSEMBLER__", "-MMD", "-MF", ai_dep, "-MT", ai] + inc + [ai_src, "-o", ss], log)
        run([clang, TARGET, "-c", "-x", "assembler", ss, "-o", ai] + inc, log)
    return objs + [ai]


def link_so(work, objs, kit, ndk, clang, lld, name, log, extra=()):
    """the shared library: the game's objects, the kit's archives, the NDK's C++ library and runtime, Android's C
    library and FullDex's SDL2 (both as the phone has them), every name found now (--no-undefined)"""
    n = ndk_parts(ndk)
    libs = [os.path.join(kit, "lib", x) for x in open(os.path.join(kit, "lib", "order.txt")).read().split() if not x.startswith("GAME:")]
    rsp = os.path.join(work, name + ".rsp")
    open(rsp, "w").write("\n".join('"%s"' % o.replace("\\", "/") for o in objs) + "\n")
    out = os.path.join(work, "out-android", name); os.makedirs(out, exist_ok=True)
    made = os.path.join(out, name + ".so")
    # (only ntr_main seen from outside: nothing of the game's clashes with FullDex's own names in its process)
    vs = os.path.join(work, name + ".map")
    open(vs, "w").write("{ global: ntr_main; local: *; };\n")
    run([clang, TARGET, "-fuse-ld=lld", "--ld-path=" + lld, "-shared", "-nostdlib", "-Wl,-soname," + name + ".so",
         "-Wl,--gc-sections", "-Wl,--no-undefined", "-Wl,-z,max-page-size=16384", "-Wl,-z,common-page-size=16384",
         "-Wl,--version-script=" + vs, "-o", made, os.path.join(n["api"], "crtbegin_so.o"), "@" + rsp] + list(extra) +
        ["-Wl,--start-group"] + libs + [os.path.join(kit, "lib", "libenet.a"), "-Wl,--end-group",
         os.path.join(kit, "lib", "libSDL2.so"), os.path.join(n["lib"], "libc++_static.a"), os.path.join(n["lib"], "libc++abi.a"),
         n["unwind"], n["builtins"]] +
        [os.path.join(n["api"], l) for l in ("libc.so", "libm.so", "libdl.so", "liblog.so")] +
        [os.path.join(n["api"], "crtend_so.o")], log)
    kit_script = os.path.join(HERE, "build_android_ntr_kit.py")
    if wide_kit(kit):
        r = subprocess.run([sys.executable, kit_script, "--check-hw-layout", made, kit, ndk],
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT, universal_newlines=True)
        for line in r.stdout.splitlines():
            print(line, flush=True)
        if r.returncode:
            fail("DS register layout check failed on %s" % made)
    strip = os.path.join(os.path.dirname(clang), "llvm-strip" + EXE)
    if os.path.exists(strip):
        run([strip, "--strip-unneeded", made], log)
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--rom", required=True); ap.add_argument("--work", required=True); ap.add_argument("--kit", required=True)
    ap.add_argument("--ndk", required=True); ap.add_argument("--clang", required=True); ap.add_argument("--lld", required=True)
    ap.add_argument("--tgz"); ap.add_argument("--metang-tgz")
    ap.add_argument("--jobs", type=int, default=os.cpu_count() or 2)
    ap.add_argument("--out", help="the folder to put the game's folder in")
    ap.add_argument("--hack", action="store_true", help="the ROM is a hack: no clean check, its code changes applied")
    a = ap.parse_args()
    work = os.path.abspath(a.work); os.makedirs(work, exist_ok=True); kit = os.path.abspath(a.kit)
    if not os.path.exists(os.path.join(kit, "lib", "order.txt")):
        fail("no Android kit at %s" % kit)
    code = (hack_rom if a.hack else check_rom)(os.path.abspath(a.rom))
    tree = source(work, os.path.abspath(a.tgz) if a.tgz else None, os.path.abspath(a.metang_tgz) if a.metang_tgz else None)
    apply_hack(tree, os.path.abspath(a.rom) if a.hack else None)
    plat_fixes.apply_all(tree, fail=fail)
    gen(tree)
    objs = compile_game(work, tree, kit, os.path.abspath(a.ndk), a.clang, a.jobs)
    step("link")
    made = link_so(work, objs, kit, os.path.abspath(a.ndk), a.clang, a.lld, NAME, os.path.join(work, "link_android.log"))
    shutil.copyfile(os.path.join(tree, "res", "pc_port", "header.bin"), os.path.join(made, "header.bin"))
    shutil.copyfile(os.path.join(tree, "language.csv"), os.path.join(made, "language.csv"))
    shutil.copyfile(os.path.join(tree, "res", "pc_port", "dwc_nv.bin"), os.path.join(made, "firmware.bin"))
    if a.out:
        dst = os.path.join(os.path.abspath(a.out), NAME); os.makedirs(dst, exist_ok=True)
        for f in os.listdir(made):
            shutil.copy2(os.path.join(made, f), os.path.join(dst, f))
        made = dst
    open(os.path.join(made, "roms.txt"), "w").write("%s %s\n" % (code, code_fingerprint(os.path.abspath(a.rom))))
    print("done %s" % made, flush=True)


if __name__ == "__main__":
    main()
