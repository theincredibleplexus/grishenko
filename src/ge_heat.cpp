// ge - ReXGlue Recompiled Project
//
// Watching the device's heat. See ge_heat.h.

#include "ge_heat.h"

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <string>
#include <thread>
#include <utility>

#include <rex/cvar.h>
#include <rex/logging.h>

#include "ge_android_shell.h"
#include "ge_heat_rules.h"

REXCVAR_DEFINE_BOOL(ge_heat_step_down, true, "GPU",
                    "GoldenEye: if the device stays hot while the game draws at more than "
                    "1280 x 720, go back to 1280 x 720 from the next start");
REXCVAR_DEFINE_INT32(ge_heat_test_status, -1, "GPU",
                     "GoldenEye (test only): pretend the device reports this heat status "
                     "(0 none to 6); -1 asks the device")
    .range(-1, 6);

namespace ge::heat {
namespace {

constexpr uint32_t kStepSeconds = 5;

std::atomic<bool> g_stopped{false};

int Scale() {
  return std::atoi(rex::cvar::GetFlagByName("resolution_scale").c_str());
}

void Run(int scale_running, std::function<void()> step_down) {
  Watch watch;
  int last_status = -2;
  for (;;) {
    std::this_thread::sleep_for(std::chrono::seconds(kStepSeconds));
    if (g_stopped.load(std::memory_order_relaxed)) {
      return;
    }
    const int pretend = REXCVAR_GET(ge_heat_test_status);
    const int status = pretend >= 0 ? pretend : ge::shell::HeatStatus();
    if (status != last_status) {
      REXKRNL_INFO("GEHEAT status {}{} (drawing at scale {})", status,
                   pretend >= 0 ? " (pretended)" : "", scale_running);
      last_status = status;
    }
    if (Step(watch, status, REXCVAR_GET(ge_heat_step_down), scale_running, Scale(),
             kStepSeconds)) {
      REXKRNL_WARN("GEHEAT hot for {} s at scale {}: going back to scale 1 from the next start",
                   kHotSeconds, scale_running);
      if (step_down && !g_stopped.load(std::memory_order_relaxed)) step_down();
    }
  }
}

}  // namespace

void Stop() { g_stopped.store(true, std::memory_order_relaxed); }

void Start(std::function<void()> step_down) {
  const int scale_running = Scale();
  std::thread(Run, scale_running, std::move(step_down)).detach();
}

}  // namespace ge::heat
