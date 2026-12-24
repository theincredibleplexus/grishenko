// ge - ReXGlue Recompiled Project
//
// When the game stands still: the rules, with nothing of the engine in them so
// that they can be tested by themselves (tests/hold_rules_test.cpp).
// ge_hold.cpp does the standing still.

#pragma once

#include <cstdint>

namespace ge::hold {

// Who is asking for the game to stand still.
enum Reason : uint32_t {
  kMenu = 1u << 0,  // the settings menu is open
  kAway = 1u << 1,  // the app is not in front: Home, another app, screen off
};

struct State {
  uint32_t asked = 0;  // the Reason bits being asked for now
  // The player's two settings.
  bool pause_with_menu = true;
  bool pause_when_away = true;
  // A network session is live. The other players' games carry on, so this one
  // cannot be stopped without dropping out of step with them.
  bool online = false;
  // The game is closing. Its threads have to run to be shut down.
  bool leaving = false;
};

// True if the game should be standing still.
constexpr bool ShouldHold(const State& s) {
  if (s.leaving || s.online) {
    return false;
  }
  return ((s.asked & kMenu) != 0 && s.pause_with_menu) ||
         ((s.asked & kAway) != 0 && s.pause_when_away);
}

// What the menu says about it.
enum class Caption {
  kNone,
  kPaused,           // "GAME PAUSED"
  kOnlineNotPaused,  // "ONLINE - NOT PAUSED"
};

// held: the game really is standing still at this moment. It stops at the end
// of the frame it is drawing, so for an instant after the menu opens it is
// asked for and not yet true; the menu does not claim it before it is.
constexpr Caption CaptionFor(const State& s, bool held) {
  if (held) {
    return Caption::kPaused;
  }
  if (s.online && !s.leaving && (s.asked & kMenu) != 0 && s.pause_with_menu) {
    return Caption::kOnlineNotPaused;
  }
  return Caption::kNone;
}

// Whether leaving the app should also bring the menu up, so that the player
// comes back to a paused game and starts it again when ready, instead of
// being dropped into it the moment the screen returns.
constexpr bool MenuOnLeaving(const State& s) {
  return !s.leaving && !s.online && s.pause_when_away && s.pause_with_menu;
}

// The menu is closed with a button the game uses too. Buttons still down at
// that moment are kept from the game, each until it has been let go, so that
// closing the menu does not also fire, reload or open a door.
class HeldOver {
 public:
  // down: the buttons down as the menu closes.
  void Start(uint16_t down) { kept_ = down; }

  // The buttons the game may see, given those really down now.
  uint16_t Filter(uint16_t down) {
    kept_ = static_cast<uint16_t>(kept_ & down);
    return static_cast<uint16_t>(down & ~kept_);
  }

  bool active() const { return kept_ != 0; }

 private:
  uint16_t kept_ = 0;
};

}  // namespace ge::hold
