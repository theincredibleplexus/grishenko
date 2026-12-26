/**
 * @file        tests/unit/core/sleeping_wait_test.cpp
 * @brief       Unit tests for rex::thread::SleepingWait, the way the timer
 *              queue's thread waits for the next timer to be handed in.
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 */

#include <atomic>
#include <chrono>
#include <cstdint>
#include <thread>

#include <catch2/catch_test_macros.hpp>

#include <rex/thread/sleeping_wait.h>

using rex::thread::SleepingWait;
using std::chrono::milliseconds;
using std::chrono::steady_clock;
using Sequence = SleepingWait::sequence_t;

namespace {

// How long it took, in milliseconds.
template <typename Work>
long long Took(Work&& work) {
  const auto from = steady_clock::now();
  work();
  return std::chrono::duration_cast<milliseconds>(steady_clock::now() - from).count();
}

// Waits, for at most two seconds, until it holds.
template <typename Check>
bool Soon(Check&& check) {
  const auto until = steady_clock::now() + std::chrono::seconds(2);
  while (!check()) {
    if (steady_clock::now() >= until) {
      return false;
    }
    std::this_thread::sleep_for(milliseconds(1));
  }
  return true;
}

// True when the wait's answer says the awaited item came.
bool Came(Sequence answer, Sequence awaited) {
  return static_cast<int64_t>(answer - awaited) >= 0;
}

// Hands the item in when it goes out of scope, so a waiter left behind by a
// failed check is not left asleep.
struct HandInAtEnd {
  SleepingWait& wait;
  std::atomic<Sequence>& published;
  Sequence item;
  ~HandInAtEnd() {
    published.store(item);
    wait.signal_all_when_blocking();
  }
};

}  // namespace

TEST_CASE("A wait for an item already handed in returns at once", "[sleeping_wait]") {
  SleepingWait wait;
  std::atomic<Sequence> published{5};
  const std::atomic<Sequence>* const all[1] = {&published};

  Sequence answer = 0;
  const long long took = Took([&] {
    answer = wait.wait_until_published(5, 1, all, steady_clock::now() + std::chrono::seconds(2));
  });

  REQUIRE(answer == 5);
  REQUIRE(took < 500);
}

TEST_CASE("A timed wait gives up at its time and says nothing came", "[sleeping_wait]") {
  SleepingWait wait;
  std::atomic<Sequence> published{4};
  const std::atomic<Sequence>* const all[1] = {&published};

  Sequence answer = 5;
  const long long took = Took([&] {
    answer = wait.wait_until_published(5, 1, all, steady_clock::now() + milliseconds(150));
  });

  REQUIRE_FALSE(Came(answer, 5));
  REQUIRE(took >= 140);
  REQUIRE(took < 1500);
}

TEST_CASE("A wait given a length of time gives up after it", "[sleeping_wait]") {
  SleepingWait wait;
  std::atomic<Sequence> published{4};
  const std::atomic<Sequence>* const all[1] = {&published};

  Sequence answer = 5;
  const long long took =
      Took([&] { answer = wait.wait_until_published(5, 1, all, milliseconds(150)); });

  REQUIRE_FALSE(Came(answer, 5));
  REQUIRE(took >= 140);
  REQUIRE(took < 1500);
}

TEST_CASE("A timed wait ends as soon as the item is handed in", "[sleeping_wait]") {
  SleepingWait wait;
  std::atomic<Sequence> published{4};
  const std::atomic<Sequence>* const all[1] = {&published};

  std::jthread hands_in([&] {
    std::this_thread::sleep_for(milliseconds(100));
    published.store(5);
    wait.signal_all_when_blocking();
  });

  Sequence answer = 0;
  const long long took = Took([&] {
    answer = wait.wait_until_published(5, 1, all, steady_clock::now() + std::chrono::seconds(5));
  });

  REQUIRE(answer == 5);
  REQUIRE(took >= 90);
  REQUIRE(took < 2000);
}

TEST_CASE("A wait until the end of time sleeps until the item is handed in", "[sleeping_wait]") {
  // What the timer thread asks for when no timer is pending.
  SleepingWait wait;
  std::atomic<Sequence> published{4};
  const std::atomic<Sequence>* const all[1] = {&published};
  std::atomic<bool> returned{false};
  std::atomic<Sequence> answer{0};

  std::jthread waiter([&] {
    answer.store(wait.wait_until_published(5, 1, all, steady_clock::time_point::max()));
    returned.store(true);
  });
  HandInAtEnd at_end{wait, published, 5};

  std::this_thread::sleep_for(milliseconds(150));
  REQUIRE_FALSE(returned.load());

  published.store(5);
  wait.signal_all_when_blocking();
  REQUIRE(Soon([&] { return returned.load(); }));
  REQUIRE(answer.load() == 5);
}

TEST_CASE("A wait with no time limit sleeps until the item is handed in", "[sleeping_wait]") {
  SleepingWait wait;
  std::atomic<Sequence> published{4};
  const std::atomic<Sequence>* const all[1] = {&published};
  std::atomic<bool> returned{false};
  std::atomic<Sequence> answer{0};

  std::jthread waiter([&] {
    answer.store(wait.wait_until_published(5, 1, all));
    returned.store(true);
  });
  HandInAtEnd at_end{wait, published, 5};

  std::this_thread::sleep_for(milliseconds(150));
  REQUIRE_FALSE(returned.load());

  published.store(5);
  wait.signal_all_when_blocking();
  REQUIRE(Soon([&] { return returned.load(); }));
  REQUIRE(answer.load() == 5);
}

TEST_CASE("With several to watch, the wait is for the one furthest behind", "[sleeping_wait]") {
  SleepingWait wait;
  std::atomic<Sequence> ahead{9};
  std::atomic<Sequence> behind{4};
  const std::atomic<Sequence>* const all[2] = {&ahead, &behind};

  const Sequence none =
      wait.wait_until_published(5, 2, all, steady_clock::now() + milliseconds(50));
  REQUIRE_FALSE(Came(none, 5));

  behind.store(6);
  wait.signal_all_when_blocking();
  const Sequence both =
      wait.wait_until_published(5, 2, all, steady_clock::now() + std::chrono::seconds(2));
  REQUIRE(both == 6);
}
