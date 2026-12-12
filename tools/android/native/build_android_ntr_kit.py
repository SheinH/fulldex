#!/usr/bin/env python3
"""build_android_ntr_kit.py -- Build FullDex's Android arm64 libntr kit from public MIT-licensed
sources (cybervisi0n/libntr, libntrsystem, libntrwifi, libntrdwc, libvct, enet) using the local
Android NDK, with FullDex's direct-ROM NitroFS, save-file, OpenGL ES 3.0, and on-screen touchpad
support.

Usage:
    python3 tools/android/native/build_android_ntr_kit.py \
        --ndk /path/to/ndk/27.2.12479018 \
        --sdl2-so /path/to/libSDL2.so \
        --sdl2-inc /path/to/SDL2/include \
        --out /path/to/android-ntr-kit \
        [--work /path/to/work] [--games soulsilver,heartgold,platinum] [--firmware /path/to/firmware.bin]
"""
import argparse
import glob
import re
import os
import shutil
import subprocess
import sys
import tarfile
import urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
MAC_TOOLS = os.path.join(REPO, "tools", "mac")

API = "24"
LIBNTR_REV = "f754351"
REPOS = {
    "libntr": ("https://github.com/cybervisi0n/libntr.git", LIBNTR_REV),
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

ORDER_HGSS = [
    "libcard.a", "libcp.a", "libctrdg.a", "libdemo.a", "libdgt.a", "libenv.a",
    "libext.a", "libfs.a", "libfx.a", "libgx.a", "libmath.a", "libmb.a",
    "libmi.a", "libos.a", "libprc.a", "libpxi.a", "librtc.a", "libsnd.a",
    "libspi.a", "libstd.a", "libstubscw.a", "libstubsisd.a", "libutest.a",
    "libwbt.a", "libwfs.a", "libwm.a", "libwvr.a", "libsim.a", "libsim7.a",
    "libnnsfnd.a", "libnnsg2d.a", "libnnsg3d.a", "libnnsgfd.a", "libnnsmcs.a",
    "libnnssnd.a", "libcps.a", "libsoc.a", "libssl.a", "libstubsmd5.a",
    "libstubsoc.a", "libwcm.a", "libdwcac.a", "libdwcaccount.a", "libdwcauth.a",
    "libdwcbase.a", "libdwcbm.a", "libdwcgschat.a", "libdwcgscommon.a",
    "libdwcgsghttp.a", "libdwcgsgp.a", "libdwcgsgstats.a", "libdwcgsgt2.a",
    "libdwcgsnatneg.a", "libdwcgsqr2.a", "libdwcgsserverbrowsing.a",
    "libdwcnd.a", "libdwcnhttp.a", "libvct.a", "libfdview.a", "libfdapple.a",
]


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


def fetch_subprojects(src_root, reuse_dir=None):
    os.makedirs(src_root, exist_ok=True)
    for name, (url, rev) in REPOS.items():
        dst = os.path.join(src_root, name)
        if os.path.isdir(dst):
            continue
        if reuse_dir and os.path.isdir(os.path.join(reuse_dir, name)):
            shutil.copytree(os.path.join(reuse_dir, name), dst, symlinks=True)
            if rev:
                run(["git", "-C", dst, "checkout", "-q", rev])
            continue
        if rev:
            run(["git", "clone", "--depth", "50", url, dst])
            run(["git", "-C", dst, "checkout", "-q", rev])
        else:
            run(["git", "clone", "--depth", "1", url, dst])


def reset_subprojects(src_root):
    """Each subproject back to its checkout, so that every build applies the current patches.

    patch_once skips a file that already has its patch's mark, so a work copy patched by an older version of this
    script would otherwise keep the old patch text. Returns each changed file's bytes and mtime before the reset, for
    keep_unchanged_mtimes.
    """
    before = {}
    for name in REPOS:
        d = os.path.join(src_root, name)
        if not os.path.isdir(os.path.join(d, ".git")):
            continue
        status = subprocess.check_output(["git", "-C", d, "status", "--porcelain", "-z", "--untracked-files=all"])
        for entry in status.decode("utf-8").split("\0"):
            p = os.path.join(d, entry[3:])
            if len(entry) > 3 and os.path.isfile(p):
                with open(p, "rb") as f:
                    before[p] = (f.read(), os.stat(p).st_mtime_ns)
        run(["git", "-C", d, "checkout", "-q", "--", "."])
        run(["git", "-C", d, "clean", "-fdq"])
    return before


def keep_unchanged_mtimes(before):
    """Files that the patches made the same as before the reset get their old mtimes, so ninja does not rebuild them."""
    for p, (data, mtime) in before.items():
        if os.path.isfile(p):
            with open(p, "rb") as f:
                if f.read() == data:
                    os.utime(p, ns=(mtime, mtime))


def patch_backup_h(libntr_dir):
    p = os.path.join(libntr_dir, "include", "nitro", "card", "backup.h")
    patch_once(
        p,
        '#define SAVE_BIN_FILE_PATH "save.bin"',
        """#include <stdlib.h>
/* FULLDEX_LAUNCH: FullDex's save file when the launcher gives one */
static inline const char *FD_SaveBinPath(void) { const char *s = getenv("FULLDEX_SAVE"); return (s && *s) ? s : "save.bin"; }
#define SAVE_BIN_FILE_PATH FD_SaveBinPath()
#include <stdio.h>
#include <string.h>
/* FULLDEX_LAZYSAVE: the save opened for writing, made first (512 KB, blank) if there is none yet */
static inline FILE *FD_SaveOpenRw(void) {
  FILE *f = fopen(SAVE_BIN_FILE_PATH, "rb+");
  if (f) return f;
  f = fopen(SAVE_BIN_FILE_PATH, "wb");
  if (f) {
    static unsigned char blank[4096];
    memset(blank, 0xFF, sizeof blank);
    for (int i = 0; i < (512 * 1024) / (int)sizeof blank; i++) fwrite(blank, 1, sizeof blank, f);
    fclose(f);
  }
  return fopen(SAVE_BIN_FILE_PATH, "rb+");
}
#include <errno.h>
/* FULLDEX_SAVE_RESULT: a save write that fails is the card's failure (card_common.c), and the game shows its save
   error, not a crash on a null FILE */
void FD_CardWriteResult(const char *path, int err);
static inline BOOL FD_SaveWrite(u32 dst, const void *src, u32 len) {
  FILE *f = FD_SaveOpenRw();
  int err = f ? 0 : (errno ? errno : EIO);
  if (f) {
    if (fseek(f, (long)dst, SEEK_SET) != 0 || fwrite(src, 1, len, f) != len) err = errno ? errno : EIO;
    if (fclose(f) != 0 && !err) err = errno ? errno : EIO;
  }
  FD_CardWriteResult(SAVE_BIN_FILE_PATH, err);
  return err == 0;
}""",
        "FULLDEX_LAZYSAVE",
    )
    patch_once(
        p,
        """    if(!backupFilePtr) {
      // File does not exist. Create the file
      backupFilePtr = fopen(SAVE_BIN_FILE_PATH, "wb");

      // Zero out the file with the len
      u8 * buf = (u8*)malloc(len + src);
      memset(buf, 0, len + src);
      fwrite(buf, 1, len + src, backupFilePtr);
      fclose(backupFilePtr);
      free(buf);""",
        """    if(!backupFilePtr) { /* FULLDEX_LAZYSAVE: no save yet reads as a blank flash */
      memset(dst, 0xFF, len);
      if( callback != NULL ) callback(arg);
      return TRUE;
    }
    if(0) {
      backupFilePtr = fopen(SAVE_BIN_FILE_PATH, "wb");
      u32 fdSize = len + src < 512 * 1024 ? 512 * 1024 : len + src;
      u8 * buf = (u8*)malloc(fdSize);
      memset(buf, 0xFF, fdSize);
      fwrite(buf, 1, fdSize, backupFilePtr);
      fclose(backupFilePtr);
      free(buf);""",
        "no save yet reads as a blank flash",
    )
    # CARDi_WriteBackup returns TRUE, CARDi_WriteAndVerifyBackup CARD_RESULT_SUCCESS (0, which as a BOOL is failure)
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
            s = s.replace(
                old,
                "    BOOL fdOk = FD_SaveWrite(dst, src, len); /* FULLDEX_SAVE_RESULT */\n"
                "    if( callback != NULL )\n    {\n      callback(arg);\n    }\n"
                "    return fdOk;\n",
            )
        wr(p, s)
    p = os.path.join(libntr_dir, "libraries", "card", "src", "card_common.c")
    s = rd(p)
    if "FULLDEX_SAVE_RESULT" not in s:
        wr(p, s.rstrip("\n") + "\n" + CARD_WRITE_RESULT)


CARD_WRITE_RESULT = r"""
#ifdef SDK_PORT
/* FULLDEX_SAVE_RESULT: the port writes the save file itself (nitro/card/backup.h). A write that fails sets the card's
   result as a card that does not answer would, so the game shows its save error ("The save data could not be
   accessed" in HeartGold and SoulSilver). */
#include <stdio.h>
#include <string.h>
#ifdef __ANDROID__
#include <android/log.h>
#endif
void FD_CardWriteResult(const char *path, int err)
{
	CARDiCommon *const p = &cardi_common;
	if (err)
	{
		fprintf(stderr, "[native] save write failed: %s: %s\n", path, strerror(err));
#ifdef __ANDROID__
		__android_log_print(ANDROID_LOG_ERROR, "fdnative", "save write failed: %s: %s", path, strerror(err));
#endif
	}
	if (p->cmd)
		p->cmd->result = err ? CARD_RESULT_NO_RESPONSE : CARD_RESULT_SUCCESS;
}
#endif
"""


FD_ROM_FS_C = r'''
#ifdef SDK_PORT
/* FULLDEX_ROM_FS: read NitroFS files directly from FULLDEX_ROM (.nds) via pread + fopencookie */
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

typedef struct {
  char *path;
  u32 off;
  u32 size;
} FdRomEntry;

typedef struct {
  u32 off;
  u32 size;
  long long pos;
} FdRomSlice;

static pthread_once_t s_fdRomOnce = PTHREAD_ONCE_INIT;
static int s_fdRomFd = -1;
static u32 s_fdRomFileSize = 0;
static FdRomEntry *s_fdRomEntries = NULL;
static size_t s_fdRomCount = 0;
static size_t s_fdRomCap = 0;

static u32 fd_u32le(const u8 *p) {
  return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}
static u16 fd_u16le(const u8 *p) {
  return (u16)p[0] | ((u16)p[1] << 8);
}

static void fd_rom_add(const char *path, u32 off, u32 size) {
  if (s_fdRomCount == s_fdRomCap) {
    size_t ncap = s_fdRomCap ? s_fdRomCap * 2 : 512;
    FdRomEntry *ne = (FdRomEntry *)realloc(s_fdRomEntries, ncap * sizeof(FdRomEntry));
    if (!ne) return;
    s_fdRomEntries = ne;
    s_fdRomCap = ncap;
  }
  size_t n = strlen(path);
  char *copy = (char *)malloc(n + 1);
  if (!copy) return;
  for (size_t i = 0; i < n; i++) copy[i] = (char)tolower((unsigned char)path[i]);
  copy[n] = '\0';
  s_fdRomEntries[s_fdRomCount].path = copy;
  s_fdRomEntries[s_fdRomCount].off = off;
  s_fdRomEntries[s_fdRomCount].size = size;
  s_fdRomCount++;
}

static void fd_rom_walk(const u8 *fnt, u32 fnt_sz, const u8 *fat, u32 fat_sz, u16 dir_id, const char *prefix) {
  if (dir_id < 0xF000) return;
  u32 idx = (u32)(dir_id - 0xF000);
  if ((idx + 1) * 8 > fnt_sz) return;
  u32 sub_off = fd_u32le(fnt + idx * 8);
  u16 fid = fd_u16le(fnt + idx * 8 + 4);
  u32 p = sub_off;
  while (p < fnt_sz) {
    u8 tag = fnt[p++];
    if (tag == 0) break;
    int is_dir = (tag & 0x80) != 0;
    u32 nlen = tag & 0x7F;
    if (p + nlen > fnt_sz) break;
    char name[256];
    if (nlen >= sizeof(name)) nlen = sizeof(name) - 1;
    memcpy(name, fnt + p, nlen);
    name[nlen] = '\0';
    p += (tag & 0x7F);
    char full[1024];
    if (prefix[0]) snprintf(full, sizeof(full), "%s/%s", prefix, name);
    else snprintf(full, sizeof(full), "%s", name);
    if (is_dir) {
      if (p + 2 > fnt_sz) break;
      u16 sub_id = fd_u16le(fnt + p);
      p += 2;
      fd_rom_walk(fnt, fnt_sz, fat, fat_sz, sub_id, full);
    } else {
      if ((u32)(fid + 1) * 8 <= fat_sz) {
        u32 fs = fd_u32le(fat + (u32)fid * 8);
        u32 fe = fd_u32le(fat + (u32)fid * 8 + 4);
        if (fe >= fs && fe <= s_fdRomFileSize) fd_rom_add(full, fs, fe - fs);
      }
      fid++;
    }
  }
}

static int fd_rom_cmp(const void *a, const void *b) {
  const FdRomEntry *ea = (const FdRomEntry *)a;
  const FdRomEntry *eb = (const FdRomEntry *)b;
  return strcmp(ea->path, eb->path);
}

static void FD_RomInit(void) {
  const char *rom = getenv("FULLDEX_ROM");
  if (!rom || !*rom) return;
  int fd = open(rom, O_RDONLY);
  if (fd < 0) {
    fprintf(stderr, "[native-fs] could not open FULLDEX_ROM=%s\n", rom);
    return;
  }
  struct stat st;
  if (fstat(fd, &st) != 0 || st.st_size < 0x160) {
    close(fd);
    return;
  }
  s_fdRomFd = fd;
  s_fdRomFileSize = (u32)st.st_size;
  u8 hdr[0x60];
  if (pread(fd, hdr, sizeof(hdr), 0) != (ssize_t)sizeof(hdr)) return;
  u32 fnt_off = fd_u32le(hdr + 0x40), fnt_sz = fd_u32le(hdr + 0x44);
  u32 fat_off = fd_u32le(hdr + 0x48), fat_sz = fd_u32le(hdr + 0x4C);
  if (fnt_off + fnt_sz > s_fdRomFileSize || fat_off + fat_sz > s_fdRomFileSize) return;
  u8 *fnt = (u8 *)malloc(fnt_sz);
  u8 *fat = (u8 *)malloc(fat_sz);
  if (fnt && fat && pread(fd, fnt, fnt_sz, fnt_off) == (ssize_t)fnt_sz &&
      pread(fd, fat, fat_sz, fat_off) == (ssize_t)fat_sz) {
    fd_rom_walk(fnt, fnt_sz, fat, fat_sz, 0xF000, "");
    if (s_fdRomCount > 1) qsort(s_fdRomEntries, s_fdRomCount, sizeof(FdRomEntry), fd_rom_cmp);
    fprintf(stderr, "[native-fs] indexed %zu NitroFS files from %s\n", s_fdRomCount, rom);
  }
  free(fnt);
  free(fat);
}

static long fd_slice_read(void *cookie, char *buf, size_t n) {
  FdRomSlice *s = (FdRomSlice *)cookie;
  if (s->pos < 0 || s->pos >= (long long)s->size) return 0;
  size_t avail = (size_t)((long long)s->size - s->pos);
  if (n > avail) n = avail;
  ssize_t got = pread(s_fdRomFd, buf, n, (off_t)(s->off + (u32)s->pos));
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
  s->pos = np;
  *offset = np;
  return 0;
}

static int fd_slice_close(void *cookie) {
  free(cookie);
  return 0;
}

static FILE *FD_RomOpenRaw(u32 off, u32 size) {
  pthread_once(&s_fdRomOnce, FD_RomInit);
  if (s_fdRomFd < 0) return NULL;
  FdRomSlice *s = (FdRomSlice *)malloc(sizeof(FdRomSlice));
  if (!s) return NULL;
  s->off = off;
  s->size = size;
  s->pos = 0;
  FdCookieIo io = { fd_slice_read, NULL, fd_slice_seek, fd_slice_close };
  FILE *f = fopencookie(s, "rb", io);
  if (!f) free(s);
  return f;
}

static FILE *FD_RomOpen(const char *path, u32 *out_size) {
  pthread_once(&s_fdRomOnce, FD_RomInit);
  if (s_fdRomFd < 0 || s_fdRomCount == 0 || !path) return NULL;
  char key[1024];
  size_t k = 0;
  while (path[0] == '/' || path[0] == '\\') path++;
  for (size_t i = 0; path[i] && k + 1 < sizeof(key); i++) {
    char c = path[i] == '\\' ? '/' : (char)tolower((unsigned char)path[i]);
    key[k++] = c;
  }
  key[k] = '\0';
  size_t lo = 0, hi = s_fdRomCount;
  while (lo < hi) {
    size_t mid = lo + (hi - lo) / 2;
    int cmp = strcmp(s_fdRomEntries[mid].path, key);
    if (cmp == 0) {
      if (out_size) *out_size = s_fdRomEntries[mid].size;
      return FD_RomOpenRaw(s_fdRomEntries[mid].off, s_fdRomEntries[mid].size);
    }
    if (cmp < 0) lo = mid + 1;
    else hi = mid;
  }
  return NULL;
}
#endif
'''


def patch_fs_file_c(libntr_dir):
    p = os.path.join(libntr_dir, "libraries", "fs", "src", "fs_file.c")
    s = rd(p)
    if "FULLDEX_ROM_FS" not in s:
        anchor = "BOOL FS_OpenFileDirect ("
        if s.count(anchor) != 1:
            sys.exit("fs_file.c: could not find FS_OpenFileDirect")
        s = s.replace(anchor, FD_ROM_FS_C + "\n" + anchor, 1)
        wr(p, s)
    patch_once(
        p,
        """\tif( strcmp( romName, p_file->arc->name.ptr) == 0 )
\t{
\t\tp_file->pcFilePtr = fopen("header.bin", "rb");
\t\tif( p_file->pcFilePtr == NULL )
\t\t{
\t\t\treturn FALSE;
\t\t}
\t}""",
        """\tif( strcmp( romName, p_file->arc->name.ptr) == 0 )
\t{
\t\tp_file->pcFilePtr = fopen("header.bin", "rb");
\t\tif( p_file->pcFilePtr == NULL )
\t\t{
\t\t\tp_file->pcFilePtr = FD_RomOpenRaw(0, 0x4000);
\t\t}
\t\tif( p_file->pcFilePtr == NULL )
\t\t{
\t\t\treturn FALSE;
\t\t}
\t}""",
        "FD_RomOpenRaw(0, 0x4000)",
    )
    patch_once(
        p,
        """\tp_file->pcFilePtr = fopen(path, "rb");
\tif(p_file->pcFilePtr == NULL) {""",
        """\tu32 fdRomSz = 0;
\tp_file->pcFilePtr = FD_RomOpen(path, &fdRomSz);
\tif(p_file->pcFilePtr == NULL) {
\t\tp_file->pcFilePtr = fopen(path, "rb");
\t}
\tif(p_file->pcFilePtr == NULL) {""",
        "FD_RomOpen(path, &fdRomSz)",
    )


FD_G2_FRAG_GLSL = r'''R""(
#version 420 core

uniform sampler2D myTexture;
uniform sampler2D bgTexture[4];
uniform sampler2D objTexture[5]; //The extra element is for OBJs drawn on top of all BGs
uniform sampler2D objWindowTexture;
uniform int bgOrder[4];
uniform int bgPriorities[4];
uniform int bldcnt;
uniform int bldalpha;
uniform int bldy;
uniform int topScreen;
uniform vec4 backdropColor;
uniform int dispcnt;
uniform int winout;
uniform int bg0as3d;
uniform float fdK; // FULLDEX_WIDE: view extends fdK of a DS width beyond each side
uniform int fdEdge; // FULLDEX_BATTLE: smooth widescreen battle edge fill

smooth in vec2 fragTexCoord;
vec2 fdTC;
uniform float inMasterBrightFactor;
uniform int inMasterBrightMode;
out vec4 color;

bool fdIn2D() { return fdTC.s >= 0.0 && fdTC.s <= 1.0; }
vec4 fdSampleBg(int n, vec2 c) {
    if (n == 0) return texture(bgTexture[0], c);
    if (n == 1) return texture(bgTexture[1], c);
    if (n == 2) return texture(bgTexture[2], c);
    return texture(bgTexture[3], c);
}
vec4 fdBg(int n) {
    if (n == 0 && bg0as3d == 1)
        return texture(bgTexture[0], vec2((fdTC.s + fdK) / (1.0 + 2.0 * fdK), fdTC.t));
    if (!fdIn2D()) return vec4(0.0);
    return fdSampleBg(n, fdTC);
}
vec4 fdObj(int n) {
    if (!fdIn2D()) return vec4(0.0);
    if (n == 0) return texture(objTexture[0], fdTC);
    if (n == 1) return texture(objTexture[1], fdTC);
    if (n == 2) return texture(objTexture[2], fdTC);
    if (n == 3) return texture(objTexture[3], fdTC);
    return texture(objTexture[4], fdTC);
}
vec4 fdWin() {
    if (!fdIn2D()) return vec4(0.0);
    return texture(objWindowTexture, fdTC);
}

void main()
{
    fdTC = fragTexCoord;
    float fdOut = 0.0;
    if (fdEdge == 1 && (fdTC.s < 0.0 || fdTC.s > 1.0)) {
        fdOut = fdTC.s < 0.0 ? -fdTC.s : fdTC.s - 1.0;
        fdTC.s = clamp(fdTC.s, 0.0, 1.0 - 0.5 / 256.0);
    }
    int oamsDrawn = 0;
    int currentBgDrawn = 5; // Backdrop
    bool objWindowEnabled = ((dispcnt >> 15) & 1) == 1;
    if(topScreen == 1) {
        if(fdTC.t < 0.5){
            discard;
        }
    } else {
        if(fdTC.t >= 0.5){
            discard;
        }
    }
    if (bg0as3d == 0 && !fdIn2D()) {
        color = vec4(0.0, 0.0, 0.0, 1.0);
        return;
    }
    for(int i=0; i<4; i++) {
        int bgNum = bgOrder[i];
        int curPrio = bgPriorities[bgNum];
        for(int j=3-oamsDrawn; j>curPrio; j--) {
            vec4 o = fdObj(j);
            if(o.a > 0.1) {
                color = o;
                currentBgDrawn = 4;
            }
            oamsDrawn++;
        }
        if(objWindowEnabled && fdWin().a > 0.1)
        {
            if(((winout >> (bgNum+8)) & 1) == 0) {
                continue;
            }
        } else if (objWindowEnabled) {
            if(((winout >> bgNum) & 1) == 0) {
                continue;
            }
        }
        vec4 bgPx = fdBg(bgNum);
        if(bgPx.a > 0.1) {
            if( (((bldcnt >> 6) & 0x3) == 1) && ((bldcnt >> bgNum & 1) == 1) ){
                float alphaA = min(16.0, float(bldalpha & 31)) / 16.0;
                float alphaB = min(16.0, float((bldalpha >> 8) & 31)) / 16.0;
                if(bgNum == 0 && bg0as3d != 0) {
                    alphaA = bgPx.a;
                    alphaB = 1.0 - alphaA;
                }
                if((currentBgDrawn < 4) && (((bldcnt >> (8+currentBgDrawn)) & 1) == 1) ) {
                    vec4 dstPx = fdBg(currentBgDrawn);
                    color.rgb = min(vec3(1.0), bgPx.rgb * alphaA + dstPx.rgb * alphaB);
                    color.a = 1.0;
                    currentBgDrawn = bgNum;
                } else if( (currentBgDrawn == 4) && ( ( (bldcnt >> (8+currentBgDrawn)) & 1) == 1) ){
                    color.rgb = min(vec3(1.0), bgPx.rgb * alphaA + color.rgb * alphaB);
                    color.a = 1.0;
                } else if((currentBgDrawn == 5) && (((bldcnt >> (8+currentBgDrawn)) & 1) == 1)) {
                    color.rgb = min(vec3(1.0), bgPx.rgb * alphaA + backdropColor.rgb * alphaB);
                    color.a = 1.0;
                } else {
                    color = bgPx;
                    currentBgDrawn = bgNum;
                }
            } else if((((bldcnt >> 6) & 0x3) == 2) && ((bldcnt >> bgNum & 1) == 1)) {
                float brightFactor = min(16.0, float(bldy & 31)) / 16.0;
                color.rgb = bgPx.rgb + (vec3(1.0) - bgPx.rgb) * brightFactor;
                color.a = 1.0;
                currentBgDrawn = bgNum;
            } else if((((bldcnt >> 6) & 0x3) == 3) && ((bldcnt >> bgNum & 1) == 1)) {
                float brightFactor = min(16.0, float(bldy & 31)) / 16.0;
                color.rgb = max(vec3(0.0), bgPx.rgb - bgPx.rgb * brightFactor);
                color.a = 1.0;
                currentBgDrawn = bgNum;
            } else {
                color.rgb = bgPx.rgb;
                color.a = 1.0;
                currentBgDrawn = bgNum;
            }
        }
    }
    for(int i=3-oamsDrawn; i>=0; i--) {
        vec4 o = fdObj(i);
        if(o.a > 0.1) {
            color = o;
            currentBgDrawn = 4;
        }
    }
    if(currentBgDrawn == 5) {
        color = backdropColor;
    }
    if(inMasterBrightMode == 1) {
        color.rgb = color.rgb + ((vec3(1.0) - color.rgb) * (inMasterBrightFactor / 16.0));
    } else if(inMasterBrightMode == 2) {
        color.rgb = color.rgb - (color.rgb * (inMasterBrightFactor / 16.0));
    }
    if (fdOut > 0.0) {
        color.rgb *= 1.0 - 0.35 * clamp(fdOut / max(fdK, 0.001), 0.0, 1.0);
    }
}
)""'''

FD_G3_FRAG_GLSL = r'''R""(
#version 420 core

uniform sampler2D myTexture;
uniform int useTexture;
uniform int polygonMode;
uniform int useFog;
uniform vec4 fogColor;
uniform float fogDepthBoundary[32];
uniform float fogDensity[32];
smooth in vec2 fragTexCoord;
smooth in vec4 fragInColor;
smooth in vec4 coords;
out vec4 color;

void main()
{
    vec4 shadedColor;
    if( useTexture == 1 ) {
        vec4 texel = texture(myTexture, fragTexCoord);
        if(polygonMode == 0) {
            shadedColor = texel * fragInColor;
        } else {
            shadedColor = texel;
        }
        if( texel.a < (4.0 / 255.0)) {
            discard;
        }
    } else {
        shadedColor = fragInColor;
    }
    if(useFog == 1) {
        float fogFactor = 0.0;
        if(coords.z < fogDepthBoundary[0]) {
            fogFactor = fogDensity[0];
        } else {
            int foundIdx = 31;
            for(int i=1; i<32; i++) {
                if(coords.z < fogDepthBoundary[i]) {
                    foundIdx = i;
                    break;
                }
            }
            if(foundIdx == 31) {
                fogFactor = fogDensity[foundIdx];
            } else {
                float denom = max(1e-6, fogDepthBoundary[foundIdx] - fogDepthBoundary[foundIdx-1]);
                float t = clamp((coords.z - fogDepthBoundary[foundIdx-1]) / denom, 0.0, 1.0);
                fogFactor = mix(fogDensity[foundIdx - 1], fogDensity[foundIdx], t);
            }
        }
        color = mix(shadedColor, fogColor, fogFactor);
    } else {
        color = shadedColor;
    }
}
)""'''


def patch_widescreen_single(libntr_dir):
    # 1. Add SIM_CONFIG_SCREEN_LAYOUT_SINGLE to sim_config.h and sim_config.c
    sch = os.path.join(libntr_dir, "include", "simulator", "config", "sim_config.h")
    patch_once(
        sch,
        "    SIM_CONFIG_SCREEN_LAYOUT_LARGE /* One large screen and one small screen next to it */\n} SIM_config_screen_layout_type;",
        "    SIM_CONFIG_SCREEN_LAYOUT_LARGE, /* One large screen and one small screen next to it */\n"
        "    SIM_CONFIG_SCREEN_LAYOUT_SINGLE /* FullDex single-screen widescreen */\n} SIM_config_screen_layout_type;",
        "SIM_CONFIG_SCREEN_LAYOUT_SINGLE",
    )
    scc = os.path.join(libntr_dir, "libraries", "sim", "src", "config", "sim_config.c")
    patch_once(
        scc,
        '        case SIM_CONFIG_SCREEN_LAYOUT_LARGE:\n            ret = "large";\n            break;',
        '        case SIM_CONFIG_SCREEN_LAYOUT_LARGE:\n            ret = "large";\n            break;\n'
        '        case SIM_CONFIG_SCREEN_LAYOUT_SINGLE:\n            ret = "single";\n            break;',
        "SIM_CONFIG_SCREEN_LAYOUT_SINGLE",
    )
    patch_once(
        scc,
        '    } else if (strcmp(str, "large") == 0) {\n        ret = SIM_CONFIG_SCREEN_LAYOUT_LARGE;\n    }',
        '    } else if (strcmp(str, "large") == 0) {\n        ret = SIM_CONFIG_SCREEN_LAYOUT_LARGE;\n'
        '    } else if (strcmp(str, "single") == 0) {\n        ret = SIM_CONFIG_SCREEN_LAYOUT_SINGLE;\n    }',
        'strcmp(str, "single")',
    )
    # 2. Replace g2_fragment.glsl and g3_fragment.glsl with widescreen + fog-fixed shaders
    wr(os.path.join(libntr_dir, "libraries", "sim", "src", "shaders", "g2_fragment.glsl"), FD_G2_FRAG_GLSL)
    wr(os.path.join(libntr_dir, "libraries", "sim", "src", "shaders", "g3_fragment.glsl"), FD_G3_FRAG_GLSL)
    # 3. Widen 3D projection in sim_g3_GlobalState.cpp
    gs = os.path.join(libntr_dir, "libraries", "sim", "src", "sim_g3_GlobalState.cpp")
    patch_once(
        gs,
        "namespace SIM::G3 {\n",
        'extern "C" float g_fdWideScale;\nnamespace SIM::G3 {\n',
        "g_fdWideScale",
    )
    patch_once(
        gs,
        "        glVerts[i].x = screenX;\n        glVerts[i].y = screenY;",
        "        glVerts[i].x = screenX / (g_fdWideScale > 1.0f ? g_fdWideScale : 1.0f);\n        glVerts[i].y = screenY;",
        "screenX / (g_fdWideScale",
    )
    # 4. Widen BoxTest frustum culling in sim_g3_CommandHandler.cpp so edge 3D chunks never pop out
    ch = os.path.join(libntr_dir, "libraries", "sim", "src", "sim_g3_CommandHandler.cpp")
    patch_once(
        ch,
        "namespace SIM::G3 {\n",
        'extern "C" float g_fdWideScale;\nnamespace SIM::G3 {\n',
        "g_fdWideScale",
    )
    patch_once(
        ch,
        "    for(int i=0; i < 8; i++) {\n        calculateVtxFx(&cube[i][0], &cube[i][1], &cube[i][2], &cube[i][3]);\n    }",
        "    const float ws = g_fdWideScale > 1.0f ? g_fdWideScale : 1.0f;\n"
        "    for(int i=0; i < 8; i++) {\n"
        "        calculateVtxFx(&cube[i][0], &cube[i][1], &cube[i][2], &cube[i][3]);\n"
        "        if (ws > 1.0f) cube[i][0] = (fx32)((float)cube[i][0] / ws);\n"
        "    }",
        "cube[i][0] / ws",
    )
# FULLDEX_FF_INPUT: a separate string so a host test can compile this merge logic as it ships.
FD_FF_INPUT_CODE = r"""
// One edge detector across the keyboard, touch and all attached pads.
static bool s_fdFastKey, s_fdCapKey, s_fdFastTouch;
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
    if (focusLost) {
      p.ff = false;
      p.triggers[0] = p.triggers[1] = {};
    }
    p.btn = p.stick = 0;
  }
  FD_ApplyControllerMask();
  FD_FastForwardUpdate();
}
"""


def patch_sim_input_cpp(libntr_dir):
    # Touch screen persistence, safe empty-rect guard, and Android SDL_GameController support in sim_Input.cpp
    # (Runs AFTER ntr_ios.py so ntr_ios.py patches all 5 FD_TOUCHPAD guards and appends FD_PadBit first.)
    si = os.path.join(libntr_dir, "libraries", "sim", "src", "sim_Input.cpp")
    patch_once(
        si,
        "namespace SIM::Input {\n",
        """#if defined(FD_TOUCHPAD)
#include "fd_view.h"
#include "native_playback.h"
extern "C" void FD_MenuToggle(void) __attribute__((weak));
#endif

namespace SIM::Input {
#if defined(SDK_BUILD_ANDROID) || defined(SDK_BUILD_IOS)
// Every game controller is opened, and their buttons are merged: a handheld such as the
// Mangmi Air X shows its built-in pad and an Xbox-style pad as two controllers, and SDL
// only sends events for controllers that are open.
struct FdPad { SDL_GameController *gc; SDL_JoystickID id; unsigned btn; unsigned stick; bool ff; FastForwardTrigger triggers[2]; };
static FdPad s_fdPads[8];
static int s_fdJoyCount = -1;
static unsigned s_fdPadApplied = 0;
static FdPad *FD_PadFor(SDL_JoystickID id) {
  for (FdPad &p : s_fdPads)
    if (p.gc && p.id == id) return &p;
  return nullptr;
}
static void FD_ApplyControllerMask() {
  unsigned want = 0;
  for (const FdPad &p : s_fdPads)
    if (p.gc) want |= p.btn | p.stick;
  const unsigned diff = want ^ s_fdPadApplied;
  for (int b = 0; b < 12; b++) {
    if ((diff >> b) & 1u) {
      const int down = ((want >> b) & 1u) != 0;
      const u16 m = (u16)(1u << b);
      if (b < 10) s_reg_PAD_KEYINPUT = down ? (u16)(s_reg_PAD_KEYINPUT & ~m) : (u16)(s_reg_PAD_KEYINPUT | m);
      else *(vu16 *)HW_BUTTON_XY_BUF = down ? (u16)(*(vu16 *)HW_BUTTON_XY_BUF & ~m) : (u16)(*(vu16 *)HW_BUTTON_XY_BUF | m);
      FD_Merged_NoteKey(b, down);
    }
  }
  s_fdPadApplied = want;
}
""" + FD_FF_INPUT_CODE + """
static void FD_ControllerInput(FdPad *pad, int input, bool down) {
  if (!pad) return;
  const auto &cfg = NativePlayback::Current();
  const int action = cfg.PadAction(input);
  if (action == Controls::FAST) {
    pad->ff = down;
    FD_FastForwardUpdate();
  } else if (action == Controls::MENU && down) {
    if (FD_MenuToggle) FD_MenuToggle();
  } else if (action == Controls::SWAP && down && !cfg.paused) {
    if (FD_ToggleBottomOverlay) FD_ToggleBottomOverlay();
  } else if (action >= Controls::A && action <= Controls::RIGHT && !cfg.paused) {
    // DS register bits in Controls::Action order.
    static const unsigned bits[] = {0, 1, 10, 11, 9, 8, 3, 2, 6, 7, 5, 4};
    const unsigned bit = 1u << bits[action];
    if (down) pad->btn |= bit;
    else pad->btn &= ~bit;
    if (down && (bit & 12) && (pad->btn & 12) == 12 && !(pad->btn & 768) && FD_MenuToggle) FD_MenuToggle();
    FD_ApplyControllerMask();
  }
}
#endif
""",
        "s_fdPads",
    )
    patch_once(
        si,
        "  // Check Joysticks\n  if (sSDLJoystick == NULL && SDL_NumJoysticks() >= 1) {\n    sSDLJoystick = SDL_JoystickOpen(0);",
        """  // Check Joysticks (on Android/iOS use SDL_GameController and skip accelerometers)
#if defined(SDK_BUILD_ANDROID) || defined(SDK_BUILD_IOS)
  {
    bool lost = false;
    for (FdPad &p : s_fdPads) {
      if (p.gc && !SDL_GameControllerGetAttached(p.gc)) {
        fprintf(stderr, "[fdinput] controller %d removed\\n", (int)p.id);
        SDL_GameControllerClose(p.gc);
        p = FdPad();
        lost = true;
      }
    }
    if (lost) { FD_FastForwardUpdate(); FD_ApplyControllerMask(); } /* (a pad removed while its trigger held drops only its own flag) */
    const int joys = SDL_NumJoysticks();
    if (joys != s_fdJoyCount || lost) {
      s_fdJoyCount = joys;
      // (libsim starts only SDL's joysticks, and FullDex's launcher has quit SDL by then; without the
      // game controller subsystem, controllers open but SDL never turns their buttons into controller events)
      if (!SDL_WasInit(SDL_INIT_GAMECONTROLLER)) SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER);
      SDL_GameControllerEventState(SDL_ENABLE);
      for (int ji = 0; ji < joys; ji++) {
        if (!SDL_IsGameController(ji) || FD_PadFor(SDL_JoystickGetDeviceInstanceID(ji))) continue;
        for (FdPad &p : s_fdPads) {
          if (p.gc) continue;
          p.gc = SDL_GameControllerOpen(ji);
          if (p.gc) {
            p.id = SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(p.gc));
            fprintf(stderr, "[fdinput] controller %d opened: %s\\n", (int)p.id, SDL_GameControllerName(p.gc));
            ImGui_ImplSDL2_SetGamepadMode(ImGui_ImplSDL2_GamepadMode_AutoAll);
          }
          break;
        }
      }
    }
  }
  goto skip_joy_open;
  if (0) {
#else
  if (sSDLJoystick == NULL && SDL_NumJoysticks() >= 1) {
    sSDLJoystick = SDL_JoystickOpen(0);
#endif""",
        "SDL_GameControllerOpen(ji)",
    )
    patch_once(
        si,
        "  SDL_Event Event;",
        "  skip_joy_open:\n  SDL_Event Event;",
        "skip_joy_open:",
    )
    patch_once(
        si,
        """  bool touchDown = false;
  int touchX, touchY = 0;
  int windowHeight, windowWidth = 0;""",
        """  static bool touchDown = false;
  static int s_fdTouchHold = 0;
  static int touchX = 0, touchY = 0;
  int windowHeight = 0, windowWidth = 0;""",
        "s_fdTouchHold",
    )
    patch_once(
        si,
        """    if (Event.type == SDL_JOYBUTTONDOWN) {
      HandleJoystickKeyDown(Event.jbutton.button);
    }""",
        """#if defined(SDK_BUILD_ANDROID) || defined(SDK_BUILD_IOS)
    if (Event.type == SDL_CONTROLLERBUTTONDOWN || Event.type == SDL_CONTROLLERBUTTONUP) {
      if (Event.cbutton.button <= SDL_CONTROLLER_BUTTON_DPAD_RIGHT)
        FD_ControllerInput(FD_PadFor(Event.cbutton.which), Event.cbutton.button, Event.type == SDL_CONTROLLERBUTTONDOWN);
    }
    if (Event.type == SDL_CONTROLLERAXISMOTION) {
      const int dz = 10000;
      FdPad *pad = FD_PadFor(Event.caxis.which);
      if (pad && (Event.caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERLEFT || Event.caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERRIGHT)) {
        const int index = Event.caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERRIGHT;
        auto &trigger = pad->triggers[index];
        const bool was = trigger.held;
        if (trigger.Update(Event.caxis.value / 32767.0f) != was)
          FD_ControllerInput(pad, Controls::IN_LT + index, trigger.held);
      }
      if (!pad) {
      } else if (Event.caxis.axis == SDL_CONTROLLER_AXIS_LEFTX) {
        pad->stick &= ~((1u << 4) | (1u << 5));
        if (Event.caxis.value > dz) pad->stick |= (1u << 4);
        else if (Event.caxis.value < -dz) pad->stick |= (1u << 5);
        FD_ApplyControllerMask();
      } else if (Event.caxis.axis == SDL_CONTROLLER_AXIS_LEFTY) {
        pad->stick &= ~((1u << 6) | (1u << 7));
        if (Event.caxis.value < -dz) pad->stick |= (1u << 6);
        else if (Event.caxis.value > dz) pad->stick |= (1u << 7);
        FD_ApplyControllerMask();
      }
    }
#else
    if (Event.type == SDL_JOYBUTTONDOWN) {
      HandleJoystickKeyDown(Event.jbutton.button);
    }
#endif""",
        "FD_PadFor(Event.cbutton.which)",
    )
    patch_once(
        si,
        """    if (Event.type == SDL_JOYBUTTONUP) {
      HandleJoystickKeyUp(Event.jbutton.button);
    }
    if (Event.type == SDL_JOYHATMOTION) {""",
        """#if !defined(SDK_BUILD_ANDROID) && !defined(SDK_BUILD_IOS)
    if (Event.type == SDL_JOYBUTTONUP) {
      HandleJoystickKeyUp(Event.jbutton.button);
    }
    if (Event.type == SDL_JOYHATMOTION) {""",
        "#if !defined(SDK_BUILD_ANDROID) && !defined(SDK_BUILD_IOS)\n    if (Event.type == SDL_JOYBUTTONUP)",
    )
    patch_once(
        si,
        """    if (Event.type == SDL_MOUSEBUTTONDOWN || Event.type == SDL_FINGERDOWN) {""",
        """#endif
    if (Event.type == SDL_MOUSEBUTTONDOWN || Event.type == SDL_FINGERDOWN) {""",
        "#endif\n    if (Event.type == SDL_MOUSEBUTTONDOWN || Event.type == SDL_FINGERDOWN)",
    )
    patch_once(
        si,
        """      if(Event.type == SDL_FINGERDOWN) {
        touchDown = true;
        touchX = (int)(Event.tfinger.x * (float)windowWidth);
        touchY = (int)(Event.tfinger.y * (float)windowHeight);
      }""",
        """      if(Event.type == SDL_FINGERDOWN) {
        touchDown = true;
        s_fdTouchHold = 4;
        touchX = (int)(Event.tfinger.x * (float)windowWidth);
        touchY = (int)(Event.tfinger.y * (float)windowHeight);
      }""",
        "s_fdTouchHold = 4;",
    )
    patch_once(
        si,
        """  // Convert touch coordinate to DS screen coordinates
  if (x >= touchPanelCoords[0] && x <= touchPanelCoords[2] &&
      y >= touchPanelCoords[1] && y <= touchPanelCoords[3]) {
    s_tpData.x = (u16)map(x, touchPanelCoords[0], touchPanelCoords[2], 0,
                          SIM_NDS_SCREEN_WIDTH);
    s_tpData.y = (u16)map(y, touchPanelCoords[1], touchPanelCoords[3], 0,
                          SIM_NDS_SCREEN_HEIGHT);
  } else {
    s_tpData.validity = 0;
    s_tpData.touch = 0;
  }""",
        """#if defined(SDK_BUILD_NX) || defined(SDK_BUILD_OUNCE) || defined(FD_TOUCHPAD)
  const bool fdTouching = touchDown || s_fdTouchHold > 0;
  if (fdTouching) {
    s_tpData.validity = 0;
    s_tpData.touch = 1;
    if (!touchDown && s_fdTouchHold > 0) s_fdTouchHold--;
  } else if (!sTouchButtonDown) {
    s_tpData.validity = 0;
    s_tpData.touch = 0;
  }
#endif
  // Convert touch coordinate to DS screen coordinates
  if (simConfig->screenLayout == SIM_CONFIG_SCREEN_LAYOUT_SINGLE) {
#if defined(FD_TOUCHPAD)
    int dsX = 0, dsY = 0;
    if (s_tpData.touch && FD_Merged_MapTouch(x, y, windowWidth, windowHeight, &dsX, &dsY)) {
      s_tpData.x = (u16)dsX;
      s_tpData.y = (u16)dsY;
    } else {
      s_tpData.validity = 0;
      s_tpData.touch = 0;
    }
#endif
  } else if (touchPanelCoords[2] > touchPanelCoords[0] &&
      touchPanelCoords[3] > touchPanelCoords[1] &&
      x >= (int)touchPanelCoords[0] && x <= (int)touchPanelCoords[2] &&
      y >= (int)touchPanelCoords[1] && y <= (int)touchPanelCoords[3]) {
    s_tpData.x = (u16)map(x, touchPanelCoords[0], touchPanelCoords[2], 0,
                          SIM_NDS_SCREEN_WIDTH);
    s_tpData.y = (u16)map(y, touchPanelCoords[1], touchPanelCoords[3], 0,
                          SIM_NDS_SCREEN_HEIGHT);
  } else {
    s_tpData.validity = 0;
    s_tpData.touch = 0;
  }""",
        "const bool fdTouching = touchDown || s_fdTouchHold > 0;",
    )
    patch_once(
        si,
        "extern \"C\" void FD_PadBit(int bit, int down) {\n  if (bit < 0 || bit > 11) return;",
        "extern \"C\" void FD_PadBit(int bit, int down) {\n  if (bit < 0 || bit > 11) return;\n  FD_Merged_NoteKey(bit, down);",
        "FD_Merged_NoteKey(bit, down);",
    )
    # Check the remapped key before libsim's fixed DS keys. Space (libsim's
    # frame cap key) remains an independent shortcut.
    patch_once(
        si,
        "    if (Event.type == SDL_KEYDOWN) {\n      int keyRead = Event.key.keysym.sym;",
        """    if ((Event.type == SDL_KEYDOWN || Event.type == SDL_KEYUP) &&
        Event.key.keysym.scancode != SDL_SCANCODE_UNKNOWN &&
        Event.key.keysym.scancode == NativePlayback::Current().controls.Key(Controls::FAST)) {
      s_fdFastKey = Event.type == SDL_KEYDOWN;
      FD_FastForwardUpdate();
      continue;
    }
    if (Event.type == SDL_KEYDOWN) {
      int keyRead = Event.key.keysym.sym;""",
        "s_fdFastKey = Event.type",
    )
    patch_once(
        si,
        """      } else if(keyRead == simConfig->padSettings.frameCapKey) {
        SIM_SetFastForward(true);
        SDL_GL_SetSwapInterval(0);
      }""",
        """      } else if(keyRead == simConfig->padSettings.frameCapKey) {
        FD_FastForwardCapKey(1); /* FULLDEX_FF_INPUT_KEYDOWN */
      }""",
        "FULLDEX_FF_INPUT_KEYDOWN",
    )
    patch_once(
        si,
        """      } else if(keyRead == simConfig->padSettings.frameCapKey) {
        SIM_SetFastForward(false);
        SDL_GL_SetSwapInterval(simConfig->vsyncInterval);
      }""",
        """      } else if(keyRead == simConfig->padSettings.frameCapKey) {
        FD_FastForwardCapKey(0); /* FULLDEX_FF_INPUT_KEYUP */
      }""",
        "FULLDEX_FF_INPUT_KEYUP",
    )


# FULLDEX_FF2_SHOW: a separate string so a host test can compile this pacing code as it ships.
FD_FF2_SHOW_CODE = r"""
// FULLDEX_FF2_SHOW: the pictures fast forward makes are on a schedule 55 ms apart (about 18 a second), like the
// vblank schedule: show the first full vblank (not a repeat) at or after the due time, then move the due time 55 ms
// on. Spacing from the last shown picture's time would show only every other full vblank when the game makes them
// 50 ms apart, about 10 pictures a second. A capture vblank is always shown, since the game reads it back.
static bool FD_FastForwardShowPicture(u64 now, bool full, bool capture) {
  if (!full && !capture) return false;
  if (now < s_fdFfShowDue) {
    if (!capture) return false;
    s_fdFfPictures++; /* capture: shown anyway, the schedule keeps its next time */
    return true;
  }
  s_fdFfPictures++;
  s_fdFfShowDue += 55000000ull;
  if (s_fdFfShowDue <= now) s_fdFfShowDue = now + 55000000ull; /* more than one interval behind */
  return true;
}
"""


def patch_sim_main_cpp(libntr_dir):
    p = os.path.join(libntr_dir, "libraries", "sim", "src", "sim_main.cpp")
    wide_globals = r'''
#include "fd_view.h"
#include <errno.h>
#include "native_playback.h"
extern "C" unsigned g_fdPlaybackEvents;
static int s_fdG3Width = SIM_NDS_SCREEN_WIDTH;
static int s_fdG3Scale = 1;
static int s_fdViewNow = 0; /* DrawEngine hands its layers to FullDex's view (fd_view.h) instead of drawing them */
extern "C" int FD_IsSingleLayout(void) { return s_SIM_config.screenLayout == SIM_CONFIG_SCREEN_LAYOUT_SINGLE ? 1 : 0; }
extern "C" int FD_ViewDrawing(void) { return s_fdViewNow; }
/* The next vblank shows the last picture again (FD_ViewRepeat): the game set nothing new to draw since the
 * last one (HeartGold's main loop, patched by hgss_build_android.py, after the first of its two waits). */
static int s_fdRepeatVBlank = 0;
extern "C" void FD_RepeatNextVBlank(void) { s_fdRepeatVBlank = 1; }
/* The time the frame schedule slept (the 16.6 ms vblank schedule): the view's timing log shows it, the time to spare. */
/* The vblank before this one ended after its time on the schedule. A vblank that only shows the last picture again is
   then not presented: the screen already shows that picture, and waiting for the display's next refresh to show it a
   second time would put the game a refresh further behind (a picture that takes 17 to 33 ms then costs three
   refreshes a game frame, 40 vblanks a second; without the second present it costs two, the game's full speed). */
static bool s_fdLate = false;
static u64 s_fdSleptNs = 0;
extern "C" unsigned long long FD_TakeSleptNs(void) { const u64 n = s_fdSleptNs; s_fdSleptNs = 0; return n; }
/* The game's vblanks, counted whether or not a picture is made: what the view steps its own motion by (the opponent
   moved to its place in a wide battle), so fast forward, which makes a picture for few of them, moves it as fast as
   the game. */
static unsigned s_fdVBlankCount = 0;
extern "C" unsigned FD_VBlankCount(void) { return s_fdVBlankCount; }
'''
    patch_once(
        p,
        "void SIM_SetInternalResolution(int internalRes) {\n",
        wide_globals + "\nvoid SIM_SetInternalResolution(int internalRes) {\n",
        "static int s_fdViewNow",
    )
    patch_once(
        p,
        """void SIM_SetInternalResolution(int internalRes) {
  glBindTexture(GL_TEXTURE_2D, g3RenderTextureId);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8,
               SIM_NDS_SCREEN_WIDTH * s_SIM_config.internalResolutionScale,
               SIM_NDS_SCREEN_HEIGHT * 2 * s_SIM_config.internalResolutionScale,
               0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);

  glBindRenderbuffer(GL_RENDERBUFFER, g3RenderBufferId);
  glRenderbufferStorage(
      GL_RENDERBUFFER, GL_DEPTH24_STENCIL8,
      SIM_NDS_SCREEN_WIDTH * s_SIM_config.internalResolutionScale,
      SIM_NDS_SCREEN_HEIGHT * 2 * s_SIM_config.internalResolutionScale);
}""",
        """void SIM_SetInternalResolution(int internalRes) {
  (void)internalRes;
  int sc = s_SIM_config.internalResolutionScale;
  if (sc < 1) sc = 1;
  float ws = g_fdWideScale > 1.0f ? g_fdWideScale : 1.0f;
  s_fdG3Width = (int)(SIM_NDS_SCREEN_WIDTH * ws + 0.5f) * sc;
  s_fdG3Scale = sc;
  glBindTexture(GL_TEXTURE_2D, g3RenderTextureId);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8,
               s_fdG3Width,
               SIM_NDS_SCREEN_HEIGHT * 2 * sc,
               0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);

  glBindRenderbuffer(GL_RENDERBUFFER, g3RenderBufferId);
  glRenderbufferStorage(
      GL_RENDERBUFFER, GL_DEPTH24_STENCIL8,
      s_fdG3Width,
      SIM_NDS_SCREEN_HEIGHT * 2 * sc);
}""",
        "s_fdG3Width = (int)(SIM_NDS_SCREEN_WIDTH",
    )
    patch_once(
        p,
        "  // write all OAMs to the textures based on their priorities\n",
        """  if (s_fdViewNow) {
    // FullDex's view composes the screen itself (fd_view.h): the layers as drawn, the registers, no GL quad.
    FdEngineLayers fe;
    memset(&fe, 0, sizeof(fe));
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
    fe.obj[0] = isSub ? oam0sTex : oam0Tex;
    fe.obj[1] = isSub ? oam1sTex : oam1Tex;
    fe.obj[2] = isSub ? oam2sTex : oam2Tex;
    fe.obj[3] = isSub ? oam3sTex : oam3Tex;
    fe.objWin = isSub ? objWindowsTex : objWindowTex;
    const u32 fdOfs[4] = { isSub ? s_reg_G2S_DB_BG0OFS : s_reg_G2_BG0OFS, isSub ? s_reg_G2S_DB_BG1OFS : s_reg_G2_BG1OFS,
                           isSub ? s_reg_G2S_DB_BG2OFS : s_reg_G2_BG2OFS, isSub ? s_reg_G2S_DB_BG3OFS : s_reg_G2_BG3OFS };
    for (int b = 0; b < 4; b++) { fe.hofs[b] = fdOfs[b] & 0x1FF; fe.vofs[b] = (fdOfs[b] >> 16) & 0x1FF; }
    fe.bgVram = isSub ? s_HW_DB_BG_VRAM : s_HW_BG_VRAM;
    fe.bgVramSize = isSub ? sizeof(s_HW_DB_BG_VRAM) : sizeof(s_HW_BG_VRAM);
    fe.objVram = isSub ? s_HW_DB_OBJ_VRAM : s_HW_OBJ_VRAM;
    fe.objVramSize = isSub ? sizeof(s_HW_DB_OBJ_VRAM) : sizeof(s_HW_OBJ_VRAM);
    fe.bgPltt = isSub ? s_HW_DB_BG_PLTT : s_HW_BG_PLTT;
    fe.objPltt = isSub ? s_HW_DB_OBJ_PLTT : s_HW_OBJ_PLTT;
    fe.oam = isSub ? s_HW_DB_OAM : s_HW_OAM;
    if (!isSub) {
      fe.dispcapcnt = &s_reg_GX_DISPCAPCNT;
      fe.lcdcVram = s_HW_LCDC_VRAM;
      fe.vramcnt[0] = s_reg_GX_VRAMCNT_A; fe.vramcnt[1] = s_reg_GX_VRAMCNT_B;
      fe.vramcnt[2] = s_reg_GX_VRAMCNT_C; fe.vramcnt[3] = s_reg_GX_VRAMCNT_D;
    }
    FD_ViewEngine(isSub, &fe);
#ifdef SDK_TRACY_ENABLE
    TracyCZoneEnd(ctx);
#endif
    return;
  }
  // write all OAMs to the textures based on their priorities
""",
        "FD_ViewEngine(isSub, &fe);",
    )
    patch_once(
        p,
        """    // Scale the viewport to the correct aspect ratio and center it
    switch (s_SIM_config.screenLayout) {
    default:
    case SIM_CONFIG_SCREEN_LAYOUT_VERTICAL:
      aspectRatio = 256.0f / 384.0f;
      break;
    case SIM_CONFIG_SCREEN_LAYOUT_HORIZONTAL:
      aspectRatio = 512.0f / 192.0f;
      break;
    case SIM_CONFIG_SCREEN_LAYOUT_LARGE:
      aspectRatio = 768.0f / 384.0f;
      break;
    }""",
        """    // Scale the viewport to the correct aspect ratio and center it
    switch (s_SIM_config.screenLayout) {
    default:
    case SIM_CONFIG_SCREEN_LAYOUT_VERTICAL:
      g_fdWideScale = 1.0f;
      aspectRatio = 256.0f / 384.0f;
      break;
    case SIM_CONFIG_SCREEN_LAYOUT_HORIZONTAL:
      g_fdWideScale = 1.0f;
      aspectRatio = 512.0f / 192.0f;
      break;
    case SIM_CONFIG_SCREEN_LAYOUT_LARGE:
      g_fdWideScale = 1.0f;
      aspectRatio = 768.0f / 384.0f;
      break;
    case SIM_CONFIG_SCREEN_LAYOUT_SINGLE:
      // FullDex's view: the whole window, the 3D world as wide as the view (no view: the vertical layout)
      if (FD_ViewOn()) {
        g_fdWideScale = FD_ViewWideScale(windowWidth, windowHeight);
        aspectRatio = windowHeight > 0 ? (float)windowWidth / (float)windowHeight : (16.0f / 9.0f);
      } else {
        g_fdWideScale = 1.0f;
        aspectRatio = 256.0f / 384.0f;
      }
      break;
    }
    {
      int wantW = (int)(SIM_NDS_SCREEN_WIDTH * g_fdWideScale + 0.5f) * (s_SIM_config.internalResolutionScale > 0 ? s_SIM_config.internalResolutionScale : 1);
      if (wantW != s_fdG3Width || s_SIM_config.internalResolutionScale != s_fdG3Scale) {
        SIM_SetInternalResolution(s_SIM_config.internalResolutionScale);
      }
    }""",
        "g_fdWideScale = FD_ViewWideScale(windowWidth, windowHeight);",
    )
    patch_once(
        p,
        """    // Draw MAIN engine
    DrawEngine(FALSE);

    // SUB engine
    DrawEngine(TRUE);""",
        """    if (s_SIM_config.screenLayout == SIM_CONFIG_SCREEN_LAYOUT_SINGLE && FD_ViewOn()) {
      s_fdViewNow = 1;
      DrawEngine(FALSE);
      DrawEngine(TRUE);
      s_fdViewNow = 0;
      FD_ViewFrame(windowWidth, windowHeight, g3FrameBuffer, s_fdG3Width, SIM_NDS_SCREEN_HEIGHT * 2 * s_fdG3Scale,
                   (s_reg_GX_POWCNT >> 15) != 0 ? 1 : 0, SIM::GUI::IsGameLogicPaused() ? 1 : 0);
    } else {
      DrawEngine(FALSE);
      DrawEngine(TRUE);
    }
    } /* FULLDEX_REPEAT_VBLANK_END */""",
        "FD_ViewFrame(windowWidth, windowHeight, g3FrameBuffer",
    )
    # libsim's frame limit made each vblank at least 16.6 ms long. With the vblanks that only show the last picture
    # again (FD_ViewRepeat) the game's two vblanks a frame differ in length, and a short one then slept the time a long
    # one before it ran over. The vblanks' ends now keep to a schedule 16.6 ms apart; more than two vblanks behind, it
    # starts again from now. The cap is the same: no vblank ends before its time.
    patch_once(
        p,
        """      // 60 Fps
      if (frameNs < 16600000) {
        u64 frameTimeRemaining = 16600000 - frameNs;
        u64 frameTimeRemainingMs = frameTimeRemaining / 1000000;
        if (frameTimeRemainingMs > 1) {
          SDL_Delay(frameTimeRemainingMs - 1);
        }
      }
""",
        """      // FULLDEX_VBLANK_SCHEDULE
      static NativePlayback::Schedule schedule;
      const u64 fdNow = (u64)curTime.tv_sec * 1000000000ull + (u64)curTime.tv_nsec;
      const u64 s_fdVBlankDue = schedule.Deadline(fdNow, fdSpeed);
      s_fdLate = schedule.late;
      if (fdNow < s_fdVBlankDue) {
        s_fdSleptNs += s_fdVBlankDue - fdNow;
        struct timespec fdDue;
        fdDue.tv_sec = (time_t)(s_fdVBlankDue / 1000000000ull);
        fdDue.tv_nsec = (long)(s_fdVBlankDue % 1000000000ull);
        while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &fdDue, NULL) == EINTR) {
        }
      }
""",
        "FULLDEX_VBLANK_SCHEDULE",
    )
    patch_once(p, "if (s_SIM_config.capFrameRate && !sFastForward) {",
               "if (s_SIM_config.capFrameRate || fdFf) { /* FULLDEX_SPEED_LIMIT */",
               "FULLDEX_SPEED_LIMIT")
    # A vblank in which the game drew nothing new: the view's last picture again, no layers cleared or drawn (the view
    # reads them again next time: they stay as drawn). libsim's menu (paused) always draws.
    patch_once(
        p,
        "    memset(bgtex, 0,\n",
        """    auto &play = NativePlayback::Current();
    static NativePlayback::SmartFast smart;
    const bool paused = SIM::GUI::IsGameLogicPaused();
    if (!paused) s_fdVBlankCount++;
    const int fdSpeed = paused ? 1 : play.Speed(smart.Update(g_fdPlaybackEvents));
    if (!paused) g_fdPlaybackEvents = 0;
    const bool fdFf = fdSpeed != 1;
    NativePlayback::gain.store(paused || (fdFf && play.ffMute) ? 0 : play.volume, std::memory_order_relaxed);
    if (fdFf != sFastForward) {
      SIM_SetFastForward(fdFf);
      SDL_GL_SetSwapInterval(fdFf ? 0 : s_SIM_config.vsyncInterval);
      fprintf(stderr, "[fdinput] fast forward %s (target %d, volume %d)\\n",
              fdFf ? "on" : "off", fdSpeed, NativePlayback::gain.load());
    }
    const bool fdViewOn = s_SIM_config.screenLayout == SIM_CONFIG_SCREEN_LAYOUT_SINGLE && FD_ViewOn() &&
                          !SIM::GUI::IsGameLogicPaused();
    bool fdFfSkip = false;
    if (fdFf) {
      // During fast forward the game runs up to the selected limit. Only some pictures are made: one
      // about every 55 ms (18 a second), on a vblank the game did not mark as the last picture again (a repeat shows
      // the same picture). A vblank the game asked to capture into a VRAM bank is always made: the game reads that
      // bank back, so skipping it would change what the game sees.
      struct timespec fdFfTime;
      clock_gettime(CLOCK_MONOTONIC, &fdFfTime);
      const u64 fdFfNow = (u64)fdFfTime.tv_sec * 1000000000ull + (u64)fdFfTime.tv_nsec;
      if (!s_fdFfWindow) {
        s_fdFfWindow = fdFfNow;
        s_fdFfShowDue = fdFfNow;
      }
      s_fdFfVBlanks++;
      const bool fdCapture = (s_reg_GX_DISPCAPCNT & 0x80000000u) != 0;
      if (fdViewOn && !FD_FastForwardShowPicture(fdFfNow, !s_fdRepeatVBlank, fdCapture)) {
        fdFfSkip = true;
      }
    } else if (s_fdFfWindow) {
      s_fdFfWindow = s_fdFfShowDue = s_fdFfVBlanks = s_fdFfPictures = 0;
    }
    const bool fdRepeat = !fdFf && s_fdRepeatVBlank && !SIM::GUI::IsGameLogicPaused() && /* FULLDEX_REPEAT_VBLANK */
                          s_SIM_config.screenLayout == SIM_CONFIG_SCREEN_LAYOUT_SINGLE && FD_ViewOn() &&
                          FD_ViewRepeat(windowWidth, windowHeight);
    s_fdRepeatVBlank = 0;
    const bool fdLateRepeat = fdRepeat && s_fdLate;
    if (!fdRepeat && !fdFfSkip) {
    memset(bgtex, 0,
""",
        "FULLDEX_REPEAT_VBLANK */",
    )
    patch_once(
        p,
        "extern \"C\" unsigned long long FD_TakeSleptNs(void) { const u64 n = s_fdSleptNs; s_fdSleptNs = 0; return n; }\n",
        "extern \"C\" unsigned long long FD_TakeSleptNs(void) { const u64 n = s_fdSleptNs; s_fdSleptNs = 0; return n; }\n"
        "/* FULLDEX_FF_STATE: fast forward's picture budget and the vblanks and pictures since its last log line */\n"
        "static u64 s_fdFfWindow = 0;  /* when the log line's window began, 0 while fast forward is not held */\n"
        "static u64 s_fdFfShowDue = 0; /* the due time of the next scheduled picture */\n"
        "static u64 s_fdFfVBlanks = 0;\n"
        "static u64 s_fdFfPictures = 0;\n" + FD_FF2_SHOW_CODE,
        "FULLDEX_FF_STATE",
    )
    patch_once(
        p,
        """    SDL_GL_SwapWindow(window);

    if(sChangeInternalResAfterRender) {""",
        """    if (!fdFfSkip && !fdLateRepeat) SDL_GL_SwapWindow(window); /* FULLDEX_FF_SKIP: no picture made, nothing new to show */

    if(sChangeInternalResAfterRender) {""",
        "FULLDEX_FF_SKIP_SWAP",
    )
    patch_once(
        p,
        "    sFullFrameTime = frameNs;\n",
        """    sFullFrameTime = frameNs;
    if (s_fdFfWindow) { /* FULLDEX_FF_LOG: what fast forward did, every 2 s */
      const u64 fdFfLogNow = (u64)curTime.tv_sec * 1000000000ull + (u64)curTime.tv_nsec;
      const u64 fdFfElapsed = fdFfLogNow - s_fdFfWindow;
      if (fdFfElapsed >= 2000000000ull) {
        const double fdFfRate = (double)s_fdFfVBlanks * 1e9 / (double)fdFfElapsed;
        fprintf(stderr, "ff: %.0f game vblanks a second (%.2fx), %.1f pictures a second\\n",
                fdFfRate, fdFfRate / 60.0, (double)s_fdFfPictures * 1e9 / (double)fdFfElapsed);
        s_fdFfWindow = fdFfLogNow;
        s_fdFfVBlanks = s_fdFfPictures = 0;
      }
    }
""",
        "FULLDEX_FF_LOG",
    )
    # The window's back buffer is cleared twice after every swap, and the view draws the whole window over it: on a
    # vblank fast forward does not show, neither clear is needed (the next picture drawn covers the window).
    patch_once(
        p,
        """    s_numG3CommandsThisFrame = 0;
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_DEPTH_BUFFER_BIT | GL_COLOR_BUFFER_BIT);""",
        """    s_numG3CommandsThisFrame = 0;
    if (!fdFfSkip) { /* FULLDEX_FF2_CLEAR_FIRST: no picture made */
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_DEPTH_BUFFER_BIT | GL_COLOR_BUFFER_BIT);
    }""",
        "FULLDEX_FF2_CLEAR_FIRST",
    )
    patch_once(
        p,
        """    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_DEPTH_BUFFER_BIT | GL_COLOR_BUFFER_BIT);

  } while (SIM::GUI::IsGameLogicPaused());""",
        """    if (!fdFfSkip) { /* FULLDEX_FF2_CLEAR_LOOP: no picture made */
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_DEPTH_BUFFER_BIT | GL_COLOR_BUFFER_BIT);
    }

  } while (SIM::GUI::IsGameLogicPaused());""",
        "FULLDEX_FF2_CLEAR_LOOP",
    )
    patch_once(
        p,
        """    if(sChangeInternalResAfterRender) {
      SIM_SetInternalResolution(sPendingInternalRes);
    }""",
        """    if(sChangeInternalResAfterRender) {
      sChangeInternalResAfterRender = false;
      SIM_SetInternalResolution(sPendingInternalRes);
    }""",
        "sChangeInternalResAfterRender = false;\n      SIM_SetInternalResolution",
    )
    patch_once(
        p,
        """  // Setup 3D Viewport
  if (s_reg_GX_POWCNT >> 15) {
    glViewport(0, SIM_NDS_SCREEN_HEIGHT * s_SIM_config.internalResolutionScale,
               SIM_NDS_SCREEN_WIDTH * s_SIM_config.internalResolutionScale,
               SIM_NDS_SCREEN_HEIGHT * s_SIM_config.internalResolutionScale);
  } else {
    glViewport(0, 0,
               SIM_NDS_SCREEN_WIDTH * s_SIM_config.internalResolutionScale,
               SIM_NDS_SCREEN_HEIGHT * s_SIM_config.internalResolutionScale);
  }""",
        """  // Setup 3D Viewport (widescreen width s_fdG3Width)
  if (s_reg_GX_POWCNT >> 15) {
    glViewport(0, SIM_NDS_SCREEN_HEIGHT * s_fdG3Scale,
               s_fdG3Width,
               SIM_NDS_SCREEN_HEIGHT * s_fdG3Scale);
  } else {
    glViewport(0, 0,
               s_fdG3Width,
               SIM_NDS_SCREEN_HEIGHT * s_fdG3Scale);
  }""",
        "s_fdG3Width,\n               SIM_NDS_SCREEN_HEIGHT * s_fdG3Scale",
    )
    launch_fn = r'''
extern "C" void FD_RomRegion(char region) __attribute__((weak));
static void FD_LaunchEnv(int argc, char **argv) {
  (void)argc; (void)argv;
  const char *rom = getenv("FULLDEX_ROM");
  const char *save = getenv("FULLDEX_SAVE");
  const char *lang = getenv("FULLDEX_LANG");
  const char *title = getenv("FULLDEX_TITLE");
  fprintf(stderr, "[native] start rom=%s save=%s lang=%s title=%s\n",
          rom ? rom : "(none)", save ? save : "(none)", lang ? lang : "(none)", title ? title : "(none)");
}
'''
    patch_once(
        p,
        "int main(int argc, char *argv[]) {\n",
        launch_fn + "\nint main(int argc, char *argv[]) {\n  FD_LaunchEnv(argc, argv); /* FULLDEX_LAUNCH */\n",
        "FULLDEX_LAUNCH",
    )
    patch_once(
        p,
        """  // Load configuration file
  if (!SIM_Config_LoadConfigFile(&s_SIM_config)) {
    // Config file does not exist. Save config file with defaults
    SIM_Config_SaveConfigFile(&s_SIM_config);
  }""",
        """  // Load configuration file
  if (!SIM_Config_LoadConfigFile(&s_SIM_config)) {
#if defined(SDK_BUILD_ANDROID) || defined(SDK_BUILD_IOS)
    s_SIM_config.screenLayout = SIM_CONFIG_SCREEN_LAYOUT_SINGLE;
    s_SIM_config.internalResolutionScale = 2;
#endif
    // Config file does not exist. Save config file with defaults
    SIM_Config_SaveConfigFile(&s_SIM_config);
  }""",
        "SIM_CONFIG_SCREEN_LAYOUT_SINGLE;\n    s_SIM_config.internalResolutionScale",
    )
    patch_once(
        p,
        """  if (romFile != NULL) {
    // Read the fields of the struct
    fread((void *)HW_ROM_HEADER_BUF, 1, 0x160, romFile);
    fclose(romFile);
  }""",
        """  if (romFile == NULL) {
    const char *fdRom = getenv("FULLDEX_ROM");
    if (fdRom && *fdRom) romFile = fopen(fdRom, "rb");
  }
  if (romFile != NULL) {
    // Read the fields of the struct
    fread((void *)HW_ROM_HEADER_BUF, 1, 0x160, romFile);
    fclose(romFile);
    const char reg = ((const char *)HW_ROM_HEADER_BUF)[0x0F];
    if (FD_RomRegion) FD_RomRegion(reg);
  }""",
        "if (FD_RomRegion) FD_RomRegion(reg);",
    )
    patch_once(
        p,
        "    SDL_GetWindowSize(window, &windowWidth, &windowHeight);",
        """#if defined(SDK_BUILD_ANDROID) || defined(SDK_BUILD_IOS)
    SDL_GetWindowSizeInPixels(window, &windowWidth, &windowHeight);
#else
    SDL_GetWindowSize(window, &windowWidth, &windowHeight);
#endif""",
        "SDL_GetWindowSizeInPixels(window, &windowWidth, &windowHeight);",
    )
    patch_once(
        p,
        "  context = SDL_GL_CreateContext(window);",
        """  context = SDL_GL_CreateContext(window);
  if (!window || !context) {
    fprintf(stderr, "[native] SDL window=%p context=%p err=%s\\n", (void *)window, (void *)context, SDL_GetError());
  }""",
        "SDL window=%p context=%p",
    )


FD_GUI_MENU = r'''
extern "C" void FD_ToggleBottomOverlay(void);
extern "C" int FD_BottomOverlayOn(void);
extern "C" int FD_GetOverlayRect(int *x, int *y, int *w, int *h, int *winW, int *winH);
static ImFont *s_fdFont = nullptr;
#include "native_menu.h"
static bool& s_fdMenuOpen = NativeMenu::menu.open;
static void FD_MenuSet(bool open) { NativeMenu::Open(open); }
extern "C" void FD_MenuToggle(void) { FD_MenuSet(!s_fdMenuOpen); }
static void FD_OverlayFrameDraw() {
  int ox = 0, oy = 0, ow = 0, oh = 0, ww = 1, wh = 1;
  if (!FD_GetOverlayRect(&ox, &oy, &ow, &oh, &ww, &wh)) return;
  ImGuiIO &io = ImGui::GetIO();
  const float sx = io.DisplaySize.x / (float)ww;
  const float sy = io.DisplaySize.y / (float)wh;
  const ImVec2 p0(ox * sx, oy * sy);
  const ImVec2 p1((ox + ow) * sx, (oy + oh) * sy);
  ImDrawList *dl = ImGui::GetBackgroundDrawList();
  dl->AddRect(ImVec2(p0.x - 3.0f, p0.y - 3.0f), ImVec2(p1.x + 3.0f, p1.y + 3.0f), IM_COL32(0, 0, 0, 170), 6.0f, 0, 6.0f);
  dl->AddRect(p0, p1, IM_COL32(255, 255, 255, 190), 4.0f, 0, 2.5f);
}
static void FD_MenuDraw() { if (!s_fdMenuOpen) FD_OverlayFrameDraw(); }
'''


G3_LIGHT_VECTOR = r'''void LightVector(u32 data)
{
    // (FullDex: the DS's 10-bit vector parts are two's complement, 1.0.9: libsim's u8s lost the top two bits and the
    // sign, so lit models came out dark. The DS turns the light by the vector matrix when the command comes.)
    auto& g3State = GetGlobalState();
    const float in[3] = { FdVec10(data), FdVec10(data >> 10), FdVec10(data >> 20) };
    const u8 lightNum = (data >> 30) & 3;
    const MtxFx44 m = g3State.GetVectorMatrix();
    FloatVec3 vector = {};
    vector.x = in[0] * FX_FX32_TO_F32(m.m[0][0]) + in[1] * FX_FX32_TO_F32(m.m[1][0]) + in[2] * FX_FX32_TO_F32(m.m[2][0]);
    vector.y = in[0] * FX_FX32_TO_F32(m.m[0][1]) + in[1] * FX_FX32_TO_F32(m.m[1][1]) + in[2] * FX_FX32_TO_F32(m.m[2][1]);
    vector.z = in[0] * FX_FX32_TO_F32(m.m[0][2]) + in[1] * FX_FX32_TO_F32(m.m[1][2]) + in[2] * FX_FX32_TO_F32(m.m[2][2]);
    g3State.SetLightVector(lightNum, vector);
}
'''

G3_NORMAL = r'''void Normal(u32 data)
{
    // (FullDex: the DS's lighting, GBATEK's formula: the normal's parts two's complement 1.0.9, the light vectors
    // already turned, specular by the shininess level (no table))
    auto& g3State = GetGlobalState();
    const float in[3] = { FdVec10(data), FdVec10(data >> 10), FdVec10(data >> 20) };
    const MtxFx44 m = g3State.GetVectorMatrix();
    float n[3];
    for (int j = 0; j < 3; j++)
        n[j] = in[0] * FX_FX32_TO_F32(m.m[0][j]) + in[1] * FX_FX32_TO_F32(m.m[1][j]) + in[2] * FX_FX32_TO_F32(m.m[2][j]);

    const auto emission = g3State.GetEmissionColor();
    const auto specular = g3State.GetSpecularColor();
    const auto diffuse = g3State.GetDiffuseColor();
    const auto ambient = g3State.GetAmbientColor();
    float color[3] = { emission.r / 255.0f, emission.g / 255.0f, emission.b / 255.0f };
    const u8 lights = g3State.GetCurrentDrawCall()->GetPolygonAttr().lightFlag;
    for (int lightNum = 0; lightNum < 4; lightNum++)
    {
        if (!((lights >> lightNum) & 1)) continue;
        const auto lc = g3State.GetLightColor(lightNum);
        const auto lv = g3State.GetLightVector(lightNum);
        float dif = -(lv.x * n[0] + lv.y * n[1] + lv.z * n[2]);
        if (dif < 0.0f) dif = 0.0f;
        // (half of the light vector and the line of sight, (0, 0, -1))
        float shine = -((lv.x * 0.5f) * n[0] + (lv.y * 0.5f) * n[1] + ((lv.z - 1.0f) * 0.5f) * n[2]);
        if (shine < 0.0f) shine = 0.0f;
        shine *= shine;
        if (shine > 1.0f) shine = 1.0f;
        const float l[3] = { lc.r / 255.0f, lc.g / 255.0f, lc.b / 255.0f };
        const float sp[3] = { specular.r / 255.0f, specular.g / 255.0f, specular.b / 255.0f };
        const float df[3] = { diffuse.r / 255.0f, diffuse.g / 255.0f, diffuse.b / 255.0f };
        const float am[3] = { ambient.r / 255.0f, ambient.g / 255.0f, ambient.b / 255.0f };
        for (int c = 0; c < 3; c++) color[c] += l[c] * (sp[c] * shine + df[c] * dif + am[c]);
    }
    RGBBytes vertexColor;
    vertexColor.r = (u8)((color[0] > 1.0f ? 1.0f : color[0]) * 255.0f);
    vertexColor.g = (u8)((color[1] > 1.0f ? 1.0f : color[1]) * 255.0f);
    vertexColor.b = (u8)((color[2] > 1.0f ? 1.0f : color[2]) * 255.0f);
    g3State.SetVertexColor(vertexColor);
}
'''


def replace_function(s, path, head, body):
    i = s.find(head)
    if i < 0 or s.count(head) != 1:
        sys.exit(f"{path}: expected 1 {head!r}")
    j = s.find("\n}\n", i)
    if j < 0:
        sys.exit(f"{path}: no end for {head!r}")
    return s[:i] + body + s[j + 3:]


def patch_sim_g3_stacks(libntr_dir):
    """libsim's matrix stacks are std::arrays of 31 (position, vector) and 1 (projection, texture) indexed with what
    the game sends: a push past the end, or a store or restore at the size itself (its checks are idx > size), is out
    of bounds, and the NDK's libc++ ends the program there (HeartGold's opening does it). As the DS: 32 position
    entries addressed by the low 5 bits, and one projection and one texture entry whatever the index."""
    hp = os.path.join(libntr_dir, "include", "simulator", "sim_g3_GlobalState.hpp")
    cp = os.path.join(libntr_dir, "libraries", "sim", "src", "sim_g3_GlobalState.cpp")
    mark = "FULLDEX_MTX_STACK"
    h = rd(hp)
    if mark not in h:
        for old in ("std::array<MtxFx44, 31> mPositionStack = {};", "std::array<MtxFx44, 31> mVectorStack = {};"):
            if h.count(old) != 1:
                sys.exit(f"{hp}: expected 1 match for {old!r}")
            h = h.replace(old, old.replace("31", "32") + " // " + mark)
        wr(hp, h)
    c = rd(cp)
    if mark in c:
        return
    for old, new, n in (
        ("mPositionStack[mPositionVectorMatrixStackPointer]", "mPositionStack[mPositionVectorMatrixStackPointer & 31]", 2),
        ("mVectorStack[mPositionVectorMatrixStackPointer]", "mVectorStack[mPositionVectorMatrixStackPointer & 31]", 2),
        ("mProjectionStack[mProjectionMatrixStackPointer]", "mProjectionStack[0]", 2),
        ("mTextureStack[mTextureMatrixStackPointer]", "mTextureStack[0]", 2),
        ("        if(idx > mPositionStack.size()) {\n            return;\n        }\n", "        idx &= 31; // " + mark + "\n", 2),
        ("        if(idx > mProjectionStack.size()) {\n            return;\n        }\n", "        idx = 0;\n", 2),
        ("        if(idx > mTextureStack.size()) {\n            return;\n        }\n", "        idx = 0;\n", 2),
    ):
        if c.count(old) != n:
            sys.exit(f"{cp}: expected {n} matches for {old[:50]!r}, found {c.count(old)}")
        c = c.replace(old, new)
    wr(cp, c)


def patch_sim_g3_lighting(libntr_dir):
    p = os.path.join(libntr_dir, "libraries", "sim", "src", "sim_g3_CommandHandler.cpp")
    s = rd(p)
    if "FdVec10" in s:
        return
    s = replace_function(s, p, "void LightVector(u32 data)\n{", G3_LIGHT_VECTOR)
    s = replace_function(s, p, "void Normal(u32 data)\n{", G3_NORMAL)
    # SPE_EMI's bit 15 turns the shininess table on; only DIF_AMB's sets the vertex color
    old = "    if(setVtxColor) {\n        g3State.SetVertexColor(specularColor);\n    }\n"
    if s.count(old) != 1:
        sys.exit(f"{p}: expected 1 SpecEmi vertex color")
    s = s.replace(old, "    (void)setVtxColor;\n")
    first = s.find("void LightVector(u32 data)")
    helper = ("// (FullDex) a DS vector part: 10 bits, two's complement, 1.0.9\n"
              "static inline float FdVec10(u32 v)\n{\n    int x = (int)(v & 0x3FF);\n"
              "    if (x & 0x200) x -= 0x400;\n    return (float)x / 512.0f;\n}\n\n")
    s = s[:first] + helper + s[first:]
    wr(p, s)


# The DS shows a swapped 3D picture until the next swap. libsim draws the 3D straight into its framebuffer and cleared
# it after each vblank that followed a swap, which is right only for a game that draws every vblank. HeartGold and
# SoulSilver wait for two vblanks a frame; the field and battles swap through the swap request between them, but
# screens that swap the 3D themselves (the Battle Factory's rentals, the move relearner, the Hall of Fame) swap
# before the first, so their 3D was gone every other vblank. The clear now waits for the next 3D drawn, or for
# the next swap's vblank when nothing was drawn.
G3_KEEP = """/* FULLDEX_G3_KEEP: the 3D picture last swapped stays until the game draws the next */
static bool s_fdG3Stale = false;
extern "C" void FD_G3ClearStale(void) {
  if (!s_fdG3Stale) return;
  s_fdG3Stale = false;
  glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

void SIM_PostRenderVBlank() {
  if (G3SIM_SwapBuffersCalledThisFrame()) {
    s_fdG3Stale = true;
    G3SIM_ResetSwapBuffersCall();
  }"""


def patch_g3_keep(libntr_dir):
    src = os.path.join(libntr_dir, "libraries", "sim", "src")
    p = os.path.join(src, "sim_main.cpp")
    patch_once(
        p,
        """void SIM_PostRenderVBlank() {
  if (G3SIM_SwapBuffersCalledThisFrame()) {
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    G3SIM_ResetSwapBuffersCall();
  }""",
        G3_KEEP,
        "FULLDEX_G3_KEEP:",
    )
    patch_once(
        p,
        "void *SIM_Render(void *arg) {\n",
        "extern \"C\" void FD_G3ClearStale(void); /* FULLDEX_G3_KEEP_DECL */\n\nvoid *SIM_Render(void *arg) {\n",
        "FULLDEX_G3_KEEP_DECL",
    )
    patch_once(
        p,
        "  g3State.FlushDrawCall();\n  g3State.DrawTransparentItems();\n",
        "  g3State.FlushDrawCall();\n  g3State.DrawTransparentItems();\n"
        "  if (G3SIM_SwapBuffersCalledThisFrame()) FD_G3ClearStale(); /* FULLDEX_G3_KEEP_EMPTY: a swap with no 3D */\n",
        "FULLDEX_G3_KEEP_EMPTY",
    )
    patch_once(
        os.path.join(src, "sim_g3_GlRenderer.cpp"),
        "    size_t vertsCount = drawCall->GetRenderVertsCount();\n    if( vertsCount != 0 )\n    {\n",
        "    size_t vertsCount = drawCall->GetRenderVertsCount();\n    if( vertsCount != 0 )\n    {\n"
        "        FD_G3ClearStale(); /* FULLDEX_G3_KEEP_DRAW (sim_main.cpp) */\n",
        "FULLDEX_G3_KEEP_DRAW",
    )
    patch_once(
        os.path.join(src, "sim_g3_GlRenderer.cpp"),
        "namespace SIM::G3 {\n",
        "extern \"C\" void FD_G3ClearStale(void); /* FULLDEX_G3_KEEP_DECL (sim_main.cpp) */\n\nnamespace SIM::G3 {\n",
        "FULLDEX_G3_KEEP_DECL",
    )


# libsim wrote each 3D draw's vertices to the start of one buffer. While an earlier draw still reads that buffer,
# Adreno's driver gives the buffer new memory for the write, so every draw cost a GPU memory allocation in the
# kernel: about a quarter of the game thread in HeartGold's field on the Air X. Writing each draw to an unused part
# of one large buffer was slower still (21.5 frames a second against 24.6), because the driver tracks use per
# buffer, not per range, and so waits for the GPU. Each draw now gives its vertices from client memory, which the
# driver copies into its own command memory at the draw. GLES 3 allows client vertex arrays only on vertex array
# object 0; nothing else draws with object 0 (libsim and ImGui keep their own), and the draw turns its three
# attributes off again after it.
G3_CLIENT_VERTS_OLD = """        glBindVertexArray(mVertexArray);
        glBindBuffer(GL_ARRAY_BUFFER, mVertexBuffer);

        if(mVertexBufferCount >= vertsCount) {
            glBufferSubData(GL_ARRAY_BUFFER, 0, sizeof(RenderVertex) * vertsCount, drawCall->GetRenderVerts());
        } else {
            glBufferData(GL_ARRAY_BUFFER, sizeof(RenderVertex) * vertsCount, drawCall->GetRenderVerts(), GL_DYNAMIC_DRAW);
            mVertexBufferCount = vertsCount;
        }
"""
G3_CLIENT_VERTS = """        /* FULLDEX_G3_CLIENT_VERTS */
        const RenderVertex *fdVerts = drawCall->GetRenderVerts();
        glBindVertexArray(0);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        for (GLuint fdAttr = 0; fdAttr < 3; fdAttr++) glEnableVertexAttribArray(fdAttr);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(RenderVertex), &fdVerts->x);
        glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(RenderVertex), &fdVerts->s);
        glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(RenderVertex), &fdVerts->r);
"""


def patch_g3_client_verts(libntr_dir):
    p = os.path.join(libntr_dir, "libraries", "sim", "src", "sim_g3_GlRenderer.cpp")
    patch_once(p, G3_CLIENT_VERTS_OLD, G3_CLIENT_VERTS, "FULLDEX_G3_CLIENT_VERTS")
    patch_once(
        p,
        "        glDrawArrays(GL_TRIANGLES, 0, vertsCount);\n",
        "        glDrawArrays(GL_TRIANGLES, 0, vertsCount);\n"
        "        for (GLuint fdAttr = 0; fdAttr < 3; fdAttr++) glDisableVertexAttribArray(fdAttr); /* FULLDEX_G3_CLIENT_VERTS_OFF */\n",
        "FULLDEX_G3_CLIENT_VERTS_OFF",
    )


def patch_gx_bgcnt_c(libntr_dir):
    """The main engine's BG0, BG1 and BG2 tiles where the game puts them, all of BG VRAM's 512 KB.

    libntr's port wraps their char base into the first 128 KB (the sub engine's size), but libsim's renderer reads the
    main engine's tiles from the char base unwrapped (sim_g2.cpp, mask 0x7FFFF), as the DS does. So a char base of
    0x20000 or more loaded the tiles in one place and drew them from another: the Battle Factory corridor's BG2
    tiles (0x20000) went to 0x0000, over BG1's empty tile 0, which then covered the screen. BG3 was never wrapped.
    """
    p = os.path.join(libntr_dir, "libraries", "gx", "src", "gx_bgcnt.c")
    wrap = "    baseBlock = baseBlock & 131071;\n    #endif\n"
    for bg, before in (("0", "\n\t#ifndef SDK_BUILD_ARM\n"), ("1", "    #ifndef SDK_BUILD_ARM\n")):
        head = (f"\tint baseBlock = 0x4000 * ((reg_G2_BG{bg}CNT & REG_G2_BG{bg}CNT_CHARBASE_MASK) >> "
                f"REG_G2_BG{bg}CNT_CHARBASE_SHIFT);")
        patch_once(p, head + "\n" + before + wrap, f"{head} /* FULLDEX_BG{bg}_CHARBASE: not wrapped */\n",
                   f"FULLDEX_BG{bg}_CHARBASE")
    patch_once(
        p,
        """		u32 blockID = (bg & REG_G2_BG2CNT_CHARBASE_MASK) >> REG_G2_BG2CNT_CHARBASE_SHIFT;
        #ifndef SDK_BUILD_ARM
        blockID = blockID % 8;
        #endif
		return (void *)(HW_BG_VRAM + offset + 0x4000 * blockID);""",
        """		u32 blockID = (bg & REG_G2_BG2CNT_CHARBASE_MASK) >> REG_G2_BG2CNT_CHARBASE_SHIFT; /* FULLDEX_BG2_CHARBASE: not wrapped */
		return (void *)(HW_BG_VRAM + offset + 0x4000 * blockID);""",
        "FULLDEX_BG2_CHARBASE",
    )


def patch_gx_vramcnt_c(libntr_dir):
    """A captured bank shown as a BG: its LCDC copy goes to BG VRAM when the bank is mapped there.

    On the DS a VRAM bank is one memory whatever it is mapped as; libsim keeps a bank's LCDC and BG views in separate
    arrays and copies nothing when the game remaps it. Display capture (ntr_view.cpp) writes the LCDC array, so the
    Elite Four's intro, which captures the field into bank C and then shows bank C as BG3's bitmap, showed the old BG
    memory there instead. Only banks a capture wrote are copied, once, when next mapped as the main engine's BG.
    """
    p = os.path.join(libntr_dir, "libraries", "gx", "src", "gx_vramcnt.c")
    patch_once(
        p,
        "static void GX_VRAMCNT_SetLCDC_ (int lcdc)\n{\n",
        """/* FULLDEX_CAPTURED_BANKS (fd_view.h) */
#include <string.h>
extern u8 s_HW_BG_VRAM[0x80000];
extern u8 s_HW_LCDC_VRAM[0xA4000];
unsigned char g_fdCapturedBanks[4];
static void FdCapturedBanksToBg (void)
{
	for (int n = 0; n < 4; n++) {
		if (!g_fdCapturedBanks[n])
			continue;
		const u8 v = n == 0 ? reg_GX_VRAMCNT_A : n == 1 ? reg_GX_VRAMCNT_B : n == 2 ? reg_GX_VRAMCNT_C : reg_GX_VRAMCNT_D;
		if ((v & 0x87) == 0x80)
			continue; /* still LCDC */
		g_fdCapturedBanks[n] = 0;
		if ((v & 0x87) == 0x81) /* the main engine's BG, at OFS x 128 KB */
			memcpy(s_HW_BG_VRAM + ((v >> 3) & 3) * 0x20000, s_HW_LCDC_VRAM + n * 0x20000, 0x20000);
	}
}

static void GX_VRAMCNT_SetLCDC_ (int lcdc)
{
""",
        "FULLDEX_CAPTURED_BANKS",
    )
    # (Every bank change ends with GX_VRAMCNT_SetLCDC_: the banks' new places are all known there.)
    patch_once(
        p,
        "\tif (lcdc & GX_VRAM_LCDC_I)\n\t\treg_GX_VRAMCNT_I = (u8)GX_VRAMCNT_I_LCDC_0x068A0000;\n}\n",
        "\tif (lcdc & GX_VRAM_LCDC_I)\n\t\treg_GX_VRAMCNT_I = (u8)GX_VRAMCNT_I_LCDC_0x068A0000;\n"
        "\tFdCapturedBanksToBg(); /* FULLDEX_CAPTURED_BANKS_CALL */\n}\n",
        "FULLDEX_CAPTURED_BANKS_CALL",
    )


def patch_sim_g2_view_uploads(libntr_dir):
    """No BG texture uploads while FullDex's view draws.

    G2SIM_DrawBG uploaded each BG's layer (256 by 384, RGBA) to a GL texture after drawing it, for libsim's own
    screen quad. FullDex's view composes from the layers in memory and libsim's quad is not drawn, so these uploads,
    up to eight a vblank, did nothing: 9% of the game thread in HeartGold's field on the Air X. The zone name it
    formatted for Tracy each time is now made only in Tracy builds.
    """
    p = os.path.join(libntr_dir, "libraries", "sim", "src", "sim_g2.cpp")
    patch_once(
        p,
        "void G2SIM_DrawBG(u8 bgNum, u8 bgMode, u8 bg03D, u8 isSub) {\n",
        'extern "C" int FD_ViewDrawing(void); /* FULLDEX_VIEW_UPLOADS_DECL (sim_main.cpp) */\n\n'
        "void G2SIM_DrawBG(u8 bgNum, u8 bgMode, u8 bg03D, u8 isSub) {\n",
        "FULLDEX_VIEW_UPLOADS_DECL",
    )
    patch_once(
        p,
        """  TracyCZone(ctx, 1);
#endif
  char zoneNameBuf[50] = {0};
  snprintf(zoneNameBuf, 49, "G2SIM_DrawBG%s%d %s", isSub ? "S" : "", bgNum,
           (bgNum == 0) && !isSub && bg03D ? "(3D)" : "");
#ifdef SDK_TRACY_ENABLE
  TracyCZoneName(ctx, zoneNameBuf, strlen(zoneNameBuf));
#endif
""",
        """  TracyCZone(ctx, 1);
  char zoneNameBuf[50] = {0}; /* FULLDEX_TRACY_ZONE_NAME: made only for Tracy */
  snprintf(zoneNameBuf, 49, "G2SIM_DrawBG%s%d %s", isSub ? "S" : "", bgNum,
           (bgNum == 0) && !isSub && bg03D ? "(3D)" : "");
  TracyCZoneName(ctx, zoneNameBuf, strlen(zoneNameBuf));
#endif
""",
        "FULLDEX_TRACY_ZONE_NAME",
    )
    patch_once(
        p,
        """  glActiveTexture(GL_TEXTURE0 + s_bgTexUnits[bgNum]);
  glBindTexture(GL_TEXTURE_2D, s_bgTextureId[bgNum]);

  glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, SIM_NDS_SCREEN_WIDTH,
                  SIM_NDS_SCREEN_HEIGHT * 2, GL_RGBA, GL_UNSIGNED_BYTE,
                  (void *)bgTexBuf);
""",
        """  if (!FD_ViewDrawing()) { /* FULLDEX_VIEW_NO_BG_UPLOAD: the view composes from bgTexBuf itself */
  glActiveTexture(GL_TEXTURE0 + s_bgTexUnits[bgNum]);
  glBindTexture(GL_TEXTURE_2D, s_bgTextureId[bgNum]);

  glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, SIM_NDS_SCREEN_WIDTH,
                  SIM_NDS_SCREEN_HEIGHT * 2, GL_RGBA, GL_UNSIGNED_BYTE,
                  (void *)bgTexBuf);
  }
""",
        "FULLDEX_VIEW_NO_BG_UPLOAD",
    )


def patch_sim_g2_direct_color(libntr_dir):
    """Direct-colour bitmap BGs in their own colours.

    libsim looked each pixel's 15-bit colour up in a palette pointer it never set (the 256-colour branch sets it), so
    such a BG drew garbage or crashed. The Elite Four's intro shows its captured field as one.
    """
    p = os.path.join(libntr_dir, "libraries", "sim", "src", "sim_g2.cpp")
    patch_once(
        p,
        """            if (color & 0x8000) {
              u8 r;
              u8 g;
              u8 b;
              SIM_u16ToRGB(pal[color], &r, &g, &b);
              G2SIM_PlotPixel(pixelBuf, r, g, b, i, line, isSub);
            }
          }
        }

        rotX += rotA;
        rotY += rotC;
      }
    } else {
      // 256-color bitmap
""",
        """            if (color & 0x8000) {
              u8 r;
              u8 g;
              u8 b;
              SIM_u16ToRGB(color & 0x7FFF, &r, &g, &b); /* FULLDEX_DIRECT_COLOR */
              G2SIM_PlotPixel(pixelBuf, r, g, b, i, line, isSub);
            }
          }
        }

        rotX += rotA;
        rotY += rotC;
      }
    } else {
      // 256-color bitmap
""",
        "FULLDEX_DIRECT_COLOR",
    )


LAYER_CLEAR_HELPER = """/* FULLDEX_LAYER_CLEAR: the view reads one screen's half of a layer buffer, rows 192..383 of the engine on the top
 * screen and 0..191 of the other (G2SIM_PlotPixel), and only the layers its DISPCNT puts on. The buffers are 384 rows
 * for libsim's own layout, where both screens share one texture; with FullDex's view the other half is never read, so
 * clearing nine of them in full every vblank was twice the work. */
static void FdClearLayers(int isSub) {
  const u32 fdDispcnt = isSub ? s_reg_GXS_DB_DISPCNT : s_reg_GX_DISPCNT;
  const int fdTop = (s_reg_GX_POWCNT >> 15) ? !isSub : isSub;
  u8 *fdBg[4] = { isSub ? bg0stex : bg0tex, isSub ? bg1stex : bg1tex,
                  isSub ? bg2stex : bg2tex, isSub ? bg3stex : bg3tex };
  const size_t fdHalf = (size_t)4 * SIM_NDS_SCREEN_WIDTH * SIM_NDS_SCREEN_HEIGHT;
  for (int b = 0; b < 4; b++) {
    if ((fdDispcnt >> (8 + b)) & 1) {
      memset(fdBg[b] + (fdTop ? fdHalf : 0), 0, fdHalf);
    }
  }
}

"""


def patch_sim_layer_clears(libntr_dir):
    p = os.path.join(libntr_dir, "libraries", "sim", "src", "sim_main.cpp")
    patch_once(
        p,
        "static void DrawEngine(BOOL isSub);\n",
        "static void DrawEngine(BOOL isSub);\n" + LAYER_CLEAR_HELPER,
        "FULLDEX_LAYER_CLEAR:",
    )
    patch_once(
        p,
        """    memset(bgtex, 0,
           sizeof(u8) * 4 * SIM_NDS_SCREEN_WIDTH * SIM_NDS_SCREEN_HEIGHT * 2);
    memset(bg0tex, 0,
           sizeof(u8) * 4 * SIM_NDS_SCREEN_WIDTH * SIM_NDS_SCREEN_HEIGHT * 2);
    memset(bg1tex, 0,
           sizeof(u8) * 4 * SIM_NDS_SCREEN_WIDTH * SIM_NDS_SCREEN_HEIGHT * 2);
    memset(bg2tex, 0,
           sizeof(u8) * 4 * SIM_NDS_SCREEN_WIDTH * SIM_NDS_SCREEN_HEIGHT * 2);
    memset(bg3tex, 0,
           sizeof(u8) * 4 * SIM_NDS_SCREEN_WIDTH * SIM_NDS_SCREEN_HEIGHT * 2);
    memset(bg0stex, 0,
           sizeof(u8) * 4 * SIM_NDS_SCREEN_WIDTH * SIM_NDS_SCREEN_HEIGHT * 2);
    memset(bg1stex, 0,
           sizeof(u8) * 4 * SIM_NDS_SCREEN_WIDTH * SIM_NDS_SCREEN_HEIGHT * 2);
    memset(bg2stex, 0,
           sizeof(u8) * 4 * SIM_NDS_SCREEN_WIDTH * SIM_NDS_SCREEN_HEIGHT * 2);
    memset(bg3stex, 0,
           sizeof(u8) * 4 * SIM_NDS_SCREEN_WIDTH * SIM_NDS_SCREEN_HEIGHT * 2);
""",
        """    if (s_SIM_config.screenLayout == SIM_CONFIG_SCREEN_LAYOUT_SINGLE && FD_ViewOn()) { /* FULLDEX_LAYER_CLEAR_VIEW */
      FdClearLayers(0);
      FdClearLayers(1);
    } else {
    /* (bgtex is not drawn into or read: nothing clears it.) */
    memset(bg0tex, 0,
           sizeof(u8) * 4 * SIM_NDS_SCREEN_WIDTH * SIM_NDS_SCREEN_HEIGHT * 2);
    memset(bg1tex, 0,
           sizeof(u8) * 4 * SIM_NDS_SCREEN_WIDTH * SIM_NDS_SCREEN_HEIGHT * 2);
    memset(bg2tex, 0,
           sizeof(u8) * 4 * SIM_NDS_SCREEN_WIDTH * SIM_NDS_SCREEN_HEIGHT * 2);
    memset(bg3tex, 0,
           sizeof(u8) * 4 * SIM_NDS_SCREEN_WIDTH * SIM_NDS_SCREEN_HEIGHT * 2);
    memset(bg0stex, 0,
           sizeof(u8) * 4 * SIM_NDS_SCREEN_WIDTH * SIM_NDS_SCREEN_HEIGHT * 2);
    memset(bg1stex, 0,
           sizeof(u8) * 4 * SIM_NDS_SCREEN_WIDTH * SIM_NDS_SCREEN_HEIGHT * 2);
    memset(bg2stex, 0,
           sizeof(u8) * 4 * SIM_NDS_SCREEN_WIDTH * SIM_NDS_SCREEN_HEIGHT * 2);
    memset(bg3stex, 0,
           sizeof(u8) * 4 * SIM_NDS_SCREEN_WIDTH * SIM_NDS_SCREEN_HEIGHT * 2);
    }
""",
        "FULLDEX_LAYER_CLEAR_VIEW",
    )
    patch_once(
        p,
        """  // Draw the Sprites
  if (isSub) {
    memset(oam0sTex, 0, sizeof(oam0sTex));
    memset(oam1sTex, 0, sizeof(oam1sTex));
    memset(oam2sTex, 0, sizeof(oam2sTex));
    memset(oam3sTex, 0, sizeof(oam3sTex));
    memset(objWindowsTex, 0, sizeof(objWindowsTex));
  } else {""",
        """  // Draw the Sprites
  if (s_fdViewNow) {
    /* FULLDEX_LAYER_CLEAR_OAM: one screen's half, the four sprite layers only while sprites are on, the sprite
     * window only while DISPCNT's sprite window is on (Compose and WindowMask, ntr_view.cpp). */
    const int fdTop = dispSel ? !isSub : isSub;
    const size_t fdHalf = (size_t)4 * SIM_NDS_SCREEN_WIDTH * SIM_NDS_SCREEN_HEIGHT;
    u8 *fdOam[4] = { isSub ? oam0sTex : oam0Tex, isSub ? oam1sTex : oam1Tex,
                     isSub ? oam2sTex : oam2Tex, isSub ? oam3sTex : oam3Tex };
    if (dispcnt & 0x1000) {
      for (int o = 0; o < 4; o++) memset(fdOam[o] + (fdTop ? fdHalf : 0), 0, fdHalf);
    }
    if (dispcnt & 0x8000) {
      memset((isSub ? objWindowsTex : objWindowTex) + (fdTop ? fdHalf : 0), 0, fdHalf);
    }
  } else if (isSub) {
    memset(oam0sTex, 0, sizeof(oam0sTex));
    memset(oam1sTex, 0, sizeof(oam1sTex));
    memset(oam2sTex, 0, sizeof(oam2sTex));
    memset(oam3sTex, 0, sizeof(oam3sTex));
    memset(objWindowsTex, 0, sizeof(objWindowsTex));
  } else {""",
        "FULLDEX_LAYER_CLEAR_OAM",
    )


def patch_sim_g2_bgline_text(libntr_dir):
    p = os.path.join(libntr_dir, "libraries", "sim", "src", "sim_g2.cpp")
    patch_once(
        p,
        "static void DrawBGLine_Text(u32 line, u32 bgnum, u8 mosaic, u8 isSub);\n",
        """/* FULLDEX_BGLINE_TEXT_PX: a layer pixel, the four bytes G2SIM_PlotPixel writes, so a pixel is one store. */
struct FdPx { u8 r, g, b, a; };
static inline void FdPlotColor(FdPx *line, u32 x, u16 color) {
  /* SIM_u16ToRGB's arithmetic, inlined: at every pixel its call came through the loop. */
  const u32 r = ((color & 0x1F) * 527 + 23) >> 6;
  const u32 g = (((color >> 5) & 0x1F) * 527 + 23) >> 6;
  const u32 b = (((color >> 10) & 0x1F) * 527 + 23) >> 6;
  line[x] = FdPx{(u8)r, (u8)g, (u8)b, 255};
}
static void DrawBGLine_Text(u32 line, u32 bgnum, u8 mosaic, u8 isSub);
""",
        "FULLDEX_BGLINE_TEXT_PX",
    )
    patch_once(
        p,
        """  } else {
    tilemapaddr += ((yoff & 0xF8) << 3);
  }

  u16 curtile;
""",
        """  } else {
    tilemapaddr += ((yoff & 0xF8) << 3);
  }

  /* FULLDEX_BGLINE_TEXT: what the loop below needs, once a line: the window's inside and outside for this background
   * (it read six registers and did the same comparisons at every pixel) and the row the line goes to, as
   * G2SIM_PlotPixel computes it. */
  const u8 fdWin0On = (dispcnt >> 13) & 1;
  u8 fdWinIn = 0, fdWinOut = 0, fdWinLeft = 0, fdWinRight = 0;
  bool fdWinLineIn = false;
  if (fdWin0On) {
    const u16 fdWin0H = isSub ? s_reg_G2S_DB_WIN0H : s_reg_G2_WIN0H;
    const u16 fdWin0V = isSub ? s_reg_G2S_DB_WIN0V : s_reg_G2_WIN0V;
    fdWinLeft = (fdWin0H >> 8) & 0xFF;
    fdWinRight = fdWin0H & 0xFF;
    fdWinLineIn = (line >= ((fdWin0V >> 8) & 0xFF)) && (line < (fdWin0V & 0xFF));
    fdWinIn = ((isSub ? s_reg_G2S_DB_WININ : s_reg_G2_WININ) >> bgnum) & 1;
    fdWinOut = ((isSub ? s_reg_G2S_DB_WINOUT : s_reg_G2_WINOUT) >> bgnum) & 1;
  }
  const int fdTop = (s_reg_GX_POWCNT >> 15) ? !isSub : isSub;
  FdPx *fdLine = (FdPx *)pixelBuf +
                 (size_t)(fdTop ? (SIM_NDS_SCREEN_HEIGHT * 2 - 1 - line)
                                : (SIM_NDS_SCREEN_HEIGHT - 1 - line)) *
                     SIM_NDS_SCREEN_WIDTH;

  u16 curtile;
""",
        "FULLDEX_BGLINE_TEXT: what the loop below",
    )
    patch_once(
        p,
        """      // Determine if we are inside/outside the window, and if the current bg
      // should be drawn based on that
      u8 win0Enabled = (dispcnt >> 13) & 1;
      u8 win1Enabled = (dispcnt >> 14) & 1;

      u16 win0H = isSub ? s_reg_G2S_DB_WIN0H : s_reg_G2_WIN0H;
      u16 win1H = isSub ? s_reg_G2S_DB_WIN1H : s_reg_G2_WIN1H;

      u16 win0V = isSub ? s_reg_G2S_DB_WIN0V : s_reg_G2_WIN0V;
      u16 win1V = isSub ? s_reg_G2S_DB_WIN1V : s_reg_G2_WIN1V;

      u16 winIn = isSub ? s_reg_G2S_DB_WININ : s_reg_G2_WININ;
      u16 winOut = isSub ? s_reg_G2S_DB_WINOUT : s_reg_G2_WINOUT;

      u8 windowPass = TRUE;

      if (win0Enabled) {
        u8 windowRight = win0H & 0b11111111;
        u8 windowLeft = (win0H >> 8) & 0b11111111;
        u8 windowBottom = win0V & 0b11111111;
        u8 windowTop = (win0V >> 8) & 0b11111111;

        if (i >= windowLeft && i < windowRight && line >= windowTop &&
            line < windowBottom) {
          // Inside window
          windowPass = ((winIn >> bgnum) & 1);
        } else {
          windowPass = ((winOut >> bgnum) & 1);
        }
      }

      if (windowPass) {
        u32 tilexoff = (curtile & 0x0400) ? (7 - (xpos & 0x7)) : (xpos & 0x7);
        color = bgvram[(pixelsaddr + tilexoff) & bgvrammask];
        if (color) {
          u8 r;
          u8 g;
          u8 b;
          SIM_u16ToRGB(curpal[color], &r, &g, &b);
          G2SIM_PlotPixel(pixelBuf, r, g, b, i, line, isSub);
        }
      }

      xoff++;
    }
""",
        """      const u8 windowPass =
          !fdWin0On || (fdWinLineIn && i >= fdWinLeft && i < fdWinRight ? fdWinIn : fdWinOut);

      if (windowPass) {
        u32 tilexoff = (curtile & 0x0400) ? (7 - (xpos & 0x7)) : (xpos & 0x7);
        color = bgvram[(pixelsaddr + tilexoff) & bgvrammask];
        if (color) {
          FdPlotColor(fdLine, i, curpal[color]); /* FULLDEX_BGLINE_TEXT_256 */
        }
      }

      xoff++;
    }
""",
        "FULLDEX_BGLINE_TEXT_256",
    )
    patch_once(
        p,
        """      // Determine if we are inside/outside the window, and if the current bg
      // should be drawn based on that
      u8 win0Enabled = (dispcnt >> 13) & 1;
      u8 win1Enabled = (dispcnt >> 14) & 1;

      u16 win0H = isSub ? s_reg_G2S_DB_WIN0H : s_reg_G2_WIN0H;
      u16 win1H = isSub ? s_reg_G2S_DB_WIN1H : s_reg_G2_WIN1H;

      u16 win0V = isSub ? s_reg_G2S_DB_WIN0V : s_reg_G2_WIN0V;
      u16 win1V = isSub ? s_reg_G2S_DB_WIN1V : s_reg_G2_WIN1V;

      u16 winIn = isSub ? s_reg_G2S_DB_WININ : s_reg_G2_WININ;
      u16 winOut = isSub ? s_reg_G2S_DB_WINOUT : s_reg_G2_WINOUT;

      u8 windowPass = TRUE;

      if (win0Enabled) {
        u8 windowRight = win0H & 0b11111111;
        u8 windowLeft = (win0H >> 8) & 0b11111111;
        u8 windowBottom = win0V & 0b11111111;
        u8 windowTop = (win0V >> 8) & 0b11111111;

        if (i >= windowLeft && i < windowRight && line >= windowTop &&
            line < windowBottom) {
          // Inside window
          windowPass = ((winIn >> bgnum) & 1);
        } else {
          windowPass = ((winOut >> bgnum) & 1);
        }
      }

      if (color) {
        u8 r;
        u8 g;
        u8 b;
        if (windowPass != 0) {
          SIM_u16ToRGB(curpal[color], &r, &g, &b);
          G2SIM_PlotPixel(pixelBuf, r, g, b, i, line, isSub);
        }
      }

      xoff++;
    }
""",
        """      const u8 windowPass =
          !fdWin0On || (fdWinLineIn && i >= fdWinLeft && i < fdWinRight ? fdWinIn : fdWinOut);

      if (color && windowPass != 0) {
        FdPlotColor(fdLine, i, curpal[color]); /* FULLDEX_BGLINE_TEXT_16 */
      }

      xoff++;
    }
""",
        "FULLDEX_BGLINE_TEXT_16",
    )


def patch_sim_crc32_slicing(libntr_dir):
    """The texture cache's CRC, eight bytes at a time.

    SIM::G3::HandleCommandMessage looks each textured draw's VRAM bytes up in the texture cache by their CRC32 and
    the palette's: every material change of the field's map (MapLoadManager_RenderLoadedMaps) hashed its texture and
    512 bytes of palette a byte at a time, 2.5% of the game thread on the Air X. Eight bytes now go through eight
    tables at once, the same CRC32 for the same bytes.
    """
    p = os.path.join(libntr_dir, "libraries", "sim", "src", "sim_crc32.c")
    patch_once(
        p,
        """u32 SIM_crc32buf(u8 *buf, size_t len)
{
      u32 oldcrc32;

      oldcrc32 = 0xFFFFFFFF;

      for ( ; len; --len, ++buf)
      {
            oldcrc32 = UPDC32(*buf, oldcrc32);
      }

      return ~oldcrc32;\n      \n}""",
        """/* FULLDEX_CRC32_SLICING: the byte at a time CRC32 above, eight bytes at a time: crc_32_tab advanced by 1 to 7
 * zero bytes, so the eight tables together give the loop's next value (little endian, as the loads of the words are). */
static u32 s_fdCrc32Tab[8][256];
static int s_fdCrc32TabMade = 0;

static void FdCrc32TabMake(void) {
      int i, k;
      for (k = 0; k < 256; k++) {
            s_fdCrc32Tab[0][k] = crc_32_tab[k];
      }
      for (i = 1; i < 8; i++) {
            for (k = 0; k < 256; k++) {
                  u32 prev = s_fdCrc32Tab[i - 1][k];
                  s_fdCrc32Tab[i][k] = (prev >> 8) ^ crc_32_tab[prev & 0xFF];
            }
      }
      s_fdCrc32TabMade = 1;
}

u32 SIM_crc32buf(u8 *buf, size_t len)
{
      u32 oldcrc32;

      oldcrc32 = 0xFFFFFFFF;

      if (!s_fdCrc32TabMade) FdCrc32TabMake();

      while (len >= 8)
      {
            u32 w0, w1;
            memcpy(&w0, buf, 4);
            memcpy(&w1, buf + 4, 4);
            oldcrc32 ^= w0;
            oldcrc32 = s_fdCrc32Tab[7][oldcrc32 & 0xFF] ^
                       s_fdCrc32Tab[6][(oldcrc32 >> 8) & 0xFF] ^
                       s_fdCrc32Tab[5][(oldcrc32 >> 16) & 0xFF] ^
                       s_fdCrc32Tab[4][(oldcrc32 >> 24) & 0xFF] ^
                       s_fdCrc32Tab[3][w1 & 0xFF] ^
                       s_fdCrc32Tab[2][(w1 >> 8) & 0xFF] ^
                       s_fdCrc32Tab[1][(w1 >> 16) & 0xFF] ^
                       s_fdCrc32Tab[0][(w1 >> 24) & 0xFF];
            buf += 8;
            len -= 8;
      }

      for ( ; len; --len, ++buf)
      {
            oldcrc32 = UPDC32(*buf, oldcrc32);
      }

      return ~oldcrc32;\n      \n}""",
        "FULLDEX_CRC32_SLICING",
    )
    patch_once(
        p,
        '#include "simulator/sim_crc32.h"\n',
        '#include "simulator/sim_crc32.h"\n#include <string.h>\n',
        "FULLDEX_CRC32_STRING_H",
    )


def patch_sim_g2_objline(libntr_dir):
    """A line's sprites: looked at once, cleared and shown only where they are.

    DrawEngine looked through all 128 OAM entries four times a line (once a priority) for both engines, cleared two
    256-entry line arrays each time (3.9 MB a frame), and then read all 256 pixels of each priority layer to convert
    the few the sprites covered. Now each engine's sprites are put by priority once a frame, a line's sprites' x extent
    is worked out before the draw, and only that part of the line is cleared and converted. The sprites are drawn by
    G2SIM_DrawOBJ itself, in the same order, so the layers are the same.
    """
    patch_once(
        os.path.join(libntr_dir, "libraries", "sim", "include", "sim_g2.h"),
        "void G2SIM_DrawOBJ( u32 line, u8 isSub, int bgnum );\n",
        """void G2SIM_DrawOBJ( u32 line, u8 isSub, int bgnum );
void G2SIM_OBJNewFrame( u8 isSub ); /* FULLDEX_OBJ_LINE */
void G2SIM_DrawOBJLine( u32 line, u8 isSub ); /* FULLDEX_OBJ_LINE */
""",
        "FULLDEX_OBJ_LINE",
    )
    p = os.path.join(libntr_dir, "libraries", "sim", "src", "sim_g2.cpp")
    patch_once(
        p,
        "void G2SIM_DrawOBJ(u32 line, u8 isSub, int bgnum) {\n",
        """/* FULLDEX_OBJ_LINE: each engine's sprites by priority, in the order the line loop draws them (highest number
 * first, so the same sprite wins an overlap), made once for each DrawEngine: a line then looks at the sprites it can
 * have instead of all 128, four times. */
static u8 s_fdObjBucket[2][4][128];
static u8 s_fdObjCount[2][4];

void G2SIM_OBJNewFrame(u8 isSub) {
  u16 *oam = isSub ? (u16 *)s_HW_DB_OAM : (u16 *)s_HW_OAM;
  for (int p = 0; p < 4; p++) {
    s_fdObjCount[isSub][p] = 0;
  }
  for (int sprnum = 127; sprnum >= 0; sprnum--) {
    const int p = (oam[sprnum * 4 + 2] & 0x0C00) >> 10;
    s_fdObjBucket[isSub][p][s_fdObjCount[isSub][p]++] = (u8)sprnum;
  }
}

void G2SIM_DrawOBJ(u32 line, u8 isSub, int bgnum) {
""",
        "FULLDEX_OBJ_LINE: each engine's sprites by priority",
    )
    patch_once(
        p,
        """  for (int sprnum = 127; sprnum >= 0; sprnum--) {
    u16 *attrib = &oam[sprnum * 4];

    if ((attrib[2] & 0x0C00) != bgnum) {
      continue;
    }
    u8 iswin = (((attrib[0] >> 10) & 0x3) == 2);
""",
        """  const u8 *fdSprites = s_fdObjBucket[isSub][bgnum >> 10]; /* FULLDEX_OBJ_LINE */
  const int fdNSprites = s_fdObjCount[isSub][bgnum >> 10];
  for (int fdI = 0; fdI < fdNSprites; fdI++) {
    int sprnum = fdSprites[fdI];
    u16 *attrib = &oam[sprnum * 4];

    u8 iswin = (((attrib[0] >> 10) & 0x3) == 2);
""",
        "FULLDEX_OBJ_LINE: the line's sprites",
    )
    patch_once(
        p,
        """// Draws a pixel to the screenBuf. X and Y coordinates are in local DS screen
// coordinates Pixel will be plotted on the correct screen based on dispsel and
// isSub
void G2SIM_PlotPixel(""",
        """/* FULLDEX_OBJ_LINE_DRAW: a line's sprites of all four priorities into their layers: each priority's x extent
 * first, so only that part of the line is cleared and converted; the draw itself is G2SIM_DrawOBJ's. */
void G2SIM_DrawOBJLine(u32 line, u8 isSub) {
  u32 dispcnt;
  u16 *oam;
  u8 *objWinBuf;
  u8 *objBufs[4];
  if (isSub) {
    dispcnt = s_reg_GXS_DB_DISPCNT;
    oam = (u16 *)s_HW_DB_OAM;
    objWinBuf = objWindowsTex;
    objBufs[0] = oam0sTex; objBufs[1] = oam1sTex; objBufs[2] = oam2sTex; objBufs[3] = oam3sTex;
    if (!s_SIM_DBG_OAMSenable) return;
  } else {
    dispcnt = s_reg_GX_DISPCNT;
    oam = (u16 *)s_HW_OAM;
    objWinBuf = objWindowTex;
    objBufs[0] = oam0Tex; objBufs[1] = oam1Tex; objBufs[2] = oam2Tex; objBufs[3] = oam3Tex;
    if (!s_SIM_DBG_OAMenable) return;
  }
  if (!(dispcnt & 0x1000)) return;

  const s32 spritewidth[16] = {8,  16, 8,  8, 16, 32, 8,  8,
                               32, 32, 16, 8, 64, 64, 32, 8};
  const s32 spriteheight[16] = {8,  8,  16, 8, 16, 8,  32, 8,
                                32, 16, 32, 8, 64, 32, 64, 8};
  const int fdTop = (s_reg_GX_POWCNT >> 15) ? !isSub : isSub;
  const size_t fdRowOfs =
      (size_t)(fdTop ? (SIM_NDS_SCREEN_HEIGHT * 2 - 1 - line) : (SIM_NDS_SCREEN_HEIGHT - 1 - line)) *
      SIM_NDS_SCREEN_WIDTH;
  u16 *objPltt = isSub ? (u16 *)s_HW_DB_OBJ_PLTT : (u16 *)s_HW_OBJ_PLTT;

  for (int bgnum = 0x0C00; bgnum >= 0x0000; bgnum -= 0x0400) {
    const u8 *fdSprites = s_fdObjBucket[isSub][bgnum >> 10];
    const int fdNSprites = s_fdObjCount[isSub][bgnum >> 10];
    s32 minx = SIM_NDS_SCREEN_WIDTH, maxx = 0;
    for (int k = 0; k < fdNSprites; k++) {
      u16 *attrib = &oam[fdSprites[k] * 4];
      u8 iswin = (((attrib[0] >> 10) & 0x3) == 2);
      if ((attrib[0] & 0x1000) && !iswin) {
        /* The draw takes this sprite's line from an uninitialised value (G2SIM_DrawOBJ): keep the whole line. */
        minx = 0;
        maxx = SIM_NDS_SCREEN_WIDTH;
        break;
      }
      u32 sizeparam = (attrib[0] >> 14) | ((attrib[1] & 0xC000) >> 12);
      s32 boundwidth = spritewidth[sizeparam];
      s32 boundheight = spriteheight[sizeparam];
      if (attrib[0] & 0x0200) {
        boundwidth <<= 1;
        boundheight <<= 1;
      }
      u32 ypos = attrib[0] & 0xFF;
      if (((line - ypos) & 0xFF) >= (u32)boundheight) continue;
      s32 xpos = (s32)(attrib[1] << 23) >> 23;
      if (xpos <= -boundwidth) continue;
      if (xpos < minx) minx = xpos;
      if (xpos + boundwidth > maxx) maxx = xpos + boundwidth;
    }
    if (minx < 0) minx = 0;
    if (maxx > SIM_NDS_SCREEN_WIDTH) maxx = SIM_NDS_SCREEN_WIDTH;
    if (maxx <= minx) continue;

    memset(&OBJLine[isSub][minx], 0, (size_t)(maxx - minx) * sizeof(u32));
    memset(&OBJWindow[isSub][minx], 0, (size_t)(maxx - minx));
    G2SIM_DrawOBJ(line, isSub, bgnum);

    FdPx *fdRow = (FdPx *)objBufs[bgnum >> 10] + fdRowOfs;
    for (int x = minx; x < maxx; x++) {
      const u32 colorIdx = OBJLine[isSub][x] & 0xFF;
      if (colorIdx) {
        FdPlotColor(fdRow, x, objPltt[colorIdx]);
      }
      if (OBJWindow[isSub][x]) {
        FdPlotColor(fdRow, x, 0x7FFF); /* G2SIM_PlotPixel's 255, 255, 255 */
      }
    }
  }
}

// Draws a pixel to the screenBuf. X and Y coordinates are in local DS screen
// coordinates Pixel will be plotted on the correct screen based on dispsel and
// isSub
void G2SIM_PlotPixel(""",
        "FULLDEX_OBJ_LINE_DRAW",
    )
    m = os.path.join(libntr_dir, "libraries", "sim", "src", "sim_main.cpp")
    patch_once(
        m,
        """  for (int i = 0; i < SIM_NDS_SCREEN_HEIGHT; i++) {
    for (int bgnum = 0x0C00; bgnum >= 0x0000; bgnum -= 0x0400) {
      memset(OBJLine, 0, sizeof(OBJLine));
      memset(OBJWindow, 0, sizeof(OBJWindow));
      G2SIM_DrawOBJ(i, isSub, bgnum);
      u8 *pixelBuf;
      u8 *objWindowBuf = isSub ? objWindowsTex : objWindowTex;
      switch (bgnum) {
      case 0xC00:
        pixelBuf = isSub ? oam3sTex : oam3Tex;
        break;
      case 0x800:
        pixelBuf = isSub ? oam2sTex : oam2Tex;
        break;
      case 0x400:
        pixelBuf = isSub ? oam1sTex : oam1Tex;
        break;
      case 0x000:
        pixelBuf = isSub ? oam0sTex : oam0Tex;
        break;
      default:
        // Invalid case
        pixelBuf = NULL;
        break;
      }
      u8 r;
      u8 g;
      u8 b;
      u8 a;
      for (int j = 0; j < 256; j++) {
        if (OBJLine[isSub][j]) {
          u8 colorIdx = OBJLine[isSub][j] & 0xFF;
          if (colorIdx) {
            u16 *objPltt =
                isSub ? (u16 *)s_HW_DB_OBJ_PLTT : (u16 *)s_HW_OBJ_PLTT;
            u16 color = objPltt[colorIdx];
            SIM_u16ToRGB(color, &r, &g, &b);
            G2SIM_PlotPixel(pixelBuf, r, g, b, j, i, isSub);
          }
        }
        if (OBJWindow[isSub][j]) {
          G2SIM_PlotPixel(objWindowBuf, 255, 255, 255, j, i, isSub);
        }
      }
    }
  }
""",
        """  G2SIM_OBJNewFrame(isSub); /* FULLDEX_OBJ_LINE: the frame's sprites by priority */
  for (int i = 0; i < SIM_NDS_SCREEN_HEIGHT; i++) {
    G2SIM_DrawOBJLine(i, isSub); /* FULLDEX_OBJ_LINE: each priority layer, only where its sprites are */
  }
""",
        "FULLDEX_OBJ_LINE: each priority layer",
    )


def patch_sim_g2_bgline_tile(libntr_dir):
    """A text BG's tile row read once per tile, not a byte a pixel.

    DrawBGLine_Text read each pixel's colour out of BG VRAM with its own address and mask, and for 16 colours chose the
    nibble with a branch. The eight pixels of a tile row are one aligned load from the same place, so a pixel is a
    shift of it now. The load is masked exactly as the bytes were.
    """
    p = os.path.join(libntr_dir, "libraries", "sim", "src", "sim_g2.cpp")
    patch_once(
        p,
        """  u16 curtile;

  u32 pixelsaddr;
""",
        """  u16 curtile;

  u32 pixelsaddr;
  /* FULLDEX_BGLINE_TILE: the tile row last read: eight 8-bit colours or eight 4-bit ones, from one load. */
  u64 fdRow256 = 0;
  u32 fdRow16 = 0;
""",
        "FULLDEX_BGLINE_TILE: the tile row last read",
    )
    patch_once(
        p,
        """      pixelsaddr =
          tilesetaddr + ((curtile & 0x03FF) << 6) +
          (((curtile & 0x0800) ? (7 - (yoff & 0x7)) : (yoff & 0x7)) << 3);
    }

    if (mosaic) {
      lastxpos = xoff;
    }

    for (i = 0; i < 256; i++) {
""",
        """      pixelsaddr =
          tilesetaddr + ((curtile & 0x03FF) << 6) +
          (((curtile & 0x0800) ? (7 - (yoff & 0x7)) : (yoff & 0x7)) << 3);
      __builtin_memcpy(&fdRow256, &bgvram[pixelsaddr & bgvrammask], 8);
    }

    if (mosaic) {
      lastxpos = xoff;
    }

    for (i = 0; i < 256; i++) {
""",
        "FULLDEX_BGLINE_TILE: 256-colour preload",
    )
    patch_once(
        p,
        """        pixelsaddr =
            tilesetaddr + ((curtile & 0x03FF) << 6) +
            (((curtile & 0x0800) ? (7 - (yoff & 0x7)) : (yoff & 0x7)) << 3);

        if (mosaic) {
          lastxpos = xpos;
        }
""",
        """        pixelsaddr =
            tilesetaddr + ((curtile & 0x03FF) << 6) +
            (((curtile & 0x0800) ? (7 - (yoff & 0x7)) : (yoff & 0x7)) << 3);
        __builtin_memcpy(&fdRow256, &bgvram[pixelsaddr & bgvrammask], 8);

        if (mosaic) {
          lastxpos = xpos;
        }
""",
        "FULLDEX_BGLINE_TILE: 256-colour tile",
    )
    patch_once(
        p,
        """        u32 tilexoff = (curtile & 0x0400) ? (7 - (xpos & 0x7)) : (xpos & 0x7);
        color = bgvram[(pixelsaddr + tilexoff) & bgvrammask];
""",
        """        u32 tilexoff = (curtile & 0x0400) ? (7 - (xpos & 0x7)) : (xpos & 0x7);
        color = (u8)(fdRow256 >> (8 * tilexoff));
""",
        "FULLDEX_BGLINE_TILE: 256-colour pixel",
    )
    patch_once(
        p,
        """      pixelsaddr =
          tilesetaddr + ((curtile & 0x03FF) << 5) +
          (((curtile & 0x0800) ? (7 - (yoff & 0x7)) : (yoff & 0x7)) << 2);
    }

    if (mosaic) {
      lastxpos = xoff;
    }
""",
        """      pixelsaddr =
          tilesetaddr + ((curtile & 0x03FF) << 5) +
          (((curtile & 0x0800) ? (7 - (yoff & 0x7)) : (yoff & 0x7)) << 2);
      __builtin_memcpy(&fdRow16, &bgvram[pixelsaddr & bgvrammask], 4);
    }

    if (mosaic) {
      lastxpos = xoff;
    }
""",
        "FULLDEX_BGLINE_TILE: 16-colour preload",
    )
    patch_once(
        p,
        """        pixelsaddr =
            tilesetaddr + ((curtile & 0x03FF) << 5) +
            (((curtile & 0x0800) ? (7 - (yoff & 0x7)) : (yoff & 0x7)) << 2);
        if (mosaic) {
          lastxpos = xpos;
        }
""",
        """        pixelsaddr =
            tilesetaddr + ((curtile & 0x03FF) << 5) +
            (((curtile & 0x0800) ? (7 - (yoff & 0x7)) : (yoff & 0x7)) << 2);
        __builtin_memcpy(&fdRow16, &bgvram[pixelsaddr & bgvrammask], 4);
        if (mosaic) {
          lastxpos = xpos;
        }
""",
        "FULLDEX_BGLINE_TILE: 16-colour tile",
    )
    patch_once(
        p,
        """      u32 tilexoff = (curtile & 0x0400) ? (7 - (xpos & 0x7)) : (xpos & 0x7);
      if (tilexoff & 0x1) {
        color = bgvram[(pixelsaddr + (tilexoff >> 1)) & bgvrammask] >> 4;
      } else {
        color = bgvram[(pixelsaddr + (tilexoff >> 1)) & bgvrammask] & 0x0F;
      }
""",
        """      u32 tilexoff = (curtile & 0x0400) ? (7 - (xpos & 0x7)) : (xpos & 0x7);
      color = (u8)(fdRow16 >> (4 * tilexoff)) & 0x0F;
""",
        "FULLDEX_BGLINE_TILE: 16-colour pixel",
    )


def patch_g2d_ncl_load_c(sub_root):
    """Palettes of any size from NNS_G2dGetUnpackedPaletteData.

    libntrsystem's port copies each palette (the whole palette block) into a ring of 64 buffers of 1 KB each, so a
    larger one ran over the next buffers, and near the ring's end over the ring's own index, after which a later
    palette was copied to a wild address. The Battle Factory's map loads two 8 KB BG extended palettes, and the
    game crashed a battle or two later (FrtCmd_LoadObjectGfx, memcpy). Each buffer now grows to the block it holds.
    """
    p = os.path.join(sub_root, "libntrsystem", "libraries", "g2d", "src", "load", "g2d_NCL_load.c")
    patch_once(
        p,
        "static u8 paletteDataOut[NCL_PALETTE_DATA_OUT_MAX][NCL_PALETTE_DATA_OUT_MAX_SIZE] = {0};\n",
        "/* FULLDEX_PALETTE_RING: each buffer as big as the largest block it has held */\n"
        "#include <stdlib.h>\n"
        "static u8 *paletteDataOut[NCL_PALETTE_DATA_OUT_MAX];\n"
        "static u32 paletteDataOutSize[NCL_PALETTE_DATA_OUT_MAX];\n",
        "FULLDEX_PALETTE_RING",
    )
    patch_once(
        p,
        "                tempBuf = (u8*)(paletteDataOut[curPaletteDataOut]);\n",
        "                if (paletteDataOutSize[curPaletteDataOut] < pBinBlk->blockHeader.size) { /* FULLDEX_PALETTE_GROW */\n"
        "                    u32 size = pBinBlk->blockHeader.size < NCL_PALETTE_DATA_OUT_MAX_SIZE ? NCL_PALETTE_DATA_OUT_MAX_SIZE : pBinBlk->blockHeader.size;\n"
        "                    free(paletteDataOut[curPaletteDataOut]);\n"
        "                    paletteDataOut[curPaletteDataOut] = (u8 *)malloc(size);\n"
        "                    paletteDataOutSize[curPaletteDataOut] = size;\n"
        "                }\n"
        "                tempBuf = (u8*)(paletteDataOut[curPaletteDataOut]);\n",
        "FULLDEX_PALETTE_GROW",
    )


# A ring of pointers that frees each one 256 frees later (FULLDEX_DEFER_FREE).
G2D_DEFER_FREE = """/* FULLDEX_DEFER_FREE */
#include <stdlib.h>
#define FD_DEFER_FREES 256
static void *s_fdDeferredFrees[FD_DEFER_FREES];
static unsigned s_fdDeferredNext;
static void FdDeferFree (void *p)
{
    free(s_fdDeferredFrees[s_fdDeferredNext]);
    s_fdDeferredFrees[s_fdDeferredNext] = p;
    s_fdDeferredNext = (s_fdDeferredNext + 1) % FD_DEFER_FREES;
}

"""


def patch_g2d_deferred_frees(sub_root):
    """Unpacked cell banks, animation banks and character data freed 256 frees late.

    libntrsystem's port unpacks each NCER, NANR and NCGR into its own malloc'd structures (64-bit pointers) and
    free()s them as soon as the game frees the file's heap block (NNS_FndFreeToExpHeap). On the DS, freed heap data
    stays readable until the heap hands the space out again, and the games draw from freed graphics: the Fly cut-in
    frees its Pokémon's cell bank (FieldMoveCutIn_FreeMonResources) while that Pokémon's sprite, parked off the
    screen, is still drawn each frame. Here the sprite read memory malloc had reused, and the game crashed in
    DrawCellImpl_. Keeping the last 256 freed structures alive gives stale sprites their old, intact data.
    """
    load = os.path.join(sub_root, "libntrsystem", "libraries", "g2d", "src", "load")
    for name, old, new in (
        (
            "g2d_NOB_load.c",
            "static void WIN_FreeCellBank(NNSG2dCellDataBank * pCellBank)\n{\n"
            "    free(pCellBank->pCellDataArrayHead);\n    free(pCellBank);\n",
            "static void WIN_FreeCellBank(NNSG2dCellDataBank * pCellBank)\n{\n"
            "    FdDeferFree(pCellBank->pCellDataArrayHead);\n    FdDeferFree(pCellBank);\n",
        ),
        (
            "g2d_NAN_load.c",
            "static void WIN_FreeAnimBank(NNSG2dAnimBankData * pAnimBank)\n{\n"
            "    free(pAnimBank->pSequenceArrayHead);\n    free(pAnimBank->pFrameArrayHead);\n    free(pAnimBank);\n",
            "static void WIN_FreeAnimBank(NNSG2dAnimBankData * pAnimBank)\n{\n"
            "    FdDeferFree(pAnimBank->pSequenceArrayHead);\n    FdDeferFree(pAnimBank->pFrameArrayHead);\n"
            "    FdDeferFree(pAnimBank);\n",
        ),
        (
            "g2d_NCG_load.c",
            "static void WIN_FreeCharData(NNSG2dCharacterData * pCharData)\n{\n    free(pCharData);\n",
            "static void WIN_FreeCharData(NNSG2dCharacterData * pCharData)\n{\n    FdDeferFree(pCharData);\n",
        ),
    ):
        p = os.path.join(load, name)
        func = old.split("\n", 1)[0] + "\n"
        patch_once(p, func, G2D_DEFER_FREE + func, "FULLDEX_DEFER_FREE")
        patch_once(p, old, new, "FdDeferFree(p")


def patch_sim_gui_cpp(libntr_dir):
    p = os.path.join(libntr_dir, "libraries", "sim", "src", "sim_gui.cpp")
    s = rd(p)
    if "FULLDEX_MENU" not in s:
        s = s.replace(
            '#include "gui_utils.hpp"\n',
            '#include "gui_utils.hpp"\n#include <simulator/config/sim_config.h>\nextern SIM_config_type s_SIM_config;\n'
            + FD_GUI_MENU,
            1,
        )
        wr(p, s)
    patch_once(
        p,
        "void Main() {\n",
        "void Main() {\n    FD_MenuDraw(); /* FULLDEX_MENU */\n",
        "FD_MenuDraw(); /* FULLDEX_MENU */",
    )
    patch_once(p, "bool ProcessEvent(SDL_Event * event) {\n",
               "bool ProcessEvent(SDL_Event * event) {\n    if (NativeMenu::Event(*event)) return true;\n",
               "NativeMenu::Event(")
    patch_once(p, "    ImGui::Render();", "    NativeMenu::Draw();\n    ImGui::Render();", "NativeMenu::Draw();")


def patch_meson_android(src_root):
    # Add 'android' build_target to all 5 subprojects
    for sub in ("libntr", "libntrsystem", "libntrwifi", "libntrdwc", "libvct"):
        mo = os.path.join(src_root, sub, "meson.options")
        if os.path.exists(mo):
            s = rd(mo)
            if "'android'" not in s:
                if "'prospero']" in s:
                    s = s.replace("'prospero']", "'prospero', 'android']")
                elif "'linux']" in s:
                    s = s.replace("'linux']", "'linux', 'android']")
                wr(mo, s)
    # libntr/meson.build: drop unused nasm language and add android args
    mb = os.path.join(src_root, "libntr", "meson.build")
    s = rd(mb)
    if "'c', 'cpp', 'nasm'" in s:
        wr(mb, s.replace("'c', 'cpp', 'nasm'", "'c', 'cpp'", 1))
    patch_once(
        mb,
        "if (build_target == 'linux')\n",
        """if (build_target == 'android')
    nitrosdk_args += [
        '-DSDK_PORT',
        '-DSDK_AARCH64',
        '-DSDK_BUILD_LINUX',
        '-DSDK_BUILD_ANDROID',
        '-DSDK_64BIT',
        '-D_NITRO',
        '-DSIM_GLES',
        '-DFD_TOUCHPAD',
        '-fno-common',
        '-fPIC',
        '-w',
    ]
endif

if (build_target == 'linux')
""",
        "build_target == 'android'",
    )
    patch_once(
        mb,
        "subdir('tools')\n",
        "if (build_target != 'android')\nsubdir('tools')\nendif\n",
        "if (build_target != 'android')\nsubdir('tools')",
    )
    patch_once(
        mb,
        "subdir('components')\n",
        "if (build_target != 'android')\nsubdir('components')\nendif\n",
        "if (build_target != 'android')\nsubdir('components')",
    )
    # fd_view.h (FullDex's view, ntr_view.cpp: built as libfdview.a, main) into libntr/libraries/sim/src
    sim_src = os.path.join(src_root, "libntr", "libraries", "sim", "src")
    shutil.copyfile(os.path.join(HERE, "fd_view.h"), os.path.join(sim_src, "fd_view.h"))
    # Generated includes keep Ninja's dependency tracking on the original headers.
    for name in ("native_playback.h", "native_menu.h"):
        wr(os.path.join(sim_src, name), '#include "%s"\n' % os.path.join(HERE, name))
    smb = os.path.join(sim_src, "meson.build")
    patch_once(
        smb,
        "if(build_target == 'linux' or build_target == 'win64')",
        "if(build_target == 'linux' or build_target == 'win64' or build_target == 'android')",
        "or build_target == 'android'",
    )
    patch_once(
        smb,
        "if(build_target != 'prospero' and build_target != 'nx' and build_target != 'ounce')",
        "if(build_target != 'prospero' and build_target != 'nx' and build_target != 'ounce' and build_target != 'android')",
        "and build_target != 'android'",
    )
    # libntr/libraries/sim/meson.build: disable file dialog, don't search host SDL2/enet
    lsm = os.path.join(src_root, "libntr", "libraries", "sim", "meson.build")
    patch_once(
        lsm,
        "sdl2_lib = library('SDL2')\nenet_lib = library('enet')\n",
        "sdl2_dep = declare_dependency()\nenet_dep = declare_dependency()\n",
        "sdl2_dep = declare_dependency()\n",
    )
    patch_once(
        lsm,
        "sdl2_dep = declare_dependency(dependencies: [sdl2_lib])",
        "if(build_target != 'android')\nsdl2_dep = declare_dependency(dependencies: [sdl2_lib])\nendif",
        "if(build_target != 'android')\nsdl2_dep",
    )
    patch_once(
        lsm,
        "if(build_target != 'prospero' and build_target != 'nx' and build_target != 'ounce')",
        "if(build_target != 'prospero' and build_target != 'nx' and build_target != 'ounce' and build_target != 'android')",
        "and build_target != 'android'",
    )
    # Other subprojects: add android flags (aarch64, not x86)
    for sub in ("libntrsystem", "libntrwifi", "libntrdwc", "libvct"):
        p = os.path.join(src_root, sub, "meson.build")
        s = rd(p)
        if "build_target == 'android'" not in s:
            s = s.replace(
                "if (build_target == 'linux')",
                "if (build_target == 'android')\n    add_project_arguments(['-DSDK_PORT', '-DSDK_AARCH64', '-DSDK_BUILD_LINUX', '-DSDK_BUILD_ANDROID', '-DSDK_64BIT', '-D_NITRO', '-w'], language: ['c', 'cpp'])\nendif\nif (build_target == 'linux')",
                1,
            )
            wr(p, s)
    # libntr sim_config.h: add primaryDns/secondaryDns expected by latest libntrwifi
    sc = os.path.join(src_root, "libntr", "include", "simulator", "config", "sim_config.h")
    if os.path.exists(sc):
        s = rd(sc)
        if "primaryDns" not in s:
            s = s.replace(
                "} SIM_config_type;",
                "    char primaryDns[32];\n    char secondaryDns[32];\n} SIM_config_type;",
                1,
            )
            wr(sc, s)
    # gen_git_info.py: tolerate non-git wrapper project directory
    gi = os.path.join(src_root, "libntr", "gen", "nitro", "git_info", "gen_git_info.py")
    if os.path.exists(gi):
        s = rd(gi)
        if "except Exception:" not in s:
            s = s.replace(
                "    return subprocess.check_output(['git', 'rev-parse', '--short', 'HEAD']).decode('ascii').strip()",
                "    try:\n        return subprocess.check_output(['git', 'rev-parse', '--short', 'HEAD']).decode('ascii').strip()\n    except Exception:\n        return 'fulldex'",
                1,
            )
            wr(gi, s)
    # libntrdwc wctype_t collision on Android
    dp = os.path.join(src_root, "libntrdwc", "include", "decomp", "decomp_defs.h")
    if os.path.exists(dp):
        s = rd(dp)
        if "dwc_wctype_t" not in s:
            s = s.replace(
                "typedef ushort wctype_t;",
                "#if defined(__APPLE__) || defined(__ANDROID__)\n#if __has_include(<wctype.h>)\n#include <wctype.h>\n#endif\n#define wctype_t dwc_wctype_t\n#endif\ntypedef ushort wctype_t;",
                1,
            )
            wr(dp, s)


def build_enet(work, tc_bin, ar, deps_inc, out_lib):
    enet_dirs = [d for d in glob.glob(os.path.join(work, "enet-*")) if os.path.isdir(d)]
    if not enet_dirs:
        tgz = os.path.join(work, "enet.tar.gz")
        if not os.path.exists(tgz):
            urllib.request.urlretrieve(ENET_URL, tgz)
        with tarfile.open(tgz) as t:
            t.extractall(work)
        enet_dirs = [d for d in glob.glob(os.path.join(work, "enet-*")) if os.path.isdir(d)]
    enet_src = enet_dirs[0]
    clang = os.path.join(tc_bin, "clang")
    objs = []
    for f in ("callbacks", "compress", "host", "list", "packet", "peer", "protocol", "unix"):
        o = os.path.join(work, f"enet-{f}.o")
        if not os.path.exists(o):
            run([
                clang, f"--target=aarch64-linux-android{API}", "-fPIC", "-O2",
                "-DHAS_SOCKLEN_T=1", "-I" + os.path.join(enet_src, "include"),
                "-c", os.path.join(enet_src, f + ".c"), "-o", o,
            ])
        objs.append(o)
    run([ar, "rcs", out_lib] + objs)
    dst_inc = os.path.join(deps_inc, "enet")
    if os.path.exists(dst_inc):
        shutil.rmtree(dst_inc)
    shutil.copytree(os.path.join(enet_src, "include", "enet"), dst_inc)


def write_cross_file(path, tc_bin, sysroot, deps_inc):
    clang = os.path.join(tc_bin, "clang")
    clangxx = os.path.join(tc_bin, "clang++")
    ar = os.path.join(tc_bin, "llvm-ar")
    strip = os.path.join(tc_bin, "llvm-strip")
    common = [
        f"--target=aarch64-linux-android{API}",
        f"--sysroot={sysroot}",
        "-fPIC",
        "-fno-common",
        "-Wno-everything",
        f"-I{deps_inc}",
        f"-I{os.path.join(deps_inc, 'SDL2')}",
    ]
    wr(
        path,
        f"""[binaries]
c = '{clang}'
cpp = '{clangxx}'
ar = '{ar}'
strip = '{strip}'

[built-in options]
c_args = {common!r}
cpp_args = {(common + ['-D_LIBCPP_DISABLE_AVAILABILITY'])!r}

[host_machine]
system = 'android'
cpu_family = 'aarch64'
cpu = 'aarch64'
endian = 'little'
""",
    )


def write_wrapper_meson(proj_dir):
    wr(
        os.path.join(proj_dir, "meson.build"),
        """project('fulldex-android-ntr', 'c', 'cpp', default_options: ['default_library=static', 'buildtype=release'])
subproject('libntr', default_options: [
    'build_target=android',
    'sdk_version_major=4',
    'card_game_code=' + get_option('card_game_code'),
    'card_maker_code=' + get_option('card_maker_code'),
])
subproject('libntrsystem', default_options: ['build_target=android'])
subproject('libntrwifi', default_options: ['build_target=android'])
subproject('libntrdwc', default_options: ['build_target=android'])
subproject('libvct', default_options: ['build_target=android'])
""",
    )
    wr(
        os.path.join(proj_dir, "meson.options"),
        """option('card_game_code', type: 'string', value: '')
option('card_maker_code', type: 'string', value: '01')
""",
    )


def repack_archive(ar, src, dst):
    d = os.path.dirname(src)
    members = subprocess.check_output([ar, "t", src], text=True).split()
    if os.path.exists(dst):
        os.remove(dst)
    if not members:
        run([ar, "rcsD", dst])
    else:
        subprocess.check_call([ar, "rcsD", os.path.abspath(dst)] + members, cwd=d)


def collect_archives(ar, build_dir, out_lib_dir):
    found = {}
    for root, _, files in os.walk(os.path.join(build_dir, "subprojects")):
        for f in files:
            if f.endswith(".a") and f not in ("libinit.a", "libinit_arm7.a"):
                found[f] = os.path.join(root, f)
    order = []
    for name in ORDER_HGSS:
        if name in ("libfdapple.a", "libfdview.a"):
            order.append(name)
            continue
        if name in found:
            repack_archive(ar, found[name], os.path.join(out_lib_dir, name))
            order.append(name)
    # Include any remaining archives not listed
    for name, src in sorted(found.items()):
        if name not in order:
            repack_archive(ar, src, os.path.join(out_lib_dir, name))
            order.append(name)
    return order


def patch_fulldex_audio(libntr_dir):
    """SDL's AAudio driver, with OpenSL ES as the fallback, and libsim's own callback buffer.

    SDL_Init picks the first usable audio driver, and on Android that is OpenSL ES; on this device OpenSL ES stops and
    restarts its AudioTrack hundreds of times a run. AAudio never stops it. Both names go in the hint because SDL
    tries them in order: API 24 to 26 have no AAudio, and those devices must keep OpenSL ES and their sound.
    The open keeps a null obtained spec, so libsim's callback keeps its 230 frames a call: the sequencer advances one
    tempo step a callback, and a device-chosen 256 frames would play the music 10% slow.
    """
    sim_audio = os.path.join(libntr_dir, "libraries", "sim", "src", "sim_audio.cpp")
    wr(sim_audio, '#include "native_playback.h"\n' + rd(sim_audio))
    sim_main = os.path.join(libntr_dir, "libraries", "sim", "src", "sim_main.cpp")
    patch_once(
        sim_main,
        "  SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_TIMER |\n           SDL_INIT_JOYSTICK);\n",
        "#ifdef __ANDROID__\n"
        "  /* FULLDEX_AUDIO_DRIVER: AAudio first, OpenSL ES as the fallback for API 24 to 26. The hint\n"
        "   * goes before SDL_Init, which picks and holds the driver. */\n"
        "  SDL_SetHint(SDL_HINT_AUDIODRIVER, \"aaudio,openslES\");\n"
        "#endif\n"
        "  SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_TIMER |\n           SDL_INIT_JOYSTICK);\n",
        "FULLDEX_AUDIO_DRIVER",
    )
    patch_once(
        sim_audio,
        "    if(SDL_OpenAudio(&s_requestedAudioSpec, NULL) < 0) {\n"
        "        printf(\"SDL Error %s\\n\", SDL_GetError());\n"
        "    }\n",
        "    if(SDL_OpenAudio(&s_requestedAudioSpec, NULL) < 0) {\n"
        "        printf(\"SDL Error %s\\n\", SDL_GetError());\n"
        "    }\n"
        "#ifdef __ANDROID__\n"
        "    /* FULLDEX_AUDIO_DRIVER_OPEN: log the driver SDL chose and libsim's callback buffer. A null obtained\n"
        "     * spec keeps libsim's 230-frame callback: the sequencer advances one tempo step a callback, so a\n"
        "     * device-chosen 256 frames would play the music 10% slow. */\n"
        "    fprintf(stderr, \"fulldex: audio driver %s, callback %d Hz, %d samples\\n\",\n"
        "            SDL_GetCurrentAudioDriver(), s_requestedAudioSpec.freq, s_requestedAudioSpec.samples);\n"
        "#endif\n",
        "FULLDEX_AUDIO_DRIVER_OPEN",
    )
    patch_once(
        sim_audio,
        "    blip_read_samples(s_BlipRight, tempbuf+1, avail, TRUE);\n",
        "    blip_read_samples(s_BlipRight, tempbuf+1, avail, TRUE);\n"
        "#ifdef __ANDROID__\n"
        "    const int gain = NativePlayback::gain.load(std::memory_order_relaxed);\n"
        "    if (gain != 100) for (int i = 0; i < avail * 2; ++i) tempbuf[i] = tempbuf[i] * gain / 100;\n"
        "    /* FULLDEX_SGA_AUDIO_PEAK: a test can read that the device gets sound, not silence. About every 10 s\n"
        "     * for the first 60 reports, log the peak sample size, the callbacks with any nonzero sample and the\n"
        "     * most DS sound channels on at once. It only reads the buffer: the driver, the buffer size and the\n"
        "     * latency do not change. */\n"
        "    {\n"
        "        static int s_peakCalls, s_peakLoud, s_peakMax, s_peakReports, s_peakChannels;\n"
        "        int peak = 0, on = 0;\n"
        "        for(int ch = 0; ch < 16; ch++) on += (s_SIM_sndcnt[ch] >> 31) & 1;\n"
        "        if(on > s_peakChannels) s_peakChannels = on;\n"
        "        for(int i = 0; i < avail * 2; i++) {\n"
        "            int v = tempbuf[i] < 0 ? -tempbuf[i] : tempbuf[i];\n"
        "            if(v > peak) peak = v;\n"
        "        }\n"
        "        if(peak > s_peakMax) s_peakMax = peak;\n"
        "        if(peak > 0) s_peakLoud++;\n"
        "        if(++s_peakCalls >= 1920 && s_peakReports < 60) {\n"
        "            fprintf(stderr, \"fulldex: audio peak %d of 32767, %d of %d callbacks not silent, up to %d channels on\\n\",\n"
        "                    s_peakMax, s_peakLoud, s_peakCalls, s_peakChannels);\n"
        "            s_peakReports++;\n"
        "            s_peakCalls = s_peakLoud = s_peakMax = s_peakChannels = 0;\n"
        "        }\n"
        "    }\n"
        "#endif\n",
        "FULLDEX_SGA_AUDIO_PEAK",
    )


def patch_snd_heap_log(sub_root):
    """FULLDEX_SGA_SND_HEAP_LOG: a sound file that does not fit in the game's sound heap is named in native.log.

    NitroSystem's loader returns NULL when the sound heap is full, and the game then plays no music without a word
    (HeartGold and SoulSilver did so on 64-bit builds until hgss_build_android.py grew their heap). This logs the
    first 20 such loads with the file's size and the heap's free size. It changes no result.
    """
    p = os.path.join(sub_root, "libntrsystem", "libraries", "snd", "src", "sndarc_loader.c")
    if not os.path.exists(p):
        return
    patch_once(
        p,
        "    buffer = NNS_SndHeapAlloc(heap, len + RESERVED_AREASIZE, callback, data1, data2);\n"
        "    if (buffer == NULL) return NULL;\n",
        "    buffer = NNS_SndHeapAlloc(heap, len + RESERVED_AREASIZE, callback, data1, data2);\n"
        "    if (buffer == NULL) {\n"
        "        /* FULLDEX_SGA_SND_HEAP_LOG: a full sound heap silences music; say so */\n"
        "        static int s_fullLogs;\n"
        "        if (s_fullLogs < 20) {\n"
        "            s_fullLogs++;\n"
        "            fprintf(stderr, \"fulldex: sound heap full: file %u needs %u bytes, %u free\\n\",\n"
        "                    (unsigned)fileId, (unsigned)len, (unsigned)NNS_SndHeapGetFreeSize(heap));\n"
        "        }\n"
        "        return NULL;\n"
        "    }\n",
        "FULLDEX_SGA_SND_HEAP_LOG",
    )
    patch_once(p, "#include <nnsys/snd/sndarc_loader.h>\n",
               "#include <nnsys/snd/sndarc_loader.h>\n#include <stdio.h> /* FULLDEX_SGA_SND_HEAP_LOG_STDIO */\n",
               "FULLDEX_SGA_SND_HEAP_LOG_STDIO")


def patch_fulldex_clock_keeper(libntr_dir):
    """The big cluster's clock keeper (FULLDEX_CLOCK_KEEPER), a separate unit from the audio driver.

    One thread on cpu7 stays busy while the game thread logs a vblank at normal speed, so WALT sees the big cluster
    in use and holds 2.1 GHz instead of dropping to 1.4-1.6 when the rest of the device is quiet. It stops by itself
    in libsim's paused menu, during fast forward, and after 500 ms without a vblank (the app in the background, the
    screen off), and it does not start at all where cpu7 cannot be pinned.
    """
    sim_main = os.path.join(libntr_dir, "libraries", "sim", "src", "sim_main.cpp")
    patch_once(
        sim_main,
        "void SIM_SetInternalResolution(int internalRes) {\n",
        "#ifdef __ANDROID__\n"
        "#include <pthread.h>\n"
        "#include <sched.h>\n"
        "#include <stdio.h>\n"
        "#include <string.h>\n"
        "#include <time.h>\n"
        "#include <errno.h>\n"
        "/* FULLDEX_CLOCK_KEEPER: a keeper for the big cluster's clock. WALT sets the cluster's clock from how much\n"
        " * of it is in use. In the field the game thread uses about one core and spends the rest of the vblank\n"
        " * waiting for the display and the GPU, so on a quiet device the cluster settles at 1.4-1.6 GHz and the\n"
        " * field misses 60. One thread busy on cpu7 holds the cluster at 2.1 GHz; lower duty did not hold 59,\n"
        " * so the whole core is the price. It runs only while the game thread logs a vblank at normal speed, and\n"
        " * idles in libsim's paused menu, in fast forward, and after 500 ms without a vblank (the app in the\n"
        " * background, the screen off). Remove it once the game thread is cheap enough to hold 60 at the quiet\n"
        " * device's clock. */\n"
        "static volatile int s_fdKeeperWant = 0;\n"
        "static volatile unsigned long long s_fdKeeperTickNs = 0;\n"
        "\n"
        "static void* FdClockKeeper(void*) {\n"
        "  cpu_set_t set;\n"
        "  CPU_ZERO(&set);\n"
        "  CPU_SET(7, &set);\n"
        "  if (sched_setaffinity(0, sizeof(set), &set) != 0) {\n"
        "    /* No cpu7 (or a restricted cpuset): a free-running spin would burn a core with no clock gain. */\n"
        "    fprintf(stderr, \"fulldex: clock keeper not on cpu7: %s\\n\", strerror(errno));\n"
        "    return nullptr;\n"
        "  }\n"
        "  fprintf(stderr, \"fulldex: clock keeper on cpu7\\n\");\n"
        "  for (;;) {\n"
        "    struct timespec now;\n"
        "    clock_gettime(CLOCK_MONOTONIC, &now);\n"
        "    const unsigned long long n = (unsigned long long)now.tv_sec * 1000000000ull +\n"
        "                                 (unsigned long long)now.tv_nsec;\n"
        "    if (!s_fdKeeperWant || n - s_fdKeeperTickNs > 500000000ull) {\n"
        "      const struct timespec pause = {0, 20000000};\n"
        "      nanosleep(&pause, nullptr);\n"
        "    }\n"
        "  }\n"
        "  return nullptr;\n"
        "}\n"
        "\n"
        "static void FdStartClockKeeper(void) {\n"
        "  pthread_t t;\n"
        "  const int r = pthread_create(&t, nullptr, FdClockKeeper, nullptr);\n"
        "  if (r != 0) {\n"
        "    fprintf(stderr, \"fulldex: clock keeper not started: %s\\n\", strerror(r));\n"
        "    return;\n"
        "  }\n"
        "  pthread_detach(t);\n"
        "}\n"
        "#endif\n"
        "\n"
        "void SIM_SetInternalResolution(int internalRes) {\n",
        "FULLDEX_CLOCK_KEEPER",
    )
    patch_once(
        sim_main,
        "    sRenderFrameTime = frameNs;\n",
        "    sRenderFrameTime = frameNs;\n"
        "#ifdef __ANDROID__\n"
        "    {\n"
        "      static bool s_fdKeeperStarted = false;\n"
        "      if (!s_fdKeeperStarted) { s_fdKeeperStarted = true; FdStartClockKeeper(); }\n"
        "      s_fdKeeperWant = (!sFastForward && !SIM::GUI::IsGameLogicPaused()) ? 1 : 0;\n"
        "      s_fdKeeperTickNs = (unsigned long long)curTime.tv_sec * 1000000000ull +\n"
        "                         (unsigned long long)curTime.tv_nsec;\n"
        "    }\n"
        "#endif\n"
        "    /* FULLDEX_CLOCK_KEEPER_CALL */\n",
        "FULLDEX_CLOCK_KEEPER_CALL",
    )


def patch_fulldex_rpa_plat_hooks(libntr_dir):
    """Three functions upstream's plat-fulldex.patch calls from the kit (FULLDEX_RPA_PLAT_HOOKS).

    Native Platinum's src/map_header.c (FD_HackDataInit) reads the ROM's ARM9 and overlay table with
    FD_RomRawRead(off, buf, len), 1 when all of it was read; src/main.c times its main loop with FD_Now and FD_ProfAdd.
    Upstream's own kits have them in libfs and libsim; HeartGold and SoulSilver do not call them, so the linker drops
    them there (--gc-sections).
    """
    fs_file = os.path.join(libntr_dir, "libraries", "fs", "src", "fs_file.c")
    patch_once(
        fs_file,
        "BOOL FS_OpenFileDirect (",
        "#ifdef SDK_PORT\n"
        "/* FULLDEX_RPA_PLAT_HOOKS: raw bytes of FULLDEX_ROM, for native Platinum's FD_HackDataInit */\n"
        "int FD_RomRawRead(unsigned off, void *buf, unsigned len) {\n"
        "  pthread_once(&s_fdRomOnce, FD_RomInit);\n"
        "  if (s_fdRomFd < 0 || !buf || (unsigned long long)off + len > s_fdRomFileSize) return 0;\n"
        "  return pread(s_fdRomFd, buf, len, (off_t)off) == (ssize_t)len;\n"
        "}\n"
        "#endif\n"
        "\n"
        "BOOL FS_OpenFileDirect (",
        "FULLDEX_RPA_PLAT_HOOKS: raw bytes",
    )
    sim_main = os.path.join(libntr_dir, "libraries", "sim", "src", "sim_main.cpp")
    s = rd(sim_main)
    if "FULLDEX_RPA_PLAT_HOOKS: main loop" not in s:
        wr(sim_main, s + (
            "\n/* FULLDEX_RPA_PLAT_HOOKS: main loop timing for native Platinum's src/main.c (FDT): the clock, and the\n"
            " * times kept per slot for a debugger to read; nothing prints them. */\n"
            "#include <time.h>\n"
            "extern \"C\" unsigned long long FD_Now(void) {\n"
            "  struct timespec t;\n"
            "  clock_gettime(CLOCK_MONOTONIC, &t);\n"
            "  return (unsigned long long)t.tv_sec * 1000000000ull + (unsigned long long)t.tv_nsec;\n"
            "}\n"
            "extern \"C\" unsigned long long g_fdProfNs[32];\n"
            "unsigned long long g_fdProfNs[32];\n"
            "extern \"C\" void FD_ProfAdd(int i, unsigned long long ns) {\n"
            "  if (i >= 0 && i < 32) g_fdProfNs[i] += ns;\n"
            "}\n"))


RPV_UNIFORM_CACHE = r"""
/* FULLDEX_RPV_UNIFORM_CACHE: a uniform's location asked of the driver once per program and name, not on every draw.
 * glGetUniformLocation waits for the GPU's driver to answer; the 3D path asked for five or more a draw, which on the
 * Android emulator's GL pipe (and a phone's driver thread) was most of a frame. A program's locations do not change
 * while it lives, and libsim makes its programs once. */
static GLint FD_RpvUniformLoc(GLuint prog, const char *name) {
  static struct { GLuint prog; const char *name; GLint loc; } c[64];
  static int n = 0;
  for (int i = 0; i < n; i++)
    if (c[i].prog == prog && (c[i].name == name || strcmp(c[i].name, name) == 0)) return c[i].loc;
  const GLint loc = glGetUniformLocation(prog, name);
  if (n < 64) { c[n].prog = prog; c[n].name = name; c[n].loc = loc; n++; }
  return loc;
}
"""


def patch_rpv_uniform_cache(libntr_dir):
    """libsim's draws ask each uniform's location once (FULLDEX_RPV_UNIFORM_CACHE): every glGetUniformLocation in the
    3D path (g3_draw.cpp, sim_g3_GlRenderer.cpp) and the 2D composite (sim_main.cpp) goes through a cache. The same
    locations are used, so every game draws the same; it is for speed. Runs after the other patches of these files,
    which match their text."""
    src = os.path.join(libntr_dir, "libraries", "sim", "src")
    for name, anchor in (("g3_draw.cpp", "#include <simulator/sim_crc32.h>\n"),
                         ("sim_g3_GlRenderer.cpp", "#include <simulator/sim_crc32.h>\n"),
                         ("sim_main.cpp", "#include <simulator/sim_opengl.h>\n")):
        p = os.path.join(src, name)
        s = rd(p)
        if "FULLDEX_RPV_UNIFORM_CACHE" in s:
            continue
        if s.count(anchor) != 1:
            sys.exit(f"{p}: expected 1 match for {anchor!r}, found {s.count(anchor)}")
        if name == "sim_g3_GlRenderer.cpp":
            # sim_main selects g3shaderProgramID before returning to the game.
            # Draw uses that same program for glDrawArrays. Update it directly
            # instead of querying GL_CURRENT_PROGRAM for each uniform on GLES.
            s, count = re.subn(r"glProgramUniform(1i|1fv|4f)\(mShaderProgramId, ", r"glUniform\1(", s)
            if count != 8:
                sys.exit(f"{p}: expected 8 current-program uniforms, found {count}")
        s = s.replace("glGetUniformLocation(", "FD_RpvUniformLoc(")
        # (the cache itself asks the driver: put in after the calls were turned into the cache's)
        s = s.replace(anchor, anchor + "#include <string.h>\n" + RPV_UNIFORM_CACHE, 1)
        wr(p, s)


# ---------------------------------------------------------------------------------------------------------------------
# FULLDEX_AHL_HW_LAYOUT: the DS registers at their DS offsets
#
# libsim's sim_vars.c declares the DS registers one by one, and lld keeps them in declaration order, not at their DS
# offsets. The SDK and libsim reach many of them as "the first one plus n times the stride", so in the Android link:
# sound channels 1-15 (SOUND0CNT + 0x10 n) wrote on SOUNDCNT, the capture registers, SPI and the shared area
# s_HW_MAIN_MEM_SYSTEM; GX_Init's clear of the sub engine's block zeroed the DMA, card and timer registers and OS_IME;
# its clear of the main engine's block zeroed the sub engine's BG0CNT/BG1CNT; the fog and toon tables were filled at a
# stride of 8; and clears of the sub OBJ VRAM (to +0x40000) ran 128 KB into s_HW_LCDC_VRAM.
G3X_TABLES = (
    ("EDGE_COLOR", 4, True),
    ("FOG_TABLE", 8, True),
    ("TOON_TABLE", 16, True),
    ("CLIPMTX_RESULT", 16, False),
    ("VECMTX_RESULT", 9, False),
)
IO_BLOCKS = (
    (("GX", "G2", "G3X"), 0x000, 0x070),
    (("MI",), 0x0B0, 0x0F0),
    (("OS",), 0x100, 0x110),
    (("GX",), 0x240, 0x250),
    (("SND",), 0x400, 0x1000),
    (("GXS", "G2S"), 0x1000, 0x1070),
)


def io_regs(libntr_dir, module):
    """{register name: (offset, size)} from libntr's nitro/hw/X86/ioreg_MODULE.h"""
    h = rd(os.path.join(libntr_dir, "include", "nitro", "hw", "X86", "ioreg_%s.h" % module))
    off, size = {}, {}
    for l in h.splitlines():
        f = l.split()
        if len(f) >= 3 and f[0] == "#define" and f[1].startswith("REG_") and f[1].endswith("_OFFSET"):
            try:
                off[f[1][4:-7]] = int(f[2], 16)
            except ValueError:
                pass
        elif len(f) >= 3 and f[0] == "#define" and f[1].startswith("reg_%s_" % module):
            for ty, n in (("REGType8v", 1), ("REGType16v", 2), ("REGType32v", 4), ("REGType64v", 8)):
                if ty in l:
                    size[f[1][len("reg_%s_" % module):]] = n
    return {"s_reg_%s_%s" % (module, n): (o, size.get(n, 4)) for n, o in off.items() if n in size}


def hw_layout_asm(libntr_dir):
    """fd_hw_layout.s for the target, and the names it defines"""
    sec = '.section .data.fd_hw,"aw"'
    out = ["// fd_hw_layout.s (build_android_ntr_kit.py): DS registers at their DS offsets",
           "    " + sec, "    .p2align 4"]
    names = []

    def label(n):
        names.append(n)
        out.extend(["    .globl " + n, n + ":"])
    label("s_reg_PAD_KEYINPUT")
    out += ["    .short 0x03FF", "    .p2align 4"]
    for name, words, halves in G3X_TABLES:
        for i in range(words):
            n = "s_reg_G3X_%s_%d" % (name, i)
            label(n)
            if halves:
                label(n + "_L")
            out.append("    .short 0")
            if halves:
                label(n + "_H")
            out.append("    .short 0")
        out.append("    .p2align 4")
    table_names = set(names)
    for modules, lo, hi in IO_BLOCKS:
        # The sound block runs to 0x1000, as on the DS (nothing is mapped there): libsim's sound code writes 16-bit
        # values past channel 15 (DS 0x520-0x743), which with the block ending at 0x520 landed on the sub engine's
        # DISPCNT and BG registers right after it and wiped the battle buttons' colors and labels.
        if modules == ("SND",):
            hi = max(hi, 0x1000)
        regs = sorted((o, n) for m in modules for n, (o, z) in io_regs(libntr_dir, m).items()
                      if lo <= o < hi and n not in table_names)
        at = lo
        for o, n in regs:
            if o > at:
                out.append("    .space 0x%x" % (o - at)); at = o
            label(n)
        out += ["    .space 0x%x" % (hi - at), "    .p2align 4"]
    # The sub screen's OBJ VRAM: the headers' HW_DB_OBJ_VRAM_END is the array's start + 0x40000 (the size the SDK
    # clears and loads), but sim_vars.c's array is 0x20000, so those writes run 128 KB into the data after it
    # (the title screen's 3D draw then calls a function pointer that was overwritten). It gets the whole 0x40000.
    out += ["    .p2align 12"]
    label("s_HW_DB_OBJ_VRAM")
    out += ["    .space 0x40000", "    .p2align 4"]
    # FULLDEX_DKP_DB_BG_VRAM: the sub screen's BG VRAM likewise. HW_DB_BG_VRAM_SIZE is HW_BG_VRAM's size (0x80000)
    # for a 0x20000-byte array; Platinum clears it by that size (evolution, egg hatch, credits). Give it 0x80000.
    out += ["    .p2align 12"]
    label("s_HW_DB_BG_VRAM")
    out += ["    .space 0x80000", "    .p2align 4"]
    return "\n".join(out) + "\n", names


def patch_hw_layout(libntr_dir):
    """sim_vars.c without the definitions fd_hw_layout.s makes"""
    p = os.path.join(libntr_dir, "libraries", "sim", "src", "sim_vars.c")
    asm, names = hw_layout_asm(libntr_dir)
    want = set(names)
    s = rd(p)
    lines, gone = [], set()  # (lines already marked do not match again)
    for line in s.split("\n"):
        m = (re.match(r"\s*REGType\d+v\s+(\w+)\s*(=[^;]*)?;", line) or
             re.match(r"\s*u8\s+(s_HW_DB_OBJ_VRAM|s_HW_DB_BG_VRAM)\s*\[[^]]*\]\s*;", line))
        if m and m.group(1) in want:
            lines.append("/* FULLDEX_DSK_HW_LAYOUT: in fd_hw_layout.s */ // " + line)
            gone.add(m.group(1))
        else:
            lines.append(line)
    if gone:
        wr(p, "\n".join(lines))
    print("DS register layout: %d registers in fd_hw_layout.s, %d of them were in sim_vars.c" % (len(want), len(gone)), flush=True)
    return asm, names


def check_hw_layout(nm, binary, libntr_dir, whole=True):
    """Verify binary's DS register and palette layout via nm (ELF). Returns a list of problems ([] when ok).
    whole=False checks an individual fd_hw_layout.o object (which does not define the palette symbols)."""
    r = subprocess.run([nm, binary], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, universal_newlines=True)
    every = {}
    for l in r.stdout.splitlines():
        f = l.split()
        if len(f) in (3, 4) and f[-2] in "BbDdSsCc":
            n = f[-1]
            if n.startswith("_s_"):
                n = n[1:]
            every[n] = int(f[0], 16)
    bad = []
    if whole:
        if "s_reg_SND_SOUND0CNT" not in every:
            bad.append("no s_reg_SND_SOUND0CNT (stripped, or not this kit's libsim)")
        for x, y in (("s_HW_BG_PLTT", "s_HW_OBJ_PLTT"), ("s_HW_DB_BG_PLTT", "s_HW_DB_OBJ_PLTT")):
            if x not in every or y not in every or every[y] - every[x] != 0x200:
                bad.append("%s is not 0x200 bytes after %s" % (y, x))
    for name, words, _halves in G3X_TABLES:
        base = every.get("s_reg_G3X_%s_0" % name)
        for i in range(words):
            v = every.get("s_reg_G3X_%s_%d" % (name, i))
            if base is not None and v is not None and v != base + 4 * i:
                bad.append("3D table %s word %d at +0x%x" % (name, i, v - base))
    for modules, lo, hi in IO_BLOCKS:
        regs = {n: oz for m in modules for n, oz in io_regs(libntr_dir, m).items() if lo <= oz[0] < hi}
        base = {every[n] - regs[n][0] for n in regs if n in every}
        if len(base) > 1:
            bad.append("the %s registers are not at their DS offsets (%d bases)" % ("/".join(modules), len(base)))
    snd, gxs = every.get("s_reg_SND_SOUND0CNT"), every.get("s_reg_GXS_DB_DISPCNT")
    if snd is not None and gxs is not None and gxs - snd < 0xC00:
        bad.append("GXS_DB_DISPCNT is SOUND0CNT+0x%x, not >= +0xC00" % (gxs - snd))
    v = every.get("s_HW_DB_OBJ_VRAM")
    after = min((w for w in every.values() if v is not None and w > v), default=None)
    if v is None:
        bad.append("no s_HW_DB_OBJ_VRAM")
    elif after is not None and after - v < 0x40000:
        bad.append("s_HW_DB_OBJ_VRAM has 0x%x bytes before the next symbol, not 0x40000" % (after - v))
    return bad


def ahl_add_hw_layout(asm, tc_bin, ar, work, kit_dir, libntr_dir):
    """FULLDEX_AHL_HW_LAYOUT: fd_hw_layout.o, checked with nm, into kit_dir/lib/libsim.a"""
    hw_s = os.path.join(work, "fd_hw_layout-android-arm64.s")
    hw_o = os.path.join(work, "fd_hw_layout.o")
    wr(hw_s, asm)
    run([os.path.join(tc_bin, "clang"), f"--target=aarch64-linux-android{API}", "-c", hw_s, "-o", hw_o])
    bad = check_hw_layout(os.path.join(tc_bin, "llvm-nm"), hw_o, libntr_dir, whole=False)
    if bad:
        sys.exit("fd_hw_layout.o: " + "; ".join(bad))
    run([ar, "rs", os.path.join(kit_dir, "lib", "libsim.a"), hw_o])


def ahl_check_main(argv):
    """build_android_ntr_kit.py --check-hw-layout GAME.so KIT_DIR [NDK]: the post-link check on an unstripped .so
    (run it before llvm-strip, or on a relink without it). Exits 1 when a block is out of place."""
    if len(argv) < 2:
        sys.exit("usage: build_android_ntr_kit.py --check-hw-layout GAME.so KIT_DIR [NDK]")
    so, kit = argv[0], argv[1]
    nm = "llvm-nm"
    if len(argv) > 2:
        nm = (glob.glob(os.path.join(argv[2], "toolchains", "llvm", "prebuilt", "*", "bin", "llvm-nm")) or [nm])[0]
    bad = check_hw_layout(nm, so, os.path.join(kit, "inc", "subprojects", "libntr"))
    for b in bad:
        print("DS register layout: " + b)
    if not bad:
        print("DS register layout: palettes back to back, 3D tables whole, I/O blocks at their DS offsets, "
              "sub engine at SOUND0CNT+0xC00, sub OBJ VRAM 0x40000")
    sys.exit(1 if bad else 0)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--ndk", required=True)
    ap.add_argument("--sdl2-so", required=True)
    ap.add_argument("--sdl2-inc", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--work", default=None)
    ap.add_argument("--reuse-subprojects", default=None)
    ap.add_argument("--firmware", default=None)
    ap.add_argument("--games", default="soulsilver,heartgold,platinum")
    a = ap.parse_args()

    out_root = os.path.abspath(a.out)
    work = os.path.abspath(a.work or (out_root + "-work"))
    os.makedirs(work, exist_ok=True)
    os.makedirs(out_root, exist_ok=True)

    tc_dirs = glob.glob(os.path.join(os.path.abspath(a.ndk), "toolchains", "llvm", "prebuilt", "*"))
    if not tc_dirs:
        sys.exit(f"Android NDK LLVM toolchain not found under {a.ndk}")
    tc = tc_dirs[0]
    tc_bin = os.path.join(tc, "bin")
    sysroot = os.path.join(tc, "sysroot")
    ar = os.path.join(tc_bin, "llvm-ar")

    proj_dir = os.path.join(work, "proj")
    sub_root = os.path.join(proj_dir, "subprojects")
    os.makedirs(proj_dir, exist_ok=True)
    fetch_subprojects(sub_root, os.path.abspath(a.reuse_subprojects) if a.reuse_subprojects else None)
    before_reset = reset_subprojects(sub_root)

    libntr_dir = os.path.join(sub_root, "libntr")
    patch_backup_h(libntr_dir)
    patch_fs_file_c(libntr_dir)
    patch_fulldex_rpa_plat_hooks(libntr_dir)
    patch_widescreen_single(libntr_dir)
    patch_sim_main_cpp(libntr_dir)
    patch_fulldex_audio(libntr_dir)
    patch_snd_heap_log(sub_root)
    patch_fulldex_clock_keeper(libntr_dir)
    patch_g3_keep(libntr_dir)
    patch_g3_client_verts(libntr_dir)
    patch_sim_gui_cpp(libntr_dir)
    patch_sim_g3_lighting(libntr_dir)
    patch_sim_g3_stacks(libntr_dir)
    patch_gx_bgcnt_c(libntr_dir)
    patch_gx_vramcnt_c(libntr_dir)
    patch_sim_g2_direct_color(libntr_dir)
    patch_sim_g2_view_uploads(libntr_dir)
    patch_sim_layer_clears(libntr_dir)
    patch_sim_g2_bgline_text(libntr_dir)
    patch_sim_crc32_slicing(libntr_dir)
    patch_sim_g2_objline(libntr_dir)
    patch_sim_g2_bgline_tile(libntr_dir)
    patch_g2d_ncl_load_c(sub_root)
    patch_g2d_deferred_frees(sub_root)
    patch_meson_android(sub_root)

    # Apply upstream's OpenGL ES 3.0 and iOS/Android touchpad + ntr_main patches
    for script in ("ntr_gles.py", "ntr_ios.py"):
        run([sys.executable, os.path.join(MAC_TOOLS, script), libntr_dir])

    # Patch sim_Input.cpp AFTER ntr_ios.py (adds Android SDL_GameController + touch persistence)
    patch_sim_input_cpp(libntr_dir)
    patch_rpv_uniform_cache(libntr_dir)  # FULLDEX_RPV_UNIFORM_CACHE
    ahl_asm, _ahl_names = patch_hw_layout(libntr_dir)  # FULLDEX_AHL_HW_LAYOUT
    keep_unchanged_mtimes(before_reset)

    # Shared deps (SDL2 headers + enet + fd_apple)
    deps_inc = os.path.join(work, "deps-inc")
    os.makedirs(deps_inc, exist_ok=True)
    sdl_dst = os.path.join(deps_inc, "SDL2")
    if os.path.exists(sdl_dst):
        shutil.rmtree(sdl_dst)
    shutil.copytree(os.path.abspath(a.sdl2_inc), sdl_dst)

    enet_a = os.path.join(work, "libenet.a")
    build_enet(work, tc_bin, ar, deps_inc, enet_a)

    fd_apple_o = os.path.join(work, "fd_apple.o")
    fd_apple_a = os.path.join(work, "libfdapple.a")
    run([
        os.path.join(tc_bin, "clang"),
        f"--target=aarch64-linux-android{API}",
        f"--sysroot={sysroot}",
        "-fPIC", "-O2", "-c",
        os.path.join(MAC_TOOLS, "fd_apple.c"),
        "-o", fd_apple_o,
    ])
    run([ar, "rcs", fd_apple_a, fd_apple_o])

    # FullDex's single-screen view (ntr_view.cpp, fd_view.h): FullDex's own layouts and compositor from frontend/
    fd_view_o = os.path.join(work, "ntr_view.o")
    fd_view_a = os.path.join(work, "libfdview.a")
    run([
        os.path.join(tc_bin, "clang++"),
        f"--target=aarch64-linux-android{API}",
        f"--sysroot={sysroot}",
        "-std=c++20", "-fPIC", "-O2", "-ffunction-sections", "-fdata-sections", "-c",
        "-I" + os.path.join(HERE, "fdx_sdl"), "-I" + HERE,
        "-I" + os.path.join(REPO, "frontend"), "-I" + os.path.join(REPO, "melonDS", "src"), "-I" + REPO,
        os.path.join(HERE, "ntr_view.cpp"),
        "-o", fd_view_o,
    ])
    if os.path.exists(fd_view_a):
        os.remove(fd_view_a)
    font = os.path.join(work, "launcher_cjk.o")
    run([os.path.join(tc_bin, "clang++"), f"--target=aarch64-linux-android{API}",
         f"--sysroot={sysroot}", "-fPIC", "-c", os.path.join(REPO, "frontend", "launcher_cjk.cpp"), "-o", font])
    run([ar, "rcs", fd_view_a, fd_view_o, font])

    cross_file = os.path.join(work, "android-arm64.cross")
    write_cross_file(cross_file, tc_bin, sysroot, deps_inc)
    write_wrapper_meson(proj_dir)

    games = [g.strip() for g in a.games.split(",") if g.strip()]
    for game in games:
        if game not in GAME_SPECS:
            sys.exit(f"unknown game: {game}")
        kit_name, code, maker = GAME_SPECS[game]
        bdir = os.path.join(work, f"build-{kit_name}")
        if not os.path.exists(os.path.join(bdir, "build.ninja")):
            run([
                "meson", "setup", bdir, proj_dir,
                "--cross-file", cross_file,
                f"-Dcard_game_code={code}",
                f"-Dcard_maker_code={maker}",
            ])
        run(["ninja", "-C", bdir])

        kit_dir = os.path.join(out_root, kit_name)
        shutil.rmtree(kit_dir, ignore_errors=True)
        os.makedirs(os.path.join(kit_dir, "lib"))
        os.makedirs(os.path.join(kit_dir, "inc", "subprojects"))
        os.makedirs(os.path.join(kit_dir, "inc", "build", "subprojects"))

        wr(os.path.join(kit_dir, "wide-kit"), "1\n")
        order = collect_archives(ar, bdir, os.path.join(kit_dir, "lib"))
        ahl_add_hw_layout(ahl_asm, tc_bin, ar, work, kit_dir, libntr_dir)  # FULLDEX_AHL_HW_LAYOUT
        shutil.copyfile(fd_apple_a, os.path.join(kit_dir, "lib", "libfdapple.a"))
        shutil.copyfile(fd_view_a, os.path.join(kit_dir, "lib", "libfdview.a"))
        shutil.copyfile(enet_a, os.path.join(kit_dir, "lib", "libenet.a"))
        shutil.copyfile(os.path.abspath(a.sdl2_so), os.path.join(kit_dir, "lib", "libSDL2.so"))
        wr(os.path.join(kit_dir, "lib", "order.txt"), "\n".join(order) + "\n")

        for s in REPOS:
            inc = os.path.join(sub_root, s, "include")
            if os.path.isdir(inc):
                shutil.copytree(inc, os.path.join(kit_dir, "inc", "subprojects", s, "include"))
        shutil.copytree(
            os.path.join(libntr_dir, "gen"),
            os.path.join(kit_dir, "inc", "subprojects", "libntr", "gen"),
            ignore=shutil.ignore_patterns("*.c", "*.cpp", "*.py"),
        )
        # Copy generated headers from meson build (fx_const.h, git_info.h)
        for root, _, files in os.walk(os.path.join(bdir, "subprojects", "libntr")):
            for f in files:
                if f.endswith(".h"):
                    rel = os.path.relpath(os.path.join(root, f), os.path.join(bdir, "subprojects"))
                    dst = os.path.join(kit_dir, "inc", "build", "subprojects", rel)
                    os.makedirs(os.path.dirname(dst), exist_ok=True)
                    shutil.copyfile(os.path.join(root, f), dst)
        shutil.copytree(deps_inc, os.path.join(kit_dir, "inc", "deps"))
        if a.firmware and os.path.exists(a.firmware):
            shutil.copyfile(a.firmware, os.path.join(kit_dir, "firmware.bin"))
        lic = os.path.join(libntr_dir, "LICENSE")
        if os.path.exists(lic):
            shutil.copyfile(lic, os.path.join(kit_dir, "LICENSE-libntr.txt"))
        print(f"built Android kit: {kit_dir} ({len(order)} archives)", flush=True)


if __name__ == "__main__":
    if sys.argv[1:2] == ["--check-hw-layout"]:  # FULLDEX_AHL_HW_LAYOUT
        ahl_check_main(sys.argv[2:])
    main()
