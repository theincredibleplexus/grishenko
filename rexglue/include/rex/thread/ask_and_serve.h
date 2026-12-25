/**
 * @file        rex/thread/ask_and_serve.h
 * @brief       Keeps an asker and its server in step: one piece of work for
 *              each ask, and the asker stays until the work is done.
 *
 * One thread asks for a piece of work and waits for it. Another waits to be
 * asked, does the work, says so and waits again. Tied together by two events
 * alone, the pair comes apart when a wake-up arrives late, twice or for
 * nothing: the server starts on work nobody is waiting for, or the asker goes
 * on while the server is still at it.
 *
 * This keeps count beside the events. The server is let through only for an
 * ask it has not served yet, and the asker is not let go while the server is
 * at work on what it asked for.
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 */

#pragma once

#include <chrono>
#include <condition_variable>
#include <mutex>

namespace rex::thread {

class AskAndServe {
 public:
  /// The asker asks: call it before the server is woken.
  void Asked() {
    std::lock_guard<std::mutex> lock(lock_);
    asked_ = true;
    served_ = false;
  }

  /// The asker's wait is over. It is kept here for as long as the server is at
  /// work, though never longer than `at_most`, and then the ask is closed.
  /// False if the server was still at work when it was let go.
  bool Answered(std::chrono::milliseconds at_most = std::chrono::milliseconds(1000)) {
    std::unique_lock<std::mutex> lock(lock_);
    const bool in_step = done_.wait_for(lock, at_most, [this] { return !at_work_; });
    asked_ = false;
    return in_step;
  }

  /// The server woke up. True if there is an ask it has not served: it is at
  /// work on it from now until Done(). False if there is nothing for it to
  /// do, however it was woken.
  bool TakeUp() {
    std::lock_guard<std::mutex> lock(lock_);
    if (!asked_ || served_) {
      return false;
    }
    served_ = true;
    at_work_ = true;
    return true;
  }

  /// The server has finished what it was at work on. Call it before the asker
  /// is told so (the asker then never has to stay), and again whenever the
  /// server is back at its wait.
  void Done() {
    {
      std::lock_guard<std::mutex> lock(lock_);
      at_work_ = false;
    }
    done_.notify_all();
  }

 private:
  std::mutex lock_;
  std::condition_variable done_;
  bool asked_ = false;    // an ask is open: the asker has not gone on yet
  bool served_ = false;   // the server has been let through for it
  bool at_work_ = false;  // and has not come back to its wait since
};

}  // namespace rex::thread
