// When the game stands still, and what the menu says about it.

#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ge_hold_rules.h"

using namespace ge::hold;

namespace {

constexpr uint16_t kPadA = 0x1000;
constexpr uint16_t kPadB = 0x2000;

State Asked(uint32_t reasons) {
  State s;
  s.asked = reasons;
  return s;
}

// Stands in for the game's other threads, its timers and the sound device,
// and writes down what it is told.
struct ToldParts {
  std::vector<std::string> told;
  void RestThreadsAndTimers(bool rest) { told.push_back(rest ? "others rest" : "others run"); }
  void RestSound(bool rest) { told.push_back(rest ? "sound rests" : "sound runs"); }
};

}  // namespace

TEST_CASE("hold: the game runs until something asks it to stand still", "[hold]") {
  CHECK_FALSE(ShouldHold(State{}));
  CHECK(ShouldHold(Asked(kMenu)));
  CHECK(ShouldHold(Asked(kAway)));
  CHECK(ShouldHold(Asked(kMenu | kAway)));
}

TEST_CASE("hold: each reason answers to its own setting", "[hold]") {
  State s = Asked(kMenu);
  s.pause_with_menu = false;
  CHECK_FALSE(ShouldHold(s));

  s = Asked(kAway);
  s.pause_when_away = false;
  CHECK_FALSE(ShouldHold(s));

  // Away still holds with the menu's setting off, and the other way round.
  s = Asked(kAway);
  s.pause_with_menu = false;
  CHECK(ShouldHold(s));
  s = Asked(kMenu);
  s.pause_when_away = false;
  CHECK(ShouldHold(s));

  // Both asked, one allowed: held.
  s = Asked(kMenu | kAway);
  s.pause_with_menu = false;
  CHECK(ShouldHold(s));
  s.pause_when_away = false;
  CHECK_FALSE(ShouldHold(s));
}

TEST_CASE("hold: an online session is never held", "[hold]") {
  State s = Asked(kMenu | kAway);
  s.online = true;
  CHECK_FALSE(ShouldHold(s));
}

TEST_CASE("hold: a game that is closing is never held", "[hold]") {
  State s = Asked(kMenu | kAway);
  s.leaving = true;
  CHECK_FALSE(ShouldHold(s));
}

TEST_CASE("hold: the menu says paused only when the game really is", "[hold]") {
  // Held: paused, whatever else.
  CHECK(CaptionFor(Asked(kMenu), true) == Caption::kPaused);
  // Asked for but not standing still yet (it stops at its next frame): nothing.
  CHECK(CaptionFor(Asked(kMenu), false) == Caption::kNone);
  // The player turned pausing with the menu off: nothing to say.
  State s = Asked(kMenu);
  s.pause_with_menu = false;
  CHECK(CaptionFor(s, false) == Caption::kNone);
  // Online: it would be paused, and cannot be.
  s = Asked(kMenu);
  s.online = true;
  CHECK(CaptionFor(s, false) == Caption::kOnlineNotPaused);
  // Online with pausing turned off anyway: nothing to say.
  s.pause_with_menu = false;
  CHECK(CaptionFor(s, false) == Caption::kNone);
}

TEST_CASE("hold: leaving the app brings the menu up when both pauses are on", "[hold]") {
  CHECK(MenuOnLeaving(State{}));
  State s;
  s.pause_when_away = false;
  CHECK_FALSE(MenuOnLeaving(s));
  s = State{};
  s.pause_with_menu = false;
  CHECK_FALSE(MenuOnLeaving(s));
  s = State{};
  s.online = true;  // the menu would cover a game that is still running
  CHECK_FALSE(MenuOnLeaving(s));
  s = State{};
  s.leaving = true;
  CHECK_FALSE(MenuOnLeaving(s));
}

TEST_CASE("hold: a game held while the app is away rests deeply", "[hold]") {
  CHECK(RestsDeeply(Asked(kAway)));
  CHECK(RestsDeeply(Asked(kMenu | kAway)));
  // With the menu open in front somebody is looking at it and using it.
  CHECK_FALSE(RestsDeeply(Asked(kMenu)));
  CHECK_FALSE(RestsDeeply(State{}));

  // Away with that pause switched off: the game runs on, and so do its threads.
  State s = Asked(kAway);
  s.pause_when_away = false;
  CHECK_FALSE(RestsDeeply(s));
  // Held by the open menu and out of sight: it rests all the same.
  s = Asked(kMenu | kAway);
  s.pause_when_away = false;
  CHECK(RestsDeeply(s));

  s = Asked(kMenu | kAway);
  s.online = true;
  CHECK_FALSE(RestsDeeply(s));
  s = Asked(kMenu | kAway);
  s.leaving = true;
  CHECK_FALSE(RestsDeeply(s));
}

TEST_CASE("hold: the held game looks up often with the menu in front, seldom while away",
          "[hold]") {
  CHECK(LookEveryMs(Asked(kMenu)) == 8);
  CHECK(LookEveryMs(Asked(kAway)) == 250);
  CHECK(LookEveryMs(Asked(kMenu | kAway)) == 250);
}

TEST_CASE("hold: what was asked of a held game waits while it rests deeply", "[hold]") {
  // With the menu in front a checkpoint asked for is taken while held.
  CHECK(TakesUpRequests(Asked(kMenu)));
  // Out of sight the game's other threads stand still, and a checkpoint needs
  // them: the sound has to be stopped first, and they are who answers it.
  CHECK_FALSE(TakesUpRequests(Asked(kAway)));
  CHECK_FALSE(TakesUpRequests(Asked(kMenu | kAway)));
}

TEST_CASE("hold: the controller's quiet time starts again while the game rests deeply", "[hold]") {
  CHECK(PadQuietRestarts(Asked(kMenu), /*read_by_others=*/true));
  CHECK_FALSE(PadQuietRestarts(Asked(kMenu), /*read_by_others=*/false));
  // The thread that reads it may be standing still with the others. Counted
  // from when they run again, it gets its time before the menu reads instead.
  CHECK(PadQuietRestarts(Asked(kAway), /*read_by_others=*/false));
  CHECK(PadQuietRestarts(Asked(kMenu | kAway), /*read_by_others=*/false));
}

TEST_CASE("hold: a deep rest tells each part once for each change", "[hold]") {
  ToldParts parts;
  DeepRestOf<ToldParts> rest(parts);
  CHECK_FALSE(rest.Differs(false, false));

  CHECK(rest.Differs(true, false));
  rest.Set(true, false);
  CHECK(parts.told == std::vector<std::string>{"others rest"});
  CHECK_FALSE(rest.Differs(true, false));

  CHECK(rest.Differs(true, true));
  rest.Set(true, true);
  CHECK(parts.told == std::vector<std::string>{"others rest", "sound rests"});
  // Whatever the parts made of it (there may be no sound device at all), it
  // is not asked again: the held thread would do nothing else.
  CHECK_FALSE(rest.Differs(true, true));
  rest.Set(true, true);
  CHECK(parts.told.size() == 2);
}

TEST_CASE("hold: the end of a deep rest wakes the sound with the rest", "[hold]") {
  ToldParts parts;
  DeepRestOf<ToldParts> rest(parts);
  rest.Set(true, true);
  parts.told.clear();

  CHECK(rest.Differs(false, false));
  rest.Set(false, false);

  CHECK(parts.told == std::vector<std::string>{"others run", "sound runs"});
  CHECK_FALSE(rest.Differs(false, false));
}

TEST_CASE("hold: the sound never rests unless the game does", "[hold]") {
  ToldParts parts;
  DeepRestOf<ToldParts> rest(parts);

  CHECK_FALSE(rest.Differs(false, true));
  rest.Set(false, true);

  CHECK(parts.told.empty());
}

TEST_CASE("hold: the sound device rests a moment after the game does", "[hold]") {
  CHECK_FALSE(SoundRests(Asked(kAway), 0));
  CHECK_FALSE(SoundRests(Asked(kAway), 199));
  CHECK(SoundRests(Asked(kAway), 200));
  CHECK(SoundRests(Asked(kMenu | kAway), 60000));
  // Held in front of the player it never does: it has to answer at once.
  CHECK_FALSE(SoundRests(Asked(kMenu), 60000));
  CHECK_FALSE(SoundRests(State{}, 60000));
}

TEST_CASE("hold: a button that closed the menu is kept from the game until let go", "[hold]") {
  HeldOver over;
  // Nothing started: everything passes.
  CHECK(over.Filter(kPadA | kPadB) == (kPadA | kPadB));

  over.Start(kPadB);
  CHECK(over.active());
  CHECK(over.Filter(kPadB) == 0);
  // Another button pressed meanwhile is the player's and passes.
  CHECK(over.Filter(kPadB | kPadA) == kPadA);
  // Let go: from now on it is an ordinary button again.
  CHECK(over.Filter(0) == 0);
  CHECK_FALSE(over.active());
  CHECK(over.Filter(kPadB) == kPadB);

  // Nothing down when the menu closed: nothing kept back.
  over.Start(0);
  CHECK_FALSE(over.active());
  CHECK(over.Filter(kPadA) == kPadA);

  // Two held; each comes back when it is let go, not when the other is.
  over.Start(kPadA | kPadB);
  CHECK(over.Filter(kPadA | kPadB) == 0);
  CHECK(over.Filter(kPadA) == 0);
  CHECK(over.Filter(kPadA | kPadB) == kPadB);
  CHECK(over.Filter(0) == 0);
  CHECK(over.Filter(kPadA) == kPadA);
}
