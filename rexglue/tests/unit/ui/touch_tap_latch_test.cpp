/**
 * @file        touch_tap_latch_test.cpp
 * @brief       Unit tests for keeping a quick touch pressed until a frame has seen it
 *
 * @license     BSD 3-Clause License
 */

#include <catch2/catch_test_macros.hpp>

#include <rex/ui/touch_tap_latch.h>

using rex::ui::TouchTapLatch;

TEST_CASE("tap latch: a touch held across a frame is released at once", "[touch_tap_latch]") {
  TouchTapLatch latch;
  latch.Down();
  CHECK_FALSE(latch.FrameDrawn());  // drawn with it down: nothing to release yet
  CHECK(latch.Up());                // seen, so let go now
  CHECK_FALSE(latch.FrameDrawn());
}

TEST_CASE("tap latch: a touch that comes up before any frame stays down for one",
          "[touch_tap_latch]") {
  TouchTapLatch latch;
  latch.Down();
  CHECK_FALSE(latch.Up());    // no frame has drawn with it down: keep it pressed
  CHECK(latch.FrameDrawn());  // one frame has now seen it: let go
  CHECK_FALSE(latch.FrameDrawn());
}

TEST_CASE("tap latch: with no touch down there is nothing to hold", "[touch_tap_latch]") {
  TouchTapLatch latch;
  CHECK_FALSE(latch.FrameDrawn());
  CHECK(latch.Up());  // a stray release is passed straight through
  CHECK_FALSE(latch.FrameDrawn());
}

TEST_CASE("tap latch: a second touch before the frame starts again", "[touch_tap_latch]") {
  TouchTapLatch latch;
  latch.Down();
  CHECK_FALSE(latch.Up());
  latch.Down();                     // down again before a frame was drawn
  CHECK_FALSE(latch.FrameDrawn());  // still down: the held release is forgotten
  CHECK(latch.Up());
}

TEST_CASE("tap latch: clearing input forgets a held release", "[touch_tap_latch]") {
  TouchTapLatch latch;
  latch.Down();
  CHECK_FALSE(latch.Up());
  latch.Reset();
  CHECK_FALSE(latch.FrameDrawn());
}
