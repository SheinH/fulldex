#!/usr/bin/env python3
"""hgss_fixes.py -- 64-bit native source fixes for HeartGold / SoulSilver builds.

These fixes apply to both clean HeartGold / SoulSilver builds and ROM hacks:
  - patch_sound_heap: grow SND_WORK.heap_buf by 0x80000 bytes (native NNSSndHeapBlock is 96 bytes vs 32 on DS,
    otherwise intro, title, and field music fail to load while SFX still play).
  - patch_clear_fast: round MIi_CpuClearFast's word count up to (size + 3) / 4 as on the DS, so 1-byte clears of
    opponent HP bar state reset hpBar->script for switch-in Pokemon in trainer battles.
  - patch_fly_sprite: delete FieldMoveCutIn's monSprite before freeing its graphics resources in
    FieldMoveCutIn_StepFreeMonGraphics, preventing a use-after-free SIGSEGV on 64-bit targets when using Fly.
  - patch_wm_buffers: size the five WM system buffers to the kit's native WM_SYSTEM_BUF_SIZE (0x1E00 vs 0xF00 on DS),
    preventing out-of-bounds writes when the wireless manager starts (for example in the Battle Factory).
  - patch_bg_scr_guard: guard LoadBgVramScr against NULL data or NULL BG screen pointers.
  - patch_bg_char_guard: guard LoadBgVramChar against NULL data or NULL BG character pointers.
  - patch_watch: FullDex's single-screen layouts (frontend/scene_gen4.h, as the emulator lays HeartGold and
    SoulSilver out) told what runs: FD_Watch at the top of the functions the emulator's probes are on
    (tools/focus_symbols.txt), of each application's start, per-frame and end functions ("app:<Name>",
    "appmain:<Name>") and of every function of the overlays the layouts look at ("sec:<Name>"), FD_GameCode and
    FD_AppSections (a weak FD_Watch: a kit's simulator from before the layouts has none, and the game still plays).
"""
import ast
import operator
import os
import re
import sys

SOUND_HEAP_EXTRA = 0x80000

WM_BUFFERS = (
    ("src/wireless_manager.c", "u8 systemBuffer[0xF00];"),
    ("src/application/main_menu/mystery_gift_beacon.c", "u8 wmBuffer[0xF00];"),
    ("include/wifi_setup/wifi_setup_access_points.h", "u8 wmWork[0xF00];"),
    ("include/wifi_setup/wifi_setup_share.h", "u8 wmWork[0xF00];"),
    ("include/wifi_setup/wifi_setup_local_wireless.h", "u8 wmBuf[0xF00];"),
)

_BG_SCR_OLD = """static void LoadBgVramScr(u8 bgId, const void *data, u32 offset, u32 size) {
    DC_FlushRange(data, size);
"""
_BG_SCR_NEW = """static void LoadBgVramScr(u8 bgId, const void *data, u32 offset, u32 size) {
    /* FULLDEX_HGSS_BG_SCR_GUARD: skip copy to a NULL screen address or from a NULL buffer */
    void *fdScr[8] = {G2_GetBG0ScrPtr(), G2_GetBG1ScrPtr(), G2_GetBG2ScrPtr(), G2_GetBG3ScrPtr(),
                      G2S_GetBG0ScrPtr(), G2S_GetBG1ScrPtr(), G2S_GetBG2ScrPtr(), G2S_GetBG3ScrPtr()};
    if (data == NULL || (bgId < 8 && fdScr[bgId] == NULL)) {
        return;
    }
    DC_FlushRange(data, size);
"""

_BG_CHAR_OLD = """static void LoadBgVramChar(u8 bgId, const void *data, u32 offset, u32 size) {
    DC_FlushRange(data, size);
"""
_BG_CHAR_NEW = """static void LoadBgVramChar(u8 bgId, const void *data, u32 offset, u32 size) {
    /* FULLDEX_HGSS_BG_CHAR_GUARD: skip copy to a NULL character address or from a NULL buffer */
    void *fdChr[8] = {G2_GetBG0CharPtr(), G2_GetBG1CharPtr(), G2_GetBG2CharPtr(), G2_GetBG3CharPtr(),
                      G2S_GetBG0CharPtr(), G2S_GetBG1CharPtr(), G2S_GetBG2CharPtr(), G2S_GetBG3CharPtr()};
    if (data == NULL || (bgId < 8 && fdChr[bgId] == NULL)) {
        return;
    }
    DC_FlushRange(data, size);
"""


def _fail(msg):
    print("error: %s" % msg, flush=True)
    sys.exit(1)


def patch_choice_cursors(tree, fail=None):
    """Restore the overlapping DS cursor tables in the native assembly data."""
    fail = fail or _fail
    path = os.path.join(tree, "gensrc", "asm_data", "touchscreen_menu_data_raw.c")
    if not os.path.isfile(path):
        return
    with open(path) as f:
        source = f.read()
    if "FULLDEX_CHOICE_CURSORS" in source:
        return

    # The DS labels point into the first record. The converter splits at each
    # label and aligns each fragment separately. Give each label its own full
    # view so the game's original stride works regardless of linker ordering.
    for menu, fields, stride, records in (
        ("YesNo", ("X", "Y"), 4, 2),       # two u16 coordinates
        ("List", ("X", "Y", "Anim"), 3, 7 * 8),  # eight slots per list size
    ):
        prefix = "gTouchscreenChoiceMenu" + menu + "Cursor"
        matches = [re.search(prefix + field + r"\[\d+\] = \{([^}]*)\};", source) for field in fields]
        if not all(matches):
            fail("missing cursor data for " + prefix)
        parts = [re.findall(r"0x[0-9a-fA-F]{2}", m[1]) for m in matches]
        width = stride // len(fields)
        size = stride * records
        data = sum(parts, [])
        if len(data) != size or any(len(part) != width for part in parts[:-1]):
            fail("unexpected cursor layout for " + prefix)
        for i, (field, match) in enumerate(zip(fields, matches)):
            view = data[i * width:]
            rows = [", ".join(view[j:j + 12]) for j in range(0, len(view), 12)]
            # C zero-initializes the unused tail of the last record.
            body = ",\n    ".join(rows)
            source = source.replace(match[0], f"{prefix}{field}[{size}] = {{\n    {body},\n}};")
    with open(path, "w") as f:
        f.write("/* FULLDEX_CHOICE_CURSORS */\n" + source)


def patch_sound_heap(tree, fail=None):
    fail = fail or _fail
    p = os.path.join(tree, "src", "sound.c")
    with open(p) as f:
        s = f.read()
    if "FULLDEX_SGA_SOUND_HEAP" in s or "SND_HEAP_SIZE + 0x" in s:
        return
    old = "u8 heap_buf[SND_HEAP_SIZE];"
    if s.count(old) != 1:
        fail("src/sound.c: SND_WORK.heap_buf not found once")
    rep = "u8 heap_buf[SND_HEAP_SIZE + 0x%X]; /* FULLDEX_SGA_SOUND_HEAP: 64-bit heap blocks */" % SOUND_HEAP_EXTRA
    with open(p, "w") as f:
        f.write(s.replace(old, rep))
    print("sound.c: sound heap +0x%X bytes" % SOUND_HEAP_EXTRA, flush=True)


def patch_clear_fast(tree, fail=None):
    fail = fail or _fail
    p = os.path.join(tree, "port", "fd_hg_pc.c")
    if not os.path.exists(p):
        return
    with open(p) as f:
        s = f.read()
    if "FULLDEX_SGH_CLEAR_FAST" in s:
        return
    old = "    for (u32 i = 0; i < size / 4; i++) d[i] = data;\n"
    if s.count(old) != 1:
        fail("port/fd_hg_pc.c: MIi_CpuClearFast loop not found once")
    rep = "    for (u32 i = 0; i < (size + 3) / 4; i++) d[i] = data; /* FULLDEX_SGH_CLEAR_FAST */\n"
    with open(p, "w") as f:
        f.write(s.replace(old, rep))
    print("fd_hg_pc.c: MIi_CpuClearFast rounds up to whole words", flush=True)


def patch_fly_sprite(tree, fail=None):
    fail = fail or _fail
    p = os.path.join(tree, "src", "field", "field_move_cut_in.c")
    if not os.path.exists(p):
        return
    with open(p) as f:
        s = f.read()
    if "FULLDEX_SGM_FLY_SPRITE" in s:
        return
    old = "BOOL FieldMoveCutIn_StepFreeMonGraphics(FieldMoveCutIn *cutIn) {\n    FieldMoveCutIn_FreeMonResources(cutIn);\n"
    if s.count(old) != 1:
        fail("src/field/field_move_cut_in.c: FieldMoveCutIn_StepFreeMonGraphics not found once")
    rep = (
        "BOOL FieldMoveCutIn_StepFreeMonGraphics(FieldMoveCutIn *cutIn) {\n"
        "    if (cutIn->monSprite != NULL) { /* FULLDEX_SGM_FLY_SPRITE */\n"
        "        Sprite_Delete(cutIn->monSprite);\n"
        "        cutIn->monSprite = NULL;\n"
        "    }\n"
        "    FieldMoveCutIn_FreeMonResources(cutIn);\n"
    )
    with open(p, "w") as f:
        f.write(s.replace(old, rep))
    print("field_move_cut_in.c: delete Fly monSprite before freeing resources", flush=True)


_INT_UNOPS = {ast.UAdd: operator.pos, ast.USub: operator.neg, ast.Invert: operator.invert}
_INT_BINOPS = {
    ast.Add: operator.add, ast.Sub: operator.sub, ast.Mult: operator.mul,
    ast.FloorDiv: operator.floordiv, ast.Div: operator.floordiv, ast.Mod: operator.mod,
    ast.LShift: operator.lshift, ast.RShift: operator.rshift,
    ast.BitOr: operator.or_, ast.BitAnd: operator.and_, ast.BitXor: operator.xor,
}
_C_INT_SUFFIX = re.compile(r"\b(0[xX][0-9a-fA-F]+|0[bB][01]+|[0-9]+)[uUlL]+\b")


def _parse_c_int_expr(expr, env=None):
    """Safely evaluate a C integer constant expression without eval()."""
    s = re.sub(r"/\*.*?\*/", "", expr, flags=re.S)
    s = re.sub(r"//.*", "", s).strip()
    s = _C_INT_SUFFIX.sub(r"\1", s)
    if not s:
        raise ValueError("empty integer expression")
    tree = ast.parse(s, mode="eval")
    env = env or {}

    def walk(node):
        if isinstance(node, ast.Constant) and isinstance(node.value, int) and not isinstance(node.value, bool):
            return node.value
        if isinstance(node, ast.Name) and node.id in env:
            return env[node.id]
        if isinstance(node, ast.UnaryOp) and type(node.op) in _INT_UNOPS:
            return _INT_UNOPS[type(node.op)](walk(node.operand))
        if isinstance(node, ast.BinOp) and type(node.op) in _INT_BINOPS:
            return _INT_BINOPS[type(node.op)](walk(node.left), walk(node.right))
        raise ValueError("unsupported C integer expression: %r" % expr)

    return walk(tree.body)


def _kit_wm_buf_size(kit_dir):
    wm_h = os.path.join(kit_dir, "inc", "subprojects", "libntr", "include", "nitro", "wm", "common", "wm.h")
    if not os.path.exists(wm_h):
        return None
    with open(wm_h) as f:
        h = f.read()
    i = h.find("#define WM_ARM9WM_BUF_SIZE")
    if i < 0 or "#else" not in h[i:]:
        return None
    native = h[i:].split("#else", 1)[1].split("#endif", 1)[0]
    vals = {}
    for line in native.splitlines():
        f = line.split(None, 2)
        if len(f) == 3 and f[0] == "#define":
            try:
                vals[f[1]] = _parse_c_int_expr(f[2], vals)
            except (SyntaxError, ValueError):
                pass
    size = (
        vals.get("WM_ARM9WM_BUF_SIZE", 0)
        + vals.get("WM_ARM7WM_BUF_SIZE", 0)
        + vals.get("WM_STATUS_BUF_SIZE", 0)
        + 2 * vals.get("WM_FIFO_BUF_SIZE", 0)
    )
    return size or None


def patch_wm_buffers(tree, kit_dir, fail=None):
    fail = fail or _fail
    size = _kit_wm_buf_size(kit_dir)
    if size is None or size <= 0xF00:
        return
    changed = 0
    for rel, old in WM_BUFFERS:
        path = os.path.join(tree, rel)
        with open(path) as f:
            d = f.read()
        new = old.replace("[0xF00]", "[0x%X]" % size)
        if new in d:
            continue
        if d.count(old) != 1:
            fail("%s: '%s' not found once" % (rel, old))
        with open(path, "w") as f:
            f.write(d.replace(old, new))
        changed += 1
    print("WM buffers at native size 0x%X: %d changed, %d already set" % (size, changed, len(WM_BUFFERS) - changed), flush=True)


def patch_bg_scr_guard(tree, fail=None):
    fail = fail or _fail
    p = os.path.join(tree, "src", "bg_window.c")
    with open(p) as f:
        d = f.read()
    if "FULLDEX_HGSS_BG_SCR_GUARD" in d or "sgmScr[8]" in d:
        return
    if d.count(_BG_SCR_OLD) != 1:
        fail("src/bg_window.c: LoadBgVramScr not found once")
    with open(p, "w") as f:
        f.write(d.replace(_BG_SCR_OLD, _BG_SCR_NEW))
    print("bg_window.c: LoadBgVramScr guards NULL screen pointers", flush=True)


def patch_bg_char_guard(tree, fail=None):
    fail = fail or _fail
    p = os.path.join(tree, "src", "bg_window.c")
    with open(p) as f:
        d = f.read()
    if "FULLDEX_HGSS_BG_CHAR_GUARD" in d or "fdChr[8]" in d:
        return
    if d.count(_BG_CHAR_OLD) != 1:
        fail("src/bg_window.c: LoadBgVramChar not found once")
    with open(p, "w") as f:
        f.write(d.replace(_BG_CHAR_OLD, _BG_CHAR_NEW))
    print("bg_window.c: LoadBgVramChar guards NULL character pointers", flush=True)



# --- FullDex's single-screen layouts (patch_watch) ---
FOCUS = ("Task_StartMenu", "Task_StartMenu_WaitApp", "BattleInput_CheckTouch", "TouchscreenListMenu_HandleInput",
         "sub_0203D264", "sub_0203D288", "sub_0203D2CC", "sub_0203D2EC", "sub_0203D304",
         "TouchSaveApp_HandleSaveConfirmation", "ov27_0225C434", "ov31_0225D7A0",
         "TouchscreenHitbox_FindRectAtTouchHeld", "TouchscreenHitbox_FindRectAtTouchNew",
         "TouchscreenHitbox_FindHitboxAtTouchNew", "TouchscreenHitbox_FindHitboxAtTouchHeld",
         "TouchscreenHitbox_TouchHeldIsIn", "TouchscreenHitbox_TouchNewIsIn", "FieldMap_Main", "EvolutionScene_Task",
         "HandleWriteSaveAsync_NormalData", "HandleWriteSaveAsync_PCBoxes", "Task_LeavesEffect",
         "FieldInput_Update", "Battle_BattleMain", "RunTextPrinter")
# The overlays the layouts ask about (scene_gen4.h's sectionActive and main.cpp's work between frames).
SECTIONS = ("OVY_12", "OVY_108", "OVY_120", "OVY_29", "OVY_68", "OVY_40", "OVY_8", "OVY_6", "OVY_7", "field",
            "touch_save_app")
# Focus probes on functions the decompilation has named since (the emulator's names, from SoulSilver's addresses:
# the start menu's save, the overworld question's answer buttons, the Poke Mart's buy list).
ALIASES = {"sub_0203D264": "Task_StartMenu_HandleSelection_Save", "sub_0203D288": "Task_StartMenu_WaitSaveAppOpen",
           "sub_0203D2CC": "Task_StartMenu_WaitSaveAppClose", "sub_0203D2EC": "Task_StartMenu_WaitSaveAppClose",
           "sub_0203D304": "Task_StartMenu_WaitSaveAppOpen", "ov27_0225C434": "TouchscreenChoiceMenu_Task",
           "ov31_0225D7A0": "TouchMartApp_RunTask"}
WATCH_MARK = "FULLDEX_WATCH"
_TEMPLATE = re.compile(r"OverlayManagerTemplate\s+[gs](?:OverlayTemplate|Application|App)_(\w+?)(?:\[\])?\s*=\s*\{\s*"
                       r"\.?(?:init\s*=\s*)?(\w+)\s*,\s*\.?(?:exec\s*=\s*|main\s*=\s*)?(\w+)\s*,\s*\.?(?:exit\s*=\s*)?(\w+)\s*,"
                       r"\s*\.?(?:ovyId\s*=\s*|overlay\s*=\s*)?(FS_OVERLAY_ID\((\w+)\)|FS_OVERLAY_ID_NONE)", re.S)


def _c_files(tree):
    for d, _, files in os.walk(os.path.join(tree, "src")):
        for fn in files:
            if fn.endswith(".c"):
                yield os.path.join(d, fn)


def _apps(tree):
    """[(name, init, main, exit, section)] from the source's OverlayManagerTemplates"""
    out = []
    for p in _c_files(tree):
        with open(p, encoding="utf-8", errors="replace") as f:
            s = f.read()
        for m in _TEMPLATE.finditer(s):
            out.append((m.group(1), m.group(2), m.group(3), m.group(4), m.group(6) or "main"))
    # The summary template is emitted from assembly outside src/. During
    # evolution its parent battle still runs, so the layout needs the child
    # callbacks even when the summary was not opened from the party menu.
    summary = os.path.join(tree, "gensrc", "asm_data", "pokemon_summary_data_typed.c")
    if os.path.isfile(summary) and not any(app[0] == "PokemonSummary" for app in out):
        out.append(("PokemonSummary", "PokemonSummary_Init", "PokemonSummary_Main", "PokemonSummary_Exit", "main"))
    return out


def _overlay_files(tree, names):
    """{overlay: [.c files]} from main.lsf"""
    want, out, cur = set(names), {}, None
    lsf = os.path.join(tree, "main.lsf")
    if not os.path.isfile(lsf):
        return out
    for line in open(lsf, encoding="utf-8", errors="replace"):
        m = re.match(r"\s*Overlay\s+(\w+)", line)
        if m:
            cur = m.group(1) if m.group(1) in want else None
            continue
        m = re.match(r"\s*Object\s+(src/\S+)\.o", line)
        if cur and m and os.path.isfile(os.path.join(tree, m.group(1) + ".c")):
            out.setdefault(cur, []).append(os.path.join(tree, m.group(1) + ".c"))
    return out


_DEF = re.compile(r"^(?:static\s+)?(?:inline\s+)?(?:const\s+)?[A-Za-z_][\w\s\*]*?\b([A-Za-z_]\w*)\s*\(([^;]*)$")
_NOT_FUNCS = {"if", "for", "while", "switch", "return", "sizeof"}


def _definitions(lines):
    """[(name, index of the line with the opening brace)] of the function definitions in a file's lines"""
    out = []
    for i, l in enumerate(lines):
        if l.startswith((" ", "\t", "#", "/", "*", "}")) or "=" in l:
            continue
        m = _DEF.match(l)
        if not m or m.group(1) in _NOT_FUNCS:
            continue
        j = i
        while j < len(lines) and ")" not in lines[j] and j < i + 12:
            j += 1
        if j < len(lines) and lines[j].rstrip().endswith("{") and not lines[j].rstrip().endswith(";"):
            out.append((m.group(1), j))
        elif j + 1 < len(lines) and lines[j + 1].strip() == "{":
            out.append((m.group(1), j + 1))
    return out


def patch_watch(tree, fail=None):
    """FD_Watch where the layouts look; True when a file changed"""
    apps = _apps(tree)
    want = {}  # function -> [watch names]
    for f in FOCUS:
        want.setdefault(ALIASES.get(f, f), []).append(f)
    for name, init, main, exit_, sec in apps:
        for fn in (init, main, exit_):
            if fn != "NULL":
                want.setdefault(fn, []).append("app:" + name)
        want.setdefault(main, []).append("appmain:" + name)
    app_secs = sorted({a[4] for a in apps if a[4] != "main"})
    files_by_sec = _overlay_files(tree, list(SECTIONS) + app_secs)
    sec_of_file = {}
    for sec, files in files_by_sec.items():
        for p in files:
            sec_of_file.setdefault(p, []).append("sec:" + sec)
    changed = False
    seen = set()
    for p in _c_files(tree):
        with open(p, encoding="utf-8", errors="replace") as f:
            text = f.read()
        lines = text.split("\n")
        hooks = []
        for name, at in _definitions(lines):
            names = [n for n in (list(want.get(name, [])) + sec_of_file.get(p, []))
                     if not any(WATCH_MARK in l and ('"%s"' % n) in l for l in lines[at + 1:at + 12])]
            if names:
                hooks.append((at, name, names))
            seen.add(name)
        if not hooks:
            continue
        for at, name, names in sorted(hooks, reverse=True):
            for n in reversed(names):
                lines.insert(at + 1, '    { static int fdw = -1; if (FD_Watch) FD_Watch("%s", &fdw); } /* %s */' % (n, WATCH_MARK))
        if not any(WATCH_MARK in l and "extern" in l for l in lines[:3]):
            lines.insert(0, "extern void FD_Watch(const char *name, int *slot) __attribute__((weak)); /* %s */" % WATCH_MARK)
        with open(p, "w", encoding="utf-8") as f:
            f.write("\n".join(lines))
        changed = True
    missing = [f for f in want if f not in seen]
    if missing:
        print("hgss fixes: not in this source (left out): %s" % ", ".join(sorted(missing)), flush=True)
    main_c = os.path.join(tree, "src", "main.c")
    if not os.path.exists(main_c):  # (no src/main.c: no FD_GameCode, the layouts stay off)
        print("hgss fixes: no src/main.c, FD_GameCode left out", flush=True)
        return changed
    with open(main_c, encoding="utf-8") as f:
        s = f.read()
    original = s
    table = ";".join("%s=%s" % (a[0], a[4]) for a in apps)
    if "FD_GameCode" not in s:
        s = s.rstrip("\n") + ("\n\n/* %s: the game for FullDex's layouts, and each application's overlay */\n"
                              "const char *FD_GameCode(void) { return GAME_VERSION == VERSION_SOULSILVER ? \"IPGE\" : \"IPKE\"; }\n"
                              "const char *FD_AppSections(void) { return \"%s\"; }\n" % (WATCH_MARK, table))
    else:
        # Reused build trees already have a table from the previous build.
        s = re.sub(r'const char \*FD_AppSections\(void\) \{ return "[^"]*"; \}',
                   'const char *FD_AppSections(void) { return "%s"; }' % table, s)
    if s != original:
        with open(main_c, "w", encoding="utf-8") as f:
            f.write(s)
        changed = True
    return changed


def patch_level_up_stats(tree, fail=None):
    """Keep the stat window above the message before widescreen composition."""
    path = os.path.join(tree, "src", "battle", "battle_command.c")
    if not os.path.isfile(path):
        return
    with open(path) as f:
        source = f.read()
    if "FULLDEX_LEVEL_UP_STATS" in source:
        return

    # Keep the top at tile 7 for the reserve Pokémon's nameplate. Ten tiles
    # plus the six-pixel frame end at y=141. The message starts at y=144.
    # Extend the panel one tile left over the HP bar, keeping its right
    # edge fixed. The shorter panel needs fewer tiles even at this width.
    start = source.find("case STATE_GET_EXP_LEVEL_UP_SUMMARY_INIT:")
    end = source.find("case STATE_GET_EXP_CHECK_LEARN_MOVE:", start)
    if start < 0 or end < 0:
        (fail or _fail)("battle_command.c: level-up states changed")
    block = source[start:end]
    for old, new in (
        ("0x11, 0x7, 14, 12, 11, 9 + 1);", "0x10, 0x7, 15, 10, 11, 9 + 1); /* FULLDEX_LEVEL_UP_STATS */"),
        ("&msg, 0, 16 * i,", "&msg, 0, 13 * i,"),
        ("&msg, 80, 16 * i,", "&msg, 88, 13 * i,"),
        ("80, 0, 36, 96", "88, 0, 32, 80"),
        ("&msg, 72, 16 * i,", "&msg, 80, 13 * i,"),
    ):
        if block.count(old) != 1:
            (fail or _fail)("battle_command.c: unexpected level-up code for " + old)
        block = block.replace(old, new)
    with open(path, "w") as f:
        f.write(source[:start] + block + source[end:])


def patch_summary_swap(tree, fail=None):
    """Submit each animated portrait to libsim so the next draw starts clear."""
    path = os.path.join(tree, "src", "pokemon_summary_scene.c")
    if not os.path.isfile(path):
        return
    with open(path) as f:
        source = f.read()
    # Writing the register only updates a variable on SDK_PORT. The SDK
    # command also signals the renderer. Manual sorting and Z encode 1.
    old = "reg_G3_SWAP_BUFFERS = 1;"
    new = "G3_SwapBuffers(GX_SORTMODE_MANUAL, GX_BUFFERMODE_Z);"
    if new in source and old not in source:
        return
    if source.count(old) != 1:
        (fail or _fail)("pokemon_summary_scene.c: expected one portrait buffer swap")
    with open(path, "w") as f:
        f.write(source.replace(old, new))


def patch_wipe_scanlines(tree, fail=None):
    """Publish the same latched rows the DS HBlank callback would read."""
    path = os.path.join(tree, "src", "screen_fade_effects.c")
    if not os.path.exists(path):
        return
    with open(path) as f:
        source = f.read()
    if "FD_WipeRows" in source:
        return
    commit = "        memcpy(buffer->left, buffer->nextLeft, sizeof(buffer->left) + sizeof(buffer->right));"
    release = "    ScreenWipeScanlines_FreeBuffer(scanlines);"
    if source.count(commit) != 1 or source.count(release) != 1:
        (fail or _fail)("screen_fade_effects.c: expected one wipe commit and release")
        return
    source = source.replace(commit, commit + """
        if (FD_WipeRows)
            FD_WipeRows(scanlines->screen, buffer->window, buffer->left, buffer->right);""")
    source = source.replace(release, """    if (FD_WipeRows) {
        for (int i = 0; i < scanlines->count; i++)
            FD_WipeRows(scanlines->screen, scanlines->buffer[i].window, NULL, NULL);
    }
""" + release)
    with open(path, "w") as f:
        f.write("extern void FD_WipeRows(int, int, const short *, const short *) __attribute__((weak));\n")
        f.write(source)


def apply_all(tree, kit_dir=None, fail=None):
    """Apply every shared 64-bit native HGSS fix to an unpacked pokeheartgold-pc tree."""
    patch_choice_cursors(tree, fail=fail)
    patch_summary_swap(tree, fail=fail)
    patch_level_up_stats(tree, fail=fail)
    patch_sound_heap(tree, fail=fail)
    patch_clear_fast(tree, fail=fail)
    patch_fly_sprite(tree, fail=fail)
    if kit_dir is not None:
        patch_wm_buffers(tree, kit_dir, fail=fail)
    patch_bg_scr_guard(tree, fail=fail)
    patch_bg_char_guard(tree, fail=fail)
    patch_wipe_scanlines(tree, fail=fail)
    if patch_watch(tree, fail=fail):
        print("hgss fixes: the functions FullDex's single-screen layouts watch", flush=True)


if __name__ == "__main__":
    if len(sys.argv) < 2:
        print("usage: hgss_fixes.py TREE [KIT]", flush=True)
        sys.exit(1)
    apply_all(sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else None, fail=_fail)
