cmake_minimum_required(VERSION 3.16)
# Set the SDK floor before compiler detection, including melonDS and generated ASM.
if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Darwin" AND NOT DEFINED CMAKE_OSX_DEPLOYMENT_TARGET)
    if(DEFINED ENV{MACOSX_DEPLOYMENT_TARGET})
        set(CMAKE_OSX_DEPLOYMENT_TARGET "$ENV{MACOSX_DEPLOYMENT_TARGET}" CACHE STRING "Minimum macOS version")
    else()
        set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
    endif()
endif()
project(ssrecomp LANGUAGES C CXX)
# Reconfigure after source edits so the packaged binary build ID advances for hotfixes,
# including incremental builds that do not explicitly invoke CMake first.
file(GLOB_RECURSE SSR_BUILD_VERSION_INPUTS CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/frontend/*.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/frontend/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/frontend/*.mm" "${CMAKE_CURRENT_SOURCE_DIR}/runtime/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/*.h" "${CMAKE_CURRENT_SOURCE_DIR}/melonDS/src/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/melonDS/src/*.h" "${CMAKE_CURRENT_SOURCE_DIR}/melonDS/src/*.S")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${SSR_BUILD_VERSION_INPUTS})

set(SSR_GENERATED_DIR "${CMAKE_CURRENT_SOURCE_DIR}/gen" CACHE PATH "Generated game sources")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

# melonDS core is the hardware runtime; its own frontend is not used. Its OpenGL 3D renderer
# is, on Linux and the Switch, to draw the 3D scene on the graphics chip (SSR_GPU3D:
# melonDS/src/GPU3D_GLThread.h, frontend/glcontext.cpp; through EGL, desktop OpenGL 3.3; on
# Windows through WGL, frontend/glcontext_wgl.cpp, for the PC all-games program).
set(BUILD_QT_SDL OFF CACHE BOOL "" FORCE)
set(SSR_GPU3D_DEFAULT OFF)
if(NINTENDO_SWITCH OR CMAKE_SYSTEM_NAME STREQUAL "NintendoSwitch")
    set(SSR_GPU3D_DEFAULT ON)
elseif(ANDROID)
    # WORLD ON GPU through OpenGL ES 3.2 (frontend/glcontext.cpp, melonDS/src/GPU3D_WideGpu_GL.cpp).
    set(SSR_GPU3D_DEFAULT ON)
elseif(UNIX AND NOT APPLE AND NOT ANDROID)
    find_library(SSR_EGL_LIBRARY EGL)
    find_path(SSR_EGL_INCLUDE EGL/egl.h)
    if(SSR_EGL_LIBRARY AND SSR_EGL_INCLUDE)
        set(SSR_GPU3D_DEFAULT ON)
    endif()
endif()
option(SSR_GPU3D "Draw the 3D scene on the graphics chip when chosen (OpenGL through EGL)" ${SSR_GPU3D_DEFAULT})
set(ENABLE_OGLRENDERER ${SSR_GPU3D} CACHE BOOL "" FORCE)
# The JIT is only for games that are not recompiled (Pokemon Black 2: --jit); the recompiled
# SoulSilver runs on its own code either way.
option(SSR_JIT "Build melonDS's JIT in (for --jit)" OFF)
set(ENABLE_JIT ${SSR_JIT} CACHE BOOL "" FORCE)
set(ENABLE_GDBSTUB OFF CACHE BOOL "" FORCE)
# (Android arm64 only: on x86_64, LTO left the thread-local variables needing __tls_get_addr, which
# Android does not have, and the link failed.)
if(ANDROID AND ANDROID_ABI STREQUAL "arm64-v8a")
    set(CMAKE_C_VISIBILITY_PRESET hidden)
    set(CMAKE_CXX_VISIBILITY_PRESET hidden)
    set(CMAKE_VISIBILITY_INLINES_HIDDEN ON)
    set(ENABLE_LTO_RELEASE ON CACHE BOOL "" FORCE)
    include(CheckIPOSupported)
    check_ipo_supported(RESULT SSR_IPO_SUPPORTED)
    if(SSR_IPO_SUPPORTED)
        set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE TRUE)
    endif()
else()
    set(ENABLE_LTO_RELEASE OFF CACHE BOOL "" FORCE)
endif()
add_subdirectory(melonDS EXCLUDE_FROM_ALL)
# The Switch: the DS hardware (melonDS's core) at -O3, not the release type's -O2. Its emulation
# thread is what limits busy places there (HeartGold's Goldenrod, #257).
if(NINTENDO_SWITCH)
    target_compile_options(core PRIVATE -O3)
endif()

# Nintendo Switch homebrew: built with devkitPro's toolchain file ($DEVKITPRO/cmake/Switch.cmake),
# which sets NINTENDO_SWITCH. See tools/switch/build.sh.
if(NINTENDO_SWITCH OR CMAKE_SYSTEM_NAME STREQUAL "NintendoSwitch")
    set(SSR_SWITCH ON)
    if(NOT DEVKITPRO)
        set(DEVKITPRO "$ENV{DEVKITPRO}")
    endif()
    if(NOT DEVKITPRO)
        set(DEVKITPRO /opt/devkitpro)
    endif()
else()
    set(SSR_SWITCH OFF)
endif()

option(SSR_MACOS_SOURCE_DEPS "Build SDL2 and libpng for the selected macOS target" ${APPLE})
if(SSR_SWITCH)
    # SDL2 from devkitPro's portlibs (the switch-sdl2 package), linked statically with what it
    # needs (EGL and Mesa for OpenGL ES, libnx), which only its pkg-config file lists.
    if(NOT PKG_CONFIG_EXECUTABLE)
        find_program(PKG_CONFIG_EXECUTABLE NAMES aarch64-none-elf-pkg-config
            HINTS "${DEVKITPRO}/portlibs/switch/bin" NO_CMAKE_FIND_ROOT_PATH)
    endif()
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(SDL2 REQUIRED sdl2)
elseif(APPLE AND NOT ANDROID AND SSR_MACOS_SOURCE_DEPS)
    include(cmake/MacDependencies.cmake)
else()
    find_package(SDL2 REQUIRED)
    # PNG screenshots (--shot-dir, the test harness): not needed to play, so a player's build
    # can leave libpng out (SSR_PNG=OFF, as the PC all-games download does).
    option(SSR_PNG "Write screenshots as PNG files (libpng)" ON)
    if(NOT ANDROID AND SSR_PNG)
        find_package(PNG REQUIRED)
    endif()
endif()

enable_language(ASM)

# Recompiled game code, produced by tools/recomp.py.
include("${SSR_GENERATED_DIR}/sources.cmake")
add_library(gamecode OBJECT ${RC_GENERATED_SOURCES})
target_include_directories(gamecode PRIVATE melonDS/src runtime "${SSR_GENERATED_DIR}")
# Generated code is huge and uniform; -O1 keeps build times reasonable.
target_compile_options(gamecode PRIVATE -O1 -g0 -fno-exceptions -fno-rtti "$<$<COMPILE_LANGUAGE:CXX>:-fno-stack-protector>"
    "$<$<COMPILE_LANGUAGE:ASM>:-Wa,-I${SSR_GENERATED_DIR}>")
set_target_properties(gamecode PROPERTIES INTERPROCEDURAL_OPTIMIZATION_RELEASE FALSE)

# RetroAchievements (frontend/achievements.cpp): RetroAchievements' own rcheevos library, as it
# comes (frontend/thirdparty/rcheevos, MIT).
file(GLOB_RECURSE SSR_RCHEEVOS_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/frontend/thirdparty/rcheevos/src/*.c")
add_library(rcheevos STATIC ${SSR_RCHEEVOS_SOURCES})
target_include_directories(rcheevos PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/frontend/thirdparty/rcheevos/include")

# ROM hacks' xdelta patches (frontend/romhacks.h): their LZMA2-compressed sections, with the LZMA
# SDK's decoder (public domain; frontend/thirdparty/lzma, as mGBA carries it).
add_library(romhacks_lzma OBJECT frontend/romhacks_lzma.c frontend/thirdparty/lzma/LzmaDec.c frontend/thirdparty/lzma/Lzma2Dec.c)
target_include_directories(romhacks_lzma PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/frontend/thirdparty/lzma")
# zstd's decoder (frontend/thirdparty/zstd, BSD), for Azahar's compressed 3DS dumps (frontend/z3ds.cpp).
add_library(zstd_decoder OBJECT frontend/thirdparty/zstd/zstddeclib.c)
target_compile_definitions(zstd_decoder PRIVATE ZSTD_LEGACY_SUPPORT=0 ZSTD_DISABLE_ASM=1)

set(SSRECOMP_SOURCES
    frontend/main.cpp
    $<TARGET_OBJECTS:romhacks_lzma>
    $<TARGET_OBJECTS:zstd_decoder>
    frontend/z3ds.cpp
    frontend/achievements.cpp
    frontend/achievements_http.cpp
    frontend/cloud_saves.cpp
    frontend/cloud_autosync.cpp
    frontend/hub_link.cpp
    frontend/web_companion.cpp
    frontend/launcher_fonts.cpp
    frontend/launcher_cjk.cpp
    frontend/trade_evolutions.cpp
    frontend/platform.cpp
    runtime/recomp_rt.cpp
    runtime/recomp_mem.cpp
    "${SSR_GENERATED_DIR}/apps_table.cpp"
    $<TARGET_OBJECTS:gamecode>)

# Cloud saves' Google sign-in (frontend/cloud_saves.cpp): the client's id and secret from a file of
# two lines, given at build time, so they are never in the code. Without it, Google is not offered.
set(FULLDEX_GOOGLE_CLIENT_FILE "" CACHE FILEPATH "Google sign-in client for cloud saves: a file of two lines, id and secret")
if(FULLDEX_GOOGLE_CLIENT_FILE)
    file(STRINGS "${FULLDEX_GOOGLE_CLIENT_FILE}" _fulldex_google LIMIT_COUNT 2)
    list(LENGTH _fulldex_google _fulldex_google_n)
    if(NOT _fulldex_google_n EQUAL 2)
        message(FATAL_ERROR "FULLDEX_GOOGLE_CLIENT_FILE needs two lines: the client id, then its secret")
    endif()
    list(GET _fulldex_google 0 _fulldex_google_id)
    list(GET _fulldex_google 1 _fulldex_google_secret)
    string(STRIP "${_fulldex_google_id}" _fulldex_google_id)
    string(STRIP "${_fulldex_google_secret}" _fulldex_google_secret)
    set_property(SOURCE frontend/cloud_saves.cpp APPEND PROPERTY COMPILE_DEFINITIONS
        "FULLDEX_GOOGLE_CLIENT_ID=\"${_fulldex_google_id}\"" "FULLDEX_GOOGLE_CLIENT_SECRET=\"${_fulldex_google_secret}\"")
endif()

# The app's version (Android: for its check for a newer release; Switch: shown in the
# Homebrew Menu): the newest one in CHANGELOG.md.
set(SSR_VERSION "")
if(ANDROID OR SSR_SWITCH)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/CHANGELOG.md")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS CHANGELOG.md)
        file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/CHANGELOG.md" SSR_RELEASES REGEX "^## v[0-9]")
        if(SSR_RELEASES)
            list(GET SSR_RELEASES 0 SSR_VERSION)
            string(REGEX REPLACE "^## v([0-9.]+).*" "\\1" SSR_VERSION "${SSR_VERSION}")
        endif()
    endif()
    # (FullDex's own number, frontend/version.h, over the changelog's last "## v" heading, which
    # stopped at v0.4.2 when the releases became "## FullDex 1.x": bug reports and the Homebrew
    # Menu said 0.4.2.)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/frontend/version.h")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS frontend/version.h)
        file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/frontend/version.h" _fulldex_version REGEX "^#define FULLDEX_VERSION \"")
        if(_fulldex_version)
            string(REGEX REPLACE "^#define FULLDEX_VERSION \"([^\"]+)\".*" "\\1" SSR_VERSION "${_fulldex_version}")
        endif()
    endif()
endif()

if(ANDROID)
    # On Android the game is the library libmain.so that SDL's Java activity loads
    # (tools/android/apk.py packs it into an APK). SDL2 is one built for Android
    # (CMAKE_PREFIX_PATH); no libpng: screenshots are a desktop test aid.
    add_library(ssrecomp SHARED ${SSRECOMP_SOURCES})
    set_target_properties(ssrecomp PROPERTIES OUTPUT_NAME main)
    target_include_directories(ssrecomp PRIVATE melonDS/src frontend runtime "${SSR_GENERATED_DIR}")
    target_compile_definitions(ssrecomp PRIVATE SSR_NO_PNG SSR_VERSION="${SSR_VERSION}" SSR_PHONE)
    target_link_libraries(ssrecomp PRIVATE core SDL2::SDL2 android log)
    # (Every call between the translation units that run a frame goes through the PLT: 4% of
    # the emulation thread's samples in a profile of fast forward on the Air X. Nothing here is
    # meant to be interposed on, so bind them at link time.)
    target_link_options(ssrecomp PRIVATE -Wl,-Bsymbolic-functions)
    if(ANDROID_ABI STREQUAL "arm64-v8a")
        set(_ssr_android_exports "${CMAKE_CURRENT_BINARY_DIR}/libmain.map")
        file(WRITE "${_ssr_android_exports}" "{\n    global:\n        SDL_main;\n    local:\n        *;\n};\n")
        set_target_properties(ssrecomp PROPERTIES LINK_DEPENDS "${_ssr_android_exports}")
        target_link_options(ssrecomp PRIVATE
            "$<$<CONFIG:Release>:-Wl,--version-script=${_ssr_android_exports}>"
            "$<$<CONFIG:Release>:-Wl,--icf=safe>")
    endif()
    if(SSR_GPU3D)
        target_link_libraries(ssrecomp PRIVATE EGL GLESv3)
    endif()
    # The all-games app (tools/android/build_all.sh): no game inside, the game list from the
    # PC program (frontend/pc_launcher.cpp) with the ROMs in a folder the player chooses.
    option(SSR_PC_ALL_GAMES "The all-games program with its game list" OFF)
    if(SSR_PC_ALL_GAMES)
        target_sources(ssrecomp PRIVATE frontend/pc_launcher.cpp frontend/theme_pack.cpp)
        target_compile_definitions(ssrecomp PRIVATE SSR_PC_LAUNCHER)
    endif()
elseif(SSR_SWITCH)
    # On the Switch the game is an .nro, a program for the Homebrew Menu, made from the
    # executable below. Like the Android app it holds the player's own game, so it is built
    # on the player's PC and never shared. No libpng: screenshots are a desktop test aid.
    add_executable(ssrecomp ${SSRECOMP_SOURCES} frontend/switch_platform.cpp frontend/theme_pack.cpp)
    # main.cpp includes <SDL2/SDL.h>, so the folder above SDL2's own is needed too.
    pkg_get_variable(SDL2_INCLUDEDIR sdl2 includedir)
    target_include_directories(ssrecomp PRIVATE melonDS/src frontend runtime "${SSR_GENERATED_DIR}" "${SDL2_INCLUDEDIR}" ${SDL2_STATIC_INCLUDE_DIRS})
    target_compile_options(ssrecomp PRIVATE ${SDL2_STATIC_CFLAGS_OTHER})
    target_compile_definitions(ssrecomp PRIVATE SSR_NO_PNG SSR_VERSION="${SSR_VERSION}")
    target_link_directories(ssrecomp PRIVATE ${SDL2_STATIC_LIBRARY_DIRS})
    target_link_libraries(ssrecomp PRIVATE core ${SDL2_STATIC_LIBRARIES} nx m)
    if(SSR_GPU3D)
        # (glad's loader includes <dlfcn.h>, which the Switch does not have; it is not used)
        target_include_directories(core BEFORE PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/frontend/switch_stub")
        target_include_directories(core PRIVATE ${SDL2_STATIC_INCLUDE_DIRS})
        # EGL and Mesa (SDL's OpenGL ES drawing uses them too; named here in case its
        # pkg-config file does not pass them on).
        foreach(lib EGL glapi drm_nouveau)
            find_library(SSR_SWITCH_${lib} ${lib} HINTS "${DEVKITPRO}/portlibs/switch/lib")
            if(SSR_SWITCH_${lib})
                target_link_libraries(ssrecomp PRIVATE "${SSR_SWITCH_${lib}}")
            endif()
        endforeach()
        target_link_libraries(ssrecomp PRIVATE nx)
    endif()

    # deko3D, the Switch's own graphics API (devkitPro's switch-dev has the library and uam,
    # which compiles its shaders, written in GLSL, at build time; they are then built into the
    # program as arrays): the widescreen world on the graphics chip (melonDS/src/GPU3D_WideGpu.h)
    # and a test of deko3D (frontend/dekoprobe.cpp).
    find_library(SSR_DEKO3D_LIB deko3d HINTS "${DEVKITPRO}/libnx/lib")
    find_program(SSR_UAM uam HINTS "${DEVKITPRO}/tools/bin" NO_CMAKE_FIND_ROOT_PATH)
    if(SSR_DEKO3D_LIB AND SSR_UAM)
        set(SSR_DEKO_OUT "${CMAKE_CURRENT_BINARY_DIR}/deko_shaders")
        file(MAKE_DIRECTORY "${SSR_DEKO_OUT}")
        set(SSR_DEKO_HEADERS)
        # folder:shader:stage:header[:DEFINE[,DEFINE]] (the header deko_shaders/<header>.h holds the array
        # <header>; with a DEFINE, the shader is compiled with it defined, as a variant: uam has
        # no option for that, so a copy with the #define after its first line is compiled)
        foreach(shader frontend/deko:probe_vsh:vert:probe_vsh frontend/deko:probe_fsh:frag:probe_fsh
                melonDS/src/wide_gpu:wide_vsh:vert:wide_vsh_dksh melonDS/src/wide_gpu:wide_fsh:frag:wide_fsh_dksh
                melonDS/src/wide_gpu:wide_fsh:frag:wide_fsh_texbuf_dksh:WIDE_TEXBUF
                melonDS/src/wide_gpu:wide_fsh:frag:wide_fsh_early_dksh:WIDE_EARLY
                melonDS/src/wide_gpu:wide_fsh:frag:wide_fsh_texbuf_early_dksh:WIDE_TEXBUF,WIDE_EARLY
                melonDS/src/wide_gpu:final_vsh:vert:final_vsh_dksh melonDS/src/wide_gpu:final_fsh:frag:final_fsh_dksh)
            string(REPLACE ":" ";" parts "${shader}")
            list(GET parts 0 folder)
            list(GET parts 1 name)
            list(GET parts 2 stage)
            list(GET parts 3 header)
            list(LENGTH parts nparts)
            set(src "${CMAKE_CURRENT_SOURCE_DIR}/${folder}/${name}.glsl")
            set(compiled "${src}")
            set(make_variant)
            set(compile COMMAND "${SSR_UAM}" -o "${SSR_DEKO_OUT}/${header}.dksh" -s ${stage} "${src}")
            if(nparts GREATER 4)
                list(GET parts 4 define)
                set(compiled "${SSR_DEKO_OUT}/${header}.glsl")
                set(make_variant COMMAND "${CMAKE_COMMAND}" "-DIN=${src}" "-DOUT=${compiled}" "-DDEFINE=${define}"
                    -P "${CMAKE_CURRENT_SOURCE_DIR}/tools/switch/glsl_define.cmake")
                # (A variant that does not compile leaves an empty shader, which the program
                # finds it cannot load, and does without, rather than stopping the build.)
                set(compile COMMAND sh -c "\"$0\" -o \"$1\" -s $2 \"$3\" || : > \"$1\""
                    "${SSR_UAM}" "${SSR_DEKO_OUT}/${header}.dksh" ${stage} "${compiled}")
            endif()
            add_custom_command(OUTPUT "${SSR_DEKO_OUT}/${header}.h"
                ${make_variant}
                ${compile}
                COMMAND "${CMAKE_COMMAND}" "-DIN=${SSR_DEKO_OUT}/${header}.dksh" "-DOUT=${SSR_DEKO_OUT}/${header}.h" "-DNAME=${header}"
                    -P "${CMAKE_CURRENT_SOURCE_DIR}/tools/switch/embed.cmake"
                DEPENDS "${src}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/switch/embed.cmake"
                    "${CMAKE_CURRENT_SOURCE_DIR}/tools/switch/glsl_define.cmake"
                COMMENT "Compiling the shader ${header}"
                VERBATIM)
            list(APPEND SSR_DEKO_HEADERS "${SSR_DEKO_OUT}/${header}.h")
        endforeach()
        # (The core library is made in another folder, which cannot see that these headers are
        # generated here: both wait for a target that makes them instead.)
        add_custom_target(ssr_deko_shaders DEPENDS ${SSR_DEKO_HEADERS})
        target_sources(ssrecomp PRIVATE frontend/dekoprobe.cpp)
        add_dependencies(ssrecomp ssr_deko_shaders)
        target_include_directories(ssrecomp PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
        target_compile_definitions(ssrecomp PRIVATE SSR_DEKO3D)
        target_sources(core PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/melonDS/src/GPU3D_WideGpu_Deko.cpp")
        add_dependencies(core ssr_deko_shaders)
        target_include_directories(core PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
        target_compile_definitions(core PRIVATE SSR_DEKO3D)
        target_link_libraries(ssrecomp PRIVATE "${SSR_DEKO3D_LIB}" nx)
        message(STATUS "deko3D: ${SSR_DEKO3D_LIB}, shaders compiled by ${SSR_UAM}")
    else()
        message(STATUS "deko3D or uam not found (both come with switch-dev): built without the deko3D test")
    endif()

    find_program(SSR_NACPTOOL nacptool HINTS "${DEVKITPRO}/tools/bin" NO_CMAKE_FIND_ROOT_PATH)
    find_program(SSR_ELF2NRO elf2nro HINTS "${DEVKITPRO}/tools/bin" NO_CMAKE_FIND_ROOT_PATH)
    if(NOT SSR_NACPTOOL OR NOT SSR_ELF2NRO)
        message(FATAL_ERROR "nacptool and elf2nro were not found in ${DEVKITPRO}/tools/bin: install switch-dev with dkp-pacman")
    endif()
    set(SSR_NRO_VERSION "${SSR_VERSION}")
    if(NOT SSR_NRO_VERSION)
        set(SSR_NRO_VERSION "dev")
    endif()
    # The .nro is packed on every build (a few seconds), so that changing only the icon needs
    # no rebuild. The icon is icon.jpg in the build folder when there is one (your own, a
    # 256x256 JPEG; kept out of the source), otherwise libnx's default.
    set(SSR_NRO_TITLE "ssrecomp" CACHE STRING "Title shown in the Homebrew Menu")
    # Files put in the .nro's romfs (for the Black games' shared build, their function tables
    # made without a ROM: tools/switch/build_game.sh bw). Empty: none.
    set(SSR_SWITCH_ROMFS "" CACHE PATH "Folder whose files go in the .nro's romfs")
    # The all-games program (tools/switch/build_game.sh all): its game list also shows the games
    # in the other folders of /switch (the one-game programs' folders). The one-game programs
    # only look in their own folder.
    option(SSR_ALL_GAMES "Switch: the all-games program" OFF)
    if(SSR_ALL_GAMES)
        target_compile_definitions(ssrecomp PRIVATE SSR_ALL_GAMES)
        # Its HOME MENU ICONS (the settings page of its list).
        target_sources(ssrecomp PRIVATE frontend/switch_forwarder.cpp)
        # Updates from its list, as on a PC (frontend/updater.cpp; zlib reads the download's zip).
        string(TIMESTAMP SSR_BUILT_AT "%s" UTC)
        file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/fulldex-build-id.txt" "${SSR_BUILT_AT}\n")
        target_sources(ssrecomp PRIVATE frontend/updater.cpp)
        set_source_files_properties(frontend/updater.cpp PROPERTIES COMPILE_DEFINITIONS "SSR_BUILT_AT=${SSR_BUILT_AT}")
        target_compile_definitions(ssrecomp PRIVATE SSR_UPDATER)
        find_package(ZLIB REQUIRED)
        target_link_libraries(ssrecomp PRIVATE ZLIB::ZLIB)
    endif()
    add_custom_target(ssrecomp_nro ALL
        COMMAND "${CMAKE_COMMAND}"
            "-DNACPTOOL=${SSR_NACPTOOL}" "-DELF2NRO=${SSR_ELF2NRO}"
            "-DELF=$<TARGET_FILE:ssrecomp>" "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/ssrecomp.nro"
            "-DNACP=${CMAKE_CURRENT_BINARY_DIR}/ssrecomp.nacp"
            "-DTITLE=${SSR_NRO_TITLE}" "-DVERSION=${SSR_NRO_VERSION}"
            "-DICON=${CMAKE_CURRENT_BINARY_DIR}/icon.jpg" "-DDEFAULT_ICON=${DEVKITPRO}/libnx/default_icon.jpg"
            "-DROMFS=${SSR_SWITCH_ROMFS}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tools/switch/make_nro.cmake"
        DEPENDS ssrecomp
        COMMENT "Making ssrecomp.nro"
        VERBATIM)
else()
    add_executable(ssrecomp ${SSRECOMP_SOURCES})
    target_include_directories(ssrecomp PRIVATE melonDS/src frontend runtime "${SSR_GENERATED_DIR}" ${SDL2_INCLUDE_DIRS})
    find_package(Threads REQUIRED)
    if(TARGET SDL2::SDL2)
        if(TARGET SDL2::SDL2main)
            target_link_libraries(ssrecomp PRIVATE SDL2::SDL2main)
        endif()
        target_link_libraries(ssrecomp PRIVATE SDL2::SDL2)
    else()
        target_link_libraries(ssrecomp PRIVATE ${SDL2_LIBRARIES})
    endif()
    target_link_libraries(ssrecomp PRIVATE core Threads::Threads)
    if(SSR_PNG)
        target_link_libraries(ssrecomp PRIVATE PNG::PNG)
    else()
        target_compile_definitions(ssrecomp PRIVATE SSR_NO_PNG)
    endif()
    if(SSR_GPU3D AND WIN32)
        # (Windows: the context made with WGL, frontend/glcontext_wgl.cpp.)
        target_link_libraries(ssrecomp PRIVATE opengl32 gdi32)
    elseif(SSR_GPU3D)
        target_include_directories(ssrecomp PRIVATE "${SSR_EGL_INCLUDE}")
        target_link_libraries(ssrecomp PRIVATE "${SSR_EGL_LIBRARY}")
    endif()
    # The PC all-games program (tools/pc/build_all.sh): the game list when started without
    # arguments (frontend/pc_launcher.cpp), with the ROMs in the roms folder beside it.
    option(SSR_PC_ALL_GAMES "The PC all-games program with its game list" OFF)
    if(SSR_PC_ALL_GAMES)
        target_sources(ssrecomp PRIVATE frontend/pc_launcher.cpp frontend/theme_pack.cpp)
        target_compile_definitions(ssrecomp PRIVATE SSR_PC_LAUNCHER)
        # Updates from the game list (frontend/updater.cpp). The time of building tells a
        # download with no record of what was installed from a newer release (only this one file
        # is compiled again when it changes).
        string(TIMESTAMP SSR_BUILT_AT "%s" UTC)
        file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/fulldex-build-id.txt" "${SSR_BUILT_AT}\n")
        target_sources(ssrecomp PRIVATE frontend/updater.cpp)
        set_source_files_properties(frontend/updater.cpp PROPERTIES COMPILE_DEFINITIONS "SSR_BUILT_AT=${SSR_BUILT_AT}")
        target_compile_definitions(ssrecomp PRIVATE SSR_UPDATER)
    endif()
    if(UNIX AND NOT APPLE AND SSR_PC_ALL_GAMES)
        # The Linux download carries its own SDL2 beside the program (tools/pc/build_all.sh),
        # found there first: $ORIGIN, the program's folder.
        set_target_properties(ssrecomp PROPERTIES BUILD_RPATH "$ORIGIN")
    endif()
    if(WIN32 AND SSR_PC_ALL_GAMES)
        # A window program (no console window behind it; the log goes to game.log), with a
        # manifest that makes the C library's file names UTF-8 (folders named in any letters), and the C++
        # and thread libraries inside it so that only SDL2.dll goes beside it.
        enable_language(RC)
        target_sources(ssrecomp PRIVATE frontend/windows/ssrecomp.rc)
        # The program's icon (Explorer, the taskbar and its windows): SSR_PC_ICON, an .ico of the
        # builder's own (tools/pc/build_all.sh), as resource 1; without one, Windows' plain icon.
        set(SSR_PC_ICON "" CACHE FILEPATH "an .ico for the PC all-games program")
        if(SSR_PC_ICON AND EXISTS "${SSR_PC_ICON}")
            file(TO_CMAKE_PATH "${SSR_PC_ICON}" _ssr_icon)
            file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/icon.rc" "1 ICON \"${_ssr_icon}\"\n")
            target_sources(ssrecomp PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/icon.rc")
        endif()
        set_target_properties(ssrecomp PROPERTIES WIN32_EXECUTABLE ON)
        target_link_options(ssrecomp PRIVATE -static)
        # (The game list's desktop shortcuts: frontend/shortcuts.h.)
        target_link_libraries(ssrecomp PRIVATE ole32 shell32 uuid)
    endif()
endif()
# The all-games program's game list: pictures of the games built into it (SSR_PC_ART, a folder of
# the builder's own with IREO.jpg, IRDO.jpg ... named as for the list's icons/ folder; none come
# with the source), shown for a game the player has no picture of.
set(SSR_PC_ART "" CACHE PATH "a folder of pictures for the game list, built into the program")
if((SSR_PC_ALL_GAMES OR SSR_ALL_GAMES) AND SSR_PC_ART AND IS_DIRECTORY "${SSR_PC_ART}")
    set(_art_body "")
    set(_art_table "")
    foreach(code IRBO IRAO IREO IRDO IPKE IPGE CPUE ADAE APAE EKJA EK2A ECRA ECLA BNDA BNEA A2AA A2BA)
        foreach(ext jpg png)
            if(EXISTS "${SSR_PC_ART}/${code}.${ext}")
                set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${SSR_PC_ART}/${code}.${ext}")
                file(READ "${SSR_PC_ART}/${code}.${ext}" _hex HEX)
                string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," _bytes "${_hex}")
                string(APPEND _art_body "static const unsigned char art_${code}[] = {${_bytes}};\n")
                string(APPEND _art_table "        { \"${code}\", art_${code}, sizeof art_${code} },\n")
                break()
            endif()
        endforeach()
    endforeach()
    # (Written only when it changes, so that configuring again does not rebuild it.)
    file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/pc_art.cpp.new"
        "// The game list's pictures, from ${SSR_PC_ART} (CMakeLists.txt, SSR_PC_ART).\n"
        "#include <cstddef>\n#include <cstring>\n${_art_body}"
        "namespace PcLauncher\n{\nconst unsigned char* BuiltInArt(const char* code, size_t& size)\n{\n"
        "    static const struct { const char* code; const unsigned char* data; size_t size; } art[] = {\n"
        "${_art_table}        { nullptr, nullptr, 0 },\n    };\n"
        "    for (const auto& a : art)\n"
        "        if (a.code && !strcmp(a.code, code))\n        {\n            size = a.size;\n            return a.data;\n        }\n"
        "    return nullptr;\n}\n}\n")
    configure_file("${CMAKE_CURRENT_BINARY_DIR}/pc_art.cpp.new" "${CMAKE_CURRENT_BINARY_DIR}/pc_art.cpp" COPYONLY)
    target_sources(ssrecomp PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/pc_art.cpp")
    target_compile_definitions(ssrecomp PRIVATE SSR_PC_ART)
endif()
# GBA games too, in the all-games program: Pokemon GBA Widescreen built in (mGBA with its wide
# renderer, and the widescreen patches for Emerald, FireRed, LeafGreen and Ultra Violet).
# SSR_GBA_DIR is that project's folder, after its setup.sh has made what it needs (in
# ~/pokemon-gba-wide, or GBAW_WORK); the list gets a GBA section and plays them
# (frontend/gba_games.h, its frontend/embed.h). Empty: DS games only.
set(SSR_GBA_DIR "" CACHE PATH "Pokemon GBA Widescreen's folder, to play GBA games too")
if(SSR_GBA_DIR AND (SSR_PC_ALL_GAMES OR SSR_ALL_GAMES))
    set(GBAW_EMBEDDED ON CACHE BOOL "" FORCE)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    set(SSR_GBA_UI_SOURCE "${CMAKE_CURRENT_BINARY_DIR}/gba-localised")
    execute_process(COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/localisation/prepare_gba.py"
        "${SSR_GBA_DIR}" "${SSR_GBA_UI_SOURCE}" RESULT_VARIABLE SSR_GBA_UI_RESULT)
    if(NOT SSR_GBA_UI_RESULT EQUAL 0)
        message(FATAL_ERROR "Could not prepare the localised GBA interface")
    endif()
    file(GLOB_RECURSE SSR_GBA_UI_INPUTS CONFIGURE_DEPENDS
        "${SSR_GBA_DIR}/CMakeLists.txt"
        "${SSR_GBA_DIR}/frontend/*.c"
        "${SSR_GBA_DIR}/frontend/*.cpp"
        "${SSR_GBA_DIR}/frontend/*.h"
        "${SSR_GBA_DIR}/tools/*.py")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/localisation/prepare_gba.py"
        "${CMAKE_CURRENT_SOURCE_DIR}/frontend/touchlayout.h"
        ${SSR_GBA_UI_INPUTS})
    add_subdirectory("${SSR_GBA_UI_SOURCE}" gbaw EXCLUDE_FROM_ALL)
    target_include_directories(gbawide PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/frontend")
    target_link_libraries(ssrecomp PRIVATE gbawide)
    target_compile_definitions(ssrecomp PRIVATE SSR_GBA)
endif()
# ONLINE PLAY (#149): the DS games' Nintendo Wi-Fi Connection through melonDS's user-mode network
# (libslirp, bundled), so a custom DNS (Wiimmfi, Pokemon Classic Network) reaches the internet. Not
# on the Switch for now (libslirp is untried on libnx's sockets): there the connection still fails.
option(SSR_NET "Online play through the emulated Wi-Fi (libslirp)" ON)
if(SSR_NET AND NOT SSR_SWITCH)
    add_subdirectory(melonDS/src/net/libslirp EXCLUDE_FROM_ALL)
    add_library(ssrnet STATIC melonDS/src/net/Net.cpp melonDS/src/net/Net_Slirp.cpp melonDS/src/net/PacketDispatcher.cpp)
    target_include_directories(ssrnet PUBLIC melonDS/src melonDS/src/net)
    target_link_libraries(ssrnet PUBLIC slirp PRIVATE core)
    target_link_libraries(ssrecomp PRIVATE ssrnet)
    target_compile_definitions(ssrecomp PRIVATE SSR_NET)
endif()
# RetroAchievements: the library, and each platform's way to the internet (achievements_http.cpp);
# the program's version, which the server is told with its name, from CHANGELOG.md's newest release.
target_link_libraries(ssrecomp PRIVATE rcheevos)
if(ANDROID)
    target_link_options(ssrecomp PRIVATE "-Wl,-z,max-page-size=16384" "-Wl,-z,common-page-size=16384")
    # (Platinum, HeartGold and SoulSilver played natively: Put On My Phone's libraries, frontend/native_ios.h)
    target_compile_definitions(ssrecomp PRIVATE SSR_ANDROID_NATIVE_DS=1)
    # (Black and White too, with eidos's host from the native DS kit, SSR_ANDROID_DS_KIT: the ios-native-ds-kit unpacked)
    set(SSR_ANDROID_DS_KIT "" CACHE PATH "The unpacked native DS kit (ios-native-ds-kit), empty for none")
    if(SSR_ANDROID_DS_KIT)
        # (Put back as they were: on x86_64 they were never set, and "" is not a value CMake takes.)
        set(_ssr_saved_c_vis "${CMAKE_C_VISIBILITY_PRESET}")
        set(_ssr_saved_cxx_vis "${CMAKE_CXX_VISIBILITY_PRESET}")
        set(_ssr_saved_inl_vis "${CMAKE_VISIBILITY_INLINES_HIDDEN}")
        set(_ssr_saved_ipo "${CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE}")
        unset(CMAKE_C_VISIBILITY_PRESET)
        unset(CMAKE_CXX_VISIBILITY_PRESET)
        unset(CMAKE_VISIBILITY_INLINES_HIDDEN)
        unset(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE)
        set(SSR_IOS_DS_FRONTEND "${CMAKE_CURRENT_SOURCE_DIR}/frontend" CACHE PATH "" FORCE)
        add_subdirectory("${SSR_ANDROID_DS_KIT}" "${CMAKE_BINARY_DIR}/android-native-ds")
        if(NOT "${_ssr_saved_c_vis}" STREQUAL "")
            set(CMAKE_C_VISIBILITY_PRESET "${_ssr_saved_c_vis}")
        else()
            unset(CMAKE_C_VISIBILITY_PRESET)
        endif()
        if(NOT "${_ssr_saved_cxx_vis}" STREQUAL "")
            set(CMAKE_CXX_VISIBILITY_PRESET "${_ssr_saved_cxx_vis}")
        else()
            unset(CMAKE_CXX_VISIBILITY_PRESET)
        endif()
        if(NOT "${_ssr_saved_inl_vis}" STREQUAL "")
            set(CMAKE_VISIBILITY_INLINES_HIDDEN "${_ssr_saved_inl_vis}")
        else()
            unset(CMAKE_VISIBILITY_INLINES_HIDDEN)
        endif()
        if(NOT "${_ssr_saved_ipo}" STREQUAL "")
            set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE "${_ssr_saved_ipo}")
        else()
            unset(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE)
        endif()
        target_compile_definitions(ssrecomp PRIVATE SSR_ANDROID_NATIVE_BW=1)
        target_link_libraries(ssrecomp PRIVATE eidos_ios)
    endif()
endif()
if(WIN32)
    target_link_libraries(ssrecomp PRIVATE winhttp)
elseif(APPLE)
    # (NSURLSession, from Objective-C++: built as C++ told it is Objective-C++.)
    target_sources(ssrecomp PRIVATE frontend/achievements_http_apple.mm)
    set_source_files_properties(frontend/achievements_http_apple.mm PROPERTIES LANGUAGE CXX COMPILE_FLAGS "-x objective-c++")
    target_link_libraries(ssrecomp PRIVATE "-framework Foundation")
    if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
        # The list upright, a game sideways (frontend/ios_orient.mm). UIKit is iOS only.
        target_sources(ssrecomp PRIVATE frontend/ios_orient.mm)
        set_source_files_properties(frontend/ios_orient.mm PROPERTIES LANGUAGE CXX COMPILE_FLAGS "-x objective-c++")
        # Add ROMs: iOS's own file picker (frontend/ios_import.mm).
        target_sources(ssrecomp PRIVATE frontend/ios_import.mm)
        set_source_files_properties(frontend/ios_import.mm PROPERTIES LANGUAGE CXX COMPILE_FLAGS "-x objective-c++")
        target_link_libraries(ssrecomp PRIVATE "-framework UniformTypeIdentifiers" "-framework PhotosUI")
        target_link_libraries(ssrecomp PRIVATE "-framework UIKit" "-framework GameController" "-framework AVFoundation")
        # The 3DS games (frontend/n3ds.h): oras-apple's iOS engine kit, unpacked (lib/libomega_ios.a,
        # include/omega_ios.h; tools/ios/build_all.sh puts its MoltenVK.framework and titles in the app).
        set(SSR_IOS_3DS_KIT "" CACHE PATH "The unpacked iOS engine kit (the 3DS games), empty for none")
        if(SSR_IOS_3DS_KIT)
            if(NOT EXISTS "${SSR_IOS_3DS_KIT}/lib/libomega_ios.a")
                message(FATAL_ERROR "SSR_IOS_3DS_KIT: no lib/libomega_ios.a in ${SSR_IOS_3DS_KIT}")
            endif()
            target_compile_definitions(ssrecomp PRIVATE SSR_IOS_3DS=1)
            target_include_directories(ssrecomp PRIVATE "${SSR_IOS_3DS_KIT}/include")
            target_link_libraries(ssrecomp PRIVATE "${SSR_IOS_3DS_KIT}/lib/libomega_ios.a"
                "-framework Metal" "-framework QuartzCore" "-framework IOSurface" "-framework CoreFoundation" "-framework Security")
        endif()
        # The DS games played natively (frontend/native_ios.h): eidos's host from the native DS kit
        # (SSR_IOS_DS_KIT, unpacked: Black and White); each game's own code comes from the player's PC
        # (Put On My iPhone) as a framework of the app.
        set(SSR_IOS_DS_KIT "" CACHE PATH "The unpacked native DS kit (ios-native-ds-kit), empty for none")
        if(SSR_IOS_DS_KIT)
            set(SSR_IOS_DS_FRONTEND "${CMAKE_CURRENT_SOURCE_DIR}/frontend" CACHE PATH "" FORCE)
            add_subdirectory("${SSR_IOS_DS_KIT}" "${CMAKE_BINARY_DIR}/ios-native-ds")
            target_compile_definitions(ssrecomp PRIVATE SSR_IOS_NATIVE_DS=1)
            target_link_libraries(ssrecomp PRIVATE eidos_ios)
            # (Platinum, HeartGold and SoulSilver's frameworks use this program's SDL2: all of it linked in and seen by them)
            if(TARGET SDL2-static)
                target_link_libraries(ssrecomp PRIVATE "-Wl,-force_load,$<TARGET_FILE:SDL2-static>"
                    "-Wl,-exported_symbols_list,${CMAKE_CURRENT_SOURCE_DIR}/tools/ios/ntr_exports.txt")
            endif()
        endif()
    else()
        # The DS games played natively on a Mac (frontend/native_ios.h): the same kit (SSR_MAC_DS_KIT, the
        # ios-native-ds-kit unpacked), its host built for the Mac; each game's code a bundle in ds/native,
        # built from the player's ROM (Put On This Mac).
        set(SSR_MAC_DS_KIT "" CACHE PATH "The unpacked native DS kit (ios-native-ds-kit), empty for none")
        if(SSR_MAC_DS_KIT)
            set(SSR_IOS_DS_FRONTEND "${CMAKE_CURRENT_SOURCE_DIR}/frontend" CACHE PATH "" FORCE)
            add_subdirectory("${SSR_MAC_DS_KIT}" "${CMAKE_BINARY_DIR}/mac-native-ds")
            target_compile_definitions(ssrecomp PRIVATE SSR_MAC_NATIVE_DS=1)
            target_link_libraries(ssrecomp PRIVATE eidos_ios)
        endif()
    endif()
elseif(SSR_SWITCH)
    # (devkitPro's libcurl, with its TLS library, from the portlibs.)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(SSR_SWITCH_CURL REQUIRED IMPORTED_TARGET libcurl)
    target_link_libraries(ssrecomp PRIVATE PkgConfig::SSR_SWITCH_CURL)
elseif(UNIX AND NOT ANDROID)
    target_link_libraries(ssrecomp PRIVATE ${CMAKE_DL_LIBS})
endif()
set(SSR_RA_VERSION "0.0.0")
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/frontend/version.h")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS frontend/version.h)
    file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/frontend/version.h" _ssr_ra_version REGEX "^#define FULLDEX_VERSION \"")
    if(_ssr_ra_version)
        string(REGEX REPLACE "^#define FULLDEX_VERSION \"([^\"]+)\".*" "\\1" SSR_RA_VERSION "${_ssr_ra_version}")
    endif()
elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/CHANGELOG.md")
    file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/CHANGELOG.md" _ssr_releases REGEX "^## v[0-9]")
    if(_ssr_releases)
        list(GET _ssr_releases 0 SSR_RA_VERSION)
        string(REGEX REPLACE "^## v([0-9.]+).*" "\\1" SSR_RA_VERSION "${SSR_RA_VERSION}")
    endif()
endif()
target_compile_definitions(ssrecomp PRIVATE SSR_RA_VERSION="${SSR_RA_VERSION}")

if(SSR_GPU3D)
    if(WIN32)
        target_sources(ssrecomp PRIVATE frontend/glcontext_wgl.cpp)
    else()
        target_sources(ssrecomp PRIVATE frontend/glcontext.cpp)
    endif()
    target_compile_definitions(ssrecomp PRIVATE SSR_GPU3D)
endif()

# PokeDaisy's guarded DS field-action recipes. These extend the frontend, not either core.
target_sources(ssrecomp PRIVATE frontend/pokedaisy/pk_nds_field.cpp frontend/pokedaisy/pk_nds_field_gpu.cpp
    frontend/pokedaisy/pk_nds_call.cpp frontend/pokedaisy/pk_nds_call_melonds.cpp)
# The Pokémon hub (frontend/pokemon_hub.cpp): moving Pokémon between the player's games, on
# PKSM-Core (third_party/PKSM-Core: FlagBrew, GPL-3.0), whose data files are built in by
# tools/pksm/embed_data.py. C++20, as PKSM-Core wants; the rest of the program sees only
# pokemon_hub.h. Off until its screens are in the launcher.
option(SSR_POKEMON_HUB "Build the Pokémon hub (PKSM-Core) in" OFF)
if(SSR_POKEMON_HUB)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    set(PKSMCORE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/PKSM-Core")
    file(GLOB_RECURSE PKSMCORE_SOURCES CONFIGURE_DEPENDS "${PKSMCORE_DIR}/source/*.cpp" "${PKSMCORE_DIR}/memecrypto/*.c")
    file(GLOB_RECURSE PKSMCORE_DATA CONFIGURE_DEPENDS "${PKSMCORE_DIR}/personals/*" "${PKSMCORE_DIR}/strings/*.txt")
    file(GLOB_RECURSE _pksm_include_items LIST_DIRECTORIES true "${PKSMCORE_DIR}/include/*")
    set(PKSMCORE_INCLUDE_DIRS "${PKSMCORE_DIR}/include")
    foreach(_item ${_pksm_include_items})
        if(IS_DIRECTORY "${_item}")
            list(APPEND PKSMCORE_INCLUDE_DIRS "${_item}")
        endif()
    endforeach()
    add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/pksmcore_data_builtin.cpp"
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/pksm/embed_data.py" "${PKSMCORE_DIR}"
                "${CMAKE_CURRENT_BINARY_DIR}/pksmcore_data_builtin.cpp"
        DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tools/pksm/embed_data.py" ${PKSMCORE_DATA} VERBATIM)
    add_library(pokemonhub STATIC ${PKSMCORE_SOURCES} "${CMAKE_CURRENT_BINARY_DIR}/pksmcore_data_builtin.cpp"
        frontend/pokemon_hub.cpp)
    set_target_properties(pokemonhub PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON)
    target_include_directories(pokemonhub PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/third_party/pksmcore-config"
        ${PKSMCORE_INCLUDE_DIRS} "${PKSMCORE_DIR}/memecrypto" "${PKSMCORE_DIR}/pcg-cpp/include")
    target_link_libraries(ssrecomp PRIVATE pokemonhub)
    target_compile_definitions(ssrecomp PRIVATE SSR_POKEMON_HUB)
endif()

# Trades over Wi-Fi (frontend/hub_link.cpp): Windows' sockets.
if(WIN32)
    target_link_libraries(ssrecomp PRIVATE ws2_32)
endif()

# Online trades' meeting point (tools/relay, a Cloudflare Worker): its address, built in.
set(FULLDEX_RELAY_URL "" CACHE STRING "The trade relay's address, e.g. https://fulldex-relay.example.workers.dev")
if(FULLDEX_RELAY_URL)
    target_compile_definitions(ssrecomp PRIVATE "FULLDEX_RELAY_URL=\"${FULLDEX_RELAY_URL}\"")
endif()
