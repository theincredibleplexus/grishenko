// The weapon wheel: what a press, a hold and the stick each do.

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <string_view>

#include "ge_gamestate.h"
#include "ge_weapon_names.h"
#include "ge_wheel_rules.h"

using namespace ge::wheel;

namespace {

constexpr int kFull = 32767;

// Plays a controller into the wheel, one reading every 16 ms as the game does.
struct Bench {
  Wheel wheel;
  In in;
  Out out;

  Bench() {
    in.can_open = true;
    in.count = 4;
    in.in_hand = 0;
  }

  Out Step() {
    in.now_ms += 16;
    out = wheel.Step(in);
    return out;
  }

  // Readings until ms more have gone by. Returns the last one.
  Out Run(uint32_t ms) {
    const uint32_t until = in.now_ms + ms;
    while (in.now_ms < until) {
      Step();
    }
    return out;
  }

  // The weapon button goes down and stays down until the wheel is open.
  void Open() {
    in.button = true;
    Run(300);
    REQUIRE(out.open);
  }

  void Stick(int x, int y) {
    in.stick_x = x;
    in.stick_y = y;
  }
};

}  // namespace

TEST_CASE("wheel: a direction points at one of the places round the circle", "[wheel]") {
  // Place 0 is at the top and they go round clockwise.
  CHECK(PlaceAt(0, 1, 4) == 0);
  CHECK(PlaceAt(1, 0, 4) == 1);
  CHECK(PlaceAt(0, -1, 4) == 2);
  CHECK(PlaceAt(-1, 0, 4) == 3);

  CHECK(PlaceAt(1, 1, 8) == 1);
  CHECK(PlaceAt(-1, 1, 8) == 7);
  CHECK(PlaceAt(-0.1f, 1, 8) == 0);  // a little left of straight up is still the top

  CHECK(PlaceAt(0, -1, 2) == 1);
  CHECK(PlaceAt(1, 0, 1) == 0);
  CHECK(PlaceAt(0, 1, 0) == -1);
  CHECK(PlaceAt(0, 0, 4) == -1);  // no direction at all
}

TEST_CASE("wheel: a quick press still changes weapon the game's own way", "[wheel]") {
  Bench b;
  b.in.button = true;
  for (int i = 0; i < 6; ++i) {  // 96 ms: nothing is decided yet
    b.Step();
    CHECK_FALSE(b.out.button);
    CHECK_FALSE(b.out.open);
  }
  b.in.button = false;
  // The game is now shown the press it was not shown before, and then its end.
  CHECK(b.Step().button);
  CHECK(b.Step().button);
  CHECK_FALSE(b.Step().button);
  CHECK_FALSE(b.out.open);
  CHECK(b.out.chosen == -1);
}

TEST_CASE("wheel: holding the button opens it, and the game never sees that press", "[wheel]") {
  Bench b;
  b.in.button = true;
  b.Run(240);
  CHECK_FALSE(b.out.open);
  CHECK_FALSE(b.out.button);
  CHECK_FALSE(b.out.take_stick);  // the player still moves until it opens

  b.Run(32);
  CHECK(b.out.open);
  CHECK_FALSE(b.out.button);
  CHECK(b.out.take_stick);
  CHECK(b.out.take_dpad);
  CHECK(b.out.pointed == -1);
  CHECK(b.out.chosen == -1);
}

TEST_CASE("wheel: point with the stick, let go of the button, and that weapon is chosen",
          "[wheel]") {
  Bench b;
  b.Open();

  b.Stick(kFull, 0);
  CHECK(b.Step().pointed == 1);
  b.Stick(0, -kFull);
  CHECK(b.Step().pointed == 2);

  b.in.button = false;
  b.Step();
  CHECK(b.out.chosen == 2);
  CHECK_FALSE(b.out.open);
  CHECK_FALSE(b.out.button);

  // Chosen once, and the game is not shown a press afterwards.
  b.Step();
  CHECK(b.out.chosen == -1);
  CHECK_FALSE(b.out.button);
  CHECK_FALSE(b.out.take_stick);
}

TEST_CASE("wheel: a small push of the stick points at nothing", "[wheel]") {
  Bench b;
  b.Open();
  b.Stick(9000, 0);
  CHECK(b.Step().pointed == -1);
  b.Stick(20000, 0);
  CHECK(b.Step().pointed == 1);
}

TEST_CASE("wheel: the pointer stays put when the stick goes back to rest", "[wheel]") {
  Bench b;
  b.Open();
  b.Stick(kFull, 0);
  b.Step();
  b.Stick(0, 0);
  CHECK(b.Step().pointed == 1);

  b.in.button = false;
  CHECK(b.Step().chosen == 1);
}

TEST_CASE("wheel: pointing at the weapon already in hand changes nothing", "[wheel]") {
  Bench b;
  b.in.in_hand = 1;
  b.Open();
  b.Stick(kFull, 0);
  CHECK(b.Step().pointed == 1);
  b.in.button = false;
  b.Step();
  CHECK(b.out.chosen == -1);
  CHECK_FALSE(b.out.open);
  CHECK_FALSE(b.Step().button);
}

TEST_CASE("wheel: letting go just after it opens, pointing at nothing, was a slow press",
          "[wheel]") {
  Bench b;
  b.Open();  // open for a few readings at most
  b.in.button = false;
  CHECK(b.Step().button);
  CHECK(b.Step().button);
  CHECK_FALSE(b.Step().button);
  CHECK(b.out.chosen == -1);
}

TEST_CASE("wheel: letting go later, pointing at nothing, closes it and changes nothing",
          "[wheel]") {
  Bench b;
  b.Open();
  b.Run(600);
  REQUIRE(b.out.open);
  b.in.button = false;
  b.Step();
  CHECK_FALSE(b.out.open);
  CHECK_FALSE(b.out.button);
  CHECK(b.out.chosen == -1);
  CHECK_FALSE(b.Step().button);
}

TEST_CASE("wheel: a stick already pushed when it opens goes on moving the player", "[wheel]") {
  Bench b;
  b.Stick(0, kFull);  // running forward
  b.Open();
  CHECK_FALSE(b.out.take_stick);
  CHECK(b.out.pointed == -1);
  b.Run(100);
  CHECK_FALSE(b.out.take_stick);
  CHECK(b.out.pointed == -1);

  // Once let go it becomes the pointer.
  b.Stick(0, 0);
  CHECK(b.Step().take_stick);
  b.Stick(-kFull, 0);
  b.Step();
  CHECK(b.out.take_stick);
  CHECK(b.out.pointed == 3);
}

TEST_CASE("wheel: the pointer does not flicker between two neighbours", "[wheel]") {
  Bench b;
  b.in.count = 4;  // places 90 degrees apart, so they meet at 45
  b.Open();
  b.Stick(0, kFull);
  REQUIRE(b.Step().pointed == 0);

  // 48 degrees round from the top: just over the line, and it stays.
  b.Stick(24350, 21925);
  CHECK(b.Step().pointed == 0);
  // 60 degrees: well over, and it moves.
  b.Stick(28377, 16384);
  CHECK(b.Step().pointed == 1);
  // Back to 42 degrees: just over the line the other way, and it stays.
  b.Stick(21925, 24350);
  CHECK(b.Step().pointed == 1);
}

TEST_CASE("wheel: the d-pad steps round it, one place a press", "[wheel]") {
  Bench b;
  b.in.in_hand = 1;
  b.Open();

  b.in.dpad = kRight;
  CHECK(b.Step().pointed == 2);  // from the one in hand
  CHECK(b.Step().pointed == 2);  // held: no second step
  b.in.dpad = 0;
  b.Step();
  b.in.dpad = kRight;
  CHECK(b.Step().pointed == 3);
  b.in.dpad = 0;
  b.Step();
  b.in.dpad = kDown;
  CHECK(b.Step().pointed == 0);  // round past the last
  b.in.dpad = 0;
  b.Step();
  b.in.dpad = kLeft;
  CHECK(b.Step().pointed == 3);
  b.in.dpad = 0;
  b.Step();
  b.in.dpad = kUp;
  CHECK(b.Step().pointed == 2);

  b.in.dpad = 0;
  b.in.button = false;
  CHECK(b.Step().chosen == 2);
}

TEST_CASE("wheel: a d-pad button already down when it opens does not step", "[wheel]") {
  Bench b;
  b.in.dpad = kRight;
  b.Open();
  CHECK(b.out.pointed == -1);
  CHECK(b.Step().pointed == -1);
}

TEST_CASE("wheel: where it cannot open the button goes straight to the game", "[wheel]") {
  Bench b;
  b.in.can_open = false;
  b.in.button = true;
  CHECK(b.Step().button);
  b.Run(600);
  CHECK(b.out.button);
  CHECK_FALSE(b.out.open);
  CHECK_FALSE(b.out.take_stick);
  CHECK_FALSE(b.out.take_dpad);

  // Still the same press, so it stays the game's even if the wheel could open now.
  b.in.can_open = true;
  b.Run(600);
  CHECK(b.out.button);
  CHECK_FALSE(b.out.open);

  b.in.button = false;
  CHECK_FALSE(b.Step().button);
}

TEST_CASE("wheel: if it stops being possible before it opens the game gets its button",
          "[wheel]") {
  Bench b;
  b.in.button = true;
  b.Run(100);
  CHECK_FALSE(b.out.button);
  b.in.can_open = false;  // the watch came up, say
  CHECK(b.Step().button);
  b.Run(400);
  CHECK(b.out.button);
  CHECK_FALSE(b.out.open);
}

TEST_CASE("wheel: if play stops while it is open it closes and chooses nothing", "[wheel]") {
  Bench b;
  b.Open();
  b.Stick(kFull, 0);
  REQUIRE(b.Step().pointed == 1);

  b.in.can_open = false;
  b.Step();
  CHECK_FALSE(b.out.open);
  CHECK(b.out.chosen == -1);
  CHECK_FALSE(b.out.button);
  CHECK_FALSE(b.out.take_stick);

  // The button is still down from before. It does nothing more until let go.
  b.in.can_open = true;
  b.Run(600);
  CHECK_FALSE(b.out.open);
  CHECK_FALSE(b.out.button);
  b.in.button = false;
  b.Step();
  CHECK(b.out.chosen == -1);
  CHECK_FALSE(b.out.button);

  // And the next press is an ordinary one.
  b.Stick(0, 0);
  b.Open();
}

TEST_CASE("wheel: after a long gap between readings it starts afresh", "[wheel]") {
  Bench b;
  b.Open();
  b.Stick(kFull, 0);
  REQUIRE(b.Step().pointed == 1);

  // The game stood still for two seconds (the settings menu, say) and the
  // button was let go meanwhile.
  b.in.now_ms += 2000;
  b.in.button = false;
  b.Step();
  CHECK_FALSE(b.out.open);
  CHECK(b.out.chosen == -1);
  CHECK_FALSE(b.out.button);

  // Still down after the gap: nothing until it is let go.
  Bench c;
  c.in.button = true;
  c.Run(100);
  c.in.now_ms += 2000;
  c.Run(600);
  CHECK_FALSE(c.out.open);
  CHECK_FALSE(c.out.button);
}

TEST_CASE("wheel: it can be closed from outside, choosing nothing", "[wheel]") {
  Bench b;
  b.Open();
  b.Stick(kFull, 0);
  REQUIRE(b.Step().pointed == 1);

  b.wheel.Cancel();
  b.Step();
  CHECK_FALSE(b.out.open);
  CHECK(b.out.chosen == -1);
  CHECK_FALSE(b.out.button);
  b.in.button = false;
  b.Step();
  CHECK(b.out.chosen == -1);
  CHECK_FALSE(b.out.button);
}

TEST_CASE("wheel: a weapon lost while it is open is not left pointed at", "[wheel]") {
  Bench b;
  b.Open();
  b.Stick(-kFull, 0);
  REQUIRE(b.Step().pointed == 3);
  b.Stick(0, 0);
  b.in.count = 3;
  CHECK(b.Step().pointed == -1);
  b.in.button = false;
  CHECK(b.Step().chosen == -1);
}

TEST_CASE("wheel: a press that follows a quick press is its own press", "[wheel]") {
  Bench b;
  b.in.button = true;
  b.Run(64);
  b.in.button = false;
  CHECK(b.Step().button);
  // Down again before the first has finished being shown.
  b.in.button = true;
  CHECK(b.Step().button);
  CHECK_FALSE(b.Step().button);  // the game sees the first one end
  b.Run(300);
  CHECK(b.out.open);             // and the second was a hold
}

TEST_CASE("wheel: weapon names use only what the display font can draw", "[wheel]") {
  int named = 0;
  for (int id = -1; id < 80; ++id) {
    const std::string_view name = ge::WeaponName(id);
    for (const char c : name) {
      const bool ok = (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ';
      CHECK(ok);
    }
    named += name.empty() ? 0 : 1;
  }
  CHECK(named == 32);
  // The ones seen in the game with these numbers.
  CHECK(std::string_view(ge::WeaponName(1)) == "UNARMED");
  CHECK(std::string_view(ge::WeaponName(5)) == "PP7 SILENCED");
  CHECK(std::string_view(ge::WeaponName(8)) == "KF7 SOVIET");
  CHECK(std::string_view(ge::WeaponName(17)) == "SNIPER RIFLE");
  CHECK(std::string_view(ge::WeaponName(30)) == "DETONATOR");
  CHECK(std::string_view(ge::WeaponName(32)).empty());
}

TEST_CASE("wheel: the weapons go round in the game's own order, whatever order they come in",
          "[wheel]") {
  const uint8_t carried[] = {8, 5, 26, 1};
  Places places = Arrange(carried, 4);
  REQUIRE(places.count == 4);
  CHECK(places.ids[0] == 1);
  CHECK(places.ids[1] == 5);
  CHECK(places.ids[2] == 8);
  CHECK(places.ids[3] == 26);
  CHECK(places.Find(8) == 2);
  CHECK(places.Find(17) == -1);

  // The same weapon listed twice has one place.
  const uint8_t twice[] = {5, 5, 1};
  places = Arrange(twice, 3);
  CHECK(places.count == 2);

  places = Arrange(nullptr, 0);
  CHECK(places.count == 0);
  CHECK(places.Find(1) == -1);
}

TEST_CASE("wheel: a name too long for one line is split near its middle", "[wheel]") {
  CHECK(SplitName("KLOBB").first == "KLOBB");
  CHECK(SplitName("KLOBB").second.empty());
  CHECK(SplitName("GRENADE LAUNCHER").first == "GRENADE");
  CHECK(SplitName("GRENADE LAUNCHER").second == "LAUNCHER");
  CHECK(SplitName("PP7 SILENCED").first == "PP7");
  CHECK(SplitName("PP7 SILENCED").second == "SILENCED");
  // More than two words: the split that leaves the two lines nearest in length.
  CHECK(SplitName("ONE TWO THREEFOUR").first == "ONE TWO");
  CHECK(SplitName("ONE TWO THREEFOUR").second == "THREEFOUR");
  CHECK(SplitName("").first.empty());
}

TEST_CASE("wheel: what is carried includes gadgets, whose numbers are past the weapons'",
          "[wheel]") {
  // The Dam mission on 00 Agent: the silenced PP7, the covert modem (47) and
  // bare hands, in the order the game lists them.
  ge::gamestate::WeaponSnapshot snap;
  snap.valid = true;
  snap.held_count = 3;
  snap.held_ids[0] = 5;
  snap.held_ids[1] = 47;
  snap.held_ids[2] = 1;
  CHECK(snap.Holds(47));
  CHECK(snap.Holds(5));
  CHECK_FALSE(snap.Holds(8));
  CHECK_FALSE(snap.Holds(-1));
  CHECK_FALSE(snap.Holds(ge::gamestate::kMaxWeaponId));
  // The game's items are numbered up to 88.
  CHECK(ge::gamestate::kMaxWeaponId > 88);

  const Places places = Arrange(snap.held_ids, snap.held_count);
  REQUIRE(places.count == 3);
  CHECK(places.ids[2] == 47);
}

TEST_CASE("wheel: the game's own name for an item is tidied for the display font", "[wheel]") {
  using ge::wheel::TidyName;
  // As the game's text has them: lower case, a line end, brackets.
  CHECK(TidyName(u"pp7 (silenced)\n") == "PP7 SILENCED");
  CHECK(TidyName(u"covert modem\n") == "COVERT MODEM");
  CHECK(TidyName(u"d5k deutsche\n") == "D5K DEUTSCHE");
  // The watch's title lines are padded with spaces.
  CHECK(TidyName(u"   PP7\n") == "PP7");
  CHECK(TidyName(u"bond's  watch\n") == "BONDS WATCH");
  // Only the first line is the name.
  CHECK(TidyName(u"bug\nsecond line") == "BUG");
}

TEST_CASE("wheel: a name from the game that cannot be shown gives nothing", "[wheel]") {
  using ge::wheel::TidyName;
  CHECK(TidyName(u"") == "");
  CHECK(TidyName(u"\n") == "");
  CHECK(TidyName(u"-\n") == "");
  CHECK(TidyName(u"   \n") == "");
  // The display font has no accented letters: better the name kept here than
  // one with holes in it.
  CHECK(TidyName(u"pistolet \u00e0 silencieux\n") == "");
  CHECK(TidyName(u"\u30d4\u30b9\u30c8\u30eb\n") == "");
}

TEST_CASE("wheel: a very long name from the game is cut at a word", "[wheel]") {
  using ge::wheel::TidyName;
  const std::string cut = TidyName(u"a very long name for a thing nobody carries\n");
  CHECK(cut == "A VERY LONG NAME FOR A");
  CHECK(cut.size() <= static_cast<size_t>(ge::wheel::kLongestName));
  // One endless word is cut where the room ends.
  CHECK(TidyName(u"abcdefghijklmnopqrstuvwxyz0123456789\n") == "ABCDEFGHIJKLMNOPQRSTUVWX");
  // A name that just fits is left whole.
  CHECK(TidyName(u"abcdefghijkl mnopqrstuvw\n") == "ABCDEFGHIJKL MNOPQRSTUVW");
}
