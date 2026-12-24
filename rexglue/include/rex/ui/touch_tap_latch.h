/**
 * @file        touch_tap_latch.h
 * @brief       Keeps a quick touch pressed until one frame has seen it
 *
 * @license     BSD 3-Clause License
 */

#pragma once

namespace rex::ui {

// The overlay reads the pointer once per drawn frame. A touch can go down and
// come up again between two frames (a quick tap, or a slow frame), and such a
// tap would then never be seen at all. This keeps it pressed until one frame
// has been drawn with it down, and only then lets it go.
//
// No engine includes: unit-tested in tests/unit/ui/touch_tap_latch_test.cpp.
class TouchTapLatch {
 public:
  // A touch went down.
  void Down() {
    down_ = true;
    seen_ = false;
    release_held_ = false;
  }

  // The touch came up or was cancelled. True: release it now. False: no frame
  // has been drawn with it down yet, so it must stay pressed; FrameDrawn()
  // says when to let go.
  bool Up() {
    if (!down_) {
      return true;
    }
    if (seen_) {
      down_ = false;
      return true;
    }
    release_held_ = true;
    return false;
  }

  // A frame has just been drawn. True: the release that Up() held back is due.
  bool FrameDrawn() {
    if (!down_) {
      return false;
    }
    seen_ = true;
    if (release_held_) {
      release_held_ = false;
      down_ = false;
      return true;
    }
    return false;
  }

  // Input was cleared: forget everything.
  void Reset() {
    down_ = false;
    seen_ = false;
    release_held_ = false;
  }

 private:
  bool down_ = false;          // a touch is down, or its release is being held
  bool seen_ = false;          // a frame has been drawn since it went down
  bool release_held_ = false;  // it came up before any frame saw it
};

}  // namespace rex::ui
