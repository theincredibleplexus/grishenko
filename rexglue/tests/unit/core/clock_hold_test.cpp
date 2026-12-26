/**
 * @file        tests/unit/core/clock_hold_test.cpp
 * @brief       Unit tests for waiting out a hold of the guest's clock
 *              (rex::chrono::Clock::WaitWhileGuestTicksHeld).
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 */

#include <chrono>
#include <thread>

#include <catch2/catch_test_macros.hpp>

#include <rex/chrono/clock.h>

using rex::chrono::Clock;
using std::chrono::milliseconds;
using std::chrono::steady_clock;

namespace {

long long MillisSince(steady_clock::time_point from) {
  return std::chrono::duration_cast<milliseconds>(steady_clock::now() - from).count();
}

// How long it took, in milliseconds.
template <typename Work>
long long Took(Work&& work) {
  const auto from = steady_clock::now();
  work();
  return MillisSince(from);
}

// Leaves the clock as it found it, whatever a failed check skipped.
struct ClockPutBack {
  ~ClockPutBack() { Clock::HoldGuestTicks(false); }
};

}  // namespace

TEST_CASE("Waiting out a hold of a clock that is not held returns at once", "[clock_hold]") {
  ClockPutBack put_back;

  const long long took = Took([] { Clock::WaitWhileGuestTicksHeld(milliseconds(500)); });

  REQUIRE(took < 100);
}

TEST_CASE("Waiting out a hold ends when the clock is let go", "[clock_hold]") {
  ClockPutBack put_back;
  Clock::HoldGuestTicks(true);
  std::jthread lets_go([] {
    std::this_thread::sleep_for(milliseconds(100));
    Clock::HoldGuestTicks(false);
  });

  const long long took = Took([] { Clock::WaitWhileGuestTicksHeld(milliseconds(3000)); });

  REQUIRE(took >= 90);
  REQUIRE(took < 1500);
}

TEST_CASE("Waiting out a hold gives up after the time given", "[clock_hold]") {
  ClockPutBack put_back;
  Clock::HoldGuestTicks(true);

  const long long took = Took([] { Clock::WaitWhileGuestTicksHeld(milliseconds(150)); });

  REQUIRE(took >= 140);
  REQUIRE(took < 1500);
}
