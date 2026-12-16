/* fd_view.h -- bridge between libsim and FullDex's single-screen Android view (ntr_view.cpp). */
#pragma once
#include <stdint.h>

#ifdef __cplusplus
#include <atomic>
extern "C" {
#endif

typedef struct FdEngineLayers {
  int topScreen;
  uint32_t dispcnt;
  uint16_t bgcnt[4];
  uint16_t bldcnt, bldalpha, bldy, masterBright;
  uint16_t winin, winout, win0h, win0v, win1h, win1v;
  uint16_t backdrop;
  const uint8_t *bg[4];
  const uint8_t *obj[4];
  const uint8_t *objWin;
  uint16_t hofs[4], vofs[4];
  const uint8_t *bgVram, *objVram;
  uint32_t bgVramSize, objVramSize;
  const uint8_t *bgPltt, *objPltt;
  const uint8_t *oam;
  volatile uint32_t *dispcapcnt;
  uint8_t *lcdcVram;
  uint8_t vramcnt[4];
} FdEngineLayers;

extern unsigned char g_fdCapturedBanks[4];

int FD_ViewOn(void);
float FD_ViewWideScale(int winW, int winH);
void FD_ViewEngine(int isSub, const FdEngineLayers *e);
void FD_ViewFrame(int winW, int winH, unsigned g3Fbo, int g3W, int g3H, int dispSel, int paused);
int FD_ViewRepeat(int winW, int winH);
unsigned FD_VBlankCount(void);
int FD_Merged_MapTouch(int px, int py, int winW, int winH, int *outDsX, int *outDsY);
void FD_ToggleBottomOverlay(void);
int FD_BottomOverlayOn(void);
int FD_IsSingleLayout(void);

#ifdef __cplusplus
}
extern std::atomic<float> g_fdWideScale;
extern std::atomic<unsigned> g_fdPlaybackEvents;
#endif
