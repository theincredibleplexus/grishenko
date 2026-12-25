// ge - ReXGlue Recompiled Project
//
// See ge_checkpoint.h.

#include "ge_checkpoint.h"

#include <atomic>
#include <chrono>
#include <cstring>
#include <memory>
#include <mutex>
#include <new>
#include <string>
#include <thread>
#include <type_traits>
#include <vector>

#include "ge_init.h"  // PPCContext, as the recompiled code is built with it
#include "ge_gamestate.h"
#include "ge_gyro.h"
#include "ge_hold.h"
#include "ge_music.h"
#include "ge_notice.h"

#include <rex/audio/audio_system.h>
#include <rex/audio/xma/decoder.h>
#include <rex/chrono/clock.h>
#include <rex/graphics/graphics_system.h>
#include <rex/logging.h>
#include <rex/runtime.h>
#include <rex/stream.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xmemory.h>
#include <rex/system/xthread.h>
#include <rex/thread/mutex.h>
#include <rex/thread/wait_gate.h>

// A thread's registers are copied as its PPCContext. That is all of them only
// while the recompiled code keeps every register there.
#if defined(REX_CONFIG_NON_ARGUMENT_AS_LOCAL) || defined(REX_CONFIG_NON_VOLATILE_AS_LOCAL) || \
    defined(REX_CONFIG_CTR_AS_LOCAL) || defined(REX_CONFIG_XER_AS_LOCAL) ||                    \
    defined(REX_CONFIG_RESERVED_AS_LOCAL) || defined(REX_CONFIG_CR_AS_LOCAL)
#error "ge_checkpoint: registers kept in host locals are not part of a checkpoint"
#endif
static_assert(std::is_trivially_copyable_v<PPCContext>);

namespace ge::checkpoint {
namespace {

using SteadyClock = std::chrono::steady_clock;
using rex::thread::WaitGate;

// The game's stage number (see GeDbgStageNum in ge_hooks.cpp).
constexpr uint32_t kStageAddress = 0x82F1E704u;
// How long the game's other threads get to reach a wait.
constexpr auto kSettleFor = std::chrono::milliseconds(400);
// A load looks this many times, this far apart, for the moment every thread
// is back where it was.
constexpr int kLoadLooks = 10;
constexpr auto kBetweenLooks = std::chrono::milliseconds(20);

uint32_t LoadWord(const uint8_t* base, uint32_t address) {
  const uint8_t* p = base + address;
  return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3];
}

long long MsSince(SteadyClock::time_point began) {
  return std::chrono::duration_cast<std::chrono::milliseconds>(SteadyClock::now() - began)
      .count();
}

// --- asked for, and what the menu may know (any thread) ---------------------

std::atomic<uint8_t> g_asked{kAskedNothing};

std::mutex g_seen_lock;
Game g_seen_game;  // under g_seen_lock: as of the main thread's last frame point
Kept g_seen_kept;  // under g_seen_lock

void Tell(Ask ask, Verdict verdict) {
  const Notice notice = NoticeFor(ask, verdict);
  ge::notice::Show(notice.heading, notice.line);
}

// --- the checkpoint itself (the game's main thread only) --------------------

struct OtherThread {
  ThreadPlace place;
  PPCContext registers;
};

struct Checkpoint {
  bool have = false;
  uint32_t missions_started = 0;
  uint32_t stage = kFrontEndStage;
  std::unique_ptr<uint8_t[]> bytes;  // memory, then the drawing side, then the sound decoder
  size_t room = 0;                   // allocated
  size_t used = 0;
  PPCContext main_registers;
  std::vector<Place> main_chain;
  std::vector<OtherThread> others;
  uint64_t guest_ticks = 0;
};

Checkpoint g_kept;
MissionCount g_missions;

// --- the engine's parts ------------------------------------------------------

struct Parts {
  rex::system::KernelState* kernel = nullptr;
  rex::memory::Memory* memory = nullptr;
  rex::audio::AudioSystem* audio = nullptr;
  rex::graphics::GraphicsSystem* graphics = nullptr;
  rex::system::XThread* self = nullptr;

  bool all() const { return kernel && memory && audio && graphics && self; }
};

Parts FindParts() {
  Parts parts;
  parts.kernel = rex::system::kernel_state();
  if (!parts.kernel) {
    return parts;
  }
  parts.memory = parts.kernel->memory();
  if (auto* runtime = parts.kernel->emulator()) {
    parts.audio = static_cast<rex::audio::AudioSystem*>(runtime->audio_system());
    parts.graphics = static_cast<rex::graphics::GraphicsSystem*>(runtime->graphics_system());
  }
  if (rex::system::XThread::IsInThread()) {
    parts.self = rex::system::XThread::GetCurrentThread();
  }
  return parts;
}

// The game's threads other than this one that are alive. The references keep
// them from going away while they are looked at.
std::vector<rex::system::object_ref<rex::system::XThread>> OtherThreads(const Parts& parts) {
  std::vector<rex::system::object_ref<rex::system::XThread>> others;
  for (auto& thread : parts.kernel->object_table()->GetObjectsByType<rex::system::XThread>()) {
    if (!thread || thread.get() == parts.self || !thread->is_guest_thread() ||
        !thread->is_running() || !thread->thread_state() ||
        !thread->thread_state()->context()) {
      continue;
    }
    bool listed = false;  // the table has a thread once per handle to it
    for (const auto& other : others) {
      listed = listed || other.get() == thread.get();
    }
    if (!listed) {
      others.push_back(thread);
    }
  }
  return others;
}

Place PlaceOf(rex::system::XThread* thread) {
  const PPCContext* registers = thread->thread_state()->context();
  return {thread->thread_id(), static_cast<uint32_t>(registers->lr), registers->r1.u32};
}

// A thread's stack, frame by frame, from where it is now. The host's own call
// stack is not copied; it matches the guest's only while this reads the same.
// The stack's two ends are in the thread's processor block, which r13 points
// to (X_KPCR: its high end at 0x70, its low end at 0x74).
std::vector<Place> ChainOf(const PPCContext* ctx, const uint8_t* base) {
  const uint32_t pcr = ctx->r13.u32;
  const uint32_t stack_high = LoadWord(base, pcr + 0x70);
  const uint32_t stack_low = LoadWord(base, pcr + 0x74);
  return StackChain(ctx->r1.u32, static_cast<uint32_t>(ctx->lr), stack_low, stack_high,
                    [base](uint32_t address) { return LoadWord(base, address); });
}

// One of the other threads, stopped: inside its wait or kept as it came out
// of one, and the way it came there.
ThreadPlace ThreadPlaceOf(rex::system::XThread* thread, const uint8_t* base) {
  return {thread->thread_id(), thread->wait_gate_where() == WaitGate::Where::kWaiting,
          ChainOf(thread->thread_state()->context(), base)};
}

// --- bringing the game to a stop ---------------------------------------------

// What Stop() stopped, which is what Release() starts again: the pause (menu
// open, app not in front) holds the clock and the sound output too, and they
// are its to let go.
struct Stopped {
  // How long each part took to stop, for the log.
  long long sound_ms = 0;
  long long drawing_ms = 0;
  long long threads_ms = 0;
  bool sound_output = false;
  bool sound = false;
  bool drawing = false;
  bool clock = false;
  bool gate = false;
  std::unique_lock<std::recursive_mutex> no_interrupts;
};

void Release(const Parts& parts, Stopped& stopped) {
  if (stopped.no_interrupts.owns_lock()) {
    stopped.no_interrupts.unlock();
  }
  if (stopped.gate) {
    rex::system::XThread::wait_gate().Open();
  }
  if (stopped.drawing) {
    parts.graphics->Resume();
  }
  if (stopped.sound) {
    parts.audio->Resume();
  }
  if (stopped.clock) {
    rex::chrono::Clock::HoldGuestTicks(false);
  }
  if (stopped.sound_output) {
    parts.audio->SetOutputHeld(false);
  }
  stopped = Stopped{};
}

// Stops everything of the game's but this thread. False, with everything let
// go again, if its other threads did not all reach a wait in time. On true the
// caller copies or replaces what it must and then calls Release().
//
// The order matters. Sound first: its worker calls into the game for every
// buffer, and one cut off in the middle of that call leaves the game's sound
// thread waiting for an answer that the copy has no record of. The clock
// last of the three: the sound and drawing workers pace themselves by it and
// would never reach their parking place with it stopped.
bool Stop(const Parts& parts, Stopped& stopped,
          std::vector<rex::system::object_ref<rex::system::XThread>>& others) {
  auto since = SteadyClock::now();
  if (!parts.audio->output_held()) {
    parts.audio->SetOutputHeld(true);
    stopped.sound_output = true;
  }
  if (!parts.audio->is_paused()) {
    parts.audio->Pause();
    stopped.sound = true;
  }
  stopped.sound_ms = MsSince(since);
  since = SteadyClock::now();
  if (!parts.graphics->is_paused()) {
    parts.graphics->Pause();
    stopped.drawing = true;
  }
  stopped.drawing_ms = MsSince(since);
  if (!rex::chrono::Clock::guest_ticks_held()) {
    rex::chrono::Clock::HoldGuestTicks(true);
    stopped.clock = true;
  }

  rex::system::XThread::wait_gate().Close();
  stopped.gate = true;
  const auto began = SteadyClock::now();
  for (;;) {
    others = OtherThreads(parts);
    rex::system::XThread* running = nullptr;
    for (const auto& other : others) {
      if (other->wait_gate_where() == WaitGate::Where::kRunning) {
        running = other.get();
        break;
      }
    }
    if (!running) {
      if (stopped.no_interrupts.owns_lock()) {
        stopped.threads_ms = MsSince(began);
        return true;
      }
      // No thread of the game's is running, and none can start to: one that
      // wakes up is kept at the gate. What is left is the game's interrupt
      // routine, which host threads run under this lock. With it held, look
      // once more: a thread created a moment ago may only now have started.
      stopped.no_interrupts = rex::thread::global_critical_region::AcquireDirect();
      continue;
    }
    if (stopped.no_interrupts.owns_lock()) {
      // A running thread may need this lock to get to its next wait.
      stopped.no_interrupts.unlock();
    }
    if (SteadyClock::now() - began >= kSettleFor) {
      const Place place = PlaceOf(running);
      REXKRNL_WARN(
          "GECHECK the game did not come to a stop: thread {} was still running after {} ms "
          "(last call from {:08X}, stack {:08X})",
          place.thread_id, MsSince(began), place.lr, place.sp);
      Release(parts, stopped);
      return false;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
}

// --- saving and loading -------------------------------------------------------

Verdict Save(PPCContext* ctx, uint8_t* base, uint32_t stage) {
  const Parts parts = FindParts();
  if (!parts.all()) {
    return Verdict::kBusy;
  }
  const auto began = SteadyClock::now();
  Stopped stopped;
  std::vector<rex::system::object_ref<rex::system::XThread>> others;
  std::vector<ThreadPlace> places;
  int looks = 0;
  for (;;) {
    ++looks;
    if (!Stop(parts, stopped, others)) {
      return Verdict::kBusy;
    }
    places.clear();
    for (const auto& other : others) {
      places.push_back(ThreadPlaceOf(other.get(), base));
    }
    if (AllWaiting(places)) {
      break;
    }
    // A thread kept as it came out of a wait: what the wait gave it is not in
    // the game's memory and would not come back with it. Let them all run a
    // moment and look again. What is kept from before stays as it is.
    Release(parts, stopped);
    if (looks >= kLoadLooks) {
      REXKRNL_WARN("GECHECK not saved: after {} looks one of the game's threads was still on "
                   "its way out of a wait",
                   looks);
      return Verdict::kBusy;
    }
    std::this_thread::sleep_for(kBetweenLooks);
  }
  const Stopped took = {stopped.sound_ms, stopped.drawing_ms, stopped.threads_ms};

  g_kept.have = false;
  rex::audio::XmaDecoder* const decoder = parts.audio->xma_decoder();
  const size_t needed = parts.memory->CheckpointBytes() + parts.graphics->CheckpointBytes() +
                        (decoder ? decoder->CheckpointBytes() : 0);
  if (g_kept.room < needed) {
    g_kept.bytes.reset();  // before asking for the larger one, not after
    g_kept.room = 0;
    // With some to spare: the next one in this mission is rarely the same size.
    const size_t room = needed + (needed >> 4);
    g_kept.bytes.reset(new (std::nothrow) uint8_t[room]);
    if (!g_kept.bytes) {
      Release(parts, stopped);
      REXKRNL_WARN("GECHECK not saved: no room for {} MB", needed >> 20);
      return Verdict::kNoMemory;
    }
    g_kept.room = room;
  }

  // What the game layer has set aside in the game's memory goes back into it
  // first: the copy is of the game as the player has it.
  ge::gyro::SettleBeforeCheckpoint(base);

  rex::stream::ByteStream stream(g_kept.bytes.get(), g_kept.room);
  const auto room_left = [&stream] { return stream.data_length() - stream.offset(); };
  // The room was measured a moment ago. Nothing is written past it if the
  // game's memory has grown since: the copy is given up instead.
  bool fits = parts.memory->SaveCheckpoint(&stream);
  if (fits && (fits = room_left() >= parts.graphics->CheckpointBytes())) {
    parts.graphics->SaveCheckpoint(&stream);
  }
  // The game's sounds are in its memory, but the decoder has its own word on
  // which of them are still playing.
  if (fits && decoder && (fits = room_left() >= decoder->CheckpointBytes())) {
    decoder->SaveCheckpoint(&stream);
  }
  if (!fits) {
    Release(parts, stopped);
    REXKRNL_WARN("GECHECK not saved: the game took more memory while it was being copied "
                 "(room for {} MB)",
                 g_kept.room >> 20);
    return Verdict::kBusy;
  }
  g_kept.used = stream.offset();
  std::memcpy(&g_kept.main_registers, ctx, sizeof(PPCContext));
  g_kept.main_chain = ChainOf(ctx, base);
  g_kept.others.clear();
  g_kept.others.reserve(others.size());
  for (size_t i = 0; i < others.size(); ++i) {
    OtherThread kept;
    kept.place = places[i];
    std::memcpy(&kept.registers, others[i]->thread_state()->context(), sizeof(PPCContext));
    g_kept.others.push_back(std::move(kept));
  }
  g_kept.guest_ticks = rex::chrono::Clock::QueryGuestTickCount();
  g_kept.stage = stage;
  g_kept.missions_started = g_missions.count();
  g_kept.have = true;
  // What the music keeps outside the game's memory goes with it.
  ge::music::KeepWithCheckpoint();

  Release(parts, stopped);
  REXKRNL_INFO(
      "GECHECK saved: {} MB in {} ms (to stop sound {} ms, drawing {} ms, threads {} ms), stage "
      "{}, mission {} of this sitting, {} other threads, main thread {} frames deep",
      g_kept.used >> 20, MsSince(began), took.sound_ms, took.drawing_ms, took.threads_ms, stage,
      g_kept.missions_started, g_kept.others.size(), g_kept.main_chain.size());
  if (looks > 1) {
    REXKRNL_INFO("GECHECK saved on look {}: a thread was on its way out of a wait before", looks);
  }
  for (const OtherThread& other : g_kept.others) {
    REXKRNL_DEBUG("GECHECK saved: thread {} in a call from {:08X}, stack {:08X}, {} frames deep",
                  other.place.thread_id, other.place.chain.front().lr,
                  other.place.chain.front().sp, other.place.chain.size());
  }
  return Verdict::kOk;
}

// Says, for the log, which of the game's other threads are not where they were.
void LogThreads(const std::vector<ThreadPlace>& then, const std::vector<ThreadPlace>& now) {
  for (const ThreadPlace& was : then) {
    const ThreadPlace* is = nullptr;
    for (const ThreadPlace& place : now) {
      if (place.thread_id == was.thread_id) {
        is = &place;
      }
    }
    if (!is) {
      REXKRNL_WARN("GECHECK   thread {} has ended since", was.thread_id);
    } else if (!(*is == was)) {
      const Place& top = is->chain.front();
      const Place& top_then = was.chain.front();
      REXKRNL_WARN(
          "GECHECK   thread {} is {} in a call from {:08X} with its stack at {:08X}, {} frames "
          "deep; it was {} in one from {:08X} at {:08X}, {} frames deep{}",
          was.thread_id, is->waiting ? "waiting" : "out of its wait", top.lr, top.sp,
          is->chain.size(), was.waiting ? "waiting" : "out of its wait", top_then.lr, top_then.sp,
          was.chain.size(),
          top == top_then && is->waiting == was.waiting ? " (it came there another way)" : "");
    }
  }
  for (const ThreadPlace& is : now) {
    bool known = false;
    for (const ThreadPlace& was : then) {
      known = known || was.thread_id == is.thread_id;
    }
    if (!known) {
      REXKRNL_WARN("GECHECK   thread {} has started since", is.thread_id);
    }
  }
}

// Says, for the log, where the game's threads are not where they were.
void LogPlaces(const std::vector<Place>& then, const std::vector<Place>& now) {
  for (const Place& was : then) {
    const Place* is = nullptr;
    for (const Place& place : now) {
      if (place.thread_id == was.thread_id) {
        is = &place;
      }
    }
    if (!is) {
      REXKRNL_WARN("GECHECK   thread {} has ended since", was.thread_id);
    } else if (!(*is == was)) {
      REXKRNL_WARN(
          "GECHECK   thread {} is in a call from {:08X} with its stack at {:08X}; it was in "
          "one from {:08X} at {:08X}",
          was.thread_id, is->lr, is->sp, was.lr, was.sp);
    }
  }
  for (const Place& is : now) {
    bool known = false;
    for (const Place& was : then) {
      known = known || was.thread_id == is.thread_id;
    }
    if (!known) {
      REXKRNL_WARN("GECHECK   thread {} has started since", is.thread_id);
    }
  }
}

Verdict Load(PPCContext* ctx, uint8_t* base) {
  if (!g_kept.have) {
    return Verdict::kNothingKept;
  }
  const Parts parts = FindParts();
  if (!parts.all()) {
    return Verdict::kBusy;
  }
  const auto began = SteadyClock::now();
  // This thread first: it is at its frame point, as it was then, but it must
  // also have come here the same way.
  const std::vector<Place> chain = ChainOf(ctx, base);
  if (chain != g_kept.main_chain) {
    REXKRNL_WARN("GECHECK not loaded: the main thread came to its frame point another way");
    LogPlaces(g_kept.main_chain, chain);
    return Verdict::kBusy;
  }

  std::vector<ThreadPlace> then;
  for (const OtherThread& other : g_kept.others) {
    then.push_back(other.place);
  }
  Stopped stopped;
  std::vector<rex::system::object_ref<rex::system::XThread>> others;
  std::vector<ThreadPlace> now;
  int looks = 0;
  for (;;) {
    ++looks;
    if (!Stop(parts, stopped, others)) {
      return Verdict::kBusy;
    }
    now.clear();
    for (const auto& other : others) {
      now.push_back(ThreadPlaceOf(other.get(), base));
    }
    if (SameThreads(then, now)) {
      break;
    }
    // A thread caught on its way to or from its usual wait. Let them all run
    // a moment and look again.
    Release(parts, stopped);
    if (looks >= kLoadLooks) {
      REXKRNL_WARN("GECHECK not loaded: after {} looks the game's threads were not where they "
                   "were when the checkpoint was saved",
                   looks);
      LogThreads(then, now);
      return Verdict::kBusy;
    }
    std::this_thread::sleep_for(kBetweenLooks);
  }

  rex::stream::ByteStream stream(g_kept.bytes.get(), g_kept.used);
  if (!parts.memory->RestoreCheckpoint(&stream)) {
    Release(parts, stopped);
    REXKRNL_ERROR("GECHECK not loaded: what is kept is not a checkpoint of this memory");
    g_kept.have = false;
    return Verdict::kNothingKept;
  }
  // Memory was checked as a whole before any of it changed. The two parts
  // after it were written by Save() in the same breath, so they are there.
  rex::audio::XmaDecoder* const decoder = parts.audio->xma_decoder();
  if (!parts.graphics->RestoreCheckpoint(&stream) ||
      (decoder && !decoder->RestoreCheckpoint(&stream))) {
    REXKRNL_ERROR("GECHECK loaded without its drawing or sound state: that part is not there");
  }
  std::memcpy(ctx, &g_kept.main_registers, sizeof(PPCContext));
  for (const auto& other : others) {
    for (const OtherThread& kept : g_kept.others) {
      if (kept.place.thread_id == other->thread_id()) {
        std::memcpy(other->thread_state()->context(), &kept.registers, sizeof(PPCContext));
      }
    }
  }
  // The game times a frame as "ticks now minus ticks last frame". Its clock
  // goes back with it.
  rex::chrono::Clock::RewindGuestTicks(g_kept.guest_ticks);
  g_missions.PutBack(g_kept.stage);
  ge::gyro::SettleAfterCheckpoint();
  ge::music::PutBackFromCheckpoint();
  // The game that came back knows nothing of a motor it started since.
  ge::hold::StopRumble();

  const Stopped took = {stopped.sound_ms, stopped.drawing_ms, stopped.threads_ms};
  Release(parts, stopped);
  REXKRNL_INFO(
      "GECHECK loaded: {} MB in {} ms (to stop sound {} ms, drawing {} ms, threads {} ms), on "
      "look {}, back in stage {}",
      g_kept.used >> 20, MsSince(began), took.sound_ms, took.drawing_ms, took.threads_ms, looks,
      g_kept.stage);
  return Verdict::kOk;
}

void Forget(const char* why) {
  if (g_kept.room != 0) {
    REXKRNL_INFO("GECHECK let go of {} MB: {}", g_kept.room >> 20, why);
  }
  g_kept = Checkpoint{};
}

}  // namespace

Verdict AskSave() {
  Game game;
  {
    std::lock_guard<std::mutex> lock(g_seen_lock);
    game = g_seen_game;
  }
  const Verdict verdict = MaySave(game);
  if (verdict != Verdict::kOk) {
    Tell(Ask::kSave, verdict);
    return verdict;
  }
  g_asked.store(kAskedSave, std::memory_order_release);
  return Verdict::kOk;
}

Verdict AskLoad() {
  Game game;
  Kept kept;
  {
    std::lock_guard<std::mutex> lock(g_seen_lock);
    game = g_seen_game;
    kept = g_seen_kept;
  }
  const Verdict verdict = MayLoad(game, kept);
  if (verdict != Verdict::kOk) {
    Tell(Ask::kLoad, verdict);
    return verdict;
  }
  g_asked.store(kAskedLoad, std::memory_order_release);
  return Verdict::kOk;
}

void AtFramePoint(PPCContext* ctx, uint8_t* base, bool online, bool held) {
  Game game;
  game.stage = LoadWord(base, kStageAddress);
  game.online = online;
  game.player_in_level = ge::gamestate::GetWeaponSnapshot().valid;
  g_missions.See(game.stage);
  game.missions_started = g_missions.count();

  Kept kept{g_kept.have, g_kept.missions_started};
  if (ShouldDrop(game, kept)) {
    Forget("another mission was started");
    kept = Kept{};
  }

  const uint8_t asked = TakeRequest(g_asked, held);
  if (asked != kAskedNothing) {
    const Ask ask = asked == kAskedSave ? Ask::kSave : Ask::kLoad;
    // Things may have moved on since the menu looked.
    Verdict verdict = ask == Ask::kSave ? MaySave(game) : MayLoad(game, kept);
    if (verdict == Verdict::kOk) {
      verdict = ask == Ask::kSave ? Save(ctx, base, game.stage) : Load(ctx, base);
    }
    Tell(ask, verdict);
    kept = Kept{g_kept.have, g_kept.missions_started};
    if (ask == Ask::kLoad && verdict == Verdict::kOk) {
      game.stage = g_kept.stage;
      game.player_in_level = true;
    }
  }

  std::lock_guard<std::mutex> lock(g_seen_lock);
  g_seen_game = game;
  g_seen_kept = kept;
}

}  // namespace ge::checkpoint
