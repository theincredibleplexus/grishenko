// How the game's wait for the picture is timed: when a wait counts as stuck,
// and when the waiting thread may rest instead of running flat out.

#include <catch2/catch_test_macros.hpp>

#include "ge_gpu_wait_rules.h"

using namespace ge::gpuwait;

namespace {

constexpr uint32_t kMs = kTicksPerMs;

// Polls one wait every `step` ticks from `from` for `length` ticks with the
// picture unfinished throughout. Returns whether any poll called it stuck.
bool PollUnfinished(Clock& c, uint32_t wait, uint32_t from, uint32_t length, uint32_t step) {
  bool stuck = false;
  for (uint32_t at = 0; at <= length; at += step) {
    stuck = Poll(c, wait, from + at, false).stalled || stuck;
  }
  return stuck;
}

// The same, polling every millisecond, and returning what the last poll said.
Seen PollSteadily(Clock& c, uint32_t wait, uint32_t from, uint32_t length) {
  Seen last;
  for (uint32_t at = 0; at <= length; at += kMs) {
    last = Poll(c, wait, from + at, false);
  }
  return last;
}

}  // namespace

TEST_CASE("gpu wait: a wait is stuck after 80 ms of polling with the picture never finished",
          "[gpuwait]") {
  Clock c;
  const uint32_t wait = 1000;
  CHECK_FALSE(PollUnfinished(c, wait, 1000, 80 * kMs, kMs));

  const Seen first = Poll(c, wait, 1000 + 81 * kMs, false);
  CHECK(first.stalled);
  CHECK(first.first_time);

  const Seen again = Poll(c, wait, 1000 + 82 * kMs, false);
  CHECK(again.stalled);
  CHECK_FALSE(again.first_time);
}

TEST_CASE("gpu wait: seeing the picture finished starts the count again", "[gpuwait]") {
  Clock c;
  const uint32_t wait = 5000;
  CHECK_FALSE(PollUnfinished(c, wait, 5000, 70 * kMs, kMs));
  CHECK_FALSE(Poll(c, wait, 5000 + 71 * kMs, true).stalled);
  // Another 70 ms unfinished: 141 ms into the wait, but only 70 since it was
  // last seen finished.
  CHECK_FALSE(PollUnfinished(c, wait, 5000 + 72 * kMs, 70 * kMs, kMs));

  const Seen late = Poll(c, wait, 5000 + 72 * kMs + kStallTicks + 1, false);
  CHECK(late.stalled);
  CHECK(late.first_time);
}

TEST_CASE("gpu wait: a stall is counted once, and a later one is counted too", "[gpuwait]") {
  Clock c;
  CHECK(PollSteadily(c, 1, 1, 81 * kMs).first_time);
  CHECK_FALSE(Poll(c, 1, 1 + 82 * kMs, false).first_time);
  CHECK_FALSE(Poll(c, 1, 1 + 83 * kMs, true).stalled);

  const uint32_t later = 1 + 84 * kMs;
  CHECK_FALSE(PollUnfinished(c, 1, later, 80 * kMs, kMs));
  CHECK(Poll(c, 1, later + 81 * kMs, false).first_time);
}

// The cause of the frozen picture when the wait slept: a wait that ended
// without a poll seeing the picture finished left the count running, the next
// frames' waits added to it, and at 80 ms the game was told to stop waiting
// for the picture, which it never takes back.
TEST_CASE("gpu wait: every wait is timed on its own", "[gpuwait]") {
  Clock c;
  bool stuck = false;
  uint32_t now = 100;
  for (uint32_t frame = 0; frame < 12; ++frame) {
    const uint32_t wait = now;                       // the stamp the game gives the wait
    stuck = PollUnfinished(c, wait, now, 15 * kMs, 2 * kMs) || stuck;
    now += 17 * kMs;                                 // the wait ended unseen; next frame
  }
  CHECK_FALSE(stuck);

  // One wait that really does go on past 80 ms is still caught.
  CHECK(PollUnfinished(c, now, now, 90 * kMs, 2 * kMs));
}

TEST_CASE("gpu wait: a stuck wait does not mark the next one", "[gpuwait]") {
  Clock c;
  CHECK(PollUnfinished(c, 7, 7, 90 * kMs, kMs));
  const uint32_t next = 7 + 100 * kMs;
  CHECK_FALSE(PollUnfinished(c, next, next, 80 * kMs, kMs));
  CHECK(Poll(c, next, next + 81 * kMs, false).first_time);
}

// A program can be held still as a whole: the computer goes to sleep and wakes,
// a debugger stops it, Android freezes an app that is not in front. The clock
// runs on meanwhile. The first poll afterwards used to find "80 ms and still
// not finished", the game was told to stop waiting for the picture, and since
// it never takes that back the picture stayed frozen. Time during which this
// thread was not polling says nothing about the picture.
TEST_CASE("gpu wait: time the waiting thread itself stood still is not counted", "[gpuwait]") {
  Clock c;
  const uint32_t wait = 400;
  CHECK_FALSE(PollUnfinished(c, wait, 400, 30 * kMs, kMs));

  // Three seconds with no poll at all, then polling goes on.
  const uint32_t woke = 400 + 30 * kMs + 3000 * kMs;
  CHECK_FALSE(Poll(c, wait, woke, false).stalled);
  CHECK_FALSE(PollUnfinished(c, wait, woke + kMs, 79 * kMs, kMs));

  // A wait that then really goes on for 80 ms of polling is still caught.
  CHECK(Poll(c, wait, woke + 82 * kMs, false).first_time);
}

TEST_CASE("gpu wait: a gap is longer than any rest and far shorter than a stall", "[gpuwait]") {
  const uint32_t longest_rest = kLongestRestUs * kTicksPerMs / 1000u;
  CHECK(kGapTicks > 2 * (longest_rest + kLateTicks));
  CHECK(kGapTicks <= kStallTicks / 2);

  // Polls a little closer together than a gap still add up to a stall.
  Clock c;
  bool stuck = false;
  for (uint32_t at = 0; at <= 2 * kStallTicks; at += kGapTicks - 1) {
    stuck = Poll(c, 9, 9 + at, false).stalled || stuck;
  }
  CHECK(stuck);
}

// Once the game is running, giving up on a wait costs the picture for good (the
// game never takes "stop waiting" back), while waiting on costs nothing: the
// picture returns the moment its threads do. Measured: the command processor
// and the vblank thread held for 300 ms froze the picture permanently under the
// 80 ms rule. So a running game waits two seconds before it gives up; start-up
// keeps its 80 ms.
TEST_CASE("gpu wait: a running game is far more patient than one starting up", "[gpuwait]") {
  CHECK(StallLimit(0) == kStallTicks);
  CHECK(StallLimit(kLiveFrames - 1) == kStallTicks);
  CHECK(StallLimit(kLiveFrames) == kLiveStallTicks);
  CHECK(StallLimit(500000) == kLiveStallTicks);
  CHECK(kLiveStallTicks >= 20 * kStallTicks);
}

TEST_CASE("gpu wait: a short stall in a running game is waited out", "[gpuwait]") {
  Clock c;
  bool stuck = false;
  for (uint32_t at = 0; at <= 1000 * kMs; at += kMs) {       // a whole second unfinished
    stuck = Poll(c, 3, 3 + at, false, kLiveStallTicks).stalled || stuck;
  }
  CHECK_FALSE(stuck);

  // The picture comes back and the count is gone.
  CHECK_FALSE(Poll(c, 3, 3 + 1001 * kMs, true, kLiveStallTicks).stalled);
}

TEST_CASE("gpu wait: a running game still gives up on a wait stuck for two seconds",
          "[gpuwait]") {
  Clock c;
  Seen last;
  for (uint32_t at = 0; at <= kLiveStallTicks + 2 * kMs; at += kMs) {
    last = Poll(c, 3, 3 + at, false, kLiveStallTicks);
  }
  CHECK(last.stalled);
}

TEST_CASE("gpu wait: the clock running past its top does not upset the count", "[gpuwait]") {
  Clock c;
  const uint32_t wait = 0xFFFFF000u;
  CHECK(wait + 2 * kMs < wait);                                // wraps past zero
  CHECK_FALSE(PollUnfinished(c, wait, wait, 80 * kMs, kMs));
  CHECK(Poll(c, wait, wait + 81 * kMs, false).stalled);
}

TEST_CASE("gpu wait: the length of a wait is reported when the next begins", "[gpuwait]") {
  Clock c;
  CHECK(Poll(c, 50, 60, false).finished_ticks == 0);          // nothing came before
  CHECK(Poll(c, 50, 60 + 4 * kMs, false).finished_ticks == 0);
  CHECK(Poll(c, 50, 60 + 9 * kMs, true).finished_ticks == 0);

  const uint32_t next = 60 + 17 * kMs;
  CHECK(Poll(c, next, next + 5, false).finished_ticks == 9 * kMs);
  CHECK(Poll(c, next, next + kMs, true).finished_ticks == 0);
}

// The game's loop is: is the wait over? if not, poll, and ask again. A poll
// that looked first and slept afterwards let the wait end during the sleep
// with the hook never having seen the picture finished, so the frame was
// never counted. The sleep comes first and the look after it.
TEST_CASE("gpu wait: with resting off no poll sleeps", "[gpuwait]") {
  for (uint32_t age : {0u, kGraceTicks, 10 * kMs, 200 * kMs}) {
    CHECK_FALSE(RestFirst(false, age));
  }
}

TEST_CASE("gpu wait: a wait that has only just begun is polled without sleeping", "[gpuwait]") {
  CHECK_FALSE(RestFirst(true, 0));
  CHECK_FALSE(RestFirst(true, kGraceTicks - 1));
}

TEST_CASE("gpu wait: a longer wait sleeps before each look", "[gpuwait]") {
  CHECK(RestFirst(true, kGraceTicks));
  CHECK(RestFirst(true, 12 * kMs));
}

TEST_CASE("gpu wait: a poll that did not sleep steps aside as it always did", "[gpuwait]") {
  // Unfinished picture: let other threads run. Finished: ask again at once.
  CHECK(YieldAfter(false, false));
  CHECK_FALSE(YieldAfter(false, true));
}

TEST_CASE("gpu wait: a poll that slept goes straight back to the game", "[gpuwait]") {
  CHECK_FALSE(YieldAfter(true, false));
  CHECK_FALSE(YieldAfter(true, true));
}

TEST_CASE("gpu wait: no resting until the picture has been running a while", "[gpuwait]") {
  CHECK_FALSE(CalmNow(true, 0, true));
  CHECK_FALSE(CalmNow(true, kLiveFrames - 1, true));
  CHECK(CalmNow(true, kLiveFrames, true));
  CHECK(CalmNow(true, 100000, true));
}

TEST_CASE("gpu wait: resting follows its setting and needs sleeps that can be trusted",
          "[gpuwait]") {
  CHECK_FALSE(CalmNow(false, 100000, true));
  CHECK_FALSE(CalmNow(true, 100000, false));
}

TEST_CASE("gpu wait: sleeps that keep coming back late are no longer trusted", "[gpuwait]") {
  const uint32_t asked = kTicksPerMs / 5;            // 0.2 ms
  Trust t;
  for (uint32_t i = 0; i + 1 < kLateInARow; ++i) {
    CHECK_FALSE(NoteSleep(t, asked, asked + kLateTicks + 1));
  }
  CHECK(t.trusted);
  CHECK(NoteSleep(t, asked, asked + kLateTicks + 1));   // the one that tips it, said once
  CHECK_FALSE(t.trusted);
  CHECK_FALSE(NoteSleep(t, asked, asked + kLateTicks + 1));
  CHECK_FALSE(t.trusted);
}

TEST_CASE("gpu wait: a late sleep now and then is forgiven", "[gpuwait]") {
  const uint32_t asked = kTicksPerMs / 5;
  Trust t;
  for (uint32_t round = 0; round < 10; ++round) {
    for (uint32_t i = 0; i + 1 < kLateInARow; ++i) {
      CHECK_FALSE(NoteSleep(t, asked, asked + 3 * kTicksPerMs));
    }
    CHECK_FALSE(NoteSleep(t, asked, asked + kLateTicks));   // on time: the run starts over
  }
  CHECK(t.trusted);
}

TEST_CASE("gpu wait: the rest length stays within sensible bounds", "[gpuwait]") {
  CHECK(RestMicros(200) == 200);
  CHECK(RestMicros(0) == kShortestRestUs);
  CHECK(RestMicros(-5) == kShortestRestUs);
  CHECK(RestMicros(10) == kShortestRestUs);
  CHECK(RestMicros(999999) == kLongestRestUs);
}
