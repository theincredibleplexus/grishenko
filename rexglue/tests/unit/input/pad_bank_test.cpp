// The state of the four pads as a driver fed by events keeps it: one pad for
// every controller together, or a pad for each.

#include <catch2/catch_test_macros.hpp>

#include <cstdint>

#include <rex/input/pad_bank.h>

using rex::input::PadBank;
using rex::input::PadSlots;
using rex::input::PadState;

namespace {

constexpr uint16_t kA = 0x1000;
constexpr uint16_t kB = 0x2000;

bool AtRest(const PadState& pad) {
  return pad.buttons == 0 && pad.left_trigger == 0 && pad.right_trigger == 0 &&
         pad.thumb_lx == 0 && pad.thumb_ly == 0 && pad.thumb_rx == 0 && pad.thumb_ry == 0;
}

}  // namespace

TEST_CASE("pad bank: every controller plays player 1 until told otherwise", "[pad_bank]") {
  PadBank bank;
  CHECK_FALSE(bank.per_controller());

  uint32_t seated = 0;
  PadState* first = bank.PadFor(7, true, true, &seated);
  REQUIRE(first != nullptr);
  CHECK(first == &bank.pad(0));
  CHECK(seated == PadSlots::kNoPlayer);
  PadState* second = bank.PadFor(12, true, true, &seated);
  CHECK(second == first);
  CHECK(seated == PadSlots::kNoPlayer);
  CHECK(bank.PadFor(-1, false, true) == first);

  CHECK(bank.DeviceOf(0) == 0);
  CHECK(bank.Connected(0));
  CHECK_FALSE(bank.Connected(1));
  CHECK_FALSE(bank.Connected(2));
  CHECK_FALSE(bank.Connected(3));
}

TEST_CASE("pad bank: with a player for each, each controller writes its own pad", "[pad_bank]") {
  PadBank bank;
  CHECK(bank.SetPerController(true));
  CHECK(bank.per_controller());

  uint32_t seated = PadSlots::kNoPlayer;
  PadState* first = bank.PadFor(7, true, true, &seated);
  REQUIRE(first != nullptr);
  CHECK(first == &bank.pad(0));
  CHECK(seated == 0);
  PadState* second = bank.PadFor(12, true, true, &seated);
  REQUIRE(second != nullptr);
  CHECK(second == &bank.pad(1));
  CHECK(seated == 1);
  // Seated already: nothing new to report.
  CHECK(bank.PadFor(12, true, true, &seated) == second);
  CHECK(seated == PadSlots::kNoPlayer);

  first->buttons = kA;
  second->buttons = kB;
  CHECK(bank.pad(0).buttons == kA);
  CHECK(bank.pad(1).buttons == kB);
  CHECK(AtRest(bank.pad(2)));

  CHECK(bank.DeviceOf(0) == 7);
  CHECK(bank.DeviceOf(1) == 12);
  CHECK(bank.Connected(1));
  CHECK_FALSE(bank.Connected(2));

  // Presses a program sends still reach player 1.
  CHECK(bank.PadFor(-1, false, true) == first);
}

TEST_CASE("pad bank: player 1 always has a controller, as far as the game is told",
          "[pad_bank]") {
  PadBank bank;
  CHECK(bank.Connected(0));
  bank.SetPerController(true);
  CHECK(bank.Connected(0));  // before any controller has been touched
  CHECK_FALSE(bank.Connected(1));
  CHECK_FALSE(bank.Connected(4));  // there is no fifth player
}

TEST_CASE("pad bank: a fifth controller has no pad to write to", "[pad_bank]") {
  PadBank bank;
  bank.SetPerController(true);
  for (int32_t device = 1; device <= 4; ++device) {
    REQUIRE(bank.PadFor(device, true, true) != nullptr);
  }
  uint32_t seated = 0;
  CHECK(bank.PadFor(5, true, true, &seated) == nullptr);
  CHECK(seated == PadSlots::kNoPlayer);
}

TEST_CASE("pad bank: a change of mode lets go of everything held", "[pad_bank]") {
  PadBank bank;
  PadState* shared = bank.PadFor(7, true, true);
  shared->buttons = kA;
  shared->thumb_lx = 20000;
  shared->packet_number = 41;

  // Saying what is already so changes nothing.
  CHECK_FALSE(bank.SetPerController(false));
  CHECK(bank.pad(0).buttons == kA);
  CHECK(bank.pad(0).packet_number == 41);

  CHECK(bank.SetPerController(true));
  CHECK(AtRest(bank.pad(0)));
  // The count moves on, so whoever reads the pad sees that it changed.
  CHECK(bank.pad(0).packet_number == 42);

  bank.PadFor(7, true, true)->buttons = kA;
  bank.PadFor(12, true, true)->right_trigger = 255;
  REQUIRE(bank.Connected(1));

  // And back: the second player's controller is no longer a second player.
  CHECK(bank.SetPerController(false));
  CHECK(AtRest(bank.pad(0)));
  CHECK(AtRest(bank.pad(1)));
  CHECK_FALSE(bank.Connected(1));
  CHECK(bank.DeviceOf(0) == 0);
  CHECK(bank.DeviceOf(1) == 0);
  CHECK(bank.PadFor(12, true, true) == &bank.pad(0));
}

TEST_CASE("pad bank: a controller that goes leaves its pad at rest", "[pad_bank]") {
  PadBank bank;
  bank.SetPerController(true);
  bank.PadFor(7, true, true)->buttons = kA;
  PadState* second = bank.PadFor(12, true, true);
  second->buttons = kB;
  second->thumb_ly = -32768;  // a stick held as the battery died
  second->packet_number = 9;

  CHECK(bank.Forget(12) == 1);
  CHECK(AtRest(bank.pad(1)));
  CHECK(bank.pad(1).packet_number == 10);
  CHECK_FALSE(bank.Connected(1));
  CHECK(bank.DeviceOf(1) == 0);
  // Player 1 is not touched.
  CHECK(bank.pad(0).buttons == kA);
  CHECK(bank.DeviceOf(0) == 7);

  // Its seat goes to the next new controller.
  uint32_t seated = PadSlots::kNoPlayer;
  CHECK(bank.PadFor(20, true, true, &seated) == &bank.pad(1));
  CHECK(seated == 1);

  // A device with no seat is nobody's pad.
  CHECK(bank.Forget(99) == PadSlots::kNoPlayer);
  CHECK(bank.pad(0).buttons == kA);
}

TEST_CASE("pad bank: with one pad for everyone, a controller that goes changes nothing",
          "[pad_bank]") {
  PadBank bank;
  bank.PadFor(7, true, true)->buttons = kA;
  CHECK(bank.Forget(7) == PadSlots::kNoPlayer);
  CHECK(bank.pad(0).buttons == kA);
}

TEST_CASE("pad bank: a controller lying switched on is nobody's until it is used", "[pad_bank]") {
  PadBank bank;
  bank.SetPerController(true);
  bank.PadFor(7, true, true)->thumb_lx = 30000;  // player 1, holding a stick over

  // The second controller's stick, a hair off centre: no pad to write to, so
  // it cannot take player 1's seat nor disturb the stick player 1 holds.
  uint32_t seated = 0;
  CHECK(bank.PadFor(12, true, false, &seated) == nullptr);
  CHECK(seated == PadSlots::kNoPlayer);
  CHECK(bank.pad(0).thumb_lx == 30000);
  CHECK_FALSE(bank.Connected(1));

  // Used, it is player 2.
  CHECK(bank.PadFor(12, true, true, &seated) == &bank.pad(1));
  CHECK(seated == 1);
}

TEST_CASE("pad bank: with one pad for everyone, whatever a controller sends is player 1's",
          "[pad_bank]") {
  PadBank bank;
  CHECK(bank.PadFor(12, true, false) == &bank.pad(0));
  CHECK(bank.PadFor(7, true, true) == &bank.pad(0));
}
