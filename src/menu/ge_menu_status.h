// ge - ReXGlue Recompiled Project
//
// The clock and the battery reading at the foot of the menu's left column:
// what a player in the middle of a game opens a menu to find out. Nothing here
// knows the engine or the drawing library, so it can be unit-tested
// (tests/menu_status_test.cpp).

#pragma once

#include <string>

namespace ge::menu {

// The time of day, in pieces: the display font has no colon, so the drawing
// puts its own two dots between the hours and the minutes.
struct Clock {
  bool known = false;
  std::string hours;    // "21", or "9" on a 12 hour device
  std::string minutes;  // always two digits
  std::string suffix;   // "AM" / "PM" on a 12 hour device, else empty
  bool operator==(const Clock&) const = default;
};

inline Clock ClockFor(int hour, int minute, bool twenty_four) {
  Clock clock;
  if (hour < 0 || hour > 23 || minute < 0 || minute > 59) {
    return clock;
  }
  const auto two = [](int n) { return std::string(n < 10 ? "0" : "") + std::to_string(n); };
  clock.known = true;
  clock.minutes = two(minute);
  if (twenty_four) {
    clock.hours = two(hour);
    return clock;
  }
  const int twelve = hour % 12 == 0 ? 12 : hour % 12;
  clock.hours = std::to_string(twelve);
  clock.suffix = hour < 12 ? "AM" : "PM";
  return clock;
}

struct Battery {
  bool known = false;
  int percent = 0;
  bool charging = false;
  bool operator==(const Battery&) const = default;
};

// From the one number the shell sends (ge::shell::BatteryStatus): the charge
// in percent, plus 1000 while charging; anything else is "cannot say".
inline Battery BatteryFor(int raw) {
  Battery battery;
  const bool charging = raw >= 1000;
  const int percent = charging ? raw - 1000 : raw;
  if (raw < 0 || percent > 100) {
    return battery;
  }
  battery.known = true;
  battery.percent = percent;
  battery.charging = charging;
  return battery;
}

// Low enough to say so in red.
inline bool RunningOut(const Battery& battery) {
  return battery.known && !battery.charging && battery.percent <= 15;
}

}  // namespace ge::menu
