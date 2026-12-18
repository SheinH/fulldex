# Native Android builds for Gen 4 DS games and Black

This guide explains how to build native Android libraries for supported Gen 4 DS ROM hacks using the `--hack` flag on [`tools/android/native/hgss_build_android.py`](../tools/android/native/hgss_build_android.py) and [`tools/android/native/plat_build_android.py`](../tools/android/native/plat_build_android.py). For emulated ROM hack status across all platforms, see [`ROM-HACKS.md`](ROM-HACKS.md).

## Supported hacks

| Hack | Base game | Header code | Native build | Notes |
| --- | --- | --- | --- | --- |
| Sacred Gold 1.05 Classic | HeartGold (US) | `IPKE` | Supported | ARM9 Poke Mart lists and badge shelf ported at build time by `tools/native/hacks/hgss/hgss_hack.py`; ROM files loaded at run time |
| Storm Silver 1.05 Classic | SoulSilver (US) | `IPGE` | Supported | Same code-diff profile as Sacred Gold 1.05 Classic |
| Renegade Platinum 1.3.0 | Platinum (US) | `CPUE` | Supported | Runtime data loaded via `FD_HackDataInit`; compiled tables and `BattleSystem_TypeMatchup` limit ported at build time by `tools/native/hacks/plat/` |
| Blaze Black 2 Redux 1.4.1 | Black 2 (US) | `IREO` | Not supported | Black 2 requires emulation |

No ROM data, game assets, or decompiled game code are stored in this repository. Every hack table and code edit is extracted from the player's own ROM at build time.

## Build the Android widescreen kit

Use Python 3.12 or later, Git, Meson, Ninja and the Android NDK (tested with 27.2.12479018). Build the FullDex APK first to get the arm64 SDL2 libraries and headers in `build-android-deps/sdl2-arm64-v8a`. You can also set `FULLDEX_ANDROID_SDL2` to an existing arm64 SDL2 installation.

```sh
python3 tools/native/build.py --target android --rom "/path/to/game.nds" --out ./out
```

The command detects the game, downloads and verifies the FullDex Native Builder archive, builds the kit and compiles the game. Use `--builder` for an unpacked builder. Use `--clean-only` to require a clean ROM. Give each ROM its own `--work` directory when switching between hacks. Keep these files separate from any prebuilt kit's work directory.

Copy the resulting `fulldex-native-<game>` folder from `out` beside the ROM on the device. Rebuild this folder when updating native playback. An APK update alone leaves the old game library in place.

Tap the menu button, then **Settings > Playback**. Recompiled HeartGold, SoulSilver, Platinum and Black share FullDex's saved speed, Hold or Toggle behavior and Smart Fast setting. Tap **Fast** to use the selected behavior. **Max** runs the native game as fast as the device allows and keeps the last numeric speed for emulation. Selecting a numeric speed in either mode clears Max.

Smart Fast slows down for text, the in-game menu and battle commands. **Settings > Sound** controls volume and whether audio plays during fast forward. Native music keeps its normal tempo. If the game already has its own settings file, changes apply to that game. Otherwise they apply to all games using the shared settings.

### Keep clean games and hacks together on Android

Pass `--collection` with the same output folder and a separate work folder for each ROM. For example, build HeartGold and Sacred Gold with these commands.

```sh
python3 tools/native/build.py --target android --collection --rom "Pokemon HeartGold.nds" --work ./work/hg --out ./out
python3 tools/native/build.py --target android --collection --rom "Pokemon SacredGold.nds" --work ./work/sg --out ./out
```

Copy the resulting `fulldex-native-heartgold` folder beside both ROMs. Each build has a subfolder named for its code fingerprint. FullDex checks the manifest before loading a library. It also checks the original flat layout, the parent folder, and the app's `ds/native` folder. Keep distinct ROM filenames for separate hack saves.

### Build Black for Android

Use the English Black ROM (IRBO), CMake, Ninja, `patch`, Python 3.12 or later and the Android NDK. The first run downloads the builder, mobile kit and WebAssembly tools. The source-built Eidos host goes in the APK. The game library stays on your device beside your own ROM.

```sh
python3 tools/native/build.py --target android --collection --rom "Pokemon Black.nds" --work ./work/black --out ./out
SSR_ANDROID_DS_KIT="$PWD/work/black/kit" SSR_ANDROID_ABIS=arm64-v8a tools/android/build_all.sh "/path/to/SoulSilver.nds"
```

The APK build uses SoulSilver for FullDex's tables. Install that APK and copy `out/fulldex-native-black` beside Black. Rebuild both parts together after an update. The runtime reads FullDex's global settings and any override beside the save. The native pause menu becomes available when Black enters the FullDex view after its opening movie.

## How it works

Native DS builds compile the decompiled game source against FullDex's libntr kit and read game assets (maps, scripts, wild encounters, trainers, text) from the ROM at run time. Changes a hack makes inside the ROM's ARM9 binary or overlays do not reach the native build automatically, so the `--hack` path carries them into the unpacked source tree before code generation and compilation:

- **HeartGold and SoulSilver (`tools/native/hacks/hgss/hgss_hack.py`)**:
  - Skips the clean-ROM hash check while validating the header code (`IPKE` / `IPGE`).
  - Checks whether ARM9 and overlay code outside the Poke Mart spans and anti-piracy patches matches the clean game (`hgss_hack.py check <rom>`).
  - Extracts the Poke Mart item lists and badge-tiered shelf from ARM9 and patches `src/scrcmd_mart.c`, keeping `src/scrcmd_mart.c.fulldex-clean` so switching back to a clean ROM restores the original lists.
- **Platinum (`tools/native/hacks/plat/`)**:
  - Skips the clean-ROM hash check while validating the header code (`CPUE`).
  - Locates and ports modified compiled tables by matching clean values rather than hardcoded addresses: TM/HM moves (`res/items/data/tm*.json`), Poke Mart specialty lists (`include/data/mart_items.h`), Game Corner prizes (`src/scrcmd_game_corner_prize.c`), and Pokemon icon palette indices (`res/pokemon/*/data.json`).
  - Ports the `BattleSystem_TypeMatchup` row-count limit from overlay 16 into `src/battle/battle_lib.c` (`code_edits.py`).
  - Records `.fulldex-hack-plat` in the unpacked tree and hashes it plus the kit headers (`kit_inc_hash`) into the object directory key so clean and hack builds never share stale objects. See [`tools/native/hacks/plat/README.md`](../tools/native/hacks/plat/README.md) for the full byte diff against clean Platinum.
- **Shared 64-bit HGSS runtime fixes (`tools/native/hgss_fixes.py`)**:
  - Applied to both clean and hack HeartGold / SoulSilver native builds: grows `SND_WORK.heap_buf` by `0x80000` bytes so 64-bit `NNSSndHeapBlock` structs fit and music plays, rounds `MIi_CpuClearFast` up to whole 32-bit words so switch-in opponent HP bars reset, deletes `FieldMoveCutIn`'s `monSprite` before freeing resources to prevent a Fly use-after-free crash, sizes the five wireless manager buffers to the kit's native `WM_SYSTEM_BUF_SIZE` when larger than `0xF00`, and guards `LoadBgVramScr` / `LoadBgVramChar` against `NULL` pointers.

## Building for Android

Use the same Android kit, builder helper modules (`hgss_build.py` / `plat_build.py`), and Android NDK as a clean Android native build, and pass `--hack` with a separate `--work` folder. Both a stripped Windows-kit NDK (`sysroot/` + `rt/`) and a full Android NDK (`toolchains/llvm/prebuilt/*`) are supported.

### Sacred Gold / Storm Silver

```bash
python3 tools/android/native/hgss_build_android.py \
  --rom "/path/to/Pokemon SacredGold.nds" \
  --work /path/to/work-sg \
  --kit /path/to/android-kit \
  --ndk "$ANDROID_NDK" \
  --clang "$CLANG" \
  --lld "$LLD" \
  --out /path/to/out \
  --hack
```

### Renegade Platinum

```bash
python3 tools/android/native/plat_build_android.py \
  --rom "/path/to/Pokemon Renegade Platinum (v1.3.0).nds" \
  --work /path/to/work-rp \
  --kit /path/to/android-kit/plat \
  --ndk "$ANDROID_NDK" \
  --clang "$CLANG" \
  --lld "$LLD" \
  --out /path/to/out \
  --hack
```

Copy the output folder (`fulldex-native-heartgold/`, `fulldex-native-soulsilver/`, or `fulldex-native-platinum/`) beside the ROM in your Android ROMs directory.

## Checking a hack ROM and running tests

```bash
# Inspect an HGSS hack's code-diff status against the clean game
python3 tools/native/hacks/hgss/hgss_hack.py check "/path/to/Pokemon SacredGold.nds"

# Run the ROM-free unit tests for HGSS fixes, HGSS hack patching, Platinum code edits, and Android helpers
python3 -m unittest tests.test_native_hacks
```
