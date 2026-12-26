/**
 * @file        android_back.h
 * @brief       Recognising Android's system Back key
 *
 * @license     BSD 3-Clause License
 */

#pragma once

#include <cstdint>

namespace rex::ui {

// Android's own numbers, repeated as plain integers so this compiles and can
// be tested without the NDK headers.
inline constexpr int32_t kAndroidEventTypeKey = 1;          // AINPUT_EVENT_TYPE_KEY
inline constexpr int32_t kAndroidKeyCodeBack = 4;           // AKEYCODE_BACK
inline constexpr int32_t kAndroidSourceDpadBit = 0x200;     // AINPUT_SOURCE_DPAD, less its class
inline constexpr int32_t kAndroidSourceGamepadBit = 0x400;  // AINPUT_SOURCE_GAMEPAD, less its class
inline constexpr int32_t kAndroidSourceClassJoystick = 0x10;

/**
 * True for the system Back key or gesture: a Back key event that did not come
 * from a game controller.
 *
 * Controllers can send Back too (some map a face button to it), and those
 * belong to the game. The system's own Back arrives from a keyboard-class
 * source, and if nobody takes it Android closes the screen.
 */
constexpr bool IsSystemBackKey(int32_t event_type, int32_t key_code, int32_t source) {
  const int32_t controller_bits =
      kAndroidSourceGamepadBit | kAndroidSourceDpadBit | kAndroidSourceClassJoystick;
  return event_type == kAndroidEventTypeKey && key_code == kAndroidKeyCodeBack &&
         (source & controller_bits) == 0;
}

}  // namespace rex::ui
