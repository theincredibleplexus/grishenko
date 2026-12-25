// ge - ReXGlue Recompiled Project
//
// A frame limit saved by an older build, whose menu had a row for it.
//
// The game counts screen refreshes as time. With V Sync off the engine times
// those refreshes by the frame limit, so a limit of 30 shows 30 frames a second
// of a game running at half speed (measured: the game's own clock stayed at
// 16,667 us a frame); above 60 the engine holds it at 60. The row is gone from
// the menu for that reason, and a limit below 60 left in a settings file would
// be slow motion with nothing on screen to put it right.

#pragma once

namespace ge {

// The limit to run with, given the one that was saved. 0 is no limit.
inline int SafeFrameLimit(int saved) {
  return saved >= 1 && saved < 60 ? 60 : saved;
}

}  // namespace ge
