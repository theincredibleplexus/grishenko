// ge - ReXGlue Recompiled Project
//
// The game's rumble as the player has set it. See ge_rumble.h.

#include "ge_rumble.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <string>

#include <rex/cvar.h>
#include <rex/input/input_system.h>
#include <rex/logging.h>

#include "ge_android_shell.h"
#include "ge_rumble_rules.h"

REXCVAR_DEFINE_BOOL(ge_rumble, true, "Input/Gamepad", "Rumble");
REXCVAR_DEFINE_DOUBLE(ge_rumble_strength, 100.0, "Input/Gamepad",
                      "Rumble strength, as a percentage of what the game asks for")
    .range(0.0, 200.0);
REXCVAR_DEFINE_STRING(ge_rumble_with, "auto", "Input/Gamepad",
                      "Android: what shakes - auto (the controller if it has motors, else the "
                      "device), controller, or device")
    .allowed({"auto", "controller", "device"});

namespace ge::rumble {
namespace {

// A few lines a run, so that a log shows whether the game asks for rumble at
// all and what became of it.
void LogRequest(uint16_t asked_left, uint16_t asked_right, uint16_t left, uint16_t right) {
  constexpr int kMostLines = 24;
  static std::atomic<int> logged{0};
  static std::atomic<uint64_t> last{~0ull};
  const uint64_t request = (static_cast<uint64_t>(asked_left) << 48) |
                           (static_cast<uint64_t>(asked_right) << 32) |
                           (static_cast<uint64_t>(left) << 16) | right;
  if (logged.load(std::memory_order_relaxed) >= kMostLines ||
      last.exchange(request, std::memory_order_relaxed) == request) {
    return;
  }
  if (logged.fetch_add(1, std::memory_order_relaxed) < kMostLines) {
    REXKRNL_INFO("GERUMBLE the game asks left={} right={} -> passed on left={} right={}",
                 asked_left, asked_right, left, right);
  }
}

#if defined(__ANDROID__)

// The Android side is told of a request when it differs from the last, and
// again every so often while it stands, so that it can keep a long rumble
// going. A game that repeats itself every frame costs one call in thirty.
void TellShell(uint16_t left, uint16_t right, With with) {
  using Clock = std::chrono::steady_clock;
  static std::mutex mutex;
  static uint16_t last_left = 0;
  static uint16_t last_right = 0;
  static With last_with = With::kAutomatic;
  static Clock::time_point last_told{};
  {
    std::lock_guard<std::mutex> lock(mutex);
    const Clock::time_point now = Clock::now();
    const bool same = left == last_left && right == last_right && with == last_with;
    const bool nothing = left == 0 && right == 0;
    if (same && (nothing || now - last_told < std::chrono::milliseconds(500))) {
      return;
    }
    last_left = left;
    last_right = right;
    last_with = with;
    last_told = now;
  }
  shell::Rumble(left, right, static_cast<int>(with));
}

#endif

// rex::input::VibrationFilter, on whichever thread asked.
bool OnVibration(uint32_t user_index, rex::input::X_INPUT_VIBRATION* vibration) {
  const bool on = REXCVAR_GET(ge_rumble);
  const double percent = REXCVAR_GET(ge_rumble_strength);
  const uint16_t asked_left = static_cast<uint16_t>(vibration->left_motor_speed);
  const uint16_t asked_right = static_cast<uint16_t>(vibration->right_motor_speed);
  const uint16_t left = Scaled(asked_left, on, percent);
  const uint16_t right = Scaled(asked_right, on, percent);
  vibration->left_motor_speed = left;
  vibration->right_motor_speed = right;
  if (user_index == 0) {
    LogRequest(asked_left, asked_right, left, right);
  }
#if defined(__ANDROID__)
  if (user_index == 0) {
    // The shell makes the rumble: it knows whether the controller has motors
    // of its own. The engine's driver, which can only pulse the device, is
    // left out of it.
    const std::string with = REXCVAR_GET(ge_rumble_with);
    TellShell(left, right, WithFromSetting(with));
    return true;
  }
#endif
  return false;
}

}  // namespace

void Init() {
  rex::input::SetVibrationFilter(&OnVibration);
}

}  // namespace ge::rumble
