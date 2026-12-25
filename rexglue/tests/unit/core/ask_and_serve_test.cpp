/**
 * @file        tests/unit/core/ask_and_serve_test.cpp
 * @brief       Unit tests for rex::thread::AskAndServe, which keeps a thread
 *              that asks for work and the thread that does it in step.
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 */

#include <atomic>
#include <chrono>
#include <thread>

#include <catch2/catch_test_macros.hpp>

#include <rex/thread/ask_and_serve.h>

using rex::thread::AskAndServe;

namespace {

// Waits, for at most two seconds, until it holds.
template <typename Check>
bool Soon(Check&& check) {
  const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(2);
  while (!check()) {
    if (std::chrono::steady_clock::now() >= until) {
      return false;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  return true;
}

}  // namespace

TEST_CASE("ask and serve: a server woken with nothing asked has nothing to do", "[ask_and_serve]") {
  AskAndServe turns;
  CHECK_FALSE(turns.TakeUp());
  // Nor after an ask that has been closed again.
  turns.Asked();
  CHECK(turns.Answered());
  CHECK_FALSE(turns.TakeUp());
}

TEST_CASE("ask and serve: one ask is one piece of work, however often the server is woken",
          "[ask_and_serve]") {
  AskAndServe turns;
  turns.Asked();
  CHECK(turns.TakeUp());
  turns.Waiting();
  // The same wake-up again: late, or sent twice.
  CHECK_FALSE(turns.TakeUp());
  CHECK_FALSE(turns.TakeUp());
  CHECK(turns.Answered());
  CHECK_FALSE(turns.TakeUp());
}

TEST_CASE("ask and serve: the next ask is served again", "[ask_and_serve]") {
  AskAndServe turns;
  for (int i = 0; i < 3; ++i) {
    turns.Asked();
    CHECK(turns.TakeUp());
    turns.Waiting();
    CHECK(turns.Answered());
  }
}

TEST_CASE("ask and serve: the asker stays while the server is at work", "[ask_and_serve]") {
  AskAndServe turns;
  turns.Asked();
  REQUIRE(turns.TakeUp());

  std::atomic<bool> let_go{false};
  std::atomic<bool> in_step{false};
  std::thread asker([&] {
    in_step = turns.Answered(std::chrono::milliseconds(5000));
    let_go = true;
  });
  // Its own wait is over, but the server has not said it is done.
  std::this_thread::sleep_for(std::chrono::milliseconds(60));
  CHECK_FALSE(let_go.load());

  turns.Waiting();
  CHECK(Soon([&] { return let_go.load(); }));
  asker.join();
  CHECK(in_step.load());
}

TEST_CASE("ask and serve: an asker whose server never comes back is let go in the end",
          "[ask_and_serve]") {
  AskAndServe turns;
  turns.Asked();
  REQUIRE(turns.TakeUp());
  const auto began = std::chrono::steady_clock::now();
  CHECK_FALSE(turns.Answered(std::chrono::milliseconds(40)));
  CHECK(std::chrono::steady_clock::now() - began >= std::chrono::milliseconds(35));
  // And is not held up by it the next time.
  turns.Waiting();
  turns.Asked();
  CHECK(turns.TakeUp());
  turns.Waiting();
  CHECK(turns.Answered());
}

TEST_CASE("ask and serve: an asker nobody is serving is let go at once", "[ask_and_serve]") {
  AskAndServe turns;
  turns.Asked();
  const auto began = std::chrono::steady_clock::now();
  CHECK(turns.Answered());
  CHECK(std::chrono::steady_clock::now() - began < std::chrono::milliseconds(500));
}
