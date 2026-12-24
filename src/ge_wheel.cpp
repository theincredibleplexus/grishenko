// ge - ReXGlue Recompiled Project
//
// The weapon wheel at work. See ge_wheel.h.

#include "ge_wheel.h"

#include <algorithm>
#include <chrono>
#include <mutex>
#include <string>
#include <utility>

#include <rex/cvar.h>
#include <rex/logging.h>

#include "ge_gamestate.h"
#include "ge_weapon_names.h"

REXCVAR_DEFINE_BOOL(ge_weapon_wheel, true, "Input",
                    "Holding the weapon button shows the carried weapons in a wheel to choose from");

// For checking the drawing with more weapons than a test run has picked up.
// The game still only switches to what is really carried.
REXCVAR_DEFINE_INT32(ge_weapon_wheel_demo, 0, "Debug",
                     "Draw the weapon wheel as if this many weapons were carried (0 = off)");

namespace ge::wheel {
namespace {

// The game's thread steps the wheel; the screen's thread reads the view and
// may close it. Held for a few stores at a time.
std::mutex g_mutex;
Wheel g_wheel;
Places g_places;  // as they were when the wheel opened, while it is open
View g_view;
bool g_busy = false;  // a press is being followed, or the wheel is open
std::function<void()> g_on_change;

std::string NameOf(const Places& places, int place) {
  return place >= 0 && place < places.count ? WeaponLabel(places.ids[place]) : "nothing known";
}

}  // namespace

uint32_t NowMs() {
  static const auto start = std::chrono::steady_clock::now();
  return static_cast<uint32_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                   std::chrono::steady_clock::now() - start)
                                   .count());
}

Out OnPad(const Pad& pad, bool (*in_play)(void* context), void* context) {
  In in;
  in.now_ms = NowMs();
  in.button = pad.button;
  in.stick_x = pad.stick_x;
  in.stick_y = pad.stick_y;
  in.dpad = pad.dpad;

  std::unique_lock lock(g_mutex);
  if (pad.button || g_busy) {
    // Only now is anything read from the game: most readings of the
    // controller have the button up and nothing in progress.
    const gamestate::WeaponSnapshot snap = gamestate::GetWeaponSnapshot();
    if (!g_wheel.open()) {
      g_places = snap.valid ? Arrange(snap.held_ids, snap.held_count) : Places{};
      const int demo = std::min<int>(REXCVAR_GET(ge_weapon_wheel_demo), kMaxPlaces - 1);
      if (snap.valid && demo > 0) {
        g_places = Places{};
        for (int id = 1; id <= demo; ++id) {
          g_places.ids[g_places.count++] = static_cast<uint8_t>(id);
        }
      }
    }
    in.count = g_places.count;
    in.in_hand = snap.valid ? g_places.Find(snap.equipped_id) : -1;
    // Two weapons at least: with one there is nothing to choose.
    in.can_open = REXCVAR_GET(ge_weapon_wheel) && snap.valid && g_places.count >= 2 &&
                  in_play != nullptr && in_play(context);
  }

  const Out out = g_wheel.Step(in);
  g_busy = !g_wheel.idle();

  if (out.chosen >= 0 && out.chosen < g_places.count) {
    const int id = g_places.ids[out.chosen];
    gamestate::RequestEquipWeapon(id);
    REXKRNL_INFO("GEWHEEL chose {} (weapon {}, place {} of {})", WeaponLabel(id), id,
                 out.chosen + 1, g_places.count);
  }

  const bool was_open = g_view.open;
  if (out.open || was_open) {
    g_view.open = out.open;
    g_view.places = g_places;
    g_view.pointed = out.pointed;
    g_view.in_hand = in.in_hand;
    g_view.seen_ms = in.now_ms;
    if (out.open && !was_open) {
      g_view.opened_ms = in.now_ms;
    }
  }
  if (out.open == was_open) {
    return out;
  }
  const std::function<void()> on_change = g_on_change;
  const int count = g_places.count;
  const std::string in_hand = NameOf(g_places, in.in_hand);
  lock.unlock();

  if (out.open) {
    REXKRNL_INFO("GEWHEEL opened: {} to choose from, {} in hand", count, in_hand);
  } else {
    REXKRNL_INFO("GEWHEEL closed");
  }
  if (on_change) {
    on_change();
  }
  return out;
}

View GetView() {
  std::lock_guard lock(g_mutex);
  return g_view;
}

void Close() {
  std::function<void()> on_change;
  {
    std::lock_guard lock(g_mutex);
    g_wheel.Cancel();
    if (!g_view.open) {
      return;
    }
    g_view.open = false;
    on_change = g_on_change;
  }
  REXKRNL_INFO("GEWHEEL closed from outside");
  if (on_change) {
    on_change();
  }
}

void SetChangeHandler(std::function<void()> on_change) {
  std::lock_guard lock(g_mutex);
  g_on_change = std::move(on_change);
}

}  // namespace ge::wheel
