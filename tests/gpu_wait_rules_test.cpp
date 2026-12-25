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

}  // namespace

TEST_CASE("gpu wait: a wait is stuck after 80 ms with the picture never finished", "[gpuwait]") {
  Clock c;
  const uint32_t wait = 1000;
  CHECK_FALSE(Poll(c, wait, 1000, false).stalled);
  CHECK_FALSE(Poll(c, wait, 1000 + kStallTicks, false).stalled);

  const Seen first = Poll(c, wait, 1000 + kStallTicks + 1, false);
  CHECK(first.stalled);
  CHECK(first.first_time);

  const Seen again = Poll(c, wait, 1000 + kStallTicks + 500, false);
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
  CHECK(Poll(c, 1, 1, false).stalled == false);
  CHECK(Poll(c, 1, 2 + kStallTicks, false).first_time);
  CHECK_FALSE(Poll(c, 1, 3 + kStallTicks, false).first_time);
  CHECK_FALSE(Poll(c, 1, 4 + kStallTicks, true).stalled);

  const uint32_t later = 10 + kStallTicks;
  CHECK_FALSE(Poll(c, 1, later, false).stalled);
  CHECK(Poll(c, 1, later + kStallTicks + 1, false).first_time);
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
  const Seen fresh = Poll(c, next, next, false);
  CHECK_FALSE(fresh.stalled);
  CHECK(Poll(c, next, next + kStallTicks + 1, false).first_time);
}

TEST_CASE("gpu wait: the clock running past its top does not upset the count", "[gpuwait]") {
  Clock c;
  const uint32_t wait = 0xFFFFF000u;
  CHECK_FALSE(Poll(c, wait, wait, false).stalled);
  CHECK_FALSE(Poll(c, wait, wait + 2 * kMs, false).stalled);   // wrapped past zero
  CHECK(wait + 2 * kMs < wait);
  CHECK(Poll(c, wait, wait + kStallTicks + 1, false).stalled);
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
