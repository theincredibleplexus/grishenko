// ge - ReXGlue Recompiled Project
//
// In-game pause menu: the glue between the game and the menu. See ge_menu.h.

#include "ge_menu.h"

#include "ge_android_shell.h"
#include "ge_checkpoint.h"
#include "ge_clock.h"
#include "ge_fps.h"
#include "ge_postfx.h"
#include "menu/ge_menu_assets.h"
#include "menu/ge_menu_view.h"

#include <rex/cvar.h>
#include <rex/logging/macros.h>
#include <rex/ui/keybinds.h>  // VirtualKeyToString (key rebinding)
#include <rex/ui/virtual_key.h>

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <string_view>
#include <vector>

REXCVAR_DEFINE_INT32(ge_test_battery, -1, "UI",
                     "GoldenEye (test only): pretend the battery reads this (percent, plus 1000 "
                     "while charging); -1 asks the device")
    .range(-1, 1100);

namespace {

using ge::menu::Device;
using ge::menu::Hit;
using ge::menu::Input;
using ge::menu::Menu;
using ge::menu::Metrics;
using ge::menu::Rect;

// Map an ImGui key to a Windows virtual-key code (== rex VirtualKey value).
int ImGuiKeyToVk(ImGuiKey k) {
  if (k >= ImGuiKey_A && k <= ImGuiKey_Z) return 'A' + (k - ImGuiKey_A);
  if (k >= ImGuiKey_0 && k <= ImGuiKey_9) return '0' + (k - ImGuiKey_0);
  if (k >= ImGuiKey_Keypad0 && k <= ImGuiKey_Keypad9) return 0x60 + (k - ImGuiKey_Keypad0);
  if (k >= ImGuiKey_F1 && k <= ImGuiKey_F12) return 0x70 + (k - ImGuiKey_F1);
  switch (k) {
    case ImGuiKey_Space: return 0x20;
    case ImGuiKey_Enter: return 0x0D;
    case ImGuiKey_Tab: return 0x09;
    case ImGuiKey_Backspace: return 0x08;
    case ImGuiKey_Delete: return 0x2E;
    case ImGuiKey_Insert: return 0x2D;
    case ImGuiKey_Home: return 0x24;
    case ImGuiKey_End: return 0x23;
    case ImGuiKey_PageUp: return 0x21;
    case ImGuiKey_PageDown: return 0x22;
    case ImGuiKey_LeftArrow: return 0x25;
    case ImGuiKey_RightArrow: return 0x27;
    case ImGuiKey_UpArrow: return 0x26;
    case ImGuiKey_DownArrow: return 0x28;
    case ImGuiKey_LeftShift:
    case ImGuiKey_RightShift: return 0x10;
    case ImGuiKey_LeftCtrl:
    case ImGuiKey_RightCtrl: return 0x11;
    case ImGuiKey_LeftAlt:
    case ImGuiKey_RightAlt: return 0x12;
    case ImGuiKey_GraveAccent: return 0xC0;
    case ImGuiKey_Minus: return 0xBD;
    case ImGuiKey_Equal: return 0xBB;
    case ImGuiKey_Comma: return 0xBC;
    case ImGuiKey_Period: return 0xBE;
    case ImGuiKey_Semicolon: return 0xBA;
    case ImGuiKey_Slash: return 0xBF;
    case ImGuiKey_Backslash: return 0xDC;
    case ImGuiKey_LeftBracket: return 0xDB;
    case ImGuiKey_RightBracket: return 0xDD;
    case ImGuiKey_Apostrophe: return 0xDE;
    case ImGuiKey_CapsLock: return 0x14;
    case ImGuiKey_KeypadEnter: return 0x0D;
    case ImGuiKey_KeypadAdd: return 0x6B;
    case ImGuiKey_KeypadSubtract: return 0x6D;
    case ImGuiKey_KeypadMultiply: return 0x6A;
    case ImGuiKey_KeypadDivide: return 0x6F;
    default: return 0;
  }
}

// The value each setting had when the menu first saw it in this run of the
// game. A setting that only takes effect at startup is "waiting for a
// restart" while it differs from this. Kept for the life of the program, so
// it outlasts any one opening of the menu.
std::map<std::string, std::string, std::less<>>& StartValues() {
  static std::map<std::string, std::string, std::less<>> values;
  return values;
}

// The settings the menu has rows for that this build of the game does not
// have. Such a row would do nothing, so the menu leaves it out; each is named
// in the log once. (The engine this game is built on comes in more than one
// version, and they do not all have the same settings.)
const std::vector<std::string>& MissingSettings(const ge::menu::Layout& layout, bool android) {
  static std::vector<std::string> missing;
  static bool done = false;
  if (done) {
    return missing;
  }
  done = true;
  const uint8_t platform = android ? ge::menu::kAndroid : ge::menu::kDesktop;
  const auto check = [](const char* name, const char* row) {
    if (name == nullptr || name[0] == '@' || rex::cvar::GetFlagInfo(name) != nullptr ||
        std::find(missing.begin(), missing.end(), name) != missing.end()) {
      return;
    }
    missing.emplace_back(name);
    REXKRNL_WARN("GEMENU row {} left out: this build has no setting called {}", row, name);
  };
  for (const ge::menu::Page& page : layout.pages) {
    for (const ge::menu::Row& row : page.rows) {
      if ((row.show & platform) == 0) {
        continue;  // not shown here anyway
      }
      check(row.setting, row.id);
      for (const ge::menu::Option& option : row.options) {
        for (const ge::menu::Assign& assign : option.set) {
          check(assign.name, row.id);
        }
      }
    }
  }
  REXKRNL_INFO("GEMENU settings check: {} missing", missing.size());
  return missing;
}

constexpr Device kBackKeyDevice =
#if defined(__ANDROID__)
    Device::kTouch;  // the system Back button or gesture
#else
    Device::kKeyboard;  // Escape
#endif

}  // namespace

void GeMenuDialog::NoteStartValues() {
  auto& values = StartValues();
  for (const std::string& name : ge::menu::RestartSettings(ge::menu::DefaultLayout())) {
    if (name.empty() || name[0] == '@') {
      continue;  // given its meaning by the menu, not a setting of the game's
    }
    values.emplace(name, rex::cvar::GetFlagByName(name));
  }
}

// --- the menu's settings, connected to the game's -----------------------------

class GeMenuDialog::Settings final : public ge::menu::SettingsPort {
 public:
  explicit Settings(GeMenuDialog* owner) : owner_(owner) {}

  std::string Get(std::string_view name) override {
    const Callbacks& cb = owner_->callbacks_;
    if (name == "fullscreen" && cb.get_fullscreen) {
      return cb.get_fullscreen() ? "true" : "false";
    }
    if (name == "@perf_file") {
      return cb.get_perf_csv && cb.get_perf_csv() ? "true" : "false";
    }
    if (name == "@picture_style") {
      const int style = ge::CurrentPostFxPreset();
      return style < 0 ? std::string() : std::to_string(style);
    }
    if (name.empty() || name[0] == '@') {
      return {};
    }
    return rex::cvar::GetFlagByName(name);
  }

  std::string StartValue(std::string_view name) override {
    auto& values = StartValues();
    auto it = values.find(name);
    if (it == values.end()) {
      it = values.emplace(std::string(name), Get(name)).first;
    }
    return it->second;
  }

  void Set(std::string_view name, std::string_view value) override {
    const Callbacks& cb = owner_->callbacks_;
    if (name == "fullscreen") {
      // The app sets the setting, saves it and changes the window between frames.
      if (cb.request_fullscreen) cb.request_fullscreen(value == "true");
      return;
    }
    if (name == "@perf_file") {
      if (cb.set_perf_csv) cb.set_perf_csv(value == "true");
      return;
    }
    if (name == "@picture_style") {
      ge::ApplyPostFxPreset(std::atoi(std::string(value).c_str()));  // turns the adjustments on or off too
      if (cb.overlays_changed) cb.overlays_changed();
      return;
    }
    if (name.empty() || name[0] == '@') {
      return;
    }
    if (!rex::cvar::SetFlagByName(name, value)) {
      REXKRNL_WARN("GEMENU the game refused {}={}", name, value);
      return;
    }
    if ((name == "ge_fps_overlay" || name == "postfx_enabled") && cb.overlays_changed) {
      cb.overlays_changed();
    }
  }

  void Save() override {
    if (owner_->callbacks_.persist_config) owner_->callbacks_.persist_config();
  }

 private:
  GeMenuDialog* owner_;
};

class GeMenuDialog::Actions final : public ge::menu::ActionsPort {
 public:
  explicit Actions(GeMenuDialog* owner) : owner_(owner) {}

  void Do(ge::menu::ActionId id) override {
    using ge::menu::ActionId;
    const Callbacks& cb = owner_->callbacks_;
    const auto save = [&cb] {
      if (cb.persist_config) cb.persist_config();
    };
    switch (id) {
      case ActionId::kNone:
        break;
      case ActionId::kResume:
        owner_->RequestClose();
        break;
      case ActionId::kQuit:
        owner_->quit_requested_ = true;
        owner_->RequestClose();
        break;
      case ActionId::kRestart:
        save();
        if (cb.request_restart) cb.request_restart();
        break;
      case ActionId::kSaveLook:
        save();
        owner_->Flash("Look saved.");
        break;
      case ActionId::kResetLook:
        ge::ResetPostFx();
        save();
        if (cb.overlays_changed) cb.overlays_changed();
        owner_->Flash("Look reset.");
        break;
      case ActionId::kResetBenchmark:
        ge::FpsReset();
        owner_->Flash("Benchmark started again.");
        break;
      case ActionId::kResetPad:
        for (size_t i = 0; i < ge::inputmap::kDestCount; ++i) {
          rex::cvar::ResetToDefault(ge::inputmap::DestCvar(static_cast<ge::inputmap::Dest>(i)));
        }
        save();
        owner_->Flash("Every button is back where it started.");
        break;
      case ActionId::kChangeFolder:
        save();
        if (cb.request_change_folder) cb.request_change_folder();
        break;
      case ActionId::kSaves:
        save();
        if (cb.request_saves) cb.request_saves();
        break;
      case ActionId::kScreenshot:
        if (cb.take_screenshot) cb.take_screenshot();
        break;
      case ActionId::kShareLogs:
        if (cb.share_logs) cb.share_logs();
        break;
      case ActionId::kSaveCheckpoint:
        // Saved with the menu still up; the line under the rows says so.
        ge::checkpoint::AskSave();
        break;
      case ActionId::kLoadCheckpoint:
        // Loaded as the menu closes. If there is none to load the menu stays,
        // with the reason under its rows.
        if (ge::checkpoint::AskLoad() == ge::checkpoint::Verdict::kOk) {
          owner_->RequestClose();
        }
        break;
    }
  }

  void AssignPad(std::string_view setting, std::string_view source) override {
    ge::inputmap::Source parsed = ge::inputmap::Source::kNone;
    if (!ge::inputmap::ParseSource(source, parsed) || parsed == ge::inputmap::Source::kNone) {
      return;
    }
    for (size_t i = 0; i < ge::inputmap::kDestCount; ++i) {
      const auto dest = static_cast<ge::inputmap::Dest>(i);
      if (setting == ge::inputmap::DestCvar(dest)) {
        // Assign, not a bare write of the setting: it swaps the button out of
        // its old place, so one press cannot drive two of the game's controls.
        ge::inputmap::Assign(dest, parsed);
        if (owner_->callbacks_.persist_config) owner_->callbacks_.persist_config();
        return;
      }
    }
  }

 private:
  GeMenuDialog* owner_;
};

// --- the dialog -----------------------------------------------------------------

GeMenuDialog::GeMenuDialog(rex::ui::ImGuiDrawer* drawer, Callbacks callbacks,
                           ge::menu::Device opened_with, const char* start_page)
    : rex::ui::ImGuiDialog(drawer), callbacks_(std::move(callbacks)) {
  settings_ = std::make_unique<Settings>(this);
  actions_ = std::make_unique<Actions>(this);

  ge::menu::Env env;
#if defined(__ANDROID__)
  env.android = true;
#endif
  env.second_screen = callbacks_.has_second_screen && callbacks_.has_second_screen();
  env.gyro = callbacks_.has_gyro && callbacks_.has_gyro();
  if (callbacks_.refresh_rates) {
    env.refresh_rates = callbacks_.refresh_rates();
  }
  for (int i = 0; i < ge::PostFxPresetCount(); ++i) {
    env.picture_styles.emplace_back(ge::PostFxPresetName(i));
  }
  const ge::menu::Layout& layout = ge::menu::DefaultLayout();
  env.missing_settings = MissingSettings(layout, env.android);
  menu_ = std::make_unique<Menu>(layout, std::move(env), *settings_, *actions_);
  menu_->NoteDevice(opened_with);
  if (start_page != nullptr) {
    for (size_t i = 0; i < layout.sections.size(); ++i) {
      if (std::string_view(layout.sections[i].page) == start_page) {
        menu_->SelectSection(static_cast<int>(i), opened_with);
        break;
      }
    }
  }
  // Notes the starting value of every setting that needs a restart.
  (void)menu_->restart_pending();

  // Whatever is held as the menu opens (the button that opened it) is not a
  // press in the menu.
  pad_reader_.Reset();
  pad_prev_ = ge::inputmap::LastPhysical();

  // The controller button that opens and closes the menu, for the hint bar.
  // A combination of buttons is named as it is set.
  close_source_ = rex::cvar::GetFlagByName("ge_pad_menu_chord");
  if (close_source_.find('+') == std::string::npos) {
    close_button_ = ge::menu::PadButtonLabel(close_source_);
    if (close_source_.empty()) close_button_.clear();
  } else {
    close_button_ = close_source_;
    std::transform(close_button_.begin(), close_button_.end(), close_button_.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    close_source_.clear();
  }

  if (callbacks_.menu_visible) callbacks_.menu_visible(true);
}

GeMenuDialog::~GeMenuDialog() {
  if (menu_) menu_->ReleaseSlider();  // a slider let go of by the menu closing is still saved
}

void GeMenuDialog::RequestClose() { Close(); }

void GeMenuDialog::OnBackKey() {
  menu_->Handle(Input::kBack, kBackKeyDevice);
  if (menu_->close_requested()) RequestClose();
}

void GeMenuDialog::OnClose() {
  menu_->ReleaseSlider();
  if (callbacks_.menu_visible) callbacks_.menu_visible(false);
  if (callbacks_.on_closed) callbacks_.on_closed();
  if (quit_requested_ && callbacks_.on_quit) callbacks_.on_quit();
}

void GeMenuDialog::Flash(std::string text) {
  flash_ = std::move(text);
  flash_left_ = 2.5;
}

void GeMenuDialog::OnDraw(ImGuiIO& io) {
  const Metrics metrics = ge::menu::ComputeMetrics(io.DisplaySize.x, io.DisplaySize.y);
  if (metrics.u <= 0) {
    return;
  }

  // One window over the whole screen: it takes the pointer, so nothing behind
  // the menu is clicked through it, and everything is drawn into it by hand.
  ImGui::SetNextWindowPos(ImVec2(0, 0));
  ImGui::SetNextWindowSize(io.DisplaySize);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
  const ImGuiWindowFlags flags =
      ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
      ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoScrollWithMouse;
  if (ImGui::Begin("##ge_pause_menu", nullptr, flags)) {
    const double seconds = io.DeltaTime;
    menu_->Tick(seconds);
    if (flash_left_ > 0) {
      flash_left_ -= seconds;
      if (flash_left_ <= 0) flash_.clear();
    }

    // A key being waited for is looked for first, and only if the wait began
    // on an earlier frame: the Enter or click that chose the row is not the
    // answer to it. Nothing else reads the keyboard or pointer on that frame.
    const bool waiting_for_key = menu_->mode() == Menu::Mode::kCaptureKey;
    if (waiting_for_key) {
      ReadKeyCapture(io);
    }
    ReadPad(seconds);
    if (!waiting_for_key) {
      if (menu_->mode() != Menu::Mode::kText) {
        ReadKeys(io);
      }
      ReadPointer(io, metrics);
    }

    ge::menu::ViewState state;
    state.caption =
        callbacks_.pause_caption ? callbacks_.pause_caption() : ge::hold::Caption::kNone;
    state.flash = flash_;
    state.close_button = close_button_;
    status_wait_ -= seconds;
    if (status_wait_ <= 0) {
      status_wait_ = 20;
      clock_24_ = ge::clock::TwentyFourHour();
      const int pretend = REXCVAR_GET(ge_test_battery);
      battery_raw_ = pretend >= 0 ? pretend : ge::shell::BatteryStatus();
    }
    const ge::clock::Time now = ge::clock::Local();
    state.clock = ge::menu::ClockFor(now.hour, now.minute, clock_24_);
    state.battery = ge::menu::BatteryFor(battery_raw_);
    ge::menu::DrawMenu(ImGui::GetWindowDrawList(), *menu_, metrics, ge::menu::GetFonts(),
                       ge::menu::GetLogo(), state);

    if (menu_->mode() == Menu::Mode::kText) {
      DrawTextField(metrics);
    } else {
      text_open_ = false;
    }
  }
  ImGui::End();
  ImGui::PopStyleVar(2);

  if (menu_->close_requested()) RequestClose();
}

// Reads the physical pad (before any remapping, published by ge::inputmap).
// On a handheld this may be the only input there is.
void GeMenuDialog::ReadPad(double seconds) {
  using ge::inputmap::Snapshot;
  using ge::inputmap::Source;
  const Snapshot pad = ge::inputmap::LastPhysical();

  if (menu_->mode() == Menu::Mode::kCapturePad) {
    // What went down since the last frame. A single sample is not enough: the
    // press that chose the row is still down on the frame after.
    Snapshot fresh;
    fresh.buttons = static_cast<uint16_t>(pad.buttons & ~pad_prev_.buttons);
    Snapshot before_left;
    before_left.left_trigger = pad_prev_.left_trigger;
    if (ge::inputmap::HeldSource(before_left) == Source::kNone) {
      fresh.left_trigger = pad.left_trigger;
    }
    Snapshot before_right;
    before_right.right_trigger = pad_prev_.right_trigger;
    if (ge::inputmap::HeldSource(before_right) == Source::kNone) {
      fresh.right_trigger = pad.right_trigger;
    }
    const Source pressed = ge::inputmap::HeldSource(fresh);
    if (pressed != Source::kNone) {
      const std::string_view name = ge::inputmap::SourceName(pressed);
      if (!close_source_.empty() && name == close_source_) {
        // The menu button closes the menu; it is not taken as the answer.
        menu_->Handle(Input::kBack, Device::kTouch);
      } else {
        menu_->CapturePad(name);
      }
    }
    // Whatever is held when the wait ends is not a press in the menu.
    pad_reader_.Reset();
  } else {
    ge::menu::PadSample sample;
    sample.buttons = pad.buttons;
    sample.lx = pad.left_x;
    sample.ly = pad.left_y;
    for (const Input input : pad_reader_.Update(sample, seconds)) {
      menu_->Handle(input, Device::kPad);
    }
  }
  pad_prev_ = pad;
}

// Escape is not read here: it arrives through OnBackKey, the same way
// Android's Back does.
void GeMenuDialog::ReadKeys(ImGuiIO& io) {
  const auto send = [this](Input input) { menu_->Handle(input, Device::kKeyboard); };
  if (ImGui::IsKeyPressed(ImGuiKey_UpArrow, true)) send(Input::kUp);
  if (ImGui::IsKeyPressed(ImGuiKey_DownArrow, true)) send(Input::kDown);
  if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow, true)) send(Input::kLeft);
  if (ImGui::IsKeyPressed(ImGuiKey_RightArrow, true)) send(Input::kRight);
  if (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false)) {
    send(Input::kAccept);
  }
  if (ImGui::IsKeyPressed(ImGuiKey_Tab, false)) {
    send(io.KeyShift ? Input::kPrevSection : Input::kNextSection);
  }
  if (ImGui::IsKeyPressed(ImGuiKey_PageDown, false)) send(Input::kNextSection);
  if (ImGui::IsKeyPressed(ImGuiKey_PageUp, false)) send(Input::kPrevSection);

  wheel_ += io.MouseWheel;
  while (wheel_ >= 1.0f) {
    menu_->Scroll(-1);
    wheel_ -= 1.0f;
  }
  while (wheel_ <= -1.0f) {
    menu_->Scroll(1);
    wheel_ += 1.0f;
  }
}

// The key or mouse button for a keyboard-key row. Escape cancels (through
// OnBackKey), so it is never taken.
void GeMenuDialog::ReadKeyCapture(ImGuiIO& /*io*/) {
  int vk = 0;
  if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
    vk = 0x01;
  } else if (ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
    vk = 0x02;
  } else if (ImGui::IsMouseClicked(ImGuiMouseButton_Middle)) {
    vk = 0x04;
  } else {
    for (ImGuiKey k = ImGuiKey_NamedKey_BEGIN; k < ImGuiKey_NamedKey_END;
         k = static_cast<ImGuiKey>(k + 1)) {
      if (k != ImGuiKey_Escape && ImGui::IsKeyPressed(k, false)) {
        vk = ImGuiKeyToVk(k);
        if (vk) break;
      }
    }
  }
  if (vk == 0) {
    return;
  }
  if (vk <= 0x04) {
    // The click was the answer; it is not also a click on the menu.
    ignore_pointer_until_release_ = true;
  }
  const std::string name = rex::ui::VirtualKeyToString(static_cast<rex::ui::VirtualKey>(vk));
  if (name.empty()) {
    menu_->Handle(Input::kBack, Device::kKeyboard);  // a key with no name: leave things as they were
    return;
  }
  menu_->CaptureKey(name);
}

// Mouse or finger: a tap acts where it lands, a drag along a slider moves it,
// and a drag up or down the page scrolls it, wherever on the rows it began.
void GeMenuDialog::ReadPointer(ImGuiIO& io, const Metrics& metrics) {
  const bool down = io.MouseDown[0];
  if (ignore_pointer_until_release_) {
    if (!down) ignore_pointer_until_release_ = false;
    press_ = {};
    return;
  }
  const ImVec2 at = io.MousePos;
  const bool list_open = menu_->mode() == Menu::Mode::kList;

  const auto hit_at = [&](ImVec2 p) {
    const std::vector<ge::menu::RowView> rows = menu_->rows();
    const int top = menu_->scroll_top();
    bool is_slider[Metrics::kSlots] = {};
    int shown = 0;
    for (; shown < Metrics::kSlots && top + shown < static_cast<int>(rows.size()); ++shown) {
      const ge::menu::RowView& view = rows[static_cast<size_t>(top + shown)];
      is_slider[shown] = !view.restart_row && view.row->kind == ge::menu::RowKind::kSlider;
    }
    const int items = static_cast<int>(menu_->list().size()) - menu_->list_top();
    return ge::menu::HitTest(metrics, p.x, p.y, static_cast<int>(menu_->layout().sections.size()),
                             std::span<const bool>(is_slider, static_cast<size_t>(shown)), list_open,
                             items);
  };
  const auto view_top = [&] { return list_open ? menu_->list_top() : menu_->scroll_top(); };

  if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
    if (menu_->mode() == Menu::Mode::kText && TextFieldRect(metrics).contains(at.x, at.y)) {
      press_ = {};  // the text field's own business
      return;
    }
    press_ = {};
    press_.active = true;
    press_.hit = hit_at(at);
    press_.at = at;
    press_.top = view_top();
    if (press_.hit.kind == Hit::kSliderTrack && menu_->mode() == Menu::Mode::kBrowse) {
      // Nothing changes yet: this may be the start of a scroll down the page.
      press_.slider_row = menu_->scroll_top() + press_.hit.index;
      menu_->NoteDevice(Device::kTouch);
    }
    return;
  }
  if (!press_.active) {
    return;
  }

  if (down) {
    const float dx = at.x - press_.at.x;
    const float dy = at.y - press_.at.y;
    if (press_.slider_row >= 0) {
      if (press_.track == ge::menu::TrackDrag::kUndecided) {
        press_.track = ge::menu::ClassifyTrackDrag(dx, dy, 30 * metrics.u);
        if (press_.track == ge::menu::TrackDrag::kUndecided) {
          return;
        }
        if (press_.track == ge::menu::TrackDrag::kScroll) {
          // From here it is a drag on the row, and the slider is left alone.
          press_.slider_row = -1;
          press_.hit.kind = Hit::kRow;
        }
      }
      if (press_.slider_row >= 0) {
        const Rect track = metrics.SliderTrack(press_.slider_row - menu_->scroll_top());
        if (track.w() > 0) {
          menu_->SetSliderFraction(press_.slider_row, (at.x - track.x0) / track.w());
        }
        return;
      }
    }
    if (!press_.moved && dx * dx + dy * dy > (30 * metrics.u) * (30 * metrics.u)) {
      press_.moved = true;
    }
    // Dragging up or down the rows, or an open list, scrolls a row at a time.
    const bool on_rows = press_.hit.kind == Hit::kRow || press_.hit.kind == Hit::kListItem;
    if (press_.moved && on_rows &&
        (menu_->mode() == Menu::Mode::kBrowse || menu_->mode() == Menu::Mode::kList)) {
      const float pitch = metrics.row_h + metrics.row_gap;
      const int wanted = press_.top - static_cast<int>(std::lround(dy / pitch));
      const int delta = wanted - view_top();
      if (delta != 0) {
        menu_->NoteDevice(Device::kTouch);
        menu_->Scroll(delta);
      }
    }
    return;
  }

  // Let go.
  const Press press = press_;
  press_ = {};
  if (press.slider_row >= 0) {
    if (press.track == ge::menu::TrackDrag::kUndecided) {
      // A tap on the track: the slider goes to where it was tapped.
      const Hit hit = hit_at(at);
      if (hit.kind == Hit::kSliderTrack && menu_->scroll_top() + hit.index == press.slider_row) {
        menu_->SetSliderFraction(press.slider_row, hit.fraction);
      }
    }
    menu_->ReleaseSlider();
    return;
  }
  if (press.moved) {
    return;
  }
  const Hit hit = hit_at(at);
  if (hit.kind != press.hit.kind || hit.index != press.hit.index) {
    return;  // it went down on one thing and came up on another
  }
  if (menu_->mode() != Menu::Mode::kBrowse && hit.kind != Hit::kListItem) {
    // A tap anywhere else puts the list, the wait or the typing away.
    menu_->Handle(Input::kBack, Device::kTouch);
    return;
  }
  switch (hit.kind) {
    case Hit::kOutside:
      menu_->Handle(Input::kClose, Device::kTouch);
      break;
    case Hit::kSection:
      menu_->SelectSection(hit.index, Device::kTouch);
      break;
    case Hit::kRow:
      menu_->ActivateRow(menu_->scroll_top() + hit.index, Device::kTouch);
      break;
    case Hit::kListItem:
      menu_->NoteDevice(Device::kTouch);
      menu_->PickOption(menu_->list_top() + hit.index);
      break;
    case Hit::kSliderTrack:
    case Hit::kNone:
      break;
  }
}

Rect GeMenuDialog::TextFieldRect(const Metrics& metrics) const {
  const int slot = menu_->selected() - menu_->scroll_top();
  const Rect row = metrics.Row(std::clamp(slot, 0, Metrics::kSlots - 1));
  const float h = 72 * metrics.u;
  const float mid = (row.y0 + row.y1) * 0.5f;
  return {row.x0 + row.w() * 0.45f, mid - h * 0.5f, row.x1 - 32 * metrics.u, mid + h * 0.5f};
}

// The one place a stock text box is used: typing needs a caret, selection and
// the clipboard.
void GeMenuDialog::DrawTextField(const Metrics& metrics) {
  const std::vector<ge::menu::RowView> rows = menu_->rows();
  const int selected = menu_->selected();
  if (selected < 0 || selected >= static_cast<int>(rows.size()) || rows[static_cast<size_t>(selected)].row == nullptr) {
    menu_->Handle(Input::kBack, Device::kKeyboard);
    return;
  }
  const ge::menu::Row& row = *rows[static_cast<size_t>(selected)].row;
  // The text box is told it has this much room, so what is put in the buffer
  // must never be longer: it copies the starting text into room of this size.
  const size_t capacity =
      std::min(sizeof(text_buf_), static_cast<size_t>(row.max_len > 0 ? row.max_len : 63) + 1);
  if (!text_open_) {
    text_open_ = true;
    text_focus_ = true;
    std::snprintf(text_buf_, capacity, "%s", menu_->text().c_str());
  }
  const Rect field = TextFieldRect(metrics);
  const ge::menu::Fonts& fonts = ge::menu::GetFonts();
  const float size = metrics.body_size;

  ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(239, 229, 198, 255));
  ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(42, 37, 30, 255));
  ImGui::PushStyleColor(ImGuiCol_TextSelectedBg, IM_COL32(168, 38, 28, 90));
  ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(168, 38, 28, 255));
  ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, std::max(1.5f, 2.5f * metrics.u));
  ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 14 * metrics.u);
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,
                      ImVec2(18 * metrics.u, std::max(0.0f, (field.h() - size) * 0.5f)));
  if (fonts.body != nullptr) ImGui::PushFont(fonts.body, size);

  ImGui::SetCursorScreenPos(ImVec2(field.x0, field.y0));
  ImGui::SetNextItemWidth(field.w());
  if (text_focus_) {
    ImGui::SetKeyboardFocusHere();
    text_focus_ = false;
  }
  ImGuiInputTextFlags flags = ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll;
  if (std::string_view(row.setting != nullptr ? row.setting : "") == "ge_online_port") {
    flags |= ImGuiInputTextFlags_CharsDecimal;
  }
  const bool entered = ImGui::InputText("##ge_menu_text", text_buf_, capacity, flags);

  if (fonts.body != nullptr) ImGui::PopFont();
  ImGui::PopStyleVar(3);
  ImGui::PopStyleColor(4);

  if (entered) {
    menu_->CommitText(text_buf_);
  }
}
