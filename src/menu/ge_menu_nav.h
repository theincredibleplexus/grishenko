// Moving around the pause menu and changing things in it.
//
// Menu holds where the player is (section, page, row, an open list, a button
// or key being waited for, text being typed) and applies each input to it.
// Settings and actions are reached through two small interfaces, so nothing
// here includes the engine and all of it is unit-tested
// (tests/menu_nav_test.cpp). Drawing lives in ge_menu_view.

#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "ge_menu_model.h"

namespace ge::menu {

enum class Input : uint8_t {
  kUp,
  kDown,
  kLeft,
  kRight,
  kAccept,
  kBack,
  kPrevSection,
  kNextSection,
  kClose,
};

enum class Device : uint8_t { kPad, kKeyboard, kTouch };

// The game's settings, by name, as text.
class SettingsPort {
 public:
  virtual ~SettingsPort() = default;
  virtual std::string Get(std::string_view name) = 0;
  // The value this run of the game started with.
  virtual std::string StartValue(std::string_view name) = 0;
  // Takes effect at once.
  virtual void Set(std::string_view name, std::string_view value) = 0;
  // Writes the settings file.
  virtual void Save() = 0;
};

class ActionsPort {
 public:
  virtual ~ActionsPort() = default;
  virtual void Do(ActionId id) = 0;
  // Gives a controller button a new place; the owner swaps the two.
  virtual void AssignPad(std::string_view setting, std::string_view source) = 0;
};

// One row as it should be shown now.
struct RowView {
  const Row* row = nullptr;
  std::string label;
  std::string value;  // what the row is set to, ready to show; empty for actions
  std::string note;
  bool restart_row = false;  // the "RESTART TO APPLY" row
  bool on = false;           // kToggle
  double fraction = 0;       // kSlider: 0 at its minimum, 1 at its maximum
};

class Menu {
 public:
  static constexpr int kVisibleRows = 6;
  static constexpr double kCaptureSeconds = 5.0;
  // How long the restart row has to have been showing before a tap on it
  // counts. It appears above the rows, so they move down one place under the
  // finger that made the change; a second tap in the same place is not a
  // request to restart.
  static constexpr double kRestartGuardSeconds = 1.0;

  enum class Mode : uint8_t {
    kBrowse,
    kList,        // a choice's list is open
    kCapturePad,  // waiting for a controller button
    kCaptureKey,  // waiting for a key
    kText,        // text is being typed
  };

  Menu(const Layout& layout, Env env, SettingsPort& settings, ActionsPort& actions);

  void Handle(Input input, Device device);
  void SelectSection(int index, Device device);
  void ActivateRow(int row_index, Device device);  // select, then accept
  // A slider being dragged. The value follows the finger; ReleaseSlider saves
  // it, so call that when the finger lifts and when the menu closes.
  void SetSliderFraction(int row_index, double fraction);
  void ReleaseSlider();
  void PickOption(int option_index);  // a tap in the open list
  void Scroll(int rows);              // positive is towards the end; scrolls the open list if there is one
  void CapturePad(std::string_view source);
  void CaptureKey(std::string_view key);
  void CommitText(std::string_view text);
  void Tick(double seconds);

  const Layout& layout() const { return layout_; }
  int section() const { return section_; }
  int depth() const { return static_cast<int>(stack_.size()) - 1; }
  const Page& page() const { return *stack_.back().page; }
  // The rows of the page showing, with a leading "RESTART TO APPLY" row while
  // this section has a change that needs a restart.
  std::vector<RowView> rows() const;
  int selected() const;    // an index into rows()
  int scroll_top() const;  // the first row in view
  Mode mode() const { return mode_; }
  std::vector<std::string> list() const;
  int list_selected() const { return list_selected_; }
  int list_top() const;
  const std::string& text() const { return text_; }  // the value being edited in kText
  bool restart_pending() const;  // anywhere in the menu
  bool close_requested() const { return close_requested_; }
  Device last_device() const { return last_device_; }
  // For the device the menu was opened with, before it has given any input.
  void NoteDevice(Device device) { last_device_ = device; }

 private:
  struct Place {
    const Page* page = nullptr;
    int row = 0;  // among the page's visible rows; -1 is the restart row
    int top = 0;  // first row in view, counted as rows() counts
  };

  std::vector<const Row*> Content() const;
  bool RestartShown() const;
  bool SectionNeedsRestart(int section) const;
  bool PageNeedsRestart(const Page& page, int depth) const;
  const Row* SelectedRow() const;  // null on the restart row
  int RowCount() const;
  void SetSelected(int index);
  void KeepInView();
  void OpenSection(int index);
  void Accept();
  void Back();
  void Step(const Row& row, int direction);
  void StepChoice(const Row& row, int direction);
  bool WriteSlider(const Row& row, double value);
  double SliderValue(const Row& row) const;
  void SetToggle(const Row& row, bool on);
  void Apply(const Row& row, const OptionView& option);
  void SaveFor(const Row& row);
  int CurrentOption(const std::vector<OptionView>& options) const;
  int NearestOption(const std::vector<OptionView>& options) const;
  std::string Unlisted(const Row& row, const std::vector<OptionView>& options) const;
  bool Changed(const char* setting) const;
  void HandleList(Input input);
  void LeaveMode();
  RowView View(const Row& row, const Row* waiting) const;

  const Layout& layout_;
  Env env_;
  SettingsPort& settings_;
  ActionsPort& actions_;

  int section_ = 0;
  std::vector<Place> stack_;
  Mode mode_ = Mode::kBrowse;
  std::vector<OptionView> list_;
  int list_selected_ = 0;
  int list_top_ = 0;
  std::string text_;
  double capture_elapsed_ = 0;
  double restart_shown_for_ = 0;  // seconds the restart row has been showing
  bool slider_unsaved_ = false;
  bool close_requested_ = false;
  Device last_device_ = Device::kPad;
};

}  // namespace ge::menu
