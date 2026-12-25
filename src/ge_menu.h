// ge - ReXGlue Recompiled Project
//
// In-game pause menu: a manila dossier with the sections down its left column
// and a page of rows on the right. Worked with a controller, a keyboard, a
// mouse or a finger.
//
// This class is the glue. What the menu holds is described in
// menu/ge_menu_layout.cpp, its rules are in menu/ge_menu_nav, where its parts
// sit in menu/ge_menu_metrics and how it is drawn in menu/ge_menu_view. Here
// the game's inputs are turned into menu inputs, and the menu's settings and
// actions are connected to the game.
//
// This file is yours to edit. 'rexglue migrate' will NOT overwrite it.

#pragma once

#include <rex/ui/imgui_dialog.h>

#include "ge_hold_rules.h"
#include "ge_input_map.h"
#include "menu/ge_menu_metrics.h"
#include "menu/ge_menu_nav.h"
#include "menu/ge_menu_pad.h"

#include <imgui.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

// Lifetime: created with `new` and owned by the drawer's dialog list (it is a
// rex::ui::ImGuiDialog). It self-deletes through the base Draw() close path, so
// the owner (GeApp) keeps only a non-owning pointer and relies on the
// `on_closed` callback to clear it.
class GeMenuDialog : public rex::ui::ImGuiDialog {
 public:
  // Notes the value each restart-only setting has now, as the value the game
  // started with. Call once at start-up, on the UI thread, after the settings
  // are loaded: the game can change such a setting by itself before the menu
  // is first opened, and the menu must still show that a restart is waiting.
  static void NoteStartValues();

  struct Callbacks {
    // Invoked exactly once as the dialog closes (clear owner ptr).
    std::function<void()> on_closed;
    // Invoked when the user picks "Quit game".
    std::function<void()> on_quit;
    // Live window fullscreen state (read) and a request to change it (applied
    // deferred, off the paint thread, so it never tears down the live surface).
    std::function<bool()> get_fullscreen;
    std::function<void(bool)> request_fullscreen;
    // Persist current cvar values to the config file.
    std::function<void()> persist_config;
    // Relaunch. "Restart to apply" calls this after saving, so settings that
    // are only read at startup take effect.
    std::function<void()> request_restart;
    // Per-frame perf-counter CSV recording (rex::perf). get reports whether a
    // capture is running; set(true) starts one (path chosen by the app, under
    // the user data dir), set(false) stops and flushes it.
    std::function<bool()> get_perf_csv;
    std::function<void(bool)> set_perf_csv;
    // Invoked (deferred to the UI loop by the app) after the menu changes
    // ge_fps_overlay / postfx_enabled / applies a picture style, so the app can
    // create/destroy the overlay dialogs to match. Overlay dialogs are only
    // kept alive while they draw: a registered (even invisible) UI drawer
    // pins every present to the UI thread (Presenter paint-mode selection),
    // killing the low-latency guest-thread present path.
    std::function<void()> overlays_changed;
    // What to say about the game underneath (see ge_hold_rules.h). Unset
    // means nothing: no caption is then ever shown.
    std::function<ge::hold::Caption()> pause_caption;
    // Android: close the game and ask again where the game files are.
    std::function<void()> request_change_folder;
    // Android: close the game and open the saved games screen.
    std::function<void()> request_saves;
    // Android: close the game and open the online play screen.
    std::function<void()> request_online;
    // Save the game's picture as it stands (the app does it between frames).
    std::function<void()> take_screenshot;
    // Android: pack the logs and open the share sheet.
    std::function<void()> share_logs;
    // Android: the refresh rates the screen offers, in Hz, ascending.
    std::function<std::vector<int>()> refresh_rates;
    // Whether a second screen is connected.
    std::function<bool()> has_second_screen;
    // Whether the device has a gyroscope the game can read.
    std::function<bool()> has_gyro;
    // true as the menu opens, false as it closes.
    std::function<void(bool)> menu_visible;
  };

  // opened_with: the device that opened the menu, so the hint bar starts out
  // naming the right buttons. start_page: the page of the section to open on
  // ("game"); null for the first section.
  GeMenuDialog(rex::ui::ImGuiDrawer* drawer, Callbacks callbacks, ge::menu::Device opened_with,
               const char* start_page = nullptr);
  ~GeMenuDialog() override;

  // Close from outside (the controller's menu button). Deferred to the end of
  // the current Draw(); on_closed fires then.
  void RequestClose();

  // Escape, or Android's Back: one level back; closes from the top.
  void OnBackKey();

 protected:
  void OnDraw(ImGuiIO& io) override;
  void OnClose() override;

 private:
  class Settings;
  class Actions;

  void ReadPad(double seconds);
  void ReadKeys(ImGuiIO& io);
  void ReadKeyCapture(ImGuiIO& io);
  void ReadPointer(ImGuiIO& io, const ge::menu::Metrics& metrics);
  void DrawTextField(const ge::menu::Metrics& metrics);
  ge::menu::Rect TextFieldRect(const ge::menu::Metrics& metrics) const;
  void Flash(std::string text);

  Callbacks callbacks_;
  std::unique_ptr<Settings> settings_;
  std::unique_ptr<Actions> actions_;
  std::unique_ptr<ge::menu::Menu> menu_;
  bool quit_requested_ = false;

  // Controller.
  ge::menu::PadReader pad_reader_;
  ge::inputmap::Snapshot pad_prev_{};
  std::string close_button_;       // the controller button that closes the menu, for the hint bar
  std::string close_source_;       // the same, as the input map names it; never taken as a new binding

  // Mouse or finger.
  struct Press {
    bool active = false;
    ge::menu::Hit hit;
    ImVec2 at{};
    int top = 0;         // the first row or list item in view when it went down
    bool moved = false;  // it travelled: a drag, not a tap
    int slider_row = -1;  // it went down on this row's slider track
    // What that finger turned out to be doing; nothing is changed before it is known.
    ge::menu::TrackDrag track = ge::menu::TrackDrag::kUndecided;
  };
  Press press_;
  bool ignore_pointer_until_release_ = false;
  float wheel_ = 0;

  // Typed text.
  bool text_open_ = false;
  bool text_focus_ = false;
  char text_buf_[80] = {};

  // A short message shown in place of the note.
  std::string flash_;
  double flash_left_ = 0;
  // The clock and battery at the foot of the left column. The battery and the
  // clock's style are asked of the device, so only now and then.
  bool clock_24_ = true;
  int battery_raw_ = -1;
  double status_wait_ = 0;  // seconds until the device is asked again
};
