// ge - ReXGlue Recompiled Project
//
// Watching the device's heat while the game runs at the larger resolution, and
// going back to the smaller one for the next start if it stays hot. The rule
// is in ge_heat_rules.h; this is the part that reads the device and the
// settings.
#pragma once

#include <functional>

namespace ge::heat {

// Once, at start-up, after the settings are loaded. `step_down` is called on
// the watching thread the one time the rule says to go back to the smaller
// resolution; it should set the setting, save it and tell the player.
void Start(std::function<void()> step_down);

// The app is closing: `step_down` is not called from here on.
void Stop();

}  // namespace ge::heat
