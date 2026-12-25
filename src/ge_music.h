// ge - ReXGlue Recompiled Project
//
// The music this layer adds to the game (the watch's tune, Mission Select, the
// special tracks a level's script asks for) keeps a little of its own outside
// the game's memory: which tune it started, whether the watch was up, how long
// a special track has left. Around a checkpoint (ge_checkpoint.cpp) that has to
// go with the game: kept when one is saved, put back when one is loaded.
// Otherwise the two disagree after a load, and the level's tune is stopped and
// started over, or the wrong one is played. The code is in ge_hooks.cpp.

#pragma once

namespace ge::music {

// The game's thread, when a checkpoint has just been saved.
void KeepWithCheckpoint();

// The game's thread, when that checkpoint has just been loaded.
void PutBackFromCheckpoint();

}  // namespace ge::music
