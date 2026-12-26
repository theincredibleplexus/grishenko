// ge - ReXGlue Recompiled Project
//
// Making the game stand still. See ge_hold.h.

#include "ge_hold.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>

#include <rex/audio/audio_system.h>
#include <rex/chrono/clock.h>
#include <rex/cvar.h>
#include <rex/input/input.h>
#include <rex/input/input_system.h>
#include <rex/logging.h>
#include <rex/runtime.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xthread.h>
#include <rex/thread/timer_queue.h>

REXCVAR_DEFINE_BOOL(ge_pause_menu, true, "Game",
                    "Hold the game still while the settings menu is open");
REXCVAR_DEFINE_BOOL(ge_pause_away, true, "Game",
                    "Hold the game still while the app is not in front");

namespace ge::hold {
namespace {

using Clock = std::chrono::steady_clock;

std::atomic<uint32_t> g_asked{0};
std::atomic<bool> g_leaving{false};
std::atomic<bool> g_held{false};
// As the main thread last saw it. It cannot change while the game is held.
std::atomic<bool> g_online{false};
std::atomic<uint64_t> g_pad_polls{0};

// Wakes the held thread when what is asked changes. The state itself is in
// the atomics above; the mutex is only what the condition variable needs.
std::mutex g_wake_mutex;
std::condition_variable g_wake;

// The controller is read here only once nobody else has read it for this
// long. If another of the game's threads does the reading it keeps running
// and nothing is needed from here; two threads reading at once is what this
// avoids.
constexpr auto kPadQuiet = std::chrono::milliseconds(50);

State Now() {
  State s;
  s.asked = g_asked.load(std::memory_order_acquire);
  s.pause_with_menu = REXCVAR_GET(ge_pause_menu);
  s.pause_when_away = REXCVAR_GET(ge_pause_away);
  s.online = g_online.load(std::memory_order_acquire);
  s.leaving = g_leaving.load(std::memory_order_acquire);
  return s;
}

const char* Why(uint32_t asked) {
  switch (asked & (kMenu | kAway)) {
    case kMenu:
      return "menu open";
    case kAway:
      return "app not in front";
    case kMenu | kAway:
      return "menu open, app not in front";
    default:
      return "nothing asked";
  }
}

void Wake() {
  { std::lock_guard<std::mutex> lock(g_wake_mutex); }
  g_wake.notify_all();
}

rex::Runtime* RuntimeOrNull() {
  auto* kernel = rex::system::kernel_state();
  return kernel ? kernel->emulator() : nullptr;
}

rex::audio::AudioSystem* Audio() {
  auto* runtime = RuntimeOrNull();
  return runtime ? static_cast<rex::audio::AudioSystem*>(runtime->audio_system()) : nullptr;
}

rex::input::InputSystem* Input() {
  auto* runtime = RuntimeOrNull();
  return runtime ? static_cast<rex::input::InputSystem*>(runtime->input_system()) : nullptr;
}

// Reads the first controller the way the game does, for what that read does on
// the way: it publishes the buttons to the menu and watches for the menu
// button. What it returns is not wanted.
void ReadPadForMenu() {
  if (auto* input = Input()) {
    rex::input::X_INPUT_STATE state{};
    input->GetState(0, &state);
  }
}

// What is put to rest on top of the hold while the game stands still out of
// sight (RestsDeeply), so that it costs next to nothing there, and is woken
// when it comes back in sight. Android counts the processor time of an app in
// the background and, on battery, ends one that goes on using 2 per cent of a
// core or more after a quarter of an hour. A game held the ordinary way used
// more than that, most of it in things that woke up a hundred to a thousand
// times a second to find nothing to do:
//   - the game's other threads, which go on looking for work. They are kept
//     at their waits by the gate a checkpoint closes for a tenth of a second,
//     closed here for as long as the app is away. The held thread passes no
//     such wait itself, and takes no checkpoint meanwhile (TakesUpRequests),
//     so the gate is nobody else's while it is closed here.
//   - the game's timers. One that repeats every 10 ms woke the timer thread,
//     and with it every thread that waits on several things at once.
//   - the sound device, which is fed silence five hundred times a second
//     while the output is only held.
// Used by the game's main thread only.
struct RestParts {
  rex::audio::AudioSystem* audio;

  void RestThreadsAndTimers(bool rest) {
    auto& gate = rex::system::XThread::wait_gate();
    if (rest) {
      gate.Close();
    } else {
      gate.Open();
    }
    rex::thread::HoldTimerQueue(rest);
    REXKRNL_INFO(rest ? "GEHOLD resting out of sight: the game's other threads and timers "
                        "wait too"
                      : "GEHOLD back in sight: the game's other threads and timers run again");
  }

  void RestSound(bool rest) {
    if (audio) {
      audio->SetOutputAsleep(rest);
    }
  }
};

}  // namespace

// A motor left running would run for the whole pause.
void StopRumble() {
  if (auto* input = Input()) {
    rex::input::X_INPUT_VIBRATION still{};
    input->SetState(0, &still);
  }
}

void Ask(Reason reason, bool on) {
  const uint32_t before = on ? g_asked.fetch_or(reason, std::memory_order_acq_rel)
                             : g_asked.fetch_and(~static_cast<uint32_t>(reason),
                                                 std::memory_order_acq_rel);
  if (((before & reason) != 0) == on) {
    return;
  }
  const uint32_t after = on ? (before | reason) : (before & ~static_cast<uint32_t>(reason));
  REXKRNL_INFO("GEHOLD asked: {}", Why(after));
  Wake();
}

bool IsHeld() {
  return g_held.load(std::memory_order_acquire);
}

Caption MenuCaption() {
  return CaptionFor(Now(), IsHeld());
}

bool MenuOnLeavingNow() {
  return MenuOnLeaving(Now());
}

void ReleaseForExit() {
  if (!g_leaving.exchange(true, std::memory_order_acq_rel)) {
    Wake();
  }
}

void NotePadPoll() {
  g_pad_polls.fetch_add(1, std::memory_order_relaxed);
}

bool AtFramePoint(bool online, const std::function<void()>& while_held) {
  g_online.store(online, std::memory_order_release);
  if (!ShouldHold(Now())) {
    return false;
  }

  const auto began = Clock::now();
  const uint32_t asked = g_asked.load(std::memory_order_acquire);
  auto* audio = Audio();
  rex::chrono::Clock::HoldGuestTicks(true);
  const uint64_t ticks_held_at = rex::chrono::Clock::QueryGuestTickCount();
  if (audio) {
    audio->SetOutputHeld(true);
  }
  StopRumble();
  g_held.store(true, std::memory_order_release);
  REXKRNL_INFO("GEHOLD game held ({})", Why(asked));

  uint64_t polls_seen = g_pad_polls.load(std::memory_order_relaxed);
  auto last_read_by_others = Clock::now();
  uint32_t pad_reads = 0;
  RestParts rest_parts{audio};
  DeepRestOf<RestParts> rest(rest_parts);
  bool was_deep = false;
  auto deep_since = Clock::now();
  {
    std::unique_lock<std::mutex> lock(g_wake_mutex);
    for (;;) {
      // What is asked is read with the mutex held, as Wake() expects: a
      // change after this is a wake-up the wait below cannot miss.
      const State state = Now();
      if (!ShouldHold(state)) {
        break;
      }
      const bool deep = RestsDeeply(state);
      if (deep && !was_deep) {
        deep_since = Clock::now();
      }
      was_deep = deep;
      // Capped: the game can stay out of sight for longer than an int holds.
      const auto deep_for = std::min<std::chrono::milliseconds>(
          std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - deep_since),
          std::chrono::hours(1));
      const bool sound = SoundRests(state, static_cast<int>(deep_for.count()));
      if (rest.Differs(deep, sound)) {
        // Not with the mutex held: it waits for other threads.
        lock.unlock();
        rest.Set(deep, sound);
        lock.lock();
        continue;  // what is asked may have changed meanwhile
      }
      g_wake.wait_for(lock, std::chrono::milliseconds(LookEveryMs(state)));
      lock.unlock();
      if (while_held && TakesUpRequests(state)) {
        while_held();
      }
      const auto now = Clock::now();
      if (PadQuietRestarts(state, g_pad_polls.load(std::memory_order_relaxed) != polls_seen)) {
        last_read_by_others = now;
      } else if (now - last_read_by_others >= kPadQuiet) {
        ReadPadForMenu();
        ++pad_reads;
      }
      polls_seen = g_pad_polls.load(std::memory_order_relaxed);
      lock.lock();
    }
  }
  rest.Set(false, false);

  g_held.store(false, std::memory_order_release);
  if (audio) {
    audio->SetOutputHeld(false);
  }
  // Read before the clock is let go: the same tick as when it stopped is the
  // evidence that the game saw no time pass.
  const uint64_t ticks_moved = rex::chrono::Clock::QueryGuestTickCount() - ticks_held_at;
  rex::chrono::Clock::HoldGuestTicks(false);
  const auto held_ms =
      std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - began).count();
  REXKRNL_INFO(
      "GEHOLD game released after {} ms: its clock moved {} ticks, controller read here {} "
      "times{}",
      held_ms, ticks_moved, pad_reads,
      g_leaving.load(std::memory_order_acquire) ? ", the game is closing" : "");
  return true;
}

}  // namespace ge::hold
