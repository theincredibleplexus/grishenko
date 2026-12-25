// When a checkpoint may be saved and loaded, how long it is kept, and what the
// player is told.

#include <atomic>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ge_checkpoint_rules.h"

using namespace ge::checkpoint;

namespace {

constexpr uint32_t kDam = 33;
constexpr uint32_t kFacility = 34;

// Playing a mission: the level is loaded and the player is in it.
Game Playing(uint32_t missions_started = 1) {
  Game game;
  game.stage = kDam;
  game.player_in_level = true;
  game.missions_started = missions_started;
  return game;
}

// On a front-end screen (the folders, or a mission's report) after that.
Game FrontEnd(uint32_t missions_started = 1) {
  Game game;
  game.stage = kFrontEndStage;
  game.missions_started = missions_started;
  return game;
}

Kept TakenIn(const Game& game) {
  Kept kept;
  kept.have = true;
  kept.missions_started = game.missions_started;
  return kept;
}

// The menu's display font has capitals, digits and the space, nothing else.
bool InDisplayFont(const std::string& text) {
  if (text.empty()) {
    return false;
  }
  for (char c : text) {
    const bool ok = (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ';
    if (!ok) {
      return false;
    }
  }
  return true;
}

}  // namespace

TEST_CASE("checkpoint: one can be saved while a mission is being played", "[checkpoint]") {
  CHECK(MaySave(Playing()) == Verdict::kOk);
}

TEST_CASE("checkpoint: none can be saved on a front-end screen", "[checkpoint]") {
  CHECK(MaySave(FrontEnd()) == Verdict::kNotInMission);
  CHECK(MaySave(Game{}) == Verdict::kNotInMission);
}

// The stage number is the mission's from the moment the level starts loading.
TEST_CASE("checkpoint: none can be saved while the level is still loading", "[checkpoint]") {
  Game loading = Playing();
  loading.player_in_level = false;
  CHECK(MaySave(loading) == Verdict::kNotInMission);
}

TEST_CASE("checkpoint: none can be saved or loaded in an online match", "[checkpoint]") {
  Game online = Playing();
  online.online = true;
  CHECK(MaySave(online) == Verdict::kOnline);
  CHECK(MayLoad(online, TakenIn(online)) == Verdict::kOnline);
}

TEST_CASE("checkpoint: there is nothing to load until one has been saved", "[checkpoint]") {
  CHECK(MayLoad(Playing(), Kept{}) == Verdict::kNothingKept);
  CHECK(MayLoad(FrontEnd(), Kept{}) == Verdict::kNothingKept);
}

TEST_CASE("checkpoint: it can be loaded later in the same mission", "[checkpoint]") {
  const Game game = Playing();
  CHECK(MayLoad(game, TakenIn(game)) == Verdict::kOk);
}

// After being killed, or after giving the mission up: that is when it is wanted.
TEST_CASE("checkpoint: it can be loaded from the report screen after the mission ended",
          "[checkpoint]") {
  const Kept kept = TakenIn(Playing());
  CHECK(MayLoad(FrontEnd(), kept) == Verdict::kOk);
}

TEST_CASE("checkpoint: it is gone once another mission has been started", "[checkpoint]") {
  const Kept kept = TakenIn(Playing(1));
  CHECK_FALSE(ShouldDrop(Playing(1), kept));
  CHECK_FALSE(ShouldDrop(FrontEnd(1), kept));
  CHECK(ShouldDrop(Playing(2), kept));
  CHECK(MayLoad(Playing(2), kept) == Verdict::kNothingKept);
  CHECK_FALSE(ShouldDrop(Playing(2), Kept{}));  // nothing to drop
}

TEST_CASE("checkpoint: missions are counted as they start", "[checkpoint]") {
  MissionCount count;
  CHECK(count.count() == 0);
  count.See(kFrontEndStage);
  count.See(kFrontEndStage);
  CHECK(count.count() == 0);

  count.See(kDam);
  CHECK(count.count() == 1);
  count.See(kDam);
  count.See(kDam);
  CHECK(count.count() == 1);  // still the same one

  count.See(kFrontEndStage);
  CHECK(count.count() == 1);  // its report is not another mission
  count.See(kDam);
  CHECK(count.count() == 2);  // the same level started again is
}

TEST_CASE("checkpoint: going straight from one level to the next is another mission",
          "[checkpoint]") {
  MissionCount count;
  count.See(kDam);
  count.See(kFacility);
  CHECK(count.count() == 2);
}

// Loading puts the game back in the mission the checkpoint was taken in. Seen
// from the report screen that looks like a mission starting, and if it counted
// as one the checkpoint would be dropped the moment it was used.
TEST_CASE("checkpoint: loading one is not another mission", "[checkpoint]") {
  MissionCount count;
  count.See(kFrontEndStage);
  count.See(kDam);
  count.See(kFrontEndStage);  // killed: the report screen
  REQUIRE(count.count() == 1);

  count.PutBack(kDam);
  count.See(kDam);
  CHECK(count.count() == 1);
  count.See(kFrontEndStage);
  count.See(kDam);
  CHECK(count.count() == 2);  // and after that they count as before
}

TEST_CASE("checkpoint: the game's other threads are where they were, or they are not",
          "[checkpoint]") {
  // Each thread: which one, inside its wait, and its stack frame by frame
  // (the call it is in and its stack's depth, then the same for its callers).
  const ThreadPlace seven{7, true, {{0, 0x821A4B20, 0x701BFEE0}, {1, 0x821A4000, 0x701BFF60}}};
  const ThreadPlace nine{9, true, {{0, 0x82366680, 0x7024FF80}}};
  const std::vector<ThreadPlace> then = {seven, nine};

  CHECK(SameThreads(then, then));
  CHECK(SameThreads({}, {}));
  // The order they are listed in is nobody's doing.
  CHECK(SameThreads(then, {nine, seven}));

  // A thread in the middle of some other call, or deeper in its stack.
  CHECK_FALSE(SameThreads(then, {seven, {9, true, {{0, 0x82360BC8, 0x7024FF80}}}}));
  CHECK_FALSE(SameThreads(then, {seven, {9, true, {{0, 0x82366680, 0x7024FE00}}}}));
  // A thread that has ended since, one that has started since, another in its place.
  CHECK_FALSE(SameThreads(then, {seven}));
  CHECK_FALSE(SameThreads(then, {seven, nine, {11, true, {{0, 0x82366680, 0x702AFF80}}}}));
  CHECK_FALSE(SameThreads(then, {seven, {12, true, {{0, 0x82366680, 0x7024FF80}}}}));
}

TEST_CASE("checkpoint: a thread in the same call that came there another way is somewhere else",
          "[checkpoint]") {
  // Two places in one function wait through the same small function: the call
  // the thread is in and its stack's depth are the same from either, and only
  // the way back tells them apart. The host's own stack goes back the way it
  // came, whatever the game's memory is made to say.
  const ThreadPlace first{7, true, {{0, 0x82301234, 0x701BFEE0}, {1, 0x821A4000, 0x701BFF60}}};
  const ThreadPlace second{7, true, {{0, 0x82301234, 0x701BFEE0}, {1, 0x821A4088, 0x701BFF60}}};
  CHECK_FALSE(SameThreads({first}, {second}));
  // One caller fewer or more is another way too.
  const ThreadPlace shorter{7, true, {{0, 0x82301234, 0x701BFEE0}}};
  CHECK_FALSE(SameThreads({first}, {shorter}));
}

TEST_CASE("checkpoint: a thread that has come out of its wait is not where it was",
          "[checkpoint]") {
  // What a wait gave a thread is the host's to know, and is not put back: a
  // thread kept as it came out of a wait goes on with a wake-up the game, as
  // loaded, has not sent yet.
  const ThreadPlace waiting{7, true, {{0, 0x821A4B20, 0x701BFEE0}}};
  const ThreadPlace woken{7, false, {{0, 0x821A4B20, 0x701BFEE0}}};
  CHECK_FALSE(SameThreads({waiting}, {woken}));
  CHECK_FALSE(SameThreads({woken}, {waiting}));
}

TEST_CASE("checkpoint: one is saved only with every other thread inside a wait", "[checkpoint]") {
  const ThreadPlace waiting{7, true, {{0, 0x821A4B20, 0x701BFEE0}}};
  const ThreadPlace woken{9, false, {{0, 0x82366680, 0x7024FF80}}};
  CHECK(AllWaiting({}));
  CHECK(AllWaiting({waiting}));
  CHECK_FALSE(AllWaiting({waiting, woken}));
  CHECK_FALSE(AllWaiting({woken}));
}

TEST_CASE("checkpoint: the player is told what happened in words the display font has",
          "[checkpoint]") {
  const Verdict verdicts[] = {Verdict::kOk,          Verdict::kNotInMission, Verdict::kOnline,
                              Verdict::kNothingKept, Verdict::kBusy,         Verdict::kNoMemory};
  for (Ask ask : {Ask::kSave, Ask::kLoad}) {
    for (Verdict verdict : verdicts) {
      const Notice notice = NoticeFor(ask, verdict);
      CAPTURE(notice.heading, notice.line);
      CHECK(InDisplayFont(notice.heading));
      CHECK(InDisplayFont(notice.line));
      // One line in the strip under the menu's rows, two over the game.
      CHECK(std::string(notice.heading).size() <= 24);
      CHECK(std::string(notice.line).size() <= 48);
    }
  }
}

TEST_CASE("checkpoint: a saved one says how long it lasts", "[checkpoint]") {
  const Notice saved = NoticeFor(Ask::kSave, Verdict::kOk);
  CHECK(std::string(saved.heading) == "CHECKPOINT SAVED");
  CHECK(std::string(saved.line) == "IT LASTS UNTIL YOU START ANOTHER MISSION OR QUIT");
  CHECK(std::string(NoticeFor(Ask::kLoad, Verdict::kOk).heading) == "CHECKPOINT LOADED");
}

TEST_CASE("checkpoint: a refusal says why, and differently for saving and loading",
          "[checkpoint]") {
  CHECK(std::string(NoticeFor(Ask::kSave, Verdict::kNotInMission).line) ==
        "ONE CAN ONLY BE SAVED DURING A MISSION");
  CHECK(std::string(NoticeFor(Ask::kLoad, Verdict::kNothingKept).line) ==
        "NONE HAS BEEN SAVED IN THIS MISSION");
  CHECK(std::string(NoticeFor(Ask::kSave, Verdict::kBusy).heading) == "CHECKPOINT NOT SAVED");
  CHECK(std::string(NoticeFor(Ask::kLoad, Verdict::kBusy).heading) == "CHECKPOINT NOT LOADED");
  CHECK(std::string(NoticeFor(Ask::kSave, Verdict::kBusy).line) ==
        std::string(NoticeFor(Ask::kLoad, Verdict::kBusy).line));
}

// --- the main thread's stack, frame by frame ---------------------------------

namespace {

// A piece of the game's memory for the walk to read: words by address. A read
// of anything else is a read of memory that may not be there at all.
struct FakeStack {
  uint32_t low = 0x70180000;
  uint32_t high = 0x70190000;
  std::vector<std::pair<uint32_t, uint32_t>> words;
  mutable std::vector<uint32_t> reads;

  void Set(uint32_t address, uint32_t value) { words.push_back({address, value}); }

  // A frame at sp whose caller's frame is at up and returns to lr.
  void Frame(uint32_t sp, uint32_t up, uint32_t lr) {
    Set(sp, up);
    if (up != 0) {
      Set(up - 8, lr);
    }
  }

  uint32_t Read(uint32_t address) const {
    reads.push_back(address);
    for (const auto& word : words) {
      if (word.first == address) {
        return word.second;
      }
    }
    return 0xDEADBEEF;
  }

  bool StayedInside() const {
    for (uint32_t address : reads) {
      if (address < low || address + 4 > high) {
        return false;
      }
    }
    return true;
  }

  std::vector<Place> Walk(uint32_t sp, uint32_t lr) const {
    return StackChain(sp, lr, low, high, [this](uint32_t address) { return Read(address); });
  }
};

}  // namespace

TEST_CASE("checkpoint: the main thread's stack is read frame by frame", "[checkpoint]") {
  FakeStack stack;
  stack.Frame(0x7018F960, 0x7018FA00, 0x8209F000);
  stack.Frame(0x7018FA00, 0x7018FB40, 0x8209E000);
  stack.Frame(0x7018FB40, 0, 0);  // the outermost frame

  const std::vector<Place> chain = stack.Walk(0x7018F960, 0x820A0000);
  REQUIRE(chain.size() == 3);
  CHECK(chain[0] == Place{0, 0x820A0000, 0x7018F960});
  CHECK(chain[1] == Place{1, 0x8209F000, 0x7018FA00});
  CHECK(chain[2] == Place{2, 0x8209E000, 0x7018FB40});
  CHECK(stack.StayedInside());
}

// What the outermost frame holds where the others hold their caller's address
// is whatever was there. Followed, it led out of the stack into memory that is
// not there, and the game was gone.
TEST_CASE("checkpoint: the walk never reads outside the thread's stack", "[checkpoint]") {
  FakeStack stack;
  stack.Frame(0x7018F960, 0x7018FA00, 0x8209F000);
  stack.Set(0x7018FA00, 0x70190040);  // "caller" just past the top of the stack

  CHECK(stack.Walk(0x7018F960, 0x820A0000).size() == 2);
  CHECK(stack.StayedInside());

  FakeStack at_the_top;
  at_the_top.Frame(0x7018F960, 0x7018FFFC, 0x8209F000);  // its word straddles nothing, barely
  at_the_top.Set(0x7018FFFC, 0x70200000);
  CHECK(at_the_top.Walk(0x7018F960, 0x820A0000).size() == 2);
  CHECK(at_the_top.StayedInside());

  FakeStack below;
  below.Set(0x7018F960, 0x70180004);  // a "caller" lower in the stack is no caller
  CHECK(below.Walk(0x7018F960, 0x820A0000).size() == 1);
  CHECK(below.StayedInside());
}

TEST_CASE("checkpoint: a stack pointer that is not in the stack is not followed at all",
          "[checkpoint]") {
  FakeStack stack;
  const std::vector<Place> chain = stack.Walk(0x12345678, 0x820A0000);
  REQUIRE(chain.size() == 1);
  CHECK(chain[0] == Place{0, 0x820A0000, 0x12345678});
  CHECK(stack.reads.empty());
}

TEST_CASE("checkpoint: the walk ends, however deep or odd the stack", "[checkpoint]") {
  FakeStack stack;
  for (uint32_t sp = 0x70180000; sp + 0x20 < 0x70190000; sp += 0x10) {
    stack.Set(sp, sp + 0x10);
  }
  CHECK(stack.Walk(0x70180000, 0x820A0000).size() == kChainMost);
  CHECK(stack.StayedInside());
}

// --- what was asked for ------------------------------------------------------

TEST_CASE("checkpoint: a request is taken up once", "[checkpoint]") {
  std::atomic<uint8_t> asked{kAskedSave};
  CHECK(TakeRequest(asked, /*held=*/false) == kAskedSave);
  CHECK(TakeRequest(asked, /*held=*/false) == kAskedNothing);

  asked = kAskedLoad;
  CHECK(TakeRequest(asked, /*held=*/false) == kAskedLoad);
  CHECK(TakeRequest(asked, /*held=*/false) == kAskedNothing);
}

TEST_CASE("checkpoint: a load waits while the game is held, a save does not", "[checkpoint]") {
  std::atomic<uint8_t> asked{kAskedLoad};
  CHECK(TakeRequest(asked, /*held=*/true) == kAskedNothing);
  CHECK(TakeRequest(asked, /*held=*/true) == kAskedNothing);
  CHECK(TakeRequest(asked, /*held=*/false) == kAskedLoad);

  asked = kAskedSave;
  CHECK(TakeRequest(asked, /*held=*/true) == kAskedSave);
}

namespace {

// Stands in for the atomic: another thread asks for something in the instant
// after the game's thread has looked.
struct AskedMeanwhile {
  uint8_t value;
  uint8_t arriving;
  bool arrived = false;

  uint8_t load(std::memory_order) {
    const uint8_t seen = value;
    if (!arrived) {
      arrived = true;
      value = arriving;
    }
    return seen;
  }
  void store(uint8_t now, std::memory_order) { value = now; }
  bool compare_exchange_strong(uint8_t& expected, uint8_t now, std::memory_order) {
    if (value == expected) {
      value = now;
      return true;
    }
    expected = value;
    return false;
  }
};

}  // namespace

TEST_CASE("checkpoint: a request that arrives while the game's thread looks is not lost",
          "[checkpoint]") {
  AskedMeanwhile asked{kAskedLoad, kAskedSave};
  const uint8_t first = TakeRequest(asked, /*held=*/false);
  const uint8_t second = TakeRequest(asked, /*held=*/false);
  // The later one stands for both; it is acted on at the next look.
  CHECK(first == kAskedNothing);
  CHECK(second == kAskedSave);
  CHECK(TakeRequest(asked, /*held=*/false) == kAskedNothing);
}
