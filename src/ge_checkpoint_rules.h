// ge - ReXGlue Recompiled Project
//
// A checkpoint: the game as it stands at one moment of a mission, kept in
// memory, to go back to later in the same sitting. These are its rules: when
// one may be saved and loaded, how long it is kept, and what the player is
// told. Nothing here knows the engine, so it can be unit-tested
// (tests/checkpoint_rules_test.cpp). The doing is in ge_checkpoint.cpp.

#pragma once

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <vector>

namespace ge::checkpoint {

// The game's stage number on every front-end screen: the folders, the attract
// demo, and the report shown when a mission has ended. Anything else is the
// mission being loaded or played.
inline constexpr uint32_t kFrontEndStage = 90;

// What has been asked for (by the menu, or a key) and not yet taken up by the
// game's thread.
enum : uint8_t { kAskedNothing = 0, kAskedSave = 1, kAskedLoad = 2 };

// The game's thread, once a frame: takes up what is waiting in `asked`, if it
// can be acted on now, and says what it took (kAskedNothing if nothing). A
// load waits while the game is held: the menu that asked for it is closing.
// It is taken in one step. Looking and then wiping would wipe out a request
// another thread made in between; this way that one is left for the next look.
// Atomic is std::atomic<uint8_t>, or a stand-in for it in a test.
template <typename Atomic>
uint8_t TakeRequest(Atomic& asked, bool held) {
  uint8_t seen = asked.load(std::memory_order_acquire);
  if (seen != kAskedSave && !(seen == kAskedLoad && !held)) {
    return kAskedNothing;
  }
  const uint8_t taken = seen;
  return asked.compare_exchange_strong(seen, kAskedNothing, std::memory_order_acq_rel)
             ? taken
             : uint8_t{kAskedNothing};
}

// What the game is doing, as far as a checkpoint cares.
struct Game {
  uint32_t stage = kFrontEndStage;
  bool player_in_level = false;   // the level is loaded and the player is in it
  bool online = false;            // a network session is live
  uint32_t missions_started = 0;  // MissionCount::count()
};

// The checkpoint being kept, if any.
struct Kept {
  bool have = false;
  uint32_t missions_started = 0;  // Game::missions_started when it was taken
};

enum class Verdict : uint8_t {
  kOk,
  kNotInMission,  // nothing to save: no mission is being played
  kOnline,        // the other players' games would not go back with this one
  kNothingKept,   // nothing to load
  kBusy,          // the game could not be brought to a stop just now
  kNoMemory,      // no room to keep one
};

// A checkpoint is for the mission being played, with the level there to save.
inline Verdict MaySave(const Game& game) {
  if (game.online) {
    return Verdict::kOnline;
  }
  if (game.stage == kFrontEndStage || !game.player_in_level) {
    return Verdict::kNotInMission;
  }
  return Verdict::kOk;
}

// It can be gone back to for as long as no other mission has been started
// since: while still playing, and from the screens that follow being killed
// or giving the mission up, which is when it is wanted most.
inline Verdict MayLoad(const Game& game, const Kept& kept) {
  if (game.online) {
    return Verdict::kOnline;
  }
  if (!kept.have || kept.missions_started != game.missions_started) {
    return Verdict::kNothingKept;
  }
  return Verdict::kOk;
}

// Whether what is kept can no longer be loaded, and its memory can be given
// back.
inline bool ShouldDrop(const Game& game, const Kept& kept) {
  return kept.have && kept.missions_started != game.missions_started;
}

// Counts the missions started, from the stage number seen once per frame.
class MissionCount {
 public:
  void See(uint32_t stage) {
    if (stage != stage_ && stage != kFrontEndStage) {
      ++count_;
    }
    stage_ = stage;
  }

  // A checkpoint was loaded and the game is back in the mission it was taken
  // in. That is not another mission starting, whatever screen it was loaded
  // from.
  void PutBack(uint32_t stage) { stage_ = stage; }

  uint32_t count() const { return count_; }

 private:
  uint32_t stage_ = kFrontEndStage;
  uint32_t count_ = 0;
};

// Where one of the game's threads is: the call it is in and how deep its
// stack is.
struct Place {
  uint32_t thread_id = 0;
  uint32_t lr = 0;
  uint32_t sp = 0;

  bool operator==(const Place&) const = default;
};

// One of the game's threads other than the main one: which it is, whether it
// is inside a wait or was kept as it came out of one, and its stack from where
// it is now (StackChain: the call it is in first, then its callers).
struct ThreadPlace {
  uint32_t thread_id = 0;
  bool waiting = false;
  std::vector<Place> chain;

  bool operator==(const ThreadPlace&) const = default;
};

// A checkpoint puts back the game's memory and its threads' registers, and
// nothing of the host's own: not where a thread is in the host's code, and not
// what a wait that has ended gave it. So one is saved only with every other
// thread inside a wait...
inline bool AllWaiting(const std::vector<ThreadPlace>& threads) {
  for (const ThreadPlace& thread : threads) {
    if (!thread.waiting) {
      return false;
    }
  }
  return true;
}

// ...and loaded only when each of them stands where it stood then: the same
// threads, each inside its wait, having come to it the same way. The call a
// thread is in and the depth of its stack are not enough to tell: two places
// in one function can wait through the same small function.
inline bool SameThreads(std::vector<ThreadPlace> then, std::vector<ThreadPlace> now) {
  const auto by_thread = [](const ThreadPlace& a, const ThreadPlace& b) {
    return a.thread_id < b.thread_id;
  };
  std::sort(then.begin(), then.end(), by_thread);
  std::sort(now.begin(), now.end(), by_thread);
  return then == now;
}

// The frames of a stack that are looked at, from the innermost out.
inline constexpr size_t kChainMost = 32;

// A thread's stack, frame by frame, from where it is now: each frame's address
// and the address its function returns to. sp and lr are the thread's own;
// read_word(address) reads a word of the game's memory.
//
// The first word of a frame is the address of the caller's frame, and the
// return address is kept just under that. The outermost frame has no caller
// and holds whatever was there, so nothing is followed, or read, that is not
// inside the stack itself (stack_low up to stack_high).
template <typename ReadWord>
std::vector<Place> StackChain(uint32_t sp, uint32_t lr, uint32_t stack_low, uint32_t stack_high,
                              ReadWord&& read_word) {
  const auto inside = [stack_low, stack_high](uint32_t address) {
    return address >= stack_low && address < stack_high && stack_high - address >= 4;
  };
  std::vector<Place> chain;
  chain.push_back({0, lr, sp});
  while (chain.size() < kChainMost && inside(sp)) {
    const uint32_t up = read_word(sp);
    if (up <= sp || !inside(up) || !inside(up - 8)) {
      break;
    }
    chain.push_back({static_cast<uint32_t>(chain.size()), read_word(up - 8), up});
    sp = up;
  }
  return chain;
}

enum class Ask : uint8_t { kSave, kLoad };

// A heading and one line under it, in the words the menu's display font has:
// capitals, digits and spaces.
struct Notice {
  const char* heading;
  const char* line;
};

inline Notice NoticeFor(Ask ask, Verdict verdict) {
  const bool saving = ask == Ask::kSave;
  const char* const not_done = saving ? "CHECKPOINT NOT SAVED" : "CHECKPOINT NOT LOADED";
  switch (verdict) {
    case Verdict::kOk:
      return saving ? Notice{"CHECKPOINT SAVED", "IT LASTS UNTIL YOU START ANOTHER MISSION OR QUIT"}
                    : Notice{"CHECKPOINT LOADED", "BACK TO WHERE YOU SAVED IT"};
    case Verdict::kNotInMission:
      return {not_done, saving ? "ONE CAN ONLY BE SAVED DURING A MISSION"
                               : "NONE HAS BEEN SAVED IN THIS MISSION"};
    case Verdict::kOnline:
      return {not_done, "CHECKPOINTS ARE OFF DURING ONLINE PLAY"};
    case Verdict::kNothingKept:
      return {not_done, "NONE HAS BEEN SAVED IN THIS MISSION"};
    case Verdict::kBusy:
      return {not_done, "THE GAME IS BUSY SO TRY AGAIN IN A MOMENT"};
    case Verdict::kNoMemory:
      return {not_done, "THERE IS NOT ENOUGH MEMORY FOR ONE"};
  }
  return {not_done, "TRY AGAIN IN A MOMENT"};
}

}  // namespace ge::checkpoint
