"""Stamp native Gen 4 functions for layout selection and Smart Fast.

Each watched function records the current frame in g_fdWatchLast. HeartGold
and SoulSilver also track application callbacks and overlay entry points.
"""
import os
import re
from pathlib import Path

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))
MARK = "/* FULLDEX_WATCH */"
STAMP = re.compile(r" \{ extern unsigned g_fdWatchLast\[\], g_fdWatchFrame; [^{}]*\} " + re.escape(MARK))

PLAYBACK_STAMP = re.compile(r" \{ extern unsigned g_fdPlaybackEvents; g_fdPlaybackEvents \|= \d+; \}")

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


def platinum_names():
    """Use the same function names as PtFuncs::Init and the native view."""
    p = Path(REPO) / "frontend/platinum.h"
    text = p.read_text(encoding="utf-8")
    m = re.search(r"\bvoid Init\(const std::string& romPath, const FuncWatch& fw, std::vector<std::string>& names\)\s*\{",
                  text)
    if not m:
        raise SystemExit("gen4_watch: no PtFuncs::Init in %s" % p)
    # the body: up to the brace that closes it
    depth, i = 1, m.end()
    while depth and i < len(text):
        depth += {"{": 1, "}": -1}.get(text[i], 0)
        i += 1
    body = re.sub(r"//[^\n]*", "", text[m.end():i])
    names = [name for name in re.findall(r'"([A-Za-z_]\w*)"', body) if name not in ("CPUE", "ADAE", "APAE")]
    names.extend(["VisualCompetition_Main", "PoffinBerrySelection_RunPoffinCookingApp", "Mining_GameTask",
                  "CapsuleMenu_Main", "SignatureApp_Main", "TrainerCard_Main"])
    return list(dict.fromkeys(names))


def instrument(tree, hits, platinum):
    """Refresh both stamps together so a rebuild never stacks probes or keeps stale IDs."""
    # FieldInput_Update runs only when the player can move. Text and command
    # prompts take precedence if they run during the same game step.
    probes = {"FieldInput_Update": 1, "Battle_Main" if platinum else "Battle_BattleMain": 1,
              "BattleSystem_MenuInput" if platinum else "BattleInput_CheckTouch": 2,
              "SysTask_RunTextPrinter" if platinum else "RunTextPrinter": 2,
              "StartMenu_Main" if platinum else "Task_StartMenu": 2}
    found = {}
    wanted = hits.keys() | probes.keys()
    names = "|".join(re.escape(n) for n in sorted(wanted, key=len, reverse=True))
    pat = re.compile(r"^(?!extern\b)[A-Za-z_][\w \t\*]*?\b(" + names + r")\s*\(([^;{}]*?)\)\s*\{", re.M)
    for rel in c_files(tree):
        path = Path(tree) / rel
        with path.open(encoding="utf-8", errors="surrogateescape", newline="") as f:
            before = f.read()
        text = PLAYBACK_STAMP.sub("", STAMP.sub("", before))
        spots = []
        for m in pat.finditer(text):
            fn = m.group(1)
            if fn in found:
                continue
            found[fn] = rel
            line = ""
            if fn in probes:
                line = " { extern unsigned g_fdPlaybackEvents; g_fdPlaybackEvents |= %d; }" % probes[fn]
            if fn in hits:
                writes = " ".join("g_fdWatchLast[%d] = g_fdWatchFrame;" % i for i in sorted(set(hits[fn])))
                line += " { extern unsigned g_fdWatchLast[], g_fdWatchFrame; %s } %s" % (writes, MARK)
            spots.append((m.end(), line))
        for at, line in reversed(spots):
            text = text[:at] + line + text[at:]
        if text != before:
            with path.open("w", encoding="utf-8", errors="surrogateescape", newline="") as f:
                f.write(text)
    missing = probes.keys() - found.keys()
    if missing:
        raise SystemExit("Smart Fast probes missing: " + ", ".join(sorted(missing)))
    return found


def patch(tree, out_c, platinum=False):
    sections = {} if platinum else lsf_sections(tree)
    apps = {} if platinum else templates(tree)
    ids, names = {}, []

    def idof(name):
        if name not in ids:
            ids[name] = len(names)
            names.append(name)
        return ids[name]

    hits = {}  # function -> [ids]
    aliases = {} if platinum else ALIASES
    for name in (platinum_names() if platinum else focus_names()):
        for fn in aliases.get(name, [name]):
            hits.setdefault(fn, []).append(idof(name))
    app_rows = []
    for app, rows in sorted(apps.items()):
        any_id, main_id = idof("app:" + app), idof("app-main:" + app)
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

    found = instrument(tree, hits, platinum)
    # The overlay holding each application's code: where its exec function is defined.
    for row in app_rows:
        for init, exec_, exit_, rel in row[2]:
            if exec_ in found:
                row[1] = sections.get(os.path.splitext(found[exec_])[0])
                break
        row[1] = row[1] or "main"
    missing = sorted(n for n in hits if n not in found)

    with open(out_c, "w", encoding="utf-8", newline="\n") as f:
        f.write("/* fd_watch.c -- written by tools/android/native/gen4_watch.py: FullDex's function watch (see there). */\n")
        f.write("unsigned g_fdWatchFrame = 1;\nunsigned g_fdWatchLast[%d];\n" % max(1, len(names)))
        f.write("const unsigned g_fdWatchCount = %d;\n" % len(names))
        f.write("const char *const g_fdWatchNames[] = {\n%s\n    0\n};\n" % "\n".join('    "%s",' % n for n in names))
        f.write("const char *const g_fdWatchApps[] = {\n%s\n    0\n};\n" % "\n".join(
            '    "%s", "%s",' % (a, s) for a, s, _ in app_rows))
        f.write("const unsigned g_fdWatchAppCount = %d;\n" % len(app_rows))
        f.write("/* not found in this tree: %s */\n" % " ".join(missing))
        f.write("unsigned g_fdPlaybackEvents;\n")
        if platinum:
            f.write('const char g_fdWatchGame[] = "platinum";\n')
    print("function watch: %d entries%s" % (len(names), (", not in this tree: " + " ".join(missing)) if missing else ""),
          flush=True)
    if not platinum:
        hook = Path(out_c).with_name("fd_watch_hook.h")
        if not hook.exists() or hook.read_text() != HOOK_H:
            hook.write_text(HOOK_H)
    return names, sections


HOOK_H = """/* fd_watch_hook.h -- gen4_watch.py: every function of this file marks its overlay (FD_WATCH_SECTION) as run in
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
    return ["-finstrument-function-entry-bare", "-DFD_WATCH_SECTION=%d" % sid, "-include", hook]
