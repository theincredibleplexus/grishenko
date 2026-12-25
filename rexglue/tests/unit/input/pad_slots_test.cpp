// Which player each controller plays, when every controller is given a player
// of its own.

#include <catch2/catch_test_macros.hpp>

#include <cstdint>

#include <rex/input/pad_slots.h>

using rex::input::IsControllerSource;
using rex::input::PadSlots;

namespace {

// Android's source words, as devices really send them (android/input.h).
constexpr int32_t kKeyboard = 0x00000101;
constexpr int32_t kDpad = 0x00000201;
constexpr int32_t kGamepad = 0x00000401;
constexpr int32_t kTouchscreen = 0x00001002;
constexpr int32_t kMouse = 0x00002002;
constexpr int32_t kJoystick = 0x01000010;

}  // namespace

TEST_CASE("pad slots: only a controller's buttons and sticks are a controller's source",
          "[pad_slots]") {
  CHECK(IsControllerSource(kGamepad));
  CHECK(IsControllerSource(kJoystick));
  // How a controller reports its key presses and its sticks.
  CHECK(IsControllerSource(kKeyboard | kGamepad));
  CHECK(IsControllerSource(kKeyboard | kGamepad | kJoystick));

  // A keyboard shares its low bit with a gamepad: the whole word must be there.
  CHECK_FALSE(IsControllerSource(kKeyboard));
  CHECK_FALSE(IsControllerSource(kDpad));
  CHECK_FALSE(IsControllerSource(kKeyboard | kDpad));  // the system's own virtual device
  CHECK_FALSE(IsControllerSource(kTouchscreen));
  CHECK_FALSE(IsControllerSource(kMouse));
  CHECK_FALSE(IsControllerSource(0));
}

TEST_CASE("pad slots: controllers are seated in the order they are first used", "[pad_slots]") {
  PadSlots seats;
  CHECK(seats.empty());

  const PadSlots::Seat first = seats.SeatFor(7, true, true);
  CHECK(first.player == 0);
  CHECK(first.is_new);
  const PadSlots::Seat second = seats.SeatFor(12, true, true);
  CHECK(second.player == 1);
  CHECK(second.is_new);
  CHECK(seats.SeatFor(3, true, true).player == 2);
  CHECK(seats.SeatFor(40, true, true).player == 3);

  CHECK_FALSE(seats.empty());
  CHECK(seats.DeviceOf(0) == 7);
  CHECK(seats.DeviceOf(1) == 12);
  CHECK(seats.DeviceOf(2) == 3);
  CHECK(seats.DeviceOf(3) == 40);
  CHECK(seats.DeviceOf(4) == 0);  // there is no fifth player
}

TEST_CASE("pad slots: a controller keeps its seat", "[pad_slots]") {
  PadSlots seats;
  seats.SeatFor(7, true, true);
  seats.SeatFor(12, true, true);

  const PadSlots::Seat again = seats.SeatFor(7, true, true);
  CHECK(again.player == 0);
  CHECK_FALSE(again.is_new);
  // Whatever kind of event it sends next (its d-pad may come as plain keys).
  const PadSlots::Seat keys = seats.SeatFor(12, false, true);
  CHECK(keys.player == 1);
  CHECK_FALSE(keys.is_new);
}

TEST_CASE("pad slots: a fifth controller gets no seat", "[pad_slots]") {
  PadSlots seats;
  for (int32_t device = 1; device <= 4; ++device) {
    seats.SeatFor(device, true, true);
  }

  const PadSlots::Seat fifth = seats.SeatFor(5, true, true);
  CHECK(fifth.player == PadSlots::kNoPlayer);
  CHECK_FALSE(fifth.is_new);
  CHECK(seats.SeatFor(5, true, true).player == PadSlots::kNoPlayer);
  for (uint32_t player = 0; player < PadSlots::kPlayers; ++player) {
    CHECK(seats.DeviceOf(player) == static_cast<int32_t>(player) + 1);
  }
}

TEST_CASE("pad slots: what is not a controller plays player 1 and takes no seat", "[pad_slots]") {
  PadSlots seats;

  // Presses a program sends, and the system's own virtual device.
  const PadSlots::Seat sent = seats.SeatFor(-1, true, true);
  CHECK(sent.player == 0);
  CHECK_FALSE(sent.is_new);
  CHECK(seats.SeatFor(0, true, true).player == 0);
  // A keyboard, or a remote with arrow keys.
  const PadSlots::Seat keyboard = seats.SeatFor(6, false, true);
  CHECK(keyboard.player == 0);
  CHECK_FALSE(keyboard.is_new);
  CHECK(seats.empty());

  // So the first controller is still player 1...
  const PadSlots::Seat first = seats.SeatFor(7, true, true);
  CHECK(first.player == 0);
  CHECK(first.is_new);
  seats.SeatFor(12, true, true);
  // ...and the others go on playing player 1 beside it.
  CHECK(seats.SeatFor(-1, false, true).player == 0);
  CHECK(seats.SeatFor(6, false, true).player == 0);
  CHECK(seats.DeviceOf(0) == 7);
  CHECK(seats.DeviceOf(1) == 12);
  CHECK(seats.DeviceOf(2) == 0);
}

TEST_CASE("pad slots: a controller that goes leaves its seat to the next new one",
          "[pad_slots]") {
  PadSlots seats;
  seats.SeatFor(7, true, true);
  seats.SeatFor(12, true, true);
  seats.SeatFor(3, true, true);

  CHECK(seats.Forget(12) == 1);
  CHECK(seats.DeviceOf(1) == 0);
  // The others stay where they are.
  CHECK(seats.SeatFor(7, true, true).player == 0);
  CHECK(seats.SeatFor(3, true, true).player == 2);

  // The lowest free seat, not the one after the last.
  const PadSlots::Seat next = seats.SeatFor(20, true, true);
  CHECK(next.player == 1);
  CHECK(next.is_new);

  // One that never had a seat, and the ids no controller has.
  CHECK(seats.Forget(99) == PadSlots::kNoPlayer);
  CHECK(seats.Forget(0) == PadSlots::kNoPlayer);
  CHECK(seats.Forget(-1) == PadSlots::kNoPlayer);
  CHECK(seats.DeviceOf(0) == 7);
}

TEST_CASE("pad slots: once cleared, the seats are given out afresh", "[pad_slots]") {
  PadSlots seats;
  seats.SeatFor(7, true, true);
  seats.SeatFor(12, true, true);

  seats.Clear();
  CHECK(seats.empty());
  CHECK(seats.DeviceOf(0) == 0);
  const PadSlots::Seat first = seats.SeatFor(12, true, true);
  CHECK(first.player == 0);
  CHECK(first.is_new);
}

TEST_CASE("pad slots: a push counts as deliberate from half way", "[pad_slots]") {
  using rex::input::IsDeliberatePush;
  CHECK_FALSE(IsDeliberatePush(0.0f));
  CHECK_FALSE(IsDeliberatePush(0.08f));  // a worn stick at rest
  CHECK_FALSE(IsDeliberatePush(-0.49f));
  CHECK(IsDeliberatePush(0.5f));
  CHECK(IsDeliberatePush(-0.5f));
  CHECK(IsDeliberatePush(1.0f));
  CHECK(IsDeliberatePush(-1.0f));
}

TEST_CASE("pad slots: a controller takes its seat when it is used, not by lying switched on",
          "[pad_slots]") {
  PadSlots seats;

  // A second controller on the table, its stick a hair off centre: nobody's.
  const PadSlots::Seat idle = seats.SeatFor(12, true, false);
  CHECK(idle.player == PadSlots::kNoPlayer);
  CHECK_FALSE(idle.is_new);
  CHECK(seats.empty());

  // The one that is picked up and used is player 1.
  const PadSlots::Seat first = seats.SeatFor(7, true, true);
  CHECK(first.player == 0);
  CHECK(first.is_new);
  // Seated, everything it sends is its own: a button let go, a stick at rest.
  CHECK(seats.SeatFor(7, true, false).player == 0);
  CHECK(seats.SeatFor(12, true, false).player == PadSlots::kNoPlayer);

  // The other one, used at last, is player 2.
  const PadSlots::Seat second = seats.SeatFor(12, true, true);
  CHECK(second.player == 1);
  CHECK(second.is_new);

  // What is not a controller plays player 1 whatever it sends.
  CHECK(seats.SeatFor(6, false, false).player == 0);
  CHECK(seats.SeatFor(-1, false, false).player == 0);
}
