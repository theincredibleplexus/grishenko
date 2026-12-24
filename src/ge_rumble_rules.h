// ge - ReXGlue Recompiled Project
//
// How strong the game's rumble is passed on, and where the player has said it
// should go. Nothing here knows about the game or the engine.

#pragma once

#include <cstdint>
#include <string_view>

namespace ge::rumble {

// The strength setting is a percentage; past this it is not turned up further.
inline constexpr double kMostPercent = 200.0;

// One motor's speed as it is passed on. Off gives nothing. Something asked
// for at any strength above nothing gives something: to a controller nothing
// means stop, and a small request must not turn into one.
constexpr uint16_t Scaled(uint16_t speed, bool on, double percent) {
  if (!on || speed == 0 || !(percent > 0.0)) {
    return 0;
  }
  if (percent > kMostPercent) {
    percent = kMostPercent;
  }
  const double scaled = static_cast<double>(speed) * percent / 100.0;
  if (scaled >= 65535.0) {
    return 65535;
  }
  const auto rounded = static_cast<uint32_t>(scaled + 0.5);
  return rounded == 0 ? uint16_t{1} : static_cast<uint16_t>(rounded);
}

// Where rumble goes on a device that could shake in two places. The numbers
// are the ones the Android side (Rumble.java) knows them by.
enum class With : int {
  kAutomatic = 0,   // the controller if it has motors, else the device
  kController = 1,
  kDevice = 2,
};

// The setting's word for it: "auto", "controller" or "device", in any case.
// Anything else reads as automatic.
constexpr With WithFromSetting(std::string_view word) {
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
  if (same(word, "controller")) {
    return With::kController;
  }
  if (same(word, "device")) {
    return With::kDevice;
  }
  return With::kAutomatic;
}

}  // namespace ge::rumble
