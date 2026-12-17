#!/usr/bin/env python3
"""The Mac kit, or the iPhone's, for a decompiled DS game on libntr (Platinum, HeartGold / SoulSilver), made on a Mac
(GitHub's): libntr and its libraries compiled as FullDex's Linux build compiles them (make_mac_ntr_src.py's ntr.json),
with enet, and for the Mac SDL2, built static. No game code: the player's Mac (or, for the iPhone, their PC) compiles
the game itself and links it with this.

    mac_ntr_kit.py NTR_DIR ARCH OUT_DIR [--jobs N]

NTR_DIR: make_mac_ntr_src.py's folder (S/, B/, ntr.json). ARCH: arm64 or x86_64 (a Mac), or ios (iPhones and iPads,
arm64: libntr on OpenGL ES 3.0, ntr_gles.py, with the on-screen buttons and ntr_main, ntr_ios.py; SDL2's headers
only, as the game uses FullDex for iPhone's own SDL2). OUT_DIR: the kit (lib/, obj/, inc/, order.txt), as the Linux
kit's plat/ folder, with SDL2 (a Mac's) and enet in lib/; for ios also lib/undefined.txt, what the archives take
from iOS (names only).
"""
import ntr_layout
import argparse, concurrent.futures, json, os, shutil, subprocess, sys, tarfile, urllib.request

SDL2_URL = "https://github.com/libsdl-org/SDL/releases/download/release-2.30.11/SDL2-2.30.11.tar.gz"
SDL2_IOS_URL = "https://github.com/libsdl-org/SDL/releases/download/release-2.32.10/SDL2-2.32.10.tar.gz"  # (FullDex for iPhone's)
ENET_URL = "https://github.com/lsalzman/enet/archive/refs/tags/v1.3.18.tar.gz"
IOS = None
HERE = os.path.dirname(os.path.abspath(__file__))

ap = argparse.ArgumentParser()
ap.add_argument("ntr"); ap.add_argument("arch"); ap.add_argument("out")
ap.add_argument("--jobs", type=int, default=os.cpu_count() or 2)
a = ap.parse_args()
IOS = a.arch == "ios"
ANDROID = a.arch == "android"   # (Android phones, arm64: as the iPhone's, built with the NDK's clang: ANDROID_NDK)
MIN = "14.0" if IOS else "11.0"
AR, NM = ["ar"], ["xcrun", "nm"]
if ANDROID:
    import glob as _g
    tc = _g.glob(os.path.join(os.environ["ANDROID_NDK"], "toolchains", "llvm", "prebuilt", "*"))[0]
    TGT = ["--target=aarch64-linux-android24", "-fPIC"]
    CLANG = [os.path.join(tc, "bin", "clang")]; CLANGXX = [os.path.join(tc, "bin", "clang++")]
    AR, NM = [os.path.join(tc, "bin", "llvm-ar")], [os.path.join(tc, "bin", "llvm-nm")]
elif IOS:
    sdk = subprocess.check_output(["xcrun", "--sdk", "iphoneos", "--show-sdk-path"], universal_newlines=True).strip()
    TGT = ["-arch", "arm64", "-isysroot", sdk, "-miphoneos-version-min=" + MIN]
    CLANG = ["xcrun", "--sdk", "iphoneos", "clang"]; CLANGXX = ["xcrun", "--sdk", "iphoneos", "clang++"]
else:
    TGT = ["-arch", a.arch, "-mmacosx-version-min=" + MIN]
    CLANG = ["clang"]; CLANGXX = ["clang++"]
ntr, out = os.path.abspath(a.ntr), os.path.abspath(a.out)
work = out + "-work"
os.makedirs(work, exist_ok=True)
shutil.rmtree(out, ignore_errors=True)
for d in ("lib", "obj", "inc"):
    os.makedirs(os.path.join(out, d))
cc = CLANG + TGT

def run(cmd, cwd=None):
    r = subprocess.run(cmd, cwd=cwd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, universal_newlines=True)
    if r.returncode:
        print(r.stdout[-6000:]); sys.exit("failed: %s" % " ".join(cmd[:8]))
    return r.stdout

def fetch(url, name):
    p = os.path.join(work, name)
    if not os.path.exists(p):
        urllib.request.urlretrieve(url, p)
    d = os.path.join(work, name.split(".tar")[0])
    if not os.path.isdir(d):
        with tarfile.open(p) as t:
            t.extractall(work)
    return d

# SDL2, static (an iPhone's: FullDex for iPhone's own, only its headers here)
if IOS or ANDROID:
    sdl_src = fetch(SDL2_IOS_URL, "SDL2-2.32.10.tar.gz")
else:
    sdl_src = fetch(SDL2_URL, "SDL2-2.30.11.tar.gz")
sdl = os.path.join(work, "sdl2-" + a.arch)
if not IOS and not ANDROID and not os.path.exists(os.path.join(sdl, "lib", "libSDL2.a")):
    b = os.path.join(work, "sdl2-build-" + a.arch)
    run(["cmake", "-S", sdl_src, "-B", b, "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release", "-DCMAKE_OSX_ARCHITECTURES=" + a.arch,
         "-DCMAKE_OSX_DEPLOYMENT_TARGET=" + MIN, "-DSDL_SHARED=OFF", "-DSDL_STATIC=ON", "-DSDL_TEST=OFF",
         "-DCMAKE_INSTALL_PREFIX=" + sdl])
    run(["cmake", "--build", b, "--target", "install"])
# enet, static
enet_src = [os.path.join(work, d) for d in os.listdir(work) if d.startswith("enet-") and os.path.isdir(os.path.join(work, d))]
enet_src = enet_src[0] if enet_src else None
if not enet_src:
    p = os.path.join(work, "enet.tar.gz"); urllib.request.urlretrieve(ENET_URL, p)
    with tarfile.open(p) as t:
        t.extractall(work)
    enet_src = [os.path.join(work, d) for d in os.listdir(work) if d.startswith("enet-") and os.path.isdir(os.path.join(work, d))][0]
eo = []
for f in ("callbacks", "compress", "host", "list", "packet", "peer", "protocol", "unix"):
    o = os.path.join(work, "enet-%s-%s.o" % (f, a.arch))
    run(cc + ["-O2", "-DHAS_SOCKLEN_T=1", "-I" + os.path.join(enet_src, "include"), "-c", os.path.join(enet_src, f + ".c"), "-o", o])
    eo.append(o)
run(AR + ["rcs", os.path.join(out, "lib", "libenet.a")] + eo)
shutil.copytree(os.path.join(enet_src, "include", "enet"), os.path.join(out, "inc", "deps", "enet"))
if IOS or ANDROID:
    shutil.copytree(os.path.join(sdl_src, "include"), os.path.join(out, "inc", "deps", "SDL2"))
else:
    shutil.copytree(os.path.join(sdl, "include", "SDL2"), os.path.join(out, "inc", "deps", "SDL2"))
    shutil.copyfile(os.path.join(sdl, "lib", "libSDL2.a"), os.path.join(out, "lib", "libSDL2.a"))
if IOS or ANDROID:
    # libntr on OpenGL ES 3.0, its on-screen buttons and ntr_main (only where SIM_GLES, FD_TOUCHPAD, SDK_BUILD_IOS or
    # SDK_BUILD_ANDROID)
    for p in ("ntr_gles.py", "ntr_ios.py"):
        run([sys.executable, os.path.join(HERE, p), os.path.join(ntr, "S", "subprojects", "libntr")])

# libntrdwc's own wctype_t (make_mac_ntr_src.py renames it on Apple's systems): the system's typedef read first, so the
# renaming never reaches it (an iPhone's SDK reads it later than a Mac's); Android's C library has one of its own too
p = os.path.join(ntr, "S", "subprojects", "libntrdwc", "include", "decomp", "decomp_defs.h")
if os.path.exists(p):
    d = open(p).read()
    if "#define wctype_t dwc_wctype_t" in d and "__has_include(<wctype.h>)" not in d:
        d = d.replace("#ifdef __APPLE__\n#define wctype_t dwc_wctype_t",
                      "#if defined(__APPLE__) || defined(__ANDROID__)\n#if __has_include(<wctype.h>)\n#include <wctype.h>\n#endif\n#define wctype_t dwc_wctype_t", 1)
        open(p, "w").write(d)

# the profiler's clock: the Switch's counter register, which a Mac, an iPhone or an Android phone does not let a program
# read (it stops the game); the system clock elsewhere
p = os.path.join(ntr, "S", "subprojects", "libntr", "libraries", "sim", "src", "sim_main.cpp")
d = open(p).read()
clk = "#if defined(__aarch64__)\nstatic inline Uint64 fdNs() { Uint64 v; __asm__ volatile(\"mrs %0, cntpct_el0\""
if clk in d:
    open(p, "w").write(d.replace(clk, clk.replace("#if defined(__aarch64__)", "#if defined(__aarch64__) && defined(SDK_BUILD_NX)"), 1))

# FullDex's single-screen layouts in the simulator (tools/native/ntr_scenes.py: the emulator's own, from the game
# functions that ran), as in the PC's, the Switch's and Android's kits
sim = os.path.join(ntr, "S", "subprojects", "libntr", "libraries", "sim")
subprocess.check_call([sys.executable, os.path.join(os.path.dirname(HERE), "native", "ntr_scenes.py"), sim])

# libntr and its libraries
spec = json.load(open(os.path.join(ntr, "ntr.json")))
deps = os.path.join(out, "inc", "deps")
T = {"@S": os.path.join(ntr, "S"), "@B": os.path.join(ntr, "B"), "@DEPS": deps, "@SDL2": os.path.join(deps, "SDL2")}
def t(x):
    for k in sorted(T, key=len, reverse=True):
        x = x.replace(k, T[k])
    return x
# (an iPhone's: no common symbols, which an archive's index leaves out and LLVM's linker on the PC then never finds)
arch_defs = (["-DSDK_AARCH64", "-DSDK_BUILD_IOS", "-DSIM_GLES", "-DFD_TOUCHPAD", "-fno-common"] if IOS
             else ["-DSDK_AARCH64", "-DSDK_BUILD_ANDROID", "-DSIM_GLES", "-DFD_TOUCHPAD", "-fno-common"] if ANDROID
             else ["-DSDK_AARCH64"] if a.arch == "arm64" else ["-DSDK_X86", "-DSDK_CODE_X86"])
def flags(u):
    f = [x for x in u["flags"] if x not in ("cc", "c++", "-DSDK_X86", "-DSDK_CODE_X86", "-fno-sanitize=undefined")]
    return [t(x) for x in f] + arch_defs + ([] if ANDROID else ["-DSDK_BUILD_MACOS"]) + ["-Wno-everything"]
# Keep old objects compiled with the smaller VRAM declarations out of this kit.
objd = os.path.join(work, "obj-io-" + a.arch)
os.makedirs(objd, exist_ok=True)
log = os.path.join(work, "compile-%s.log" % a.arch)
# Compile a private copy so repeated builds always start with the original definitions.
vars_unit, = [u for u in spec["units"] if u["src"].endswith("/sim_vars.c")]
vars_c, io_asm = ntr_layout.prepare(os.path.dirname(os.path.dirname(sim)), apple=not ANDROID)
vars_path = os.path.join(objd, "sim_vars.c")
io_path = os.path.join(objd, "ntr_io.s")
io_obj = os.path.join(objd, "ntr_io.o")
with open(vars_path, "w") as f:
    f.write(vars_c)
with open(io_path, "w") as f:
    f.write(io_asm)
run(cc + ["-c", io_path, "-o", io_obj])

def one(u):
    o = os.path.join(objd, u["obj"].replace("/", "_"))
    if u is not vars_unit and os.path.exists(o):
        return u, 0, "", o
    # (C++: libc++'s newest parts without their macOS 13.3 availability marks; the debug window that uses them is off)
    # (an iPhone's too: the debug window's std::format wants iOS 16.3's libc++; on an older iOS the game's framework
    # does not load and the emulator plays the game, as it does for a ROM the framework was not made from)
    c = (CLANGXX + ["-std=c++17", "-D_LIBCPP_DISABLE_AVAILABILITY"]) if u["lang"] == "c++" else CLANG
    src = vars_path if u is vars_unit else t("@S/" + u["src"])
    r = subprocess.run(c + TGT + flags(u) + ["-c", src, "-o", o],
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT, universal_newlines=True)
    return u, r.returncode, r.stdout, o
bad, by = [], {vars_unit["archive"]: [io_obj]}
with concurrent.futures.ThreadPoolExecutor(a.jobs) as ex, open(log, "w") as lg:
    for n, (u, rc, msg, o) in enumerate(ex.map(one, spec["units"] + spec["extra"]), 1):
        if msg:
            lg.write("--- %s\n%s" % (u["src"], msg))
        if rc:
            bad.append(u["src"])
        by.setdefault(u.get("archive"), []).append(o)
if bad:
    print(open(log).read()[-12000:])
    sys.exit("%d files did not compile (first %s)" % (len(bad), bad[0]))
# FullDex's own: glibc's fopencookie with Apple's funopen (fd_apple.c), an archive of its own
fa = os.path.join(objd, "fd_apple.o")
# (Android's C library has fopencookie only from Android 9: there funopen too, as on Apple's systems)
run(cc + ["-O2", "-c", os.path.join(HERE, "fd_apple.c"), "-o", fa])
order = []
for name in spec["order"]:
    if name.startswith("GAME:"):
        order.append(name); continue
    run(AR + ["rcs", os.path.join(out, "lib", name)] + sorted(by.get(name, [])))
    order.append(name)
run(AR + ["rcs", os.path.join(out, "lib", "libfdapple.a"), fa])
order.append("libfdapple.a")
if IOS:
    # FullDex's save states for these games (fdx_ntr_state.c: the game's memory, heap, files and threads; ntr_ios.py's
    # FULLDEX_STATES hooks call it), an archive of its own; the builder lists the game's memory from the link map
    so = os.path.join(objd, "fdx_ntr_state.o")
    run(cc + ["-O2", "-c", os.path.join(HERE, "fdx_ntr_state.c"), "-o", so])
    run(AR + ["rcs", os.path.join(out, "lib", "libfdstate.a"), so])
    order.append("libfdstate.a")
open(os.path.join(out, "lib", "order.txt"), "w").write("\n".join(order) + "\n")
if IOS or ANDROID:
    # what the archives take from outside them (iOS, its libc++, FullDex's SDL2): names, for the PC's link stubs
    libs = [os.path.join(out, "lib", n) for n in order if not n.startswith("GAME:")] + [os.path.join(out, "lib", "libenet.a")]
    und, dfn = set(), set()
    for l in run(NM + ["-g"] + libs).split("\n"):
        f = l.split()
        if len(f) == 2 and f[0] == "U": und.add(f[1])
        elif len(f) == 3 and f[1] in "TDBSC": dfn.add(f[2])
    open(os.path.join(out, "lib", "undefined.txt"), "w").write("\n".join(sorted(und - dfn)) + "\n")
for u in spec["extra"]:
    if "crt0" in u["src"]:
        shutil.copyfile(os.path.join(objd, u["obj"]), os.path.join(out, "obj", "ntr_crt0.o"))
# headers at the paths the game's include flags name, as the Linux kit has them
for s in os.listdir(os.path.join(ntr, "S", "subprojects")):
    inc = os.path.join(ntr, "S", "subprojects", s, "include")
    if os.path.isdir(inc):
        shutil.copytree(inc, os.path.join(out, "inc", "subprojects", s, "include"))
for g in ("gen",):
    p = os.path.join(ntr, "S", "subprojects", "libntr", g)
    if os.path.isdir(p):
        shutil.copytree(p, os.path.join(out, "inc", "subprojects", "libntr", g), ignore=shutil.ignore_patterns("*.c", "*.cpp", "*.py"))
shutil.copytree(os.path.join(ntr, "B", "subprojects"), os.path.join(out, "inc", "build", "subprojects"))
lic = os.path.join(ntr, "S", "subprojects", "libntr", "LICENSE")
if os.path.exists(lic):
    shutil.copyfile(lic, os.path.join(out, "LICENSE-libntr.txt"))
print("kit for %s: %d archives, %d files" % (a.arch, len([o for o in order if not o.startswith("GAME:")]), len(spec["units"])))
