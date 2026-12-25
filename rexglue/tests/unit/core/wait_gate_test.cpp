/**
 * @file        tests/unit/core/wait_gate_test.cpp
 * @brief       Unit tests for rex::thread::WaitGate, which keeps threads that
 *              come out of a blocking wait in host code while the guest's
 *              memory is copied or replaced.
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 */

#include <atomic>
#include <chrono>
#include <thread>

#include <catch2/catch_test_macros.hpp>

#include <rex/thread/wait_gate.h>

using rex::thread::WaitGate;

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

// A thread that sits in a "wait" until told to leave it, then goes on.
struct Waiter {
  WaitGate& gate;
  WaitGate::Member member;
  std::atomic<bool> leave{false};
  std::atomic<bool> went_on{false};
  std::thread thread;

  explicit Waiter(WaitGate& g) : gate(g) {
    thread = std::thread([this] {
      {
        WaitGate::Passage passage(gate, &member);
        while (!leave.load()) {
          std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
      }
      went_on.store(true);
    });
  }
  ~Waiter() {
    leave.store(true);
    gate.Open();
    thread.join();
  }
};

}  // namespace

TEST_CASE("wait gate: a thread is running until it waits", "[wait_gate]") {
  WaitGate::Member member;
  CHECK(member.where() == WaitGate::Where::kRunning);
}

TEST_CASE("wait gate: a thread inside a wait is seen waiting", "[wait_gate]") {
  WaitGate gate;
  Waiter waiter(gate);
  CHECK(Soon([&] { return waiter.member.where() == WaitGate::Where::kWaiting; }));
  CHECK_FALSE(waiter.went_on.load());
}

TEST_CASE("wait gate: an open gate lets a thread leave its wait", "[wait_gate]") {
  WaitGate gate;
  Waiter waiter(gate);
  REQUIRE(Soon([&] { return waiter.member.where() == WaitGate::Where::kWaiting; }));
  waiter.leave.store(true);
  CHECK(Soon([&] { return waiter.went_on.load(); }));
  CHECK(waiter.member.where() == WaitGate::Where::kRunning);
}

TEST_CASE("wait gate: a thread leaving a wait is held while the gate is closed",
          "[wait_gate]") {
  WaitGate gate;
  Waiter waiter(gate);
  REQUIRE(Soon([&] { return waiter.member.where() == WaitGate::Where::kWaiting; }));

  gate.Close();
  CHECK(gate.closed());
  waiter.leave.store(true);
  REQUIRE(Soon([&] { return waiter.member.where() == WaitGate::Where::kHeld; }));
  // Held means held: it has not gone on, however long we look.
  std::this_thread::sleep_for(std::chrono::milliseconds(30));
  CHECK_FALSE(waiter.went_on.load());
  CHECK(waiter.member.where() == WaitGate::Where::kHeld);

  gate.Open();
  CHECK_FALSE(gate.closed());
  CHECK(Soon([&] { return waiter.went_on.load(); }));
  CHECK(waiter.member.where() == WaitGate::Where::kRunning);
}

TEST_CASE("wait gate: closing the gate does not touch a thread that is not waiting",
          "[wait_gate]") {
  WaitGate gate;
  WaitGate::Member member;
  gate.Close();
  CHECK(member.where() == WaitGate::Where::kRunning);
  gate.Open();
}

TEST_CASE("wait gate: a thread the gate does not know passes straight through", "[wait_gate]") {
  WaitGate gate;
  gate.Close();
  { WaitGate::Passage passage(gate, nullptr); }
  SUCCEED("did not block");
  gate.Open();
}

TEST_CASE("wait gate: every thread held is let go when the gate opens", "[wait_gate]") {
  WaitGate gate;
  Waiter first(gate);
  Waiter second(gate);
  REQUIRE(Soon([&] { return first.member.where() == WaitGate::Where::kWaiting; }));
  REQUIRE(Soon([&] { return second.member.where() == WaitGate::Where::kWaiting; }));
  gate.Close();
  first.leave.store(true);
  second.leave.store(true);
  REQUIRE(Soon([&] { return first.member.where() == WaitGate::Where::kHeld; }));
  REQUIRE(Soon([&] { return second.member.where() == WaitGate::Where::kHeld; }));
  gate.Open();
  CHECK(Soon([&] { return first.went_on.load() && second.went_on.load(); }));
}

TEST_CASE("wait gate: a wait inside a wait keeps the thread waiting until the outer one ends",
          "[wait_gate]") {
  WaitGate gate;
  WaitGate::Member member;
  std::atomic<int> step{0};
  std::atomic<bool> leave{false};
  std::thread thread([&] {
    {
      WaitGate::Passage outer(gate, &member);
      { WaitGate::Passage inner(gate, &member); }
      step.store(1);
      while (!leave.load()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
      }
    }
    step.store(2);
  });
  REQUIRE(Soon([&] { return step.load() == 1; }));
  // The inner wait is over, the outer one is not: still out of guest code.
  CHECK(member.where() == WaitGate::Where::kWaiting);
  leave.store(true);
  CHECK(Soon([&] { return step.load() == 2; }));
  CHECK(member.where() == WaitGate::Where::kRunning);
  thread.join();
}
