#pragma once
// Players 2 to 4 of a split-screen game.
//
// A title lets a player into a local game only if that player is signed in,
// and there is one profile: player 1's. So the others are signed in as guests,
// people without a profile of their own, from the moment the title finds a
// controller of theirs. Nothing of a guest is kept between sittings.
//
// A guest stays signed in when the controller goes away: a controller that
// falls asleep in a match is a controller to reconnect, not a player who
// left. Guests leave when the setting that asked for them is turned off.

#include <atomic>
#include <cstdint>
#include <string>

namespace rex::system::xam {

class GuestPlayers {
 public:
  static constexpr uint32_t kPlayers = 4;

  // What the title's look at one controller says. `wanted`: the setting for
  // guests is on. True when the set of signed-in players changed with it, and
  // the title is to be told (see SignedIn). Any thread.
  bool Seen(bool wanted, uint32_t user_index, bool connected) {
    uint32_t before = guests_.load(std::memory_order_relaxed);
    for (;;) {
      uint32_t after = before;
      if (!wanted) {
        after = 0;
      } else if (connected && user_index > 0 && user_index < kPlayers) {
        after |= 1u << user_index;
      }
      if (after == before) {
        return false;
      }
      if (guests_.compare_exchange_weak(before, after, std::memory_order_relaxed)) {
        return true;
      }
    }
  }

  bool IsGuest(uint32_t user_index) const {
    return user_index < kPlayers &&
           (guests_.load(std::memory_order_relaxed) & (1u << user_index)) != 0;
  }

  // A bit a player, as the sign-in notice carries it. Player 1 has the
  // profile and is always there.
  uint32_t SignedIn() const { return 1u | guests_.load(std::memory_order_relaxed); }

  static std::string Name(uint32_t user_index) {
    return "Player " + std::to_string(user_index + 1);
  }

  // An id of the kind a profile kept on the console alone has (top four bits
  // 0xE), and never one a real profile was given.
  static uint64_t Xuid(uint32_t user_index) { return 0xE000000000001000ull + user_index; }

 private:
  std::atomic<uint32_t> guests_{0};
};

}  // namespace rex::system::xam
