/**
 * @file        include/rex/thread/sleeping_wait.h
 * @brief       How the timer queue's thread waits for the next timer to be
 *              handed in: asleep.
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 */

#pragma once

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <mutex>

namespace rex::thread {

// A wait strategy for the disruptor queue that takes in new timers. The
// waiting thread sleeps until something is handed in or its time is up, and
// uses no processor meanwhile.
//
// It takes the place of the queue library's spinning wait, which never slept
// for longer than a millisecond: with no timer due for a long while, or none
// at all, the timer thread still woke about a thousand times a second.
//
// The counters it watches only go up, and a difference between two of them is
// read as a signed number, as the queue library does.
class SleepingWait {
 public:
  using sequence_t = uint64_t;

  // Sleeps until every watched counter has reached `sequence`. Returns the one
  // furthest behind, which by then is at or past `sequence`.
  sequence_t wait_until_published(sequence_t sequence, size_t count,
                                  const std::atomic<sequence_t>* const sequences[]) {
    sequence_t behind = 0;
    std::unique_lock<std::mutex> lock(mutex_);
    cv_.wait(lock, [&] { return Reached(sequence, count, sequences, &behind); });
    return behind;
  }

  // The same, giving up after `timeout`. An answer that is still before
  // `sequence` says the time ran out.
  template <typename Rep, typename Period>
  sequence_t wait_until_published(sequence_t sequence, size_t count,
                                  const std::atomic<sequence_t>* const sequences[],
                                  const std::chrono::duration<Rep, Period>& timeout) {
    sequence_t behind = 0;
    std::unique_lock<std::mutex> lock(mutex_);
    cv_.wait_for(lock, timeout, [&] { return Reached(sequence, count, sequences, &behind); });
    return behind;
  }

  // The same, giving up at `timeout_time`. The latest time there is means no
  // time limit: it is not handed to the system's timed wait, which need not
  // cope with it.
  template <typename Clock, typename Duration>
  sequence_t wait_until_published(sequence_t sequence, size_t count,
                                  const std::atomic<sequence_t>* const sequences[],
                                  const std::chrono::time_point<Clock, Duration>& timeout_time) {
    if (timeout_time == std::chrono::time_point<Clock, Duration>::max()) {
      return wait_until_published(sequence, count, sequences);
    }
    sequence_t behind = 0;
    std::unique_lock<std::mutex> lock(mutex_);
    cv_.wait_until(lock, timeout_time,
                   [&] { return Reached(sequence, count, sequences, &behind); });
    return behind;
  }

  // Called after a watched counter has gone up. It takes the lock so that a
  // waiter between its look at the counters and its sleep is not missed.
  void signal_all_when_blocking() {
    std::lock_guard<std::mutex> lock(mutex_);
    cv_.notify_all();
  }

 private:
  // Whether all `count` counters have reached `sequence`; `behind` is given
  // the one furthest behind, or the first one found short of it.
  static bool Reached(sequence_t sequence, size_t count,
                      const std::atomic<sequence_t>* const sequences[], sequence_t* behind) {
    int64_t least = static_cast<int64_t>(sequences[0]->load(std::memory_order_acquire) - sequence);
    for (size_t i = 1; i < count && least >= 0; ++i) {
      const int64_t ahead =
          static_cast<int64_t>(sequences[i]->load(std::memory_order_acquire) - sequence);
      if (ahead < least) {
        least = ahead;
      }
    }
    *behind = sequence + static_cast<sequence_t>(least);
    return least >= 0;
  }

  std::mutex mutex_;
  std::condition_variable cv_;
};

}  // namespace rex::thread
