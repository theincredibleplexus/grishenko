// ge - ReXGlue Recompiled Project
//
// Resting while the game waits for the picture. See ge_gpu_wait.h.

#include "ge_gpu_wait.h"

#include <atomic>
#include <chrono>

#include <rex/cvar.h>
#include <rex/logging.h>

#include "ge_gpu_wait_rules.h"

#ifdef _WIN32
#include <windows.h>
#include <timeapi.h>
#pragma comment(lib, "winmm.lib")
#else
#include <time.h>
#endif

REXCVAR_DEFINE_BOOL(ge_calm_wait, true, "GPU",
                    "GoldenEye: while the game waits for the picture, rest between looks "
                    "instead of keeping a processor core fully busy (less heat, same picture)");
REXCVAR_DEFINE_INT32(ge_calm_wait_us, 200, "GPU",
                     "GoldenEye: length of one rest while waiting for the picture, in "
                     "microseconds")
    .range(50, 2000);
REXCVAR_DEFINE_BOOL(ge_fine_timer, true, "GPU",
                    "GoldenEye (Windows): ask for the 1 ms timer so the picture's pacing "
                    "does not sleep in 15.6 ms steps");

namespace ge::gpuwait {
namespace {

std::atomic<bool> g_trusted{true};
std::atomic<bool> g_said{false};

void SleepMicros(uint32_t us) {
#ifdef _WIN32
  // A timer that can do better than the 1 ms tick (Windows 10 1803 on).
  thread_local HANDLE timer =
      CreateWaitableTimerExW(nullptr, nullptr, 0x00000002 /* high resolution */, TIMER_ALL_ACCESS);
  if (timer) {
    LARGE_INTEGER due;
    due.QuadPart = -static_cast<LONGLONG>(us) * 10;
    if (SetWaitableTimerEx(timer, &due, 0, nullptr, nullptr, nullptr, 0)) {
      WaitForSingleObject(timer, INFINITE);
      return;
    }
  }
  ::Sleep(1);
#else
  timespec ts{0, static_cast<long>(us) * 1000L};
  clock_nanosleep(CLOCK_MONOTONIC, 0, &ts, nullptr);
#endif
}

}  // namespace

void Start() {
#ifdef _WIN32
  if (REXCVAR_GET(ge_fine_timer)) {
    const bool got = timeBeginPeriod(1) == TIMERR_NOERROR;
    REXKRNL_INFO("GEPACE timer: 1 ms {}", got ? "asked of Windows" : "refused by Windows");
  } else {
    REXKRNL_INFO("GEPACE timer: left as Windows has it");
  }
#endif
}

bool Calm(uint32_t frames_drawn) {
  return CalmNow(REXCVAR_GET(ge_calm_wait), frames_drawn,
                 g_trusted.load(std::memory_order_relaxed));
}

void RestOnce() {
  using Steady = std::chrono::steady_clock;
  const uint32_t us = RestMicros(REXCVAR_GET(ge_calm_wait_us));
  if (!g_said.exchange(true, std::memory_order_relaxed)) {
    REXKRNL_INFO("GEPACE waits for the picture rest between looks: {} us at a time", us);
  }

  const Steady::time_point before = Steady::now();
  SleepMicros(us);
  const int64_t took_us =
      std::chrono::duration_cast<std::chrono::microseconds>(Steady::now() - before).count();

  thread_local Trust trust;
  const uint32_t asked_ticks = us * kTicksPerMs / 1000u;
  const uint32_t took_ticks = static_cast<uint32_t>(
      took_us < 0 ? 0 : (took_us > 1000000 ? 1000000 : took_us) * kTicksPerMs / 1000);
  if (NoteSleep(trust, asked_ticks, took_ticks)) {
    g_trusted.store(false, std::memory_order_relaxed);
    REXKRNL_WARN(
        "GEPACE resting is off until the next start: {} sleeps in a row came back late "
        "(the last took {} us for {} asked)",
        kLateInARow, took_us, us);
  }
}

}  // namespace ge::gpuwait
