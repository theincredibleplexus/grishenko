// ge - ReXGlue Recompiled Project
//
// The time of day where the player is, for the menu's clock.
#pragma once

namespace ge::clock {

struct Time {
  int hour = -1;  // 0 to 23; -1 if the time could not be read
  int minute = -1;
};

Time Local();

// The date and time, for naming a file by when it was made. All zero if the
// time could not be read.
struct Moment {
  int year = 0;
  int month = 0;  // 1 to 12
  int day = 0;
  int hour = 0;
  int minute = 0;
  int second = 0;
};

Moment LocalMoment();

// Whether the device shows times as 21:05 (true) or 9:05 PM. Asks the device,
// so not for every frame.
bool TwentyFourHour();

}  // namespace ge::clock
