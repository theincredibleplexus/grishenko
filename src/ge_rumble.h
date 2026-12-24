// ge - ReXGlue Recompiled Project
//
// The game's rumble as the player has set it: off, turned down or up, and on
// Android sent to the controller's own motors or to the device's
// (ge_rumble_rules.h has the rules).

#pragma once

namespace ge::rumble {

// Once, at startup. From then on every rumble request the game makes passes
// through here before anything shakes.
void Init();

}  // namespace ge::rumble
