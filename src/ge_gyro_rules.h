// ge - ReXGlue Recompiled Project
//
// Gyro aiming: how a reading of the device's gyroscope becomes a turn of the
// view. Nothing here knows about the game, the engine or Android.
//
// Left and right go by which way is up, not by the device's own axes: turning
// yourself turns the view the same whether the device is held upright, flat or
// in between, and rolling it like a steering wheel does nothing. Up and down
// go by the screen's own left-to-right line. A device at rest reports a little
// movement all the time; that is taken out, with a smooth start so the first
// degree of a slow turn does not arrive as a jump.

#pragma once

#include <algorithm>
#include <cmath>
#include <string_view>

namespace ge::gyro {

// In the device's own axes, as Android gives them for the way its screen is
// built: x to the right, y up the screen, z out towards the player.
struct Vec3 {
  float x = 0.0f;
  float y = 0.0f;
  float z = 0.0f;
};

// A turn of the view in degrees, in the senses a mouse gives: right and down
// are positive.
struct Turn {
  float right_deg = 0.0f;
  float down_deg = 0.0f;
};

// In radians a second. Slower than the first, the device is taken to be at
// rest; from the second up a turn counts in full.
inline constexpr float kRestRate = 0.008f;
inline constexpr float kFullRate = 0.030f;
// The longest time one reading is taken to stand for. Readings come every few
// milliseconds; a longer gap means they stopped for a while.
inline constexpr float kLongestStepS = 0.05f;

// rate:     the gyroscope's reading, radians a second about each axis
// up:       which way is up (the gravity sensor's reading), all zero if unknown
// rotation: how the picture is turned on the screen, in quarter turns
//           (Android's Surface.ROTATION_0 to ROTATION_270)
// dt_s:     how long the reading stands for, in seconds
inline Turn TurnFor(Vec3 rate, Vec3 up, int rotation, float dt_s) {
  if (!(dt_s > 0.0f)) {
    return {};
  }
  dt_s = std::min(dt_s, kLongestStepS);

  const float speed = std::sqrt(rate.x * rate.x + rate.y * rate.y + rate.z * rate.z);
  if (speed <= kRestRate) {
    return {};
  }
  if (speed < kFullRate) {
    const float part = (speed - kRestRate) / (kFullRate - kRestRate);
    rate.x *= part;
    rate.y *= part;
    rate.z *= part;
  }

  // The screen's own left-to-right and upright lines, in the device's axes.
  float about_right = 0.0f;
  float about_upright = 0.0f;
  switch (rotation & 3) {
    case 0:
      about_right = rate.x;
      about_upright = rate.y;
      break;
    case 1:
      about_right = -rate.y;
      about_upright = rate.x;
      break;
    case 2:
      about_right = -rate.x;
      about_upright = -rate.y;
      break;
    default:
      about_right = rate.y;
      about_upright = -rate.x;
      break;
  }

  // Anticlockwise seen from above is a turn to the left.
  const float up_length = std::sqrt(up.x * up.x + up.y * up.y + up.z * up.z);
  const float to_left = up_length > 1.0f
                            ? (rate.x * up.x + rate.y * up.y + rate.z * up.z) / up_length
                            : about_upright;

  constexpr float kRadian = 57.29578f;
  return {-to_left * dt_s * kRadian, -about_right * dt_s * kRadian};
}

// When the gyroscope aims.
enum class Mode {
  kOff,
  kAlways,
  kAiming,  // only while the game's aim button is held
};

// The setting's word for it: "off", "always" or "aiming", in any case.
// Anything else reads as off.
constexpr Mode ModeFromSetting(std::string_view word) {
  const auto same = [](std::string_view a, std::string_view b) {
    if (a.size() != b.size()) {
      return false;
    }
    for (size_t i = 0; i < a.size(); ++i) {
      const char c = a[i] >= 'A' && a[i] <= 'Z' ? static_cast<char>(a[i] - 'A' + 'a') : a[i];
      if (c != b[i]) {
        return false;
      }
    }
    return true;
  };
  if (same(word, "always")) {
    return Mode::kAlways;
  }
  if (same(word, "aiming")) {
    return Mode::kAiming;
  }
  return Mode::kOff;
}

// Whether the gyroscope's turn counts right now.
constexpr bool Counts(Mode mode, bool aiming) {
  return mode == Mode::kAlways || (mode == Mode::kAiming && aiming);
}

// The turn as the player has set it: times the speed setting, and swapped
// over where asked. A speed that makes no sense counts as 1.
constexpr Turn Scaled(Turn turn, float speed, bool invert_turn, bool invert_tilt) {
  const float by = speed > 0.0f ? speed : 1.0f;
  return {turn.right_deg * by * (invert_turn ? -1.0f : 1.0f),
          turn.down_deg * by * (invert_tilt ? -1.0f : 1.0f)};
}

// What a turn of the device changes in the game, each as an amount to add.
struct Move {
  float heading_deg = 0.0f;  // the view's heading; more is further right
  float pitch_deg = 0.0f;    // the view's pitch; more is further up
  float turret_rad = 0.0f;   // the tank's turret; more is further right

  constexpr bool Any() const {
    return heading_deg != 0.0f || pitch_deg != 0.0f || turret_rad != 0.0f;
  }
};

// The view turns as far as the device did, whether or not the game's aim
// button is held: the crosshair is left to the stick, because the game pulls
// it back to the middle every frame the stick is at rest, and a nudge to it
// would not hold. In the tank the turn goes to the turret, which the game
// builds the heading from.
constexpr Move MoveFor(Turn turn, bool in_tank) {
  Move move;
  if (in_tank) {
    move.turret_rad = turn.right_deg / 57.29578f;
  } else {
    move.heading_deg = turn.right_deg;
  }
  move.pitch_deg = -turn.down_deg;
  return move;
}

// The game's own "look ahead" setting levels the view again once it has been
// turned far enough up or down without the stick, which would undo the gyro.
// So it is set aside for exactly as long as the gyro is aiming, and the
// player's own choice is put back the frame it is not (the watch, a cutscene,
// the gyro switched off): what the game shows and saves is always the
// player's.
struct LookAheadHold {
  bool held = false;  // the gyro has it set aside
  bool own = false;   // what it was, to put back
};

struct LookAheadWrite {
  bool write = false;  // change the game's setting this frame
  bool on = false;     // to this
};

// Once a frame. counts: the gyro is aiming on this frame. on_now: the game's
// setting as it stands.
constexpr LookAheadWrite HoldLookAhead(LookAheadHold& hold, bool counts, bool on_now) {
  if (counts) {
    if (!hold.held) {
      hold.held = true;
      hold.own = on_now;
    } else if (on_now) {
      hold.own = true;  // the game turned it back on (it read its settings again)
    }
    return {on_now, false};
  }
  if (!hold.held) {
    return {};
  }
  const bool put_back = hold.own;
  hold = {};
  return {put_back, true};
}

// A checkpoint copies the game's memory, its settings among it. The player's
// own choice goes back first, so that the copy never holds what the gyro set
// aside; the gyro takes it again on its next frame. on_now: the game's
// setting as it stands.
constexpr LookAheadWrite BeforeCheckpointSave(LookAheadHold& hold, bool on_now) {
  return HoldLookAhead(hold, /*counts=*/false, on_now);
}

// A checkpoint was loaded: the game's setting is the player's own again, as
// it was copied, and nothing of it is set aside.
constexpr void AfterCheckpointLoad(LookAheadHold& hold) { hold = {}; }

}  // namespace ge::gyro
