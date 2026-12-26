// ge - ReXGlue Recompiled Project
//
// Making the game stand still: while the settings menu is open, and while the
// app is not in front. The rules for when are in ge_hold_rules.h.
//
// How. The game's main thread is stopped at the one place it passes once per
// frame, just after it has handed a finished picture over, so that picture
// stays on screen and nothing is left half done. For the same stretch:
//   - the tick count the game reads stands still (the SDK's
//     Clock::HoldGuestTicks). The game times a frame as "ticks now minus ticks
//     last frame" and caps that at one second, so without this every pause
//     would end in a lurch of up to a second, and the mission clock would have
//     kept running. The vertical-blank interrupt is paced off the same count
//     and stops with it.
//   - sound output is held (AudioSystem::SetOutputHeld): silence, with what
//     was queued kept to play first afterwards.
// With the menu open in front nothing else is stopped: the game's other
// threads find nothing to do. Out of sight (the app not in front) they are
// kept at their waits as well, and this thread looks up only four times a
// second, so that a paused game left in the background costs next to nothing
// (RestsDeeply in ge_hold_rules.h has the reason).
//
// Not used: the engine's debug freeze (F1), which suspends every guest thread
// wherever it happens to be, possibly holding a lock, and hides no time.

#pragma once

#include <functional>

#include "ge_hold_rules.h"

namespace ge::hold {

// Asks for the game to stand still for this reason, or stops asking. Any
// thread. It stops at the end of the frame being drawn and starts again
// within a few milliseconds of the last reason going away.
void Ask(Reason reason, bool on);

// True while the game's main thread really is standing still. Any thread.
bool IsHeld();

// What the menu should say about it right now. Any thread.
Caption MenuCaption();

// Whether leaving the app should also bring the menu up (MenuOnLeaving, with
// the settings and state as they are now). Any thread.
bool MenuOnLeavingNow();

// The game is closing: lets it go if it is held, and never holds it again. Its
// threads have to be running to be shut down. Any thread.
void ReleaseForExit();

// The game's main thread, once per presented frame. Returns straight away
// unless the game should be standing still; then it returns when it no longer
// should. online: a network session is live. True if the game stood still.
// while_held is called from this thread, over and over (every few
// milliseconds), for as long as the game stands still: for what only the
// game's main thread can do and the menu may ask for meanwhile.
bool AtFramePoint(bool online, const std::function<void()>& while_held = {});

// Stops the first controller's motors, whatever the game last asked of them.
// Any thread.
void StopRumble();

// Every read of the first controller by the game calls this. While the game is
// held nobody may be reading it, and the menu on screen is driven by those
// reads; the hold then reads it itself.
void NotePadPoll();

}  // namespace ge::hold
