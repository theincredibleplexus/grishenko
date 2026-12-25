// How long a line put up over the game stays, and how it comes and goes.

#include <catch2/catch_test_macros.hpp>

#include "ge_notice_rules.h"

using namespace ge::notice;

TEST_CASE("notice: it comes up quickly, stays long enough to read, and goes", "[notice]") {
  const uint32_t since = 5000;
  CHECK(Strength(since, since) == 0.0f);
  CHECK(Strength(since + kFadeMs / 2, since) > 0.0f);
  CHECK(Strength(since + kFadeMs / 2, since) < 1.0f);
  CHECK(Strength(since + kFadeMs, since) == 1.0f);
  CHECK(Strength(since + kShowMs / 2, since) == 1.0f);
  CHECK(Strength(since + kShowMs - kFadeMs, since) == 1.0f);
  CHECK(Strength(since + kShowMs - kFadeMs / 2, since) > 0.0f);
  CHECK(Strength(since + kShowMs - kFadeMs / 2, since) < 1.0f);
  CHECK(Strength(since + kShowMs, since) == 0.0f);
  CHECK(Strength(since + kShowMs + 60000, since) == 0.0f);
}

TEST_CASE("notice: two lines of text can be read in the time it stays", "[notice]") {
  CHECK(kShowMs >= 6000);
  CHECK(kFadeMs * 4 < kShowMs);
}

TEST_CASE("notice: the clock wrapping round neither drops a new one nor brings an old one back",
          "[notice]") {
  const uint32_t since = 0xFFFFFF00u;
  CHECK(Strength(since + 1000, since) == 1.0f);   // the clock has wrapped; it is still up
  CHECK(Strength(since + kShowMs, since) == 0.0f);
}
