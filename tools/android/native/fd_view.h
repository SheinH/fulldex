/*
 * fd_view.h -- between libsim (the native game's DS hardware, patched by build_android_ntr_kit.py) and FullDex's
 * single-screen view (ntr_view.cpp, libfdview.a in the Android kit).
 *
 * In the SINGLE layout libsim draws each engine's layers on the processor as always, then hands them over here
 * (FD_ViewEngine) instead of compositing them with its own shader; after both engines FD_ViewFrame composes the two
 * screens with melonDS's rules, picks FullDex's layout from the game functions that ran, and draws the window with
 * FullDex's GPU compositor, the widescreen 3D world from libsim's 3D framebuffer.
 */
#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* One 2D engine's frame: its registers and libsim's layer buffers (256x384 RGBA each, the engine's screen in the
 * half G2SIM_PlotPixel put it in: the top screen at rows 383-y, the bottom at 191-y). */
typedef struct FdEngineLayers {
  int topScreen;                /* this engine is shown on the top screen */
  uint32_t dispcnt;
  uint16_t bgcnt[4];
  uint16_t bldcnt, bldalpha, bldy, masterBright;
  uint16_t winin, winout, win0h, win0v, win1h, win1v;
  uint16_t backdrop;            /* palette entry 0, BGR555 */
  const uint8_t *bg[4];         /* null: the background is off */
  const uint8_t *obj[4];        /* sprites by priority */
  const uint8_t *objWin;        /* the sprite window */
  /* For battles (battlewide.h): the scroll (libsim draws every line with the frame's), the engine's memory. */
  uint16_t hofs[4], vofs[4];
  const uint8_t *bgVram, *objVram; /* as the engine sees them: 512 / 256 KB for the main engine, 128 KB for the sub */
  uint32_t bgVramSize, objVramSize;
  const uint8_t *bgPltt, *objPltt; /* 0x200 bytes each */
  const uint8_t *oam;              /* 0x400 bytes */
  /* Display capture, the main engine's only (null on the sub engine): DISPCAPCNT, which the view clears once it has
   * captured a frame, as the DS does; libsim's LCDC memory, banks A-D at 0x20000 each; VRAMCNT A-D. */
  volatile uint32_t *dispcapcnt;
  uint8_t *lcdcVram;
  uint8_t vramcnt[4];
} FdEngineLayers;

/* Banks A-D written by a capture while in LCDC (gx_vramcnt.c, patched by build_android_ntr_kit.py): when such a bank
 * is next mapped as the main engine's BG, its LCDC copy goes there. libsim keeps the two apart; the DS has one bank. */
extern unsigned char g_fdCapturedBanks[4];

/* The 3D world's width over the DS screen's (libsim widens its 3D projection and framebuffer by it). */
extern float g_fdWideScale;

/* The view runs (the game has FullDex's function watch: SoulSilver and HeartGold). */
int FD_ViewOn(void);
/* g_fdWideScale for a window of this size. */
float FD_ViewWideScale(int winW, int winH);
void FD_ViewEngine(int isSub, const FdEngineLayers *e);
/* After both engines: the window drawn. g3Fbo: libsim's 3D framebuffer (g3W x g3H, the main engine's 3D in its upper
 * half when dispSel, else the lower); paused: the game's frame did not run (libsim's menu). */
void FD_ViewFrame(int winW, int winH, unsigned g3Fbo, int g3W, int g3H, int dispSel, int paused);
/* In place of FD_ViewEngine and FD_ViewFrame, for a vblank in which the game drew nothing new (the second of
 * HeartGold's two a frame, FD_RepeatNextVBlank): the last picture again, the function watch and the scene picker run
 * as on every vblank. 0: there is no last picture of this window's size, so draw the frame whole. */
int FD_ViewRepeat(int winW, int winH);
/* libsim's frame schedule (sim_main.cpp): the nanoseconds it slept since the last call, time the vblanks had to spare
 * that the swap's wait for the display's refresh did not take up first. */
unsigned long long FD_TakeSleptNs(void);
/* The game's vblanks so far, counted whether or not a picture was made for them. */
unsigned FD_VBlankCount(void);

/* Input (sim_Input.cpp): a touch at (px, py) of a winW x winH window to the touch screen's pixel, 0 if it is not
 * over it. */
int FD_Merged_MapTouch(int px, int py, int winW, int winH, int *outDsX, int *outDsY);
void FD_Merged_NoteKey(int keyBit, int down);

/* The menu (sim_gui.cpp): the other screen large (FullDex's manual flip). */
void FD_ToggleBottomOverlay(void);
int FD_BottomOverlayOn(void);
int FD_GetOverlayRect(int *x, int *y, int *w, int *h, int *winW, int *winH);
int FD_IsSingleLayout(void);

#ifdef __cplusplus
}
#endif
