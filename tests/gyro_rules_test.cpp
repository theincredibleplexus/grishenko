// The rules that turn a reading of the gyroscope into a turn of the view.

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "ge_gyro_rules.h"

using Catch::Matchers::WithinAbs;
using ge::gyro::Mode;
using ge::gyro::ModeFromSetting;
using ge::gyro::Turn;
using ge::gyro::TurnFor;
using ge::gyro::Vec3;

namespace {

constexpr float kRadian = 57.29578f;  // one radian in degrees
constexpr float kStep = 0.01f;        // readings come every few milliseconds
constexpr float kS = 0.70710678f;

// Which way is up, in the device's own axes, for a few ways of holding it.
// The device's axes are fixed to its body as Android defines them for the way
// its screen is built: x to the right, y up the screen, z out towards you.
constexpr Vec3 kUpright{0, 9.81f, 0};       // standing on its bottom edge
constexpr Vec3 kFlat{0, 0, 9.81f};          // on a table, screen up
constexpr Vec3 kLeaning{0, 9.81f * kS, 9.81f * kS};  // half way between
constexpr Vec3 kUnknown{0, 0, 0};

// The turn a steady reading gives in a second, from one step of it.
Turn InASecond(Vec3 rate, Vec3 up, int rotation) {
  const Turn step = TurnFor(rate, up, rotation, kStep);
  return {step.right_deg / kStep, step.down_deg / kStep};
}

}  // namespace

TEST_CASE("gyro: turning to the right turns the view to the right, however it is held",
          "[gyro]") {
  // To the right is clockwise seen from above: backwards about the way up.
  for (const Vec3 up : {kUpright, kFlat, kLeaning}) {
    const Vec3 rate{-up.x / 9.81f, -up.y / 9.81f, -up.z / 9.81f};  // one radian a second
    const Turn turn = InASecond(rate, up, 0);
    CHECK_THAT(turn.right_deg, WithinAbs(kRadian, 0.01));
    CHECK_THAT(turn.down_deg, WithinAbs(0.0, 0.01));
  }
}

TEST_CASE("gyro: turning to the left turns the view to the left", "[gyro]") {
  const Turn turn = InASecond(Vec3{0, 0.5f, 0}, kUpright, 0);
  CHECK_THAT(turn.right_deg, WithinAbs(-kRadian / 2, 0.01));
}

TEST_CASE("gyro: tipping the top towards you looks up", "[gyro]") {
  // Forwards about the screen's own left-to-right line.
  const Turn turn = InASecond(Vec3{1, 0, 0}, kUpright, 0);
  CHECK_THAT(turn.down_deg, WithinAbs(-kRadian, 0.01));
  CHECK_THAT(turn.right_deg, WithinAbs(0.0, 0.01));
  const Turn other = InASecond(Vec3{-1, 0, 0}, kUpright, 0);
  CHECK_THAT(other.down_deg, WithinAbs(kRadian, 0.01));
}

TEST_CASE("gyro: a screen built sideways is read by the way it is turned", "[gyro]") {
  // A handheld whose panel is a tall one lying on its side: the picture is
  // turned a quarter, and the device's own axes are the panel's.
  // Turned a quarter one way, the screen's left-to-right line is the
  // device's y, backwards.
  CHECK_THAT(InASecond(Vec3{0, -1, 0}, kFlat, 1).down_deg, WithinAbs(-kRadian, 0.01));
  // Upside down: the device's x, backwards.
  CHECK_THAT(InASecond(Vec3{-1, 0, 0}, kFlat, 2).down_deg, WithinAbs(-kRadian, 0.01));
  // A quarter the other way: the device's y.
  CHECK_THAT(InASecond(Vec3{0, 1, 0}, kFlat, 3).down_deg, WithinAbs(-kRadian, 0.01));
  // Turning right is the same whichever way the picture is turned: it goes
  // by which way is up.
  for (int rotation = 0; rotation < 4; ++rotation) {
    CHECK_THAT(InASecond(Vec3{0, 0, -1}, kFlat, rotation).right_deg,
               WithinAbs(kRadian, 0.01));
  }
}

TEST_CASE("gyro: a held-upright sideways screen still turns right and looks up", "[gyro]") {
  // Picture turned a quarter, device standing with the picture upright: up is
  // along the device's x.
  const Vec3 up{9.81f, 0, 0};
  const Turn right = InASecond(Vec3{-1, 0, 0}, up, 1);
  CHECK_THAT(right.right_deg, WithinAbs(kRadian, 0.01));
  CHECK_THAT(right.down_deg, WithinAbs(0.0, 0.01));
  const Turn look_up = InASecond(Vec3{0, -1, 0}, up, 1);
  CHECK_THAT(look_up.down_deg, WithinAbs(-kRadian, 0.01));
  CHECK_THAT(look_up.right_deg, WithinAbs(0.0, 0.01));
}

TEST_CASE("gyro: rolling it like a steering wheel does not turn the view when upright",
          "[gyro]") {
  const Turn turn = InASecond(Vec3{0, 0, 1}, kUpright, 0);
  CHECK_THAT(turn.right_deg, WithinAbs(0.0, 0.01));
  CHECK_THAT(turn.down_deg, WithinAbs(0.0, 0.01));
}

TEST_CASE("gyro: without knowing which way is up, the screen's own upright is used", "[gyro]") {
  CHECK_THAT(InASecond(Vec3{0, -1, 0}, kUnknown, 0).right_deg, WithinAbs(kRadian, 0.01));
  // Picture turned a quarter: the screen's upright is the device's x.
  CHECK_THAT(InASecond(Vec3{-1, 0, 0}, kUnknown, 1).right_deg, WithinAbs(kRadian, 0.01));
  CHECK_THAT(InASecond(Vec3{0, 1, 0}, kUnknown, 2).right_deg, WithinAbs(kRadian, 0.01));
  CHECK_THAT(InASecond(Vec3{1, 0, 0}, kUnknown, 3).right_deg, WithinAbs(kRadian, 0.01));
}

TEST_CASE("gyro: a device at rest does not drift", "[gyro]") {
  // What a still gyroscope reports is not quite nothing.
  for (const Vec3 noise : {Vec3{0.004f, -0.003f, 0.002f}, Vec3{-0.005f, 0.0f, 0.0f},
                           Vec3{0.0f, 0.006f, 0.0f}}) {
    const Turn turn = TurnFor(noise, kLeaning, 0, kStep);
    CHECK(turn.right_deg == 0.0f);
    CHECK(turn.down_deg == 0.0f);
  }
}

TEST_CASE("gyro: a slow deliberate turn is kept, and grows smoothly out of rest", "[gyro]") {
  // Three degrees a second is a slow aim correction: all of it counts.
  const float slow = 3.0f / kRadian;
  CHECK_THAT(InASecond(Vec3{0, -slow, 0}, kUpright, 0).right_deg, WithinAbs(3.0, 0.01));
  // No jump at the edge of rest: a little more gives a little more.
  float last = 0.0f;
  for (float rate = 0.0f; rate < 0.06f; rate += 0.002f) {
    const float now = InASecond(Vec3{0, -rate, 0}, kUpright, 0).right_deg;
    CHECK(now >= last);
    CHECK(now - last < 0.35f);  // 0.002 rad is 0.11 degrees; never a jump of three steps
    last = now;
  }
}

TEST_CASE("gyro: the turn is for the time the reading stands", "[gyro]") {
  const Turn turn = TurnFor(Vec3{0, -1, 0}, kUpright, 0, 0.005f);
  CHECK_THAT(turn.right_deg, WithinAbs(kRadian * 0.005, 0.0005));
  // A gap in the readings (the app was away) is not one long turn.
  const Turn gap = TurnFor(Vec3{0, -1, 0}, kUpright, 0, 3.0f);
  CHECK(gap.right_deg <= kRadian * ge::gyro::kLongestStepS + 0.01f);
  const Turn backwards = TurnFor(Vec3{0, -1, 0}, kUpright, 0, -1.0f);
  CHECK(backwards.right_deg == 0.0f);
}

TEST_CASE("gyro: when it is used is read from the setting's words", "[gyro]") {
  CHECK(ModeFromSetting("off") == Mode::kOff);
  CHECK(ModeFromSetting("always") == Mode::kAlways);
  CHECK(ModeFromSetting("aiming") == Mode::kAiming);
  CHECK(ModeFromSetting("ALWAYS") == Mode::kAlways);
  CHECK(ModeFromSetting("") == Mode::kOff);
  CHECK(ModeFromSetting("sometimes") == Mode::kOff);
}

TEST_CASE("gyro: it counts only when the setting says so", "[gyro]") {
  using ge::gyro::Counts;
  CHECK_FALSE(Counts(Mode::kOff, false));
  CHECK_FALSE(Counts(Mode::kOff, true));
  CHECK(Counts(Mode::kAlways, false));
  CHECK(Counts(Mode::kAlways, true));
  CHECK_FALSE(Counts(Mode::kAiming, false));
  CHECK(Counts(Mode::kAiming, true));
}

TEST_CASE("gyro: a turn of the device is the same turn of the view", "[gyro]") {
  using ge::gyro::MoveFor;
  const ge::gyro::Move move = MoveFor(Turn{10.0f, 4.0f}, /*in_tank=*/false);
  CHECK_THAT(move.heading_deg, WithinAbs(10.0, 0.0001));
  CHECK_THAT(move.pitch_deg, WithinAbs(-4.0, 0.0001));  // the game's pitch rises as you look up
  CHECK(move.turret_rad == 0.0f);
}

TEST_CASE("gyro: in the tank a turn goes to the turret", "[gyro]") {
  using ge::gyro::MoveFor;
  const ge::gyro::Move move = MoveFor(Turn{90.0f, 3.0f}, /*in_tank=*/true);
  CHECK_THAT(move.turret_rad, WithinAbs(1.5707963, 0.0001));
  CHECK(move.heading_deg == 0.0f);  // the game builds the heading from the turret
  CHECK_THAT(move.pitch_deg, WithinAbs(-3.0, 0.0001));
}

TEST_CASE("gyro: a device that has not turned moves nothing", "[gyro]") {
  using ge::gyro::MoveFor;
  CHECK_FALSE(MoveFor(Turn{}, false).Any());
  CHECK_FALSE(MoveFor(Turn{}, true).Any());
  CHECK(MoveFor(Turn{0.0f, 0.5f}, false).Any());
  CHECK(MoveFor(Turn{0.5f, 0.0f}, true).Any());
}

TEST_CASE("gyro: the speed setting scales the turn and the invert settings swap it over",
          "[gyro]") {
  using ge::gyro::Scaled;
  const Turn turn{4.0f, -2.0f};
  const Turn same = Scaled(turn, 1.0f, false, false);
  CHECK_THAT(same.right_deg, WithinAbs(4.0, 0.0001));
  CHECK_THAT(same.down_deg, WithinAbs(-2.0, 0.0001));
  const Turn faster = Scaled(turn, 2.5f, false, false);
  CHECK_THAT(faster.right_deg, WithinAbs(10.0, 0.0001));
  CHECK_THAT(faster.down_deg, WithinAbs(-5.0, 0.0001));
  const Turn turn_swapped = Scaled(turn, 1.0f, true, false);
  CHECK_THAT(turn_swapped.right_deg, WithinAbs(-4.0, 0.0001));
  CHECK_THAT(turn_swapped.down_deg, WithinAbs(-2.0, 0.0001));
  const Turn tilt_swapped = Scaled(turn, 1.0f, false, true);
  CHECK_THAT(tilt_swapped.right_deg, WithinAbs(4.0, 0.0001));
  CHECK_THAT(tilt_swapped.down_deg, WithinAbs(2.0, 0.0001));
  const Turn both = Scaled(turn, 0.5f, true, true);
  CHECK_THAT(both.right_deg, WithinAbs(-2.0, 0.0001));
  CHECK_THAT(both.down_deg, WithinAbs(1.0, 0.0001));
  // A speed that makes no sense leaves the turn as it was, not stopped or reversed.
  CHECK_THAT(Scaled(turn, 0.0f, false, false).right_deg, WithinAbs(4.0, 0.0001));
  CHECK_THAT(Scaled(turn, -3.0f, false, false).right_deg, WithinAbs(4.0, 0.0001));
}

// The game's own "look ahead" setting levels the view again once it has been
// turned far enough up or down without the stick: it would undo the gyro.
TEST_CASE("gyro: the game's look-ahead is set aside while the gyro aims, then put back",
          "[gyro]") {
  using ge::gyro::HoldLookAhead;
  using ge::gyro::LookAheadHold;
  LookAheadHold hold;
  // Not aiming with the gyro: the setting is left alone, whatever it is.
  CHECK_FALSE(HoldLookAhead(hold, /*counts=*/false, /*on_now=*/true).write);
  CHECK_FALSE(HoldLookAhead(hold, false, false).write);
  // The gyro starts to count: off it goes.
  ge::gyro::LookAheadWrite write = HoldLookAhead(hold, true, true);
  CHECK(write.write);
  CHECK_FALSE(write.on);
  // And stays off without being written again every frame.
  CHECK_FALSE(HoldLookAhead(hold, true, false).write);
  CHECK_FALSE(HoldLookAhead(hold, true, false).write);
  // The gyro stops counting (the watch comes up, a cutscene, the setting is
  // turned off): the player's own choice is back at once.
  write = HoldLookAhead(hold, false, false);
  CHECK(write.write);
  CHECK(write.on);
  // Once, not every frame after.
  CHECK_FALSE(HoldLookAhead(hold, false, true).write);
}

TEST_CASE("gyro: a player who has look-ahead off keeps it off", "[gyro]") {
  using ge::gyro::HoldLookAhead;
  ge::gyro::LookAheadHold hold;
  CHECK_FALSE(HoldLookAhead(hold, true, false).write);
  CHECK_FALSE(HoldLookAhead(hold, true, false).write);
  CHECK_FALSE(HoldLookAhead(hold, false, false).write);  // nothing to put back
  CHECK_FALSE(HoldLookAhead(hold, false, false).write);
}

TEST_CASE("gyro: look-ahead that the game turns back on is set aside again and remembered",
          "[gyro]") {
  using ge::gyro::HoldLookAhead;
  ge::gyro::LookAheadHold hold;
  CHECK_FALSE(HoldLookAhead(hold, true, false).write);  // it was off as the gyro began
  // The game loads its settings again in the middle of things: now it is on.
  ge::gyro::LookAheadWrite write = HoldLookAhead(hold, true, true);
  CHECK(write.write);
  CHECK_FALSE(write.on);
  // That is the player's choice as far as anyone can tell, so that is put back.
  write = HoldLookAhead(hold, false, false);
  CHECK(write.write);
  CHECK(write.on);
}

TEST_CASE("gyro: a checkpoint saved while the gyro aims holds the player's own look-ahead",
          "[gyro]") {
  using ge::gyro::HoldLookAhead;
  using ge::gyro::LookAheadWrite;
  // The game's setting in its memory, which a checkpoint copies and puts back.
  bool setting = true;  // the player has look-ahead on
  ge::gyro::LookAheadHold hold;
  const auto frame = [&](bool counts) {
    const LookAheadWrite write = HoldLookAhead(hold, counts, setting);
    if (write.write) {
      setting = write.on;
    }
  };
  frame(true);  // the gyro aims: set aside
  REQUIRE_FALSE(setting);

  // Saved now. The player's choice goes back for the copy...
  const LookAheadWrite before = ge::gyro::BeforeCheckpointSave(hold, setting);
  if (before.write) {
    setting = before.on;
  }
  const bool copied = setting;
  CHECK(copied);
  // ...and the gyro takes it again on its next frame.
  frame(true);
  CHECK_FALSE(setting);

  // The watch comes up: put back, nothing held.
  frame(false);
  REQUIRE(setting);

  // Loaded: the copy is the game's memory again, and nothing is set aside.
  setting = copied;
  ge::gyro::AfterCheckpointLoad(hold);
  frame(true);
  CHECK_FALSE(setting);
  frame(false);
  CHECK(setting);  // still what the player chose
}

TEST_CASE("gyro: a checkpoint saved with nothing set aside changes nothing", "[gyro]") {
  ge::gyro::LookAheadHold hold;
  CHECK_FALSE(ge::gyro::BeforeCheckpointSave(hold, true).write);
  CHECK_FALSE(ge::gyro::BeforeCheckpointSave(hold, false).write);
  CHECK_FALSE(hold.held);
}

TEST_CASE("gyro: a checkpoint loaded while the gyro aims lets go of what was set aside",
          "[gyro]") {
  using ge::gyro::HoldLookAhead;
  ge::gyro::LookAheadHold hold;
  // Look-ahead was off as the gyro began; the checkpoint was taken with it on.
  CHECK_FALSE(HoldLookAhead(hold, true, false).write);
  REQUIRE(hold.held);
  ge::gyro::AfterCheckpointLoad(hold);
  CHECK_FALSE(hold.held);
  // The next frame the gyro aims takes the loaded setting as the player's.
  ge::gyro::LookAheadWrite write = HoldLookAhead(hold, true, true);
  CHECK(write.write);
  CHECK_FALSE(write.on);
  write = HoldLookAhead(hold, false, false);
  CHECK(write.write);
  CHECK(write.on);
}
