#!/bin/bash
# FullDex 3DS Emulator: Play (Emulator) for the 3DS games on Windows and Linux.
# Builds Azahar's libretro core (a pinned release, with FullDex's free camera and cheats: patch_azahar.py) and the
# small player around it (main.cpp), into build-emu3ds/<target>/, the files that go in FullDex's 3ds/emulator folder.
#   emu3ds/build.sh windows|linux
# Needs: cmake, ninja, curl, python3; Windows: MinGW-w64 (sudo apt install g++-mingw-w64-x86-64-posix) and SDL2's
# MinGW package (tools/pc/build_all.sh fetches it into build-pc-deps); Linux: libsdl2-dev and a C++20 compiler.
# GPL v3, as FullDex and Azahar.
set -euo pipefail
HERE="$(cd "$(dirname "$0")/.." && pwd)"
TARGET="${1:-}"
AZAHAR_VERSION=2127.1.1
AZAHAR_URL="https://github.com/azahar-emu/azahar/releases/download/$AZAHAR_VERSION/azahar-unified-source-$AZAHAR_VERSION.tar.xz"
SDL_VERSION=2.30.9
WORK="$HERE/build-emu3ds"
OUT="$WORK/$TARGET"
say() { printf '\n== %s\n' "$*"; }
fail() { printf '\nerror: %s\n' "$*" >&2; exit 1; }
case "$TARGET" in windows|linux) ;; *) fail "which? emu3ds/build.sh windows|linux" ;; esac
mkdir -p "$WORK" "$OUT"

# Azahar's source, once, checked against the release's own checksum
SRC="$WORK/azahar-$AZAHAR_VERSION"
if [ ! -d "$SRC" ]; then
    say "Azahar $AZAHAR_VERSION's source"
    curl -fsSL -o "$WORK/azahar.tar.xz" "$AZAHAR_URL"
    curl -fsSL -o "$WORK/azahar.tar.xz.sha256sum" "$AZAHAR_URL.sha256sum"
    (cd "$WORK" && echo "$(cut -d' ' -f1 azahar.tar.xz.sha256sum)  azahar.tar.xz" | sha256sum -c --quiet) ||
        fail "Azahar's source does not match its checksum"
    mkdir -p "$SRC" && tar -xJf "$WORK/azahar.tar.xz" -C "$SRC" --strip-components=1
fi
python3 "$HERE/emu3ds/patch_azahar.py" "$SRC" # (FullDex's changes: only what is not changed yet)

if [ "$TARGET" = windows ]; then
    SDL_ROOT="$HERE/build-pc-deps/SDL2-$SDL_VERSION/x86_64-w64-mingw32"
    [ -f "$SDL_ROOT/include/SDL2/SDL.h" ] || fail "SDL2's MinGW package is not in build-pc-deps: run tools/pc/build_all.sh windows first"
    cat > "$WORK/mingw.cmake" <<T
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)
set(CMAKE_C_COMPILER x86_64-w64-mingw32-gcc-posix)
set(CMAKE_CXX_COMPILER x86_64-w64-mingw32-g++-posix)
set(CMAKE_RC_COMPILER x86_64-w64-mingw32-windres)
set(CMAKE_FIND_ROOT_PATH /usr/x86_64-w64-mingw32)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
T
    say "Azahar's core for Windows"
    cmake -S "$SRC" -B "$WORK/core-windows" -G Ninja -DCMAKE_TOOLCHAIN_FILE="$WORK/mingw.cmake" -DCMAKE_BUILD_TYPE=Release \
          -DENABLE_LIBRETRO=ON -DFULLDEX_FREECAM=ON -DENABLE_LTO=OFF -DENABLE_TESTS=OFF >/dev/null
    cmake --build "$WORK/core-windows" --target citra_libretro -j "$(( $(nproc) > 2 ? $(nproc) / 2 : 1 ))"
    DLL="$(find "$WORK/core-windows" -name azahar_libretro.dll | head -1)"
    x86_64-w64-mingw32-strip -s "$DLL" -o "$OUT/azahar_libretro.dll"
    say "The player for Windows (with FullDex's menu, from frontend/)"
    PW="$WORK/player-windows"; mkdir -p "$PW"
    CXX="x86_64-w64-mingw32-g++-posix -std=c++17 -O2 -DSDL_MAIN_HANDLED -I$HERE/emu3ds -I$HERE/frontend -I$SDL_ROOT/include/SDL2"
    $CXX -c "$HERE/emu3ds/glass_impl.cpp" -o "$PW/glass.o"
    $CXX -c "$HERE/frontend/launcher_cjk.cpp" -o "$PW/cjk.o"
    $CXX -c "$HERE/emu3ds/main.cpp" -o "$PW/main.o"
    # (Vulkan for the core, read back into the player's frame: hw_vk.c, PokeDaisy's)
    x86_64-w64-mingw32-gcc-posix -O2 -I"$HERE/emu3ds" -I"$SRC/externals/vulkan-headers/include" -I$SDL_ROOT/include/SDL2 -c "$HERE/emu3ds/hw_vk.c" -o "$PW/hw_vk.o"
    x86_64-w64-mingw32-g++-posix "$PW/main.o" "$PW/glass.o" "$PW/cjk.o" "$PW/hw_vk.o" -o "$OUT/FullDex 3DS Emulator.exe" \
        "$SDL_ROOT/lib/libSDL2.dll.a" -lopengl32 -static -mwindows
    cp "$SDL_ROOT/bin/SDL2.dll" "$OUT/"
    # (the core's own runtime: libstdc++ and friends are linked in statically by mingw's -posix build only when asked)
    for dep in libstdc++-6.dll libgcc_s_seh-1.dll libwinpthread-1.dll; do
        if x86_64-w64-mingw32-objdump -p "$OUT/azahar_libretro.dll" | grep -q "DLL Name: $dep"; then
            cp "$(x86_64-w64-mingw32-g++-posix -print-file-name=$dep)" "$OUT/" 2>/dev/null ||
            cp "$(find /usr/lib/gcc/x86_64-w64-mingw32 /usr/x86_64-w64-mingw32 -name $dep | head -1)" "$OUT/"
        fi
    done
else
    say "Azahar's core for Linux"
    cmake -S "$SRC" -B "$WORK/core-linux" -G Ninja -DCMAKE_BUILD_TYPE=Release \
          -DENABLE_LIBRETRO=ON -DFULLDEX_FREECAM=ON -DENABLE_LTO=OFF -DENABLE_TESTS=OFF >/dev/null
    cmake --build "$WORK/core-linux" --target citra_libretro -j "$(( $(nproc) > 2 ? $(nproc) / 2 : 1 ))"
    SO="$(find "$WORK/core-linux" -name azahar_libretro.so | head -1)"
    strip -s "$SO" -o "$OUT/azahar_libretro.so"
    say "The player for Linux (with FullDex's menu, from frontend/)"
    PL="$WORK/player-linux"; mkdir -p "$PL"
    CXX="g++ -std=c++17 -O2 -I$HERE/emu3ds -I$HERE/frontend $(sdl2-config --cflags)"
    $CXX -c "$HERE/emu3ds/glass_impl.cpp" -o "$PL/glass.o"
    $CXX -c "$HERE/frontend/launcher_cjk.cpp" -o "$PL/cjk.o"
    $CXX -c "$HERE/emu3ds/main.cpp" -o "$PL/main.o"
    gcc -O2 -I"$HERE/emu3ds" -I"$SRC/externals/vulkan-headers/include" $(sdl2-config --cflags) -c "$HERE/emu3ds/hw_vk.c" -o "$PL/hw_vk.o"
    g++ "$PL/main.o" "$PL/glass.o" "$PL/cjk.o" "$PL/hw_vk.o" -o "$OUT/fulldex-3ds-emulator" $(sdl2-config --libs) -lGL -ldl -lpthread -Wl,-rpath,'$ORIGIN'
fi
cp "$SRC/LICENSE.txt" "$OUT/LICENSE-Azahar.txt"
say "Done: $OUT (FullDex's 3ds/emulator folder)"
ls -la "$OUT"
