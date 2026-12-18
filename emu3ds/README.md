# FullDex 3DS Emulator

Play (Emulator) for the 3DS games on Windows and Linux: Azahar's libretro core with FullDex's own game features
around it. FullDex starts it the way it starts the 3DS games' own programs (`n3ds.h` `PlayEmulator`), from
`3ds/emulator`: for players who would rather play now than build the game first. Not on the Switch, whose 3DS
games are always built.

What FullDex gives it (`fdmenu.h`):
- FullDex's glass pause menu, drawn by the DS games' own Menu (`ui.h`) through the plain-words interface the GBA
  player uses (`gba_glass.h`, built in by `glass_impl.cpp`), in FullDex's language: RESUME, SAVE, LOAD,
  FAST FORWARD, CHEATS, FREE CAMERA, TOUCH SCREEN, SETTINGS, RESET GAME, QUIT.
- The screens: SCREEN LAYOUT (MERGED: one screen with the touch screen over its corner; LARGE SCREEN; STACKED;
  SIDE BY SIDE), SWAP SCREENS, SMALL SCREEN SIZE, 3D RESOLUTION, SMOOTH SCALING, BORDERLESS FULLSCREEN.
- Save states in eight slots with their pictures, as the DS games', and the AUTO SAVE STATE: saved on quitting,
  played on from at the next start when it is newer than the save.
- The settings FullDex shares with its other games (FPS COUNTER, SMOOTH SCALING, VOLUME, FAST FORWARD SPEED,
  AUTO SAVE STATE), read from and written back to FullDex's settings.cfg.
- The game's cheats as FullDex's 3DS program has them (`titles/<title id>/cheats.txt`), and the player's own.
- The game's HD texture pack from where FullDex keeps it (`3ds/<title id>/data/hd-textures`).
- The free camera (right stick, R3 puts it back) and the save kept the same as FullDex's copy.

Controls: + or - (or Home, or Esc) open the menu. Left stick the circle pad, ZR held fast forward, L3 brings up the
touch cursor (the right stick moves it, ZL or R3 touches), otherwise the right stick turns the free camera and R3
puts it back. The mouse or a finger touches the touch screen. Keyboard: arrows, X/Z/S/A for A/B/X/Y, Q/W for
L/R, Enter Start, right Shift Select, Space fast forward, Tab the touch cursor, C the free camera, F11 full screen.

Files:
- `main.cpp`: the player (OpenGL 4.3, a context of its own beside the core's so the core's GL state is left alone).
- `fdmenu.h`, `overlay.h`, `glass_impl.cpp`: FullDex's features, drawn over the game.
- `patch_azahar.py`: FullDex's changes to Azahar: the free camera in the libretro core (`fulldex_set_freecam`),
  cheats from the frontend (`retro_cheat_set`), HD textures from FullDex's folder (`FULLDEX_TEXTURES`).
- `build.sh windows|linux`: Azahar's pinned release built with those changes, and the player, into `build-emu3ds/`.

Tests: `--shots "30:a.bmp,35:b.bmp"`, `--press "12:A,14:START"`, `--menu-keys "40:menu,41:down,42:a"`,
`--cams`, `--quit-at <s>`, `--log <file>`, `--mute`.

Azahar (https://github.com/azahar-emu/azahar) is GPL v3, as FullDex; its licence goes with the files as
`LICENSE-Azahar.txt`.
