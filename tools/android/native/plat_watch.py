#!/usr/bin/env python3
"""plat_watch.py -- the function watch of the native Platinum (and its hacks, such as Renegade Platinum) for
FullDex's layouts.

FullDex's emulated Platinum chooses each frame's layout from the game functions that ran (main.cpp's pickSceneBw2
with frontend/platinum.h's PtFuncs, which names the functions it watches in PtFuncs::Init). The native game is
compiled from the pokeplatinum decompilation, so this module puts a line at the top of each of those functions in the
tree: it sets g_fdWatchLast[its id] to g_fdWatchFrame, the frame number the view (ntr_view.cpp) counts.

The names come from frontend/platinum.h itself (every string PtFuncs::Init looks up), so the watch follows that file;
a few more are the ones the view looks up beside them (VIEW_NAMES, as upstream's eidos view does for Black and White).
fd_watch.c, written here, has the names in id order (g_fdWatchNames), no applications (g_fdWatchApps is empty: the
Platinum layouts go by functions alone) and g_fdWatchGame = "platinum", which tells the view to use the Platinum
picker (frontend/scene_gen5.h) instead of SoulSilver's.

Used by plat_build_android.py: patch(tree, out_c) after the hack's changes and before compiling. Unlike the HeartGold
watch there are no overlay hooks: the Platinum layouts do not ask which overlays ran.
"""
import os, re

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))
import sys
sys.path.insert(0, HERE)
import hgss_watch
from hgss_watch import MARK, STAMP, find_definitions

# The functions the view looks up beside PtFuncs's (fdx_view.cpp's lists in upstream's eidos: the touch-only and
# large-touch applications, the contest's dress-up).
VIEW_NAMES = ["VisualCompetition_Main", "PoffinBerrySelection_RunPoffinCookingApp", "Mining_GameTask",
              "CapsuleMenu_Main", "SignatureApp_Main", "TrainerCard_Main"]


def platinum_names(platinum_h=None):
    """every function name frontend/platinum.h's PtFuncs::Init looks up, in its order"""
    p = platinum_h or os.path.join(REPO, "frontend", "platinum.h")
    text = open(p, encoding="utf-8").read()
    m = re.search(r"\bvoid Init\(const std::string& romPath, const FuncWatch& fw, std::vector<std::string>& names\)\s*\{",
                  text)
    if not m:
        raise SystemExit("plat_watch: no PtFuncs::Init in %s" % p)
    # the body: up to the brace that closes it
    depth, i = 1, m.end()
    while depth and i < len(text):
        depth += {"{": 1, "}": -1}.get(text[i], 0)
        i += 1
    body = re.sub(r"//[^\n]*", "", text[m.end():i])
    names = []
    for s in re.findall(r'"([A-Za-z_]\w*)"', body):
        if s in ("CPUE", "ADAE", "APAE"):
            continue
        if s not in names:
            names.append(s)
    return names


def names_all():
    names = platinum_names()
    for n in VIEW_NAMES:
        if n not in names:
            names.append(n)
    return names


def find_in_text(text, wanted):
    """(offset just after the body's opening brace, name) for these functions defined in this file's text"""
    names = "|".join(re.escape(n) for n in sorted(wanted, key=len, reverse=True))
    pat = re.compile(r"^(?!extern\b)[A-Za-z_][\w \t\*]*?\b(" + names + r")\s*\(([^;{}]*?)\)\s*\{", re.M)
    out, seen = [], set()
    for m in pat.finditer(text):
        if m.group(1) not in seen:
            seen.add(m.group(1))
            out.append((m.end(), m.group(1)))
    return out


def patch(tree, out_c):
    """put the watch's lines into the tree's functions and write fd_watch.c; returns (names, missing)"""
    names = names_all()
    ids = {n: i for i, n in enumerate(names)}
    found = find_definitions(tree, names)
    by_file = {}
    for fn, (rel, at) in found.items():
        by_file.setdefault(rel, []).append((at, fn))
    for rel, spots in by_file.items():
        p = os.path.join(tree, rel)
        before = open(p, encoding="utf-8", errors="replace", newline="").read()
        # (a tree stamped before, perhaps with other ids: its lines taken out and put in again; the file written only
        # when that changes it, so its object is not compiled again for nothing)
        text = STAMP.sub("", before)
        for at, fn in sorted(find_in_text(text, [f for _, f in spots]), reverse=True):
            line = " { extern unsigned g_fdWatchLast[], g_fdWatchFrame; g_fdWatchLast[%d] = g_fdWatchFrame; } %s" % (
                ids[fn], MARK)
            text = text[:at] + line + text[at:]
        if text != before:
            open(p, "w", encoding="utf-8", newline="").write(text)
    missing = [n for n in names if n not in found]
    with open(out_c, "w", encoding="utf-8", newline="\n") as f:
        f.write("/* fd_watch.c -- written by tools/android/native/plat_watch.py: FullDex's function watch for Platinum. */\n")
        f.write("unsigned g_fdWatchFrame = 1;\nunsigned g_fdWatchLast[%d];\n" % max(1, len(names)))
        f.write("const unsigned g_fdWatchCount = %d;\n" % len(names))
        f.write("const char *const g_fdWatchNames[] = {\n%s\n    0\n};\n" % "\n".join('    "%s",' % n for n in names))
        f.write("const char *const g_fdWatchApps[] = { 0, 0 };\n")
        f.write("const unsigned g_fdWatchAppCount = 0;\n")
        f.write('const char g_fdWatchGame[] = "platinum";\n')
        f.write("/* not found in this tree: %s */\n" % " ".join(missing))
    return names, missing


def key():
    """what the watch puts in the tree, for the object cache's key"""
    return "\0".join(names_all()) + MARK


if __name__ == "__main__":
    # plat_watch.py TREE OUT_C: patch a tree by hand (the build does it itself)
    if len(sys.argv) == 2 and sys.argv[1] == "--names":
        print("\n".join(names_all()))
    else:
        n, miss = patch(sys.argv[1], sys.argv[2])
        print("function watch: %d entries%s" % (len(n), (", not in this tree: " + " ".join(miss)) if miss else ""))
