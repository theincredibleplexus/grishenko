// ge - ReXGlue Recompiled Project
//
// Gyro aiming: reading the device's gyroscope on Android. See ge_gyro.h.
//
// A thread of its own waits on the sensors. They are switched on only while
// gyro aiming is set on and the game is running (not paused, not left), so a
// player who does not use it pays nothing, and one who does stops paying when
// the menu is up or the app is away.

#include "ge_gyro.h"

#include <android/looper.h>
#include <android/sensor.h>

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <mutex>
#include <string>
#include <thread>

#include <rex/logging.h>

#include "ge_android_shell.h"
#include "ge_hold.h"

namespace ge::gyro {
namespace {

constexpr int kQueueId = 1;
constexpr int kGyroPeriodUs = 5000;      // 200 readings a second
constexpr int kGravityPeriodUs = 20000;  // which way is up changes slowly

std::atomic<bool> g_started{false};
std::atomic<bool> g_available{false};

std::mutex g_mutex;
Turn g_turned;  // since the game last took it

// The name Android knows this app's process by, which is the package's.
std::string PackageName() {
  std::string name;
  if (std::FILE* file = std::fopen("/proc/self/cmdline", "r")) {
    char text[256] = {};
    const size_t got = std::fread(text, 1, sizeof(text) - 1, file);
    std::fclose(file);
    name.assign(text, strnlen(text, got));
  }
  return name;
}

void Read() {
  ALooper* looper = ALooper_prepare(ALOOPER_PREPARE_ALLOW_NON_CALLBACKS);
  const std::string package = PackageName();
  ASensorManager* manager = ASensorManager_getInstanceForPackage(package.c_str());
  const ASensor* gyro =
      manager ? ASensorManager_getDefaultSensor(manager, ASENSOR_TYPE_GYROSCOPE) : nullptr;
  const ASensor* gravity =
      manager ? ASensorManager_getDefaultSensor(manager, ASENSOR_TYPE_GRAVITY) : nullptr;
  ASensorEventQueue* queue =
      gyro ? ASensorManager_createEventQueue(manager, looper, kQueueId, nullptr, nullptr) : nullptr;
  if (!queue) {
    REXKRNL_INFO("GEGYRO this device has no gyroscope to read");
    return;
  }
  REXKRNL_INFO("GEGYRO found '{}'; which way is up: {}", ASensor_getName(gyro),
               gravity ? ASensor_getName(gravity) : "not known here");
  g_available.store(true, std::memory_order_release);

  using Clock = std::chrono::steady_clock;
  bool reading = false;
  Vec3 up;
  int rotation = 0;
  int64_t last_ns = 0;
  Clock::time_point rotation_asked{};
  // For one line in the log each time the reading stops.
  int readings = 0;
  int at_rest = 0;
  Turn total;
  Clock::time_point since{};

  for (;;) {
    const bool want = detail::WantedWhenLastAsked() && !hold::IsHeld();
    if (want && !reading) {
      ASensorEventQueue_enableSensor(queue, gyro);
      ASensorEventQueue_setEventRate(queue, gyro, kGyroPeriodUs);
      if (gravity) {
        ASensorEventQueue_enableSensor(queue, gravity);
        ASensorEventQueue_setEventRate(queue, gravity, kGravityPeriodUs);
      }
      reading = true;
      last_ns = 0;
      readings = 0;
      at_rest = 0;
      total = {};
      since = Clock::now();
      rotation_asked = {};
      REXKRNL_INFO("GEGYRO reading");
    } else if (!want && reading) {
      ASensorEventQueue_disableSensor(queue, gyro);
      if (gravity) {
        ASensorEventQueue_disableSensor(queue, gravity);
      }
      reading = false;
      const double seconds = std::chrono::duration<double>(Clock::now() - since).count();
      REXKRNL_INFO("GEGYRO stopped after {:.1f} s: {} readings, {} of them at rest; turned "
                   "{:.1f} right and {:.1f} down in all; up=({:.1f},{:.1f},{:.1f}) picture "
                   "turned {} quarter(s)",
                   seconds, readings, at_rest, total.right_deg, total.down_deg, up.x, up.y, up.z,
                   rotation);
      std::lock_guard<std::mutex> lock(g_mutex);
      g_turned = {};
    }

    if (reading && Clock::now() - rotation_asked > std::chrono::seconds(2)) {
      rotation_asked = Clock::now();
      rotation = shell::ScreenRotation();
    }

    if (ALooper_pollOnce(reading ? 100 : 400, nullptr, nullptr, nullptr) != kQueueId) {
      continue;
    }
    ASensorEvent events[32];
    for (;;) {
      const ssize_t count = ASensorEventQueue_getEvents(queue, events, 32);
      if (count <= 0) {
        break;
      }
      if (!reading) {
        continue;  // what was still on its way when the sensors were switched off
      }
      for (ssize_t i = 0; i < count; ++i) {
        const ASensorEvent& event = events[i];
        const Vec3 value{event.data[0], event.data[1], event.data[2]};
        if (event.type == ASENSOR_TYPE_GRAVITY) {
          up = value;
          continue;
        }
        if (event.type != ASENSOR_TYPE_GYROSCOPE) {
          continue;
        }
        const float dt_s =
            last_ns != 0 ? static_cast<float>(event.timestamp - last_ns) * 1e-9f : 0.0f;
        last_ns = event.timestamp;
        const Turn turn = TurnFor(value, up, rotation, dt_s);
        ++readings;
        if (turn.right_deg == 0.0f && turn.down_deg == 0.0f) {
          ++at_rest;
          continue;
        }
        total.right_deg += turn.right_deg;
        total.down_deg += turn.down_deg;
        std::lock_guard<std::mutex> lock(g_mutex);
        g_turned.right_deg += turn.right_deg;
        g_turned.down_deg += turn.down_deg;
      }
    }
  }
}

}  // namespace

void Start() {
  if (g_started.exchange(true)) {
    return;
  }
  std::thread(Read).detach();
}

bool Available() {
  return g_available.load(std::memory_order_acquire);
}

Turn detail::FromSensor() {
  std::lock_guard<std::mutex> lock(g_mutex);
  const Turn turned = g_turned;
  g_turned = {};
  return turned;
}

}  // namespace ge::gyro
