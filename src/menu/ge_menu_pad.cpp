// Controller reading for the pause menu. See ge_menu_pad.h.

#include "ge_menu_pad.h"

#include <cstdlib>

namespace ge::menu {
namespace {

constexpr uint16_t kPadUp = 0x0001;
constexpr uint16_t kPadDown = 0x0002;
constexpr uint16_t kPadLeft = 0x0004;
constexpr uint16_t kPadRight = 0x0008;
constexpr uint16_t kPadLB = 0x0100;
constexpr uint16_t kPadRB = 0x0200;
constexpr uint16_t kPadA = 0x1000;
constexpr uint16_t kPadB = 0x2000;

constexpr Input kInputs[] = {Input::kUp,     Input::kDown, Input::kLeft,        Input::kRight,
                             Input::kAccept, Input::kBack, Input::kPrevSection, Input::kNextSection};

// Float sums of frame times land a hair short of the mark (0.1 four times is
// not quite 0.4); this much early is on time.
constexpr double kOnTime = 1e-9;

}  // namespace

void PadReader::Reset() {
  reset_pending_ = true;
  held_ = 0;
  stick_ = Lean::kNone;
}

std::vector<Input> PadReader::Update(const PadSample& now, double seconds_since_last) {
  // The stick leans one way at a time: the way it leans most. Pushed down and
  // a little to the side it moves down the page and does not also change the
  // value of the row it passes.
  const int x = now.lx;
  const int y = now.ly;
  int along = 0;
  switch (stick_) {
    case Lean::kUp:    along = y;  break;
    case Lean::kDown:  along = -y; break;
    case Lean::kLeft:  along = -x; break;
    case Lean::kRight: along = x;  break;
    case Lean::kNone:  break;
  }
  if (stick_ != Lean::kNone && along < kStickOff) {
    stick_ = Lean::kNone;
  }
  if (stick_ == Lean::kNone) {
    if (std::abs(y) >= std::abs(x)) {
      if (std::abs(y) >= kStickOn) {
        stick_ = y > 0 ? Lean::kUp : Lean::kDown;
      }
    } else if (std::abs(x) >= kStickOn) {
      stick_ = x > 0 ? Lean::kRight : Lean::kLeft;
    }
  }

  uint8_t down = 0;
  const auto set = [&down](Key key, bool on) {
    if (on) {
      down = static_cast<uint8_t>(down | (1u << key));
    }
  };
  set(kKeyUp, (now.buttons & kPadUp) != 0 || stick_ == Lean::kUp);
  set(kKeyDown, (now.buttons & kPadDown) != 0 || stick_ == Lean::kDown);
  set(kKeyLeft, (now.buttons & kPadLeft) != 0 || stick_ == Lean::kLeft);
  set(kKeyRight, (now.buttons & kPadRight) != 0 || stick_ == Lean::kRight);
  set(kKeyAccept, (now.buttons & kPadA) != 0);
  set(kKeyBack, (now.buttons & kPadB) != 0);
  set(kKeyPrev, (now.buttons & kPadLB) != 0);
  set(kKeyNext, (now.buttons & kPadRB) != 0);

  if (reset_pending_) {
    reset_pending_ = false;
    ignored_ = down;
  } else {
    ignored_ = static_cast<uint8_t>(ignored_ & down);  // released: counts again
  }
  const uint8_t counted = static_cast<uint8_t>(down & ~ignored_);

  std::vector<Input> out;
  for (int key = 0; key < kKeyCount; ++key) {
    const uint8_t bit = static_cast<uint8_t>(1u << key);
    if ((counted & bit) == 0) {
      continue;
    }
    const bool direction = key <= kKeyRight;
    if ((held_ & bit) == 0) {
      out.push_back(kInputs[key]);
      if (direction) {
        repeat_in_[key] = kFirstRepeat;
      }
    } else if (direction) {
      repeat_in_[key] -= seconds_since_last;
      if (repeat_in_[key] <= kOnTime) {
        out.push_back(kInputs[key]);
        repeat_in_[key] = kNextRepeat;
      }
    }
  }
  held_ = counted;
  return out;
}

}  // namespace ge::menu
