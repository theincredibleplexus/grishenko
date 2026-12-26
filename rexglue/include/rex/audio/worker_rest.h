/**
 * @file        rex/audio/worker_rest.h
 * @brief       The rest the audio worker takes after a turn in which it had
 *              nothing to pump.
 *
 * The worker waits for a frame to be asked for (or to be told to pause or
 * stop) for half a second at a time. A turn that pumped nothing used to be
 * followed, always, by a rest of up to the same length in which it listened
 * only for a newly registered output. With no frames asked for longer than
 * half a second (an output held for a paused game) it therefore spent every
 * other half second deaf to them, and the first frame asked for after the
 * output was released was taken up as much as half a second late: the sound
 * already queued, some 40 ms of it, ran out and up to a third of a second of
 * silence followed whenever a pause ended in the wrong half.
 *
 * A wait that timed out has been rest enough. Only a wait cut short by
 * something else is followed by the rest.
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 */

#pragma once

#include <chrono>

#include <rex/thread.h>

namespace rex::audio {

/// The rest after a turn that pumped nothing. `waited` is how the wait of that
/// turn ended, `registered` the event a newly registered output sets (it ends
/// the rest).
inline void RestAfterIdleTurn(rex::thread::WaitResult waited, rex::thread::Event* registered,
                              std::chrono::milliseconds at_most) {
  if (waited == rex::thread::WaitResult::kTimeout) {
    return;
  }
  rex::thread::Wait(registered, false, at_most);
}

}  // namespace rex::audio
