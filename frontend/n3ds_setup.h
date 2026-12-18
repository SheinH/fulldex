// Put On My Switch and Put On My Phone (Windows): the FullDex Builder inside FullDex. A 3DS game's
// menu offers them; a dialog (the launcher's dialog 21, its extras from Launcher::SetupShown) walks
// the player through it:
//   Switch: the Switch's SD card found in this PC (a drive with /switch, /atmosphere or /Nintendo on
//     it), or a folder instead; then the game's code and shaders made from the player's own dump and
//     the game's folder written to /switch/<omega-nx | pokemon-alpha-sapphire> with the dump,
//     titles/<title id> and any shaders the Switch saved as missing (data/dksh/missing) built in.
//   Phone: the Android game code (<title id>.so) made into 3ds\for-phone, to copy to the phone.
//   iPhone: the game's code for iPhone and iPad put into a copy of FullDex for iPhone (an .ipa from this PC's
//     Downloads folder) in 3ds\for-iphone, for the player to sideload over the FullDex they have.
// The tools (llvm-mingw's clang and lld, devkitPro's uam, libnx, deko3d, the Switch and Android
// libraries) are not in FullDex's download: the first time, the FullDex Builder's tools are
// downloaded once into 3ds\builder\tools (curl.exe and tar.exe, both part of Windows 10 and 11).
// FULLDEX_BUILDER_TOOLS names a tools folder to use instead (a builder unzipped by hand).
// The scripts are written by FullDex each time (3ds\builder\switch.bat, android.bat), so they always
// match it. Included by n3ds.h (Windows), inside namespace N3ds.
// HeartGold and SoulSilver (US) use it too: the decompiled game (Pokemon-PC's pokeheartgold-pc, downloaded at its
// pin and patched) on libntr, compiled with clang and linked with ld.lld (ds\builder\tools\hgss, kit in switch-kit\hgss).
// Platinum (US) the same way: cybervisi0n's pokeplatinum at its pin (ds\builder\tools\plat, kit in switch-kit\plat).
// Pokemon Black's and White's Put On My Switch (kind 4) uses the same dialog: the native Switch program (eidos,
// Project-Holon, on aletheia's decompiled code) built from the player's own ROM by the FullDex Native Builder
// (ds\builder\tools: Python, CMake, Ninja, wasm2c, eidos and the Switch kit), with the 3DS Builder's clang, lld
// and elf2nro, into /switch/fulldex-native-black (White: fulldex-native-white) where FullDex on the Switch finds it. The game's decompiled
// source and the compiler packs are downloaded by the build itself (ds\builder\work\cache keeps them).
#pragma once
#include <shellapi.h>
#include <cmath>
#include <functional>
#include <fstream>
#include "n3ds_texpacks.h" // (HD texture packs dropped on the dialog)
#include "n3ds_ios_files.h" // (Put On My iPhone's headers and runtime, shared with Linux)
#include "rom_txt.h"

inline const char* kBuilderToolsUrl = "https://github.com/mamesj/fulldex/releases/download/fulldex-builder-1.9.1/FullDex-Builder-1.9.1.zip";

// Put On This PC (kind 6; 5 is HD Texture Pack): the native DS programs for this PC, built from the player's ROM with the Windows kit
// (llvm-mingw, libntr built for Windows, SDL2 and SDL3, eidos's Windows host objects and the Windows builders),
// downloaded once over the Native Builder's tools (into ds\builder\tools: windows-kit, plat, hgss, win). PC_NATIVE
inline const char* kNativeWinKitUrl = "https://github.com/mamesj/fulldex/releases/download/fulldex-native-builder-1.9.3/FullDex-Native-WinKit-1.9.3.zip";   // (1.9.2: single-screen layouts, 60 fps, touch cursor card, clean Switch exit; a new address fetches it again)
inline const char* kNativeToolsUrl = "https://github.com/mamesj/fulldex/releases/download/fulldex-native-builder-1.9.3/FullDex-Native-Builder-1.9.3.zip";
// (switch_platform.cpp's natives: /switch/<it>/<it>.nro)
inline std::string NativeFolder(const std::string& code)
{
    // (one program per game, whatever the ROM's language: it reads its files from the ROM)
    const std::string c = code.substr(0, 3);
    return c == "BPE" ? "fulldex-native-emerald" : c == "IPK" ? "fulldex-native-heartgold" : c == "IPG" ? "fulldex-native-soulsilver" : c == "CPU" ? "fulldex-native-platinum" : c == "IRA" ? "fulldex-native-white" : "fulldex-native-black";
}
// (English Emerald (BPEE): pokeemerald-multiplatform with Emerald 3DS 0.4.0's 3D world, from the Emerald kit)
inline bool NativeIsEmerald(const std::string& code) { return !code.compare(0, 3, "BPE"); }
// (HeartGold / SoulSilver: the decompiled game (Pokemon-PC's pokeheartgold-pc, downloaded at its pin) on libntr,
// built by hgss\hgss_build.py; Black and White: eidos on aletheia, by eidos\fulldex\native_build.py)
inline bool NativeIsHgss(const std::string& code) { return !code.compare(0, 3, "IPK") || !code.compare(0, 3, "IPG"); }
// (Platinum: cybervisi0n's pokeplatinum on libntr, built by plat\plat_build.py)
inline bool NativeIsPlat(const std::string& code) { return !code.compare(0, 3, "CPU"); }

inline const char* kNativeSwitchBat =
    "@echo off\r\n"
    "rem Written by FullDex (Put On My Switch): the native Switch program of Pokemon Black or White, from the player's ROM.\r\n"
    "setlocal\r\n"
    "cd /d \"%FD_NTOOLS%\" || (echo error: tools & exit /b 1)\r\n"
    "if not exist \"%FD_TOOLS%\\bin\\clang.exe\" (echo error: tools & exit /b 1)\r\n"
    "set \"PATH=%FD_NTOOLS%\\cmake\\bin;%FD_NTOOLS%\\ninja;%PATH%\"\r\n"
    "if exist \"%FD_WORK%\\fulldex-black.nro\" del /q \"%FD_WORK%\\fulldex-black.nro\"\r\n"
    "\"python\\python.exe\" -u \"eidos\\fulldex\\native_build.py\" --rom \"%FD_GAME%\" --work \"%FD_WORK%\" --target switch ^\r\n"
    "  --switch-kit \"%FD_NTOOLS%\\switch-kit\" --wasm2c \"%FD_NTOOLS%\\wasm2c.exe\" --clang \"%FD_TOOLS%\\bin\\clang.exe\" ^\r\n"
    "  --lld \"%FD_TOOLS%\\bin\\ld.lld.exe\" --elf2nro \"%FD_TOOLS%\\switch\\elf2nro.exe\" --jobs %NUMBER_OF_PROCESSORS% --out \"%FD_WORK%\\fulldex-black.nro\"\r\n"
    "if errorlevel 1 exit /b 1\r\n"
    "if not exist \"%FD_WORK%\\fulldex-black.nro\" (echo error: build & exit /b 1)\r\n"
    "echo step: copy\r\n"
    "if not exist \"%FD_OUT%\" mkdir \"%FD_OUT%\"\r\n"
    "copy /y \"%FD_WORK%\\fulldex-black.nro\" \"%FD_OUT%\\%FD_NAME%.nro\" >nul || (echo error: copy & exit /b 1)\r\n"
    "if exist \"%FD_WORK%\\fulldex-black.roms.txt\" type \"%FD_WORK%\\fulldex-black.roms.txt\" >> \"%FD_OUT%\\roms.txt\"\r\n"
    "rem (the generated game code and its objects go; the downloads in work\\cache stay for next time)\r\n"
    "for %%d in (gen aletheia module host-switch switch) do if exist \"%FD_WORK%\\%%d\" rmdir /s /q \"%FD_WORK%\\%%d\"\r\n"
    "echo done\r\n";

inline const char* kNativeHgssSwitchBat =
    "@echo off\r\n"
    "rem Written by FullDex (Put On My Switch): the native Switch program of Pokemon HeartGold or SoulSilver, from the player's ROM.\r\n"
    "setlocal\r\n"
    "cd /d \"%FD_NTOOLS%\" || (echo error: tools & exit /b 1)\r\n"
    "if not exist \"%FD_TOOLS%\\bin\\clang.exe\" (echo error: tools & exit /b 1)\r\n"
    "if not exist \"hgss\\hgss_build.py\" (echo error: tools & exit /b 1)\r\n"
    "if exist \"%FD_WORK%\\%FD_NAME%.nro\" del /q \"%FD_WORK%\\%FD_NAME%.nro\"\r\n"
    "\"python\\python.exe\" -u -I \"hgss\\hgss_build.py\" --rom \"%FD_GAME%\" --work \"%FD_WORK%\" --kit \"%FD_NTOOLS%\\switch-kit\" ^\r\n"
    "  --clang \"%FD_TOOLS%\\bin\\clang.exe\" --lld \"%FD_TOOLS%\\bin\\ld.lld.exe\" --elf2nro \"%FD_TOOLS%\\switch\\elf2nro.exe\" ^\r\n"
    "  --jobs %NUMBER_OF_PROCESSORS% --out \"%FD_WORK%\\%FD_NAME%.nro\"\r\n"
    "if errorlevel 1 exit /b 1\r\n"
    "if not exist \"%FD_WORK%\\%FD_NAME%.nro\" (echo error: build & exit /b 1)\r\n"
    "echo step: copy\r\n"
    "if not exist \"%FD_OUT%\" mkdir \"%FD_OUT%\"\r\n"
    "copy /y \"%FD_WORK%\\%FD_NAME%.nro\" \"%FD_OUT%\\%FD_NAME%.nro\" >nul || (echo error: copy & exit /b 1)\r\n"
    "if exist \"%FD_WORK%\\%FD_NAME%.roms.txt\" type \"%FD_WORK%\\%FD_NAME%.roms.txt\" >> \"%FD_OUT%\\roms.txt\"\r\n"
    "rem (the laid-out game and its objects go; the downloaded source archive stays for next time)\r\n"
    "for %%d in (tree pokeheartgold-pc obj_heartgold obj_soulsilver out) do if exist \"%FD_WORK%\\%%d\" rmdir /s /q \"%FD_WORK%\\%%d\"\r\n"
    "echo done\r\n";

inline const char* kNativePlatSwitchBat =
    "@echo off\r\n"
    "rem Written by FullDex (Put On My Switch): the native Switch program of Pokemon Platinum, from the player's ROM.\r\n"
    "setlocal\r\n"
    "cd /d \"%FD_NTOOLS%\" || (echo error: tools & exit /b 1)\r\n"
    "if not exist \"%FD_TOOLS%\\bin\\clang.exe\" (echo error: tools & exit /b 1)\r\n"
    "if not exist \"plat\\plat_build.py\" (echo error: tools & exit /b 1)\r\n"
    "if exist \"%FD_WORK%\\%FD_NAME%.nro\" del /q \"%FD_WORK%\\%FD_NAME%.nro\"\r\n"
    "\"python\\python.exe\" -u -I \"plat\\plat_build.py\" --rom \"%FD_GAME%\" --work \"%FD_WORK%\" --kit \"%FD_NTOOLS%\\switch-kit\" ^\r\n"
    "  --clang \"%FD_TOOLS%\\bin\\clang.exe\" --lld \"%FD_TOOLS%\\bin\\ld.lld.exe\" --elf2nro \"%FD_TOOLS%\\switch\\elf2nro.exe\" ^\r\n"
    "  --jobs %NUMBER_OF_PROCESSORS% --out \"%FD_WORK%\\%FD_NAME%.nro\"\r\n"
    "if errorlevel 1 exit /b 1\r\n"
    "if not exist \"%FD_WORK%\\%FD_NAME%.nro\" (echo error: build & exit /b 1)\r\n"
    "echo step: copy\r\n"
    "if not exist \"%FD_OUT%\" mkdir \"%FD_OUT%\"\r\n"
    "copy /y \"%FD_WORK%\\%FD_NAME%.nro\" \"%FD_OUT%\\%FD_NAME%.nro\" >nul || (echo error: copy & exit /b 1)\r\n"
    "if exist \"%FD_WORK%\\%FD_NAME%.roms.txt\" type \"%FD_WORK%\\%FD_NAME%.roms.txt\" >> \"%FD_OUT%\\roms.txt\"\r\n"
    "rem (the unpacked game and its objects go; the downloaded source archives stay for next time)\r\n"
    "for %%d in (tree obj out) do if exist \"%FD_WORK%\\%%d\" rmdir /s /q \"%FD_WORK%\\%%d\"\r\n"
    "echo done\r\n";

// (Put On This PC: Platinum, HeartGold and SoulSilver by their Windows builders, Black and White by eidos for Windows;
// each program in its own folder in ds\native, where it keeps its settings)
inline const char* kNativePlatPcBat =
    "@echo off\r\n"
    "rem Written by FullDex (Put On This PC): the native Windows program of Pokemon Platinum, from the player's ROM.\r\n"
    "setlocal\r\n"
    "cd /d \"%FD_NTOOLS%\" || (echo error: tools & exit /b 1)\r\n"
    "if not exist \"plat\\plat_build_win.py\" (echo error: tools & exit /b 1)\r\n"
    "if exist \"%FD_OUT%\\%FD_NAME%.exe\" del /q \"%FD_OUT%\\%FD_NAME%.exe\"\r\n"
    "\"python\\python.exe\" -u -I \"plat\\plat_build_win.py\" --rom \"%FD_GAME%\" --work \"%FD_WORK%\" --kit \"%FD_NTOOLS%\\windows-kit\" ^\r\n"
    "  --jobs %NUMBER_OF_PROCESSORS% --out \"%FD_OUT%\\..\"\r\n"
    "if errorlevel 1 exit /b 1\r\n"
    "if not exist \"%FD_OUT%\\%FD_NAME%.exe\" (echo error: build & exit /b 1)\r\n"
    "echo step: copy\r\n"
    "rem (the unpacked game and its objects go; the downloaded source archives stay for next time)\r\n"
    "for %%d in (tree obj_win out-win) do if exist \"%FD_WORK%\\%%d\" rmdir /s /q \"%FD_WORK%\\%%d\"\r\n"
    "echo done\r\n";

inline const char* kNativeHgssPcBat =
    "@echo off\r\n"
    "rem Written by FullDex (Put On This PC): the native Windows program of Pokemon HeartGold or SoulSilver, from the player's ROM.\r\n"
    "setlocal\r\n"
    "cd /d \"%FD_NTOOLS%\" || (echo error: tools & exit /b 1)\r\n"
    "if not exist \"hgss\\hgss_build_win.py\" (echo error: tools & exit /b 1)\r\n"
    "if exist \"%FD_OUT%\\%FD_NAME%.exe\" del /q \"%FD_OUT%\\%FD_NAME%.exe\"\r\n"
    "\"python\\python.exe\" -u -I \"hgss\\hgss_build_win.py\" --rom \"%FD_GAME%\" --work \"%FD_WORK%\" --kit \"%FD_NTOOLS%\\windows-kit\" ^\r\n"
    "  --jobs %NUMBER_OF_PROCESSORS% --out \"%FD_OUT%\\..\"\r\n"
    "if errorlevel 1 exit /b 1\r\n"
    "if not exist \"%FD_OUT%\\%FD_NAME%.exe\" (echo error: build & exit /b 1)\r\n"
    "echo step: copy\r\n"
    "rem (the laid-out game and its objects go; the downloaded source archive stays for next time)\r\n"
    "for %%d in (tree pokeheartgold-pc obj_win_heartgold obj_win_soulsilver out-win) do if exist \"%FD_WORK%\\%%d\" rmdir /s /q \"%FD_WORK%\\%%d\"\r\n"
    "echo done\r\n";

// Emerald for a phone (kind 9, Put On My Phone): the same script with --phone, BPEE.so in ds\for-phone (the Android
// game code rebuilt from the player's ROM, with its 3D world appended), which FullDex on the phone finds beside the ROMs.
inline const char* kNativeEmeraldPhoneBat =
    "@echo off\r\n"
    "rem Written by FullDex (Put On My Phone): native Pokemon Emerald (widescreen and 3D) for Android phones, from the player's ROM.\r\n"
    "setlocal\r\n"
    "cd /d \"%FD_EKIT%\" || (echo error: tools & exit /b 1)\r\n"
    "if not exist \"emerald3ds\\emerald3ds-builder-cli.exe\" (echo error: tools & exit /b 1)\r\n"
    "if not exist \"emerald-android-arm64.fdr\" (echo error: tools & exit /b 1)\r\n"
    "if not exist \"%FD_OUT%\" mkdir \"%FD_OUT%\"\r\n"
    "if exist \"%FD_OUT%\\BPEE.so\" del /q \"%FD_OUT%\\BPEE.so\"\r\n"
    "set FD_HG_ARG=\r\n"
    "if defined FD_HGSS set FD_HG_ARG=--hgss \"%FD_HGSS%\"\r\n"
    "\"emerald3ds\\emerald3ds-builder-cli.exe\" --run-script \"%FD_EKIT%\\emerald_build.py\" --rom \"%FD_GAME%\" --out \"%FD_OUT%\" --phone %FD_HG_ARG%\r\n"
    "if errorlevel 1 exit /b 1\r\n"
    "if not exist \"%FD_OUT%\\BPEE.so\" (echo error: build & exit /b 1)\r\n"
    "echo done\r\n";

// Emerald for the Switch (kind 4, Put On My Switch): the same script with --switch, into /switch/fulldex-native-emerald
// on the SD card: the Switch program rebuilt from the player's ROM, with its 3D world and followers beside it.
inline const char* kNativeEmeraldSwitchBat =
    "@echo off\r\n"
    "rem Written by FullDex (Put On My Switch): native Pokemon Emerald (widescreen and 3D) for the Switch, from the player's ROM.\r\n"
    "setlocal\r\n"
    "cd /d \"%FD_EKIT%\" || (echo error: tools & exit /b 1)\r\n"
    "if not exist \"emerald3ds\\emerald3ds-builder-cli.exe\" (echo error: tools & exit /b 1)\r\n"
    "if not exist \"emerald-switch.fdr\" (echo error: tools & exit /b 1)\r\n"
    "if not exist \"%FD_OUT%\" mkdir \"%FD_OUT%\"\r\n"
    "if exist \"%FD_OUT%\\%FD_NAME%.nro\" del /q \"%FD_OUT%\\%FD_NAME%.nro\"\r\n"
    "set FD_HG_ARG=\r\n"
    "if defined FD_HGSS set FD_HG_ARG=--hgss \"%FD_HGSS%\"\r\n"
    "\"emerald3ds\\emerald3ds-builder-cli.exe\" --run-script \"%FD_EKIT%\\emerald_build.py\" --rom \"%FD_GAME%\" --out \"%FD_OUT%\" --name \"%FD_NAME%\" --switch %FD_HG_ARG%\r\n"
    "if errorlevel 1 exit /b 1\r\n"
    "if not exist \"%FD_OUT%\\%FD_NAME%.nro\" (echo error: build & exit /b 1)\r\n"
    "echo done\r\n";

// Emerald's (kind 6): the Emerald kit's build script, run by the Python of Emerald 3DS 0.4.0's builder in the kit.
inline const char* kNativeEmeraldPcBat =
    "@echo off\r\n"
    "rem Written by FullDex (Put On This PC): native Pokemon Emerald (widescreen and 3D), from the player's ROM.\r\n"
    "setlocal\r\n"
    "cd /d \"%FD_EKIT%\" || (echo error: tools & exit /b 1)\r\n"
    "if not exist \"emerald3ds\\emerald3ds-builder-cli.exe\" (echo error: tools & exit /b 1)\r\n"
    "if not exist \"%FD_OUT%\" mkdir \"%FD_OUT%\"\r\n"
    "if exist \"%FD_OUT%\\%FD_NAME%.exe\" del /q \"%FD_OUT%\\%FD_NAME%.exe\"\r\n"
    "set FD_HG_ARG=\r\n"
    "if defined FD_HGSS set FD_HG_ARG=--hgss \"%FD_HGSS%\"\r\n"
    "\"emerald3ds\\emerald3ds-builder-cli.exe\" --run-script \"%FD_EKIT%\\emerald_build.py\" --rom \"%FD_GAME%\" --out \"%FD_OUT%\" --name \"%FD_NAME%\" %FD_HG_ARG%\r\n"
    "if errorlevel 1 exit /b 1\r\n"
    "if not exist \"%FD_OUT%\\%FD_NAME%.exe\" (echo error: build & exit /b 1)\r\n"
    "echo done\r\n";

inline const char* kNativeBlackPcBat =
    "@echo off\r\n"
    "rem Written by FullDex (Put On This PC): the native Windows program of Pokemon Black or White, from the player's ROM.\r\n"
    "setlocal\r\n"
    "cd /d \"%FD_NTOOLS%\" || (echo error: tools & exit /b 1)\r\n"
    "if not exist \"windows-kit\\eidos\\fulldex\\native_build.py\" (echo error: tools & exit /b 1)\r\n"
    "set \"PATH=%FD_NTOOLS%\\cmake\\bin;%FD_NTOOLS%\\ninja;%PATH%\"\r\n"
    "if not exist \"%FD_OUT%\" mkdir \"%FD_OUT%\"\r\n"
    "if exist \"%FD_OUT%\\%FD_NAME%.exe\" del /q \"%FD_OUT%\\%FD_NAME%.exe\"\r\n"
    "\"python\\python.exe\" -u \"windows-kit\\eidos\\fulldex\\native_build.py\" --rom \"%FD_GAME%\" --work \"%FD_WORK%\" --target windows ^\r\n"
    "  --windows-kit \"%FD_NTOOLS%\\windows-kit\\black\" --wasm2c \"%FD_NTOOLS%\\wasm2c.exe\" --jobs %NUMBER_OF_PROCESSORS% ^\r\n"
    "  --out \"%FD_OUT%\\%FD_NAME%.exe\"\r\n"
    "if errorlevel 1 exit /b 1\r\n"
    "if not exist \"%FD_OUT%\\%FD_NAME%.exe\" (echo error: build & exit /b 1)\r\n"
    "echo step: copy\r\n"
    "rem (the generated game code and its objects go; the downloads in work\\cache stay for next time)\r\n"
    "for %%d in (gen aletheia module windows) do if exist \"%FD_WORK%\\%%d\" rmdir /s /q \"%FD_WORK%\\%%d\"\r\n"
    "echo done\r\n";

// Put On My iPhone for Black and White (kind 7): eidos's game code built on this PC from the player's ROM with the
// Windows kit's clang for Apple's arm64 (fulldex/ios-kit: no Apple SDK) as a bundle linked against FullDex for
// iPhone's own program (taken from the player's .ipa, which must have the native DS host: ds/VERSIONS.txt), then
// added to that .ipa as Frameworks/fulldex-native-<game>.framework (native_ios.h finds it there).
inline const char* kNativeBlackIosBat =
    "@echo off\r\n"
    "rem Written by FullDex (Put On My iPhone): Pokemon Black or White played natively on iPhone and iPad, its code built from the player's ROM, put into FullDex for iPhone.\r\n"
    "setlocal\r\n"
    "cd /d \"%FD_NTOOLS%\" || (echo error: tools & exit /b 1)\r\n"
    "if not exist \"windows-kit\\eidos\\fulldex\\native_build.py\" (echo error: tools & exit /b 1)\r\n"
    "if not exist \"windows-kit\\eidos\\fulldex\\ios-kit\\libSystem.tbd\" (echo error: tools & exit /b 1)\r\n"
    "set \"PATH=%FD_NTOOLS%\\cmake\\bin;%FD_NTOOLS%\\ninja;%PATH%\"\r\n"
    "if not exist \"%FD_OUT%\" mkdir \"%FD_OUT%\"\r\n"
    "if not exist \"%FD_WORK%\\ios\" mkdir \"%FD_WORK%\\ios\"\r\n"
    "rem (FullDex for iPhone's own program, from the .ipa: the game's code is linked against it)\r\n"
    "set \"FD_LOADER=%FD_WORK%\\ios\\fulldex-program\"\r\n"
    "set \"FD_IPA_STEP=loader\"\r\n"
    "powershell.exe -NoProfile -ExecutionPolicy Bypass -File \"%FD_IPA_PS1%\"\r\n"
    "if errorlevel 3 (echo error: noengine & exit /b 1)\r\n"
    "if errorlevel 2 (echo error: noipa & exit /b 1)\r\n"
    "if errorlevel 1 (echo error: ipa & exit /b 1)\r\n"
    "rem (lld links Apple's files when it is called ld64.lld: the builder makes that copy of it)\r\n"
    "set \"LM=%FD_NTOOLS%\\windows-kit\\llvm-mingw\\bin\"\r\n"
    "set \"LLD=%LM%\\lld.exe\"\r\n"
    "if not exist \"%LLD%\" set \"LLD=%LM%\\ld.lld.exe\"\r\n"
    "\"python\\python.exe\" -u \"windows-kit\\eidos\\fulldex\\native_build.py\" --rom \"%FD_GAME%\" --work \"%FD_WORK%\" --target ios ^\r\n"
    "  --sdl-prefix \"%FD_NTOOLS%\\windows-kit\\black\" --wasm2c \"%FD_NTOOLS%\\wasm2c.exe\" ^\r\n"
    "  --clang \"%LM%\\clang.exe\" --lld \"%LLD%\" --bundle-loader \"%FD_LOADER%\" --jobs %NUMBER_OF_PROCESSORS%\r\n"
    "if errorlevel 1 exit /b 1\r\n"
    "if not exist \"%FD_WORK%\\ios\\%FD_NAME%\" (echo error: build & exit /b 1)\r\n"
    "echo step: copy\r\n"
    "set \"FD_IPA_STEP=add\"\r\n"
    "powershell.exe -NoProfile -ExecutionPolicy Bypass -File \"%FD_IPA_PS1%\"\r\n"
    "if errorlevel 1 (echo error: ipa & exit /b 1)\r\n"
    "rem (the generated game code and its objects go; the downloads in work\\cache stay for next time)\r\n"
    "for %%d in (gen aletheia module ios) do if exist \"%FD_WORK%\\%%d\" rmdir /s /q \"%FD_WORK%\\%%d\"\r\n"
    "echo done\r\n";
// Put On My iPhone for Platinum, HeartGold and SoulSilver (kind 7): the whole game (libntr with it) built on this PC
// from the player's ROM and the game's public source, as Put On This PC does, with the Windows kit's clang for Apple's
// arm64 (fulldex/ios-kit: no Apple SDK) and the iPhone libntr kit (windows-kit/ios-ntr), as a bundle linked against
// FullDex for iPhone's own program, then added to the .ipa as Frameworks/fulldex-native-<game>.framework with the
// game's files beside it (native_ios.h calls its ntr_main).
inline const char* kNativeNtrIosBat =
    "@echo off\r\n"
    "rem Written by FullDex (Put On My iPhone): Pokemon Platinum, HeartGold or SoulSilver played natively on iPhone and iPad, built from the player's ROM, put into FullDex for iPhone.\r\n"
    "setlocal\r\n"
    "cd /d \"%FD_NTOOLS%\" || (echo error: tools & exit /b 1)\r\n"
    "set \"IK=%FD_NTOOLS%\\windows-kit\\ios-ntr\"\r\n"
    "if not exist \"%IK%\\builders\\plat\\plat_build_ios.py\" (echo error: tools & exit /b 1)\r\n"
    "if not exist \"windows-kit\\eidos\\fulldex\\ios-kit\\libc++.tbd\" (echo error: tools & exit /b 1)\r\n"
    "if not exist \"%FD_WORK%\\ios\" mkdir \"%FD_WORK%\\ios\"\r\n"
    "rem (FullDex for iPhone's own program, from the .ipa: the game is linked against it)\r\n"
    "set \"FD_LOADER=%FD_WORK%\\ios\\fulldex-program\"\r\n"
    "set \"FD_IPA_STEP=loader\"\r\n"
    "powershell.exe -NoProfile -ExecutionPolicy Bypass -File \"%FD_IPA_PS1%\"\r\n"
    "if errorlevel 3 (echo error: noengine & exit /b 1)\r\n"
    "if errorlevel 2 (echo error: noipa & exit /b 1)\r\n"
    "if errorlevel 1 (echo error: ipa & exit /b 1)\r\n"
    "set \"LM=%FD_NTOOLS%\\windows-kit\\llvm-mingw\\bin\"\r\n"
    "set \"LLD=%LM%\\lld.exe\"\r\n"
    "if not exist \"%LLD%\" set \"LLD=%LM%\\ld.lld.exe\"\r\n"
    "rem (the builders' shared parts, as Put On This PC's: the ROM check, the game's source and its headers)\r\n"
    "set \"PYTHONPATH=%FD_NTOOLS%\\plat;%FD_NTOOLS%\\hgss\"\r\n"
    "set \"IOSK=%FD_NTOOLS%\\windows-kit\\eidos\\fulldex\\ios-kit\"\r\n"
    "if exist \"%FD_WORK%\\ios\\ntr\" rmdir /s /q \"%FD_WORK%\\ios\\ntr\"\r\n"
    "if \"%FD_NAME%\"==\"fulldex-native-platinum\" (\r\n"
    "  \"python\\python.exe\" -u \"%IK%\\builders\\plat\\plat_build_ios.py\" --rom \"%FD_GAME%\" --work \"%FD_WORK%\" --kit \"%IK%\\kit\\plat\" ^\r\n"
    "    --ios-kit \"%IOSK%\" --clang \"%LM%\\clang.exe\" --lld \"%LLD%\" --loader \"%FD_LOADER%\" --jobs %NUMBER_OF_PROCESSORS% --out \"%FD_WORK%\\ios\\ntr\"\r\n"
    ") else (\r\n"
    "  \"python\\python.exe\" -u \"%IK%\\builders\\hgss\\hgss_build_ios.py\" --rom \"%FD_GAME%\" --work \"%FD_WORK%\" --kit \"%IK%\\kit\" ^\r\n"
    "    --ios-kit \"%IOSK%\" --clang \"%LM%\\clang.exe\" --lld \"%LLD%\" --loader \"%FD_LOADER%\" --jobs %NUMBER_OF_PROCESSORS% --out \"%FD_WORK%\\ios\\ntr\"\r\n"
    ")\r\n"
    "if errorlevel 1 exit /b 1\r\n"
    "set \"G=%FD_WORK%\\ios\\ntr\\%FD_NAME%\"\r\n"
    "if not exist \"%G%\\%FD_NAME%\" (echo error: build & exit /b 1)\r\n"
    "echo step: copy\r\n"
    "rem (as ipa.ps1 takes Black and White's: the bundle, its roms.txt, and the game's files in extra)\r\n"
    "copy /y \"%G%\\%FD_NAME%\" \"%FD_WORK%\\ios\\%FD_NAME%\" >nul || (echo error: copy & exit /b 1)\r\n"
    "copy /y \"%G%\\roms.txt\" \"%FD_WORK%\\ios\\%FD_NAME%.roms.txt\" >nul || (echo error: copy & exit /b 1)\r\n"
    "if exist \"%FD_WORK%\\ios\\extra\" rmdir /s /q \"%FD_WORK%\\ios\\extra\"\r\n"
    "mkdir \"%FD_WORK%\\ios\\extra\"\r\n"
    "for %%f in (header.bin language.csv firmware.bin) do if exist \"%G%\\%%f\" copy /y \"%G%\\%%f\" \"%FD_WORK%\\ios\\extra\\%%f\" >nul\r\n"
    "set \"FD_IPA_STEP=add\"\r\n"
    "powershell.exe -NoProfile -ExecutionPolicy Bypass -File \"%FD_IPA_PS1%\"\r\n"
    "if errorlevel 1 (echo error: ipa & exit /b 1)\r\n"
    "rem (the laid-out game and its objects go; the downloaded source archives stay for next time)\r\n"
    "for %%d in (tree pokeheartgold-pc obj_ios obj_ios_heartgold obj_ios_soulsilver out-ios ios) do if exist \"%FD_WORK%\\%%d\" rmdir /s /q \"%FD_WORK%\\%%d\"\r\n"
    "echo done\r\n";
// Put On My Phone for Platinum, HeartGold and SoulSilver (kind 8): the whole game (libntr with it) built on this PC from
// the player's ROM and the game's public source, as Put On This PC does, with the Windows kit's clang for Android's
// arm64 and its android-ntr (the NDK's headers and libraries, the Android libntr kit), as a library that uses FullDex
// for Android's own SDL2, in a folder fulldex-native-<game> the player copies beside the ROM on their phone.
inline const char* kNativeNtrAndroidBat =
    "@echo off\r\n"
    "rem Written by FullDex (Put On My Phone): Pokemon Platinum, HeartGold or SoulSilver played natively on Android, built from the player's ROM.\r\n"
    "setlocal\r\n"
    "cd /d \"%FD_NTOOLS%\" || (echo error: tools & exit /b 1)\r\n"
    "set \"AK=%FD_NTOOLS%\\windows-kit\\android-ntr\"\r\n"
    "if not exist \"%AK%\\builders\\plat\\plat_build_android.py\" (echo error: tools & exit /b 1)\r\n"
    "if not exist \"%AK%\\ndk\\sysroot\\usr\\include\\stdio.h\" (echo error: tools & exit /b 1)\r\n"
    "set \"LM=%FD_NTOOLS%\\windows-kit\\llvm-mingw\\bin\"\r\n"
    "set \"LLD=%LM%\\ld.lld.exe\"\r\n"
    "if not exist \"%LLD%\" set \"LLD=%LM%\\lld.exe\"\r\n"
    "rem (the builders' shared parts, as Put On This PC's: the ROM check, the game's source and its headers)\r\n"
    "set \"PYTHONPATH=%FD_NTOOLS%\\plat;%FD_NTOOLS%\\hgss\"\r\n"
    "if not exist \"%FD_OUT%\" mkdir \"%FD_OUT%\"\r\n"
    "if exist \"%FD_OUT%\\%FD_NAME%\" rmdir /s /q \"%FD_OUT%\\%FD_NAME%\"\r\n"
    "if \"%FD_NAME%\"==\"fulldex-native-platinum\" (\r\n"
    "  \"python\\python.exe\" -u \"%AK%\\builders\\plat\\plat_build_android.py\" --rom \"%FD_GAME%\" --work \"%FD_WORK%\" --kit \"%AK%\\kit\\plat\" ^\r\n"
    "    --ndk \"%AK%\\ndk\" --clang \"%LM%\\clang.exe\" --lld \"%LLD%\" --jobs %NUMBER_OF_PROCESSORS% --out \"%FD_OUT%\"\r\n"
    ") else (\r\n"
    "  \"python\\python.exe\" -u \"%AK%\\builders\\hgss\\hgss_build_android.py\" --rom \"%FD_GAME%\" --work \"%FD_WORK%\" --kit \"%AK%\\kit\" ^\r\n"
    "    --ndk \"%AK%\\ndk\" --clang \"%LM%\\clang.exe\" --lld \"%LLD%\" --jobs %NUMBER_OF_PROCESSORS% --out \"%FD_OUT%\"\r\n"
    ")\r\n"
    "if errorlevel 1 exit /b 1\r\n"
    "if not exist \"%FD_OUT%\\%FD_NAME%\\%FD_NAME%.so\" (echo error: build & exit /b 1)\r\n"
    "echo step: copy\r\n"
    "rem (the laid-out game and its objects go; the downloaded source archives stay for next time)\r\n"
    "for %%d in (tree pokeheartgold-pc obj_android obj_android_heartgold obj_android_soulsilver out-android) do if exist \"%FD_WORK%\\%%d\" rmdir /s /q \"%FD_WORK%\\%%d\"\r\n"
    "echo done\r\n";
// Put On My Phone for Black and White (kind 8): eidos's game code built on this PC from the player's ROM with the
// Windows kit's clang for Android's arm64 (android-ntr's cut-down NDK) as a library that names FullDex for Android's
// own libmain.so (eidos's host is in it), in the folder fulldex-native-<game> the player copies beside the ROM.
inline const char* kNativeBlackAndroidBat =
    "@echo off\r\n"
    "rem Written by FullDex (Put On My Phone): Pokemon Black or White played natively on Android, its code built from the player's ROM.\r\n"
    "setlocal\r\n"
    "cd /d \"%FD_NTOOLS%\" || (echo error: tools & exit /b 1)\r\n"
    "if not exist \"windows-kit\\eidos\\fulldex\\native_build.py\" (echo error: tools & exit /b 1)\r\n"
    "set \"NDK=%FD_NTOOLS%\\windows-kit\\android-ntr\\ndk\"\r\n"
    "if not exist \"%NDK%\\sysroot\\usr\\lib\\aarch64-linux-android\\24\\crtbegin_so.o\" (echo error: tools & exit /b 1)\r\n"
    "set \"PATH=%FD_NTOOLS%\\cmake\\bin;%FD_NTOOLS%\\ninja;%PATH%\"\r\n"
    "set \"LM=%FD_NTOOLS%\\windows-kit\\llvm-mingw\\bin\"\r\n"
    "set \"LLD=%LM%\\ld.lld.exe\"\r\n"
    "if not exist \"%LLD%\" set \"LLD=%LM%\\lld.exe\"\r\n"
    "if exist \"%FD_OUT%\\%FD_NAME%\" rmdir /s /q \"%FD_OUT%\\%FD_NAME%\"\r\n"
    "mkdir \"%FD_OUT%\\%FD_NAME%\"\r\n"
    "\"python\\python.exe\" -u \"windows-kit\\eidos\\fulldex\\native_build.py\" --rom \"%FD_GAME%\" --work \"%FD_WORK%\" --target android ^\r\n"
    "  --sdl-prefix \"%FD_NTOOLS%\\windows-kit\\black\" --wasm2c \"%FD_NTOOLS%\\wasm2c.exe\" --ndk \"%NDK%\" ^\r\n"
    "  --clang \"%LM%\\clang.exe\" --lld \"%LLD%\" --jobs %NUMBER_OF_PROCESSORS% --out \"%FD_OUT%\\%FD_NAME%\\%FD_NAME%.so\"\r\n"
    "if errorlevel 1 exit /b 1\r\n"
    "if not exist \"%FD_OUT%\\%FD_NAME%\\%FD_NAME%.so\" (echo error: build & exit /b 1)\r\n"
    "echo step: copy\r\n"
    "rem (the ROM's code fingerprint, as FullDex for Android reads it: roms.txt)\r\n"
    "move /y \"%FD_OUT%\\%FD_NAME%\\%FD_NAME%.roms.txt\" \"%FD_OUT%\\%FD_NAME%\\roms.txt\" >nul || (echo error: copy & exit /b 1)\r\n"
    "rem (the generated game code and its objects go; the downloads in work\\cache stay for next time)\r\n"
    "for %%d in (gen aletheia module android) do if exist \"%FD_WORK%\\%%d\" rmdir /s /q \"%FD_WORK%\\%%d\"\r\n"
    "echo done\r\n";
// (ipa.ps1's second half for kind 7: FD_IPA_STEP loader, the program out of the best .ipa; add, the framework in)
inline const char* kNativeIosIpaTail =
    "$name = $env:FD_NAME\r\n"
    "$keep = Join-Path $env:FD_WORK 'ios\\ipa.txt'\r\n"
    "if ($env:FD_IPA_STEP -eq 'loader') {\r\n"
    "  # The copy of FullDex for iPhone to build against and add to: one whose program plays DS games natively\r\n"
    "  # (its ds/VERSIONS.txt), best first; its program taken out for the build.\r\n"
    "  $found = $null; $any = $false\r\n"
    "  foreach ($c in ($env:FD_IPAS -split '\\|')) {\r\n"
    "    if (-not $c -or -not (Test-Path -LiteralPath $c)) { continue }\r\n"
    "    $any = $true\r\n"
    "    try { $z = [System.IO.Compression.ZipFile]::OpenRead($c) } catch { continue }\r\n"
    "    try {\r\n"
    "      if (@($z.Entries | Where-Object { $_.FullName -match '^Payload/[^/]+\\.app/ds/VERSIONS\\.txt$' }).Count -gt 0) {\r\n"
    "        $app = [FullDexIpa]::AppDir($c)\r\n"
    "        $exe = $z.GetEntry(\"${app}pokemon-ds-wide\")\r\n"
    "        if ($exe) { [System.IO.Compression.ZipFileExtensions]::ExtractToFile($exe, $env:FD_LOADER, $true); $found = $c }\r\n"
    "      }\r\n"
    "    } finally { $z.Dispose() }\r\n"
    "    if ($found) { break }\r\n"
    "  }\r\n"
    "  if (-not $found) { if ($any) { exit 3 } else { exit 2 } }\r\n"
    "  [System.IO.File]::WriteAllText($keep, $found)\r\n"
    "  Write-Output \"ipa: $found\"\r\n"
    "  exit 0\r\n"
    "}\r\n"
    "$found = [System.IO.File]::ReadAllText($keep).Trim()\r\n"
    "$lib = Join-Path $env:FD_WORK \"ios\\$name\"\r\n"
    "$roms = Join-Path $env:FD_WORK \"ios\\$name.roms.txt\"\r\n"
    "$plist = Join-Path $env:FD_WORK 'ios\\Info.plist'\r\n"
    "[System.IO.File]::WriteAllText($plist, @\"\r\n"
    "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\r\n"
    "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\r\n"
    "<plist version=\"1.0\"><dict>\r\n"
    "<key>CFBundleDevelopmentRegion</key><string>en</string>\r\n"
    "<key>CFBundleExecutable</key><string>$name</string>\r\n"
    "<key>CFBundleIdentifier</key><string>io.github.mamesj.pokemonds.$name</string>\r\n"
    "<key>CFBundleInfoDictionaryVersion</key><string>6.0</string>\r\n"
    "<key>CFBundleName</key><string>$name</string>\r\n"
    "<key>CFBundlePackageType</key><string>FMWK</string>\r\n"
    "<key>CFBundleShortVersionString</key><string>1.0</string>\r\n"
    "<key>CFBundleVersion</key><string>1</string>\r\n"
    "<key>CFBundleSupportedPlatforms</key><array><string>iPhoneOS</string></array>\r\n"
    "<key>MinimumOSVersion</key><string>14.0</string>\r\n"
    "</dict></plist>\r\n"
    "\"@)\r\n"
    "$out = $env:FD_IPA_OUT\r\n"
    "$tmp = \"$out.new\"\r\n"
    "try {\r\n"
    "  $app = [FullDexIpa]::AppDir($found)\r\n"
    "  $dir = \"${app}Frameworks/$name.framework/\"\r\n"
    "  $names = @(\"$dir$name\", \"${dir}Info.plist\", \"${dir}roms.txt\"); $files = @($lib, $plist, $roms); $modes = @(0x81ED, 0x81A4, 0x81A4)\r\n"
    "  # (Platinum, HeartGold, SoulSilver: the game's files beside it, from ios\\extra)\r\n"
    "  $extra = Join-Path $env:FD_WORK 'ios\\extra'\r\n"
    "  if (Test-Path -LiteralPath $extra) { foreach ($f in Get-ChildItem -LiteralPath $extra -File) { $names += \"$dir$($f.Name)\"; $files += $f.FullName; $modes += 0x81A4 } }\r\n"
    "  [FullDexIpa]::Add($found, $tmp, $dir, [string[]]$names, [string[]]$files, [int[]]$modes)\r\n"
    "  Move-Item -LiteralPath $tmp -Destination $out -Force\r\n"
    "} catch {\r\n"
    "  Write-Output \"error: $_\"\r\n"
    "  if (Test-Path -LiteralPath $tmp) { Remove-Item -LiteralPath $tmp -Force }\r\n"
    "  exit 1\r\n"
    "}\r\n"
    "exit 0\r\n";

inline const char* kSwitchBat =
    "@echo off\r\n"
    "rem Written by FullDex (Put On My Switch): the game's code, its shaders and its folder for the Switch.\r\n"
    "setlocal\r\n"
    "cd /d \"%FD_TOOLS%\" || (echo error: tools & exit /b 1)\r\n"
    "set \"OV=\"\r\n"
    "if exist \"overrides\\%FD_ID%\" set OV=--overrides \"overrides\\%FD_ID%\"\r\n"
    "set \"CC=%FD_TOOLS%\\bin\\clang.exe\"\r\n"
    "set \"AR=%FD_TOOLS%\\bin\\llvm-ar.exe\"\r\n"
    "set \"RECOMP_OPT=-O2\"\r\n"
    "set \"RECOMP_CFLAGS=--target=aarch64-none-elf -march=armv8-a+crc+crypto -mcpu=cortex-a57 -fPIE -ffreestanding -isystem switch/include\"\r\n"
    "if exist \"work-switch\" rmdir /s /q \"work-switch\"\r\n"
    "echo step: build\r\n"
    "\"3dsrecomp.exe\" port \"%FD_GAME%\" \"work-switch\" %OV%\r\n"
    "if not exist \"work-switch\\code\\librecomp.a\" (echo error: build & exit /b 1)\r\n"
    "echo step: link\r\n"
    "set \"K=switch\"\r\n"
    "\"bin\\ld.lld.exe\" -T %K%\\switch.ld -pie --no-dynamic-linker --gc-sections -z text -z now -z nodynamic-undefined-weak -z pack-relative-relocs --build-id=sha1 ^\r\n"
    "  -o work-switch\\omega-nx.elf %K%\\obj\\crti.o %K%\\obj\\crtbegin.o -u main %K%\\obj\\main.o %K%\\obj\\audio.o %K%\\obj\\shims.o %K%\\obj\\crash.o %K%\\obj\\trace_exit.o %K%\\obj\\tls.o %K%\\obj\\dkgl.o ^\r\n"
    "  --wrap=exit --wrap=_exit --wrap=abort --wrap=pthread_create --wrap=pthread_join %K%\\obj\\id-%FD_ID%.o ^\r\n"
    "  --whole-archive work-switch\\code\\librecomp.a --no-whole-archive %K%\\lib\\libomeganx.a %K%\\lib\\libdeko3d.a %K%\\lib\\libstdc++.a %K%\\lib\\libnx.a %K%\\lib\\libm.a ^\r\n"
    "  --start-group %K%\\lib\\libgcc.a %K%\\lib\\libc.a %K%\\lib\\libsysbase.a --end-group %K%\\obj\\crtend.o %K%\\obj\\crtn.o\r\n"
    "if errorlevel 1 (echo error: link & exit /b 1)\r\n"
    "\"%K%\\elf2nro.exe\" work-switch\\omega-nx.elf \"work-switch\\game.nro\" --icon=%K%\\%FD_ID%.jpg --nacp=%K%\\%FD_ID%.nacp >nul\r\n"
    "if not exist \"work-switch\\game.nro\" (echo error: nro & exit /b 1)\r\n"
    "echo step: shaders\r\n"
    "if exist \"game\\data\" rmdir /s /q \"game\\data\"\r\n"
    "mkdir \"game\\data\"\r\n"
    "rem (game\\rom.txt, the dump's path, is written by FullDex before this runs: echo would write it in the console's code page)\r\n"
    "set \"OMEGA_WIN_COLLECT=6000\"\r\n"
    "\"game\\Pokemon ORAS.exe\" >nul 2>nul\r\n"
    "set \"OMEGA_WIN_COLLECT=\"\r\n"
    "mkdir \"work-switch\\shaders\\shaders.txt.vertex\"\r\n"
    "copy /y \"game\\data\\shaders.txt.vertex\\*.vert\" \"work-switch\\shaders\\shaders.txt.vertex\\\" >nul 2>nul\r\n"
    "\"game\\Pokemon ORAS.exe\" --switch-shader-sources \"%FD_GAME%\" \"%FD_TOOLS%\\work-switch\\shaders\" | findstr /b \"error sources\"\r\n"
    "mkdir \"work-switch\\dksh\"\r\n"
    "for %%f in (work-switch\\shaders\\glsl\\*.vert.glsl) do \"switch\\uam.exe\" -s vert -o \"work-switch\\dksh\\%%~nf.dksh\" \"%%f\" >nul 2>nul\r\n"
    "for %%f in (work-switch\\shaders\\glsl\\*.frag.glsl) do \"switch\\uam.exe\" -s frag -o \"work-switch\\dksh\\%%~nf.dksh\" \"%%f\" >nul 2>nul\r\n"
    "for %%f in (work-switch\\shaders\\glsl\\*.comp.glsl) do \"switch\\uam.exe\" -s comp -o \"work-switch\\dksh\\%%~nf.dksh\" \"%%f\" >nul 2>nul\r\n"
    "if not \"%FD_MISSING%\"==\"\" if exist \"%FD_MISSING%\\*.glsl\" (\r\n"
    "  for %%f in (\"%FD_MISSING%\\*.vert.glsl\") do \"switch\\uam.exe\" -s vert -o \"work-switch\\dksh\\%%~nf.dksh\" \"%%~ff\" >nul 2>nul\r\n"
    "  for %%f in (\"%FD_MISSING%\\*.frag.glsl\") do \"switch\\uam.exe\" -s frag -o \"work-switch\\dksh\\%%~nf.dksh\" \"%%~ff\" >nul 2>nul\r\n"
    "  for %%f in (\"%FD_MISSING%\\*.comp.glsl\") do \"switch\\uam.exe\" -s comp -o \"work-switch\\dksh\\%%~nf.dksh\" \"%%~ff\" >nul 2>nul\r\n"
    ")\r\n"
    "echo step: copy\r\n"
    "if not exist \"%FD_OUT%\\data\\dksh\" mkdir \"%FD_OUT%\\data\\dksh\"\r\n"
    "\"game\\Pokemon ORAS.exe\" --pack-dksh \"%FD_TOOLS%\\work-switch\\dksh\" \"%FD_OUT%\\data\\dksh\\shaders.pack\" | findstr /b \"packed error\"\r\n"
    "copy /y \"work-switch\\game.nro\" \"%FD_OUT%\\%FD_NAME%.nro\" >nul || (echo error: copy & exit /b 1)\r\n"
    "xcopy /e /i /y /q \"%FD_TITLES%\" \"%FD_OUT%\\titles\\%FD_ID%\" >nul\r\n"
    "if \"%FD_COPY_DUMP%\"==\"1\" (copy /y \"%FD_GAME%\" \"%FD_OUT%\\game.3ds\" >nul || (echo error: copy & exit /b 1))\r\n"
    "rmdir /s /q \"work-switch\"\r\n"
    "echo done\r\n";

inline const char* kAndroidBat =
    "@echo off\r\n"
    "rem Written by FullDex (Put On My Phone): the game's code for Android phones.\r\n"
    "setlocal\r\n"
    "cd /d \"%FD_TOOLS%\" || (echo error: tools & exit /b 1)\r\n"
    "set \"OV=\"\r\n"
    "if exist \"overrides\\%FD_ID%\" set OV=--overrides \"overrides\\%FD_ID%\"\r\n"
    "set \"CC=%FD_TOOLS%\\bin\\clang.exe\"\r\n"
    "set \"RECOMP_CFLAGS=--target=aarch64-linux-android30 -isystem android/include/aarch64-linux-android -isystem android/include\"\r\n"
    "set \"RECOMP_OPT=-O2\"\r\n"
    "set \"RECOMP_LDFLAGS=--target=aarch64-linux-android30 -fuse-ld=lld -nostdlib -Wl,-z,max-page-size=16384 -s\"\r\n"
    "if exist \"work-android\" rmdir /s /q \"work-android\"\r\n"
    "echo step: build\r\n"
    "\"3dsrecomp.exe\" build \"%FD_GAME%\" \"work-android\" %OV%\r\n"
    "if errorlevel 1 (echo error: build & exit /b 1)\r\n"
    "echo step: copy\r\n"
    "if not exist \"%FD_OUT%\" mkdir \"%FD_OUT%\"\r\n"
    "set \"MADE=\"\r\n"
    "for %%f in (work-android\\*.so work-android\\*.dll) do (copy /y \"%%f\" \"%FD_OUT%\\%FD_ID%.so\" >nul && set \"MADE=1\")\r\n"
    "if not defined MADE (echo error: build & exit /b 1)\r\n"
    "rmdir /s /q \"work-android\"\r\n"
    "echo done\r\n";


// Put On My iPhone: the game's code for iPhone and iPad, built with the same clang and lld for Apple's arm64 (no
// Apple SDK: these two headers and ios_rt.c are all the code needs), then put into a copy of FullDex for iPhone
// (an .ipa the player downloaded) as Frameworks/omega_<title id>.framework, which the sideloading tool signs with
// the rest. FullDex for iPhone's 3DS engine finds it there and runs the game's code instead of interpreting it.
inline const char* kIosBat =
    "@echo off\r\n"
    "rem Written by FullDex (Put On My iPhone): the game's code for iPhone and iPad, put into FullDex for iPhone.\r\n"
    "setlocal\r\n"
    "cd /d \"%FD_TOOLS%\" || (echo error: tools & exit /b 1)\r\n"
    "set \"OV=\"\r\n"
    "if exist \"overrides\\%FD_ID%\" set OV=--overrides \"overrides\\%FD_ID%\"\r\n"
    "rem (lld links Apple's files when it is called ld64.lld)\r\n"
    "if not exist \"bin\\ld64.lld.exe\" copy /y \"bin\\ld.lld.exe\" \"bin\\ld64.lld.exe\" >nul\r\n"
    "set \"CC=%FD_TOOLS%\\bin\\clang.exe\"\r\n"
    "set \"RECOMP_CFLAGS=--target=arm64-apple-ios14.0 -fPIC -ffreestanding -isystem ios/include\"\r\n"
    "set \"RECOMP_OPT=-O2\"\r\n"
    "set \"RECOMP_LDFLAGS=--target=arm64-apple-ios14.0 -fuse-ld=lld -nostdlib -Wl,-install_name,@rpath/omega_%FD_ID%.framework/omega_%FD_ID% ios\\ios_rt.o\"\r\n"
    "if exist \"work-ios\" rmdir /s /q \"work-ios\"\r\n"
    "echo step: build\r\n"
    "\"bin\\clang.exe\" --target=arm64-apple-ios14.0 -O2 -fPIC -ffreestanding -fno-builtin -isystem ios/include -c ios\\ios_rt.c -o ios\\ios_rt.o || (echo error: build & exit /b 1)\r\n"
    "\"3dsrecomp.exe\" build \"%FD_GAME%\" \"work-ios\" %OV%\r\n"
    "if errorlevel 1 (echo error: build & exit /b 1)\r\n"
    "set \"MADE=\"\r\n"
    "for %%f in (work-ios\\*.dll work-ios\\*.dylib work-ios\\*.so) do (copy /y \"%%f\" \"ios\\omega_%FD_ID%\" >nul && set \"MADE=1\")\r\n"
    "if not defined MADE (echo error: build & exit /b 1)\r\n"
    "echo step: copy\r\n"
    "if not exist \"%FD_OUT%\" mkdir \"%FD_OUT%\"\r\n"
    "powershell.exe -NoProfile -ExecutionPolicy Bypass -File \"ios\\ipa.ps1\"\r\n"
    "if errorlevel 3 (echo error: noengine & exit /b 1)\r\n"
    "if errorlevel 2 (echo error: noipa & exit /b 1)\r\n"
    "if errorlevel 1 (echo error: ipa & exit /b 1)\r\n"
    "rmdir /s /q \"work-ios\"\r\n"
    "echo done\r\n";
inline const char* kIosIpaPs1 =
    "# Written by FullDex (Put On My iPhone): the game's code put into a copy of FullDex for iPhone (an .ipa).\r\n"
    "# The .ipa's own files are copied byte for byte (their Unix permissions kept: the app's program must stay\r\n"
    "# executable) and the framework is added after them, so nothing else in it changes.\r\n"
    "$ErrorActionPreference = 'Stop'\r\n"
    "Add-Type -AssemblyName System.IO.Compression\r\n"
    "Add-Type -AssemblyName System.IO.Compression.FileSystem\r\n"
    "Add-Type -ReferencedAssemblies System.IO.Compression, System.IO.Compression.FileSystem -TypeDefinition @'\r\n"
    "using System; using System.IO; using System.IO.Compression; using System.Text; using System.Collections.Generic;\r\n"
    "public static class FullDexIpa {\r\n"
    "  static uint[] T = Table();\r\n"
    "  static uint[] Table() { var t = new uint[256]; for (uint i = 0; i < 256; i++) { uint c = i; for (int k = 0; k < 8; k++) c = (c & 1) != 0 ? 0xEDB88320u ^ (c >> 1) : c >> 1; t[i] = c; } return t; }\r\n"
    "  static uint Crc(byte[] b) { uint c = 0xFFFFFFFFu; foreach (byte x in b) c = T[(c ^ x) & 0xFF] ^ (c >> 8); return ~c; }\r\n"
    "  static void U16(Stream s, int v) { s.WriteByte((byte)v); s.WriteByte((byte)(v >> 8)); }\r\n"
    "  static void U32(Stream s, uint v) { U16(s, (int)(v & 0xFFFF)); U16(s, (int)(v >> 16)); }\r\n"
    "  static int R16(byte[] b, long o) { return b[o] | (b[o + 1] << 8); }\r\n"
    "  static uint R32(byte[] b, long o) { return (uint)(R16(b, o) | (R16(b, o + 2) << 16)); }\r\n"
    "  // Returns the app's folder in the archive (Payload/X.app/), or throws.\r\n"
    "  public static string AppDir(string ipa) {\r\n"
    "    using (var z = ZipFile.OpenRead(ipa)) foreach (var e in z.Entries) if (System.Text.RegularExpressions.Regex.IsMatch(e.FullName, \"^Payload/[^/]+\\\\.app/Info\\\\.plist$\")) return e.FullName.Substring(0, e.FullName.Length - 10);\r\n"
    "    throw new Exception(\"no app in \" + ipa);\r\n"
    "  }\r\n"
    "  // src's entries copied as they are (those under drop left out) and files added: names, contents, Unix modes.\r\n"
    "  public static void Add(string src, string dst, string drop, string[] names, string[] paths, int[] modes) {\r\n"
    "    byte[] a = File.ReadAllBytes(src);\r\n"
    "    long e = -1;\r\n"
    "    for (long i = a.Length - 22; i >= 0 && i >= a.Length - 65557; i--) if (R32(a, i) == 0x06054b50) { e = i; break; }\r\n"
    "    if (e < 0) throw new Exception(\"not a zip\");\r\n"
    "    uint cdSize = R32(a, e + 12), cdOff = R32(a, e + 16);\r\n"
    "    if (cdOff == 0xFFFFFFFFu) throw new Exception(\"zip64 is not handled\");\r\n"
    "    var keep = new List<byte[]>();\r\n"
    "    for (long o = cdOff; o < cdOff + cdSize; ) {\r\n"
    "      if (R32(a, o) != 0x02014b50) throw new Exception(\"bad central directory\");\r\n"
    "      int n = R16(a, o + 28), x = R16(a, o + 30), c = R16(a, o + 32);\r\n"
    "      long len = 46 + n + x + c;\r\n"
    "      string name = Encoding.UTF8.GetString(a, (int)(o + 46), n);\r\n"
    "      if (!name.StartsWith(drop)) { var r = new byte[len]; Array.Copy(a, o, r, 0, len); keep.Add(r); }\r\n"
    "      o += len;\r\n"
    "    }\r\n"
    "    int time = (DateTime.Now.Hour << 11) | (DateTime.Now.Minute << 5) | (DateTime.Now.Second / 2);\r\n"
    "    int date = ((DateTime.Now.Year - 1980) << 9) | (DateTime.Now.Month << 5) | DateTime.Now.Day;\r\n"
    "    using (var f = new FileStream(dst, FileMode.Create, FileAccess.Write)) {\r\n"
    "      f.Write(a, 0, (int)cdOff);\r\n"
    "      var added = new List<byte[]>();\r\n"
    "      for (int i = 0; i < names.Length; i++) {\r\n"
    "        byte[] data = File.ReadAllBytes(paths[i]), nm = Encoding.UTF8.GetBytes(names[i]), comp;\r\n"
    "        using (var m = new MemoryStream()) { using (var d = new DeflateStream(m, CompressionLevel.Optimal, true)) d.Write(data, 0, data.Length); comp = m.ToArray(); }\r\n"
    "        uint crc = Crc(data), at = (uint)f.Position;\r\n"
    "        U32(f, 0x04034b50); U16(f, 20); U16(f, 0); U16(f, 8); U16(f, time); U16(f, date);\r\n"
    "        U32(f, crc); U32(f, (uint)comp.Length); U32(f, (uint)data.Length); U16(f, nm.Length); U16(f, 0);\r\n"
    "        f.Write(nm, 0, nm.Length); f.Write(comp, 0, comp.Length);\r\n"
    "        using (var m = new MemoryStream()) {\r\n"
    "          U32(m, 0x02014b50); U16(m, 0x031E); U16(m, 20); U16(m, 0); U16(m, 8); U16(m, time); U16(m, date);\r\n"
    "          U32(m, crc); U32(m, (uint)comp.Length); U32(m, (uint)data.Length); U16(m, nm.Length); U16(m, 0); U16(m, 0);\r\n"
    "          U16(m, 0); U16(m, 0); U32(m, (uint)modes[i] << 16); U32(m, at); m.Write(nm, 0, nm.Length);\r\n"
    "          added.Add(m.ToArray());\r\n"
    "        }\r\n"
    "      }\r\n"
    "      uint cd = (uint)f.Position; int count = 0;\r\n"
    "      foreach (var r in keep) { f.Write(r, 0, r.Length); count++; }\r\n"
    "      foreach (var r in added) { f.Write(r, 0, r.Length); count++; }\r\n"
    "      uint size = (uint)f.Position - cd;\r\n"
    "      U32(f, 0x06054b50); U16(f, 0); U16(f, 0); U16(f, count); U16(f, count); U32(f, size); U32(f, cd); U16(f, 0);\r\n"
    "    }\r\n"
    "  }\r\n"
    "}\r\n"
    "'@\r\n"
    "$name = \"omega_$($env:FD_ID)\"\r\n"
    "$lib = Join-Path $env:FD_TOOLS \"ios\\$name\"\r\n"
    "$plist = Join-Path $env:FD_TOOLS \"ios\\Info-$($env:FD_ID).plist\"\r\n"
    "$out = $env:FD_IPA_OUT\r\n"
    "$found = $null; $any = $false\r\n"
    "foreach ($c in ($env:FD_IPAS -split '\\|')) {\r\n"
    "  if (-not $c -or -not (Test-Path -LiteralPath $c)) { continue }\r\n"
    "  $any = $true\r\n"
    "  try { $z = [System.IO.Compression.ZipFile]::OpenRead($c) } catch { continue }\r\n"
    "  $ok = @($z.Entries | Where-Object { $_.FullName -match '^Payload/[^/]+\\.app/Frameworks/MoltenVK\\.framework/MoltenVK$' }).Count -gt 0\r\n"
    "  $z.Dispose()\r\n"
    "  if ($ok) { $found = $c; break }\r\n"
    "}\r\n"
    "if (-not $found) { if ($any) { exit 3 } else { exit 2 } }\r\n"
    "Write-Output \"ipa: $found\"\r\n"
    "$tmp = \"$out.new\"\r\n"
    "try {\r\n"
    "  $app = [FullDexIpa]::AppDir($found)\r\n"
    "  $dir = \"${app}Frameworks/$name.framework/\"\r\n"
    "  [FullDexIpa]::Add($found, $tmp, $dir, @(\"$dir$name\", \"${dir}Info.plist\"), @($lib, $plist), @(0x81ED, 0x81A4))\r\n"
    "  Move-Item -LiteralPath $tmp -Destination $out -Force\r\n"
    "} catch {\r\n"
    "  Write-Output \"error: $_\"\r\n"
    "  if (Test-Path -LiteralPath $tmp) { Remove-Item -LiteralPath $tmp -Force }\r\n"
    "  exit 1\r\n"
    "}\r\n"
    "exit 0\r\n";
// (kind 7's ipa.ps1: the 3DS one's .ipa writer with its own second half)
inline std::string NativeIosIpaPs1()
{
    const std::string all = kIosIpaPs1;
    return all.substr(0, all.find("$name = \"omega_")) + kNativeIosIpaTail;
}
// The copies of FullDex for iPhone it could add the game to, best first: the one it made before (so a second game
// is added beside the first), then any .ipa of FullDex's in this PC's Downloads folder or FullDex's own, newest first.
inline std::string IosIpaCandidates(const std::string& appDir, const std::string& out)
{
    namespace fs = std::filesystem;
    std::error_code ec;
    std::vector<std::pair<fs::file_time_type, std::string>> found;
    std::vector<std::string> dirs = { appDir };
    if (const char* up = getenv("USERPROFILE")) if (*up) dirs.push_back(std::string(up) + "/Downloads");
    for (const std::string& d : dirs)
        for (fs::directory_iterator it(W(d), ec), end; !ec && it != end; it.increment(ec))
        {
            if (!it->is_regular_file(ec)) continue;
            std::string fn = it->path().filename().u8string();
            for (char& ch : fn) ch = (char)tolower((unsigned char)ch);
            if (!EndsWith(fn, ".ipa") || (fn.find("fulldex") == std::string::npos && fn.find("pokemon-ds-wide") == std::string::npos)) continue;
            found.push_back({ it->last_write_time(ec), it->path().u8string() });
        }
    std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    std::string list = out + "/" + "FullDex for iPhone (3DS games built in).ipa";
    for (const auto& f : found) list += "|" + f.second;
    return list;
}

// A drive that looks like a Switch's SD card.
struct SdCard { std::string root, label; double freeGb = 0; };
inline std::vector<SdCard> FindSdCards()
{
    std::vector<SdCard> out;
    wchar_t all[512] = {};
    const DWORD n = GetLogicalDriveStringsW(511, all);
    for (const wchar_t* d = all; n && *d; d += wcslen(d) + 1)
    {
        const UINT type = GetDriveTypeW(d);
        if (type != DRIVE_REMOVABLE && type != DRIVE_FIXED) continue;
        if (!_wcsicmp(d, L"C:\\")) continue;
        const std::wstring root = d;
        auto has = [&](const wchar_t* f) { const DWORD a = GetFileAttributesW((root + f).c_str()); return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY); };
        if (!has(L"switch") && !has(L"atmosphere") && !has(L"Nintendo")) continue;
        SdCard c;
        char r[8] = {};
        WideCharToMultiByte(CP_UTF8, 0, root.c_str(), 2, r, sizeof r, nullptr, nullptr);
        c.root = r; // "E:"
        wchar_t label[128] = {};
        if (GetVolumeInformationW(d, label, 127, nullptr, nullptr, nullptr, nullptr, 0) && label[0])
        {
            char l[256] = {};
            WideCharToMultiByte(CP_UTF8, 0, label, -1, l, sizeof l, nullptr, nullptr);
            c.label = l;
        }
        ULARGE_INTEGER free {};
        if (GetDiskFreeSpaceExW(d, &free, nullptr, nullptr)) c.freeGb = (double)free.QuadPart / (1024.0 * 1024 * 1024);
        out.push_back(c);
    }
    return out;
}

struct SetupJob
{
    std::mutex m;
    LooseThread th;
    std::atomic<bool> running { false };
    bool open = false;   // the dialog shown (Keep Using FullDex hides it while it works)
    bool told = true;    // the one note at its end given
    int kind = 0;        // 1 Switch, 2 phone, 3 iPhone, 4 Switch (the native program: Black, White, HeartGold, SoulSilver, Platinum), 5 an HD texture pack for playing here, 6 this PC (native), 7 phone (native Emerald)
    int screen = 0;      // 0 where it goes, 1 working, 2 done, 3 failed, 4 the Switch's how-to (no PC here)
    int step = 0;        // 0 tools, 1 build, 2 shaders (kind 4: the Switch program), 3 copy, 4 the HD texture packs
    bool needTools = false, toFolder = false, dumpCopied = false;
    int missing = 0;     // shaders the Switch saved as missing, built in
    int done = 0, total = 0; // (the build: the game's code compiled so far, of how many)
    std::string appDir, id, code, name, rom, out, drive, error;
    std::vector<SdCard> cards;
    std::chrono::steady_clock::time_point started {}, stepAt {}, lastScan {};
    HANDLE job = nullptr; // (the build's processes, all ended together by Stop)
    TexPacks packs;      // (HD texture packs dropped on the dialog: n3ds_texpacks.h)
    int packPictures = 0; // (the packs' pictures put in so far, this build)
    std::atomic<int> installed { -1 }; // (kind 5: the pictures of the pack the game has now, -1 while counted)
    bool removing = false; // (kind 5: taking the pack out, not adding)
};
inline SetupJob& SJ() { static SetupJob j; return j; }

inline std::string SetupFolderName(const std::string& code) { return SwitchFolder(code); }
inline std::string SetupToolsDir(const std::string& appDir)
{
    if (const char* t = getenv("FULLDEX_BUILDER_TOOLS")) if (*t) return t;
    return appDir + "/3ds/builder/tools";
}
// The tools from an older FullDex (no stamp, or another download's) are fetched again, so a fix in
// the Builder reaches everyone who set up before it. A folder named by FULLDEX_BUILDER_TOOLS is used as it is.
inline std::string SetupToolsStamp(const std::string& appDir) { return SetupToolsDir(appDir) + "/fulldex-tools.txt"; }
inline bool SetupHaveTools(const std::string& appDir)
{
    std::error_code ec;
    if (!std::filesystem::is_regular_file(W(SetupToolsDir(appDir) + "/3dsrecomp.exe"), ec)) return false;
    if (const char* t = getenv("FULLDEX_BUILDER_TOOLS")) if (*t) return true;
    std::ifstream f(std::filesystem::path(W(SetupToolsStamp(appDir))));
    std::string got;
    std::getline(f, got);
    return got == kBuilderToolsUrl;
}
inline std::string SetupShortName(const std::string& name) { return SetupName(name); }
inline std::string Slashes(std::string p) { for (char& ch : p) if (ch == '/') ch = '\\'; return p; }

// Runs a command hidden, its output line by line to take; its exit code (-1: could not start it).
inline int SetupRun(const std::wstring& cmd, const std::string& dir, const std::function<void(const std::string&)>& take, HANDLE job = nullptr)
{
    SECURITY_ATTRIBUTES sa { sizeof sa, nullptr, TRUE };
    HANDLE rd = nullptr, wr = nullptr;
    if (!CreatePipe(&rd, &wr, &sa, 0)) return -1;
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    STARTUPINFOW si {};
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = wr;
    si.hStdError = wr;
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    PROCESS_INFORMATION pi {};
    std::wstring c = cmd;
    const BOOL ok = CreateProcessW(nullptr, c.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED, nullptr, dir.empty() ? nullptr : W(dir).c_str(), &si, &pi);
    CloseHandle(wr);
    if (!ok) { CloseHandle(rd); return -1; }
    if (job) AssignProcessToJobObject(job, pi.hProcess);
    ResumeThread(pi.hThread);
    std::string line;
    char buf[512];
    DWORD got = 0;
    while (ReadFile(rd, buf, sizeof buf, &got, nullptr) && got > 0)
        for (DWORD i = 0; i < got; i++)
        {
            if (buf[i] == '\n') { if (!line.empty() && line.back() == '\r') line.pop_back(); take(line); line.clear(); }
            else line += buf[i];
        }
    if (!line.empty()) take(line);
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    CloseHandle(rd);
    return (int)code;
}

// The Builder's tools, downloaded once: false and why when they could not be.
inline bool SetupGetTools(const std::string& appDir, std::string& why)
{
    namespace fs = std::filesystem;
    std::error_code ec;
    const std::string base = appDir + "/3ds/builder", zip = base + "/tools-download.zip", unz = base + "/unzipped";
    fs::create_directories(W(base), ec);
    fs::remove_all(W(unz), ec);
    auto log = [](const std::string& l) { fprintf(stderr, "[3ds setup] %s\n", l.c_str()); };
    int code = SetupRun(L"curl.exe -L --fail --silent --show-error -o \"" + W(zip) + L"\" \"" + W(kBuilderToolsUrl) + L"\"", base, log);
    if (code != 0) { why = "Couldn't download the tools. Check the internet connection and try again."; return false; }
    fs::create_directories(W(unz), ec);
    code = SetupRun(L"tar.exe -xf \"" + W(zip) + L"\" -C \"" + W(unz) + L"\"", base, log);
    if (code != 0) { why = "Couldn't unpack the tools."; return false; }
    // (the tools folder is the one holding 3dsrecomp.exe, wherever the zip put it)
    fs::path found;
    for (fs::recursive_directory_iterator it(W(unz), ec), end; !ec && it != end; it.increment(ec))
        if (it->path().filename() == "3dsrecomp.exe") { found = it->path().parent_path(); break; }
    if (found.empty()) { why = "The tools download was not complete. Try again."; return false; }
    fs::remove_all(W(base + "/tools"), ec);
    fs::rename(found, W(base + "/tools"), ec);
    if (ec) { why = "Couldn't put the tools in place."; return false; }
    fs::remove_all(W(unz), ec);
    fs::remove(W(zip), ec);
    { std::ofstream f(std::filesystem::path(W(SetupToolsStamp(appDir)))); f << kBuilderToolsUrl << "\n"; }
    return SetupHaveTools(appDir);
}

// Put On My Switch on a Switch: the 3DS game's (1) or a DS game's native program (4).
inline bool SetupForSwitch(int kind) { return kind == 1 || kind == 4; }

// The FullDex Native Builder's tools (kind 4), like the 3DS Builder's: downloaded once, again when FullDex names a
// newer download; FULLDEX_NATIVE_TOOLS names a folder to use instead.
inline std::string NativeToolsDir(const std::string& appDir)
{
    if (const char* t = getenv("FULLDEX_NATIVE_TOOLS")) if (*t) return t;
    return appDir + "/ds/builder/tools";
}
// (each builder its own work folder, its downloads kept there for next time)
inline std::string NativeWorkDir(const std::string& appDir, const std::string& code = "IRBO") { return appDir + (NativeIsHgss(code) ? "/ds/builder/work-hgss" : NativeIsPlat(code) ? "/ds/builder/work-plat" : "/ds/builder/work"); }
inline bool NativeHaveTools(const std::string& appDir)
{
    std::error_code ec;
    const std::string t = NativeToolsDir(appDir);
    if (!std::filesystem::is_regular_file(W(t + "/eidos/fulldex/native_build.py"), ec) || !std::filesystem::is_regular_file(W(t + "/python/python.exe"), ec)) return false;
    if (!std::filesystem::is_regular_file(W(t + "/hgss/hgss_build.py"), ec)) return false;
    if (!std::filesystem::is_regular_file(W(t + "/plat/plat_build.py"), ec)) return false;
    if (const char* e = getenv("FULLDEX_NATIVE_TOOLS")) if (*e) return true;
    for (const char* f : { "/switch-kit/plat/lib/libsim.a", "/switch-kit/hgss/lib/heartgold/libsim.a", "/switch-kit/hgss/lib/soulsilver/libsim.a" }) {
        std::ifstream archive(std::filesystem::path(W(t + f)), std::ios::binary);
        char magic[8];
        if (!archive.read(magic, sizeof(magic)) || std::string(magic, sizeof(magic)) != "!<arch>\n")
            return false;
    }
    std::ifstream f(std::filesystem::path(W(t + "/fulldex-tools.txt")));
    std::string got;
    std::getline(f, got);
    return got == kNativeToolsUrl;
}
inline bool NativeGetTools(const std::string& appDir, std::string& why)
{
    namespace fs = std::filesystem;
    std::error_code ec;
    const std::string base = appDir + "/ds/builder", zip = base + "/tools-download.zip", unz = base + "/unzipped";
    fs::create_directories(W(base), ec);
    fs::remove_all(W(unz), ec);
    auto log = [](const std::string& l) { fprintf(stderr, "[ds setup] %s\n", l.c_str()); };
    int code = SetupRun(L"curl.exe -L --fail --silent --show-error -o \"" + W(zip) + L"\" \"" + W(kNativeToolsUrl) + L"\"", base, log);
    if (code != 0) { why = "Couldn't download the tools. Check the internet connection and try again."; return false; }
    fs::create_directories(W(unz), ec);
    code = SetupRun(L"tar.exe -xf \"" + W(zip) + L"\" -C \"" + W(unz) + L"\"", base, log);
    if (code != 0) { why = "Couldn't unpack the tools."; return false; }
    // (the tools folder is the one holding python\python.exe, wherever the zip put it)
    fs::path found;
    for (fs::recursive_directory_iterator it(W(unz), ec), end; !ec && it != end; it.increment(ec))
        if (it->path().filename() == "python.exe" && it->path().parent_path().filename() == "python") { found = it->path().parent_path().parent_path(); break; }
    if (found.empty()) { why = "The tools download was not complete. Try again."; return false; }
    fs::remove_all(W(base + "/tools"), ec);
    fs::rename(found, W(base + "/tools"), ec);
    if (ec) { why = "Couldn't put the tools in place."; return false; }
    fs::remove_all(W(unz), ec);
    fs::remove(W(zip), ec);
    { std::ofstream f(std::filesystem::path(W(base + "/tools/fulldex-tools.txt"))); f << kNativeToolsUrl << "\n"; }
    return NativeHaveTools(appDir);
}

// The Windows kit (Put On This PC), unpacked over the Native Builder's tools: false and why when it could not be.
inline bool NativeHaveWinKit(const std::string& appDir)
{
    std::error_code ec;
    const std::string t = NativeToolsDir(appDir);
    for (const char* f : { "/windows-kit/llvm-mingw/bin/x86_64-w64-mingw32-clang.exe", "/windows-kit/eidos/fulldex/native_build.py",
                           "/plat/plat_build_win.py", "/hgss/hgss_build_win.py" })
        if (!std::filesystem::is_regular_file(W(t + f), ec)) return false;
    if (const char* e = getenv("FULLDEX_NATIVE_TOOLS")) if (*e) return true;
    std::ifstream f(std::filesystem::path(W(t + "/windows-kit/fulldex-winkit.txt")));
    std::string got;
    std::getline(f, got);
    return got == kNativeWinKitUrl;
}
inline bool NativeGetWinKit(const std::string& appDir, std::string& why)
{
    namespace fs = std::filesystem;
    std::error_code ec;
    const std::string base = appDir + "/ds/builder", zip = base + "/winkit-download.zip", t = NativeToolsDir(appDir);
    fs::create_directories(W(base), ec);
    auto log = [](const std::string& l) { fprintf(stderr, "[ds setup] %s\n", l.c_str()); };
    int code = SetupRun(L"curl.exe -L --fail --silent --show-error -o \"" + W(zip) + L"\" \"" + W(kNativeWinKitUrl) + L"\"", base, log);
    if (code != 0) { why = "Couldn't download the tools. Check the internet connection and try again."; return false; }
    fs::remove_all(W(t + "/windows-kit"), ec);
    code = SetupRun(L"tar.exe -xf \"" + W(zip) + L"\" -C \"" + W(t) + L"\"", base, log);
    fs::remove(W(zip), ec);
    if (code != 0) { why = "Couldn't unpack the tools."; return false; }
    { std::ofstream f(std::filesystem::path(W(t + "/windows-kit/fulldex-winkit.txt"))); f << kNativeWinKitUrl << "\n"; }
    if (!NativeHaveWinKit(appDir)) { why = "The tools download was not complete. Try again."; return false; }
    return true;
}
// The Emerald kit (Put On This PC, English Emerald): downloaded once, again when FullDex names a newer one;
// FULLDEX_EMERALD_KIT names a folder to use instead (the zip unpacked by hand).
inline const char* kNativeEmeraldKitUrl = "https://github.com/mamesj/fulldex/releases/download/fulldex-emerald-2.0/FullDex-Emerald-Kit-2.0.zip";
inline std::string NativeEmeraldKitDir(const std::string& appDir)
{
    if (const char* t = getenv("FULLDEX_EMERALD_KIT")) if (*t) return t;
    return appDir + "/ds/builder/emerald-kit";
}
inline bool NativeHaveEmeraldKit(const std::string& appDir)
{
    std::error_code ec;
    const std::string t = NativeEmeraldKitDir(appDir);
    for (const char* f : { "/emerald_build.py", "/emerald-win.fdr", "/emerald-android-arm64.fdr", "/emerald-switch.fdr", "/emerald3ds/emerald3ds-builder-cli.exe" })
        if (!std::filesystem::is_regular_file(W(t + f), ec)) return false;
    if (const char* e = getenv("FULLDEX_EMERALD_KIT")) if (*e) return true;
    std::ifstream f(std::filesystem::path(W(t + "/fulldex-kit.txt")));
    std::string got;
    std::getline(f, got);
    return got == kNativeEmeraldKitUrl;
}
inline bool NativeGetEmeraldKit(const std::string& appDir, std::string& why)
{
    namespace fs = std::filesystem;
    std::error_code ec;
    const std::string base = appDir + "/ds/builder", zip = base + "/emerald-kit-download.zip", unz = base + "/unzipped-emerald";
    fs::create_directories(W(base), ec);
    fs::remove_all(W(unz), ec);
    auto log = [](const std::string& l) { fprintf(stderr, "[ds setup] %s\n", l.c_str()); };
    int code = SetupRun(L"curl.exe -L --fail --silent --show-error -o \"" + W(zip) + L"\" \"" + W(kNativeEmeraldKitUrl) + L"\"", base, log);
    if (code != 0) { why = "Couldn't download the tools. Check the internet connection and try again."; return false; }
    fs::create_directories(W(unz), ec);
    code = SetupRun(L"tar.exe -xf \"" + W(zip) + L"\" -C \"" + W(unz) + L"\"", base, log);
    fs::remove(W(zip), ec);
    if (code != 0) { why = "Couldn't unpack the tools."; return false; }
    // (the kit is the folder holding emerald_build.py, wherever the zip put it)
    fs::path found;
    for (fs::recursive_directory_iterator it(W(unz), ec), end; !ec && it != end; it.increment(ec))
        if (it->path().filename() == "emerald_build.py") { found = it->path().parent_path(); break; }
    if (found.empty()) { why = "The tools download was not complete. Try again."; return false; }
    fs::remove_all(W(base + "/emerald-kit"), ec);
    fs::rename(found, W(base + "/emerald-kit"), ec);
    if (ec) { why = "Couldn't put the tools in place."; return false; }
    fs::remove_all(W(unz), ec);
    { std::ofstream f(std::filesystem::path(W(base + "/emerald-kit/fulldex-kit.txt"))); f << kNativeEmeraldKitUrl << "\n"; }
    return NativeHaveEmeraldKit(appDir);
}
// (Put On This PC: where each program goes, in a folder of its own)
inline std::string NativePcDir(const std::string& appDir, const std::string& code) { return appDir + "/ds/native/" + NativeFolder(code); }

inline void SetupRefreshCards()
{
    SetupJob& j = SJ();
    j.cards = FindSdCards();
    j.lastScan = std::chrono::steady_clock::now();
}

// A game's menu: Put On My Switch (kind 1), Put On My Phone (2) or Put On My iPhone (3). Opens the dialog where it stands.
inline void SetupOpen(const std::string& appDir, const Launcher::Game& g, int kind)
{
    SetupJob& j = SJ();
    std::lock_guard<std::mutex> l(j.m);
    j.open = true;
    if (j.running) return; // (working on one already: shown as it goes)
    j.kind = kind;
    j.screen = SetupForSwitch(kind) || kind == 5 ? 0 : 1;
    j.appDir = appDir;
    j.id = IdOf(g);
    j.code = g.code;
    j.name = SetupShortName(g.name);
    j.rom = g.rom;
    j.error.clear();
    j.packs.clear();
    j.cards = FindSdCards();
    j.lastScan = std::chrono::steady_clock::now();
    if (kind == 5)
    {
        // (kind 5: the game's own data folder here, where the engine reads its pack, hd.rs; what is in it counted on a thread)
        j.out = g.folder + "/data/hd-textures";
        j.installed = -1;
        const std::string dir = j.out;
        RunInBackground([dir]() { int n = 0; unsigned long long b = 0; TexFolderScan(dir, n, b, nullptr); SJ().installed = n; });
    }
}
inline void SetupStart(const std::string& drive, bool toFolder);
// Delete Native Build (Game Options, a DS game built for this PC): the dialog's question, nothing built
inline void SetupOpenDeleteNative(const std::string& appDir, const Launcher::Game& g)
{
    SetupOpen(appDir, g, 6);
    SetupJob& j = SJ();
    std::lock_guard<std::mutex> l(j.m);
    if (!j.running) j.screen = 7;
}
// (native Emerald's followers: the player's HeartGold or SoulSilver ROM, for its walking sprites; the US ones first)
inline std::string HgssRomNear(const std::string& rom)
{
    namespace fs = std::filesystem;
    std::error_code ec;
    std::string best;
    int bestRank = 0;
    auto look = [&](const fs::path& f) {
        if (f.extension() != ".nds" && f.extension() != ".NDS") return;
        FILE* in = _wfopen(f.wstring().c_str(), L"rb");
        if (!in) return;
        char code[4] = {};
        const bool ok = fseek(in, 0x0C, SEEK_SET) == 0 && fread(code, 1, 4, in) == 4;
        fclose(in);
        if (!ok || code[0] != 'I' || code[1] != 'P' || (code[2] != 'K' && code[2] != 'G')) return;
        const int rank = code[3] == 'E' ? 2 : 1;
        if (rank > bestRank) { bestRank = rank; best = Slashes(std::string(reinterpret_cast<const char*>(f.u8string().c_str()))); }
    };
    const fs::path here = fs::path(W(rom)).parent_path(), up = here.parent_path();
    for (const fs::path& d : { here, up })
        for (fs::directory_iterator it(d, ec), end; !ec && it != end; it.increment(ec))
        {
            if (it->is_directory(ec) && d == up)
                for (fs::directory_iterator jt(it->path(), ec), e2; !ec && jt != e2; jt.increment(ec)) look(jt->path());
            else look(it->path());
            ec.clear();
        }
    return best;
}

inline void SetupOpenAndGo(const std::string& appDir, const Launcher::Game& g, int kind)
{
    SetupOpen(appDir, g, kind);
    if (!SetupForSwitch(kind) && kind != 5 && !SJ().running) SetupStart("", false);
}
inline bool SetupOpenNow() { return SJ().open; }

inline void SetupStart(const std::string& drive, bool toFolder)
{
    SetupJob& j = SJ();
    if (j.running) return;
    if (j.th.joinable()) j.th.join();
    {
        std::lock_guard<std::mutex> l(j.m);
        j.drive = drive;
        j.toFolder = toFolder;
        j.screen = 1;
        j.step = 0;
        j.error.clear();
        j.missing = 0;
        j.done = j.total = 0;
        j.dumpCopied = false;
        j.told = false;
        j.packPictures = 0;
        for (auto& p : j.packs) p->added = false;
        j.needTools = (j.kind == 4 || j.kind == 6 || j.kind == 9) && NativeIsEmerald(j.code) ? !NativeHaveEmeraldKit(j.appDir)
                    : j.kind == 6 || j.kind == 7 || j.kind == 8 ? !NativeHaveTools(j.appDir) || !NativeHaveWinKit(j.appDir)
                    : !SetupHaveTools(j.appDir) || (j.kind == 4 && !NativeHaveTools(j.appDir));
        j.out = j.kind == 6 ? NativePcDir(j.appDir, j.code)
              : j.kind == 9 ? j.appDir + "/ds/for-phone"
              : j.kind == 4 ? (toFolder ? j.appDir + "/ds/for-switch/" + NativeFolder(j.code) : drive + "/switch/" + NativeFolder(j.code))
              : j.kind == 3 || j.kind == 7 ? j.appDir + "/3ds/for-iphone"   // (kind 7: the same .ipa, so the games go in together)
              : j.kind == 2 || j.kind == 8 ? j.appDir + "/3ds/for-phone"
              : toFolder ? j.appDir + "/3ds/for-switch/" + SetupFolderName(j.code)
              : drive + "/switch/" + SetupFolderName(j.code);
        j.started = j.stepAt = std::chrono::steady_clock::now();
        if (!j.job)
        {
            j.job = CreateJobObjectW(nullptr, nullptr);
            JOBOBJECT_EXTENDED_LIMIT_INFORMATION li {};
            li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
            if (j.job) SetInformationJobObject(j.job, JobObjectExtendedLimitInformation, &li, sizeof li);
        }
    }
    j.running = true;
    j.th = std::thread([]() {
        SetupJob& j = SJ();
        std::string appDir, id, code, rom, out, name;
        int kind;
        bool needTools, toFolder;
        {
            std::lock_guard<std::mutex> l(j.m);
            appDir = j.appDir; id = j.id; code = j.code; rom = j.rom; out = j.out; name = j.name; kind = j.kind; needTools = j.needTools; toFolder = j.toFolder;
        }
        auto fail = [&](const std::string& why) { std::lock_guard<std::mutex> l(j.m); if (j.error.empty()) j.error = why; };
        auto noError = [&] { std::lock_guard<std::mutex> l(j.m); return j.error.empty(); };
        auto step = [&](int s) { std::lock_guard<std::mutex> l(j.m); j.step = s; j.stepAt = std::chrono::steady_clock::now(); };
        namespace fs = std::filesystem;
        std::error_code ec;
        std::string why;
        const bool emerald = (kind == 4 || kind == 6 || kind == 9) && NativeIsEmerald(code);   // (its own kit, nothing of the DS builders)
        if (needTools && emerald && !NativeHaveEmeraldKit(appDir) && !NativeGetEmeraldKit(appDir, why)) fail(why);
        if (needTools && !emerald && kind != 5 && !SetupHaveTools(appDir) && !SetupGetTools(appDir, why)) fail(why);
        if (needTools && !emerald && (kind == 4 || kind == 6 || kind == 7 || kind == 8) && noError() && !NativeHaveTools(appDir) && !NativeGetTools(appDir, why)) fail(why);
        if (needTools && !emerald && (kind == 6 || kind == 7 || kind == 8) && noError() && !NativeHaveWinKit(appDir) && !NativeGetWinKit(appDir, why)) fail(why);
        const std::string tools = SetupToolsDir(appDir);
        if (noError())
        {
            // (room for it: on the SD card the dump and about 100 MB, else 300 MB here)
            const double dumpGb = (double)fs::file_size(W(rom), ec) / (1024.0 * 1024 * 1024);
            ULARGE_INTEGER free {};
            const std::string where = SetupForSwitch(kind) && !toFolder ? out.substr(0, 2) + "\\" : appDir;
            fs::create_directories(W(out), ec);
            if (GetDiskFreeSpaceExW(W(where).c_str(), &free, nullptr, nullptr))
            {
                double packGb = 0;
                { std::lock_guard<std::mutex> l(j.m); for (const auto& p : j.packs) packGb += (double)p->bytes / (1024.0 * 1024 * 1024); }
                double needGb = (kind == 1 ? dumpGb : 0.0) + packGb + 0.3, haveGb = (double)free.QuadPart / (1024.0 * 1024 * 1024);
                if (kind == 4) needGb = toFolder ? 0.0 : 0.1;
                if (haveGb < needGb)
                {
                    char t[160];
                    snprintf(t, sizeof t, "Not enough space: it needs %.1f GB free and there is %.1f GB.", needGb, haveGb);
                    fail(t);
                }
            }
            // (kind 4: the build's own room here: about 4 GB the first time, its downloads kept for the next)
            ULARGE_INTEGER here {};
            if ((kind == 4 || kind == 6 || kind == 7 || kind == 8) && !emerald && noError() && GetDiskFreeSpaceExW(W(appDir).c_str(), &here, nullptr, nullptr))
            {
                // (HeartGold / SoulSilver: the source archive, the laid-out game and its objects, about 1 GB)
                const bool hgss = NativeIsHgss(code) || NativeIsPlat(code);   // (Platinum: about the same)
                const bool cached = hgss ? fs::is_directory(W(NativeWorkDir(appDir, code)), ec) : fs::is_directory(W(NativeWorkDir(appDir) + "/cache/wasm"), ec);
                const double needGb = hgss ? (cached ? 1.0 : 1.5) : cached ? 2.0 : 4.5, haveGb = (double)here.QuadPart / (1024.0 * 1024 * 1024);
                if (haveGb < needGb)
                {
                    char t[160];
                    snprintf(t, sizeof t, "Not enough space: it needs %.1f GB free and there is %.1f GB.", needGb, haveGb);
                    fail(t);
                }
            }
        }
        if (noError())
        {
            const std::string bat = kind == 9 ? appDir + "/ds/builder/phone.bat" : kind == 8 ? appDir + "/ds/builder/android.bat" : kind == 7 ? appDir + "/ds/builder/ios.bat" : kind == 6 ? appDir + "/ds/builder/pc.bat" : kind == 4 ? appDir + "/ds/builder/switch.bat" : appDir + "/3ds/builder/" + (kind == 1 ? "switch.bat" : kind == 3 ? "ios.bat" : "android.bat");
            fs::create_directories(W(appDir + (kind == 4 || kind == 6 || kind == 7 || kind == 8 || kind == 9 ? "/ds/builder" : "/3ds/builder")), ec);
            if (FILE* f = _wfopen(W(bat).c_str(), L"wb")) { fputs(kind == 9 ? kNativeEmeraldPhoneBat : kind == 8 ? (NativeIsHgss(code) || NativeIsPlat(code) ? kNativeNtrAndroidBat : kNativeBlackAndroidBat) : kind == 7 ? (NativeIsHgss(code) || NativeIsPlat(code) ? kNativeNtrIosBat : kNativeBlackIosBat) : kind == 6 ? (emerald ? kNativeEmeraldPcBat : NativeIsHgss(code) ? kNativeHgssPcBat : NativeIsPlat(code) ? kNativePlatPcBat : kNativeBlackPcBat) : kind == 4 ? (emerald ? kNativeEmeraldSwitchBat : NativeIsHgss(code) ? kNativeHgssSwitchBat : NativeIsPlat(code) ? kNativePlatSwitchBat : kNativeSwitchBat) : kind == 1 ? kSwitchBat : kind == 3 ? kIosBat : kAndroidBat, f); fclose(f); }
            if (kind == 4 || kind == 6 || kind == 7 || kind == 8 || kind == 9)
            {
                SetEnvironmentVariableW(L"FD_NTOOLS", W(Slashes(NativeToolsDir(appDir))).c_str());
                SetEnvironmentVariableW(L"FD_WORK", W(Slashes(NativeWorkDir(appDir, code))).c_str());
                SetEnvironmentVariableW(L"FD_EKIT", W(Slashes(NativeEmeraldKitDir(appDir))).c_str());
            }
            if (kind == 7)
            {
                // (the .ipa it is added to: the one made before, else FullDex for iPhone downloaded to this PC)
                const std::string ps1 = appDir + "/ds/builder/ipa.ps1";
                if (FILE* o = _wfopen(W(ps1).c_str(), L"wb")) { fputs(NativeIosIpaPs1().c_str(), o); fclose(o); }
                SetEnvironmentVariableW(L"FD_IPA_PS1", W(Slashes(ps1)).c_str());
                SetEnvironmentVariableW(L"FD_IPAS", W(Slashes(IosIpaCandidates(appDir, out))).c_str());
                SetEnvironmentVariableW(L"FD_IPA_OUT", W(Slashes(out + "/FullDex for iPhone (3DS games built in).ipa")).c_str());
            }
            if (kind == 3)
            {
                // (the files the iPhone build needs, written each time as the scripts are)
                fs::create_directories(W(tools + "/ios/include"), ec);
                const std::pair<std::string, std::string> files[] = { { "ios/include/string.h", kIosStringH }, { "ios/include/math.h", kIosMathH },
                    { "ios/ios_rt.c", kIosRtC }, { "ios/ipa.ps1", kIosIpaPs1 }, { "ios/Info-" + id + ".plist", IosFrameworkPlist(id) } };
                for (const auto& f : files)
                    if (FILE* o = _wfopen(W(tools + "/" + f.first).c_str(), L"wb")) { fputs(f.second.c_str(), o); fclose(o); }
                SetEnvironmentVariableW(L"FD_IPAS", W(Slashes(IosIpaCandidates(appDir, out))).c_str());
                SetEnvironmentVariableW(L"FD_IPA_OUT", W(Slashes(out + "/FullDex for iPhone (3DS games built in).ipa")).c_str());
            }
            // (the shaders the Switch saved as missing, when the game is on this card already)
            const std::string missing = out + "/data/dksh/missing";
            int nMissing = 0;
            for (fs::directory_iterator it(W(missing), ec), end; !ec && it != end; it.increment(ec))
                if (it->path().extension() == ".glsl") nMissing++;
            // (the dump: copied unless the same one is there)
            const bool copyDump = kind == 1 && fs::file_size(W(out + "/game.3ds"), ec) != fs::file_size(W(rom), ec);
            // (the note for the game's program of where the dump is: the path as UTF-8, not as echo writes it, #accents)
            if (kind == 1) RomTxt::Write(W(tools + "/game/rom.txt"), Slashes(rom));
            SetEnvironmentVariableW(L"FD_TOOLS", W(Slashes(tools)).c_str());
            SetEnvironmentVariableW(L"FD_GAME", W(Slashes(rom)).c_str());
            {
                const std::string hg = emerald ? HgssRomNear(rom) : std::string();
                SetEnvironmentVariableW(L"FD_HGSS", hg.empty() ? nullptr : W(hg).c_str());
            }
            SetEnvironmentVariableW(L"FD_OUT", W(Slashes(out)).c_str());
            SetEnvironmentVariableW(L"FD_ID", W(id).c_str());
            SetEnvironmentVariableW(L"FD_NAME", W(kind == 4 || kind == 6 || kind == 7 || kind == 8 || kind == 9 ? NativeFolder(code) : ProgramName(code)).c_str());
            SetEnvironmentVariableW(L"FD_TITLES", W(Slashes(ProgramDir(appDir) + "/titles/" + id)).c_str());
            SetEnvironmentVariableW(L"FD_MISSING", W(nMissing ? Slashes(missing) : std::string()).c_str());
            SetEnvironmentVariableW(L"FD_COPY_DUMP", copyDump ? L"1" : L"0");
            step(1);
            const int rc = SetupRun(L"cmd.exe /d /c \"\"" + W(Slashes(bat)) + L"\"\"", appDir, [&](const std::string& l) {
                fprintf(stderr, "[3ds setup] %s\n", l.c_str());
                int a = 0, b = 0;
                if ((sscanf(l.c_str(), "compiled %d of %d", &a, &b) == 2 || sscanf(l.c_str(), "built %d of %d", &a, &b) == 2) && b > 0) { std::lock_guard<std::mutex> lk(j.m); j.done = a; j.total = b; }
                // (kind 4: the native builder's steps; its own count restarts for the Switch program)
                // (HeartGold / SoulSilver: its link is the Switch program)
                if ((kind == 4 || kind == 6 || kind == 7 || kind == 8 || kind == 9) && (l == "step: host" || l == "step: link")) { step(2); std::lock_guard<std::mutex> lk(j.m); j.done = j.total = 0; }
                if (l == "step: shaders") step(2);
                else if (l == "step: copy") step(3);
                else if (l.rfind("error: ", 0) == 0)
                {
                    const std::string e = l.substr(7);
                    fail(e.rfind("this ROM", 0) == 0 || e.rfind("no ROM", 0) == 0 ? (kind == 4 || kind == 6 || kind == 7 || kind == 8 || kind == 9
                             ? "This ROM can't be used: it needs a clean, unmodified dump of " + name + "."
                             : "This ROM can't be used: it needs a clean dump of " + name + " in English.")
                         : e == "noipa" ? "Couldn't find FullDex for iPhone. Download the iPhone version of FullDex (the .ipa file) to this PC's Downloads folder and try again."
                         : e == "noengine" && kind == 7 ? "This FullDex for iPhone can't play DS games natively yet. Download the newer one to this PC's Downloads folder and try again."
                         : e == "noengine" ? "This FullDex for iPhone has no 3DS games yet. Download the newer one to this PC's Downloads folder and try again."
                         : e == "ipa" ? "Couldn't add it to FullDex for iPhone. Try again; if it fails again, please report it with this PC's log."
                         : e == "copy" ? "Couldn't copy it. Is the SD card still in, and not locked?" : e == "tools" ? "The tools are missing. Try again to download them."
                         : "Building it didn't work. Try again; if it fails again, please report it with this PC's log.");
                }
            }, j.job);
            if (rc != 0) fail("Building it didn't work. Try again; if it fails again, please report it with this PC's log.");
            // (then the HD texture packs, one at a time: one dropped while these are copied is taken too)
            for (bool any = true; any && noError() && kind != 3 && kind != 4 && kind != 7 && kind != 8 && kind != 9;)
            {
                std::shared_ptr<TexPack> next;
                int before = 0;
                {
                    std::lock_guard<std::mutex> l(j.m);
                    for (auto& p : j.packs) if (!p->added && p->pictures != 0) { next = p; break; }
                    before = j.packPictures;
                }
                any = next != nullptr;
                if (!any) break;
                while (next->pictures < 0) std::this_thread::sleep_for(std::chrono::milliseconds(100)); // (still checked)
                if (next->pictures == 0) { std::lock_guard<std::mutex> l(j.m); next->added = true; continue; }
                step(4);
                const auto t0 = std::chrono::steady_clock::now();
                const bool ok = TexCopy(*next, TexDest(kind, out, id), [&](int n) { std::lock_guard<std::mutex> l(j.m); j.packPictures = before + n; }, j.job);
                fprintf(stderr, "[3ds setup] texture pack %s: %s in %.1f s\n", next->name.c_str(), ok ? "added" : "FAILED",
                        std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
                if (!ok) fail("Couldn't add the HD texture pack. Is there room for it?");
                std::lock_guard<std::mutex> l(j.m);
                next->added = true;
            }
            std::lock_guard<std::mutex> l(j.m);
            j.missing = nMissing;
            j.dumpCopied = copyDump;
        }
        {
            std::lock_guard<std::mutex> l(j.m);
            j.screen = j.error.empty() ? 2 : 3;
        }
        j.running = false;
    });
}

// Put On This PC, once built: a DS game's native program on this PC, when the player's ROM holds the code it was made
// from (FNV-1a over ARM9, ARM7, the overlay tables and every overlay, as the Switch's NativeDsFingerprint), from the
// clean games the Switch knows or the ROMs the builder checked (<program>.roms.txt beside it). "" otherwise: the
// emulator plays it as before.
inline uint64_t NativePcFingerprint(const std::string& rom)
{
    FILE* f = _wfopen(W(rom).c_str(), L"rb");
    if (!f) return 0;
    uint64_t h = 0xcbf29ce484222325ull;
    std::vector<uint8_t> buf;
    auto part = [&](uint32_t off, uint32_t size) {
        if (size > 64u * 1024 * 1024) return false;
        buf.resize(size);
        if (_fseeki64(f, (long long)off, SEEK_SET) != 0 || fread(buf.data(), 1, size, f) != size) return false;
        for (uint8_t b : buf) { h ^= b; h *= 0x100000001b3ull; }
        return true;
    };
    uint8_t hd[0x60];
    bool ok = fread(hd, 1, sizeof hd, f) == sizeof hd;
    auto u32 = [&](int o) { return (uint32_t)hd[o] | (uint32_t)hd[o + 1] << 8 | (uint32_t)hd[o + 2] << 16 | (uint32_t)hd[o + 3] << 24; };
    ok = ok && part(u32(0x20), u32(0x2C)) && part(u32(0x30), u32(0x3C));
    const uint32_t fat = ok ? u32(0x48) : 0;
    for (int tab = 0x50; ok && tab <= 0x58; tab += 8)
    {
        const uint32_t o = u32(tab), sz = u32(tab + 4);
        if (!part(o, sz)) { ok = false; break; }
        std::vector<uint8_t> table(buf);
        for (uint32_t i = 0; ok && i + 32 <= sz; i += 32)
        {
            const uint32_t id = table[i + 0x18] | table[i + 0x19] << 8 | table[i + 0x1A] << 16 | (uint32_t)table[i + 0x1B] << 24;
            uint8_t e[8];
            ok = _fseeki64(f, (long long)fat + (long long)id * 8, SEEK_SET) == 0 && fread(e, 1, 8, f) == 8;
            if (!ok) break;
            const uint32_t fs = e[0] | e[1] << 8 | e[2] << 16 | (uint32_t)e[3] << 24, fe = e[4] | e[5] << 8 | e[6] << 16 | (uint32_t)e[7] << 24;
            ok = fe >= fs && part(fs, fe - fs);
        }
    }
    fclose(f);
    return ok ? h : 0;
}
// (English Emerald: FNV-1a over the whole ROM, which its build wrote to roms.txt beside the program)
inline uint64_t NativeGbaFingerprint(const std::string& rom)
{
    FILE* f = _wfopen(W(rom).c_str(), L"rb");
    if (!f) return 0;
    uint64_t h = 0xcbf29ce484222325ull;
    unsigned char buf[65536];
    for (size_t got; (got = fread(buf, 1, sizeof buf, f)) > 0;)
        for (size_t i = 0; i < got; i++) { h ^= buf[i]; h *= 0x100000001b3ull; }
    fclose(f);
    return h;
}
inline std::string NativePcProgram(const std::string& appDir, const Launcher::Game& g)
{
    if (Launcher::NativeGbaBuildable(g))
    {
        const std::string dir = NativePcDir(appDir, g.code), exe = dir + "/" + NativeFolder(g.code) + ".exe";
        std::error_code ec;
        if (!std::filesystem::is_regular_file(W(exe), ec)) return "";
        const uint64_t fp = NativeGbaFingerprint(g.rom);
        if (FILE* rf = _wfopen(W(dir + "/roms.txt").c_str(), L"r"))
        {
            char line[128], cc[16];
            unsigned long long v = 0;
            while (fgets(line, sizeof line, rf))
                if (sscanf(line, "%15s %llx", cc, &v) == 2 && v == fp) { fclose(rf); return exe; }
            fclose(rf);
        }
        return "";
    }
    if (!Launcher::NativeDsBuildable(g)) return "";
    const std::string dir = NativePcDir(appDir, g.code), name = NativeFolder(g.code), exe = dir + "/" + name + ".exe";
    std::error_code ec;
    if (!std::filesystem::is_regular_file(W(exe), ec)) return "";
    const uint64_t fp = NativePcFingerprint(g.rom);
    fprintf(stderr, "[native] %s: code fingerprint %016llx\n", g.rom.c_str(), (unsigned long long)fp);
    if (!fp) return "";
    // (the clean games, as the Switch's list: Platinum's two printings and Renegade Platinum 1.3.0, HeartGold,
    // SoulSilver, Black, White)
    static const uint64_t known[] = { 0x6dc8045b90a8107bull, 0x43ded1ef0c4e2011ull, 0xc98477d767ebadb1ull, 0xa5f1e66c24f9bae2ull,
                                      0x91f66e58cc459dfaull, 0x4277fdeb1e4b5b4bull, 0x9c42252467ff2ec7ull };
    const std::string c = g.code.substr(0, 3);
    const int first = c == "CPU" ? 0 : c == "IPK" ? 3 : c == "IPG" ? 4 : c == "IRB" ? 5 : 6, count = c == "CPU" ? 3 : 1;
    for (int i = first; i < first + count; i++)
        if (fp == known[i]) return exe;
    for (const std::string& l : { dir + "/" + name + ".roms.txt", dir + "/roms.txt" })
        if (FILE* rf = _wfopen(W(l).c_str(), L"r"))
        {
            char line[128], cc[16];
            unsigned long long v = 0;
            while (fgets(line, sizeof line, rf))
                if (sscanf(line, "%15s %llx", cc, &v) == 2 && v == fp) { fclose(rf); return exe; }
            fclose(rf);
        }
    return "";
}
// Plays it: the program started in its own folder (its settings there) with FullDex's ROM, save and language,
// FullDex waiting until it ends. false when it could not be started (the emulator plays it then).
inline bool NativePcPlay(const std::string& exe, const Launcher::Game& g, const std::string& save, const char* lang, const std::string& title)
{
    const std::wstring wexe = W(exe), dir = std::filesystem::path(wexe).parent_path().wstring();
    NativeFirmware::Ensure(exe.substr(0, exe.find_last_of("/\\"))); // (native_firmware.h)
    SetEnvironmentVariableW(L"FULLDEX_ROM", W(g.rom).c_str());
    SetEnvironmentVariableW(L"FULLDEX_SAVE", W(save).c_str());
    SetEnvironmentVariableW(L"FULLDEX_LANG", W(lang).c_str());
    SetEnvironmentVariableW(L"FULLDEX_TITLE", W(title).c_str());
    std::wstring cmd = L"\"" + wexe + L"\"";
    STARTUPINFOW si {};
    si.cb = sizeof si;
    // (NATIVE_LOG: what the program prints, in native.log beside it)
    SECURITY_ATTRIBUTES sa { sizeof sa, nullptr, TRUE };
    HANDLE logFile = CreateFileW((dir + L"\\native.log").c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (logFile != INVALID_HANDLE_VALUE)
    {
        si.dwFlags |= STARTF_USESTDHANDLES;
        si.hStdInput = nullptr;
        si.hStdOutput = logFile;
        si.hStdError = logFile;
    }
    PROCESS_INFORMATION pi {};
    const BOOL ok = CreateProcessW(wexe.c_str(), cmd.data(), nullptr, nullptr, logFile != INVALID_HANDLE_VALUE, 0, nullptr, dir.c_str(), &si, &pi);
    if (logFile != INVALID_HANDLE_VALUE) CloseHandle(logFile);
    for (const wchar_t* v : { L"FULLDEX_ROM", L"FULLDEX_SAVE", L"FULLDEX_LANG", L"FULLDEX_TITLE" }) SetEnvironmentVariableW(v, nullptr);
    if (!ok) { fprintf(stderr, "[native] %s: could not start %s (%lu)\n", g.name.c_str(), exe.c_str(), GetLastError()); return false; }
    fprintf(stderr, "[native] %s: playing with %s\n", g.name.c_str(), exe.c_str());
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 0;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    fprintf(stderr, "[native] %s ended (%lu)\n", g.name.c_str(), code);
    return true;
}

// The note once, when it ends with the dialog hidden (Keep Using FullDex). "" otherwise.
inline std::string SetupNote()
{
    SetupJob& j = SJ();
    std::lock_guard<std::mutex> l(j.m);
    if (j.told || j.running || j.open || j.kind == 5) return "";
    j.told = true;
    std::string n = j.name;
    for (char& ch : n) ch = (char)toupper((unsigned char)ch);
    if (j.screen == 3) return "COULDN'T FINISH " + n + ": CHOOSE IT AGAIN IN THE GAME'S OPTIONS";
    if (j.kind == 6) return n + " IS READY ON THIS PC";
    return SetupForSwitch(j.kind) ? n + " IS READY FOR YOUR SWITCH" : j.kind == 3 || j.kind == 7 ? n + " IS READY FOR YOUR IPHONE" : n + " IS READY FOR YOUR PHONE";
}
inline std::string SetupBusyNote()
{
    SetupJob& j = SJ();
    std::lock_guard<std::mutex> l(j.m);
    if (!j.running || j.open || j.kind == 5) return "";
    std::string n = j.name;
    for (char& ch : n) ch = (char)toupper((unsigned char)ch);
    if (j.kind == 3 || j.kind == 7) return "MAKING " + n + " FOR YOUR IPHONE: THE GAME'S OPTIONS SHOW HOW IT IS GOING";
    if (j.kind == 6) return "MAKING " + n + " FOR THIS PC: THE GAME'S OPTIONS SHOW HOW IT IS GOING";
    return (SetupForSwitch(j.kind) ? "PUTTING " + n + " ON YOUR SWITCH" : "MAKING " + n + " FOR YOUR PHONE") + std::string(": THE GAME'S OPTIONS SHOW HOW IT IS GOING");
}

// The dialog's rows for the HD texture packs dropped on it (j.m held).
inline void SetupPackRows(Launcher::SetupView& v, const SetupJob& j)
{
    for (const auto& p : j.packs)
    {
        const int n = p->pictures;
        v.list.push_back({ n < 0 ? "HD texture pack " + p->name + ": checking it"
                           : n == 0 ? "HD texture pack " + p->name + ": no pictures in it"
                           : "HD texture pack " + p->name + ": " + std::to_string(n) + " pictures", n < 0 ? 1 : n == 0 ? 0 : 2 });
    }
}
// What the packs added, for the last screen (j.m held): "" without any.
inline std::string SetupPackDone(const SetupJob& j)
{
    return j.packPictures > 0 ? "  Also added the HD texture packs: " + std::to_string(j.packPictures) + " pictures." : std::string();
}
// A folder or file dropped on FullDex's window while the dialog is open: an HD texture pack for the game, taken
// while it is chosen or built (Switch and phone). False: not one for the dialog (the window takes it as a ROM).
inline bool SetupDrop(const std::string& path)
{
    SetupJob& j = SJ();
    std::shared_ptr<TexPack> p;
    {
        std::lock_guard<std::mutex> l(j.m);
        if (!j.open || j.kind == 3 || j.kind == 4 || j.kind == 6 || j.kind == 7 || j.kind == 8 || j.kind == 9 || j.screen > 1 || (j.kind == 5 && j.screen != 0)) return false;   // (none for the iPhone or a native DS game; kind 5 takes them before it adds)
        std::error_code ec;
        if (!std::filesystem::is_directory(W(path), ec) && !IsTexArchive(path)) return false;
        for (const auto& o : j.packs) if (o->path == path) return true; // (dropped again)
        p = std::make_shared<TexPack>();
        p->path = path;
        p->name = TexPackName(path);
        for (const auto& o : j.packs) if (o->name == p->name) p->name += " (" + std::to_string(j.packs.size() + 1) + ")";
        j.packs.push_back(p);
    }
    RunInBackground([p]() { TexCheck(p); });
    return true;
}

// Kind 5: the packs dropped on the dialog put in the game's data folder here (or the pack it has taken out), on a thread.
inline void SetupTexStart(bool remove)
{
    SetupJob& j = SJ();
    if (j.running) return;
    if (j.th.joinable()) j.th.join();
    {
        std::lock_guard<std::mutex> l(j.m);
        j.screen = 1;
        j.removing = remove;
        j.error.clear();
        j.packPictures = 0;
        j.told = true; // (no note at its end: its dialog shows how it went)
        for (auto& p : j.packs) p->added = false;
        j.started = j.stepAt = std::chrono::steady_clock::now();
    }
    j.running = true;
    j.th = std::thread([remove]() {
        SetupJob& j = SJ();
        std::string dest;
        { std::lock_guard<std::mutex> l(j.m); dest = j.out; }
        namespace fs = std::filesystem;
        std::error_code ec;
        if (remove)
        {
            fs::remove_all(W(dest), ec);
            fprintf(stderr, "[3ds setup] HD texture pack taken out of %s: %s\n", dest.c_str(), ec ? ec.message().c_str() : "done");
            if (ec) { std::lock_guard<std::mutex> l(j.m); j.error = "Couldn't remove the HD texture pack. Is the game still open?"; }
        }
        else
        {
            // (one at a time, as Put On My Switch does: one dropped while these are copied is taken too)
            for (;;)
            {
                std::shared_ptr<TexPack> next;
                int before = 0;
                {
                    std::lock_guard<std::mutex> l(j.m);
                    for (auto& p : j.packs) if (!p->added && p->pictures != 0) { next = p; break; }
                    before = j.packPictures;
                }
                if (!next) break;
                while (next->pictures < 0) std::this_thread::sleep_for(std::chrono::milliseconds(100));
                if (next->pictures == 0) { std::lock_guard<std::mutex> l(j.m); next->added = true; continue; }
                const auto t0 = std::chrono::steady_clock::now();
                const bool ok = TexCopy(*next, dest, [&](int n) { std::lock_guard<std::mutex> l(j.m); j.packPictures = before + n; }, j.job);
                fprintf(stderr, "[3ds setup] texture pack %s for playing here: %s in %.1f s\n", next->name.c_str(), ok ? "added" : "FAILED",
                        std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
                std::lock_guard<std::mutex> l(j.m);
                next->added = true;
                if (!ok) { j.error = "Couldn't add the HD texture pack. Is there room for it?"; break; }
            }
        }
        int n = 0; unsigned long long b = 0;
        TexFolderScan(dest, n, b, nullptr);
        j.installed = n;
        {
            std::lock_guard<std::mutex> l(j.m);
            if (!remove) j.packs.erase(std::remove_if(j.packs.begin(), j.packs.end(), [](const std::shared_ptr<TexPack>& p) { return p->added; }), j.packs.end());
            j.screen = j.error.empty() ? 2 : 3;
        }
        j.running = false;
    });
}

// Kind 5's dialog (j.m held): what an HD texture pack is, that it is optional, the pack the game has and the ones dropped.
inline void SetupTexFill(Launcher::GlassFocus& F, Launcher::SetupView& v, const SetupJob& j)
{
    const std::string n = j.name;
    const int have = j.installed;
    const std::string off = "  Turn it off at any time in the game's menu: 3DS, HD textures.";
    if (j.screen == 0)
    {
        bool dropped = !j.packs.empty(), ready = false;
        for (const auto& p : j.packs) ready |= p->pictures > 0;
        F.dTitle = "HD Texture Pack For " + n;
        F.dMsg = "An HD texture pack swaps the game's textures for sharper ones made by fans.  It is optional: " + n + " plays as normal without one."
                 "  To add one, drag the pack's folder or zip file onto this window." + (have > 0 ? off : std::string());
        v.list.push_back({ have < 0 ? std::string("Looking for an installed pack") : have == 0 ? std::string("No HD texture pack installed") : "Installed: " + std::to_string(have) + " pictures", have < 0 ? 1 : have == 0 ? 0 : 2 });
        SetupPackRows(v, j);
        if (ready) { F.dItems.push_back("Add The Pack"); F.dPaths.push_back("#texadd"); }
        if (have > 0) { F.dItems.push_back("Remove The Installed Pack"); F.dPaths.push_back("#texremove"); }
        if (dropped) { F.dItems.push_back("Clear The Dropped Packs"); F.dPaths.push_back("#nopacks"); }
        F.dItems.push_back("Close"); F.dPaths.push_back("#close");
        return;
    }
    if (j.screen == 1)
    {
        F.dTitle = j.removing ? "Removing The HD Texture Pack" : "Adding The HD Texture Pack";
        F.dMsg = "A big pack takes a minute or two.";
        if (!j.removing)
        {
            int all = 0;
            for (const auto& p : j.packs) if (p->pictures > 0) all += p->pictures;
            SetupPackRows(v, j);
            v.progress = all > 0 ? std::min(0.99f, (float)j.packPictures / all) : 0.f;
            v.under = std::to_string(j.packPictures) + " of " + std::to_string(all) + " pictures";
        }
        F.dItems = { "Keep Using FullDex" }; F.dPaths = { "#hide" };
        return;
    }
    if (j.screen == 2)
    {
        if (j.removing) { F.dTitle = "HD Texture Pack Removed"; F.dMsg = n + " plays with its own textures again."; }
        else { F.dTitle = n + " Has Its HD Textures"; F.dMsg = "Added " + std::to_string(j.packPictures) + " pictures. You see them the next time you play " + n + "." + off; }
        F.dItems = { "Done" }; F.dPaths = { "#close" };
        return;
    }
    F.dTitle = "Couldn't Finish";
    F.dMsg = j.error;
    F.dItems = { "Try Again", "Close" };
    F.dPaths = { "#again", "#close" };
}

// What the dialog shows now (each frame while it is open): its title, words and rows, and the extras.
inline void SetupFill(Launcher::GlassFocus& F)
{
    SetupJob& j = SJ();
    if (j.screen == 0 && std::chrono::steady_clock::now() - j.lastScan > std::chrono::seconds(1)) SetupRefreshCards();
    std::lock_guard<std::mutex> l(j.m);
    Launcher::SetupView& v = Launcher::SetupShown();
    v = Launcher::SetupView();
    F.dItems.clear();
    F.dPaths.clear();
    if (j.kind == 5) { SetupTexFill(F, v, j); return; }
    // (Delete Native Build, from Game Options: the question first)
    if (j.kind == 6 && j.screen == 7)
    {
        const std::string nm = j.name;
        F.dTitle = "Delete " + nm + "'s Native Build?";
        F.dMsg = "FullDex goes back to playing " + nm + " in the emulator, as it did before it was built. Your save stays. Put On This PC builds it again whenever you like.";
        F.dItems = { "Delete Native Build", "Cancel" };
        F.dPaths = { "#deletenative", "#close" };
        return;
    }
    const std::string n = j.name;
    const bool sw = SetupForSwitch(j.kind), ios = j.kind == 3 || j.kind == 7, pc = j.kind == 6, phone9 = j.kind == 9, nat = j.kind == 4 || pc || j.kind == 7 || j.kind == 8 || phone9;
    if (j.screen != 4) v.steps = sw ? std::vector<std::string> { "Pick Where It Goes", "Build", "Done" }
                               : std::vector<std::string> { "Build", ios ? "Copy To Your iPhone" : pc ? "Done" : "Copy To Your Phone" };
    if (j.screen == 4)
    {
        F.dTitle = "Set Up " + n + " On A Windows PC";
        F.dMsg = SetupHowTo(n);
        F.dItems = { "OK" }; F.dPaths = { "#close" };
        return;
    }
    if (j.screen == 0)
    {
        v.step = 0;
        F.dTitle = "Put " + n + " On Your Switch";
        F.dMsg = nat ? "Take the SD card out of your Switch and put it in this PC: FullDex makes " + n + " a native Switch game from your own ROM and puts it on the card. It takes about 10 minutes."
                       + std::string(NativeIsEmerald(j.code) || (SetupHaveTools(j.appDir) && NativeHaveTools(j.appDir) && std::filesystem::is_directory(W(NativeWorkDir(j.appDir) + "/cache/wasm"))) ? ""
                                     : "  The first time, FullDex also downloads the tools it needs (about 800 MB).")
                     : "Take the SD card out of your Switch and put it in this PC: FullDex finds it and does the rest. It uses your own dump and takes 5 to 10 minutes."
                 + std::string(SetupHaveTools(j.appDir) ? "" : "  The first time, FullDex also downloads the Switch tools (about 90 MB).")
                 + (j.cards.empty() ? "  No SD card found yet: put it in and it shows up here." : "")
                 + "  Optional: drag an HD texture pack's folder or zip file onto this window to add it.";
        SetupPackRows(v, j);
        for (const SdCard& c : j.cards)
        {
            char t[200];
            snprintf(t, sizeof t, c.label.empty() ? "SD Card (%s)" : "%s (%s)", c.label.empty() ? c.root.c_str() : c.label.c_str(), c.root.c_str());
            F.dItems.push_back(t);
            F.dPaths.push_back("#card:" + c.root);
        }
        F.dItems.push_back("Save To A Folder Instead"); F.dPaths.push_back("#folder");
        if (!j.packs.empty()) { F.dItems.push_back("Remove The Texture Packs"); F.dPaths.push_back("#nopacks"); }
        F.dItems.push_back("Cancel"); F.dPaths.push_back("#close");
        return;
    }
    if (j.screen == 1)
    {
        v.step = sw ? 1 : 0;
        F.dTitle = sw ? "Building " + n + " For Your Switch" : pc ? "Building " + n + " For This PC" : ios ? "Building " + n + " For Your iPhone" : "Building " + n + " For Your Phone";
        F.dMsg = sw && !j.toFolder ? "Leave the SD card in. You can keep using FullDex: the game's options show how it is going."
                                   : "You can keep using FullDex: the game's options show how it is going.";
        if (!ios && !nat) F.dMsg += "  Optional: drag an HD texture pack's folder or zip file onto this window to add it.";
        auto row = [&](const std::string& t, int s) { v.list.push_back({ t, j.step > s ? 2 : j.step == s ? 1 : 0 }); };
        if (j.needTools) row(sw ? "Getting the Switch tools (once)" : "Getting the tools (once)", 0);
        row(nat ? "Building the game from your ROM" : "Building the game from your dump", 1);
        if (ios) row("Adding it to FullDex for iPhone", 3);
        if (pc) row("Making the PC program", 2);
        if (j.kind == 7) row("Making the iPhone program", 2);
        if (j.kind == 8) row("Making the phone program", 2);
        if (phone9) row("Making the 3D world", 2);
        if (sw)
        {
            row(nat ? "Making the Switch program" : "Making the shaders", 2);
            row(j.toFolder ? "Saving it in a folder" : "Copying it to the SD card (" + j.drive + ")", 3);
        }
        bool packs = false;
        for (const auto& p : j.packs) packs |= p->pictures != 0;
        if (packs && !ios && !nat) row("Adding the HD texture packs", 4);
        if (!ios) SetupPackRows(v, j);
        // (how far: each step's usual minutes, the one under way by its time so far)
        double packMb = 0;
        int packAll = 0;
        for (const auto& p : j.packs) if (p->pictures > 0) { packMb += p->bytes / 1048576.0; packAll += p->pictures; }
        double est[5] = { j.needTools ? 1.0 : 0.0, 3.5, sw ? 1.5 : 0.0, sw && !j.toFolder ? 1.5 : ios ? 0.5 : 0.3,
                          ios ? 0.0 : packMb / (sw && !j.toFolder ? 40.0 : 150.0) / 60.0 };
        if (nat) { est[0] = j.needTools ? 2.0 : 0.0; est[1] = j.needTools ? 7.0 : 5.0; est[2] = 2.5; est[3] = 0.2; }
        if (pc || j.kind == 7 || j.kind == 8) { est[0] = j.needTools ? 4.0 : 0.0; est[3] = j.kind == 7 ? 0.5 : 0.1; } // (the first time: the Windows kit as well, about 140 MB)
        if (phone9) { est[0] = j.needTools ? 1.0 : 0.0; est[1] = 0.3; est[2] = 3.0; est[3] = 0.1; } // (as Emerald for this PC)
        if (sw && nat && NativeIsEmerald(j.code)) { est[0] = j.needTools ? 1.0 : 0.0; est[1] = 0.3; est[2] = 3.0; est[3] = j.toFolder ? 0.1 : 0.5; } // (its 3D world is most of it)
        if (pc && NativeIsEmerald(j.code)) { est[0] = j.needTools ? 1.0 : 0.0; est[1] = 0.3; est[2] = 3.0; } // (the kit: about 25 MB) // (the first time: the Windows kit as well, about 140 MB)
        if (nat && (NativeIsHgss(j.code) || NativeIsPlat(j.code))) { est[1] = 2.5; est[2] = 0.3; } // (HeartGold / SoulSilver: one compile of the game's C, then the link) // (the first build downloads its compilers too)
        double total = 0, doneMin = 0;
        for (int s = 0; s < 5; s++) total += est[s];
        for (int s = 0; s < j.step && s < 5; s++) doneMin += est[s];
        const double inStep = std::chrono::duration<double>(std::chrono::steady_clock::now() - j.stepAt).count() / 60.0;
        // (the build's own count when it gives one, else its time so far)
        // (kind 4: the game's build counts only its longest part, its last two thirds; the Switch program's count is all of it)
        if (nat && j.step == 1 && j.total > 0) doneMin += est[1] * std::max(std::min(inStep / est[1], 0.33), std::min(0.97, 0.33 + 0.64 * j.done / j.total));
        else if (j.step == 1 && j.total > 0) doneMin += est[1] * std::min(0.97, (double)j.done / j.total);
        else if (nat && j.step == 2 && j.total > 0) doneMin += est[2] * std::min(0.97, (double)j.done / j.total);
        else if (j.step == 4 && packAll > 0) doneMin += est[4] * std::min(0.97, (double)j.packPictures / packAll);
        else if (j.step < 5) doneMin += std::min(inStep, est[j.step] * 0.95);
        v.progress = total > 0 ? (float)std::min(0.99, doneMin / total) : 0.f;
        const int left = std::max(1, (int)std::lround(total - doneMin));
        v.under = left <= 1 ? "About a minute left" : "About " + std::to_string(left) + " minutes left";
        F.dItems = { "Keep Using FullDex", "Stop" };
        F.dPaths = { "#hide", "#stop" };
        return;
    }
    if (j.screen == 2)
    {
        v.step = sw ? 2 : 1;
        if (sw && !j.toFolder)
        {
            F.dTitle = n + " Is On Your SD Card";
            if (nat) F.dMsg = "Now, on your Switch: put the SD card back in, open FullDex and play " + n + " as usual: it now runs as a native Switch game.";
            else F.dMsg = "Now, on your Switch: put the SD card back in, open FullDex and pick " + n + " in the 3DS Beta tab."
                     + (j.missing > 0 ? "  Also added " + std::to_string(j.missing) + " shaders your Switch found while you played, so those spots no longer stutter." : "")
                     + "  Next time you put the card in this PC, Put On My Switch picks up any new shaders."
                     + SetupPackDone(j);
            F.dItems = { "Done" }; F.dPaths = { "#close" };
        }
        else if (sw)
        {
            F.dTitle = n + " Is Ready For Your Switch";
            if (nat) F.dMsg = "Copy the folder " + NativeFolder(j.code) + " into /switch/ on your Switch's SD card.  Then open FullDex on your Switch and play " + n + " as usual: it now runs as a native Switch game.";
            else F.dMsg = "Copy the folder " + SetupFolderName(j.code) + " into /switch/ on your Switch's SD card (it has the game and your dump in it).  Then open FullDex on your Switch and pick " + n + " in the 3DS Beta tab."
                          + SetupPackDone(j);
            F.dItems = { "Open The Folder", "Done" }; F.dPaths = { "#open", "#close" };
        }
        else if (pc)
        {
            F.dTitle = n + " Is Ready On This PC";
            F.dMsg = "Play " + n + " as usual: it now runs as a native PC game.";
            F.dItems = { "Done" }; F.dPaths = { "#close" };
        }
        else if (ios)
        {
            F.dTitle = n + " For Your iPhone Is Ready";
            F.dMsg = "It is in the folder that opens: FullDex for iPhone (3DS games built in).ipa, FullDex for iPhone and iPad with the game built in."
                     "  Install it on your iPhone or iPad the way you installed FullDex, over the one you have: your games and saves stay."
                     "  Then " + n + " runs at full speed.";
            F.dItems = { "Open The Folder", "Done" }; F.dPaths = { "#open", "#close" };
        }
        else if (j.kind == 8)
        {
            F.dTitle = n + " For Your Phone Is Ready";
            F.dMsg = "Copy the folder " + NativeFolder(j.code) + " to your phone, into the same folder as your ROMs (USB cable, Google Drive, anything).  FullDex on your phone finds it by itself and the game runs at full speed.";
            F.dItems = { "Open The Folder", "Done" }; F.dPaths = { "#open", "#close" };
        }
        else
        {
            F.dTitle = n + " For Your Phone Is Ready";
            F.dMsg = "Copy " + (phone9 ? std::string("BPEE") : j.id) + ".so to your phone, into the same folder as your ROMs (USB cable, Google Drive, anything).  FullDex on your phone finds it by itself and the game runs at full speed."
                     + SetupPackDone(j)
                     + (j.packPictures > 0 ? "  Copy the folder " + j.id + "-hd-textures beside it: the game finds its HD textures there." : std::string());
            F.dItems = { "Open The Folder", "Done" }; F.dPaths = { "#open", "#close" };
        }
        return;
    }
    F.dTitle = "Couldn't Finish";
    F.dMsg = j.error + (sw && !j.toFolder ? "  Nothing else on your SD card was changed." : "");
    F.dItems = { "Try Again", "Close" };
    F.dPaths = { "#again", "#close" };
}

// A row chosen in the dialog: true while it stays open.
inline bool SetupPick(const std::string& pick)
{
    SetupJob& j = SJ();
    if (pick.rfind("#card:", 0) == 0) { SetupStart(pick.substr(6), false); return true; }
    if (pick == "#folder") { SetupStart("", true); return true; }
    if (pick == "#deletenative")
    {
        std::string dir;
        { std::lock_guard<std::mutex> l(j.m); dir = NativePcDir(j.appDir, j.code); j.open = false; j.told = true; }
        std::error_code ec;
        std::filesystem::remove_all(W(dir), ec); // (the native program and its own settings; the save is FullDex's, kept)
        return false;
    }
    if (pick == "#texadd") { SetupTexStart(false); return true; }
    if (pick == "#texremove") { SetupTexStart(true); return true; }
    if (pick == "#nopacks") { std::lock_guard<std::mutex> l(j.m); if (!j.running) j.packs.clear(); return true; }
    if (pick == "#hide") { std::lock_guard<std::mutex> l(j.m); j.open = false; return false; }
    if (pick == "#stop")
    {
        // (the build stopped: every process it started ended with it)
        std::lock_guard<std::mutex> l(j.m);
        if (j.running) { j.error = "Stopped. Nothing was finished."; if (j.job) TerminateJobObject(j.job, 1); }
        j.open = false;
        j.told = true;
        return false;
    }
    if (pick == "#open")
    {
        const std::string dir = !SetupForSwitch(j.kind) ? j.out : std::filesystem::u8path(j.out).parent_path().u8string();
        ShellExecuteW(nullptr, L"open", W(Slashes(dir)).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        return true;
    }
    if (pick == "#again")
    {
        int kind;
        {
            std::lock_guard<std::mutex> l(j.m);
            j.screen = SetupForSwitch(j.kind) || j.kind == 5 ? 0 : 1;
            j.error.clear();
            kind = j.kind;
        }
        if (!SetupForSwitch(kind) && kind != 5) SetupStart("", false);
        return true;
    }
    std::lock_guard<std::mutex> l(j.m);
    j.open = false;
    if (!j.running) j.told = true;
    return false;
}
