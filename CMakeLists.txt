
# ge - ReXGlue Recompiled Project
#
# This file is yours to edit. 'rexglue migrate' will NOT overwrite it.
# SDK boilerplate lives in generated/rexglue.cmake.

cmake_minimum_required(VERSION 3.25)
# C and ASM are required by the ReXGlue SDK (add_subdirectory'd via
# generated/rexglue.cmake): C for FFmpeg + the Android NativeActivity glue, ASM
# for the Android fiber context switch.
project(ge LANGUAGES C CXX ASM)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# The ReXGlue SDK (the engine) is part of this repository, in rexglue/.
# -DREXSDK_DIR=<folder> builds against another copy of it instead.
set(REXSDK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/rexglue" CACHE PATH "Path to the ReXGlue SDK source tree")
if(NOT EXISTS "${REXSDK_DIR}/thirdparty/fmt/CMakeLists.txt")
    message(FATAL_ERROR
        "The engine's third-party code is missing under ${REXSDK_DIR}/thirdparty.\n"
        "Fetch it with: git submodule update --init --recursive")
endif()
if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/generated/rexglue.cmake")
    message(FATAL_ERROR
        "generated/ is missing. It is made from your own copy of the game:\n"
        "see \"Building from source\" in README.md.")
endif()

include(generated/rexglue.cmake)

# Sources
set(GE_SOURCES
    src/main.cpp
    src/ge_fps.cpp
    src/ge_replay.cpp      # input record/replay/bench harness + poll-cadence probe
    src/ge_hooks.cpp
    src/ge_gamestate.cpp
    src/ge_menu.cpp
    src/menu/ge_menu_assets.cpp   # its fonts and logo, from the bytes embedded below
    src/menu/ge_menu_image.cpp    # shrinking a picture and turning it into ink (unit-tested)
    src/menu/ge_menu_image_decode.cpp  # reading a PNG (thirdparty/stb)
    src/menu/ge_menu_layout.cpp   # the pause menu described as data (unit-tested: tests/)
    src/menu/ge_menu_metrics.cpp  # where its parts sit on the screen (unit-tested)
    src/menu/ge_menu_nav.cpp      # moving around it and changing things (unit-tested)
    src/menu/ge_menu_pad.cpp      # the controller as menu inputs (unit-tested)
    src/menu/ge_menu_view.cpp     # drawing it
    src/ge_postfx.cpp
    src/ge_username.cpp
    src/ge_ce_patches.cpp
    src/ge_dualscreen.cpp   # dual-screen weapon-menu controller (all platforms)
    src/ge_weaponmenu.cpp   # second-screen weapon-menu UI (all platforms)
    src/ge_touchpad.cpp     # on-screen touch controls -> synthesized pad (all platforms)
    src/ge_input_map.cpp    # gamepad button remap (applied at the XInput boundary)
    src/ge_hold.cpp         # making the game stand still (menu open, app not in front)
    src/ge_checkpoint.cpp   # SAVE CHECKPOINT / LOAD CHECKPOINT in the middle of a mission
    src/ge_gpu_wait.cpp
    src/ge_heat.cpp
    src/ge_clock.cpp
    src/ge_png.cpp
    src/ge_screenshot.cpp
    src/ge_notice.cpp
    src/ge_gyro.cpp
    src/ge_rumble.cpp
    src/ge_wheel.cpp        # the weapon wheel: hold the weapon button, point, let go
    src/ge_wheel_view.cpp   # drawing it
    src/ge_asset_check.cpp  # startup required-file manifest check
)

# Android-only JNI binding: turns the secondary-display Surface (created by the
# Java Presentation) into an ANativeWindow for the controller. It is also
# #ifdef __ANDROID__-guarded, but it includes android/native_window_jni.h which
# only exists in the NDK, so it is compiled on Android alone.
if(ANDROID)
    list(APPEND GE_SOURCES src/ge_android_ds.cpp)
    list(APPEND GE_SOURCES src/ge_android_touch.cpp)  # on-screen touch-controls JNI
    list(APPEND GE_SOURCES src/ge_android_shell.cpp)  # the game asking things of its Android shell
    list(APPEND GE_SOURCES src/ge_android_gyro.cpp)   # reading the gyroscope for gyro aiming
endif()

if(WIN32)
    # Embed the application icon (GoldenEye.rc -> "MAINICON"). Use LLVM's resource
    # compiler since the toolchain is clang/lld (MSVC rc.exe may not be on PATH).
    if(NOT CMAKE_RC_COMPILER)
        set(CMAKE_RC_COMPILER "llvm-rc")
    endif()
    enable_language(RC)
    add_executable(ge WIN32 ${GE_SOURCES} GoldenEye.rc)
elseif(ANDROID)
    # NativeActivity loads this as a shared library (android.app.lib_name=ge).
    # The android_main entry + app-glue come from the SDK via rexglue_setup_target.
    add_library(ge SHARED ${GE_SOURCES})
else()
    add_executable(ge ${GE_SOURCES})
endif()

# Output a GoldenEye.exe (the in-Explorer/process name), independent of the
# internal target/app name "ge" (which still drives ge.toml / the user data dir).
# NOT on Android: NativeActivity dlopens the lib named by android.app.lib_name
# ("ge" -> libge.so); renaming it to libGoldenEye.so makes the app unlaunchable.
if(NOT ANDROID)
    set_target_properties(ge PROPERTIES OUTPUT_NAME "GoldenEye")
endif()

# Some hosts (e.g. Fedora clang) need libatomic for 16-byte atomics used by
# PadState and friends.
find_library(ATOMIC_LIBRARY NAMES atomic HINTS /usr/lib/gcc/x86_64-redhat-linux/16)
if(ATOMIC_LIBRARY)
    target_link_libraries(ge PRIVATE ${ATOMIC_LIBRARY})
else()
    target_link_options(ge PRIVATE -latomic)
endif()

rexglue_setup_target(ge)

# Build info for the log header (app version + a build id). Regenerated on
# every build by a script so the id is never stale; only src/main.cpp includes
# the header, so a new id recompiles one file.
set(GE_BUILDINFO_DIR "${CMAKE_CURRENT_BINARY_DIR}/ge_buildinfo")
set(GE_BUILDINFO_ARGS
    "-DGAME_DIR=${CMAKE_CURRENT_SOURCE_DIR}"
    "-DSDK_DIR=${REXSDK_DIR}"  # named in the id only when it is another repository
    "-DOUT=${GE_BUILDINFO_DIR}/ge_build_info.h"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/ge_buildinfo.cmake")
file(MAKE_DIRECTORY "${GE_BUILDINFO_DIR}")
execute_process(COMMAND "${CMAKE_COMMAND}" ${GE_BUILDINFO_ARGS})
add_custom_target(ge_buildinfo
    COMMAND "${CMAKE_COMMAND}" ${GE_BUILDINFO_ARGS}
    BYPRODUCTS "${GE_BUILDINFO_DIR}/ge_build_info.h"
    COMMENT "Updating build info"
    VERBATIM)
add_dependencies(ge ge_buildinfo)
target_include_directories(ge PRIVATE "${GE_BUILDINFO_DIR}")

# Fonts and artwork for the menu, compiled into the game (cmake/ge_embed.cmake).
#
# The typewriter font ships with the source (resources/fonts, SIL Open Font
# Licence). The display font and the logo are the builder's own files and are
# never part of this repository: they are read from GE_BRANDING_DIR if they are
# there. Without them the game builds and runs just the same, with the
# typewriter font in their place and the logo's spot left to the title text.
set(GE_BRANDING_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../branding" CACHE PATH
    "Folder holding your own display font (007 GoldenEye.ttf) and logo (logo-goldeneye-007.png); optional")
set(GE_EMBED_DIR "${CMAKE_CURRENT_BINARY_DIR}/ge_embed")
file(MAKE_DIRECTORY "${GE_EMBED_DIR}")
set(GE_EMBED_HEADERS "")
function(ge_embed symbol input)
    set(header "${GE_EMBED_DIR}/ge_embed_${symbol}.h")
    add_custom_command(
        OUTPUT "${header}"
        COMMAND "${CMAKE_COMMAND}" "-DINPUT=${input}" "-DOUTPUT=${header}" "-DSYMBOL=${symbol}"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/ge_embed.cmake"
        DEPENDS "${input}" "${CMAKE_CURRENT_SOURCE_DIR}/cmake/ge_embed.cmake"
        COMMENT "Embedding ${symbol}"
        VERBATIM)
    set(GE_EMBED_HEADERS ${GE_EMBED_HEADERS} "${header}" PARENT_SCOPE)
endfunction()
ge_embed(type_regular "${CMAKE_CURRENT_SOURCE_DIR}/resources/fonts/CourierPrime-Regular.ttf")
ge_embed(type_bold "${CMAKE_CURRENT_SOURCE_DIR}/resources/fonts/CourierPrime-Bold.ttf")
add_custom_target(ge_embed_headers DEPENDS ${GE_EMBED_HEADERS})
add_dependencies(ge ge_embed_headers)
# The display font and the logo may be there or not, and may be added or taken
# away between builds. So they are looked at on every build, not when the build
# folder is set up: a piece that is missing (or empty) becomes an empty
# stand-in and the game falls back for that piece alone; one that has not
# changed costs a read of the file and compiles nothing again.
function(ge_embed_optional symbol input)
    set(header "${GE_EMBED_DIR}/ge_embed_${symbol}.h")
    add_custom_target(ge_embed_${symbol}
        COMMAND "${CMAKE_COMMAND}" "-DINPUT=${input}" "-DOUTPUT=${header}" "-DSYMBOL=${symbol}"
                -DOPTIONAL=1 -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/ge_embed.cmake"
        BYPRODUCTS "${header}"
        COMMENT "Menu artwork: ${symbol}"
        VERBATIM)
    add_dependencies(ge ge_embed_${symbol})
endfunction()
ge_embed_optional(display_font "${GE_BRANDING_DIR}/007 GoldenEye.ttf")
ge_embed_optional(logo "${GE_BRANDING_DIR}/logo-goldeneye-007.png")
target_include_directories(ge PRIVATE "${GE_EMBED_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty")
