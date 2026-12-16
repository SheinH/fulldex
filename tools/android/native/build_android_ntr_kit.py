#!/usr/bin/env python3
"""Build FullDex's Android arm64 libntr kit from public MIT-licensed sources
(cybervisi0n/libntr, libntrsystem, libntrwifi, libntrdwc, libvct, enet) using the local
Android NDK, with direct-ROM NitroFS, save handling, GLES 3.0, widescreen view, and playback.
"""
import argparse
import glob
import os
import re
import shutil
import subprocess
import sys
import tarfile
import urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
MAC_TOOLS = os.path.join(REPO, "tools", "mac")

API = "24"
REPOS = {
    "libntr": ("https://github.com/cybervisi0n/libntr.git", "f754351"),
    "libntrsystem": ("https://github.com/cybervisi0n/libntrsystem.git", None),
    "libntrwifi": ("https://github.com/cybervisi0n/libntrwifi.git", None),
    "libntrdwc": ("https://github.com/cybervisi0n/libntrdwc.git", None),
    "libvct": ("https://github.com/cybervisi0n/libvct.git", None),
}
ENET_URL = "https://github.com/lsalzman/enet/archive/refs/tags/v1.3.18.tar.gz"
GAME_SPECS = {
    "soulsilver": ("hgss-soulsilver", "IPGE", "01"),
    "heartgold": ("hgss-heartgold", "IPKE", "01"),
    "platinum": ("plat", "CPUE", "01"),
}


def run(cmd, cwd=None, env=None):
    print("+", " ".join(str(c) for c in cmd), flush=True)
    subprocess.check_call([str(c) for c in cmd], cwd=cwd, env=env)


def rd(p):
    return open(p, encoding="utf-8", newline="").read()


def wr(p, s):
    open(p, "w", encoding="utf-8", newline="").write(s)


def patch_once(p, old, new, mark):
    s = rd(p)
    if mark in s:
        return
    if s.count(old) != 1:
        sys.exit(f"{p}: expected 1 match for {old[:60]!r}, found {s.count(old)}")
    wr(p, s.replace(old, new, 1))


def insert_before(p, anchor, code, mark):
    patch_once(p, anchor, code + anchor, mark)


def insert_after(p, anchor, code, mark):
    patch_once(p, anchor, anchor + code, mark)


def wrap_once(p, target, before, after, mark):
    patch_once(p, target, before + target + after, mark)


def replace_span(text, path, start, end, replacement):
    if text.count(start) != 1:
        sys.exit(f"{path}: expected one occurrence of {start!r}")
    i = text.index(start)
    j = text.find(end, i + len(start))
    if j < 0:
        sys.exit(f"{path}: missing {end!r} after {start!r}")
    return text[:i] + replacement + text[j:]


def fetch_subprojects(src_root, reuse_dir=None):
    os.makedirs(src_root, exist_ok=True)
    for name, (url, rev) in REPOS.items():
        dst = os.path.join(src_root, name)
        if os.path.isdir(dst):
            continue
        if reuse_dir and os.path.isdir(os.path.join(reuse_dir, name)):
            shutil.copytree(os.path.join(reuse_dir, name), dst, symlinks=True)
        else:
            run(["git", "clone", "--depth", "50" if rev else "1", url, dst])
        if rev:
            run(["git", "-C", dst, "checkout", "-q", rev])


def reset_subprojects(src_root):
    before = {}
    for name in REPOS:
        d = os.path.join(src_root, name)
        if not os.path.isdir(os.path.join(d, ".git")):
            continue
        status = subprocess.check_output(["git", "-C", d, "status", "--porcelain", "-z", "--untracked-files=all"])
        for entry in status.decode("utf-8").split("\0"):
            p = os.path.join(d, entry[3:])
            if len(entry) > 3 and os.path.isfile(p):
                before[p] = (open(p, "rb").read(), os.stat(p).st_mtime_ns)
        run(["git", "-C", d, "checkout", "-q", "--", "."])
        run(["git", "-C", d, "clean", "-fdq"])
    return before


def keep_unchanged_mtimes(before):
    for p, (data, mtime) in before.items():
        if os.path.isfile(p) and open(p, "rb").read() == data:
            os.utime(p, ns=(mtime, mtime))


# ---------------------------------------------------------------------------
# Save files (FULLDEX_SAVE, lazy blank flash, error reporting to card_common)
# ---------------------------------------------------------------------------
def patch_backup_h(libntr_dir):
    p = os.path.join(libntr_dir, "include", "nitro", "card", "backup.h")
    patch_once(p, '#define SAVE_BIN_FILE_PATH "save.bin"', """#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
/* FULLDEX_LAZYSAVE */
static inline const char *FD_SaveBinPath(void) { const char *s = getenv("FULLDEX_SAVE"); return (s && *s) ? s : "save.bin"; }
#define SAVE_BIN_FILE_PATH FD_SaveBinPath()
void FD_CardWriteResult(const char *path, int err);
static inline FILE *FD_SaveOpenRw(void) {
  FILE *f = fopen(SAVE_BIN_FILE_PATH, "rb+");
  if (f) return f;
  if ((f = fopen(SAVE_BIN_FILE_PATH, "wb"))) {
    unsigned char blank[4096];
    memset(blank, 0xFF, sizeof blank);
    for (int i = 0; i < (512 * 1024) / (int)sizeof blank; i++) fwrite(blank, 1, sizeof blank, f);
    fclose(f);
  }
  return fopen(SAVE_BIN_FILE_PATH, "rb+");
}
static inline BOOL FD_SaveWrite(u32 dst, const void *src, u32 len) {
  FILE *f = FD_SaveOpenRw();
  int err = f ? 0 : (errno ? errno : EIO);
  if (f) {
    if (fseek(f, (long)dst, SEEK_SET) != 0 || fwrite(src, 1, len, f) != len) err = errno ? errno : EIO;
    if (fclose(f) != 0 && !err) err = errno ? errno : EIO;
  }
  FD_CardWriteResult(SAVE_BIN_FILE_PATH, err);
  return err == 0;
}""", "FULLDEX_LAZYSAVE")
    s = rd(p)
    if "no save yet reads as a blank flash" not in s:
        s = replace_span(s, p, "    if(!backupFilePtr) {\n      // File does not exist.",
                         "\n    fseek(backupFilePtr, src, SEEK_SET);",
                         """    if(!backupFilePtr) { /* no save yet reads as a blank flash */
      memset(dst, 0xFF, len);
      if( callback != NULL ) callback(arg);
      return TRUE;
    }""")
        wr(p, s)
    s = rd(p)
    if "FD_SaveWrite(dst" not in s:
        for ret in ("TRUE", "CARD_RESULT_SUCCESS"):
            old = (
                "    FILE * backupFilePtr;\n"
                '    backupFilePtr = fopen(SAVE_BIN_FILE_PATH, "rb+");\n'
                "    fseek(backupFilePtr, dst, SEEK_SET);\n"
                "    fwrite(src, 1, len, backupFilePtr);\n"
                "    fclose(backupFilePtr);\n"
                "    if( callback != NULL )\n    {\n      callback(arg);\n    }\n"
                f"    return {ret};\n"
            )
            if s.count(old) != 1:
                sys.exit(f"{p}: expected 1 save write returning {ret}, found {s.count(old)}")
            s = s.replace(old, "    BOOL fdOk = FD_SaveWrite(dst, src, len);\n"
                          "    if( callback != NULL ) callback(arg);\n    return fdOk;\n")
        wr(p, s)
    cc = os.path.join(libntr_dir, "libraries", "card", "src", "card_common.c")
    if "FULLDEX_SAVE_RESULT" not in rd(cc):
        wr(cc, rd(cc).rstrip("\n") + """
#ifdef SDK_PORT
/* FULLDEX_SAVE_RESULT */
#include <stdio.h>
#include <string.h>
#ifdef __ANDROID__
#include <android/log.h>
#endif
void FD_CardWriteResult(const char *path, int err) {
  if (err) {
    fprintf(stderr, "[native] save write failed: %s: %s\\n", path, strerror(err));
#ifdef __ANDROID__
    __android_log_print(ANDROID_LOG_ERROR, "fdnative", "save write failed: %s: %s", path, strerror(err));
#endif
  }
  if (cardi_common.cmd) cardi_common.cmd->result = err ? CARD_RESULT_NO_RESPONSE : CARD_RESULT_SUCCESS;
}
#endif
""")


# ---------------------------------------------------------------------------
# Direct-ROM NitroFS + raw ROM read for Platinum hacks (FD_RomRawRead)
# ---------------------------------------------------------------------------
FD_ROM_FS_C = r'''
#ifdef SDK_PORT
/* FULLDEX_ROM_FS: read NitroFS files directly from FULLDEX_ROM via pread + fopencookie */
#include <ctype.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

typedef struct {
  long (*read)(void *, char *, size_t);
  long (*write)(void *, const char *, size_t);
  int (*seek)(void *, long long *, int);
  int (*close)(void *);
} FdCookieIo;
extern FILE *fopencookie(void *cookie, const char *mode, FdCookieIo io);

typedef struct { char *path; u32 off, size; } FdRomEntry;
typedef struct { u32 off, size; long long pos; } FdRomSlice;

static pthread_once_t s_fdRomOnce = PTHREAD_ONCE_INIT;
static int s_fdRomFd = -1;
static u32 s_fdRomFileSize = 0;
static FdRomEntry *s_fdRomEntries = NULL;
static size_t s_fdRomCount = 0, s_fdRomCap = 0;

static u32 fd_u32le(const u8 *p) { return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24); }
static u16 fd_u16le(const u8 *p) { return (u16)p[0] | ((u16)p[1] << 8); }

static void fd_rom_add(const char *path, u32 off, u32 size) {
  if (s_fdRomCount == s_fdRomCap) {
    size_t ncap = s_fdRomCap ? s_fdRomCap * 2 : 512;
    FdRomEntry *ne = (FdRomEntry *)realloc(s_fdRomEntries, ncap * sizeof(FdRomEntry));
    if (!ne) return;
    s_fdRomEntries = ne; s_fdRomCap = ncap;
  }
  size_t n = strlen(path);
  char *copy = (char *)malloc(n + 1);
  if (!copy) return;
  for (size_t i = 0; i < n; i++) copy[i] = (char)tolower((unsigned char)path[i]);
  copy[n] = '\0';
  s_fdRomEntries[s_fdRomCount++] = (FdRomEntry){ copy, off, size };
}

static void fd_rom_walk(const u8 *fnt, u32 fnt_sz, const u8 *fat, u32 fat_sz, u16 dir_id, const char *prefix) {
  if (dir_id < 0xF000) return;
  u32 idx = (u32)(dir_id - 0xF000);
  if ((idx + 1) * 8 > fnt_sz) return;
  u32 p = fd_u32le(fnt + idx * 8);
  u16 fid = fd_u16le(fnt + idx * 8 + 4);
  while (p < fnt_sz) {
    u8 tag = fnt[p++];
    if (!tag) break;
    u32 nlen = tag & 0x7F;
    if (p + nlen > fnt_sz) break;
    char name[256], full[1024];
    u32 clen = nlen < sizeof(name) ? nlen : (u32)sizeof(name) - 1;
    memcpy(name, fnt + p, clen); name[clen] = '\0';
    p += nlen;
    if (prefix[0]) snprintf(full, sizeof(full), "%s/%s", prefix, name);
    else snprintf(full, sizeof(full), "%s", name);
    if (tag & 0x80) {
      if (p + 2 > fnt_sz) break;
      u16 sub_id = fd_u16le(fnt + p); p += 2;
      fd_rom_walk(fnt, fnt_sz, fat, fat_sz, sub_id, full);
    } else {
      if ((u32)(fid + 1) * 8 <= fat_sz) {
        u32 fs = fd_u32le(fat + (u32)fid * 8), fe = fd_u32le(fat + (u32)fid * 8 + 4);
        if (fe >= fs && fe <= s_fdRomFileSize) fd_rom_add(full, fs, fe - fs);
      }
      fid++;
    }
  }
}

static int fd_rom_cmp(const void *a, const void *b) { return strcmp(((const FdRomEntry *)a)->path, ((const FdRomEntry *)b)->path); }

static void FD_RomInit(void) {
  const char *rom = getenv("FULLDEX_ROM");
  if (!rom || !*rom) return;
  int fd = open(rom, O_RDONLY);
  struct stat st;
  if (fd < 0 || fstat(fd, &st) != 0 || st.st_size < 0x160) { if (fd >= 0) close(fd); return; }
  s_fdRomFd = fd; s_fdRomFileSize = (u32)st.st_size;
  u8 hdr[0x60];
  if (pread(fd, hdr, sizeof(hdr), 0) != (ssize_t)sizeof(hdr)) return;
  u32 fnt_off = fd_u32le(hdr + 0x40), fnt_sz = fd_u32le(hdr + 0x44);
  u32 fat_off = fd_u32le(hdr + 0x48), fat_sz = fd_u32le(hdr + 0x4C);
  if (fnt_off + fnt_sz > s_fdRomFileSize || fat_off + fat_sz > s_fdRomFileSize) return;
  u8 *fnt = (u8 *)malloc(fnt_sz), *fat = (u8 *)malloc(fat_sz);
  if (fnt && fat && pread(fd, fnt, fnt_sz, fnt_off) == (ssize_t)fnt_sz &&
      pread(fd, fat, fat_sz, fat_off) == (ssize_t)fat_sz) {
    fd_rom_walk(fnt, fnt_sz, fat, fat_sz, 0xF000, "");
    if (s_fdRomCount > 1) qsort(s_fdRomEntries, s_fdRomCount, sizeof(FdRomEntry), fd_rom_cmp);
    fprintf(stderr, "[native-fs] indexed %zu NitroFS files from %s\n", s_fdRomCount, rom);
  }
  free(fnt); free(fat);
}

static long fd_slice_read(void *cookie, char *buf, size_t n) {
  FdRomSlice *s = (FdRomSlice *)cookie;
  if (s->pos < 0 || s->pos >= (long long)s->size) return 0;
  size_t avail = (size_t)((long long)s->size - s->pos);
  ssize_t got = pread(s_fdRomFd, buf, n > avail ? avail : n, (off_t)(s->off + (u32)s->pos));
  if (got < 0) return -1;
  s->pos += got;
  return (long)got;
}
static int fd_slice_seek(void *cookie, long long *offset, int whence) {
  FdRomSlice *s = (FdRomSlice *)cookie;
  long long base = whence == SEEK_SET ? 0 : whence == SEEK_CUR ? s->pos : (long long)s->size;
  long long np = base + *offset;
  if (np < 0) return -1;
  if (np > (long long)s->size) np = (long long)s->size;
  s->pos = *offset = np;
  return 0;
}
static int fd_slice_close(void *cookie) { free(cookie); return 0; }

static FILE *FD_RomOpenRaw(u32 off, u32 size) {
  pthread_once(&s_fdRomOnce, FD_RomInit);
  if (s_fdRomFd < 0) return NULL;
  FdRomSlice *s = (FdRomSlice *)malloc(sizeof(FdRomSlice));
  if (!s) return NULL;
  *s = (FdRomSlice){ off, size, 0 };
  FILE *f = fopencookie(s, "rb", (FdCookieIo){ fd_slice_read, NULL, fd_slice_seek, fd_slice_close });
  if (!f) free(s);
  return f;
}

static FILE *FD_RomOpen(const char *path) {
  pthread_once(&s_fdRomOnce, FD_RomInit);
  if (s_fdRomFd < 0 || !s_fdRomCount || !path) return NULL;
  char key[1024]; size_t k = 0;
  while (*path == '/' || *path == '\\') path++;
  for (size_t i = 0; path[i] && k + 1 < sizeof(key); i++)
    key[k++] = path[i] == '\\' ? '/' : (char)tolower((unsigned char)path[i]);
  key[k] = '\0';
  size_t lo = 0, hi = s_fdRomCount;
  while (lo < hi) {
    size_t mid = lo + (hi - lo) / 2;
    int cmp = strcmp(s_fdRomEntries[mid].path, key);
    if (cmp == 0) return FD_RomOpenRaw(s_fdRomEntries[mid].off, s_fdRomEntries[mid].size);
    if (cmp < 0) lo = mid + 1; else hi = mid;
  }
  return NULL;
}

int FD_RomRawRead(unsigned off, void *buf, unsigned len) {
  pthread_once(&s_fdRomOnce, FD_RomInit);
  if (s_fdRomFd < 0 || !buf || (unsigned long long)off + len > s_fdRomFileSize) return 0;
  return pread(s_fdRomFd, buf, len, (off_t)off) == (ssize_t)len;
}
#endif
'''


def patch_fs_file_c(libntr_dir):
    p = os.path.join(libntr_dir, "libraries", "fs", "src", "fs_file.c")
    insert_before(p, "BOOL FS_OpenFileDirect (", FD_ROM_FS_C + "\n", "FULLDEX_ROM_FS")
    insert_after(p, '\t\tp_file->pcFilePtr = fopen("header.bin", "rb");\n',
                 '\t\tif (p_file->pcFilePtr == NULL) p_file->pcFilePtr = FD_RomOpenRaw(0, 0x4000);\n',
                 "FD_RomOpenRaw(0, 0x4000)")
    patch_once(p, '\tp_file->pcFilePtr = fopen(path, "rb");\n',
               '\tp_file->pcFilePtr = FD_RomOpen(path);\n\tif (p_file->pcFilePtr == NULL) p_file->pcFilePtr = fopen(path, "rb");\n',
               "FD_RomOpen(path)")


# ---------------------------------------------------------------------------
# Widescreen single layout + 3D projection/culling + G3 shader fog/alpha fix
# ---------------------------------------------------------------------------
def patch_g3_clip_w(path):
    # Before truncation, reject only primitives wholly behind the eye. Masking
    # negative W to 24 bits projects a miniature map during the encounter zoom.
    insert_before(path, "    for(int i=0; i < numVerts; i++) {", """    bool behindEye = true;
    for (int i = 0; i < numVerts; ++i)
        if ((s32)mPolygonVerts[i].w > 0) behindEye = false;
    if (behindEye) return;

""", "bool behindEye")


def patch_widescreen_single(libntr_dir):
    sch = os.path.join(libntr_dir, "include", "simulator", "config", "sim_config.h")
    patch_once(sch, "    SIM_CONFIG_SCREEN_LAYOUT_LARGE /* One large screen and one small screen next to it */\n} SIM_config_screen_layout_type;",
               "    SIM_CONFIG_SCREEN_LAYOUT_LARGE,\n    SIM_CONFIG_SCREEN_LAYOUT_SINGLE\n} SIM_config_screen_layout_type;",
               "SIM_CONFIG_SCREEN_LAYOUT_SINGLE")
    scc = os.path.join(libntr_dir, "libraries", "sim", "src", "config", "sim_config.c")
    insert_after(scc, '        case SIM_CONFIG_SCREEN_LAYOUT_LARGE:\n            ret = "large";\n            break;\n',
                 '        case SIM_CONFIG_SCREEN_LAYOUT_SINGLE:\n            ret = "single";\n            break;\n',
                 "SIM_CONFIG_SCREEN_LAYOUT_SINGLE")
    insert_after(scc, '    } else if (strcmp(str, "large") == 0) {\n        ret = SIM_CONFIG_SCREEN_LAYOUT_LARGE;\n',
                 '    } else if (strcmp(str, "single") == 0) {\n        ret = SIM_CONFIG_SCREEN_LAYOUT_SINGLE;\n',
                 'strcmp(str, "single")')
    g3f = os.path.join(libntr_dir, "libraries", "sim", "src", "shaders", "g3_fragment.glsl")
    patch_once(g3f, "if( texture(myTexture, fragTexCoord).a < 0.05)",
               "if( texture(myTexture, fragTexCoord).a < (4.0 / 255.0))", "4.0 / 255.0")
    patch_once(g3f,
               "                float interpolationFactor = (fogDepthBoundary[foundIdx-1] - coords.z) / (fogDepthBoundary[foundIdx] - fogDepthBoundary[foundIdx-1]);\n"
               "                fogFactor = (fogDensity[foundIdx - 1] * (interpolationFactor)) + (fogDensity[foundIdx] * (1.0-interpolationFactor));",
               "                float denom = max(1e-6, fogDepthBoundary[foundIdx] - fogDepthBoundary[foundIdx-1]);\n"
               "                fogFactor = mix(fogDensity[foundIdx - 1], fogDensity[foundIdx], clamp((coords.z - fogDepthBoundary[foundIdx-1]) / denom, 0.0, 1.0));",
               "float denom = max(1e-6")
    patch_g3_clip_w(os.path.join(libntr_dir, "libraries/sim/src/sim_g3_GlobalState.cpp"))
    for rel, old, new, mark in (
        ("libraries/sim/src/sim_g3_GlobalState.cpp",
         "        glVerts[i].x = screenX;\n        glVerts[i].y = screenY;",
         "        const float fdWs = g_fdWideScale.load(std::memory_order_relaxed);\n"
         "        glVerts[i].x = screenX / (fdWs > 1.0f ? fdWs : 1.0f);\n        glVerts[i].y = screenY;",
         "screenX / (fdWs"),
        ("libraries/sim/src/sim_g3_CommandHandler.cpp",
         "    for(int i=0; i < 8; i++) {\n        calculateVtxFx(&cube[i][0], &cube[i][1], &cube[i][2], &cube[i][3]);\n    }",
         "    const float fdWsRaw = g_fdWideScale.load(std::memory_order_relaxed);\n"
         "    const float ws = fdWsRaw > 1.0f ? fdWsRaw : 1.0f;\n"
         "    for(int i=0; i < 8; i++) {\n        calculateVtxFx(&cube[i][0], &cube[i][1], &cube[i][2], &cube[i][3]);\n"
         "        if (ws > 1.0f) cube[i][0] = (fx32)((float)cube[i][0] / ws);\n    }",
         "cube[i][0] / ws"),
    ):
        fp = os.path.join(libntr_dir, rel)
        insert_before(fp, "namespace SIM::G3 {\n", '#include <atomic>\nextern std::atomic<float> g_fdWideScale;\n', "extern std::atomic<float> g_fdWideScale;")
        patch_once(fp, old, new, mark)


# ---------------------------------------------------------------------------
# Input: multi-controller SDL_GameController, touch persistence, playback keys
# ---------------------------------------------------------------------------
def patch_sim_input_cpp(libntr_dir):
    si = os.path.join(libntr_dir, "libraries", "sim", "src", "sim_Input.cpp")
    insert_before(si, "namespace SIM::Input {\n", """#if defined(FD_TOUCHPAD)
#include "fd_view.h"
#include "native_playback.h"
extern "C" void FD_MenuToggle(void) __attribute__((weak));
#endif
""", "native_playback.h")
    insert_after(si, "namespace SIM::Input {\n", """#if defined(SDK_BUILD_ANDROID) || defined(SDK_BUILD_IOS)
struct FdPad { SDL_GameController *gc; SDL_JoystickID id; unsigned btn, stick; bool ff; FastForwardTrigger triggers[2]; };
static FdPad s_fdPads[8];
static int s_fdJoyCount = -1;
static unsigned s_fdPadApplied = 0;
static bool s_fdFastKey, s_fdCapKey, s_fdFastTouch;
static FdPad *FD_PadFor(SDL_JoystickID id) {
  for (FdPad &p : s_fdPads) if (p.gc && p.id == id) return &p;
  return nullptr;
}
static void FD_ApplyControllerMask() {
  unsigned want = 0;
  for (const FdPad &p : s_fdPads) if (p.gc) want |= p.btn | p.stick;
  const unsigned diff = want ^ s_fdPadApplied;
  for (int b = 0; b < 12; b++) {
    if (!((diff >> b) & 1u)) continue;
    const u16 m = (u16)(1u << b);
    vu16 *reg = b < 10 ? &s_reg_PAD_KEYINPUT : (vu16 *)HW_BUTTON_XY_BUF;
    *reg = ((want >> b) & 1u) ? (u16)(*reg & ~m) : (u16)(*reg | m);
  }
  s_fdPadApplied = want;
}
static void FD_FastForwardUpdate() {
  bool held = s_fdFastKey || s_fdCapKey || s_fdFastTouch;
  for (const FdPad &p : s_fdPads) held |= p.ff;
  NativePlayback::Current().Input(held);
}
static void FD_FastForwardCapKey(bool down) { s_fdCapKey = down; FD_FastForwardUpdate(); }
extern "C" void FD_FastTouch(bool down) { s_fdFastTouch = down; FD_FastForwardUpdate(); }
extern "C" void FD_ReleaseInputs(bool focusLost) {
  if (focusLost) s_fdFastKey = s_fdCapKey = false;
  s_fdFastTouch = false;
  for (FdPad &p : s_fdPads) {
    if (focusLost) { p.ff = false; p.triggers[0] = p.triggers[1] = {}; }
    p.btn = p.stick = 0;
  }
  FD_ApplyControllerMask();
  FD_FastForwardUpdate();
}
static void FD_ControllerInput(FdPad *pad, int input, bool down) {
  if (!pad) return;
  const auto &cfg = NativePlayback::Current();
  const int action = cfg.PadAction(input);
  if (action == Controls::FAST) { pad->ff = down; FD_FastForwardUpdate(); }
  else if (action == Controls::MENU && down) { if (FD_MenuToggle) FD_MenuToggle(); }
  else if (action == Controls::SWAP && down && !cfg.paused) { if (FD_ToggleBottomOverlay) FD_ToggleBottomOverlay(); }
  else if (action >= Controls::A && action <= Controls::RIGHT && !cfg.paused) {
    static const unsigned bits[] = {0, 1, 10, 11, 9, 8, 3, 2, 6, 7, 5, 4};
    const unsigned bit = 1u << bits[action];
    if (down) pad->btn |= bit; else pad->btn &= ~bit;
    if (down && (bit & 12) && (pad->btn & 12) == 12 && !(pad->btn & 768) && FD_MenuToggle) FD_MenuToggle();
    FD_ApplyControllerMask();
  }
}
#endif
""", "s_fdPads")
    insert_before(si, "  // Check Joysticks\n  if (sSDLJoystick == NULL && SDL_NumJoysticks() >= 1) {", """#if defined(SDK_BUILD_ANDROID) || defined(SDK_BUILD_IOS)
  {
    bool lost = false;
    for (FdPad &p : s_fdPads) {
      if (p.gc && !SDL_GameControllerGetAttached(p.gc)) { SDL_GameControllerClose(p.gc); p = FdPad(); lost = true; }
    }
    if (lost) { FD_FastForwardUpdate(); FD_ApplyControllerMask(); }
    const int joys = SDL_NumJoysticks();
    if (joys != s_fdJoyCount || lost) {
      s_fdJoyCount = joys;
      if (!SDL_WasInit(SDL_INIT_GAMECONTROLLER)) SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER);
      SDL_GameControllerEventState(SDL_ENABLE);
      for (int ji = 0; ji < joys; ji++) {
        if (!SDL_IsGameController(ji) || FD_PadFor(SDL_JoystickGetDeviceInstanceID(ji))) continue;
        for (FdPad &p : s_fdPads) {
          if (p.gc) continue;
          if ((p.gc = SDL_GameControllerOpen(ji))) {
            p.id = SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(p.gc));
            ImGui_ImplSDL2_SetGamepadMode(ImGui_ImplSDL2_GamepadMode_AutoAll);
          }
          break;
        }
      }
    }
  }
  if (0)
#endif
""", "SDL_GameControllerOpen(ji)")
    patch_once(si, "  bool touchDown = false;\n  int touchX, touchY = 0;\n  int windowHeight, windowWidth = 0;",
               "  static bool touchDown = false;\n  static int s_fdTouchHold = 0, touchX = 0, touchY = 0;\n  int windowHeight = 0, windowWidth = 0;",
               "s_fdTouchHold")
    insert_before(si, "    if (Event.type == SDL_JOYBUTTONDOWN) {", """#if defined(SDK_BUILD_ANDROID) || defined(SDK_BUILD_IOS)
    if (Event.type == SDL_CONTROLLERBUTTONDOWN || Event.type == SDL_CONTROLLERBUTTONUP) {
      if (Event.cbutton.button <= SDL_CONTROLLER_BUTTON_DPAD_RIGHT)
        FD_ControllerInput(FD_PadFor(Event.cbutton.which), Event.cbutton.button, Event.type == SDL_CONTROLLERBUTTONDOWN);
    }
    if (Event.type == SDL_CONTROLLERAXISMOTION) {
      FdPad *pad = FD_PadFor(Event.caxis.which);
      if (pad && (Event.caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERLEFT || Event.caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERRIGHT)) {
        const int idx = Event.caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERRIGHT;
        auto &tr = pad->triggers[idx];
        const bool was = tr.held;
        if (tr.Update(Event.caxis.value / 32767.0f) != was) FD_ControllerInput(pad, Controls::IN_LT + idx, tr.held);
      } else if (pad && (Event.caxis.axis == SDL_CONTROLLER_AXIS_LEFTX || Event.caxis.axis == SDL_CONTROLLER_AXIS_LEFTY)) {
        const bool horiz = Event.caxis.axis == SDL_CONTROLLER_AXIS_LEFTX;
        const unsigned neg = horiz ? (1u << 5) : (1u << 6), pos = horiz ? (1u << 4) : (1u << 7);
        pad->stick &= ~(neg | pos);
        if (Event.caxis.value > 10000) pad->stick |= pos;
        else if (Event.caxis.value < -10000) pad->stick |= neg;
        FD_ApplyControllerMask();
      }
    }
#else
""", "FD_PadFor(Event.cbutton.which)")
    insert_before(si, "    if (Event.type == SDL_MOUSEBUTTONDOWN || Event.type == SDL_FINGERDOWN) {", "#endif\n",
                  "#endif\n    if (Event.type == SDL_MOUSEBUTTONDOWN || Event.type == SDL_FINGERDOWN)")
    insert_after(si, "      if(Event.type == SDL_FINGERDOWN) {\n        touchDown = true;\n",
                 "        s_fdTouchHold = 4;\n", "s_fdTouchHold = 4;")
    wrap_once(si, "  if (x >= touchPanelCoords[0] && x <= touchPanelCoords[2] &&\n"
              "      y >= touchPanelCoords[1] && y <= touchPanelCoords[3]) {",
              """#if defined(SDK_BUILD_NX) || defined(SDK_BUILD_OUNCE) || defined(FD_TOUCHPAD)
  if (touchDown || s_fdTouchHold > 0) {
    s_tpData.validity = 0; s_tpData.touch = 1;
    if (!touchDown && s_fdTouchHold > 0) s_fdTouchHold--;
  } else if (!sTouchButtonDown) { s_tpData.validity = 0; s_tpData.touch = 0; }
#endif
  if (simConfig->screenLayout == SIM_CONFIG_SCREEN_LAYOUT_SINGLE) {
#if defined(FD_TOUCHPAD)
    int dsX = 0, dsY = 0;
    if (s_tpData.touch && FD_Merged_MapTouch(x, y, windowWidth, windowHeight, &dsX, &dsY)) {
      s_tpData.x = (u16)dsX; s_tpData.y = (u16)dsY;
    } else { s_tpData.validity = 0; s_tpData.touch = 0; }
#endif
  } else if (touchPanelCoords[2] > touchPanelCoords[0] && touchPanelCoords[3] > touchPanelCoords[1] &&
""", "", "s_fdTouchHold--;")
    patch_once(si, "  } else if (touchPanelCoords[2] > touchPanelCoords[0] && touchPanelCoords[3] > touchPanelCoords[1] &&\n  if (",
               "  } else if (touchPanelCoords[2] > touchPanelCoords[0] && touchPanelCoords[3] > touchPanelCoords[1] &&\n      ",
               "touchPanelCoords[3] > touchPanelCoords[1] &&\n      x >=")
    insert_before(si, "    if (Event.type == SDL_KEYDOWN) {\n      int keyRead = Event.key.keysym.sym;",
                  """    if ((Event.type == SDL_KEYDOWN || Event.type == SDL_KEYUP) &&
        Event.key.keysym.scancode != SDL_SCANCODE_UNKNOWN &&
        Event.key.keysym.scancode == NativePlayback::Current().controls.Key(Controls::FAST)) {
      s_fdFastKey = Event.type == SDL_KEYDOWN;
      FD_FastForwardUpdate();
      continue;
    }
""", "s_fdFastKey = Event.type")
    patch_once(si, "      } else if(keyRead == simConfig->padSettings.frameCapKey) {\n"
               "        SIM_SetFastForward(true);\n        SDL_GL_SetSwapInterval(0);\n      }",
               "      } else if(keyRead == simConfig->padSettings.frameCapKey) { FD_FastForwardCapKey(1); }",
               "FD_FastForwardCapKey(1)")
    patch_once(si, "      } else if(keyRead == simConfig->padSettings.frameCapKey) {\n"
               "        SIM_SetFastForward(false);\n        SDL_GL_SetSwapInterval(simConfig->vsyncInterval);\n      }",
               "      } else if(keyRead == simConfig->padSettings.frameCapKey) { FD_FastForwardCapKey(0); }",
               "FD_FastForwardCapKey(0)")


# ---------------------------------------------------------------------------
# sim_main.cpp: wide view, repeat frames, playback schedule, FF budget, clock keeper, audio driver
# ---------------------------------------------------------------------------
SIM_MAIN_HELPERS = r"""
#include "fd_view.h"
#include "native_playback.h"
#include <atomic>
#include <errno.h>
#include <time.h>
#ifdef __ANDROID__
#include <dlfcn.h>
#include <pthread.h>
#include <sched.h>
#include <unistd.h>
#endif
static int s_fdG3Width = SIM_NDS_SCREEN_WIDTH, s_fdG3Scale = 1, s_fdViewNow = 0;
static std::atomic<int> s_fdRepeatVBlank{0};
static bool s_fdLate = false;
static unsigned s_fdVBlankCount = 0;
static u64 s_fdFfWindow = 0, s_fdFfShowDue = 0, s_fdFfVBlanks = 0, s_fdFfPictures = 0;
extern "C" int FD_IsSingleLayout(void) { return s_SIM_config.screenLayout == SIM_CONFIG_SCREEN_LAYOUT_SINGLE ? 1 : 0; }
extern "C" int FD_ViewDrawing(void) { return s_fdViewNow; }
extern "C" void FD_RepeatNextVBlank(void) { s_fdRepeatVBlank.store(1, std::memory_order_release); }
extern "C" unsigned FD_VBlankCount(void) { return s_fdVBlankCount; }
extern "C" unsigned long long FD_Now(void) {
  struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t);
  return (unsigned long long)t.tv_sec * 1000000000ull + (unsigned long long)t.tv_nsec;
}
extern "C" unsigned long long g_fdProfNs[32];
unsigned long long g_fdProfNs[32];
extern "C" void FD_ProfAdd(int i, unsigned long long ns) { if (i >= 0 && i < 32) g_fdProfNs[i] += ns; }
static bool FD_FastForwardShowPicture(u64 now, bool full, bool capture) {
  if (!full && !capture) return false;
  if (now < s_fdFfShowDue) { if (!capture) return false; s_fdFfPictures++; return true; }
  s_fdFfPictures++;
  s_fdFfShowDue += 55000000ull;
  if (s_fdFfShowDue <= now) s_fdFfShowDue = now + 55000000ull;
  return true;
}
#ifdef __ANDROID__
/* Prefer Android ADPF (APerformanceHintManager) when available; legacy CPU-7 spin is opt-in via FULLDEX_CLOCK_KEEPER=1. */
static std::atomic<int> s_fdKeeperWant{0};
static std::atomic<uint64_t> s_fdKeeperTickNs{0};
static void *FdClockKeeper(void *) {
  cpu_set_t set; CPU_ZERO(&set); CPU_SET(7, &set);
  if (sched_setaffinity(0, sizeof(set), &set) != 0) return nullptr;
  for (;;) {
    if (!s_fdKeeperWant.load(std::memory_order_relaxed) ||
        FD_Now() - s_fdKeeperTickNs.load(std::memory_order_relaxed) > 500000000ull) {
      const struct timespec pause = {0, 20000000};
      nanosleep(&pause, nullptr);
    }
  }
}
typedef void *(*FdAdpfGetMgrFn)(void);
typedef void *(*FdAdpfCreateFn)(void *, const int32_t *, size_t, int64_t);
typedef int (*FdAdpfReportFn)(void *, int64_t);
static void *s_fdAdpfSession = nullptr;
static FdAdpfReportFn s_fdAdpfReport = nullptr;
static bool s_fdKeeperUseSpin = false;
static void FdStartClockKeeper(void) {
  const char *env = getenv("FULLDEX_CLOCK_KEEPER");
  if (env && !strcmp(env, "1")) {
    s_fdKeeperUseSpin = true;
    pthread_t t;
    if (pthread_create(&t, nullptr, FdClockKeeper, nullptr) == 0) pthread_detach(t);
    return;
  }
  void *lib = dlopen("libandroid.so", RTLD_NOW | RTLD_LOCAL);
  if (!lib) return;
  auto getMgr = (FdAdpfGetMgrFn)dlsym(lib, "APerformanceHint_getManager");
  auto create = (FdAdpfCreateFn)dlsym(lib, "APerformanceHint_createSession");
  auto report = (FdAdpfReportFn)dlsym(lib, "APerformanceHint_reportActualWorkDuration");
  if (!getMgr || !create || !report) return;
  void *mgr = getMgr();
  if (!mgr) return;
  const int32_t tid = (int32_t)gettid();
  s_fdAdpfSession = create(mgr, &tid, 1, 16666667ll);
  if (s_fdAdpfSession) s_fdAdpfReport = report;
}
#endif
"""


def patch_sim_main_cpp(libntr_dir):
    p = os.path.join(libntr_dir, "libraries", "sim", "src", "sim_main.cpp")
    insert_before(p, "void SIM_SetInternalResolution(int internalRes) {\n", SIM_MAIN_HELPERS, "s_fdViewNow")
    patch_once(p,
               "void SIM_SetInternalResolution(int internalRes) {\n"
               "  glBindTexture(GL_TEXTURE_2D, g3RenderTextureId);\n"
               "  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8,\n"
               "               SIM_NDS_SCREEN_WIDTH * s_SIM_config.internalResolutionScale,\n"
               "               SIM_NDS_SCREEN_HEIGHT * 2 * s_SIM_config.internalResolutionScale,\n"
               "               0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);\n\n"
               "  glBindRenderbuffer(GL_RENDERBUFFER, g3RenderBufferId);\n"
               "  glRenderbufferStorage(\n"
               "      GL_RENDERBUFFER, GL_DEPTH24_STENCIL8,\n"
               "      SIM_NDS_SCREEN_WIDTH * s_SIM_config.internalResolutionScale,\n"
               "      SIM_NDS_SCREEN_HEIGHT * 2 * s_SIM_config.internalResolutionScale);\n}",
               "void SIM_SetInternalResolution(int internalRes) {\n"
               "  (void)internalRes;\n"
               "  s_fdG3Scale = s_SIM_config.internalResolutionScale > 0 ? s_SIM_config.internalResolutionScale : 1;\n"
               "  const float fdWs = g_fdWideScale.load(std::memory_order_relaxed);\n"
               "  s_fdG3Width = (int)(SIM_NDS_SCREEN_WIDTH * (fdWs > 1.0f ? fdWs : 1.0f) + 0.5f) * s_fdG3Scale;\n"
               "  glBindTexture(GL_TEXTURE_2D, g3RenderTextureId);\n"
               "  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, s_fdG3Width, SIM_NDS_SCREEN_HEIGHT * 2 * s_fdG3Scale, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);\n"
               "  glBindRenderbuffer(GL_RENDERBUFFER, g3RenderBufferId);\n"
               "  glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, s_fdG3Width, SIM_NDS_SCREEN_HEIGHT * 2 * s_fdG3Scale);\n}",
               "s_fdG3Width = (int)(SIM_NDS_SCREEN_WIDTH")
    insert_after(p, "static void DrawEngine(BOOL isSub);\n", """static void FdClearLayers(int isSub) {
  const u32 d = isSub ? s_reg_GXS_DB_DISPCNT : s_reg_GX_DISPCNT;
  const int top = (s_reg_GX_POWCNT >> 15) ? !isSub : isSub;
  u8 *bg[4] = { isSub ? bg0stex : bg0tex, isSub ? bg1stex : bg1tex, isSub ? bg2stex : bg2tex, isSub ? bg3stex : bg3tex };
  const size_t half = (size_t)4 * SIM_NDS_SCREEN_WIDTH * SIM_NDS_SCREEN_HEIGHT;
  for (int b = 0; b < 4; b++) if ((d >> (8 + b)) & 1) memset(bg[b] + (top ? half : 0), 0, half);
}
""", "FdClearLayers")
    insert_before(p, "  // write all OAMs to the textures based on their priorities\n", """  if (s_fdViewNow) {
    FdEngineLayers fe = {};
    fe.topScreen = dispSel ? !isSub : isSub;
    fe.dispcnt = dispcnt;
    fe.bgcnt[0] = bg0cnt; fe.bgcnt[1] = bg1cnt; fe.bgcnt[2] = bg2cnt; fe.bgcnt[3] = bg3cnt;
    fe.bldcnt = isSub ? s_reg_G2S_DB_BLDCNT : s_reg_G2_BLDCNT;
    fe.bldalpha = isSub ? s_reg_G2S_DB_BLDALPHA : s_reg_G2_BLDALPHA;
    fe.bldy = isSub ? s_reg_G2S_DB_BLDY : s_reg_G2_BLDY;
    fe.masterBright = isSub ? s_reg_GXS_DB_MASTER_BRIGHT : s_reg_GX_MASTER_BRIGHT;
    fe.winin = isSub ? s_reg_G2S_DB_WININ : s_reg_G2_WININ;
    fe.winout = isSub ? s_reg_G2S_DB_WINOUT : s_reg_G2_WINOUT;
    fe.win0h = isSub ? s_reg_G2S_DB_WIN0H : s_reg_G2_WIN0H;
    fe.win0v = isSub ? s_reg_G2S_DB_WIN0V : s_reg_G2_WIN0V;
    fe.win1h = isSub ? s_reg_G2S_DB_WIN1H : s_reg_G2_WIN1H;
    fe.win1v = isSub ? s_reg_G2S_DB_WIN1V : s_reg_G2_WIN1V;
    fe.backdrop = backdropColor;
    u8 *fdBg[4] = { isSub ? bg0stex : bg0tex, isSub ? bg1stex : bg1tex, isSub ? bg2stex : bg2tex, isSub ? bg3stex : bg3tex };
    for (int b = 0; b < 4; b++) fe.bg[b] = bgEnabled[b] ? fdBg[b] : NULL;
    fe.obj[0] = isSub ? oam0sTex : oam0Tex; fe.obj[1] = isSub ? oam1sTex : oam1Tex;
    fe.obj[2] = isSub ? oam2sTex : oam2Tex; fe.obj[3] = isSub ? oam3sTex : oam3Tex;
    fe.objWin = isSub ? objWindowsTex : objWindowTex;
    const u32 fdOfs[4] = { isSub ? s_reg_G2S_DB_BG0OFS : s_reg_G2_BG0OFS, isSub ? s_reg_G2S_DB_BG1OFS : s_reg_G2_BG1OFS,
                           isSub ? s_reg_G2S_DB_BG2OFS : s_reg_G2_BG2OFS, isSub ? s_reg_G2S_DB_BG3OFS : s_reg_G2_BG3OFS };
    for (int b = 0; b < 4; b++) { fe.hofs[b] = fdOfs[b] & 0x1FF; fe.vofs[b] = (fdOfs[b] >> 16) & 0x1FF; }
    fe.bgVram = isSub ? s_HW_DB_BG_VRAM : s_HW_BG_VRAM; fe.bgVramSize = isSub ? sizeof(s_HW_DB_BG_VRAM) : sizeof(s_HW_BG_VRAM);
    fe.objVram = isSub ? s_HW_DB_OBJ_VRAM : s_HW_OBJ_VRAM; fe.objVramSize = isSub ? sizeof(s_HW_DB_OBJ_VRAM) : sizeof(s_HW_OBJ_VRAM);
    fe.bgPltt = isSub ? s_HW_DB_BG_PLTT : s_HW_BG_PLTT; fe.objPltt = isSub ? s_HW_DB_OBJ_PLTT : s_HW_OBJ_PLTT;
    fe.oam = isSub ? s_HW_DB_OAM : s_HW_OAM;
    if (!isSub) {
      fe.dispcapcnt = &s_reg_GX_DISPCAPCNT; fe.lcdcVram = s_HW_LCDC_VRAM;
      fe.vramcnt[0] = s_reg_GX_VRAMCNT_A; fe.vramcnt[1] = s_reg_GX_VRAMCNT_B;
      fe.vramcnt[2] = s_reg_GX_VRAMCNT_C; fe.vramcnt[3] = s_reg_GX_VRAMCNT_D;
    }
    FD_ViewEngine(isSub, &fe);
#ifdef SDK_TRACY_ENABLE
    TracyCZoneEnd(ctx);
#endif
    return;
  }
""", "FD_ViewEngine(isSub, &fe);")
    insert_before(p, "  if (isSub) {\n    memset(oam0sTex, 0, sizeof(oam0sTex));", """  if (s_fdViewNow) { /* FD_OAM_PARTIAL_CLEAR */
    const int fdTop = dispSel ? !isSub : isSub;
    const size_t fdHalf = (size_t)4 * SIM_NDS_SCREEN_WIDTH * SIM_NDS_SCREEN_HEIGHT;
    u8 *fdOam[4] = { isSub ? oam0sTex : oam0Tex, isSub ? oam1sTex : oam1Tex, isSub ? oam2sTex : oam2Tex, isSub ? oam3sTex : oam3Tex };
    if (dispcnt & 0x1000) for (int o = 0; o < 4; o++) memset(fdOam[o] + (fdTop ? fdHalf : 0), 0, fdHalf);
    if (dispcnt & 0x8000) memset((isSub ? objWindowsTex : objWindowTex) + (fdTop ? fdHalf : 0), 0, fdHalf);
  } else """, "FD_OAM_PARTIAL_CLEAR")
    insert_before(p, "    // Scale the viewport to the correct aspect ratio and center it\n    switch (s_SIM_config.screenLayout) {",
                  "    g_fdWideScale.store(1.0f, std::memory_order_relaxed);\n", "g_fdWideScale.store(1.0f")
    insert_after(p, "    case SIM_CONFIG_SCREEN_LAYOUT_LARGE:\n      aspectRatio = 768.0f / 384.0f;\n      break;\n",
                 """    case SIM_CONFIG_SCREEN_LAYOUT_SINGLE:
      if (FD_ViewOn()) {
        g_fdWideScale.store(FD_ViewWideScale(windowWidth, windowHeight), std::memory_order_relaxed);
        aspectRatio = windowHeight > 0 ? (float)windowWidth / (float)windowHeight : (16.0f / 9.0f);
      } else { aspectRatio = 256.0f / 384.0f; }
      break;
""", "FD_ViewWideScale(windowWidth, windowHeight)")
    insert_after(p, "    case SIM_CONFIG_SCREEN_LAYOUT_SINGLE:\n"
                 "      if (FD_ViewOn()) {\n"
                 "        g_fdWideScale.store(FD_ViewWideScale(windowWidth, windowHeight), std::memory_order_relaxed);\n"
                 "        aspectRatio = windowHeight > 0 ? (float)windowWidth / (float)windowHeight : (16.0f / 9.0f);\n"
                 "      } else { aspectRatio = 256.0f / 384.0f; }\n      break;\n    }\n",
                 """    {
      int wantW = (int)(SIM_NDS_SCREEN_WIDTH * g_fdWideScale.load(std::memory_order_relaxed) + 0.5f) * (s_SIM_config.internalResolutionScale > 0 ? s_SIM_config.internalResolutionScale : 1);
      if (wantW != s_fdG3Width || s_SIM_config.internalResolutionScale != s_fdG3Scale)
        SIM_SetInternalResolution(s_SIM_config.internalResolutionScale);
    }
""", "wantW != s_fdG3Width")
    patch_once(p, "    // Draw MAIN engine\n    DrawEngine(FALSE);\n\n    // SUB engine\n    DrawEngine(TRUE);",
               """    if (s_SIM_config.screenLayout == SIM_CONFIG_SCREEN_LAYOUT_SINGLE && FD_ViewOn()) {
      s_fdViewNow = 1; DrawEngine(FALSE); DrawEngine(TRUE); s_fdViewNow = 0;
      FD_ViewFrame(windowWidth, windowHeight, g3FrameBuffer, s_fdG3Width, SIM_NDS_SCREEN_HEIGHT * 2 * s_fdG3Scale,
                   (s_reg_GX_POWCNT >> 15) != 0 ? 1 : 0, SIM::GUI::IsGameLogicPaused() ? 1 : 0);
    } else { DrawEngine(FALSE); DrawEngine(TRUE); }
    } /* FD_REPEAT_END */""", "FD_ViewFrame(windowWidth, windowHeight, g3FrameBuffer")
    patch_once(p,
               "      // 60 Fps\n      if (frameNs < 16600000) {\n"
               "        u64 frameTimeRemaining = 16600000 - frameNs;\n"
               "        u64 frameTimeRemainingMs = frameTimeRemaining / 1000000;\n"
               "        if (frameTimeRemainingMs > 1) {\n"
               "          SDL_Delay(frameTimeRemainingMs - 1);\n        }\n      }\n",
               """      static NativePlayback::Schedule schedule;
      const u64 fdNow = (u64)curTime.tv_sec * 1000000000ull + (u64)curTime.tv_nsec;
      const u64 fdDueNs = schedule.Deadline(fdNow, fdSpeed);
      s_fdLate = schedule.late;
      if (fdNow < fdDueNs) {
        struct timespec fdDue = { (time_t)(fdDueNs / 1000000000ull), (long)(fdDueNs % 1000000000ull) };
        while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &fdDue, NULL) == EINTR) {}
      }
""", "schedule.Deadline(fdNow")
    patch_once(p, "if (s_SIM_config.capFrameRate && !sFastForward) {",
               "if (s_SIM_config.capFrameRate || fdFf) {", "capFrameRate || fdFf")
    bg_clears = (
        "    memset(bgtex, 0,\n           sizeof(u8) * 4 * SIM_NDS_SCREEN_WIDTH * SIM_NDS_SCREEN_HEIGHT * 2);\n"
        "    memset(bg0tex, 0,\n           sizeof(u8) * 4 * SIM_NDS_SCREEN_WIDTH * SIM_NDS_SCREEN_HEIGHT * 2);\n"
        "    memset(bg1tex, 0,\n           sizeof(u8) * 4 * SIM_NDS_SCREEN_WIDTH * SIM_NDS_SCREEN_HEIGHT * 2);\n"
        "    memset(bg2tex, 0,\n           sizeof(u8) * 4 * SIM_NDS_SCREEN_WIDTH * SIM_NDS_SCREEN_HEIGHT * 2);\n"
        "    memset(bg3tex, 0,\n           sizeof(u8) * 4 * SIM_NDS_SCREEN_WIDTH * SIM_NDS_SCREEN_HEIGHT * 2);\n"
        "    memset(bg0stex, 0,\n           sizeof(u8) * 4 * SIM_NDS_SCREEN_WIDTH * SIM_NDS_SCREEN_HEIGHT * 2);\n"
        "    memset(bg1stex, 0,\n           sizeof(u8) * 4 * SIM_NDS_SCREEN_WIDTH * SIM_NDS_SCREEN_HEIGHT * 2);\n"
        "    memset(bg2stex, 0,\n           sizeof(u8) * 4 * SIM_NDS_SCREEN_WIDTH * SIM_NDS_SCREEN_HEIGHT * 2);\n"
        "    memset(bg3stex, 0,\n           sizeof(u8) * 4 * SIM_NDS_SCREEN_WIDTH * SIM_NDS_SCREEN_HEIGHT * 2);\n"
    )
    wrap_once(p, bg_clears, """    auto &play = NativePlayback::Current();
    static NativePlayback::SmartFast smart;
    const bool paused = SIM::GUI::IsGameLogicPaused();
    if (!paused) s_fdVBlankCount++;
    const unsigned fdEvents = paused ? 0u : g_fdPlaybackEvents.exchange(0u, std::memory_order_relaxed);
    const int fdSpeed = paused ? 1 : play.Speed(smart.Update(fdEvents));
    const bool fdFf = fdSpeed != 1;
    NativePlayback::gain.store(paused || (fdFf && play.ffMute) ? 0 : play.volume, std::memory_order_relaxed);
    if (fdFf != sFastForward) {
      SIM_SetFastForward(fdFf);
      SDL_GL_SetSwapInterval(fdFf ? 0 : s_SIM_config.vsyncInterval);
      fprintf(stderr, "[fdinput] fast forward %s (target %d, volume %d)\\n",
              fdFf ? "on" : "off", fdSpeed, NativePlayback::gain.load());
    }
    const bool fdViewOn = s_SIM_config.screenLayout == SIM_CONFIG_SCREEN_LAYOUT_SINGLE && FD_ViewOn() && !paused;
    const bool fdRepeatPending = s_fdRepeatVBlank.exchange(0, std::memory_order_acquire) != 0;
    bool fdFfSkip = false;
    if (fdFf) {
      const u64 fdFfNow = FD_Now();
      if (!s_fdFfWindow) s_fdFfWindow = s_fdFfShowDue = fdFfNow;
      s_fdFfVBlanks++;
      if (fdViewOn && !FD_FastForwardShowPicture(fdFfNow, !fdRepeatPending, (s_reg_GX_DISPCAPCNT & 0x80000000u) != 0))
        fdFfSkip = true;
    } else if (s_fdFfWindow) {
      s_fdFfWindow = s_fdFfShowDue = s_fdFfVBlanks = s_fdFfPictures = 0;
    }
    const bool fdRepeat = !fdFf && fdRepeatPending && fdViewOn && FD_ViewRepeat(windowWidth, windowHeight);
    const bool fdLateRepeat = fdRepeat && s_fdLate;
    if (!fdRepeat && !fdFfSkip) {
    if (s_SIM_config.screenLayout == SIM_CONFIG_SCREEN_LAYOUT_SINGLE && FD_ViewOn()) {
      FdClearLayers(0); FdClearLayers(1);
    } else {
""", "    }\n", "const bool fdLateRepeat =")
    patch_once(p, "    SDL_GL_SwapWindow(window);\n\n    if(sChangeInternalResAfterRender) {",
               "    if (!fdFfSkip && !fdLateRepeat) SDL_GL_SwapWindow(window);\n\n    if(sChangeInternalResAfterRender) {",
               "if (!fdFfSkip && !fdLateRepeat)")
    insert_after(p, "    sRenderFrameTime = frameNs;\n", """#ifdef __ANDROID__
    {
      static bool s_fdKeeperStarted = false;
      if (!s_fdKeeperStarted) { s_fdKeeperStarted = true; FdStartClockKeeper(); }
      const bool fdActive = !sFastForward && !SIM::GUI::IsGameLogicPaused();
      if (s_fdKeeperUseSpin) {
        s_fdKeeperWant.store(fdActive ? 1 : 0, std::memory_order_relaxed);
        s_fdKeeperTickNs.store((uint64_t)curTime.tv_sec * 1000000000ull + (uint64_t)curTime.tv_nsec, std::memory_order_relaxed);
      } else if (s_fdAdpfSession && s_fdAdpfReport && fdActive && frameNs > 0) {
        s_fdAdpfReport(s_fdAdpfSession, (int64_t)frameNs);
      }
    }
#endif
""", "FdStartClockKeeper()")
    insert_after(p, "    sFullFrameTime = frameNs;\n", """    if (s_fdFfWindow) {
      const u64 now = (u64)curTime.tv_sec * 1000000000ull + (u64)curTime.tv_nsec, el = now - s_fdFfWindow;
      if (el >= 2000000000ull) {
        static const bool fdFfLog = getenv("FULLDEX_PLAYBACK_LOG") != nullptr;
        if (fdFfLog) {
          const double rate = (double)s_fdFfVBlanks * 1e9 / (double)el;
          fprintf(stderr, "ff: %.0f game vblanks a second (%.2fx), %.1f pictures a second\\n",
                  rate, rate / 60.0, (double)s_fdFfPictures * 1e9 / (double)el);
        }
        s_fdFfWindow = now; s_fdFfVBlanks = s_fdFfPictures = 0;
      }
    }
""", "ff: %.0f game vblanks")
    s = rd(p)
    clr = "    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);\n    glClear(GL_DEPTH_BUFFER_BIT | GL_COLOR_BUFFER_BIT);\n"
    if "if (!fdFfSkip) {\n" + clr not in s:
        if s.count(clr) != 2:
            sys.exit(f"{p}: expected 2 backbuffer clears, found {s.count(clr)}")
        wr(p, s.replace(clr, "    if (!fdFfSkip) {\n" + clr + "    }\n"))
    insert_after(p, "    if(sChangeInternalResAfterRender) {\n", "      sChangeInternalResAfterRender = false;\n",
                 "if(sChangeInternalResAfterRender) {\n      sChangeInternalResAfterRender = false;")
    patch_once(p,
               "  // Setup 3D Viewport\n  if (s_reg_GX_POWCNT >> 15) {\n"
               "    glViewport(0, SIM_NDS_SCREEN_HEIGHT * s_SIM_config.internalResolutionScale,\n"
               "               SIM_NDS_SCREEN_WIDTH * s_SIM_config.internalResolutionScale,\n"
               "               SIM_NDS_SCREEN_HEIGHT * s_SIM_config.internalResolutionScale);\n  } else {\n"
               "    glViewport(0, 0,\n"
               "               SIM_NDS_SCREEN_WIDTH * s_SIM_config.internalResolutionScale,\n"
               "               SIM_NDS_SCREEN_HEIGHT * s_SIM_config.internalResolutionScale);\n  }",
               "  glViewport(0, (s_reg_GX_POWCNT >> 15) ? SIM_NDS_SCREEN_HEIGHT * s_fdG3Scale : 0, s_fdG3Width, SIM_NDS_SCREEN_HEIGHT * s_fdG3Scale);",
               "s_fdG3Width, SIM_NDS_SCREEN_HEIGHT * s_fdG3Scale")
    insert_before(p, "  SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_TIMER |\n           SDL_INIT_JOYSTICK);\n",
                  '#ifdef __ANDROID__\n  SDL_SetHint(SDL_HINT_AUDIODRIVER, "aaudio,openslES");\n#endif\n',
                  "SDL_HINT_AUDIODRIVER")
    patch_once(p, "int main(int argc, char *argv[]) {\n",
               'static void FD_LaunchEnv(int, char **) { (void)FD_ViewOn(); fprintf(stderr, "[native] start rom=%s save=%s\\n", getenv("FULLDEX_ROM") ? getenv("FULLDEX_ROM") : "(none)", getenv("FULLDEX_SAVE") ? getenv("FULLDEX_SAVE") : "(none)"); }\n'
               "int main(int argc, char *argv[]) {\n  FD_LaunchEnv(argc, argv); /* FULLDEX_LAUNCH */\n",
               "FULLDEX_LAUNCH")
    insert_after(p, "  if (!SIM_Config_LoadConfigFile(&s_SIM_config)) {\n",
                 "#if defined(SDK_BUILD_ANDROID) || defined(SDK_BUILD_IOS)\n"
                 "    s_SIM_config.screenLayout = SIM_CONFIG_SCREEN_LAYOUT_SINGLE;\n"
                 "    s_SIM_config.internalResolutionScale = 2;\n#endif\n",
                 "s_SIM_config.screenLayout = SIM_CONFIG_SCREEN_LAYOUT_SINGLE;")
    insert_before(p, "  if (romFile != NULL) {\n    // Read the fields of the struct",
                  '  if (romFile == NULL) { const char *fdRom = getenv("FULLDEX_ROM"); if (fdRom && *fdRom) romFile = fopen(fdRom, "rb"); }\n',
                  "if (fdRom && *fdRom) romFile = fopen")
    patch_once(p, "    SDL_GetWindowSize(window, &windowWidth, &windowHeight);",
               "#if defined(SDK_BUILD_ANDROID) || defined(SDK_BUILD_IOS)\n"
               "    SDL_GetWindowSizeInPixels(window, &windowWidth, &windowHeight);\n#else\n"
               "    SDL_GetWindowSize(window, &windowWidth, &windowHeight);\n#endif",
               "SDL_GetWindowSizeInPixels")
    insert_after(p, "  context = SDL_GL_CreateContext(window);\n",
                 '  if (!window || !context) fprintf(stderr, "[native] SDL window=%p context=%p err=%s\\n", (void *)window, (void *)context, SDL_GetError());\n',
                 "SDL window=%p context=%p")


# ---------------------------------------------------------------------------
# Audio gain, G3 lighting/stacks/keep/client verts, GX/G2/CRC32/G2D fixes & perf
# ---------------------------------------------------------------------------
def patch_audio(libntr_dir):
    p = os.path.join(libntr_dir, "libraries", "sim", "src", "sim_audio.cpp")
    if "native_playback.h" not in rd(p):
        wr(p, '#include "native_playback.h"\n' + rd(p))
    insert_after(p, "    blip_read_samples(s_BlipRight, tempbuf+1, avail, TRUE);\n",
                 "#ifdef __ANDROID__\n"
                 "    const int gain = NativePlayback::gain.load(std::memory_order_relaxed);\n"
                 "    if (gain != 100) for (int i = 0; i < avail * 2; ++i) tempbuf[i] = tempbuf[i] * gain / 100;\n"
                 "#endif\n", "NativePlayback::gain")


def patch_g3_fixes(libntr_dir):
    src = os.path.join(libntr_dir, "libraries", "sim", "src")
    # Keep last swapped 3D picture until the next 3D draw or empty swap
    sm = os.path.join(src, "sim_main.cpp")
    patch_once(sm,
               "void SIM_PostRenderVBlank() {\n  if (G3SIM_SwapBuffersCalledThisFrame()) {\n"
               "    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);\n    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);\n"
               "    G3SIM_ResetSwapBuffersCall();\n  }",
               "static bool s_fdG3Stale = false;\n"
               'extern "C" void FD_G3ClearStale(void) { if (!s_fdG3Stale) return; s_fdG3Stale = false; glClearColor(0,0,0,0); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT); }\n'
               "void SIM_PostRenderVBlank() {\n  if (G3SIM_SwapBuffersCalledThisFrame()) { s_fdG3Stale = true; G3SIM_ResetSwapBuffersCall(); }",
               "s_fdG3Stale")
    insert_before(sm, "void *SIM_Render(void *arg) {\n", 'extern "C" void FD_G3ClearStale(void);\n', 'extern "C" void FD_G3ClearStale(void);')
    insert_after(sm, "  g3State.FlushDrawCall();\n  g3State.DrawTransparentItems();\n",
                 "  if (G3SIM_SwapBuffersCalledThisFrame()) FD_G3ClearStale();\n", "FD_G3ClearStale();")
    glr = os.path.join(src, "sim_g3_GlRenderer.cpp")
    insert_before(glr, "namespace SIM::G3 {\n", 'extern "C" void FD_G3ClearStale(void);\n', "FD_G3ClearStale")
    insert_after(glr, "    size_t vertsCount = drawCall->GetRenderVertsCount();\n    if( vertsCount != 0 )\n    {\n",
                 "        FD_G3ClearStale();\n", "FD_G3ClearStale();")
    # Client-side vertex arrays on VAO 0 avoid per-draw Adreno buffer allocations
    patch_once(glr,
               "        glBindVertexArray(mVertexArray);\n        glBindBuffer(GL_ARRAY_BUFFER, mVertexBuffer);\n\n"
               "        if(mVertexBufferCount >= vertsCount) {\n"
               "            glBufferSubData(GL_ARRAY_BUFFER, 0, sizeof(RenderVertex) * vertsCount, drawCall->GetRenderVerts());\n"
               "        } else {\n"
               "            glBufferData(GL_ARRAY_BUFFER, sizeof(RenderVertex) * vertsCount, drawCall->GetRenderVerts(), GL_DYNAMIC_DRAW);\n"
               "            mVertexBufferCount = vertsCount;\n        }\n",
               "        const RenderVertex *fdVerts = drawCall->GetRenderVerts();\n"
               "        glBindVertexArray(0); glBindBuffer(GL_ARRAY_BUFFER, 0);\n"
               "        for (GLuint a = 0; a < 3; a++) glEnableVertexAttribArray(a);\n"
               "        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(RenderVertex), &fdVerts->x);\n"
               "        glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(RenderVertex), &fdVerts->s);\n"
               "        glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(RenderVertex), &fdVerts->r);\n",
               "fdVerts->x")
    insert_after(glr, "        glDrawArrays(GL_TRIANGLES, 0, vertsCount);\n",
                 "        for (GLuint a = 0; a < 3; a++) glDisableVertexAttribArray(a);\n", "a < 3; a++) glDisableVertexAttribArray")
    # Matrix stack bounds (32 position/vector entries, 1 projection/texture entry)
    hp = os.path.join(libntr_dir, "include", "simulator", "sim_g3_GlobalState.hpp")
    cp = os.path.join(src, "sim_g3_GlobalState.cpp")
    for old, mark in (("std::array<MtxFx44, 31> mPositionStack = {};", "32> mPositionStack"),
                      ("std::array<MtxFx44, 31> mVectorStack = {};", "32> mVectorStack")):
        patch_once(hp, old, old.replace("31", "32"), mark)
    c = rd(cp)
    if "& 31]" not in c:
        for old, new, n in (
            ("mPositionStack[mPositionVectorMatrixStackPointer]", "mPositionStack[mPositionVectorMatrixStackPointer & 31]", 2),
            ("mVectorStack[mPositionVectorMatrixStackPointer]", "mVectorStack[mPositionVectorMatrixStackPointer & 31]", 2),
            ("mProjectionStack[mProjectionMatrixStackPointer]", "mProjectionStack[0]", 2),
            ("mTextureStack[mTextureMatrixStackPointer]", "mTextureStack[0]", 2),
            ("        if(idx > mPositionStack.size()) {\n            return;\n        }\n", "        idx &= 31;\n", 2),
            ("        if(idx > mProjectionStack.size()) {\n            return;\n        }\n", "        idx = 0;\n", 2),
            ("        if(idx > mTextureStack.size()) {\n            return;\n        }\n", "        idx = 0;\n", 2),
        ):
            if c.count(old) != n:
                sys.exit(f"{cp}: expected {n} matches for {old[:40]!r}")
            c = c.replace(old, new)
        wr(cp, c)
    # DS 10-bit two's complement light vectors and normals
    ch = os.path.join(src, "sim_g3_CommandHandler.cpp")
    s = rd(ch)
    if "FdVec10" not in s:
        s = replace_span(s, ch, "void LightVector(u32 data)\n{", "\n}\n", """static inline float FdVec10(u32 v) { int x = (int)(v & 0x3FF); return (float)(x & 0x200 ? x - 0x400 : x) / 512.0f; }
void LightVector(u32 data) {
    auto& g3State = GetGlobalState();
    const float in[3] = { FdVec10(data), FdVec10(data >> 10), FdVec10(data >> 20) };
    const MtxFx44 m = g3State.GetVectorMatrix();
    g3State.SetLightVector((data >> 30) & 3, {
        in[0] * FX_FX32_TO_F32(m.m[0][0]) + in[1] * FX_FX32_TO_F32(m.m[1][0]) + in[2] * FX_FX32_TO_F32(m.m[2][0]),
        in[0] * FX_FX32_TO_F32(m.m[0][1]) + in[1] * FX_FX32_TO_F32(m.m[1][1]) + in[2] * FX_FX32_TO_F32(m.m[2][1]),
        in[0] * FX_FX32_TO_F32(m.m[0][2]) + in[1] * FX_FX32_TO_F32(m.m[1][2]) + in[2] * FX_FX32_TO_F32(m.m[2][2]) });""")
        s = replace_span(s, ch, "void Normal(u32 data)\n{", "\n}\n", """void Normal(u32 data) {
    auto& g3State = GetGlobalState();
    const float in[3] = { FdVec10(data), FdVec10(data >> 10), FdVec10(data >> 20) };
    const MtxFx44 m = g3State.GetVectorMatrix();
    float n[3];
    for (int j = 0; j < 3; j++) n[j] = in[0] * FX_FX32_TO_F32(m.m[0][j]) + in[1] * FX_FX32_TO_F32(m.m[1][j]) + in[2] * FX_FX32_TO_F32(m.m[2][j]);
    const auto em = g3State.GetEmissionColor(), sp = g3State.GetSpecularColor(), df = g3State.GetDiffuseColor(), am = g3State.GetAmbientColor();
    float col[3] = { em.r / 255.0f, em.g / 255.0f, em.b / 255.0f };
    const u8 lights = g3State.GetCurrentDrawCall()->GetPolygonAttr().lightFlag;
    for (int i = 0; i < 4; i++) {
        if (!((lights >> i) & 1)) continue;
        const auto lc = g3State.GetLightColor(i); const auto lv = g3State.GetLightVector(i);
        float dif = -(lv.x * n[0] + lv.y * n[1] + lv.z * n[2]); if (dif < 0) dif = 0;
        float sh = -((lv.x * 0.5f) * n[0] + (lv.y * 0.5f) * n[1] + ((lv.z - 1.0f) * 0.5f) * n[2]);
        sh = sh > 0 ? (sh * sh > 1 ? 1 : sh * sh) : 0;
        const float l[3] = { lc.r / 255.0f, lc.g / 255.0f, lc.b / 255.0f };
        const float sv[3] = { sp.r / 255.0f, sp.g / 255.0f, sp.b / 255.0f };
        const float dv[3] = { df.r / 255.0f, df.g / 255.0f, df.b / 255.0f };
        const float av[3] = { am.r / 255.0f, am.g / 255.0f, am.b / 255.0f };
        for (int c = 0; c < 3; c++) col[c] += l[c] * (sv[c] * sh + dv[c] * dif + av[c]);
    }
    g3State.SetVertexColor({ (u8)((col[0] > 1 ? 1 : col[0]) * 255), (u8)((col[1] > 1 ? 1 : col[1]) * 255), (u8)((col[2] > 1 ? 1 : col[2]) * 255) });""")
        wr(ch, s)
        patch_once(ch, "    if(setVtxColor) {\n        g3State.SetVertexColor(specularColor);\n    }\n",
                   "    (void)setVtxColor;\n", "(void)setVtxColor;")


def patch_gx_and_g2(libntr_dir, sub_root):
    # Unwrap main-engine BG0-2 charbase (512 KB BG VRAM, not 128 KB)
    bgc = os.path.join(libntr_dir, "libraries", "gx", "src", "gx_bgcnt.c")
    for bg, pre in (("0", "\n\t#ifndef SDK_BUILD_ARM\n"), ("1", "    #ifndef SDK_BUILD_ARM\n")):
        h = f"\tint baseBlock = 0x4000 * ((reg_G2_BG{bg}CNT & REG_G2_BG{bg}CNT_CHARBASE_MASK) >> REG_G2_BG{bg}CNT_CHARBASE_SHIFT);"
        patch_once(bgc, h + "\n" + pre + "    baseBlock = baseBlock & 131071;\n    #endif\n",
                   f"{h} /* BG{bg}_UNWRAPPED */\n", f"BG{bg}_UNWRAPPED")
    patch_once(bgc, "REG_G2_BG2CNT_CHARBASE_SHIFT;\n        #ifndef SDK_BUILD_ARM\n        blockID = blockID % 8;\n        #endif\n",
               "REG_G2_BG2CNT_CHARBASE_SHIFT; /* BG2_UNWRAPPED */\n", "BG2_UNWRAPPED")
    # Copy captured LCDC banks to BG VRAM when remapped
    vc = os.path.join(libntr_dir, "libraries", "gx", "src", "gx_vramcnt.c")
    insert_before(vc, "static void GX_VRAMCNT_SetLCDC_ (int lcdc)\n{\n", """#include <string.h>
extern u8 s_HW_BG_VRAM[0x80000], s_HW_LCDC_VRAM[0xA4000];
unsigned char g_fdCapturedBanks[4];
static void FdCapturedBanksToBg(void) {
  const u8 v[4] = { reg_GX_VRAMCNT_A, reg_GX_VRAMCNT_B, reg_GX_VRAMCNT_C, reg_GX_VRAMCNT_D };
  for (int n = 0; n < 4; n++) {
    if ((v[n] & 0x87) == 0x80 || !__atomic_exchange_n(&g_fdCapturedBanks[n], 0, __ATOMIC_ACQ_REL)) continue;
    if ((v[n] & 0x87) == 0x81) memcpy(s_HW_BG_VRAM + ((v[n] >> 3) & 3) * 0x20000, s_HW_LCDC_VRAM + n * 0x20000, 0x20000);
  }
}
""", "FdCapturedBanksToBg")
    insert_after(vc, "\tif (lcdc & GX_VRAM_LCDC_I)\n\t\treg_GX_VRAMCNT_I = (u8)GX_VRAMCNT_I_LCDC_0x068A0000;\n",
                 "\tFdCapturedBanksToBg();\n", "\tFdCapturedBanksToBg();")
    # sim_g2.cpp: direct-colour bitmap fix, skip GL uploads when view draws, fast text BG & OBJ lines
    g2 = os.path.join(libntr_dir, "libraries", "sim", "src", "sim_g2.cpp")
    patch_once(g2, "            if (color & 0x8000) {\n              u8 r;\n              u8 g;\n              u8 b;\n              SIM_u16ToRGB(pal[color], &r, &g, &b);",
               "            if (color & 0x8000) {\n              u8 r, g, b;\n              SIM_u16ToRGB(color & 0x7FFF, &r, &g, &b);", "color & 0x7FFF")
    insert_before(g2, "void G2SIM_DrawBG(u8 bgNum, u8 bgMode, u8 bg03D, u8 isSub) {\n",
                  'extern "C" int FD_ViewDrawing(void);\n', "FD_ViewDrawing")
    patch_once(g2, "  TracyCZone(ctx, 1);\n#endif\n  char zoneNameBuf[50] = {0};\n"
               '  snprintf(zoneNameBuf, 49, "G2SIM_DrawBG%s%d %s", isSub ? "S" : "", bgNum,\n'
               '           (bgNum == 0) && !isSub && bg03D ? "(3D)" : "");\n#ifdef SDK_TRACY_ENABLE\n',
               "  TracyCZone(ctx, 1);\n  char zoneNameBuf[50] = {0};\n"
               '  snprintf(zoneNameBuf, 49, "G2SIM_DrawBG%s%d %s", isSub ? "S" : "", bgNum,\n'
               '           (bgNum == 0) && !isSub && bg03D ? "(3D)" : "");\n',
               "TracyCZone(ctx, 1);\n  char zoneNameBuf")
    wrap_once(g2, "  glActiveTexture(GL_TEXTURE0 + s_bgTexUnits[bgNum]);\n"
              "  glBindTexture(GL_TEXTURE_2D, s_bgTextureId[bgNum]);\n\n"
              "  glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, SIM_NDS_SCREEN_WIDTH,\n"
              "                  SIM_NDS_SCREEN_HEIGHT * 2, GL_RGBA, GL_UNSIGNED_BYTE,\n"
              "                  (void *)bgTexBuf);\n",
              "  if (!FD_ViewDrawing()) {\n", "  }\n", "if (!FD_ViewDrawing())")
    insert_before(g2, "static void DrawBGLine_Text(u32 line, u32 bgnum, u8 mosaic, u8 isSub);\n",
                  "struct FdPx { u8 r, g, b, a; };\n"
                  "static inline void FdPlotColor(FdPx *line, u32 x, u16 c) {\n"
                  "  line[x] = { (u8)(((c & 31) * 527 + 23) >> 6), (u8)((((c >> 5) & 31) * 527 + 23) >> 6), (u8)((((c >> 10) & 31) * 527 + 23) >> 6), 255 };\n}\n",
                  "struct FdPx")
    insert_before(g2, "  u16 curtile;\n\n  u32 pixelsaddr;\n", """  const u8 fdWin0On = (dispcnt >> 13) & 1;
  u8 fdWinIn = 0, fdWinOut = 0, fdWinLeft = 0, fdWinRight = 0; bool fdWinLineIn = false;
  if (fdWin0On) {
    const u16 h = isSub ? s_reg_G2S_DB_WIN0H : s_reg_G2_WIN0H, v = isSub ? s_reg_G2S_DB_WIN0V : s_reg_G2_WIN0V;
    fdWinLeft = h >> 8; fdWinRight = h & 0xFF; fdWinLineIn = line >= (v >> 8) && line < (v & 0xFF);
    fdWinIn = ((isSub ? s_reg_G2S_DB_WININ : s_reg_G2_WININ) >> bgnum) & 1;
    fdWinOut = ((isSub ? s_reg_G2S_DB_WINOUT : s_reg_G2_WINOUT) >> bgnum) & 1;
  }
  const int fdTop = (s_reg_GX_POWCNT >> 15) ? !isSub : isSub;
  FdPx *fdLine = (FdPx *)pixelBuf + (size_t)(fdTop ? (SIM_NDS_SCREEN_HEIGHT * 2 - 1 - line) : (SIM_NDS_SCREEN_HEIGHT - 1 - line)) * SIM_NDS_SCREEN_WIDTH;
  u64 fdRow256 = 0; u32 fdRow16 = 0;
""", "fdRow256")
    text = rd(g2)
    if "FdPlotColor(fdLine" not in text:
        for shift, row, sz in ((3, "fdRow256", 8), (2, "fdRow16", 4)):
            for ind in ("      ", "        "):
                addr = f"\n{ind}    (((curtile & 0x0800) ? (7 - (yoff & 0x7)) : (yoff & 0x7)) << {shift});\n"
                if text.count(addr) != 1:
                    sys.exit(f"{g2}: expected 1 match for {addr!r}")
                text = text.replace(addr, addr + f"{ind}__builtin_memcpy(&{row}, &bgvram[pixelsaddr & bgvrammask], {sz});\n")
        win = "      const u8 windowPass = !fdWin0On || (fdWinLineIn && i >= fdWinLeft && i < fdWinRight ? fdWinIn : fdWinOut);\n"
        tile = "      u32 tilexoff = (curtile & 0x0400) ? (7 - (xpos & 0x7)) : (xpos & 0x7);"
        end = "      xoff++;\n    }"
        text = replace_span(text, g2, tile + "\n      if (tilexoff & 0x1)", end,
                            tile + "\n      color = (u8)(fdRow16 >> (4 * tilexoff)) & 0x0F;\n" + win +
                            "      if (color && windowPass) FdPlotColor(fdLine, i, curpal[color]);\n")
        text = replace_span(text, g2, "      // Determine if we are inside/outside the window, and if the current bg", end,
                            win + "      if (windowPass) { u32 tx = (curtile & 0x0400) ? (7 - (xpos & 0x7)) : (xpos & 0x7);\n"
                            "        if ((color = (u8)(fdRow256 >> (8 * tx)))) FdPlotColor(fdLine, i, curpal[color]); }\n")
        wr(g2, text)
    # Per-priority OAM bucketing and x-extent clipping
    insert_after(os.path.join(libntr_dir, "libraries", "sim", "include", "sim_g2.h"),
                 "void G2SIM_DrawOBJ( u32 line, u8 isSub, int bgnum );\n",
                 "void G2SIM_OBJNewFrame(u8 isSub);\nvoid G2SIM_DrawOBJLine(u32 line, u8 isSub);\n", "G2SIM_DrawOBJLine")
    insert_before(g2, "void G2SIM_DrawOBJ(u32 line, u8 isSub, int bgnum) {\n",
                  "static u8 s_fdObjBucket[2][4][128], s_fdObjCount[2][4];\n"
                  "void G2SIM_OBJNewFrame(u8 isSub) {\n"
                  "  u16 *oam = (u16 *)(isSub ? s_HW_DB_OAM : s_HW_OAM);\n"
                  "  for (int p = 0; p < 4; p++) s_fdObjCount[isSub][p] = 0;\n"
                  "  for (int s = 127; s >= 0; s--) { int p = (oam[s * 4 + 2] & 0x0C00) >> 10; s_fdObjBucket[isSub][p][s_fdObjCount[isSub][p]++] = (u8)s; }\n}\n",
                  "s_fdObjBucket")
    patch_once(g2, "  for (int sprnum = 127; sprnum >= 0; sprnum--) {\n    u16 *attrib = &oam[sprnum * 4];\n\n"
               "    if ((attrib[2] & 0x0C00) != bgnum) {\n      continue;\n    }",
               "  const u8 *fdS = s_fdObjBucket[isSub][bgnum >> 10];\n"
               "  for (int fdI = 0, fdN = s_fdObjCount[isSub][bgnum >> 10]; fdI < fdN; fdI++) {\n"
               "    int sprnum = fdS[fdI]; u16 *attrib = &oam[sprnum * 4];",
               "s_fdObjBucket[isSub][bgnum >> 10]")
    insert_before(g2, "void G2SIM_PlotPixel(", """void G2SIM_DrawOBJLine(u32 line, u8 isSub) {
  if (!(isSub ? s_SIM_DBG_OAMSenable : s_SIM_DBG_OAMenable)) return;
  if (!((isSub ? s_reg_GXS_DB_DISPCNT : s_reg_GX_DISPCNT) & 0x1000)) return;
  u16 *oam = (u16 *)(isSub ? s_HW_DB_OAM : s_HW_OAM), *objPltt = (u16 *)(isSub ? s_HW_DB_OBJ_PLTT : s_HW_OBJ_PLTT);
  u8 *objBufs[4] = { isSub ? oam0sTex : oam0Tex, isSub ? oam1sTex : oam1Tex, isSub ? oam2sTex : oam2Tex, isSub ? oam3sTex : oam3Tex };
  static const s32 sw[16] = {8,16,8,8,16,32,8,8,32,32,16,8,64,64,32,8}, sh[16] = {8,8,16,8,16,8,32,8,32,16,32,8,64,32,64,8};
  const int top = (s_reg_GX_POWCNT >> 15) ? !isSub : isSub;
  const size_t rowOfs = (size_t)(top ? (SIM_NDS_SCREEN_HEIGHT * 2 - 1 - line) : (SIM_NDS_SCREEN_HEIGHT - 1 - line)) * SIM_NDS_SCREEN_WIDTH;
  for (int bgnum = 0x0C00; bgnum >= 0; bgnum -= 0x0400) {
    const u8 *spr = s_fdObjBucket[isSub][bgnum >> 10];
    s32 minx = SIM_NDS_SCREEN_WIDTH, maxx = 0;
    for (int k = 0, n = s_fdObjCount[isSub][bgnum >> 10]; k < n; k++) {
      u16 *a = &oam[spr[k] * 4];
      if ((a[0] & 0x1000) && ((a[0] >> 10) & 3) != 2) { minx = 0; maxx = SIM_NDS_SCREEN_WIDTH; break; }
      u32 sp = (a[0] >> 14) | ((a[1] & 0xC000) >> 12);
      s32 bw = sw[sp] << ((a[0] & 0x200) != 0), bh = sh[sp] << ((a[0] & 0x200) != 0);
      if (((line - (a[0] & 0xFF)) & 0xFF) >= (u32)bh) continue;
      s32 xp = (s32)(a[1] << 23) >> 23;
      if (xp <= -bw) continue;
      if (xp < minx) minx = xp; if (xp + bw > maxx) maxx = xp + bw;
    }
    if (minx < 0) minx = 0; if (maxx > SIM_NDS_SCREEN_WIDTH) maxx = SIM_NDS_SCREEN_WIDTH;
    if (maxx <= minx) continue;
    memset(&OBJLine[isSub][minx], 0, (size_t)(maxx - minx) * sizeof(u32));
    memset(&OBJWindow[isSub][minx], 0, (size_t)(maxx - minx));
    G2SIM_DrawOBJ(line, isSub, bgnum);
    FdPx *row = (FdPx *)objBufs[bgnum >> 10] + rowOfs;
    for (int x = minx; x < maxx; x++) {
      if (u32 c = OBJLine[isSub][x] & 0xFF) FdPlotColor(row, x, objPltt[c]);
      if (OBJWindow[isSub][x]) FdPlotColor(row, x, 0x7FFF);
    }
  }
}
""", "void G2SIM_DrawOBJLine")
    sm = os.path.join(libntr_dir, "libraries", "sim", "src", "sim_main.cpp")
    t = rd(sm)
    if "G2SIM_OBJNewFrame(isSub);" not in t:
        wr(sm, replace_span(t, sm, "  for (int i = 0; i < SIM_NDS_SCREEN_HEIGHT; i++) {\n    for (int bgnum = 0x0C00; bgnum >= 0x0000; bgnum -= 0x0400) {",
                            "  int drawnOAMs = 0;",
                            "  G2SIM_OBJNewFrame(isSub);\n  for (int i = 0; i < SIM_NDS_SCREEN_HEIGHT; i++) G2SIM_DrawOBJLine(i, isSub);\n"))
    # Slicing-by-8 CRC32 for texture cache hashing
    crc = os.path.join(libntr_dir, "libraries", "sim", "src", "sim_crc32.c")
    insert_after(crc, '#include "simulator/sim_crc32.h"\n', "#include <string.h>\n", "<string.h>")
    patch_once(crc, "u32 SIM_crc32buf(u8 *buf, size_t len)\n{\n      u32 oldcrc32;\n\n      oldcrc32 = 0xFFFFFFFF;\n\n"
               "      for ( ; len; --len, ++buf)\n      {\n            oldcrc32 = UPDC32(*buf, oldcrc32);\n      }\n\n"
               "      return ~oldcrc32;\n      \n}",
               """static u32 s_fdCrc[8][256]; static int s_fdCrcInit;
u32 SIM_crc32buf(u8 *buf, size_t len) {
  if (!s_fdCrcInit) {
    for (int k = 0; k < 256; k++) s_fdCrc[0][k] = crc_32_tab[k];
    for (int i = 1; i < 8; i++) for (int k = 0; k < 256; k++) s_fdCrc[i][k] = (s_fdCrc[i - 1][k] >> 8) ^ crc_32_tab[s_fdCrc[i - 1][k] & 0xFF];
    s_fdCrcInit = 1;
  }
  u32 c = 0xFFFFFFFF;
  for (; len >= 8; buf += 8, len -= 8) {
    u32 w0, w1; memcpy(&w0, buf, 4); memcpy(&w1, buf + 4, 4); c ^= w0;
    c = s_fdCrc[7][c & 0xFF] ^ s_fdCrc[6][(c >> 8) & 0xFF] ^ s_fdCrc[5][(c >> 16) & 0xFF] ^ s_fdCrc[4][c >> 24] ^
        s_fdCrc[3][w1 & 0xFF] ^ s_fdCrc[2][(w1 >> 8) & 0xFF] ^ s_fdCrc[1][(w1 >> 16) & 0xFF] ^ s_fdCrc[0][w1 >> 24];
  }
  while (len--) c = UPDC32(*buf++, c);
  return ~c;
}""", "s_fdCrcInit")
    # libntrsystem: growable palette ring + deferred frees for unpacked G2D resources
    load = os.path.join(sub_root, "libntrsystem", "libraries", "g2d", "src", "load")
    ncl = os.path.join(load, "g2d_NCL_load.c")
    patch_once(ncl, "static u8 paletteDataOut[NCL_PALETTE_DATA_OUT_MAX][NCL_PALETTE_DATA_OUT_MAX_SIZE] = {0};\n",
               "#include <stdlib.h>\nstatic u8 *paletteDataOut[NCL_PALETTE_DATA_OUT_MAX];\nstatic u32 paletteDataOutSize[NCL_PALETTE_DATA_OUT_MAX];\n",
               "paletteDataOutSize")
    insert_before(ncl, "                tempBuf = (u8*)(paletteDataOut[curPaletteDataOut]);\n",
                  "                if (paletteDataOutSize[curPaletteDataOut] < pBinBlk->blockHeader.size) {\n"
                  "                    u32 sz = pBinBlk->blockHeader.size < NCL_PALETTE_DATA_OUT_MAX_SIZE ? NCL_PALETTE_DATA_OUT_MAX_SIZE : pBinBlk->blockHeader.size;\n"
                  "                    u8 *nbuf = (u8 *)malloc(sz);\n"
                  "                    if (!nbuf) return FALSE;\n"
                  "                    free(paletteDataOut[curPaletteDataOut]); paletteDataOut[curPaletteDataOut] = nbuf; paletteDataOutSize[curPaletteDataOut] = sz;\n                }\n",
                  "paletteDataOutSize[curPaletteDataOut] <")
    defer = "#include <stdlib.h>\nstatic void *s_fdDefer[256]; static unsigned s_fdDeferAt;\nstatic void FdDeferFree(void *p) { free(s_fdDefer[s_fdDeferAt]); s_fdDefer[s_fdDeferAt] = p; s_fdDeferAt = (s_fdDeferAt + 1) & 255; }\n"
    for fn, sig, old, new in (
        ("g2d_NOB_load.c", "static void WIN_FreeCellBank(NNSG2dCellDataBank * pCellBank)\n{", "free(pCellBank->pCellDataArrayHead);\n    free(pCellBank);",
         "FdDeferFree(pCellBank->pCellDataArrayHead);\n    FdDeferFree(pCellBank);"),
        ("g2d_NAN_load.c", "static void WIN_FreeAnimBank(NNSG2dAnimBankData * pAnimBank)\n{", "free(pAnimBank->pSequenceArrayHead);\n    free(pAnimBank->pFrameArrayHead);\n    free(pAnimBank);",
         "FdDeferFree(pAnimBank->pSequenceArrayHead);\n    FdDeferFree(pAnimBank->pFrameArrayHead);\n    FdDeferFree(pAnimBank);"),
        ("g2d_NCG_load.c", "static void WIN_FreeCharData(NNSG2dCharacterData * pCharData)\n{", "free(pCharData);", "FdDeferFree(pCharData);"),
    ):
        fp = os.path.join(load, fn)
        insert_before(fp, sig, defer, "FdDeferFree")
        patch_once(fp, old, new, "FdDeferFree(p")


def patch_sim_gui_cpp(libntr_dir):
    p = os.path.join(libntr_dir, "libraries", "sim", "src", "sim_gui.cpp")
    insert_after(p, '#include "gui_utils.hpp"\n',
                 '#include <simulator/config/sim_config.h>\nextern SIM_config_type s_SIM_config;\n'
                 'extern "C" void FD_ToggleBottomOverlay(void);\nextern "C" int FD_BottomOverlayOn(void);\n'
                 'static ImFont *s_fdFont = nullptr;\n#include "native_menu.h"\n'
                 'static bool &s_fdMenuOpen = NativeMenu::menu.open;\n'
                 'static void FD_MenuSet(bool open) { NativeMenu::Open(open); }\n'
                 'extern "C" void FD_MenuToggle(void) { NativeMenu::Open(!s_fdMenuOpen); }\n'
                 'static void FD_MenuDraw() {}\n',
                 "native_menu.h")
    insert_after(p, "void Main() {\n", "    FD_MenuDraw(); /* FULLDEX_MENU */\n", "FULLDEX_MENU")
    insert_after(p, "bool ProcessEvent(SDL_Event * event) {\n",
                 "    if (NativeMenu::Event(*event)) return true;\n", "NativeMenu::Event(")
    insert_before(p, "    ImGui::Render();", "    NativeMenu::Draw();\n", "NativeMenu::Draw();")


def patch_rpv_uniform_cache(libntr_dir):
    cache = ('#include <string.h>\nstatic GLint FD_RpvUniformLoc(GLuint prog, const char *name) {\n'
             '  static struct { GLuint prog; const char *name; GLint loc; } c[64]; static int n;\n'
             '  for (int i = 0; i < n; i++) if (c[i].prog == prog && (c[i].name == name || !strcmp(c[i].name, name))) return c[i].loc;\n'
             '  const GLint loc = glGetUniformLocation(prog, name); if (n < 64) c[n++] = {prog, name, loc}; return loc;\n}\n')
    src = os.path.join(libntr_dir, "libraries", "sim", "src")
    for name, anchor in (("g3_draw.cpp", "#include <simulator/sim_crc32.h>\n"),
                         ("sim_g3_GlRenderer.cpp", "#include <simulator/sim_crc32.h>\n"),
                         ("sim_main.cpp", "#include <simulator/sim_opengl.h>\n")):
        p = os.path.join(src, name)
        s = rd(p)
        if "FD_RpvUniformLoc" in s:
            continue
        if name == "sim_g3_GlRenderer.cpp":
            s, count = re.subn(r"glProgramUniform(1i|1fv|4f)\(mShaderProgramId, ", r"glUniform\1(", s)
            if count != 8:
                sys.exit(f"{p}: expected 8 current-program uniforms, found {count}")
        s = s.replace("glGetUniformLocation(", "FD_RpvUniformLoc(").replace(anchor, anchor + cache, 1)
        wr(p, s)


# ---------------------------------------------------------------------------
# Meson Android build configuration
# ---------------------------------------------------------------------------
def patch_meson_android(src_root):
    for sub in REPOS:
        mo = os.path.join(src_root, sub, "meson.options")
        if os.path.exists(mo) and "'android'" not in rd(mo):
            s = rd(mo)
            wr(mo, s.replace("'prospero']", "'prospero', 'android']") if "'prospero']" in s else s.replace("'linux']", "'linux', 'android']"))
    mb = os.path.join(src_root, "libntr", "meson.build")
    if "'c', 'cpp', 'nasm'" in rd(mb):
        wr(mb, rd(mb).replace("'c', 'cpp', 'nasm'", "'c', 'cpp'", 1))
    insert_before(mb, "if (build_target == 'linux')\n",
                  "if (build_target == 'android')\n    nitrosdk_args += ['-DSDK_PORT', '-DSDK_AARCH64', '-DSDK_BUILD_LINUX', '-DSDK_BUILD_ANDROID', '-DSDK_64BIT', '-D_NITRO', '-DSIM_GLES', '-DFD_TOUCHPAD', '-fno-common', '-fPIC', '-w']\nendif\n",
                  "build_target == 'android'")
    for sub in ("tools", "components"):
        wrap_once(mb, f"subdir('{sub}')\n", "if (build_target != 'android')\n", "endif\n", f"subdir('{sub}')\nendif")
    sim_src = os.path.join(src_root, "libntr", "libraries", "sim", "src")
    shutil.copyfile(os.path.join(HERE, "fd_view.h"), os.path.join(sim_src, "fd_view.h"))
    for name in ("native_playback.h", "native_menu.h"):
        wr(os.path.join(sim_src, name), '#include "%s"\n' % os.path.join(HERE, name))
    patch_once(os.path.join(sim_src, "meson.build"),
               "if(build_target == 'linux' or build_target == 'win64')",
               "if(build_target == 'linux' or build_target == 'win64' or build_target == 'android')",
               "or build_target == 'android'")
    for rel in ("libraries/sim/src/meson.build", "libraries/sim/meson.build"):
        patch_once(os.path.join(src_root, "libntr", rel),
                   "if(build_target != 'prospero' and build_target != 'nx' and build_target != 'ounce')",
                   "if(build_target != 'prospero' and build_target != 'nx' and build_target != 'ounce' and build_target != 'android')",
                   "and build_target != 'android'")
    lsm = os.path.join(src_root, "libntr", "libraries", "sim", "meson.build")
    patch_once(lsm, "sdl2_lib = library('SDL2')\nenet_lib = library('enet')\n",
               "sdl2_dep = declare_dependency()\nenet_dep = declare_dependency()\n", "sdl2_dep = declare_dependency()\n")
    wrap_once(lsm, "sdl2_dep = declare_dependency(dependencies: [sdl2_lib])",
              "if(build_target != 'android')\n", "\nendif", "if(build_target != 'android')\nsdl2_dep")
    for sub in ("libntrsystem", "libntrwifi", "libntrdwc", "libvct"):
        mp = os.path.join(src_root, sub, "meson.build")
        if "if (build_target == 'linux')" in rd(mp):
            insert_before(mp, "if (build_target == 'linux')",
                          "if (build_target == 'android')\n    add_project_arguments(['-DSDK_PORT', '-DSDK_AARCH64', '-DSDK_BUILD_LINUX', '-DSDK_BUILD_ANDROID', '-DSDK_64BIT', '-D_NITRO', '-w'], language: ['c', 'cpp'])\nendif\n",
                          "build_target == 'android'")
    insert_before(os.path.join(src_root, "libntr", "include", "simulator", "config", "sim_config.h"),
                  "} SIM_config_type;", "    char primaryDns[32];\n    char secondaryDns[32];\n", "primaryDns")
    gi = os.path.join(src_root, "libntr", "gen", "nitro", "git_info", "gen_git_info.py")
    if os.path.exists(gi):
        patch_once(gi, "    return subprocess.check_output(['git', 'rev-parse', '--short', 'HEAD']).decode('ascii').strip()",
                   "    try:\n        return subprocess.check_output(['git', 'rev-parse', '--short', 'HEAD']).decode('ascii').strip()\n    except Exception:\n        return 'fulldex'",
                   "except Exception:")
    dp = os.path.join(src_root, "libntrdwc", "include", "decomp", "decomp_defs.h")
    if os.path.exists(dp):
        insert_before(dp, "typedef ushort wctype_t;",
                      "#if defined(__APPLE__) || defined(__ANDROID__)\n#if __has_include(<wctype.h>)\n#include <wctype.h>\n#endif\n#define wctype_t dwc_wctype_t\n#endif\n",
                      "dwc_wctype_t")


# ---------------------------------------------------------------------------
# DS register layout (fd_hw_layout.s) and ELF verification
# ---------------------------------------------------------------------------
G3X_TABLES = (("EDGE_COLOR", 4, True), ("FOG_TABLE", 8, True), ("TOON_TABLE", 16, True),
              ("CLIPMTX_RESULT", 16, False), ("VECMTX_RESULT", 9, False))
IO_BLOCKS = ((("GX", "G2", "G3X"), 0x000, 0x070), (("MI",), 0x0B0, 0x0F0), (("OS",), 0x100, 0x110),
             (("GX",), 0x240, 0x250), (("SND",), 0x400, 0x1000), (("GXS", "G2S"), 0x1000, 0x1070))


def io_regs(libntr_dir, module):
    off, size = {}, {}
    for l in rd(os.path.join(libntr_dir, "include", "nitro", "hw", "X86", f"ioreg_{module}.h")).splitlines():
        f = l.split()
        if len(f) >= 3 and f[0] == "#define" and f[1].startswith("REG_") and f[1].endswith("_OFFSET"):
            try:
                off[f[1][4:-7]] = int(f[2], 16)
            except ValueError:
                pass
        elif len(f) >= 3 and f[0] == "#define" and f[1].startswith(f"reg_{module}_"):
            for ty, n in (("REGType8v", 1), ("REGType16v", 2), ("REGType32v", 4), ("REGType64v", 8)):
                if ty in l:
                    size[f[1][len(f"reg_{module}_"):]] = n
    return {f"s_reg_{module}_{n}": (o, size[n]) for n, o in off.items() if n in size}


def hw_layout_asm(libntr_dir):
    out, names = ['    .section .data.fd_hw,"aw"', "    .p2align 4"], []
    def label(n):
        names.append(n); out.extend([f"    .globl {n}", f"{n}:"])
    label("s_reg_PAD_KEYINPUT")
    out += ["    .short 0x03FF", "    .p2align 4"]
    for name, words, halves in G3X_TABLES:
        for i in range(words):
            n = f"s_reg_G3X_{name}_{i}"
            label(n)
            if halves: label(n + "_L")
            out.append("    .short 0")
            if halves: label(n + "_H")
            out.append("    .short 0")
        out.append("    .p2align 4")
    table_names = set(names)
    for modules, lo, hi in IO_BLOCKS:
        regs = sorted((o, n) for m in modules for n, (o, _) in io_regs(libntr_dir, m).items() if lo <= o < hi and n not in table_names)
        at = lo
        for o, n in regs:
            if o > at: out.append(f"    .space 0x{o - at:x}"); at = o
            label(n)
        out += [f"    .space 0x{hi - at:x}", "    .p2align 4"]
    for sym, sz in (("s_HW_DB_OBJ_VRAM", 0x40000), ("s_HW_DB_BG_VRAM", 0x80000)):
        out += ["    .p2align 12"]; label(sym); out += [f"    .space 0x{sz:x}", "    .p2align 4"]
    return "\n".join(out) + "\n", names


def patch_hw_layout(libntr_dir):
    p = os.path.join(libntr_dir, "libraries", "sim", "src", "sim_vars.c")
    asm, names = hw_layout_asm(libntr_dir)
    want = set(names)
    lines = []
    for line in rd(p).split("\n"):
        m = re.match(r"\s*REGType\d+v\s+(\w+)\s*(=[^;]*)?;", line) or re.match(r"\s*u8\s+(s_HW_DB_OBJ_VRAM|s_HW_DB_BG_VRAM)\s*\[[^]]*\]\s*;", line)
        lines.append(("/* in fd_hw_layout.s */ // " + line) if (m and m.group(1) in want) else line)
    wr(p, "\n".join(lines))
    return asm


def check_hw_layout(nm, binary, libntr_dir, whole=True):
    out = subprocess.run([nm, binary], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True).stdout
    every = {}
    for l in out.splitlines():
        f = l.split()
        if len(f) in (3, 4) and f[-2] in "BbDdSsCc":
            n = f[-1][1:] if f[-1].startswith("_s_") else f[-1]
            every[n] = int(f[0], 16)
    bad = []
    if whole:
        if "s_reg_SND_SOUND0CNT" not in every: bad.append("missing s_reg_SND_SOUND0CNT")
        for x, y in (("s_HW_BG_PLTT", "s_HW_OBJ_PLTT"), ("s_HW_DB_BG_PLTT", "s_HW_DB_OBJ_PLTT")):
            if x not in every or y not in every or every[y] - every[x] != 0x200: bad.append(f"{y} not 0x200 after {x}")
    for name, words, _ in G3X_TABLES:
        base = every.get(f"s_reg_G3X_{name}_0")
        for i in range(words):
            v = every.get(f"s_reg_G3X_{name}_{i}")
            if base is not None and v is not None and v != base + 4 * i: bad.append(f"3D table {name}[{i}] misaligned")
    for modules, lo, hi in IO_BLOCKS:
        regs = {n: oz for m in modules for n, oz in io_regs(libntr_dir, m).items() if lo <= oz[0] < hi}
        if len({every[n] - regs[n][0] for n in regs if n in every}) > 1: bad.append(f"{'/'.join(modules)} I/O block misaligned")
    snd, gxs = every.get("s_reg_SND_SOUND0CNT"), every.get("s_reg_GXS_DB_DISPCNT")
    if snd is not None and gxs is not None and gxs - snd < 0xC00: bad.append(f"GXS_DB_DISPCNT at SOUND0CNT+0x{gxs - snd:x}")
    v = every.get("s_HW_DB_OBJ_VRAM")
    after = min((w for w in every.values() if v is not None and w > v), default=None)
    if v is None: bad.append("missing s_HW_DB_OBJ_VRAM")
    elif after is not None and after - v < 0x40000: bad.append(f"s_HW_DB_OBJ_VRAM only 0x{after - v:x} bytes")
    return bad


# ---------------------------------------------------------------------------
# Build & package helpers
# ---------------------------------------------------------------------------
def build_enet(work, tc_bin, ar, deps_inc, out_lib):
    enet_dirs = [d for d in glob.glob(os.path.join(work, "enet-*")) if os.path.isdir(d)]
    if not enet_dirs:
        tgz = os.path.join(work, "enet.tar.gz")
        if not os.path.exists(tgz): urllib.request.urlretrieve(ENET_URL, tgz)
        with tarfile.open(tgz) as t: t.extractall(work)
        enet_dirs = [d for d in glob.glob(os.path.join(work, "enet-*")) if os.path.isdir(d)]
    objs = []
    for f in ("callbacks", "compress", "host", "list", "packet", "peer", "protocol", "unix"):
        o = os.path.join(work, f"enet-{f}.o")
        if not os.path.exists(o):
            run([os.path.join(tc_bin, "clang"), f"--target=aarch64-linux-android{API}", "-fPIC", "-O2",
                 "-DHAS_SOCKLEN_T=1", "-I" + os.path.join(enet_dirs[0], "include"), "-c", os.path.join(enet_dirs[0], f + ".c"), "-o", o])
        objs.append(o)
    run([ar, "rcs", out_lib] + objs)
    dst_inc = os.path.join(deps_inc, "enet")
    shutil.rmtree(dst_inc, ignore_errors=True)
    shutil.copytree(os.path.join(enet_dirs[0], "include", "enet"), dst_inc)


def collect_archives(ar, build_dir, out_lib_dir):
    order = []
    for root, _, files in sorted(os.walk(os.path.join(build_dir, "subprojects"))):
        for f in sorted(files):
            if not f.endswith(".a") or f in ("libinit.a", "libinit_arm7.a"): continue
            src, dst = os.path.join(root, f), os.path.abspath(os.path.join(out_lib_dir, f))
            members = subprocess.check_output([ar, "t", src], text=True).split()
            if os.path.exists(dst): os.remove(dst)
            subprocess.check_call([ar, "rcsD", dst] + members, cwd=os.path.dirname(src))
            order.append(f)
    return order + ["libfdview.a", "libfdapple.a"]


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--ndk", required=True); ap.add_argument("--sdl2-so", required=True)
    ap.add_argument("--sdl2-inc", required=True); ap.add_argument("--out", required=True)
    ap.add_argument("--work"); ap.add_argument("--reuse-subprojects"); ap.add_argument("--firmware")
    ap.add_argument("--games", default="soulsilver,heartgold,platinum")
    a = ap.parse_args()

    out_root, work = os.path.abspath(a.out), os.path.abspath(a.work or (os.path.abspath(a.out) + "-work"))
    os.makedirs(work, exist_ok=True); os.makedirs(out_root, exist_ok=True)
    tc_dirs = glob.glob(os.path.join(os.path.abspath(a.ndk), "toolchains", "llvm", "prebuilt", "*"))
    if not tc_dirs: sys.exit(f"Android NDK LLVM toolchain not found under {a.ndk}")
    tc_bin, sysroot = os.path.join(tc_dirs[0], "bin"), os.path.join(tc_dirs[0], "sysroot")
    ar, tgt = os.path.join(tc_bin, "llvm-ar"), f"--target=aarch64-linux-android{API}"

    proj_dir = os.path.join(work, "proj")
    sub_root = os.path.join(proj_dir, "subprojects")
    os.makedirs(proj_dir, exist_ok=True)
    fetch_subprojects(sub_root, os.path.abspath(a.reuse_subprojects) if a.reuse_subprojects else None)
    before_reset = reset_subprojects(sub_root)

    libntr_dir = os.path.join(sub_root, "libntr")
    patch_backup_h(libntr_dir)
    patch_fs_file_c(libntr_dir)
    patch_widescreen_single(libntr_dir)
    patch_sim_main_cpp(libntr_dir)
    patch_audio(libntr_dir)
    patch_g3_fixes(libntr_dir)
    patch_sim_gui_cpp(libntr_dir)
    patch_gx_and_g2(libntr_dir, sub_root)
    patch_meson_android(sub_root)
    for script in ("ntr_gles.py", "ntr_ios.py"):
        run([sys.executable, os.path.join(MAC_TOOLS, script), libntr_dir])
    patch_sim_input_cpp(libntr_dir)
    patch_rpv_uniform_cache(libntr_dir)
    hw_asm = patch_hw_layout(libntr_dir)
    keep_unchanged_mtimes(before_reset)

    deps_inc = os.path.join(work, "deps-inc")
    os.makedirs(deps_inc, exist_ok=True)
    shutil.rmtree(os.path.join(deps_inc, "SDL2"), ignore_errors=True)
    shutil.copytree(os.path.abspath(a.sdl2_inc), os.path.join(deps_inc, "SDL2"))

    enet_a, fd_apple_a, fd_view_a = [os.path.join(work, f) for f in ("libenet.a", "libfdapple.a", "libfdview.a")]
    build_enet(work, tc_bin, ar, deps_inc, enet_a)
    fd_apple_o = os.path.join(work, "fd_apple.o")
    run([os.path.join(tc_bin, "clang"), tgt, f"--sysroot={sysroot}", "-fPIC", "-O2", "-c",
         os.path.join(MAC_TOOLS, "fd_apple.c"), "-o", fd_apple_o])
    run([ar, "rcs", fd_apple_a, fd_apple_o])

    fd_view_o, font_o = os.path.join(work, "ntr_view.o"), os.path.join(work, "launcher_cjk.o")
    run([os.path.join(tc_bin, "clang++"), tgt, f"--sysroot={sysroot}", "-std=c++20", "-fPIC", "-O2",
         "-ffunction-sections", "-fdata-sections", "-c",
         "-I" + os.path.join(HERE, "fdx_sdl"), "-I" + HERE, "-I" + os.path.join(REPO, "tools", "native"),
         "-I" + os.path.join(REPO, "frontend"), "-I" + os.path.join(REPO, "melonDS", "src"), "-I" + REPO,
         os.path.join(HERE, "ntr_view.cpp"), "-o", fd_view_o])
    run([os.path.join(tc_bin, "clang++"), tgt, f"--sysroot={sysroot}", "-fPIC", "-c",
         os.path.join(REPO, "frontend", "launcher_cjk.cpp"), "-o", font_o])
    if os.path.exists(fd_view_a): os.remove(fd_view_a)
    run([ar, "rcs", fd_view_a, fd_view_o, font_o])

    hw_s, hw_o = os.path.join(work, "fd_hw_layout.s"), os.path.join(work, "fd_hw_layout.o")
    wr(hw_s, hw_asm)
    run([os.path.join(tc_bin, "clang"), tgt, "-c", hw_s, "-o", hw_o])
    bad = check_hw_layout(os.path.join(tc_bin, "llvm-nm"), hw_o, libntr_dir, whole=False)
    if bad: sys.exit("fd_hw_layout.o: " + "; ".join(bad))

    common = [tgt, f"--sysroot={sysroot}", "-fPIC", "-fno-common", "-Wno-everything",
              f"-I{deps_inc}", f"-I{os.path.join(deps_inc, 'SDL2')}"]
    cross_file = os.path.join(work, "android-arm64.cross")
    wr(cross_file, f"[binaries]\nc = '{tc_bin}/clang'\ncpp = '{tc_bin}/clang++'\nar = '{ar}'\nstrip = '{tc_bin}/llvm-strip'\n"
       f"[built-in options]\nc_args = {common!r}\ncpp_args = {(common + ['-D_LIBCPP_DISABLE_AVAILABILITY'])!r}\n"
       "[host_machine]\nsystem = 'android'\ncpu_family = 'aarch64'\ncpu = 'aarch64'\nendian = 'little'\n")
    wr(os.path.join(proj_dir, "meson.build"),
       "project('fulldex-android-ntr', 'c', 'cpp', default_options: ['default_library=static', 'buildtype=release'])\n"
       "subproject('libntr', default_options: ['build_target=android', 'sdk_version_major=4', "
       "'card_game_code=' + get_option('card_game_code'), 'card_maker_code=' + get_option('card_maker_code')])\n"
       + "".join(f"subproject('{s}', default_options: ['build_target=android'])\n" for s in ("libntrsystem", "libntrwifi", "libntrdwc", "libvct")))
    wr(os.path.join(proj_dir, "meson.options"), "option('card_game_code', type: 'string', value: '')\noption('card_maker_code', type: 'string', value: '01')\n")

    for game in [g.strip() for g in a.games.split(",") if g.strip()]:
        if game not in GAME_SPECS: sys.exit(f"unknown game: {game}")
        kit_name, code, maker = GAME_SPECS[game]
        bdir = os.path.join(work, f"build-{kit_name}")
        if not os.path.exists(os.path.join(bdir, "build.ninja")):
            run(["meson", "setup", bdir, proj_dir, "--cross-file", cross_file, f"-Dcard_game_code={code}", f"-Dcard_maker_code={maker}"])
        run(["ninja", "-C", bdir])
        kit_dir = os.path.join(out_root, kit_name)
        shutil.rmtree(kit_dir, ignore_errors=True)
        for d in ("lib", "inc/subprojects", "inc/build/subprojects"): os.makedirs(os.path.join(kit_dir, d))
        wr(os.path.join(kit_dir, "wide-kit"), "1\n")
        order = collect_archives(ar, bdir, os.path.join(kit_dir, "lib"))
        run([ar, "rs", os.path.join(kit_dir, "lib", "libsim.a"), hw_o])
        for src, dst in ((fd_apple_a, "libfdapple.a"), (fd_view_a, "libfdview.a"), (enet_a, "libenet.a"), (os.path.abspath(a.sdl2_so), "libSDL2.so")):
            shutil.copyfile(src, os.path.join(kit_dir, "lib", dst))
        wr(os.path.join(kit_dir, "lib", "order.txt"), "\n".join(order) + "\n")
        for s in REPOS:
            inc = os.path.join(sub_root, s, "include")
            if os.path.isdir(inc): shutil.copytree(inc, os.path.join(kit_dir, "inc", "subprojects", s, "include"))
        shutil.copytree(os.path.join(libntr_dir, "gen"), os.path.join(kit_dir, "inc", "subprojects", "libntr", "gen"),
                        ignore=shutil.ignore_patterns("*.c", "*.cpp", "*.py"))
        for root, _, files in os.walk(os.path.join(bdir, "subprojects", "libntr")):
            for f in files:
                if f.endswith(".h"):
                    dst = os.path.join(kit_dir, "inc", "build", "subprojects", os.path.relpath(os.path.join(root, f), os.path.join(bdir, "subprojects")))
                    os.makedirs(os.path.dirname(dst), exist_ok=True)
                    shutil.copyfile(os.path.join(root, f), dst)
        shutil.copytree(deps_inc, os.path.join(kit_dir, "inc", "deps"))
        if a.firmware and os.path.exists(a.firmware): shutil.copyfile(a.firmware, os.path.join(kit_dir, "firmware.bin"))
        if os.path.exists(os.path.join(libntr_dir, "LICENSE")): shutil.copyfile(os.path.join(libntr_dir, "LICENSE"), os.path.join(kit_dir, "LICENSE-libntr.txt"))
        print(f"built Android kit: {kit_dir} ({len(order)} archives)", flush=True)


if __name__ == "__main__":
    if sys.argv[1:2] == ["--check-hw-layout"]:
        if len(sys.argv) < 4: sys.exit("usage: build_android_ntr_kit.py --check-hw-layout GAME.so KIT_DIR [NDK]")
        nm = (glob.glob(os.path.join(sys.argv[4], "toolchains", "llvm", "prebuilt", "*", "bin", "llvm-nm")) or ["llvm-nm"])[0] if len(sys.argv) > 4 else "llvm-nm"
        bad = check_hw_layout(nm, sys.argv[2], os.path.join(sys.argv[3], "inc", "subprojects", "libntr"))
        print("\n".join("DS register layout: " + b for b in bad) if bad else "DS register layout: ok")
        sys.exit(1 if bad else 0)
    main()
