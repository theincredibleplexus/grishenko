// ge - ReXGlue Recompiled Project
//
// When the game gives up the larger resolution because the device runs hot.
//
// What can be done about heat is narrow, and was measured on an Odin 3 Portal
// in the Dam mission before this was written:
//  - Only the drawn size costs anything. At 1280 x 720 the GPU is half idle and
//    the game holds 60; at 2560 x 1440 the GPU is flat out, the game drops to
//    about 45, and the device climbs toward its limit within two minutes.
//    Anti-aliasing and texture sharpness cost nothing that shows.
//  - The drawn size only changes at a start.
//  - Showing fewer frames is not an option: the game counts screen refreshes as
//    time, so 30 a second is the game at half speed.
// So the one useful thing is to go back to the smaller size for the next start,
// and say so. Nothing here knows the engine, so the rule can be unit-tested
// (tests/heat_rules_test.cpp).

#pragma once

#include <cstdint>

namespace ge::heat {

// Android's heat scale (PowerManager.THERMAL_STATUS_*): 0 none, 1 light,
// 2 moderate, 3 severe, and on up to 6. kUnknown: the device cannot say.
inline constexpr int kUnknown = -1;
inline constexpr int kNone = 0;
inline constexpr int kLight = 1;
inline constexpr int kModerate = 2;
inline constexpr int kSevere = 3;

// From here the device counts as hot: Android has begun to slow it down.
inline constexpr int kHotFrom = kModerate;

// ...and it has to stay so this long without a break before the game acts.
inline constexpr uint32_t kHotSeconds = 60;

struct Watch {
  uint32_t hot_seconds = 0;  // how long the device has been hot without a break
  bool acted = false;        // the game has stepped down this session
};

// One reading, `step` seconds after the one before. True on the one occasion
// the game should go back to the smaller resolution.
//   wanted         the player's switch
//   scale_running  the scale this session started with: what is being drawn
//   scale_saved    the scale the settings hold now: what the next start will use
// Both scales have to be above 1. Running the smaller, there is nothing to
// give up (and heat says nothing about a larger one that has not run yet);
// with the smaller already saved, the player has done it themselves.
inline bool Step(Watch& w, int status, bool wanted, int scale_running, int scale_saved,
                 uint32_t step) {
  const bool counts =
      wanted && !w.acted && status >= kHotFrom && scale_running > 1 && scale_saved > 1;
  if (!counts) {
    w.hot_seconds = 0;
    return false;
  }
  w.hot_seconds += step;
  if (w.hot_seconds < kHotSeconds) {
    return false;
  }
  w.acted = true;
  w.hot_seconds = 0;
  return true;
}

}  // namespace ge::heat
