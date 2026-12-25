/**
 * @file        rex/chrono/tick_hold.h
 * @brief       Stops the guest's tick count for a while, then lets it carry on
 *              from the tick it stopped at.
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 */

#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>
#include <thread>

namespace rex::chrono {

/**
 * The time a paused game must not see.
 *
 * A game measures a frame as "the tick count now minus the tick count last
 * frame". Stop its main thread for ten seconds and the next frame is ten
 * seconds long: everything lurches. This keeps the tick count the guest reads
 * standing still for as long as it is held, and afterwards hides the held time
 * for good, so the first frame after a pause is an ordinary frame.
 *
 * Reading is lock-free. The guest reads its tick count in tight loops on many
 * threads, and a lock here once froze the whole game (see clock.cpp), so the
 * read path only loads a few atomics; holding and releasing are rare and take
 * a mutex between themselves.
 */
class TickHold {
 public:
  /// The tick the guest sees. raw_now() returns the clock that keeps running;
  /// it is called here, and again if a hold or release happened meanwhile, so
  /// that the reading and the state it is judged against belong together.
  template <typename RawNow>
  uint64_t Read(RawNow&& raw_now) const {
    for (;;) {
      const uint32_t before = seq_.load(std::memory_order_acquire);
      if (before & 1u) {
        // A hold or release is half written. It is two or three stores long.
        std::this_thread::yield();
        continue;
      }
      const bool held = held_.load(std::memory_order_relaxed);
      const uint64_t held_at = held_at_.load(std::memory_order_relaxed);
      const uint64_t hidden = hidden_.load(std::memory_order_relaxed);
      uint64_t raw = raw_now();
      if (seq_.load(std::memory_order_acquire) != before) {
        continue;
      }
      if (held && raw > held_at) {
        raw = held_at;
      }
      return raw >= hidden ? raw - hidden : 0;
    }
  }

  /// Stops the guest's clock where it is. Nothing if already held.
  ///
  /// raw_now() is called here, after readers have been told a change is under
  /// way: a reading taken before that is then never later than the tick the
  /// clock stops at, so no reader sees the clock step back.
  template <typename RawNow>
  void Hold(RawNow&& raw_now) {
    std::lock_guard<std::mutex> lock(write_mutex_);
    if (held_.load(std::memory_order_relaxed)) {
      return;
    }
    seq_.fetch_add(1, std::memory_order_acq_rel);
    held_at_.store(raw_now(), std::memory_order_relaxed);
    held_.store(true, std::memory_order_relaxed);
    seq_.fetch_add(1, std::memory_order_acq_rel);
  }

  /// Lets the guest's clock run again from where it stopped. Nothing if not
  /// held. raw_now() is called here for the same reason as in Hold().
  template <typename RawNow>
  void Release(RawNow&& raw_now) {
    std::lock_guard<std::mutex> lock(write_mutex_);
    if (!held_.load(std::memory_order_relaxed)) {
      return;
    }
    seq_.fetch_add(1, std::memory_order_acq_rel);
    const uint64_t raw = raw_now();
    const uint64_t held_at = held_at_.load(std::memory_order_relaxed);
    const uint64_t more = raw > held_at ? raw - held_at : 0;
    hidden_.store(hidden_.load(std::memory_order_relaxed) + more, std::memory_order_relaxed);
    held_.store(false, std::memory_order_relaxed);
    seq_.fetch_add(1, std::memory_order_acq_rel);
  }

  /// Puts the guest's clock back to an earlier tick, held or not, as when
  /// the guest itself is put back to an earlier moment: it then reads
  /// guest_tick and runs on (or stays held) from there. Nothing if the clock
  /// has not reached guest_tick yet; the clock is never moved forward.
  template <typename RawNow>
  void RewindTo(uint64_t guest_tick, RawNow&& raw_now) {
    std::lock_guard<std::mutex> lock(write_mutex_);
    seq_.fetch_add(1, std::memory_order_acq_rel);
    // While held the guest sees the tick the clock stopped at.
    const uint64_t raw = held_.load(std::memory_order_relaxed)
                             ? held_at_.load(std::memory_order_relaxed)
                             : raw_now();
    const uint64_t hidden = hidden_.load(std::memory_order_relaxed);
    const uint64_t seen = raw >= hidden ? raw - hidden : 0;
    if (guest_tick < seen) {
      hidden_.store(raw - guest_tick, std::memory_order_relaxed);
    }
    seq_.fetch_add(1, std::memory_order_acq_rel);
  }

  bool held() const { return held_.load(std::memory_order_acquire); }

  /// Raw ticks hidden from the guest by the holds that have ended.
  uint64_t hidden() const { return hidden_.load(std::memory_order_acquire); }

 private:
  // Odd while a hold or release is being written; a reader that saw it change
  // reads again.
  mutable std::atomic<uint32_t> seq_{0};
  std::atomic<bool> held_{false};
  std::atomic<uint64_t> held_at_{0};
  std::atomic<uint64_t> hidden_{0};
  std::mutex write_mutex_;
};

}  // namespace rex::chrono
