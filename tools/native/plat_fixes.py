#!/usr/bin/env python3
"""plat_fixes.py -- source fixes for native Platinum builds on phones and iPhones (Put On My Phone, Put On My iPhone).

These apply to clean Platinum builds and ROM hacks alike:
  - patch_intro_buttons: Professor Rowan's introduction asks two things only on the touch screen (do you understand,
    YES / NO, and touch the Poke Ball's button). A layout without the touch screen (a phone's single screen) left a
    new game stuck there. Now A answers YES and B answers NO, and A presses the Poke Ball's button, as FullDex's
    emulated Platinum has done since 1.x (A and B on the introduction's touch-only question). Touching still works.
  - patch_watch: the game functions FullDex's single-screen layouts watch (frontend/platinum.h) tell the simulator they
    ran (FD_Watch at their top, a weak symbol: a simulator from before the layouts has none, and the game still links
    and plays), and FD_GameCode says the game is Platinum; the simulator then lays out each screen as FullDex's
    emulated Platinum does (tools/native/ntr_scenes.py).
"""
import os
import re
import sys

INTRO = "src/applications/rowan_intro/rowan_intro_app.c"
MARK = "FULLDEX_PLAT_INTRO_BUTTONS"

_YESNO_OLD = """    case RI_STATE_CONTROL_INFO_WAIT_INPUT:
        if (gSystem.pressedKeys) {
            manager->state = RI_STATE_CONTROL_INFO_DIALOGUE_USE_TOUCHSCREEN;
            break;
        }
"""
_YESNO_NEW = """    case RI_STATE_CONTROL_INFO_WAIT_INPUT:
        /* FULLDEX_PLAT_INTRO_BUTTONS: A answers YES and B answers NO, for a layout without the touch screen */
        if ((gSystem.pressedKeys & PAD_BUTTON_A) == PAD_BUTTON_A) {
            manager->state = RI_STATE_CONTROL_INFO_FADE_OUT_START;
            break;
        }
        if ((gSystem.pressedKeys & PAD_BUTTON_B) == PAD_BUTTON_B) {
            manager->state = RI_STATE_CONTROL_INFO_REPEAT;
            break;
        }
        if (gSystem.pressedKeys) {
            manager->state = RI_STATE_CONTROL_INFO_DIALOGUE_USE_TOUCHSCREEN;
            break;
        }
"""
_BALL_OLD = """    case RI_STATE_PKBL_WAIT_INPUT:
        if (RowanIntro_WasPokeballOpened() == TRUE) {
"""
_BALL_NEW = """    case RI_STATE_PKBL_WAIT_INPUT:
        /* FULLDEX_PLAT_INTRO_BUTTONS: A presses the Poke Ball's button too */
        if (RowanIntro_WasPokeballOpened() == TRUE || (gSystem.pressedKeys & PAD_BUTTON_A) == PAD_BUTTON_A) {
"""


def _fail(msg):
    print("error: %s" % msg, flush=True)
    sys.exit(1)


def patch_intro_buttons(tree, fail=_fail):
    """A / B for the introduction's touch-only YES / NO and A for its Poke Ball; True when the file changed"""
    p = os.path.join(tree, INTRO)
    if not os.path.isfile(p):
        fail("plat_fixes: no %s" % INTRO)
    with open(p, encoding="utf-8") as f:
        s = f.read()
    if MARK in s:
        return False
    for old, new in ((_YESNO_OLD, _YESNO_NEW), (_BALL_OLD, _BALL_NEW)):
        if s.count(old) != 1:
            fail("plat_fixes: %s is not the expected Platinum source (%r)" % (INTRO, old.strip().splitlines()[0]))
        s = s.replace(old, new)
    with open(p, "w", encoding="utf-8") as f:
        f.write(s)
    return True


# The functions FullDex's layouts watch in Platinum (frontend/platinum.h, PtFuncs::Init: the names it finds), each told
# to the simulator as it runs (FD_Watch, tools/native/ntr_view.h). A name the source does not have is left out.
WATCH = (
    "FieldMap_Main", "StartMenu_Main", "PokedexMain_Main", "PartyMenu_Main", "BagApplication_Main",
    "TrainerCaseApp_Main", "OptionsMenu_Main", "PokemonSummaryScreen_Main", "TownMap_Main", "BoxAppMan_Main",
    "NamingScreen_Main", "TitleScreen_Main", "MainMenu_Main", "RowanIntro_Main", "ChooseStarter_Main",
    "JournalController_Main", "MoveReminder_Main", "Evolution_Main", "EggHatch_Main", "HallOfFameManager_Main",
    "EndCreditsApp_Main", "Battle_Main", "BattleSystem_MenuInput", "BattleBagTask_Tick", "BattlePartyTask_Tick",
    "BattleSubscreen_DrawActionMenu", "BattleSubscreen_DrawFirstBattleMenu", "BattleSubscreen_DrawMoveSelectMenu",
    "BattleSubscreen_DrawPalParkMenu", "BattleSubscreen_DrawYesNoMenu", "BattleSubscreen_DrawForgetMoveMenu",
    "BattleSubscreen_DrawGiveUpMoveMenu", "BattleSubscreen_DrawStopMenu", "BattleSubscreen_DrawUseNextMonMenu",
    "BattleSubscreen_DrawSwitchMonMenu", "BattleSubscreen_DrawTargetSelectMenu", "SaveData_CardSave_Main",
    "ov5_021D7658", "ov5_021D9FF8", "ov5_021D9F0C", "ov5_021D79F0", "ov5_021D7E54", "ov5_021D8FF8", "ov5_021DA244",
    "ov5_021D8D08", "ov5_021D9464", "ov5_021DA8A0", "ov5_021D823C", "ov5_021D8948", "ov5_021DAC68", "ov5_021DAEC0",
    "ov5_021DAD38", "VisualCompetition_Main",
    # the screens played only on the touch screen (main.cpp's g_touchOnlyFuncs): Poffin cooking, digging in the
    # Underground, the Ball Capsules' seals, the Trainer Card's signature
    "PoffinBerrySelection_RunPoffinCookingApp", "Mining_GameTask", "CapsuleMenu_Main", "SignatureApp_Main",
    "FieldInput_Update", "SysTask_RunTextPrinter",
)
WATCH_MARK = "FULLDEX_WATCH"
CODE_FILE = "src/applications/rowan_intro/rowan_intro_app.c"
CODE = 'const char *FD_GameCode(void) { return "CPUE"; } /* FULLDEX_WATCH: the layouts are Platinum\'s (US code: every language) */'


def _definitions(tree):
    """{name: (file, line index of the opening brace)} for the watched functions defined in src/"""
    found = {}
    pat = re.compile(r"^(?:static\s+)?(?:inline\s+)?[A-Za-z_][\w\s\*]*?\b(%s)\s*\(([^;]*)$" % "|".join(sorted(set(WATCH))))
    for d, _, files in os.walk(os.path.join(tree, "src")):
        for fn in files:
            if not fn.endswith(".c"):
                continue
            p = os.path.join(d, fn)
            with open(p, encoding="utf-8", errors="replace") as f:
                lines = f.read().split("\n")
            for i, l in enumerate(lines):
                m = pat.match(l)
                if not m or m.group(1) in found:
                    continue
                # (the opening brace: at the end of the parameter list's last line, or alone below it)
                j = i
                while j < len(lines) and ")" not in lines[j] and j < i + 12:
                    j += 1
                if j < len(lines) and lines[j].rstrip().endswith("{"):
                    found[m.group(1)] = (p, j)
                elif j + 1 < len(lines) and lines[j + 1].strip() == "{":
                    found[m.group(1)] = (p, j + 1)
    return found


def patch_watch(tree, fail=_fail):
    """FD_Watch at the top of each watched function, and FD_GameCode; True when a file changed"""
    changed = False
    found = _definitions(tree)
    missing = [n for n in WATCH if n not in found]
    if missing:
        print("plat fixes: not in this source (left out): %s" % ", ".join(missing), flush=True)
    by_file = {}
    for name, (p, i) in found.items():
        by_file.setdefault(p, []).append((i, name))
    for p, at in by_file.items():
        with open(p, encoding="utf-8", errors="replace") as f:
            lines = f.read().split("\n")
        done = False
        for i, name in sorted(at, reverse=True):
            if any(WATCH_MARK in l and ('"%s"' % name) in l for l in lines[i + 1:i + 3]):
                continue
            lines.insert(i + 1, '    { static int fdw = -1; if (FD_Watch) FD_Watch("%s", &fdw); } /* %s */' % (name, WATCH_MARK))
            done = True
        if done:
            if not any(WATCH_MARK in l and "extern" in l for l in lines[:3]):
                lines.insert(0, "extern void FD_Watch(const char *name, int *slot) __attribute__((weak)); /* %s */" % WATCH_MARK)
            with open(p, "w", encoding="utf-8") as f:
                f.write("\n".join(lines))
            changed = True
    p = os.path.join(tree, CODE_FILE)
    with open(p, encoding="utf-8") as f:
        s = f.read()
    if "FD_GameCode" not in s:
        with open(p, "w", encoding="utf-8") as f:
            f.write(s.rstrip("\n") + "\n\n" + CODE + "\n")
        changed = True
    return changed


def apply_all(tree, fail=_fail):
    """every fix; the build's done mark removed when a file changed, so the game is compiled again"""
    changed = False
    if patch_intro_buttons(tree, fail=fail):
        print("plat fixes: introduction's YES / NO and Poke Ball on A and B", flush=True)
        changed = True
    if patch_watch(tree, fail=fail):
        print("plat fixes: the functions FullDex's single-screen layouts watch", flush=True)
        changed = True
    if changed:
        done = os.path.join(tree, "build_nx", ".done")
        if os.path.exists(done):
            os.remove(done)
    return changed


if __name__ == "__main__":
    if len(sys.argv) != 2:
        _fail("usage: plat_fixes.py TREE")
    apply_all(sys.argv[1])
