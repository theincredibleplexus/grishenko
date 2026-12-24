// Turns the controller's state into menu inputs: one input for each press,
// held directions that repeat, and the left stick standing in for the d-pad.
//
// Unit-tested in tests/menu_pad_test.cpp.

#pragma once

#include <cstdint>
#include <vector>

#include "ge_menu_nav.h"

namespace ge::menu {

// The controller at one moment. Button bits are the controller's own: up
// 0x0001, down 0x0002, left 0x0004, right 0x0008, LB 0x0100, RB 0x0200,
// A 0x1000, B 0x2000. The stick is -127..127, up and right positive.
struct PadSample {
  uint16_t buttons = 0;
  int8_t lx = 0;
  int8_t ly = 0;
};

class PadReader {
 public:
  // Seconds a direction is held before it repeats, then between repeats.
  static constexpr double kFirstRepeat = 0.40;
  static constexpr double kNextRepeat = 0.09;
  // How far the stick must lean to count, and how far back before it lets go.
  static constexpr int kStickOn = 64;
  static constexpr int kStickOff = 38;

  // Call when the menu opens: whatever is held at that moment does not count
  // until it has been released.
  void Reset();

  // A is accept, B is back, LB and RB change section. Directions repeat while
  // held; a long gap between calls is one step, never a burst.
  std::vector<Input> Update(const PadSample& now, double seconds_since_last);

 private:
  enum Key : uint8_t { kKeyUp, kKeyDown, kKeyLeft, kKeyRight, kKeyAccept, kKeyBack, kKeyPrev, kKeyNext, kKeyCount };
  enum class Lean : uint8_t { kNone, kUp, kDown, kLeft, kRight };

  Lean stick_ = Lean::kNone;
  uint8_t held_ = 0;     // keys that were down, and counted, last time
  uint8_t ignored_ = 0;  // keys held since Reset
  bool reset_pending_ = false;
  double repeat_in_[4] = {};
};

}  // namespace ge::menu
