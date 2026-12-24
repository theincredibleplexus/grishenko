/**
 * @file        android_back_test.cpp
 * @brief       Unit tests for recognising Android's system Back key
 *
 * @license     BSD 3-Clause License
 */

#include <catch2/catch_test_macros.hpp>

#include <rex/ui/android_back.h>

using rex::ui::IsSystemBackKey;

// Android's numbers: event type 1 is a key and 2 a motion; key code 4 is Back;
// sources are keyboard 0x101, d-pad 0x201, gamepad 0x401, joystick 0x1000010.

TEST_CASE("back: the system Back key counts", "[android_back]") {
  CHECK(IsSystemBackKey(1, 4, 0x101));
}

TEST_CASE("back: a controller's Back does not", "[android_back]") {
  CHECK_FALSE(IsSystemBackKey(1, 4, 0x401));
  CHECK_FALSE(IsSystemBackKey(1, 4, 0x201));
  CHECK_FALSE(IsSystemBackKey(1, 4, 0x1000010));
  CHECK_FALSE(IsSystemBackKey(1, 4, 0x101 | 0x401));
}

TEST_CASE("back: other keys and motion events do not", "[android_back]") {
  CHECK_FALSE(IsSystemBackKey(1, 96, 0x101));   // BUTTON_A
  CHECK_FALSE(IsSystemBackKey(1, 111, 0x101));  // ESCAPE
  CHECK_FALSE(IsSystemBackKey(2, 4, 0x101));
}
