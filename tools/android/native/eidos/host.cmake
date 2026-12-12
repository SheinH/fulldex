# The Android game library imports the hosted Eidos runtime. Keep its SDL
# and melonDS shims separate from the emulator's own definitions.
set(host "${CMAKE_CURRENT_SOURCE_DIR}/host")
set(front "${SSR_IOS_DS_FRONTEND}")
set(ds "${front}/../melonDS/src")
set(pause "${host}/fdx_pause")
set(adapter "${front}/../tools/android/native")
find_package(Python3 COMPONENTS Interpreter REQUIRED)
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/gen.inc"
    COMMAND "${Python3_EXECUTABLE}" "${pause}/extract.py" "${front}" "${CMAKE_CURRENT_BINARY_DIR}/gen.inc"
    DEPENDS "${front}/main.cpp" "${pause}/extract.py" VERBATIM)
add_library(eidos_ios SHARED "${CMAKE_CURRENT_BINARY_DIR}/gen.inc"
    ${host}/main.c ${host}/fdx_watch.c ${host}/fdx_state.c ${host}/fiber_async.c
    ${host}/fiber.c ${host}/par.c ${host}/net.c ${host}/wasi.c ${host}/sdl.c ${host}/sdl_gpu.c
    ${host}/fulldex_hosted.c ${host}/linux/fulldex_linux.c
    ${host}/sdl2bridge/e3_bridge.c ${host}/sdl2bridge/e3_gpu_stubs.c
    ${host}/fdx_view.cpp ${host}/fdx_menu.cpp ${host}/fdx_native.cpp
    ${pause}/fdx_pause.cpp ${pause}/fdx_pause_glue.cpp
    ${front}/achievements.cpp ${front}/launcher_cjk.cpp
    ${EIDOS}/install/picker.c ${EIDOS}/install/location.c
    ${EIDOS}/sdk/plat_save.c ${EIDOS}/sdk/plat_dir.c
    ${WABT}/wasm-rt-impl.c ${WABT}/wasm-rt-mem-impl.c ${WABT}/wasm-rt-exceptions-impl.c
    ${GEN}/gl_imports.c ${GEN}/game_dl.c)
foreach(ar AREngine ARCodeFile ARDatabaseDAT CRC32)
    configure_file(${ds}/${ar}.cpp ${CMAKE_CURRENT_BINARY_DIR}/${ar}.cpp COPYONLY)
    target_sources(eidos_ios PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/${ar}.cpp)
endforeach()
set_source_files_properties(${host}/main.c PROPERTIES COMPILE_DEFINITIONS main=eidos_host_main)
set_target_properties(eidos_ios PROPERTIES OUTPUT_NAME fulldex_eidos)
target_include_directories(eidos_ios PRIVATE ${CMAKE_CURRENT_BINARY_DIR} ${adapter}/eidos ${adapter} ${GEN} ${host} ${EIDOS}/install ${EIDOS}/sdk
    ${WABT} ${SDL3} ${pause}/shim ${host}/fdx_sdl ${front} ${ds} ${front}/..)
target_compile_options(eidos_ios PRIVATE -fsigned-char -O2 "$<$<COMPILE_LANGUAGE:C>:-include${host}/sdl2bridge/e3_rename.h>")
target_compile_definitions(eidos_ios PRIVATE FD_NATIVE_PLAYBACK=1 HOST_FULLDEX_HOSTED=1 HOST_GLES=1 HOST_ASYNCIFY=1
    WASM_RT_NONCONFORMING_UNCHECKED_STACK_EXHAUSTION=1 WASM_RT_SKIP_SIGNAL_RECOVERY=1 WASM_RT_TRAP_HANDLER=host_trap)
add_library(eidos_b2 STATIC ${host}/sdl2bridge/b2_sdl2.c ${front}/achievements_http.cpp)
target_link_libraries(eidos_b2 PUBLIC SDL2::SDL2)
target_link_libraries(eidos_ios PRIVATE eidos_b2 rcheevos android log m dl)
target_link_options(eidos_ios PRIVATE -Wl,-Bsymbolic -Wl,-z,max-page-size=16384 -Wl,-z,common-page-size=16384)
