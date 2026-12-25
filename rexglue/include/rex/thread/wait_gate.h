/**
 * @file        rex/thread/wait_gate.h
 * @brief       A gate threads pass on their way out of a blocking wait.
 *
 * While the guest's memory is being copied or replaced, no thread may be
 * running guest code. A thread that is blocked in a host wait is not, and it
 * can be left where it is as long as it cannot come back out unnoticed. So
 * every blocking wait is wrapped in a Passage: closing the gate keeps a
 * thread that finishes its wait in host code until the gate opens again, and
 * each thread's Member says where it is, so the one doing the copying can see
 * when every other thread is out of guest code.
 *
 * Closing the gate does not stop a thread that is running. Whoever closes it
 * waits until no Member reads kRunning.
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 */

#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <mutex>

namespace rex::thread {

class WaitGate {
 public:
  enum class Where : uint8_t {
    kRunning = 0,  // in guest code, or about to be
    kWaiting = 1,  // inside a blocking wait
    kHeld = 2,     // out of its wait, kept at the closed gate
  };

  /// One thread's place, readable from any thread.
  class Member {
   public:
    Where where() const { return static_cast<Where>(where_.load(std::memory_order_seq_cst)); }

   private:
    friend class WaitGate;
    std::atomic<uint8_t> where_{static_cast<uint8_t>(Where::kRunning)};
    // Waits inside waits; touched by the thread itself only.
    uint32_t depth_ = 0;
  };

  /// Around a blocking wait, on the waiting thread. A thread the gate does
  /// not know (member is null) passes untouched.
  class Passage {
   public:
    Passage(WaitGate& gate, Member* member) : gate_(gate), member_(member) {
      if (member_ && member_->depth_++ == 0) {
        member_->where_.store(static_cast<uint8_t>(Where::kWaiting), std::memory_order_seq_cst);
      }
    }
    ~Passage() {
      if (member_ && --member_->depth_ == 0) {
        gate_.Leave(*member_);
      }
    }
    Passage(const Passage&) = delete;
    Passage& operator=(const Passage&) = delete;

   private:
    WaitGate& gate_;
    Member* member_;
  };

  /// From now on a thread that finishes its wait stays in host code.
  void Close() {
    std::lock_guard<std::mutex> lock(mutex_);
    closed_.store(true, std::memory_order_seq_cst);
  }

  /// Lets every thread held at the gate go on.
  void Open() {
    {
      std::lock_guard<std::mutex> lock(mutex_);
      closed_.store(false, std::memory_order_seq_cst);
    }
    opened_.notify_all();
  }

  bool closed() const { return closed_.load(std::memory_order_seq_cst); }

 private:
  void Leave(Member& member) {
    for (;;) {
      // Say "running" first and look at the gate second, while whoever closes
      // the gate closes it first and looks at the threads second: one of the
      // two always sees the other, so a thread is never back in guest code
      // while it is believed to be out of it.
      member.where_.store(static_cast<uint8_t>(Where::kRunning), std::memory_order_seq_cst);
      if (!closed_.load(std::memory_order_seq_cst)) {
        return;
      }
      member.where_.store(static_cast<uint8_t>(Where::kHeld), std::memory_order_seq_cst);
      std::unique_lock<std::mutex> lock(mutex_);
      opened_.wait(lock, [this] { return !closed_.load(std::memory_order_seq_cst); });
    }
  }

  std::atomic<bool> closed_{false};
  std::mutex mutex_;
  std::condition_variable opened_;
};

}  // namespace rex::thread
