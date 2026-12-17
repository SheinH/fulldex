#!/bin/bash
# FullDex: the 3DS engine pieces for a release, all from the one pocket-native commit pinned in
# tools/3ds/engine.txt, each folder and archive stamped with it (engine-commit.txt), so a release
# can't ship new title profiles on an old engine again (1.9.2/1.9.3 did: #262, #264, #372).
#
#   tools/3ds/build_engine.sh <out dir>
#
# Needs:
#   POCKET_NATIVE_SRC   the pocket-native git repository (default ~/or/src/pocket-native)
#   BASE_LINUX_PROGRAM  a previous 3ds/program folder for Linux (tools/, licences, usumfix.so...): its
#                       files are kept, the program, 3dsrecomp and titles/ replaced
#   BASE_WIN_PROGRAM    the same for Windows (Pokemon ORAS.exe, SDL2.dll, tools/...)
#   BASE_BUILDER_LINUX  a previous FullDex Builder for Linux, unpacked (its tools/ folder)
#   SDL2_MINGW_LIB      where libSDL2.dll.a for mingw is (default ~/fulldex-sdl2-mingw/SDL2-2.30.9/x86_64-w64-mingw32/lib)
#   BASE_BUILDER_WIN    a previous FullDex Builder for Windows, unpacked (its tools/ folder)
#   DEVKITPRO           the Switch toolchain (default ~/xy/root/opt/devkitpro), for the Switch library
#   SWITCH_TARGET_JSON  the aarch64-nintendo-switch-libnx target file
# Any BASE_* left unset skips that piece. Cargo caches go in <out dir>/target-*.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
out="$(mkdir -p "$1" && cd "$1" && pwd)"
pin=$(awk 'NF && $1 !~ /^#/ {print $1; exit}' "$here/engine.txt")
[ ${#pin} -eq 40 ] || { echo "error: tools/3ds/engine.txt has no full commit hash"; exit 1; }
src_repo="${POCKET_NATIVE_SRC:-$HOME/or/src/pocket-native}"
src="$out/pocket-native-$pin"
if [ ! -d "$src" ]; then git -C "$src_repo" worktree add --detach "$src" "$pin" >/dev/null; fi
[ "$(git -C "$src" rev-parse HEAD)" = "$pin" ] || { echo "error: $src is not at $pin"; exit 1; }
[ -z "$(git -C "$src" status --porcelain --untracked-files=no)" ] || { echo "error: $src has changes"; exit 1; }
# (the workspace's vendored crates sit beside the source)
[ -e "$out/vendor" ] || ln -s "$(cd "$src_repo/.." && pwd)/vendor" "$out/vendor"
. "$HOME/.cargo/env" 2>/dev/null || true
stamp() { printf '%s\n' "$pin" > "$1/engine-commit.txt"; }
say() { echo "== $*"; }

titles() { # the games the folder already carries, their titles/<id> replaced with the pinned commit's
    local id
    for id in $(ls "$1/titles"); do
        [ -d "$src/titles/$id" ] || { echo "error: pocket-native $pin has no titles/$id"; exit 1; }
        rm -rf "$1/titles/$id"; cp -r "$src/titles/$id" "$1/titles/$id"
    done
}

if [ -n "${BASE_LINUX_PROGRAM:-}" ]; then
    say "Linux program (OpenGL ES, Vulkan) and 3dsrecomp"
    ( cd "$src" && cargo build --release -p pocket-native-windows --target-dir "$out/target-linux" -q \
      && cargo build --release -p pocket-native-windows --features vulkan --target-dir "$out/target-linux-vk" -q \
      && cargo build --release -p recomp3ds --bin 3dsrecomp --target-dir "$out/target-linux" -q )
    d="$out/linux-3ds-program"; rm -rf "$d"; cp -r "$BASE_LINUX_PROGRAM" "$d"
    rm -f "$d/usumfix.so" "$d/engine-commit.txt"   # (the add-on is FullDex's: build_all.sh builds it fresh)
    cp -f "$out/target-linux/release/omega-win" "$d/pokemon-oras"
    cp -f "$out/target-linux-vk/release/omega-win" "$d/pokemon-oras-vulkan"
    [ -d "$d/tools" ] && cp -f "$out/target-linux/release/3dsrecomp" "$d/tools/3dsrecomp"
    titles "$d"; stamp "$d"; ls -la "$d" | head -20
fi

if [ -n "${BASE_WIN_PROGRAM:-}" ]; then
    say "Windows program (OpenGL ES, Vulkan) and 3dsrecomp"
    t=x86_64-pc-windows-gnu
    # the SDL2 import library for mingw (SDL2-devel-<v>-mingw; the program ships SDL2.dll beside it)
    sdl_mingw="${SDL2_MINGW_LIB:-$HOME/fulldex-sdl2-mingw/SDL2-2.30.9/x86_64-w64-mingw32/lib}"
    [ -f "$sdl_mingw/libSDL2.dll.a" ] || { echo "error: no libSDL2.dll.a in $sdl_mingw (set SDL2_MINGW_LIB)" >&2; exit 1; }
    export CARGO_TARGET_X86_64_PC_WINDOWS_GNU_RUSTFLAGS="-L native=$sdl_mingw"
    ( cd "$src" && cargo build --release -p pocket-native-windows --target $t --target-dir "$out/target-win" -q \
      && cargo build --release -p pocket-native-windows --features vulkan --target $t --target-dir "$out/target-win-vk" -q \
      && cargo build --release -p recomp3ds --bin 3dsrecomp --target $t --target-dir "$out/target-win" -q )
    d="$out/windows-3ds-program"; rm -rf "$d"; cp -r "$BASE_WIN_PROGRAM" "$d"
    # (the add-on is FullDex's: build_all.sh puts a fresh one in front of the program's own SDL2.dll)
    if [ -f "$d/SDL2_real.dll" ]; then mv -f "$d/SDL2_real.dll" "$d/SDL2.dll"; fi
    rm -f "$d/engine-commit.txt"
    cp -f "$out/target-win/$t/release/omega-win.exe" "$d/Pokemon ORAS.exe"
    cp -f "$out/target-win-vk/$t/release/omega-win.exe" "$d/Pokemon ORAS (Vulkan).exe"
    [ -d "$d/tools" ] && cp -f "$out/target-win/$t/release/3dsrecomp.exe" "$d/tools/3dsrecomp.exe"
    titles "$d"; stamp "$d"; ls -la "$d" | head -20
fi

if [ -n "${BASE_BUILDER_LINUX:-}${BASE_BUILDER_WIN:-}" ]; then
    say "Switch engine library (deko3d)"
    export DEVKITPRO="${DEVKITPRO:-$HOME/xy/root/opt/devkitpro}" PATH="${DEVKITPRO:-$HOME/xy/root/opt/devkitpro}/devkitA64/bin:$PATH"
    json="${SWITCH_TARGET_JSON:-/mnt/c/Users/james/Documents/Pokemon Omega Ruby/omega-nx/targets/aarch64-nintendo-switch-libnx.json}"
    cp -f "$json" "$out/aarch64-nintendo-switch-libnx.json"
    flags="-march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE"
    ( cd "$src" && CC_aarch64_nintendo_switch_libnx=aarch64-none-elf-gcc AR_aarch64_nintendo_switch_libnx=aarch64-none-elf-ar \
      CFLAGS_aarch64_nintendo_switch_libnx="$flags -I$DEVKITPRO/libnx/include -I$DEVKITPRO/portlibs/switch/include" RUSTC_BOOTSTRAP=1 \
      cargo +1.97.0 build --release -Zbuild-std=std,panic_abort -Zjson-target-spec --target "$out/aarch64-nintendo-switch-libnx.json" \
      --target-dir "$out/target-nx" -p omega-nx --features deko -q )
    lib="$out/target-nx/aarch64-nintendo-switch-libnx/release/libomeganx.a"
    for pair in "linux:${BASE_BUILDER_LINUX:-}" "windows:${BASE_BUILDER_WIN:-}"; do
        os=${pair%%:*}; base=${pair#*:}; [ -n "$base" ] || continue
        say "FullDex Builder for $os"
        d="$out/builder-$os"; rm -rf "$d"; mkdir -p "$d"; cp -r "$base" "$d/tools"
        cp -f "$lib" "$d/tools/switch/lib/libomeganx.a"
        if [ "$os" = linux ]; then cp -f "$out/target-linux/release/3dsrecomp" "$d/tools/3dsrecomp"
        else cp -f "$out/target-win/x86_64-pc-windows-gnu/release/3dsrecomp.exe" "$d/tools/3dsrecomp.exe"; fi
        rm -rf "$d/tools/overrides"; mkdir -p "$d/tools/overrides"
        for t in "$src"/titles/*/overrides; do [ -d "$t" ] && cp -r "$t" "$d/tools/overrides/$(basename "$(dirname "$t")")"; done
        stamp "$d/tools"
    done
fi
say "done: everything from pocket-native $pin"
