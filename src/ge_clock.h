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

// Whether the device shows times as 21:05 (true) or 9:05 PM. Asks the device,
// so not for every frame.
bool TwentyFourHour();

}  // namespace ge::clock
