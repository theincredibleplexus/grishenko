#pragma once
/**
 * The state of the four pads, as a driver that is fed events keeps it.
 *
 * Two ways of working:
 *   - one pad for everyone (the way it starts): every controller writes
 *     player 1's pad, and the other three players have no controller;
 *   - a pad for each: controllers are seated as pad_slots.h says, and each
 *     writes its own.
 *
 * A change from one to the other lets go of everything held. So does a
 * controller that goes away: a pad whose controller has gone comes to rest,
 * or the stick it was holding would stay held.
 *
 * Pure state, no platform calls and no locking: the driver that owns one
 * guards it and publishes what it needs to.
 */

#include <array>
#include <cstdint>

#include <rex/input/pad_slots.h>

namespace rex::input {

// One pad, in the game's own terms. Packed to 16 bytes so that a
// std::atomic of it is lock-free on AArch64.
struct PadState {
  uint32_t packet_number = 0;  // goes up with every change
  uint16_t buttons = 0;
  uint8_t left_trigger = 0;
  uint8_t right_trigger = 0;
  int16_t thumb_lx = 0;
  int16_t thumb_ly = 0;
  int16_t thumb_rx = 0;
  int16_t thumb_ry = 0;
};
static_assert(sizeof(PadState) == 16);

class PadBank {
 public:
  static constexpr uint32_t kPlayers = PadSlots::kPlayers;

  bool per_controller() const { return per_controller_; }

  // Says which way to work from here on. Returns whether that is a change; a
  // change brings every pad to rest and empties the seats.
  bool SetPerController(bool on) {
    if (on == per_controller_) {
      return false;
    }
    per_controller_ = on;
    seats_.Clear();
    for (PadState& pad : pads_) {
      Rest(pad);
    }
    return true;
  }

  // The pad an event from this device writes to, or nullptr when the event
  // is nobody's: from a controller not used yet, or from one too many (see
  // PadSlots::SeatFor for the two flags). `seated`, if given, is set to the
  // player when this call gave the device its seat (worth a line in the log)
  // and to kNoPlayer otherwise.
  PadState* PadFor(int32_t device_id, bool controller_source, bool deliberate,
                   uint32_t* seated = nullptr) {
    if (seated) {
      *seated = PadSlots::kNoPlayer;
    }
    if (!per_controller_) {
      return &pads_[0];
    }
    const PadSlots::Seat seat = seats_.SeatFor(device_id, controller_source, deliberate);
    if (seat.player == PadSlots::kNoPlayer) {
      return nullptr;
    }
    if (seat.is_new && seated) {
      *seated = seat.player;
    }
    return &pads_[seat.player];
  }

  // The device is gone. Its pad comes to rest and its seat is free. Returns
  // the player it was, or kNoPlayer if it had no seat.
  uint32_t Forget(int32_t device_id) {
    const uint32_t player = seats_.Forget(device_id);
    if (player != PadSlots::kNoPlayer) {
      Rest(pads_[player]);
    }
    return player;
  }

  const PadState& pad(uint32_t player) const { return pads_[player]; }

  // The controller in this player's seat, or 0 for none.
  int32_t DeviceOf(uint32_t player) const { return seats_.DeviceOf(player); }

  // Whether the game is told this player has a controller. Player 1 always
  // has: a game that waits for a controller before it starts must not wait
  // for a button to be pressed first.
  bool Connected(uint32_t player) const {
    return player == 0 || seats_.DeviceOf(player) != 0;
  }

 private:
  // Everything let go of, and the count moved on so that the change is seen.
  static void Rest(PadState& pad) {
    const uint32_t next = pad.packet_number + 1;
    pad = PadState{};
    pad.packet_number = next;
  }

  bool per_controller_ = false;
  PadSlots seats_;
  std::array<PadState, kPlayers> pads_{};
};

}  // namespace rex::input
