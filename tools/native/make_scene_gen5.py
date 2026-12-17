#!/usr/bin/env python3
"""tools/native/make_scene_gen5.py -- frontend/scene_gen5.h from main.cpp.

The native Black and White (eidos's host/fdx_view.cpp) chooses each frame's layout with the same code as main.cpp's
pickSceneBw2, which picks the layouts of Black 2, White 2, Black, White and Platinum from the game functions that
ran. That code reads a lot of main.cpp's own state, so this tool writes it out as a header of its own: Gen5Funcs
(main.cpp's Bw2Funcs and their lookup by name) and Gen5ScenePicker (pickSceneBw2, its state as members, what only
melonDS knows handed in), plus the two Pokedex helpers it calls. Run it again whenever pickSceneBw2 changes:

    python3 tools/native/make_scene_gen5.py [frontend/main.cpp] [frontend/scene_gen5.h]

--check: exit 1 if the header is not what main.cpp gives now (for the tests).
"""
import os, re, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
args = [a for a in sys.argv[1:] if not a.startswith("--")]
SRC = args[0] if args else os.path.join(ROOT, "frontend", "main.cpp")
DST = args[1] if len(args) > 1 else os.path.join(ROOT, "frontend", "scene_gen5.h")
L = open(SRC, encoding="utf-8").read().split("\n")


def find(pattern, start=0):
    for i in range(start, len(L)):
        if re.match(pattern, L[i]):
            return i
    sys.exit("make_scene_gen5: no line like %r in %s" % (pattern, SRC))


def block_end(start, close):
    """the line after start that is exactly `close` (the block's own closing line)"""
    for i in range(start + 1, len(L)):
        if L[i] == close:
            return i
    sys.exit("make_scene_gen5: no end for the block at line %d" % (start + 1))


# Bw2Funcs: the struct's fields
s = find(r"^    struct Bw2Funcs$")
e = block_end(s, "    } bw2;")
fields = [l[4:] for l in L[s + 2:e]]

# their lookup: from bw2Find up to Boundless Black 2's own (left out: the native build plays no ROM hacks)
s = find(r"^        auto bw2Find = \[&\]\(const char\* name\) \{$")
e = find(r"^        if \(boundlessPresentation\)$", s)
lookup = [l[4:] for l in L[s:e]]

# the Pokedex helpers pickSceneBw2 calls (file scope in main.cpp)
s = find(r"^// Black 2 and White 2's Pokedex list in a wide view")
e = find(r"^// Defined in the 2D renderer", s)
helpers = [re.sub(r"^static void ", "inline void ", l) for l in L[s:e]]

# pickSceneBw2's body
s = find(r"^    auto pickSceneBw2 = \[&\]\(float viewWidth, const ScreenImage\* screens\) \{$")
e = block_end(s, "    };")
body = L[s + 1:e]
SUBS = [
    (r"\bg_ptDexBtns\b", "ptDexBtns"),
    (r"\bfocus\.manualFlip\b", "manualFlip"),
    (r"\bfocus\.wantBottom\b", "wantBottom"),
    (r"\bcfg\.battleButtons\b", "battleButtons"),
    (r"\bg_contestDressFunc\b", "contestDressFunc"),
    (r"\bg_musicalDressFunc\b", "musicalDressFunc"),
    (r"\bAutoFocus::Blank\b", "ScreenBlank"),
    (r"\(nds->PowerControl9 & \(1 << 15\)\)", "topOnEngineA"),
]
out_body = []
for l in body:
    for a, b in SUBS:
        l = re.sub(a, b, l)
    out_body.append(l)
left = [l for l in out_body if re.search(r"\bnds\b|\bg_[A-Za-z]|\bcfg\.|\bfocus\.", l) and not l.lstrip().startswith("//")]
if left:
    sys.exit("make_scene_gen5: main.cpp state not handed to the picker:\n  " + "\n  ".join(x.strip() for x in left))

text = """// frontend/scene_gen5.h -- written by tools/native/make_scene_gen5.py from main.cpp: do not edit, run it again.
//
// The layouts of Black 2, White 2, Black, White and Platinum chosen from the game functions that ran, as main.cpp's
// pickSceneBw2 chooses them, for a program with no melonDS (eidos's native Black and White, host/fdx_view.cpp).
// Gen5Funcs are main.cpp's Bw2Funcs with their lookup by name; Gen5ScenePicker is pickSceneBw2, the state it keeps
// in main.cpp as its members, and what only the emulator knows handed in (the top screen's fade, the weather's
// particles, Gen 4's battle input). Boundless Black 2's own layouts stay off: the native build plays no ROM hacks.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

#include "funcwatch.h"
#include "merged.h"
#include "gen5strip.h"
#include "bw1.h"
#include "platinum.h"
#include "ds_hack_profiles.h"
#include "regional_profiles.h"
#include "gamecode.h"
#include "scene_settle.h"

struct Gen5Funcs
{
%s

    // (main.cpp's lookup: the names it finds are added to names, the functions to watch.)
    void Find(FuncWatch& funcWatch, std::vector<std::string>& bw2Names)
    {
        Gen5Funcs& bw2 = *this;
%s
    }
};

%s

struct Gen5ScenePicker
{
    FuncWatch& funcWatch;
    PtFuncs& pt;
    Gen5Funcs& bw2;
    Bw1Layouts& bw1;
    int& battleButtons;
    bool& manualFlip;
    bool& wantBottom;
    bool& cgearHidden;
    bool& touchLargeNow;
    uint32_t& frame;
    uint32_t& battleStripUntil;
    const std::string& gameCode;
    bool& ptDexBtns;
    int& contestDressFunc;
    int& musicalDressFunc;
    std::function<bool()> topScreenFaded;
    std::function<bool()> weatherParticles;
    std::function<Scene(float, const ScreenImage*)> gen4BattleInput;

    // pickSceneBw2's own state in main.cpp
    Scene lastKnownBw2;
    uint32_t lastKnownBw2Frame = 0;
    Element bw2BoxesTop = {};
    std::vector<Element> bw2Boxes;
    uint32_t bw2BoxesFrame = 0;
    uint32_t lastBw2SpecialFrame = 0;
    int bw2ChoiceMissing = 0;
    uint32_t bw2LinesFrame = 0;
    Gen5Strip::Black2MegaNav bw2MegaNav;
    // (Platinum's Underground swaps the screens: the top one shown by engine B.)
    bool topOnEngineA = true;
    // (Boundless Black 2: none here.)
    bool boundlessPresentation = false;
    std::vector<int> boundlessDex, boundlessWarp, boundlessCinema;
    bool boundlessWatched(const std::vector<int>&, unsigned) const { return false; }

    Scene Pick(float viewWidth, const ScreenImage* screens)
    {
%s
    }
};
""" % ("\n".join(fields), "\n".join("    " + l if l else l for l in lookup), "\n".join(helpers),
       "\n".join(out_body))

if "--check" in sys.argv:
    old = open(DST, encoding="utf-8").read() if os.path.exists(DST) else ""
    sys.exit(0 if old == text else 1)
open(DST, "w", encoding="utf-8", newline="\n").write(text)
print("wrote %s (%d lines)" % (DST, text.count("\n")))
