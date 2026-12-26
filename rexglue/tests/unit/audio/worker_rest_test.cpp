/**
 * @file        tests/unit/audio/worker_rest_test.cpp
 * @brief       Unit tests for rex::audio::RestAfterIdleTurn, the rest the
 *              audio worker takes after a turn in which it pumped nothing.
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 */

#include <chrono>
#include <thread>

#include <catch2/catch_test_macros.hpp>

#include <rex/audio/worker_rest.h>
#include <rex/thread.h>

using rex::audio::RestAfterIdleTurn;
using rex::thread::WaitResult;
using std::chrono::milliseconds;

namespace {

// How long it took, in milliseconds.
template <typename Work>
long long Took(Work&& work) {
  const auto from = std::chrono::steady_clock::now();
  work();
  return std::chrono::duration_cast<milliseconds>(std::chrono::steady_clock::now() - from).count();
}

}  // namespace

// The wait that timed out was itself half a second of nothing. A rest on top
// of it is half a second in which a frame asked for goes unheard: the first
// frame after a held output is released was taken up that late, and the sound
// already queued (some 40 ms) ran out long before.
TEST_CASE("audio worker: a wait that timed out is not followed by a rest", "[audio_worker]") {
  auto registered = rex::thread::Event::CreateAutoResetEvent(false);
  REQUIRE(registered);

  const auto took =
      Took([&] { RestAfterIdleTurn(WaitResult::kTimeout, registered.get(), milliseconds(400)); });

  CHECK(took < 100);
}

TEST_CASE("audio worker: a wait cut short by something else is followed by a rest",
          "[audio_worker]") {
  auto registered = rex::thread::Event::CreateAutoResetEvent(false);
  REQUIRE(registered);

  const auto took = Took(
      [&] { RestAfterIdleTurn(WaitResult::kUserCallback, registered.get(), milliseconds(150)); });

  CHECK(took >= 140);
}

TEST_CASE("audio worker: a newly registered output ends the rest", "[audio_worker]") {
  auto registered = rex::thread::Event::CreateAutoResetEvent(false);
  REQUIRE(registered);

  std::thread output([&] {
    std::this_thread::sleep_for(milliseconds(30));
    registered->Set();
  });
  const auto took = Took(
      [&] { RestAfterIdleTurn(WaitResult::kUserCallback, registered.get(), milliseconds(3000)); });
  output.join();

  CHECK(took < 1500);
}
