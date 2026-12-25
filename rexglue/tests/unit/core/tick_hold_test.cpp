/**
 * @file        tests/unit/core/tick_hold_test.cpp
 * @brief       Unit tests for rex::chrono::TickHold, which stops the guest's
 *              tick count while the game is paused.
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 */

#include <atomic>
#include <cstdint>
#include <thread>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include <rex/chrono/tick_hold.h>

using rex::chrono::TickHold;

namespace {
// Reads the hold as the clock does, with a raw tick that is simply given.
uint64_t Seen(const TickHold& hold, uint64_t raw) {
  return hold.Read([raw] { return raw; });
}
void HoldAt(TickHold& hold, uint64_t raw) {
  hold.Hold([raw] { return raw; });
}
void ReleaseAt(TickHold& hold, uint64_t raw) {
  hold.Release([raw] { return raw; });
}
}  // namespace

TEST_CASE("tick hold: a clock that was never held is the raw clock", "[tick_hold]") {
  TickHold hold;
  CHECK_FALSE(hold.held());
  CHECK(hold.hidden() == 0);
  CHECK(Seen(hold, 0) == 0);
  CHECK(Seen(hold, 12345) == 12345);
}

TEST_CASE("tick hold: the clock stands still while held and carries on from there",
          "[tick_hold]") {
  TickHold hold;
  HoldAt(hold, 1000);
  CHECK(hold.held());
  CHECK(Seen(hold, 1000) == 1000);
  CHECK(Seen(hold, 1500) == 1000);
  CHECK(Seen(hold, 900000) == 1000);

  ReleaseAt(hold, 4000);
  CHECK_FALSE(hold.held());
  CHECK(hold.hidden() == 3000);
  // No lurch: the first tick after the hold is the tick it stopped at.
  CHECK(Seen(hold, 4000) == 1000);
  CHECK(Seen(hold, 4100) == 1100);
}

TEST_CASE("tick hold: several holds add up", "[tick_hold]") {
  TickHold hold;
  HoldAt(hold, 100);
  ReleaseAt(hold, 600);    // 500 hidden
  HoldAt(hold, 1000);      // the guest sees 500 here
  CHECK(Seen(hold, 5000) == 500);
  ReleaseAt(hold, 3000);   // 2000 more hidden
  CHECK(hold.hidden() == 2500);
  CHECK(Seen(hold, 3000) == 500);
  CHECK(Seen(hold, 3010) == 510);
}

TEST_CASE("tick hold: asking twice changes nothing", "[tick_hold]") {
  TickHold hold;
  ReleaseAt(hold, 50);  // not held: nothing to release
  CHECK(hold.hidden() == 0);
  CHECK(Seen(hold, 70) == 70);

  HoldAt(hold, 1000);
  HoldAt(hold, 2000);  // already held: the first hold stands
  CHECK(Seen(hold, 2500) == 1000);
  ReleaseAt(hold, 3000);
  ReleaseAt(hold, 9000);  // already released
  CHECK(hold.hidden() == 2000);
  CHECK(Seen(hold, 9000) == 7000);
}

TEST_CASE("tick hold: a raw clock that misbehaves cannot run the guest clock backwards",
          "[tick_hold]") {
  TickHold hold;
  HoldAt(hold, 1000);
  // A reading taken just before the hold began is still what it was.
  CHECK(Seen(hold, 990) == 990);
  // Released with a raw tick earlier than the hold: nothing is hidden.
  ReleaseAt(hold, 400);
  CHECK(hold.hidden() == 0);
  CHECK(Seen(hold, 1000) == 1000);

  // More hidden than the raw clock has counted: the guest sees zero, not a
  // wrapped-around huge number.
  TickHold other;
  HoldAt(other, 10);
  ReleaseAt(other, 5000);
  CHECK(Seen(other, 100) == 0);
}

TEST_CASE("tick hold: readers on other threads never see the clock go back",
          "[tick_hold]") {
  TickHold hold;
  std::atomic<uint64_t> raw{1};
  std::atomic<bool> stop{false};
  std::atomic<int> went_back{0};

  std::vector<std::thread> readers;
  for (int i = 0; i < 3; ++i) {
    readers.emplace_back([&] {
      uint64_t last = 0;
      while (!stop.load(std::memory_order_relaxed)) {
        const uint64_t now =
            hold.Read([&raw] { return raw.fetch_add(1, std::memory_order_relaxed); });
        if (now < last) {
          went_back.fetch_add(1, std::memory_order_relaxed);
        }
        last = now;
      }
    });
  }
  for (int i = 0; i < 2000; ++i) {
    hold.Hold([&raw] { return raw.fetch_add(1, std::memory_order_relaxed); });
    std::this_thread::yield();
    // A thousand ticks pass while held.
    hold.Release([&raw] { return raw.fetch_add(1000, std::memory_order_relaxed) + 1000; });
    std::this_thread::yield();
  }
  stop.store(true);
  for (auto& reader : readers) {
    reader.join();
  }
  CHECK(went_back.load() == 0);
  CHECK_FALSE(hold.held());
}

// A checkpoint puts the game back at an earlier moment: its clock has to read
// what it read then, or the game sees the time since as one long frame.
namespace {
void RewindAt(TickHold& hold, uint64_t guest_tick, uint64_t raw) {
  hold.RewindTo(guest_tick, [raw] { return raw; });
}
}  // namespace

TEST_CASE("tick hold: a rewound clock reads the earlier tick and runs on from it",
          "[tick_hold]") {
  TickHold hold;
  CHECK(Seen(hold, 5000) == 5000);
  RewindAt(hold, 2000, 5000);
  CHECK(Seen(hold, 5000) == 2000);
  CHECK(Seen(hold, 5100) == 2100);
}

TEST_CASE("tick hold: a clock rewound while held stands at the earlier tick", "[tick_hold]") {
  TickHold hold;
  HoldAt(hold, 5000);
  RewindAt(hold, 2000, 7000);
  CHECK(hold.held());
  CHECK(Seen(hold, 7000) == 2000);
  CHECK(Seen(hold, 8000) == 2000);

  ReleaseAt(hold, 9000);
  CHECK(Seen(hold, 9000) == 2000);
  CHECK(Seen(hold, 9100) == 2100);
}

TEST_CASE("tick hold: a rewind adds to the time earlier holds hid", "[tick_hold]") {
  TickHold hold;
  HoldAt(hold, 1000);
  ReleaseAt(hold, 4000);
  CHECK(Seen(hold, 6000) == 3000);

  RewindAt(hold, 2500, 6000);
  CHECK(Seen(hold, 6000) == 2500);
  CHECK(Seen(hold, 6400) == 2900);
}

TEST_CASE("tick hold: a rewind never moves the clock forward", "[tick_hold]") {
  TickHold hold;
  RewindAt(hold, 8000, 5000);
  CHECK(Seen(hold, 5000) == 5000);

  HoldAt(hold, 6000);
  RewindAt(hold, 6500, 7000);
  CHECK(Seen(hold, 7000) == 6000);
}
