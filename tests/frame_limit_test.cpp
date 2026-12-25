// A frame limit saved by an older build, which had a row for it.

#include <catch2/catch_test_macros.hpp>

#include "ge_frame_limit.h"

using ge::SafeFrameLimit;

// The game counts screen refreshes as time: shown 30 a second it runs at half
// speed. The menu no longer offers a limit, so one saved below 60 would be
// slow motion with no row to put it right.
TEST_CASE("frame limit: one saved below 60 is not kept", "[framelimit]") {
  for (int saved : {1, 24, 30, 59}) {
    INFO(saved);
    CHECK(SafeFrameLimit(saved) == 60);
  }
}

TEST_CASE("frame limit: 60 and above are left as they are", "[framelimit]") {
  for (int saved : {60, 90, 120, 144, 300}) {
    INFO(saved);
    CHECK(SafeFrameLimit(saved) == saved);
  }
}

TEST_CASE("frame limit: no limit is left as it is", "[framelimit]") {
  CHECK(SafeFrameLimit(0) == 0);
  CHECK(SafeFrameLimit(-1) == -1);  // not this rule's business
}
