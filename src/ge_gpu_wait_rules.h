// How the game's wait for the picture is timed. No engine types, so the rules
// can be tested on their own (tests/gpu_wait_rules_test.cpp).
//
// The game waits for the graphics work of a frame by asking, over and over,
// "is it done?" (guest sub_82198C28, hooked as ge_dbg_now). Two things are
// decided here for each of those polls:
//
//   * whether the wait is stuck: 80 ms with the picture never seen finished.
//     A stuck wait is told to stop waiting, and the game never takes that
//     back, so it must only ever be said of one real wait. Each wait is
//     therefore timed on its own. The game stamps every wait with its start
//     time (sub_82198A90 stores it at +20 of the wait's own record), which
//     tells one wait from the next.
//
//   * how the thread passes the time between polls. Left alone it asks a
//     quarter of a million times a frame and keeps a processor core fully
//     busy. Resting sleeps a fraction of a millisecond before each look
//     instead.
#pragma once

#include <cstdint>

namespace ge::gpuwait {

// The guest timebase the polls are timed with: 49.875 MHz.
inline constexpr uint32_t kTicksPerMs = 49875u;

// A wait with the picture unfinished for longer than this is stuck (~80 ms,
// far above any real frame). The limit while the game is starting up.
inline constexpr uint32_t kStallTicks = 4000000u;

// The limit once the game is running: two seconds. Giving up on a wait makes
// the game skip its waits by a bit it never clears, and the picture then stays
// frozen for good, so giving up is only worth it when the picture is not
// coming back. Anything shorter is waited out and costs a hitch.
inline constexpr uint32_t kLiveStallTicks = kTicksPerMs * 2000u;

// Two polls of one wait further apart than this (20 ms) mean the polling
// thread itself stood still in between: the program was held as a whole (the
// computer slept, a debugger stopped it, Android froze the app). That time
// says nothing about the picture, so the count toward a stall starts again.
// Far longer than any rest between polls, far shorter than a stall.
inline constexpr uint32_t kGapTicks = kTicksPerMs * 20u;

// A wait younger than this is left as it was, so short waits stay quick
// (~0.3 ms).
inline constexpr uint32_t kGraceTicks = 15000u;

// Resting starts once this many frames have been drawn: start-up, with its own
// delicate timing, runs exactly as before.
inline constexpr uint32_t kLiveFrames = 120u;

// A sleep that comes back this much later than asked is late (1.5 ms), and
// this many late ones in a row mean sleeps cannot be trusted on this device.
inline constexpr uint32_t kLateTicks = kTicksPerMs * 3u / 2u;
inline constexpr uint32_t kLateInARow = 50u;

// Bounds for the length of one rest, in microseconds.
inline constexpr uint32_t kShortestRestUs = 50u;
inline constexpr uint32_t kLongestRestUs = 2000u;

// One thread's view of the wait it is polling.
struct Clock {
  bool known = false;        // a wait is being followed
  uint32_t wait = 0;         // its stamp
  uint32_t first = 0;        // when it was first polled
  uint32_t last = 0;         // when it was last polled
  bool unfinished = false;   // the picture has not been seen finished since `since`
  uint32_t since = 0;
  bool told = false;         // this stall has been reported
};

struct Seen {
  bool stalled = false;      // the wait is stuck
  bool first_time = false;   // ...and this is the poll that found it so
  uint32_t finished_ticks = 0;   // a new wait began: how long the one before lasted
};

// How long a wait may go unfinished before it counts as stuck, with this many
// frames drawn so far.
inline uint32_t StallLimit(uint32_t frames_drawn) {
  return frames_drawn >= kLiveFrames ? kLiveStallTicks : kStallTicks;
}

// One poll of the wait stamped `wait`, at time `now`, with the picture's work
// finished (`drawn`) or not. `limit` is what StallLimit gives.
inline Seen Poll(Clock& c, uint32_t wait, uint32_t now, bool drawn,
                 uint32_t limit = kStallTicks) {
  Seen seen;
  if (!c.known || c.wait != wait) {
    if (c.known) seen.finished_ticks = c.last - c.first;
    c.known = true;
    c.wait = wait;
    c.first = now;
    c.unfinished = false;
    c.told = false;
  }
  const bool stood_still = static_cast<uint32_t>(now - c.last) > kGapTicks;
  c.last = now;

  if (drawn) {
    c.unfinished = false;
    c.told = false;
    return seen;
  }
  if (!c.unfinished || stood_still) {
    // First look at an unfinished picture, or the first after this thread
    // stood still: the count starts here.
    c.unfinished = true;
    c.since = now;
    c.told = false;
    return seen;
  }
  if (static_cast<uint32_t>(now - c.since) > limit) {
    seen.stalled = true;
    seen.first_time = !c.told;
    c.told = true;
  }
  return seen;
}

// Whether a poll of a wait that began `age_ticks` ago sleeps before it looks.
//
// Before, not after: the game's loop is "is the wait over? if not, poll, and
// ask again", so whatever a poll does last is followed at once by the game's
// own check. A poll that looked and then slept let the wait end during the
// sleep without the hook ever having seen the picture finished, and the
// frame went uncounted (for seconds on end after a pause, when the waits are
// short). Sleeping first means every return to the game follows a fresh look.
inline bool RestFirst(bool calm, uint32_t age_ticks) {
  return calm && age_ticks >= kGraceTicks;
}

// Whether a poll steps aside for other threads once it has looked. What the
// game always did when it did not sleep: yield while the picture is
// unfinished, ask again at once when it is finished.
inline bool YieldAfter(bool rested, bool drawn) {
  return !rested && !drawn;
}

// Whether waits rest right now.
inline bool CalmNow(bool wanted, uint32_t frames_drawn, bool sleeps_trusted) {
  return wanted && sleeps_trusted && frames_drawn >= kLiveFrames;
}

// Whether this device's short sleeps come back on time.
struct Trust {
  uint32_t late = 0;
  bool trusted = true;
};

// Notes one sleep: asked for `asked_ticks`, back after `took_ticks`. True the
// one time trust is lost.
inline bool NoteSleep(Trust& t, uint32_t asked_ticks, uint32_t took_ticks) {
  if (!t.trusted) return false;
  if (took_ticks > asked_ticks + kLateTicks) {
    if (++t.late >= kLateInARow) {
      t.trusted = false;
      return true;
    }
  } else {
    t.late = 0;
  }
  return false;
}

// The length of one rest for a setting in microseconds.
inline uint32_t RestMicros(int32_t setting) {
  if (setting < static_cast<int32_t>(kShortestRestUs)) return kShortestRestUs;
  if (setting > static_cast<int32_t>(kLongestRestUs)) return kLongestRestUs;
  return static_cast<uint32_t>(setting);
}

}  // namespace ge::gpuwait
