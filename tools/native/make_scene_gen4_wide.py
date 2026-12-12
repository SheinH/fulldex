#!/usr/bin/env python3
"""tools/native/make_scene_gen4_wide.py -- frontend/scene_gen4_wide.h from main.cpp.

The native HeartGold and SoulSilver (Put On My Phone's Android game, tools/android/native/ntr_view.cpp) choose each
frame's layout with the same code as main.cpp's pickScene, which picks SoulSilver's and HeartGold's layouts from the
game functions, applications and overlays that ran. That code reads a lot of main.cpp's own state, so this tool writes
it out as a header of its own, as make_scene_gen5.py does for Black and White:

  Gen4Focus        main.cpp's AutoFocus (which screen an application is played on)
  Gen4ScenePicker  pickScene and the battle helpers it calls (gen4BattleInput, gen4BattleIdleBlind,
                   gen4BattleBlind), the state main.cpp keeps for them as members, and main.cpp's probes,
                   applications and overlays answered from a FuncWatch the native game fills.

The parts of main.cpp's frame loop around pickScene (what runs before it, the application's layout held while it
fades, the X menu's strip, a new layout asked for a few frames in a row) are kept by hand in this file's template
(Gen4ScenePicker::Before and After), copied from main.cpp's merged-view path for SoulSilver and HeartGold. Run it again
whenever pickScene changes:

    python3 tools/native/make_scene_gen4_wide.py [frontend/main.cpp] [frontend/scene_gen4_wide.h]

--check: exit 1 if the header is not what main.cpp gives now (for the tests).
"""
import os, re, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
args = [a for a in sys.argv[1:] if not a.startswith("--")]
SRC = args[0] if args else os.path.join(ROOT, "frontend", "main.cpp")
DST = args[1] if len(args) > 1 else os.path.join(ROOT, "frontend", "scene_gen4_wide.h")
L = open(SRC, encoding="utf-8").read().split("\n")


def find(pattern, start=0):
    for i in range(start, len(L)):
        if re.match(pattern, L[i]):
            return i
    sys.exit("make_scene_gen4: no line like %r in %s" % (pattern, SRC))


def block_end(start, close):
    """the line after start that is exactly `close` (the block's own closing line)"""
    for i in range(start + 1, len(L)):
        if L[i] == close:
            return i
    sys.exit("make_scene_gen4: no end for the block at line %d" % (start + 1))


def lambda_body(header):
    s = find(r"^    auto " + header)
    e = block_end(s, "    };")
    return L[s + 1:e]


# main.cpp's names for its own state, and what they are here
SUBS = [
    (r"\bg_dexCover\b", "dexCover"),
    (r"\bg_dexCoverKept\b", "dexCoverKept"),
    (r"\bg_dexPages\b", "dexPages"),
    (r"\bg_dexPagesKept\b", "dexPagesKept"),
    (r"\bg_dexPaper\b", "dexPaper"),
    (r"\bg_dexRuling\b", "dexRuling"),
    (r"\bg_dexShown\b", "dexShown"),
    (r"\bfocus\.manualFlip\b", "focus.manualFlip"),
    (r"\bAutoFocus::Blank\b", "ScreenBlank"),
    (r"\bnds->GPU\.GPU2D_A\b", "engineA"),
    (r"\bnds->GPU\.GPU2D_B\b", "engineB"),
    # (a member function, not a lambda, here)
    (r", probeActive\)", ", [&](int p) { return probeActive(p); })"),
]


def sub(lines):
    out = []
    for l in lines:
        for a, b in SUBS:
            l = re.sub(a, b, l)
        out.append(l)
    left = [l for l in out if re.search(r"\bnds\b|\bg_[A-Za-z]|\bcfg\.|\bopt\.", l) and not l.lstrip().startswith("//")]
    if left:
        sys.exit("make_scene_gen4: main.cpp state not handed to the picker:\n  " + "\n  ".join(x.strip() for x in left))
    return out


# AutoFocus (file scope in main.cpp): the applications by their names in the native game's watch
s = find(r"^struct AutoFocus$")
e = block_end(s, "};")
focus = L[s:e + 1]
FOCUS_SUBS = [
    (r"^struct AutoFocus$", "struct Gen4Focus"),
    (r"\bconst RcApp\*", "const Gen4App*"),
    (r"\brc_num_apps\b", "Gen4Apps().size()"),
    (r"\brc_apps\b", "Gen4Apps()"),
    (r"rc_ran_recently\(app->section, app->execAddr, 6\)", "Gen4AppMainRan(*app, 6)"),
    (r"\bu32\b", "uint32_t"),
]
out_focus = []
for l in focus:
    for a, b in FOCUS_SUBS:
        l = re.sub(a, b, l)
    out_focus.append(l)
if any(re.search(r"\brc_", l) for l in out_focus):
    sys.exit("make_scene_gen4: AutoFocus uses more of the recompiler than this tool knows")

battle_input = sub(lambda_body(r"gen4BattleInput = \[&\]\(float viewWidth, const ScreenImage\* screens\) \{$"))
idle_blind = sub(lambda_body(r"gen4BattleIdleBlind = \[&\]\(const ScreenImage\* screens\) -> bool \{$"))
blind = sub(lambda_body(r"gen4BattleBlind = \[&\]\(float viewWidth, const ScreenImage\* screens, Scene& out\) -> bool \{$"))
pick = sub(lambda_body(r"pickScene = \[&\]\(bool cursorInUse, float viewWidth, const ScreenImage\* screens\) \{$"))


def indent(lines):
    return "\n".join(lines)


TEMPLATE = open(os.path.join(HERE, "scene_gen4_template.h"), encoding="utf-8").read()
text = (TEMPLATE.replace("@FOCUS@", indent(out_focus))
        .replace("@BATTLE_INPUT@", indent(battle_input))
        .replace("@IDLE_BLIND@", indent(idle_blind))
        .replace("@BLIND@", indent(blind))
        .replace("@PICK@", indent(pick)))

if "--check" in sys.argv:
    old = open(DST, encoding="utf-8").read() if os.path.exists(DST) else ""
    sys.exit(0 if old == text else 1)
open(DST, "w", encoding="utf-8", newline="\n").write(text)
print("wrote %s (%d lines)" % (DST, text.count("\n")))
