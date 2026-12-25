// The pause menu, described as data: its sections, pages and rows, the kind of
// each row, the platforms that show it and the setting it changes.
//
// Nothing here knows how the menu is drawn or how a setting is stored, and
// nothing here includes the engine, so the rules can be unit-tested on their
// own (tests/menu_layout_test.cpp).

#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ge::menu {

enum class RowKind : uint8_t {
  kToggle,   // on / off
  kChoice,   // one of a list
  kSlider,   // a number in a range
  kAction,   // does something when chosen
  kSubPage,  // opens another page
  kPadBind,  // a controller button: waits for the next button pressed
  kKeyBind,  // a keyboard key: waits for the next key pressed
  kText,     // typed text
};

// Where a row is shown. kSecondScreen and kGyro are extra conditions on top
// of the platform bits.
enum Show : uint8_t {
  kDesktop = 1,
  kAndroid = 2,
  kAll = kDesktop | kAndroid,
  kSecondScreen = 4,
  kGyro = 8,  // the device has a gyroscope the game can read
};

enum class ActionId : uint8_t {
  kNone,
  kResume,
  kQuit,
  kRestart,
  kSaveLook,
  kResetLook,
  kResetBenchmark,
  kResetPad,
  kChangeFolder,
  kSaves,
  kScreenshot,
  kShareLogs,
  kSaveCheckpoint,
  kLoadCheckpoint,
};

// One setting given one value.
struct Assign {
  const char* name = nullptr;
  const char* value = nullptr;
};

// A choice the player can pick. It may set two settings at once (a resolution
// is a width and a height).
struct Option {
  const char* label = "";
  Assign set[2] = {};
};

struct Row {
  const char* id = "";     // unique within the menu, e.g. "picture.resolution"
  const char* label = "";  // drawn in the display font: letters, digits, space, * and + only
  const char* note = "";   // what the row does, in a sentence. No longer drawn (the view says why)
  RowKind kind = RowKind::kAction;
  uint8_t show = kAll;
  bool restart = false;   // takes effect after a restart
  bool autosave = true;   // false: applied at once but written only by a Save action
  // The setting this row reads and changes. A name starting with '@' is not a
  // stored setting; the menu's owner gives it its meaning.
  const char* setting = nullptr;
  std::span<const Option> options = {};  // kChoice; empty: the choices come from Env
  double min = 0;                        // kSlider
  double max = 0;
  double step = 0;
  int decimals = 0;
  ActionId action = ActionId::kNone;  // kAction
  const char* page = nullptr;         // kSubPage: the page it opens
  int max_len = 0;                    // kText
};

struct Page {
  const char* id = "";
  const char* title = "";
  std::span<const Row> rows = {};
};

struct Section {
  const char* name = "";
  const char* page = "";
};

struct Layout {
  std::span<const Section> sections = {};
  std::span<const Page> pages = {};
};

// What the menu needs to know about where it is running.
struct Env {
  bool android = false;
  bool second_screen = false;
  bool gyro = false;
  std::vector<int> refresh_rates;           // Hz the screen offers, ascending; empty if unknown
  std::vector<std::string> picture_styles;  // ready-made looks; index 0 turns the adjustments off
  // Settings this build of the game does not have. A row that needs one would
  // do nothing, so it is left out.
  std::vector<std::string> missing_settings;
};

// A choice with everything resolved, including choices that come from Env.
struct OptionView {
  std::string label;
  std::vector<std::pair<std::string, std::string>> set;
};

const Layout& DefaultLayout();
const Page* FindPage(const Layout& layout, std::string_view id);
bool Visible(const Row& row, const Env& env);
std::vector<OptionView> OptionsFor(const Row& row, const Env& env);

// Every setting that only takes effect at a start: the settings of the rows
// marked restart, each named once, whatever platform shows the row. The game
// notes their values when it starts (GeMenuDialog::NoteStartValues).
std::vector<std::string> RestartSettings(const Layout& layout);

// Whether the display font can draw this text. It has letters, digits, space,
// '*' and '+' and nothing else; anything it cannot draw goes to the typewriter
// font instead.
bool DisplayFontCovers(std::string_view text);

}  // namespace ge::menu
