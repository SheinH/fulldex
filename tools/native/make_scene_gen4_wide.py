#!/usr/bin/env python3
"""Generate the Android wide view's Gen4ScenePicker from main.cpp.

The template supplies the native probes and the frame loop around pickScene.
"""
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
SRC = HERE.parents[1] / "frontend/main.cpp"
source = SRC.read_text(encoding="utf-8").splitlines()


def block(header, close):
    """Match the exact signature and the closing line at its original indentation."""
    try:
        start = source.index(header)
        end = source.index(close, start + 1)
    except ValueError:
        sys.exit(f"{SRC}: cannot extract {header.strip()}")
    return source[start:end + 1]


def rewrite(lines, substitutions):
    text = "\n".join(lines)
    for pattern, replacement in substitutions:
        text = re.sub(pattern, replacement, text, flags=re.M)
    return text


# main.cpp's names for its own state, and what they are here
SUBS = [
    (r"\bg_dexCover\b", "dexCover"),
    (r"\bg_dexCoverKept\b", "dexCoverKept"),
    (r"\bg_dexPages\b", "dexPages"),
    (r"\bg_dexPagesKept\b", "dexPagesKept"),
    (r"\bg_dexPaper\b", "dexPaper"),
    (r"\bg_dexRuling\b", "dexRuling"),
    (r"\bg_dexShown\b", "dexShown"),
    (r"\bAutoFocus::Blank\b", "ScreenBlank"),
    (r"\bnds->GPU\.GPU2D_A\b", "engineA"),
    (r"\bnds->GPU\.GPU2D_B\b", "engineB"),
    # (a member function, not a lambda, here)
    (r", probeActive\)", ", [&](int p) { return probeActive(p); })"),
]


def lambda_body(signature):
    lines = block("    auto " + signature + " {", "    };")
    body = rewrite(lines[1:-1], SUBS)
    for line in body.splitlines():
        if not line.lstrip().startswith("//") and re.search(r"\bnds\b|\bg_[A-Za-z]|\bcfg\.|\bopt\.", line):
            sys.exit(f"{SRC}: unhandled picker state in {line.strip()}")
    return body


FOCUS_SUBS = [
    (r"^struct AutoFocus$", "struct Gen4Focus"),
    (r"\bconst RcApp\*", "const Gen4App*"),
    (r"\brc_num_apps\b", "Gen4Apps().size()"),
    (r"\brc_apps\b", "Gen4Apps()"),
    (r"rc_ran_recently\(app->section, app->execAddr, 6\)", "Gen4AppMainRan(*app, 6)"),
    (r"\bu32\b", "uint32_t"),
]
focus = rewrite(block("struct AutoFocus", "};"), FOCUS_SUBS)
if re.search(r"\brc_", focus):
    sys.exit(f"{SRC}: AutoFocus still refers to the recompiler")

text = (HERE / "scene_gen4_template.h").read_text(encoding="utf-8").replace("@FOCUS@", focus)
for tag, signature in {
    "BATTLE_INPUT": "gen4BattleInput = [&](float viewWidth, const ScreenImage* screens)",
    "IDLE_BLIND": "gen4BattleIdleBlind = [&](const ScreenImage* screens) -> bool",
    "BLIND": "gen4BattleBlind = [&](float viewWidth, const ScreenImage* screens, Scene& out) -> bool",
    "PICK": "pickScene = [&](bool cursorInUse, float viewWidth, const ScreenImage* screens)",
}.items():
    text = text.replace(f"@{tag}@", lambda_body(signature))
Path(sys.argv[1]).write_text(text, encoding="utf-8")
