/**
 * @file        include/rex/graphics/command_idle.h
 * @brief       How long the graphics command thread waits when it has run out
 *              of commands.
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 */

#pragma once

#include <chrono>
#include <cstdint>

namespace rex::graphics {

// The command thread has run out of commands and looks again, turn after
// turn, until some arrive. This is how long it waits for its wake-up on turn
// `idle_turns` of that, counted from zero.
//
//  - The first 501 turns it only yields: between two frames more commands are
//    a moment away and a wait costs more than it saves.
//  - Then five milliseconds at a time, for about a second.
//  - After that a tenth of a second at a time. A game that is paused sends
//    nothing for minutes on end, and two hundred looks a second for all that
//    time is processor use Android counts against an app in the background.
//
// New commands and work handed over with CallInThread both set the wake-up,
// so the length of the wait is not a delay for either.
inline std::chrono::milliseconds CommandIdleWait(uint32_t idle_turns) {
  constexpr uint32_t kYieldTurns = 500;
  constexpr uint32_t kShortWaitTurns = 200;
  if (idle_turns <= kYieldTurns) {
    return std::chrono::milliseconds(0);
  }
  if (idle_turns <= kYieldTurns + kShortWaitTurns) {
    return std::chrono::milliseconds(5);
  }
  return std::chrono::milliseconds(100);
}

}  // namespace rex::graphics
