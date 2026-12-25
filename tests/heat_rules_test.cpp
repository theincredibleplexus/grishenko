// When the game gives up the larger resolution because the device runs hot.

#include <catch2/catch_test_macros.hpp>

#include "ge_heat_rules.h"

using namespace ge::heat;

namespace {

// Feeds the same reading every `step` seconds for `seconds` seconds, the
// larger resolution running and saved. Returns how many times the rule fired.
int Feed(Watch& w, int status, uint32_t seconds, uint32_t step = 5, bool wanted = true) {
  int fired = 0;
  for (uint32_t at = 0; at < seconds; at += step) {
    fired += Step(w, status, wanted, 2, 2, step) ? 1 : 0;
  }
  return fired;
}

}  // namespace

TEST_CASE("heat: a minute of a hot device at the larger resolution steps down, once", "[heat]") {
  Watch w;
  CHECK(Feed(w, kModerate, kHotSeconds - 5) == 0);   // not yet a minute
  CHECK(Step(w, kModerate, true, 2, 2, 5));          // the reading that makes it one
  CHECK(Feed(w, kSevere, 600) == 0);                 // never again this session
}

TEST_CASE("heat: a cooler reading in between starts the minute again", "[heat]") {
  Watch w;
  CHECK(Feed(w, kModerate, kHotSeconds - 5) == 0);
  CHECK_FALSE(Step(w, kLight, true, 2, 2, 5));
  CHECK(Feed(w, kModerate, kHotSeconds - 5) == 0);
  CHECK(Step(w, kModerate, true, 2, 2, 5));
}

TEST_CASE("heat: warm is not hot, and hotter than hot is", "[heat]") {
  for (int status : {kNone, kLight}) {
    Watch w;
    INFO(status);
    CHECK(Feed(w, status, 3600) == 0);
  }
  for (int status : {kModerate, kSevere, 4, 5, 6}) {
    Watch w;
    INFO(status);
    CHECK(Feed(w, status, kHotSeconds) == 1);
  }
}

TEST_CASE("heat: a device that cannot say how hot it is never steps down", "[heat]") {
  Watch w;
  CHECK(Feed(w, kUnknown, 3600) == 0);
}

TEST_CASE("heat: with the switch off nothing happens, and the minute does not build up",
          "[heat]") {
  Watch w;
  CHECK(Feed(w, kSevere, 3600, 5, false) == 0);
  // Switched on now: a whole new minute is needed.
  CHECK(Feed(w, kSevere, kHotSeconds - 5) == 0);
  CHECK(Step(w, kSevere, true, 2, 2, 5));
}

TEST_CASE("heat: at the smaller resolution there is nothing to give up", "[heat]") {
  Watch w;
  for (uint32_t at = 0; at < 3600; at += 5) {
    CHECK_FALSE(Step(w, kSevere, true, 1, 1, 5));
  }
}

TEST_CASE("heat: a player who has already gone back is left alone", "[heat]") {
  // Running the larger one still, but the settings already say the smaller
  // for the next start.
  Watch w;
  for (uint32_t at = 0; at < 3600; at += 5) {
    CHECK_FALSE(Step(w, kSevere, true, 2, 1, 5));
  }
}

TEST_CASE("heat: a larger one chosen mid-session is not undone before it has run", "[heat]") {
  // Running the smaller, the larger saved for next time: the heat now says
  // nothing about the larger.
  Watch w;
  for (uint32_t at = 0; at < 3600; at += 5) {
    CHECK_FALSE(Step(w, kSevere, true, 1, 2, 5));
  }
}

TEST_CASE("heat: the minute is counted in time, however often the reading comes", "[heat]") {
  Watch a;
  CHECK(Feed(a, kModerate, kHotSeconds, 1) == 1);
  Watch b;
  CHECK(Feed(b, kModerate, kHotSeconds, 20) == 1);
  Watch c;
  CHECK(Feed(c, kModerate, kHotSeconds - 20, 20) == 0);
}
