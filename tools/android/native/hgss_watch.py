#!/usr/bin/env python3
"""hgss_watch.py -- the function watch of the native HeartGold and SoulSilver for FullDex's layouts.

FullDex's emulated SoulSilver chooses each frame's layout from the game code that ran (main.cpp's pickScene: probes on
named functions, the applications' start, frame and end functions, and which overlays ran). The native game is
compiled from the decompilation instead, so this module puts the same questions to its source:

  a named function (tools/focus_symbols.txt)   "Task_StartMenu"   a line at the top of its body
  an application (gen/apps_table.cpp's names)  "app:Bag"          a line at the top of its init, exec and exit
                                               "app-main:Bag"     ... and of its exec alone
  an overlay (main.lsf's names)                "section:OVY_12"   every function of the overlay's files, by clang's
                                                                  -finstrument-function-entry-bare and a hook in
                                                                  the file (watch_flags)

Each sets g_fdWatchLast[its id] to g_fdWatchFrame, the frame number the view (ntr_view.cpp) counts. The names, in id
order, are g_fdWatchNames (fd_watch.c, written here); the applications with the overlay holding each one's code are
g_fdWatchApps. Used by hgss_build_android.py: patch(tree) before compiling, then watch_flags(tree, rel) per file.
"""
import os, re

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))
MARK = "/* FULLDEX_WATCH */"
STAMP = re.compile(r" \{ extern unsigned g_fdWatchLast\[\], g_fdWatchFrame; [^{}]*\} " + re.escape(MARK))

# The emulated build's names (an older decompilation) for functions the native tree names otherwise.
# (sub_0203D264 to sub_0203D304: the save chosen on the X menu, start_menu.c; ov27_0225C434: the YES / NO or list
# buttons on the touch screen for a question in the overworld; ov31_0225D7A0: the Poke Mart's list.)
ALIASES = {
    "sub_0203D264": ["Task_StartMenu_HandleSelection_Save", "Task_StartMenu_WaitSaveAppOpen",
                     "Task_StartMenu_WaitSaveAppClose"],
    "ov27_0225C434": ["TouchscreenChoiceMenu_Task"],
    "ov31_0225D7A0": ["TouchMartApp_RunTask"],
}
# Applications the native tree names otherwise (the Pokeathlon's records overlay, 99: the one of its four that the
# older decompilation had not named).
APP_NAMES = {"PokeathlonTrophies": "PokeathlonUnkApp"}


def lsf_sections(tree):
    """main.lsf: per object (src/field/fieldmap.o), its section (field, OVY_12, ...; main for the static binary)"""
    out, section = {}, None
    for line in open(os.path.join(tree, "main.lsf"), encoding="utf-8"):
        m = re.match(r"^(Static|Overlay|Autoload)\s+(\w+)", line)
        if m:
            section = m.group(2)
            continue
        m = re.match(r"^\s*Object\s+(\S+)\.o\s*$", line)
        if m and section:
            out[m.group(1)] = section
    return out


def section_of(tree, rel, sections=None):
    sections = sections if sections is not None else lsf_sections(tree)
    return sections.get(os.path.splitext(rel)[0])


def c_files(tree, top="src"):
    for root, _, files in os.walk(os.path.join(tree, top)):
        for f in files:
            if f.endswith(".c"):
                yield os.path.relpath(os.path.join(root, f), tree)


def templates(tree):
    """the applications: name -> [(init, exec, exit, file)] from their OverlayManagerTemplates (tools/apps.py's
    names: the template's name without g/s and OverlayTemplate/Application/App)"""
    apps = {}
    # (gensrc/asm_data: the templates still in the decompilation's assembly, as C: pcm_OverlayManagerTemplate_0, the
    # functions as (const void *)&pcref_NAME.)
    pat = re.compile(r"OverlayManagerTemplate(?:_\d+)?\s+[gs](?:OverlayTemplate|Application|App)_(\w+?)\s*=\s*\{(.*?)\};", re.S)
    for rel in list(c_files(tree)) + list(c_files(tree, "gensrc")):
        text = open(os.path.join(tree, rel), encoding="utf-8", errors="replace").read()
        for m in pat.finditer(text):
            name, body = m.group(1), re.sub(r"/\*.*?\*/|//[^\n]*", "", m.group(2), flags=re.S)
            fields = {}
            parts = [p.strip() for p in body.split(",") if p.strip()]
            if any(p.startswith(".") for p in parts):
                for p in parts:
                    k, _, v = p.partition("=")
                    fields[k.strip().lstrip(".")] = v.strip()
            else:
                for k, v in zip(("init", "exec", "exit"), parts):
                    fields[k] = v
            for k, v in fields.items():
                fields[k] = re.sub(r"^\(const void \*\)\s*&\s*(?:pcref_)?", "", v)
            fns = tuple(fields.get(k) if fields.get(k) not in (None, "NULL", "0") else None for k in ("init", "exec", "exit"))
            apps.setdefault(APP_NAMES.get(name, name), []).append(fns + (rel,))
    return apps


def focus_names():
    names = []
    for line in open(os.path.join(REPO, "tools", "focus_symbols.txt"), encoding="utf-8"):
        line = line.strip()
        if line and not line.startswith("#"):
            names.append(line)
    # (Not in focus_symbols.txt, read by main.cpp by name: HeartGold's falling leaves.)
    if "Task_LeavesEffect" not in names:
        names.append("Task_LeavesEffect")
    return names


def find_definitions(tree, wanted):
    """name -> (file, offset just after the body's opening brace), for the functions defined in the tree"""
    found = {}
    names = "|".join(re.escape(n) for n in sorted(wanted, key=len, reverse=True))
    pat = re.compile(r"^(?!extern\b)[A-Za-z_][\w \t\*]*?\b(" + names + r")\s*\(([^;{}]*?)\)\s*\{", re.M)
    for rel in c_files(tree):
        with open(os.path.join(tree, rel), encoding="utf-8", errors="replace", newline="") as f:
            text = f.read()
        for m in pat.finditer(text):
            if m.group(1) not in found:
                found[m.group(1)] = (rel, m.end())
    return found


def patch(tree, out_c):
    """put the watch's lines into the tree's functions and write fd_watch.c (the names, the applications); returns
    the names in id order"""
    sections = lsf_sections(tree)
    ids, names = {}, []

    def idof(name):
        if name not in ids:
            ids[name] = len(names)
            names.append(name)
        return ids[name]

    hits = {}  # function -> [ids]
    for name in focus_names():
        for fn in ALIASES.get(name, [name]):
            hits.setdefault(fn, []).append(idof(name))
    app_rows = []
    for app, rows in sorted(templates(tree).items()):
        any_id, main_id = idof("app:" + app), idof("app-main:" + app)
        section = None
        for init, exec_, exit_, rel in rows:
            for fn in (init, exec_, exit_):
                if fn and re.match(r"^\w+$", fn):
                    hits.setdefault(fn, []).append(any_id)
            if exec_ and re.match(r"^\w+$", exec_):
                hits.setdefault(exec_, []).append(main_id)
        app_rows.append([app, None, rows])
    for s in sorted(set(sections.values())):
        if s != "main":
            idof("section:" + s)

    found = find_definitions(tree, hits)
    by_file = {}
    for fn, (rel, at) in found.items():
        by_file.setdefault(rel, []).append((at, fn))
    for rel, spots in by_file.items():
        p = os.path.join(tree, rel)
        text = open(p, encoding="utf-8", errors="replace", newline="").read()
        if MARK in text:
            continue
        for at, fn in sorted(spots, reverse=True):
            line = " { extern unsigned g_fdWatchLast[], g_fdWatchFrame; %s } %s" % (
                " ".join("g_fdWatchLast[%d] = g_fdWatchFrame;" % i for i in sorted(set(hits[fn]))), MARK)
            text = text[:at] + line + text[at:]
        open(p, "w", encoding="utf-8", newline="").write(text)
    # The overlay holding each application's code: where its exec function is defined.
    for row in app_rows:
        for init, exec_, exit_, rel in row[2]:
            if exec_ in found:
                row[1] = section_of(tree, found[exec_][0], sections)
                break
        row[1] = row[1] or "main"
    missing = sorted(n for n in hits if n not in found)

    with open(out_c, "w", encoding="utf-8", newline="\n") as f:
        f.write("/* fd_watch.c -- written by tools/android/native/hgss_watch.py: FullDex's function watch (see there). */\n")
        f.write("unsigned g_fdWatchFrame = 1;\nunsigned g_fdWatchLast[%d];\n" % max(1, len(names)))
        f.write("const unsigned g_fdWatchCount = %d;\n" % len(names))
        f.write("const char *const g_fdWatchNames[] = {\n%s\n    0\n};\n" % "\n".join('    "%s",' % n for n in names))
        f.write("const char *const g_fdWatchApps[] = {\n%s\n    0\n};\n" % "\n".join(
            '    "%s", "%s",' % (a, s) for a, s, _ in app_rows))
        f.write("const unsigned g_fdWatchAppCount = %d;\n" % len(app_rows))
        f.write("/* not found in this tree: %s */\n" % " ".join(missing))
    return names, sections, missing


HOOK_H = """/* fd_watch_hook.h -- hgss_watch.py: every function of this file marks its overlay (FD_WATCH_SECTION) as run in
   this frame, called by clang's -finstrument-function-entry-bare. */
extern unsigned g_fdWatchLast[], g_fdWatchFrame;
__attribute__((no_instrument_function, used)) static void __cyg_profile_func_enter_bare(void)
{
    g_fdWatchLast[FD_WATCH_SECTION] = g_fdWatchFrame;
}
"""


def watch_flags(work, names, sections, rel):
    """the compiler's flags for one of the tree's files: its overlay's hook, if it is in one"""
    s = sections.get(os.path.splitext(rel)[0])
    if not s or s == "main":
        return []
    try:
        sid = names.index("section:" + s)
    except ValueError:
        return []
    hook = os.path.join(work, "fd_watch_hook.h")
    if not os.path.exists(hook) or open(hook).read() != HOOK_H:
        open(hook, "w").write(HOOK_H)
    return ["-finstrument-function-entry-bare", "-DFD_WATCH_SECTION=%d" % sid, "-include", hook]


def patch_playback(tree, out_c, platinum=False):
    """Stamp game steps independently of displayed pictures for Android Smart Fast."""
    # FieldInput_Update runs only when the player can move. Text and command
    # prompts take precedence if they run during the same game step.
    probes = {"FieldInput_Update": 1, "Battle_Main" if platinum else "Battle_BattleMain": 1,
              "BattleSystem_MenuInput" if platinum else "BattleInput_CheckTouch": 2,
              "SysTask_RunTextPrinter" if platinum else "RunTextPrinter": 2,
              "StartMenu_Main" if platinum else "Task_StartMenu": 2}
    found = find_definitions(tree, probes)
    missing = probes.keys() - found.keys()
    if missing:
        raise SystemExit("Smart Fast probes missing: " + ", ".join(sorted(missing)))
    with open(out_c, "a", encoding="utf-8") as f:
        f.write("unsigned g_fdPlaybackEvents;\n")
    for name, (rel, at) in sorted(found.items(), key=lambda pair: -pair[1][1]):
        path = os.path.join(tree, rel)
        with open(path, encoding="utf-8", newline="") as f:
            text = f.read()
        line = " { extern unsigned g_fdPlaybackEvents; g_fdPlaybackEvents |= %d; }" % probes[name]
        # plat_watch may have put its own stamp back ahead of this one.
        watch = STAMP.match(text, at)
        if text.startswith(line, watch.end() if watch else at):
            continue
        with open(path, "w", encoding="utf-8", newline="") as f:
            f.write(text[:at] + line + text[at:])
