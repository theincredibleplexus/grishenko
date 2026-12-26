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
using rex::thread::HoldTimerQueue;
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

// Lets the queue go again, whatever a failed check skipped.
struct QueueLetGo {
  ~QueueLetGo() { HoldTimerQueue(false); }
};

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

TEST_CASE("A held queue runs no timer", "[timer_queue]") {
  QueueLetGo let_go;
  std::atomic<int> runs{0};
  auto timer = HighResolutionTimer::CreateRepeating(milliseconds(5), [&] { runs.fetch_add(1); });
  REQUIRE(Soon([&] { return runs.load() >= 3; }));

  HoldTimerQueue(true);
  const int when_held = runs.load();
  std::this_thread::sleep_for(milliseconds(150));

  REQUIRE(runs.load() == when_held);
}

TEST_CASE("Let go, a repeating timer carries on at its pace and does not catch up",
          "[timer_queue]") {
  QueueLetGo let_go;
  std::atomic<int> runs{0};
  auto timer = HighResolutionTimer::CreateRepeating(milliseconds(10), [&] { runs.fetch_add(1); });
  REQUIRE(Soon([&] { return runs.load() >= 2; }));

  HoldTimerQueue(true);
  std::this_thread::sleep_for(milliseconds(500));
  HoldTimerQueue(false);
  const int from = runs.load();
  std::this_thread::sleep_for(milliseconds(200));
  const int ran = runs.load() - from;

  // About 20 at its pace. Making up for the half second held would add 50.
  REQUIRE(ran >= 8);
  REQUIRE(ran <= 35);
}

TEST_CASE("A timer due while the queue is held runs later by the length of the hold",
          "[timer_queue]") {
  QueueLetGo let_go;
  std::atomic<int> runs{0};
  const auto from = steady_clock::now();
  QueueTimerOnce(&CountOne, &runs, from + milliseconds(100));

  HoldTimerQueue(true);
  std::this_thread::sleep_for(milliseconds(300));
  REQUIRE(runs.load() == 0);
  HoldTimerQueue(false);

  // 100 ms were asked for and none of them had passed when it was held.
  REQUIRE(Soon([&] { return runs.load() == 1; }));
  REQUIRE(MillisSince(from) >= 380);
}

TEST_CASE("A timer handed in while the queue is held waits its own time once let go",
          "[timer_queue]") {
  QueueLetGo let_go;
  std::atomic<int> runs{0};

  HoldTimerQueue(true);
  std::this_thread::sleep_for(milliseconds(200));
  QueueTimerOnce(&CountOne, &runs, steady_clock::now() + milliseconds(150));
  std::this_thread::sleep_for(milliseconds(300));
  REQUIRE(runs.load() == 0);
  const auto let_go_at = steady_clock::now();
  HoldTimerQueue(false);

  REQUIRE(Soon([&] { return runs.load() == 1; }));
  // The 150 ms it asked for, counted from when the queue was let go. Counted
  // from when it was handed in, with the hold added on top, it would be 350.
  const long long after = MillisSince(let_go_at);
  REQUIRE(after >= 130);
  REQUIRE(after < 300);
}

TEST_CASE("Holding or letting go of the queue twice changes nothing", "[timer_queue]") {
  QueueLetGo let_go;
  std::atomic<int> runs{0};

  HoldTimerQueue(false);
  HoldTimerQueue(true);
  HoldTimerQueue(true);
  QueueTimerOnce(&CountOne, &runs, steady_clock::now() + milliseconds(20));
  std::this_thread::sleep_for(milliseconds(100));
  REQUIRE(runs.load() == 0);
  HoldTimerQueue(false);
  HoldTimerQueue(false);

  REQUIRE(Soon([&] { return runs.load() == 1; }));
}
