#!/usr/bin/env bash
# Builds the Android all-games app: one APK for every game (Pokemon Black, White, Black 2,
# White 2, SoulSilver, HeartGold and Platinum) with the PC program's game list
# (frontend/pc_launcher.cpp). The first time it starts, the player picks the folder with their
# ROMs (Android's folder picker); the saves go in a saves folder inside it.
#
#   tools/android/build_all.sh your-soulsilver-us.nds
#
# As for the PC and Switch all-games downloads, the SoulSilver ROM is only read for the
# addresses in SoulSilver and HeartGold's tables, and the Black games' function tables come from
# the decompilations' symbol files: the APK holds nothing of the games.
#
# The result: build-android-dist/pokemon-ds-wide-android.apk, for arm64-v8a (phones, tablets and
# handhelds) and x86_64 (the Android emulator on a PC). SSR_ANDROID_ABIS="arm64-v8a" makes a
# phone-only one.
#
# Needs Linux or WSL2 (Ubuntu 24.04) with git, CMake, Ninja, Python 3, curl, zip, a JDK (17) and
# Pillow (python3-pil), and the Android SDK in $ANDROID_SDK (default ~/android-sdk) with
# build-tools;34.0.0, platforms;android-34 and ndk;27.2.12479018. SDL2's source is fetched once
# into build-android-deps/ and checked against its known checksum (the same SDL2 as the setup
# program's Android build). Options:
#   SSR_ANDROID_ICON=icon.png   the app's icon (any picture; default the setup program's)
#   SSR_PC_ART=folder           pictures for the game list, built into the app (IREO.jpg ...,
#                               named as for the PC download's icons/ folder)
#   SSR_ANDROID_KEY=key.json    the signing key, made on the first build: keep it, as Android
#                               only installs an update over an app signed with the same key
#                               (default ~/.config/pokemon-ds-wide/android-signing-key.json)
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$HERE"
ROM="${1:-}"
SDK="${ANDROID_SDK:-$HOME/android-sdk}"
NDK="$SDK/ndk/27.2.12479018"
BT="$SDK/build-tools/34.0.0"
JAR="$SDK/platforms/android-34/android.jar"
ABIS="${SSR_ANDROID_ABIS:-arm64-v8a x86_64}"
KEY="${SSR_ANDROID_KEY:-$HOME/.config/pokemon-ds-wide/android-signing-key.json}"
ICON="${SSR_ANDROID_ICON:-$HERE/tools/appimage/ssrecomp-setup.png}"
ART="${SSR_PC_ART:-}"
BW2_DECOMP=https://github.com/fuddlesworth/pokebw2.git
BW2_COMMIT=753b3fd97683fc619bb98b52e7276afac3d5e32f
W2_COMMIT=be2c125a700c23702ba1c5a4ef63e0e970bcc87a
BW1_DECOMP=https://github.com/Project-Holon/aletheia.git
BW1_COMMIT=0d05b6ccc61fcea090d8318a00af9f1634810e18
SDL_NAME=SDL2-2.32.10
SDL_URL="https://github.com/libsdl-org/SDL/releases/download/release-2.32.10/$SDL_NAME.tar.gz"
SDL_SHA256=5f5993c530f084535c65a6879e9b26ad441169b3e25d789d83287040a9ca5165
PLATFORM=android-24   # Android 7.0 and later

say() { printf '\n== %s\n' "$*"; }
fail() { printf '\nerror: %s\n' "$*" >&2; exit 1; }
# The DS games played natively (Black and White: eidos's host; each game's own code comes from the player's PC, Put On
# My Phone): SSR_ANDROID_DS_KIT names ios-native-ds-kit.tar.xz or the folder it unpacks to. Not given: the kit on
# the draft release mac-build-inputs, as the iPhone's build takes it (gh, signed in); without it the emulator plays
# Black and White.
KITDS=""
DSKIT_SRC="${SSR_ANDROID_DS_KIT:-}"
if [ -z "$DSKIT_SRC" ] && command -v gh >/dev/null 2>&1; then
    mkdir -p "$HERE/build-android-ds-kit"
    if gh release download mac-build-inputs -R mamesj/fulldex -p ios-native-ds-kit.tar.xz -D "$HERE/build-android-ds-kit" --clobber >/dev/null 2>&1; then
        DSKIT_SRC="$HERE/build-android-ds-kit/ios-native-ds-kit.tar.xz"
    fi
fi
if [ -n "$DSKIT_SRC" ] && [ -d "$DSKIT_SRC" ]; then
    KITDS="$(cd "$DSKIT_SRC" && pwd)"
elif [ -n "$DSKIT_SRC" ]; then
    [ -f "$DSKIT_SRC" ] || fail "SSR_ANDROID_DS_KIT: no $DSKIT_SRC"
    rm -rf "$HERE/build-android-ds-kit/unpacked"; mkdir -p "$HERE/build-android-ds-kit/unpacked"
    tar -xJf "$DSKIT_SRC" -C "$HERE/build-android-ds-kit/unpacked"
    KITDS="$HERE/build-android-ds-kit/unpacked/ios-native-ds-kit"
fi
# (FullDex's changes to the kit's host, until the kit carries them: tools/ios/native_ds/kit-patches, as the iPhone's build)
if [ -n "$KITDS" ]; then
    for p in "$HERE"/tools/ios/native_ds/kit-patches/*.patch; do
        [ -f "$p" ] || continue
        patch -d "$KITDS" -p1 -R --dry-run -s -f < "$p" >/dev/null 2>&1 && continue   # (applied already: a kit folder kept)
        patch -d "$KITDS" -p1 -s -f < "$p" || fail "the native DS kit: $p does not apply"
    done
fi
if [ -n "$KITDS" ]; then echo "Native Black and White: the kit in $KITDS"; else echo "Native Black and White: no kit (SSR_ANDROID_DS_KIT), the emulator plays them"; fi

[ -n "$ROM" ] || fail "give your SoulSilver ROM (US): tools/android/build_all.sh your-soulsilver-us.nds"
[ -f "$ROM" ] || fail "no such file: $ROM"
[ "$(dd if="$ROM" bs=1 skip=12 count=4 2>/dev/null)" = IPGE ] ||
    fail "$ROM is not Pokemon SoulSilver (US, game code IPGE): the tables are made from it"
ROM="$(cd "$(dirname "$ROM")" && pwd)/$(basename "$ROM")"
for tool in git cmake ninja python3 curl zip javac; do
    command -v "$tool" >/dev/null || fail "$tool is not installed (Ubuntu: sudo apt install git cmake ninja-build python3 curl zip openjdk-17-jdk-headless)"
done
python3 -c 'import PIL' 2>/dev/null || fail "Pillow is not installed (Ubuntu: sudo apt install python3-pil)"
[ -f "$NDK/build/cmake/android.toolchain.cmake" ] || fail "the NDK is not in $NDK (sdkmanager --install 'ndk;27.2.12479018')"
[ -x "$BT/aapt2" ] || fail "build-tools 34.0.0 are not in $SDK (sdkmanager --install 'build-tools;34.0.0')"
[ -f "$JAR" ] || fail "platform 34 is not in $SDK (sdkmanager --install 'platforms;android-34')"
[ -f "$ICON" ] || fail "SSR_ANDROID_ICON: no such file: $ICON"
[ -z "$ART" ] || [ -d "$ART" ] || fail "SSR_PC_ART: no such folder: $ART"
[ -z "$ART" ] || ART="$(realpath "$ART")"

# The symbol files of a decompilation at a fixed version, without the rest of it.
fetch_symbols() { # dir url commit paths...
    local dir="$1" url="$2" commit="$3"
    shift 3
    if [ ! -d "$dir/.git" ]; then
        git init -q "$dir"
        git -C "$dir" remote add origin "$url"
    fi
    git -C "$dir" sparse-checkout set --no-cone "$@"
    git -C "$dir" fetch -q --depth 1 --filter=blob:none origin "$commit"
    git -C "$dir" checkout -q --force FETCH_HEAD
}

# SoulSilver and HeartGold's tables (addresses only) and the function tables, as for the PC
# download (tools/pc/build_all.sh).
if [ ! -f gen/sources.cmake ]; then
    say "SoulSilver's tables, from $ROM"
    python3 tools/recomp.py --rom "$ROM" --layout layouts/soulsilver-us.json melonDS/src gen
    python3 tools/apps.py --layout layouts/soulsilver-us.json gen
fi
python3 tools/soulsilver/tables_only.py gen build-gen-tables
FUNCS="$HERE/build-android-data/funcs"
rm -rf "$FUNCS"
mkdir -p "$FUNCS"
say "The function tables, from the decompilations' symbol files"
fetch_symbols build-decomp-pokebw2 "$BW2_DECOMP" "$BW2_COMMIT" \
    '/config/b2_us/arm9/symbols.txt' '/config/b2_us/arm9/*/symbols.txt' '/config/b2_us/arm9/overlays/*/symbols.txt'
fetch_symbols build-decomp-pokew2 "$BW2_DECOMP" "$W2_COMMIT" \
    '/config/w2_us/arm9/symbols.txt' '/config/w2_us/arm9/*/symbols.txt' '/config/w2_us/arm9/overlays/*/symbols.txt'
fetch_symbols build-decomp-aletheia "$BW1_DECOMP" "$BW1_COMMIT" '/layout/function_addrs.tsv'
python3 tools/bw2/funcmap.py build-decomp-pokebw2/config/b2_us/arm9 - "$FUNCS/IREO.txt"
python3 tools/bw2/funcmap.py build-decomp-pokew2/config/w2_us/arm9 - "$FUNCS/IRDO.txt"
python3 tools/bw1/funcmap.py build-decomp-aletheia/layout/function_addrs.tsv - "$FUNCS/IRBO.txt"
python3 tools/bw1/funcmap.py build-decomp-aletheia/layout/function_addrs.tsv - "$FUNCS/IRAO.txt" --white
cp tools/platinum/CPUE.txt "$FUNCS/CPUE.txt"
cp tools/platinum/ADAE.txt "$FUNCS/ADAE.txt" # Diamond: Platinum's names (tools/port_family.py)
# The other languages' tables (tools/versions: Spanish White, Platinum, ...), from the English ones.
python3 tools/shift_table.py --all "$FUNCS"
cp tools/regions/*.txt "$FUNCS/"
python3 tools/regions/package_profiles.py --funcs "$FUNCS" --portable "$HERE/build-gen-tables/rc_portable.cpp"

DEPS="$HERE/build-android-deps"
if [ ! -f "$DEPS/$SDL_NAME/CMakeLists.txt" ]; then
    say "$SDL_NAME's source"
    mkdir -p "$DEPS"
    curl -fsSL -o "$DEPS/$SDL_NAME.tar.gz" "$SDL_URL"
    if command -v sha256sum >/dev/null 2>&1; then
        [ "$(sha256sum "$DEPS/$SDL_NAME.tar.gz" | cut -d' ' -f1)" = "$SDL_SHA256" ]
    else
        [ "$(shasum -a 256 "$DEPS/$SDL_NAME.tar.gz" | cut -d' ' -f1)" = "$SDL_SHA256" ]
    fi ||
        fail "SDL2's source does not match its checksum: $DEPS/$SDL_NAME.tar.gz"
    tar -xzf "$DEPS/$SDL_NAME.tar.gz" -C "$DEPS"
fi

# The launcher's online parts, when given: the Hub (cloud saves, moving Pokemon), the theme Gallery's
# relay and the Google sign-in client for cloud saves (a file of two lines; never in the repository).
ONLINE=()
[ "${SSR_POKEMON_HUB:-}" = ON ] && ONLINE+=(-DSSR_POKEMON_HUB=ON)
[ -n "${FULLDEX_RELAY_URL:-}" ] && ONLINE+=(-DFULLDEX_RELAY_URL="$FULLDEX_RELAY_URL")
[ -n "${FULLDEX_GOOGLE_CLIENT_FILE:-}" ] && ONLINE+=(-DFULLDEX_GOOGLE_CLIENT_FILE="$FULLDEX_GOOGLE_CLIENT_FILE")
case "$(uname -s)" in
    Darwin) NDK_HOST=darwin-x86_64 ;; # (a universal build: Apple silicon too)
    *) NDK_HOST=linux-x86_64 ;;
esac
STRIP="$NDK/toolchains/llvm/prebuilt/$NDK_HOST/bin/llvm-strip"
FILES=()
for abi in $ABIS; do
    ARGS=(-G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE="$NDK/build/cmake/android.toolchain.cmake"
          -DANDROID_ABI="$abi" -DANDROID_PLATFORM="$PLATFORM" -DANDROID_SUPPORT_FLEXIBLE_PAGE_SIZES=ON
          -DCMAKE_SHARED_LINKER_FLAGS="-Wl,-z,max-page-size=16384 -Wl,-z,common-page-size=16384")
    SDL_PREFIX="$DEPS/sdl2-$abi"
    # Reconfigure cached SDL builds too: older cached libraries can still be 4 KB aligned.
    say "SDL2 for Android ($abi)"
    cmake -S "$DEPS/$SDL_NAME" -B "$DEPS/build-sdl2-$abi" "${ARGS[@]}" -DCMAKE_INSTALL_PREFIX="$SDL_PREFIX" \
            -DSDL_STATIC=OFF -DSDL_TEST=OFF >/dev/null
    ninja -C "$DEPS/build-sdl2-$abi" install >/dev/null
    say "Compiling for Android ($abi)"
    # The JIT for every game, no libpng (screenshots are for tests), WORLD ON GPU through
    # OpenGL ES 3.2 (SSR_GPU3D: melonDS/src/GPU3D_WideGpu_GL.cpp; a phone that cannot do it
    # draws the world with the processor as before), and on x86_64 SSE rather than the
    # building machine's AVX2.
    # (Black and White played natively: the native DS kit, KITDS above)
    DSKIT=(-DSSR_ANDROID_DS_KIT="$KITDS")
    cmake -S . -B "build-android-all-$abi" "${ARGS[@]}" ${DSKIT[@]+"${DSKIT[@]}"} -DSDL2_DIR="$SDL_PREFIX/lib/cmake/SDL2" \
        -DSSR_JIT=ON -DSSR_PC_ALL_GAMES=ON -DSSR_PNG=OFF -DSSR_GPU3D=ON -DSSR_PORTABLE_X86=ON \
        -DSSR_GENERATED_DIR="$HERE/build-gen-tables" -DSSR_PC_ART="$ART" -DSSR_GBA_DIR="${SSR_GBA_DIR:-}" ${ONLINE[@]+"${ONLINE[@]}"} >/dev/null
    ninja -C "build-android-all-$abi" ssrecomp
    mkdir -p "build-android-dist/lib/$abi"
    "$STRIP" -o "build-android-dist/lib/$abi/libmain.so" "build-android-all-$abi/libmain.so"
    "$STRIP" -o "build-android-dist/lib/$abi/libSDL2.so" "$SDL_PREFIX/lib/libSDL2.so"
    # The source-built host isolates the native menu's shims in its own library.
    if [ -n "$KITDS" ] && [ -f "$KITDS/host.cmake" ]; then
        "$STRIP" -o "build-android-dist/lib/$abi/libfulldex_eidos.so" "build-android-all-$abi/android-native-ds/libfulldex_eidos.so"
        FILES+=("lib/$abi/libfulldex_eidos.so=build-android-dist/lib/$abi/libfulldex_eidos.so")
    fi
    FILES+=("lib/$abi/libSDL2.so=build-android-dist/lib/$abi/libSDL2.so" "lib/$abi/libmain.so=build-android-dist/lib/$abi/libmain.so")
done
for f in "$FUNCS"/*.txt; do FILES+=("assets/funcs/$(basename "$f")=$f"); done
# The licences: this program's (GPL-3) and, with the GBA games built in, mGBA's (MPL-2.0).
FILES+=("assets/LICENSE.txt=$HERE/LICENSE")
FILES+=("assets/LICENSE-Noto.txt=$HERE/LICENSE-Noto.txt")
FILES+=("assets/FONT-LICENSES.txt=$HERE/frontend/fonts/FONT-LICENSES.txt")
GBA_WORK="${GBAW_WORK:-$HOME/pokemon-gba-wide}"
if [ -n "${SSR_GBA_DIR:-}" ]; then
    [ -f "$GBA_WORK/mgba/LICENSE" ] || fail "no mGBA in $GBA_WORK (Pokemon GBA Widescreen's setup.sh makes it; GBAW_WORK if elsewhere)"
    FILES+=("assets/LICENSE-mGBA.txt=$GBA_WORK/mgba/LICENSE")
fi

# Pokemon Omega Ruby and Alpha Sapphire inside the app (SSR_3DS_ANDROID_KIT: the Omega Ruby
# project's builds/android/embed folder, see its README.txt): the game, the phone's compiler that
# turns the player's own dump into game code (lib/arm64-v8a), the compiler's headers and each
# game's settings (assets/cc, assets/titles), and its Java code. arm64 only; without it, or on
# another kind of phone, FullDex simply lists no 3DS games. Never a dump or game code.
KIT="${SSR_3DS_ANDROID_KIT:-}"
KIT_JAVA=()
if [ -n "$KIT" ]; then
    for need in jniLibs/arm64-v8a/libpocketnative.so assets/cc assets/titles java/io/github/mamesj/omeganx/Oras.java AndroidManifest-snippet.xml; do
        [ -e "$KIT/$need" ] || fail "the Omega Ruby kit in $KIT has no $need"
    done
    { python3 tools/3ds/check_engine.py "$KIT" || { [ "${FULLDEX_RELEASE:-}" = 1 ] && fail "the Android 3DS kit is not from the engine pinned in tools/3ds/engine.txt"; echo "warning: the 3DS engine kit is not the one pinned in tools/3ds/engine.txt (fine for a test build, not for a release)"; }; }
    for f in "$KIT"/jniLibs/arm64-v8a/*.so; do FILES+=("lib/arm64-v8a/$(basename "$f")=$f"); done
    while IFS= read -r -d '' f; do FILES+=("assets/${f#"$KIT/assets/"}=$f"); done < <(find "$KIT/assets/cc" "$KIT/assets/titles" -type f -print0 | sort -z)
    while IFS= read -r -d '' f; do KIT_JAVA+=("$f"); done < <(find "$KIT/java" tools/android/n3ds/java tools/android/n3ds/airx -name '*.java' -print0 | sort -z)
    echo "3DS: Omega Ruby / Alpha Sapphire kit from $KIT"
fi

say "The app around it: manifest, icon, SDL's Java code and the app's own"
W="$HERE/build-android-dist/skeleton"
rm -rf "$W"
mkdir -p "$W/classes" "$W/dex"
# The manifest (SSR_ANDROID_MANIFEST for another, e.g. a test app's), with the kit's part merged in.
MANIFEST="${SSR_ANDROID_MANIFEST:-tools/android/allgames/AndroidManifest.xml}"
if [ -n "$KIT" ]; then
    for i in "${!FILES[@]}"; do
        if [[ "${FILES[i]}" == lib/arm64-v8a/libpocketnative.so=* ]]; then
            python3 tools/android/n3ds/dialogue.py "${FILES[i]#*=}" "$W/libpocketnative.so"
            FILES[i]="lib/arm64-v8a/libpocketnative.so=$W/libpocketnative.so"
        fi
    done
    # Keep the external kit unchanged. Both graphics activities share this base.
    for i in "${!KIT_JAVA[@]}"; do
        if [[ "${KIT_JAVA[i]}" == */omeganx/GameActivity.java ]]; then
            python3 - "${KIT_JAVA[i]}" "$W/GameActivity.java" <<'PY'
import pathlib, re, sys
src = pathlib.Path(sys.argv[1]).read_text()
src, n = re.subn(r'(\bclass\s+GameActivity\s+extends\s+)(?:android\.app\.)?NativeActivity\b',
                 r'\1UltraSunActivity', src)
if n != 1:
    sys.exit("Unrecognized 3DS kit GameActivity base class")
pathlib.Path(sys.argv[2]).write_text(src)
PY
            KIT_JAVA[i]="$W/GameActivity.java"
        fi
    done
    python3 - "$MANIFEST" "$KIT/AndroidManifest-snippet.xml" "$W/AndroidManifest.xml" <<'PY'
import re, sys
app = open(sys.argv[1], encoding='utf-8').read()
snip = open(sys.argv[2], encoding='utf-8').read()
out = sys.argv[3]
snip = re.sub(r'<!--.*?-->', '', snip, flags=re.S)
tops = ''
for m in re.finditer(r'<uses-(?:feature|permission)\b[^>]*/>', snip):
    tag = m.group(0)
    key = re.search(r'android:(?:name|glEsVersion)="([^"]+)"', tag).group(1)
    if key not in app:   # (the app's own line wins if it has one)
        tops += '    ' + tag + '\n'
inner = snip[snip.index('<activity'):]
assert app.count('<application') == 1 and app.count('</application>') == 1 and 'extractNativeLibs="true"' in app
app = app.replace('    <application', tops + '    <application', 1)
app = app.replace('</application>', inner.strip() + '\n    </application>', 1)
open(out, 'w', encoding='utf-8').write(app)
PY
    MANIFEST="$W/AndroidManifest.xml"
fi
RENAME=()
[ -n "${SSR_ANDROID_PACKAGE:-}" ] && RENAME=(--rename-manifest-package "$SSR_ANDROID_PACKAGE")
BUILD_EPOCH="$(date +%s)"
printf '%s\n' "$BUILD_EPOCH" > "$HERE/build-android-dist/fulldex-build-id.txt"
FDV="$(sed -n 's/^#define FULLDEX_VERSION "\(.*\)"/\1/p' frontend/version.h | head -1)"
printf 'package io.github.mamesj.pokemonds; final class BuildInfo { static final long BUILT_AT = %s000L; static final String VERSION = "%s"; }\n' "$BUILD_EPOCH" "$FDV" > "$W/BuildInfo.java"
# The icon: the picture as it is for Android 7 and older, and an adaptive icon for Android 8 on
# (mipmap-anydpi-v26), whose launchers cut it to their own shape (a circle on a Pixel). Without
# one, the square picture was shrunk inside a white circle. Its one layer is the picture at 70% of
# the layer's width with its edges carried outwards, so the shape is filled and the middle of the
# picture is what shows (SSR_ANDROID_ICON_FILL to change the 70%).
for d in mdpi:48:108 hdpi:72:162 xhdpi:96:216 xxhdpi:144:324 xxxhdpi:192:432; do
    IFS=: read -r dens legacy layer <<< "$d"
    mkdir -p "$W/res/mipmap-$dens"
    python3 - "$ICON" "$W/res/mipmap-$dens" "$legacy" "$layer" "${SSR_ANDROID_ICON_FILL:-0.7}" <<'PY'
import sys
from PIL import Image
src, out, legacy, layer, fill = sys.argv[1], sys.argv[2], int(sys.argv[3]), int(sys.argv[4]), float(sys.argv[5])
im = Image.open(src).convert('RGB')
side = min(im.size)   # the middle square of the picture
im = im.crop(((im.width - side) // 2, (im.height - side) // 2, (im.width + side) // 2, (im.height + side) // 2))
im.resize((legacy, legacy), Image.LANCZOS).save(out + '/ic_launcher.png', optimize=True)
s = max(1, round(layer * fill))
# (Its outer 4% left out: a picture's own rounded corners or border would be carried outwards.)
i = side * 4 // 100
pic = im.crop((i, i, side - i, side - i)).resize((s, s), Image.LANCZOS)
o = (layer - s) // 2
bg = Image.new('RGB', (layer, layer))
# The edges carried outwards: each row's end pixels to the sides, then the top and bottom rows.
for y in range(s):
    bg.paste(pic.getpixel((0, y)), (0, o + y, o, o + y + 1))
    bg.paste(pic.getpixel((s - 1, y)), (o + s, o + y, layer, o + y + 1))
bg.paste(pic, (o, o))
top, bottom = bg.crop((0, o, layer, o + 1)), bg.crop((0, o + s - 1, layer, o + s))
for y in range(o):
    bg.paste(top, (0, y))
for y in range(o + s, layer):
    bg.paste(bottom, (0, y))
bg.save(out + '/ic_launcher_background.png', optimize=True)
PY
done
mkdir -p "$W/res/mipmap-anydpi-v26"
cat > "$W/res/mipmap-anydpi-v26/ic_launcher.xml" <<'XML'
<?xml version="1.0" encoding="utf-8"?>
<adaptive-icon xmlns:android="http://schemas.android.com/apk/res/android">
    <background android:drawable="@mipmap/ic_launcher_background" />
    <foreground android:drawable="@android:color/transparent" />
</adaptive-icon>
XML
"$BT/aapt2" compile --dir "$W/res" -o "$W/res.zip"
FDC=$(echo "$FDV" | awk -F. '{ printf "%d", $1 * 10000 + $2 * 100 + $3 }')
"$BT/aapt2" link -o "$W/base.apk" -I "$JAR" --manifest "$MANIFEST" --version-name "$FDV" --version-code "$FDC" --replace-version ${RENAME[@]+"${RENAME[@]}"} \
    --min-sdk-version 24 --target-sdk-version 34 "$W/res.zip"
javac -nowarn --release 11 -cp "$JAR" -d "$W/classes" \
    "$W/BuildInfo.java" $(find "$DEPS/$SDL_NAME/android-project/app/src/main/java" tools/android/allgames/java -name '*.java') ${KIT_JAVA[@]+"${KIT_JAVA[@]}"} 2>&1
[ -f "$W/classes/io/github/mamesj/pokemonds/GameActivity.class" ] || fail "the app's Java code did not compile"
[ -z "$KIT" ] || [ -f "$W/classes/io/github/mamesj/omeganx/FullDex3ds.class" ] || fail "the 3DS kit's Java code did not compile"
"$BT/d8" --release --min-api 24 --lib "$JAR" --output "$W/dex" $(find "$W/classes" -name '*.class')
(cd "$W/dex" && zip -q -X "$W/base.apk" classes.dex)

say "Packing and signing the APK"
APK="$HERE/build-android-dist/pokemon-ds-wide-android.apk"
python3 - "$W/base.apk" "$KEY" "$APK" "${FILES[@]}" <<'PY'
import sys
sys.path.insert(0, 'tools/android')
import apk
skeleton, key, out = sys.argv[1:4]
files = [tuple(a.split('=', 1)) for a in sys.argv[4:]]
apk.build_files(skeleton, files, key, out)
PY
# Only the app's own files may be in it: never a ROM, save or game code.
SSR_SRC="$HERE" SSR_KIT="$KIT" python3 - "$APK" <<'PY'
import re, sys, zipfile
regional_codes = '|'.join(p['code'] for p in __import__('json').loads(__import__('pathlib').Path(__import__('os').environ['SSR_SRC'], 'tools/regions/profiles.json').read_text())['profiles'] if p['kind']=='functions')
ok = re.compile(r'^(AndroidManifest\.xml|resources\.arsc|classes\.dex|res/.*\.png|res/mipmap-anydpi-v26/ic_launcher\.xml|lib/(arm64-v8a|x86_64)/lib(main|SDL2|fulldex_eidos)\.so|assets/funcs/(?:IREO|IRDO|IRBO|IRAO|CPUE|ADAE|APAE|ADAS|APAF|APAS|APAD|ADAD|ADAI|IRAS|CPUS|IREF|IRDF|CPUF|IRBF|IRAF|IRBS|IRES|IRDS|' + regional_codes + r')\.txt|assets/FONT-LICENSES\.txt|assets/LICENSE(-mGBA|-Noto)?\.txt)$')
# The 3DS kit: its game, the compiler, the compiler's headers and each game's settings (text).
kit = re.compile(r'^(lib/arm64-v8a/lib(pocketnative|pocketnative_vk|cc_[a-z0-9]+)\.so|assets/cc/[A-Za-z0-9_./-]+\.h|assets/titles/[0-9A-F]{16}/[A-Za-z0-9_./-]+\.(toml|txt|reach|readers|files|c))$')
names = zipfile.ZipFile(sys.argv[1]).namelist()
bad = [n for n in names if not ok.match(n) and not (__import__('os').environ.get('SSR_KIT') and kit.match(n))]
if bad: sys.exit('unexpected files in the APK: %s' % bad)
PY
python3 tools/android/check_native_alignment.py "$APK"
if [ -x "$BT/apksigner" ]; then "$BT/apksigner" verify "$APK" && echo "signature: ok"; fi
python3 tools/updater/write_checksums.py "$HERE/build-android-dist" --build "pokemon-ds-wide-android.apk=$HERE/build-android-dist/fulldex-build-id.txt"
ls -l "$APK"
say "Done: $APK"
cat <<EOF
Install it with adb install -r "$APK", or copy it to the phone and open it (allow installing
from that app when Android asks). On the first start, tap the screen, allow access to files, and
pick the folder with your ROMs.
EOF
