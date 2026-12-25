// ge - ReXGlue Recompiled Project
//
// The game's wait for the picture: resting between polls instead of running a
// processor core flat out. The rules are in ge_gpu_wait_rules.h; this is the
// part that reads the settings and sleeps.
#pragma once

#include <cstdint>

namespace ge::gpuwait {

// Once at start-up. On Windows asks for the 1 ms timer: without it every short
// sleep in the picture's pacing lasts up to 15.6 ms.
void Start();

// Whether waits rest right now, with `frames_drawn` frames on the screen so far.
bool Calm(uint32_t frames_drawn);

// One rest: a fraction of a millisecond asleep. Any thread.
void RestOnce();

}  // namespace ge::gpuwait
