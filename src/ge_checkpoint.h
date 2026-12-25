// ge - ReXGlue Recompiled Project
//
// A checkpoint in the middle of a mission: SAVE CHECKPOINT keeps the game as
// it stands, LOAD CHECKPOINT goes back to it. The rules (when, how long it is
// kept, what the player is told) are in ge_checkpoint_rules.h.
//
// What it is. A copy, held in memory, of everything the game itself owns: all
// of its memory, the registers of each of its threads, its clock and the
// graphics chip's registers. Loading puts all of that back.
//
// What it is not. Nothing of the host's own is copied: which events are
// signalled, which files are open, what the sound and graphics back ends have
// queued. So a checkpoint is good only for the sitting it was taken in, it is
// never written to a file, and it is only loaded when every one of the game's
// threads stands exactly where it stood when the checkpoint was taken (which
// they do, between frames, in the mission and on the screens that follow it).
// When they do not, the load is refused and the player is told to try again.
//
// How the game is brought to a stop for the copy: its main thread does the
// copying, at the one place it passes once per frame. Sound and drawing are
// parked by their own pause; every other thread of the game is either blocked
// in a wait or kept at the SDK's wait gate when it comes out of one; and the
// lock that guest interrupts run under is held, so none runs.

#pragma once

#include <cstdint>

#include "ge_checkpoint_rules.h"

struct PPCContext;

namespace ge::checkpoint {

// The menu's two rows. Any thread. If the answer is kOk the game's main thread
// does it at its next frame point and a notice says how it went; anything else
// is the reason it cannot be done now, which a notice has already said.
Verdict AskSave();
Verdict AskLoad();

// The game's main thread, once per presented frame, with its registers and the
// base of the game's memory. held: called from inside the pause, over and over
// while the game stands still; a save is done there and then, a load waits for
// the pause to end. online: a network session is live.
void AtFramePoint(PPCContext* ctx, uint8_t* base, bool online, bool held);

}  // namespace ge::checkpoint
