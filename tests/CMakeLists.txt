# Unit tests for the parts of the game that need nothing from the engine (the
# menu's rules). A project of its own, so it builds in seconds:
#
#   cmake -S tests -B out/build/unit-tests -G Ninja
#   cmake --build out/build/unit-tests
#   out/build/unit-tests/ge_unit_tests "[nav]"
#
# Catch2 comes from the SDK's thirdparty folder (rexglue/thirdparty).

cmake_minimum_required(VERSION 3.25)
project(ge_unit_tests LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT REXSDK_DIR)
    set(REXSDK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../rexglue")
endif()
if(NOT EXISTS "${REXSDK_DIR}/thirdparty/catch2/CMakeLists.txt")
    message(FATAL_ERROR "Catch2 not found under ${REXSDK_DIR}/thirdparty/catch2. "
                        "Fetch it with: git submodule update --init --recursive")
endif()
add_subdirectory("${REXSDK_DIR}/thirdparty/catch2" catch2 EXCLUDE_FROM_ALL)

set(GE_SRC "${CMAKE_CURRENT_SOURCE_DIR}/../src")

add_executable(ge_unit_tests
    gpu_wait_rules_test.cpp
    frame_limit_test.cpp
    heat_rules_test.cpp
    menu_status_test.cpp
    notice_rules_test.cpp
    png_test.cpp
    gyro_rules_test.cpp
    checkpoint_rules_test.cpp
    mem_stats_test.cpp
    hold_rules_test.cpp
    menu_image_test.cpp
    menu_layout_test.cpp
    menu_metrics_test.cpp
    menu_nav_test.cpp
    menu_pad_test.cpp
    rumble_rules_test.cpp
    stick_rules_test.cpp
    wheel_rules_test.cpp
    "${GE_SRC}/menu/ge_menu_image.cpp"
    "${GE_SRC}/menu/ge_menu_image_decode.cpp"
    "${GE_SRC}/ge_png.cpp"
    "${GE_SRC}/menu/ge_menu_layout.cpp"
    "${GE_SRC}/menu/ge_menu_metrics.cpp"
    "${GE_SRC}/menu/ge_menu_nav.cpp"
    "${GE_SRC}/menu/ge_menu_pad.cpp"
)
target_include_directories(ge_unit_tests PRIVATE "${GE_SRC}" "${CMAKE_CURRENT_SOURCE_DIR}/../thirdparty")
target_link_libraries(ge_unit_tests PRIVATE Catch2::Catch2WithMain)
