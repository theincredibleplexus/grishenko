// The controller as the pause menu needs it: the buttons, the triggers and the
// left stick, small enough to hand between threads in one 64-bit atomic.
//
// Nothing here includes the engine, so it can be unit-tested on its own
// (tests/menu_pad_test.cpp).

#pragma once

#include <cstdint>

namespace ge::inputmap {

struct Snapshot {
  uint16_t buttons = 0;
  uint8_t left_trigger = 0;
  uint8_t right_trigger = 0;
  int8_t left_x = 0;  // -127..127, right is positive
  int8_t left_y = 0;  // -127..127, up is positive
};

// The controller's 16-bit stick axis as a signed byte.
constexpr int8_t StickToByte(int16_t value) {
  const int scaled = value / 258;  // 32767 -> 127, -32768 -> -127
  return static_cast<int8_t>(scaled < -127 ? -127 : (scaled > 127 ? 127 : scaled));
}

constexpr uint64_t PackSnapshot(const Snapshot& s) {
  return static_cast<uint64_t>(s.buttons) | (static_cast<uint64_t>(s.left_trigger) << 16) |
         (static_cast<uint64_t>(s.right_trigger) << 24) |
         (static_cast<uint64_t>(static_cast<uint8_t>(s.left_x)) << 32) |
         (static_cast<uint64_t>(static_cast<uint8_t>(s.left_y)) << 40);
}

constexpr Snapshot UnpackSnapshot(uint64_t packed) {
  Snapshot s;
  s.buttons = static_cast<uint16_t>(packed & 0xFFFF);
  s.left_trigger = static_cast<uint8_t>((packed >> 16) & 0xFF);
  s.right_trigger = static_cast<uint8_t>((packed >> 24) & 0xFF);
  s.left_x = static_cast<int8_t>(static_cast<uint8_t>((packed >> 32) & 0xFF));
  s.left_y = static_cast<int8_t>(static_cast<uint8_t>((packed >> 40) & 0xFF));
  return s;
}

}  // namespace ge::inputmap
