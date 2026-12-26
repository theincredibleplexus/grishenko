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

// True if the game stands still out of sight: held, with the app not in
// front. Nobody is looking and nothing can be asked of it, so it should cost
// as near to nothing as it can. Android counts the processor time of an app
// in the background and, on battery, ends one that goes on using 2 per cent
// of a core or more after a quarter of an hour; a game held the ordinary way
// used more than that. With the menu open in front it is held the ordinary
// way: somebody is looking at the menu and working it.
constexpr bool RestsDeeply(const State& s) {
  return ShouldHold(s) && (s.asked & kAway) != 0;
}

// How often the held game's main thread looks up, in milliseconds. It is
// woken at once when what is asked of it changes; this is for the rest of
// what it does while held, which is to read the controller for the menu and
// to carry out what the menu asks. Out of sight there is none of either.
constexpr int LookEveryMs(const State& s) {
  return RestsDeeply(s) ? 250 : 8;
}

// Whether the sound device rests too, resting_for_ms after the game began to
// rest deeply. A moment later than the rest of it: a hold begins with a short
// fade to silence, and a device stopped in the middle of that would play the
// end of it on the way back.
constexpr bool SoundRests(const State& s, int resting_for_ms) {
  return RestsDeeply(s) && resting_for_ms >= 200;
}

// Whether what was asked of the held game (a checkpoint) is taken up now.
// Not while it rests deeply. A checkpoint stops the sound before it stops the
// game's other threads, because the sound's worker may be in the middle of a
// call into the game that only one of those threads can answer; resting
// deeply they stand still already, and the sound would never stop. What was
// asked waits until the game is back in sight.
constexpr bool TakesUpRequests(const State& s) {
  return !RestsDeeply(s);
}

// The held game's main thread reads the controller for the menu only once
// nobody else has read it for a while: two threads reading at once is what
// that avoids. True if that time starts again at this look: another thread
// has read it, or the game rests deeply. Resting deeply the thread that
// reads it may be standing still with the others, so the time is counted from
// when they run again.
constexpr bool PadQuietRestarts(const State& s, bool read_by_others) {
  return read_by_others || RestsDeeply(s);
}

// What is put to rest on top of the hold while the game rests deeply, and
// woken when that ends: which of it is resting now, so that each part is told
// once for each change. Parts does the telling (ge_hold.cpp; a stand-in in a
// test):
//   void RestThreadsAndTimers(bool rest);  // the game's other threads and its timers
//   void RestSound(bool rest);             // the sound device
// What is resting is what was asked for, whatever Parts made of it: a part
// that is not there is not asked over and over.
template <typename Parts>
class DeepRestOf {
 public:
  explicit DeepRestOf(Parts& parts) : parts_(parts) {}

  // True if Set() with the same arguments would change anything.
  bool Differs(bool deep, bool sound) const { return deep != deep_ || (deep && sound) != sound_; }

  // deep: RestsDeeply. sound: SoundRests; the sound device never rests unless
  // the rest of it does.
  void Set(bool deep, bool sound) {
    sound = deep && sound;
    if (deep != deep_) {
      deep_ = deep;
      parts_.RestThreadsAndTimers(deep);
    }
    if (sound != sound_) {
      sound_ = sound;
      parts_.RestSound(sound);
    }
  }

 private:
  Parts& parts_;
  bool deep_ = false;
  bool sound_ = false;
};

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
