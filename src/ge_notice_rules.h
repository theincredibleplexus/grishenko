// ge - ReXGlue Recompiled Project
//
// How long a line put up over the game stays, and how it comes and goes.
// Nothing here knows the engine, so it can be unit-tested
// (tests/notice_rules_test.cpp).

#pragma once

#include <cstdint>

namespace ge::notice {

// A notice is two lines at most and is read in the middle of a game.
inline constexpr uint32_t kShowMs = 7000;
inline constexpr uint32_t kFadeMs = 250;

// How strongly a notice put up at `since` is drawn at `now`, both on one
// millisecond clock that may wrap: 0 before it is seen and once it has gone,
// 1 while it stands.
inline float Strength(uint32_t now, uint32_t since) {
  const uint32_t age = now - since;
  if (age >= kShowMs) {
    return 0.0f;
  }
  if (age < kFadeMs) {
    return static_cast<float>(age) / static_cast<float>(kFadeMs);
  }
  const uint32_t left = kShowMs - age;
  if (left < kFadeMs) {
    return static_cast<float>(left) / static_cast<float>(kFadeMs);
  }
  return 1.0f;
}

}  // namespace ge::notice
