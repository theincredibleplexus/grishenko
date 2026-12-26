/**
 * @file        tests/unit/core/timer_queue_test.cpp
 * @brief       Unit tests for the timer queue: timers run at their time
 *              whether its thread was asleep or busy when they were handed in.
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 */

#include <atomic>
#include <chrono>
#include <thread>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include <rex/thread.h>
#include <rex/thread/timer_queue.h>

using rex::thread::HighResolutionTimer;
using rex::thread::QueueTimerOnce;
using std::chrono::milliseconds;
using std::chrono::steady_clock;

namespace {

// Waits, for at most three seconds, until it holds.
template <typename Check>
bool Soon(Check&& check) {
  const auto until = steady_clock::now() + std::chrono::seconds(3);
  while (!check()) {
    if (steady_clock::now() >= until) {
      return false;
    }
    std::this_thread::sleep_for(milliseconds(1));
  }
  return true;
}

long long MillisSince(steady_clock::time_point from) {
  return std::chrono::duration_cast<milliseconds>(steady_clock::now() - from).count();
}

void CountOne(void* count) {
  static_cast<std::atomic<int>*>(count)->fetch_add(1);
}

}  // namespace

TEST_CASE("A timer runs once, and not before its time", "[timer_queue]") {
  std::atomic<int> runs{0};
  const auto from = steady_clock::now();

  QueueTimerOnce(&CountOne, &runs, from + milliseconds(60));

  REQUIRE(Soon([&] { return runs.load() == 1; }));
  REQUIRE(MillisSince(from) >= 60);
  std::this_thread::sleep_for(milliseconds(100));
  REQUIRE(runs.load() == 1);
}

TEST_CASE("A timer handed in after the queue has long been idle runs on time", "[timer_queue]") {
  std::atomic<int> runs{0};
  std::this_thread::sleep_for(milliseconds(300));
  const auto from = steady_clock::now();

  QueueTimerOnce(&CountOne, &runs, from + milliseconds(20));

  REQUIRE(Soon([&] { return runs.load() == 1; }));
  REQUIRE(MillisSince(from) < 500);
}

TEST_CASE("A sooner timer is not kept waiting by a later one", "[timer_queue]") {
  std::atomic<int> later_runs{0};
  std::atomic<int> sooner_runs{0};
  const auto from = steady_clock::now();

  auto later = QueueTimerOnce(&CountOne, &later_runs, from + std::chrono::seconds(30));
  std::this_thread::sleep_for(milliseconds(50));
  QueueTimerOnce(&CountOne, &sooner_runs, steady_clock::now() + milliseconds(20));

  const bool sooner_ran = Soon([&] { return sooner_runs.load() == 1; });
  const long long took = MillisSince(from);
  if (auto item = later.lock()) {
    item->Disarm();
  }
  REQUIRE(sooner_ran);
  REQUIRE(took < 1000);
  REQUIRE(later_runs.load() == 0);
}

TEST_CASE("A repeating timer keeps running until it is let go", "[timer_queue]") {
  std::atomic<int> runs{0};
  auto timer = HighResolutionTimer::CreateRepeating(milliseconds(10), [&] { runs.fetch_add(1); });

  std::this_thread::sleep_for(milliseconds(300));
  const int while_running = runs.load();
  REQUIRE(while_running >= 15);
  REQUIRE(while_running <= 45);

  timer.reset();
  const int at_end = runs.load();
  std::this_thread::sleep_for(milliseconds(100));
  REQUIRE(runs.load() == at_end);
}

TEST_CASE("Timers handed in from several threads at once all run", "[timer_queue]") {
  constexpr int kThreads = 8;
  constexpr int kEach = 100;
  std::atomic<int> runs{0};

  {
    std::vector<std::jthread> threads;
    for (int t = 0; t < kThreads; ++t) {
      threads.emplace_back([&runs, t] {
        for (int i = 0; i < kEach; ++i) {
          QueueTimerOnce(&CountOne, &runs, steady_clock::now() + milliseconds(5 + (i + t) % 40));
        }
      });
    }
  }

  REQUIRE(Soon([&] { return runs.load() == kThreads * kEach; }));
  std::this_thread::sleep_for(milliseconds(100));
  REQUIRE(runs.load() == kThreads * kEach);
}
