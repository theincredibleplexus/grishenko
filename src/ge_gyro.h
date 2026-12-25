// ge - ReXGlue Recompiled Project
//
// Gyro aiming: the device's gyroscope turning the view, as the player has set
// it (ge_gyro_rules.h has the rules). The gyroscope is read on Android only;
// everywhere else there is none and all of this does nothing.

#pragma once

#include "ge_gyro_rules.h"

namespace ge::gyro {

// Once, at startup.
void Start();

// True if this device has a gyroscope the game can read. False until Start
// has looked.
bool Available();

// True if the player has gyro aiming on, in either of its two ways. For the
// game's thread, which asks every frame; the thread that reads the sensor
// goes by what this last answered.
bool Wanted();

// The game's thread, once a frame: how far the device has turned since the
// last call, in real degrees. Always take it, also when it will not be used,
// so that nothing piles up for later.
Turn Take();

// The game's thread, each frame the view was moved by it: for the log, a line
// a second for the first few seconds, saying what was asked and what the
// game's own numbers were before and after.
void Note(const Turn& turned, const Move& move, bool aiming, float heading_before,
          float heading_after, float pitch_before, float pitch_after);

// Whether gyro aiming counts right now, as it is set. aiming: the game's own
// aim button is held. The game's thread.
bool CountsNow(bool aiming);

// That turn as it should move the view: nothing unless gyro aiming counts
// right now, else scaled by the speed setting and swapped over as set.
Turn AsSet(Turn turned, bool aiming);

// For the log: the game's look-ahead setting was just set aside (on false) or
// put back (on true).
void NoteLookAhead(bool on);

// Around a checkpoint (ge_checkpoint.cpp), the game's thread, with the base of
// the game's memory. Before that memory is copied, the player's own look-ahead
// goes back into it; after a copy was put back, nothing is set aside any more.
void SettleBeforeCheckpoint(uint8_t* base);
void SettleAfterCheckpoint();

namespace detail {
// What the sensor's thread has added up since last asked; nothing where there
// is no sensor to read.
Turn FromSensor();
// What Wanted answered the last time the game's thread asked. Any thread.
bool WantedWhenLastAsked();
}  // namespace detail

}  // namespace ge::gyro
