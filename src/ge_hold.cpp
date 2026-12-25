// ge - ReXGlue Recompiled Project
//
// Making the game stand still. See ge_hold.h.

#include "ge_hold.h"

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

// How often the held thread looks up. Also the longest the game stays held
// after it is let go, and how often the controller is read for the menu.
constexpr auto kLook = std::chrono::milliseconds(8);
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
  {
    std::unique_lock<std::mutex> lock(g_wake_mutex);
    while (ShouldHold(Now())) {
      g_wake.wait_for(lock, kLook);
      lock.unlock();
      if (while_held) {
        while_held();
      }
      const auto now = Clock::now();
      if (g_pad_polls.load(std::memory_order_relaxed) != polls_seen) {
        last_read_by_others = now;
      } else if (now - last_read_by_others >= kPadQuiet) {
        ReadPadForMenu();
        ++pad_reads;
      }
      polls_seen = g_pad_polls.load(std::memory_order_relaxed);
      lock.lock();
    }
  }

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
