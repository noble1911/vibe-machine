# Vibe Machine for Android: every file in source/ (but the 3DS mic), the
# phone's own screens (android/phone), AMY
# (the same two-core copy the 3DS build makes, tools/amy-dualcore.sh) and
# the shim in android/shim that stands in for libctru and citro2d.
cmake_minimum_required(VERSION 3.22.1)
project(vibemachine C)

set(ROOT ${CMAKE_CURRENT_SOURCE_DIR}/../..)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    ${ROOT}/tools/make-releases.py ${ROOT}/docs/_data/releases.json)
execute_process(COMMAND ${Python3_EXECUTABLE} ${ROOT}/tools/make-releases.py
    ${CMAKE_CURRENT_BINARY_DIR}/vm_releases.inc COMMAND_ERROR_IS_FATAL ANY)
set(AMY_SRC ${ROOT}/third_party/amy/src)
set(AMY_DIR ${CMAKE_CURRENT_BINARY_DIR}/amy-src)

if(NOT EXISTS ${AMY_SRC}/amy.c)
    message(FATAL_ERROR "AMY is missing: git submodule update --init")
endif()
find_program(SH sh HINTS "C:/Program Files/Git/bin" "C:/Program Files/Git/usr/bin" REQUIRED)
execute_process(COMMAND ${SH} ${ROOT}/tools/amy-dualcore.sh ${AMY_SRC} ${AMY_DIR} RESULT_VARIABLE AMY_RC)
if(NOT AMY_RC EQUAL 0)
    message(FATAL_ERROR "tools/amy-dualcore.sh failed")
endif()

set(AMY_FILES amy.c algorithms.c api.c amy_midi.c custom.c cv_trigger.c delay.c envelope.c examples.c filters.c
    instrument.c interp_partials.c log2_exp2.c midi_mappings.c note_output.c oscillators.c parse.c patches.c pcm.c
    sequencer.c transfer.c)
list(TRANSFORM AMY_FILES PREPEND ${AMY_DIR}/)
set_source_files_properties(${AMY_FILES} PROPERTIES COMPILE_OPTIONS "-w")

file(GLOB APP_FILES CONFIGURE_DEPENDS ${ROOT}/source/*.c ${ROOT}/android/phone/*.c)
list(REMOVE_ITEM APP_FILES ${ROOT}/source/mic.c)
# main.c's main() is the app's loop: android_main (shim/platform.c) calls it.
set_source_files_properties(${ROOT}/source/main.c PROPERTIES COMPILE_DEFINITIONS "main=vm_main")

set(SHIM ${ROOT}/android/shim)
set(GLUE ${ANDROID_NDK}/sources/android/native_app_glue)

add_library(vibemachine SHARED
    ${APP_FILES} ${AMY_FILES}
    ${SHIM}/platform.c ${SHIM}/gfx_gles.c ${SHIM}/ndsp_aaudio.c ${SHIM}/sys.c ${SHIM}/mic_android.c ${SHIM}/anr_report.c
    ${SHIM}/mixes_android.c
    ${GLUE}/android_native_app_glue.c)

target_include_directories(vibemachine PRIVATE
    ${CMAKE_CURRENT_BINARY_DIR}
    ${SHIM}/include ${SHIM} ${ROOT}/android/phone ${ROOT}/source ${AMY_DIR} ${ROOT}/third_party/stb ${GLUE})

# As the 3DS build (Makefile), at the phones' own rate: 48 kHz.
target_compile_definitions(vibemachine PRIVATE
    VM_SHARE
    AMY_NO_MINIAUDIO AMY_WAVETABLE BLOCK_SIZE_BITS=7 VM_AMY_DUALCORE VM_AMY_SAMPLE_RATE=48000 GAMMA9001
    NUM_WAVEBUFS=24 BLOCKS_PER_WAVEBUF=1)  # one-block buffers: the shim keeps the queue short
set_source_files_properties(${ROOT}/source/core.c PROPERTIES COMPILE_DEFINITIONS "VM_VERSION=\"${VM_VERSION}\"")
target_compile_options(vibemachine PRIVATE -O2 -Wall -Wno-unused-function -ffunction-sections -fdata-sections)

# The glue's entry point is only referenced by the system: keep it.
target_link_options(vibemachine PRIVATE -u ANativeActivity_onCreate -Wl,--gc-sections)
target_link_libraries(vibemachine android mediandk log EGL GLESv2 aaudio m)
