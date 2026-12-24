// ge - ReXGlue Recompiled Project
//
// How a stick's push is reshaped before the game sees it: a dead zone round
// the middle, a curve for finer small movements, a speed, and up and down
// swapped over. Nothing here knows about the game or the engine.
//
// The stick is treated as a whole, not as two axes: the dead zone is a circle
// and the direction of a push is kept, so a diagonal is not bent towards an
// axis the way two separate dead zones would bend it.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace ge::sticks {

struct Feel {
  float dead_zone = 0.0f;  // how far from the middle counts as no push, as a part of the way out
  float speed = 1.0f;      // how much of the range a full push reaches; past 1 it is reached sooner
  float curve = 1.0f;      // 1 is even; higher makes small pushes finer and leaves a full push alone
  bool invert_y = false;   // up and down swapped over
};

struct Stick {
  int16_t x = 0;
  int16_t y = 0;  // up is positive
};

inline constexpr float kMostDeadZone = 0.9f;
inline constexpr float kLeastSpeed = 0.1f;
inline constexpr float kMostSpeed = 4.0f;
inline constexpr float kLeastCurve = 0.2f;
inline constexpr float kMostCurve = 5.0f;

// True if this feel changes nothing, so the stick can be passed on as it is.
constexpr bool Untouched(const Feel& feel) {
  return feel.dead_zone <= 0.0f && feel.speed == 1.0f && feel.curve == 1.0f && !feel.invert_y;
}

inline Stick Shape(Stick in, Feel feel) {
  if (Untouched(feel)) {
    return in;
  }
  feel.dead_zone = std::clamp(feel.dead_zone, 0.0f, kMostDeadZone);
  feel.speed = std::clamp(feel.speed, kLeastSpeed, kMostSpeed);
  feel.curve = std::clamp(feel.curve, kLeastCurve, kMostCurve);

  constexpr float kFull = 32767.0f;
  const float x = static_cast<float>(in.x);
  const float y = feel.invert_y ? -static_cast<float>(in.y) : static_cast<float>(in.y);
  const float length = std::hypot(x, y) / kFull;
  if (length <= feel.dead_zone || length <= 0.0f) {
    return {};
  }
  // A stick in a square gate reports more than a full push in its corners.
  // Whatever is past a full push is treated as one, so a corner keeps both of
  // its axes at the end of the range.
  const float push = std::min(length, 1.0f);
  float shaped = (push - feel.dead_zone) / (1.0f - feel.dead_zone);
  if (feel.curve != 1.0f) {
    shaped = std::pow(shaped, feel.curve);
  }
  shaped *= feel.speed;
  const float gain = shaped / push;
  const auto within = [](float value) {
    return static_cast<int16_t>(std::clamp(std::lround(value), -32767L, 32767L));
  };
  return {within(x * gain), within(y * gain)};
}

}  // namespace ge::sticks
