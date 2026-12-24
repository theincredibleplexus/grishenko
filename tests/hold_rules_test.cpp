// When the game stands still, and what the menu says about it.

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

TEST_CASE("hold: a button that closed the menu is kept from the game until let go",
          "[hold]") {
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
