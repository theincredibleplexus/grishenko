#pragma once
/**
 * Which player each controller plays, for a driver that is handed the events
 * of every device at once and has to tell them apart by device id (Android).
 *
 * Controllers are seated in the order they are first used: the first one a
 * player presses a button on, or pushes a stick of, is player 1, the next
 * player 2, up to four. A controller keeps its seat until it is gone; a seat
 * left empty goes to the next new controller.
 *
 * Used, not merely switched on: a controller lying on the table with a stick
 * a hair off centre sends events all the time, and would otherwise take
 * player 1's seat before anyone had touched anything. Until it is used, what
 * it sends is nobody's.
 *
 * Whatever is not a controller plays player 1 and takes no seat: presses sent
 * by a program (device ids of zero and below), a keyboard, a remote. That way
 * the player who is alone with one controller loses nothing by having this
 * switched on.
 *
 * Pure rules, no platform calls: the caller says which device an event came
 * from and whether the event's source is a controller's.
 */

#include <array>
#include <cstdint>

namespace rex::input {

// Android's source words (android/input.h: AINPUT_SOURCE_GAMEPAD and
// AINPUT_SOURCE_JOYSTICK), repeated here so the rule can be tested anywhere.
inline constexpr int32_t kSourceGamepad = 0x00000401;
inline constexpr int32_t kSourceJoystick = 0x01000010;

// Whether an event's source is one only a game controller has: its buttons or
// its sticks. The whole word has to be there. (`source & GAMEPAD` alone is
// true of every keyboard: the two share their low bit.)
constexpr bool IsControllerSource(int32_t source) {
  return (source & kSourceGamepad) == kSourceGamepad ||
         (source & kSourceJoystick) == kSourceJoystick;
}

// How far a stick or trigger has to be pushed (of 1) before it counts as a
// player using the controller. Well clear of a worn stick's rest position.
inline constexpr float kDeliberatePush = 0.5f;

constexpr bool IsDeliberatePush(float value) {
  return value >= kDeliberatePush || value <= -kDeliberatePush;
}

class PadSlots {
 public:
  static constexpr uint32_t kPlayers = 4;
  static constexpr uint32_t kNoPlayer = UINT32_MAX;

  struct Seat {
    uint32_t player;  // 0 to 3, or kNoPlayer: the event is nobody's
    bool is_new;      // this call gave the device its seat
  };

  // The player an event from this device is for.
  //   controller_source: see IsControllerSource.
  //   deliberate: a button pressed, or a stick or trigger pushed (see
  //     IsDeliberatePush); not a button let go or a stick near its rest.
  // Both only matter for a device not seated yet. kNoPlayer comes back for a
  // controller not used yet, and for one too many.
  constexpr Seat SeatFor(int32_t device_id, bool controller_source, bool deliberate) {
    if (device_id <= 0) {
      return {0, false};
    }
    for (uint32_t player = 0; player < kPlayers; ++player) {
      if (device_[player] == device_id) {
        return {player, false};
      }
    }
    if (!controller_source) {
      return {0, false};
    }
    if (!deliberate) {
      return {kNoPlayer, false};
    }
    for (uint32_t player = 0; player < kPlayers; ++player) {
      if (device_[player] == 0) {
        device_[player] = device_id;
        return {player, true};
      }
    }
    return {kNoPlayer, false};
  }

  // The device is gone. Returns the player it was, or kNoPlayer if it had no
  // seat.
  constexpr uint32_t Forget(int32_t device_id) {
    if (device_id <= 0) {
      return kNoPlayer;
    }
    for (uint32_t player = 0; player < kPlayers; ++player) {
      if (device_[player] == device_id) {
        device_[player] = 0;
        return player;
      }
    }
    return kNoPlayer;
  }

  constexpr void Clear() { device_ = {}; }

  constexpr bool empty() const {
    for (int32_t device : device_) {
      if (device != 0) {
        return false;
      }
    }
    return true;
  }

  // The controller in this player's seat, or 0 for none.
  constexpr int32_t DeviceOf(uint32_t player) const {
    return player < kPlayers ? device_[player] : 0;
  }

 private:
  // 0: free. No real device has that id.
  std::array<int32_t, kPlayers> device_{};
};

}  // namespace rex::input
