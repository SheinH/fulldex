// FAST FORWARD MUSIC for the Game Boy games (ff_music_gba.h): parking the hidden copy's main loop and calling the game's
// own PlayMusic on it. Adapted from PokeDaisy by Lidor Itzhari - https://github.com/lidor30/pokedaisy (GPL 3):
// pk_sound_renderer.c's pk_api_sound_park_gb and pk_api_sound_call_gb.
#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
struct mCore;
// Runs the copy to the first instruction with its interrupts on (IME, IE's VBlank bit, the LCD on) and sends its PC to
// `spin`, a `jr @` (18 FE) in ROM bank 0, or two WRAM bytes it writes one into. 1 if it parked.
int pk_gb_park(struct mCore* core, uint16_t spin);
// Calls `fn` (bank 0) with A = a, C = c and DE = c on the parked copy, interrupts held off, until it returns to `ret`.
int pk_gb_call(struct mCore* core, uint16_t fn, uint8_t a, uint8_t c, uint16_t ret);
#ifdef __cplusplus
}
#endif
