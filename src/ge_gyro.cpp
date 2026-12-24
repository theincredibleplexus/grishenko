// ge - ReXGlue Recompiled Project
//
// Gyro aiming: the settings, and the part that is the same everywhere. See
// ge_gyro.h. The reading of the sensor is in ge_android_gyro.cpp.

#include "ge_gyro.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <string>

#include <rex/cvar.h>
#include <rex/logging.h>

REXCVAR_DEFINE_STRING(ge_gyro_aim, "off", "Input/Gyro",
                      "Aim by turning the device: off, always, or aiming (only while the "
                      "game's aim button is held)")
    .allowed({"off", "always", "aiming"});
REXCVAR_DEFINE_DOUBLE(ge_gyro_speed, 1.0, "Input/Gyro",
                      "How far the view turns for a turn of the device (1 = the same angle)")
    .range(0.2, 4.0);
REXCVAR_DEFINE_BOOL(ge_gyro_invert_turn, false, "Input/Gyro",
                    "Gyro aiming: left and right swapped over");
REXCVAR_DEFINE_BOOL(ge_gyro_invert_tilt, false, "Input/Gyro",
                    "Gyro aiming: up and down swapped over");

// For trying the look of it at a desk, where nothing can turn the device.
REXCVAR_DEFINE_DOUBLE(ge_gyro_demo_turn, 0.0, "Input/Gyro",
                      "Testing: behave as if the device were turning right at this many "
                      "degrees a second")
    .range(-360.0, 360.0);
REXCVAR_DEFINE_DOUBLE(ge_gyro_demo_tilt, 0.0, "Input/Gyro",
                      "Testing: behave as if the device were tilting down at this many "
                      "degrees a second")
    .range(-360.0, 360.0);

namespace ge::gyro {
namespace {

// What Wanted last found, for the thread that reads the sensor: the setting
// is a word, and a word cannot be read safely while the menu may be changing
// it. The game's thread can read it, because the menu holds the game still.
std::atomic<bool> g_wanted{false};

// The game's thread only.
Turn Pretended() {
  using Clock = std::chrono::steady_clock;
  static Clock::time_point last{};
  const Clock::time_point now = Clock::now();
  const float dt_s = last == Clock::time_point{}
                         ? 0.0f
                         : std::min(0.1f, std::chrono::duration<float>(now - last).count());
  last = now;
  const float turn = static_cast<float>(REXCVAR_GET(ge_gyro_demo_turn));
  const float tilt = static_cast<float>(REXCVAR_GET(ge_gyro_demo_tilt));
  return {turn * dt_s, tilt * dt_s};
}

}  // namespace

Turn Take() {
  const Turn real = detail::FromSensor();
  const Turn pretended = Pretended();
  return {real.right_deg + pretended.right_deg, real.down_deg + pretended.down_deg};
}

void Note(const Turn& turned, const Move& move, bool aiming, float heading_before,
          float heading_after, float pitch_before, float pitch_after) {
  constexpr int kLines = 12;
  static int lines = 0;
  static int frames = 0;
  static Turn sum;
  static Move moved;
  static float heading_at_start = 0.0f;
  static float pitch_at_start = 0.0f;
  static std::chrono::steady_clock::time_point since{};
  if (lines >= kLines) {
    return;
  }
  const auto now = std::chrono::steady_clock::now();
  if (frames == 0) {
    since = now;
    heading_at_start = heading_before;
    pitch_at_start = pitch_before;
  }
  ++frames;
  sum.right_deg += turned.right_deg;
  sum.down_deg += turned.down_deg;
  moved.heading_deg += move.heading_deg;
  moved.pitch_deg += move.pitch_deg;
  moved.turret_rad += move.turret_rad;
  const float seconds = std::chrono::duration<float>(now - since).count();
  if (seconds < 1.0f) {
    return;
  }
  // A device lying still gives a few stray crumbs a second. Those are not
  // worth one of the lines; a turn somebody made is.
  const bool worth_a_line = std::fabs(sum.right_deg) >= 0.5f || std::fabs(sum.down_deg) >= 0.5f;
  if (!worth_a_line) {
    frames = 0;
    sum = {};
    moved = {};
    return;
  }
  ++lines;
  REXKRNL_INFO("GEGYRO view: in {:.2f} s ({} frames) the device turned {:.2f} right, {:.2f} "
               "down; asked of the game: heading {:+.2f}, pitch {:+.2f}, turret {:+.3f} rad; "
               "the game's heading {:.2f} -> {:.2f}, pitch {:.2f} -> {:.2f}{}",
               seconds, frames, sum.right_deg, sum.down_deg, moved.heading_deg, moved.pitch_deg,
               moved.turret_rad, heading_at_start, heading_after, pitch_at_start, pitch_after,
               aiming ? " (aim button held)" : "");
  frames = 0;
  sum = {};
  moved = {};
}

bool Wanted() {
  const std::string when = REXCVAR_GET(ge_gyro_aim);
  const bool wanted = ModeFromSetting(when) != Mode::kOff;
  g_wanted.store(wanted, std::memory_order_relaxed);
  return wanted;
}

bool detail::WantedWhenLastAsked() {
  return g_wanted.load(std::memory_order_relaxed);
}

bool CountsNow(bool aiming) {
  const std::string when = REXCVAR_GET(ge_gyro_aim);
  return Counts(ModeFromSetting(when), aiming);
}

void NoteLookAhead(bool on) {
  static int lines = 0;
  if (lines < 16) {
    ++lines;
    REXKRNL_INFO(on ? "GEGYRO the game's look-ahead is back on, as the player has it"
                    : "GEGYRO the game's look-ahead is set aside while the gyro aims");
  }
}

Turn AsSet(Turn turned, bool aiming) {
  if (!CountsNow(aiming)) {
    return {};
  }
  return Scaled(turned, static_cast<float>(REXCVAR_GET(ge_gyro_speed)),
                REXCVAR_GET(ge_gyro_invert_turn), REXCVAR_GET(ge_gyro_invert_tilt));
}

#if !defined(__ANDROID__)

void Start() {}
bool Available() { return false; }
Turn detail::FromSensor() { return {}; }

#endif

}  // namespace ge::gyro
