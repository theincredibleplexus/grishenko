// What goes where in the menu: which rows exist, on which platform, and what
// each one changes.

#include <algorithm>
#include <set>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "menu/ge_menu_model.h"

using namespace ge::menu;

namespace {

Env Desktop() {
  Env e;
  e.second_screen = true;
  e.picture_styles = {"Off", "Film"};
  return e;
}

Env Handheld() {
  Env e;
  e.android = true;
  e.refresh_rates = {60, 120};
  e.picture_styles = {"Off", "Film"};
  return e;
}

// Every row a player can get to: the rows of each section's page, and of every
// sub-page a visible row opens.
std::vector<const Row*> Reachable(const Env& env) {
  const Layout& layout = DefaultLayout();
  std::vector<const Row*> rows;
  std::vector<const Page*> todo;
  std::set<const Page*> seen;
  for (const Section& s : layout.sections) {
    todo.push_back(FindPage(layout, s.page));
  }
  while (!todo.empty()) {
    const Page* page = todo.back();
    todo.pop_back();
    if (!page || !seen.insert(page).second) {
      continue;
    }
    for (const Row& row : page->rows) {
      if (!Visible(row, env)) {
        continue;
      }
      rows.push_back(&row);
      if (row.kind == RowKind::kSubPage) {
        todo.push_back(FindPage(layout, row.page));
      }
    }
  }
  return rows;
}

// The settings a row can change: its own, and any its choices name.
std::set<std::string> SettingsOf(const Row& row, const Env& env) {
  std::set<std::string> names;
  if (row.setting) {
    names.insert(row.setting);
  }
  if (row.kind == RowKind::kChoice) {
    for (const OptionView& o : OptionsFor(row, env)) {
      for (const auto& [name, value] : o.set) {
        names.insert(name);
      }
    }
  }
  return names;
}

std::set<std::string> ReachableSettings(const Env& env) {
  std::set<std::string> names;
  for (const Row* row : Reachable(env)) {
    for (const std::string& n : SettingsOf(*row, env)) {
      names.insert(n);
    }
  }
  return names;
}

bool HasAction(const Env& env, ActionId id) {
  for (const Row* row : Reachable(env)) {
    if (row->kind == RowKind::kAction && row->action == id) {
      return true;
    }
  }
  return false;
}

const Row* RowFor(const Env& env, const std::string& setting) {
  for (const Row* row : Reachable(env)) {
    if (row->setting && setting == row->setting) {
      return row;
    }
  }
  return nullptr;
}

const char* const kPadSettings[] = {
    "ge_pad_a",     "ge_pad_b",    "ge_pad_x",   "ge_pad_y",     "ge_pad_lb",    "ge_pad_rb",
    "ge_pad_l3",    "ge_pad_r3",   "ge_pad_start", "ge_pad_back", "ge_pad_dup",   "ge_pad_ddown",
    "ge_pad_dleft", "ge_pad_dright", "ge_pad_lt", "ge_pad_rt"};

const char* const kKeySettings[] = {
    "ge_key_mv_up", "ge_key_mv_down", "ge_key_mv_left", "ge_key_mv_right", "ge_key_a",
    "ge_key_b",     "ge_key_x",       "ge_key_y",       "ge_key_lt",       "ge_key_rt",
    "ge_key_lb",    "ge_key_rb",      "ge_key_l3",      "ge_key_r3",       "ge_key_dup",
    "ge_key_ddown", "ge_key_dleft",   "ge_key_dright",  "ge_key_start",    "ge_key_back"};

// What the menu this one replaces could change. Its frame limit is left out on
// purpose (see "no frame limit is offered").
const char* const kOldSettings[] = {
    "anisotropic_override", "fullscreen",        "ge_ds_weapon_menu",  "ge_fps_detail",
    "ge_fps_overlay",       "ge_gpu_throttle_us", "ge_mouse_sens",     "ge_mouse_smooth",
    "ge_mouselook_enable",  "ge_online_enable",  "ge_online_port",     "ge_online_server",
    "ge_username",          "gpu",               "postfx_brightness",
    "postfx_contrast",      "postfx_enabled",    "postfx_gamma",       "postfx_saturation",
    "postfx_scanlines",     "postfx_temperature", "postfx_tint",       "postfx_tint_b",
    "postfx_tint_g",        "postfx_tint_r",     "postfx_vibrance",    "postfx_vignette",
    "resolution_scale",     "swap_post_effect",  "vsync",              "window_height",
    "window_width"};

const char* const kDesktopOnly[] = {
    "fullscreen",       "gpu",            "ge_mouse_sens",    "ge_mouse_smooth", "ge_mouselook_enable",
    "ge_online_enable", "ge_online_port", "ge_online_server", "ge_username"};

const char* const kHandheldOnly[] = {"android_refresh_hz", "ge_touch_controls", "ge_touch_look_mode",
                                     "ge_touch_look_sens", "ge_touch_opacity"};

}  // namespace

TEST_CASE("layout: four sections in the agreed order", "[layout]") {
  const Layout& layout = DefaultLayout();
  REQUIRE(layout.sections.size() == 4);
  CHECK(std::string(layout.sections[0].name) == "SOUND");
  CHECK(std::string(layout.sections[1].name) == "PICTURE");
  CHECK(std::string(layout.sections[2].name) == "CONTROLS");
  CHECK(std::string(layout.sections[3].name) == "GAME");
  for (const Section& s : layout.sections) {
    CHECK(FindPage(layout, s.page) != nullptr);
  }
}

TEST_CASE("layout: every setting the old menu offered is still reachable on a desktop", "[layout]") {
  const std::set<std::string> have = ReachableSettings(Desktop());
  for (const char* name : kOldSettings) {
    INFO(name);
    CHECK(have.count(name) == 1);
  }
  for (const char* name : kPadSettings) {
    INFO(name);
    CHECK(have.count(name) == 1);
  }
  for (const char* name : kKeySettings) {
    INFO(name);
    CHECK(have.count(name) == 1);
  }
}

TEST_CASE("layout: a handheld shows no desktop-only setting", "[layout]") {
  const std::set<std::string> have = ReachableSettings(Handheld());
  for (const char* name : kDesktopOnly) {
    INFO(name);
    CHECK(have.count(name) == 0);
  }
  for (const char* name : kKeySettings) {
    INFO(name);
    CHECK(have.count(name) == 0);
  }
}

TEST_CASE("layout: a handheld gets its own rows", "[layout]") {
  const std::set<std::string> handheld = ReachableSettings(Handheld());
  const std::set<std::string> desktop = ReachableSettings(Desktop());
  CHECK(handheld.count("audio_volume") == 1);
  CHECK(desktop.count("audio_volume") == 1);
  for (const char* name : kHandheldOnly) {
    INFO(name);
    CHECK(handheld.count(name) == 1);
    CHECK(desktop.count(name) == 0);
  }
  CHECK(HasAction(Handheld(), ActionId::kChangeFolder));
  CHECK_FALSE(HasAction(Desktop(), ActionId::kChangeFolder));
}

TEST_CASE("layout: saved games can be exported and imported where the app keeps them to itself",
          "[layout]") {
  // Android keeps each install's files to itself; on a desktop the saved
  // games are ordinary files beside the game.
  CHECK(HasAction(Handheld(), ActionId::kSaves));
  CHECK_FALSE(HasAction(Desktop(), ActionId::kSaves));
}

TEST_CASE("layout: resting between frames can be switched off on every device", "[layout]") {
  // On by default; the switch is the way back if a device misbehaves with it.
  CHECK(ReachableSettings(Handheld()).count("ge_calm_wait") == 1);
  CHECK(ReachableSettings(Desktop()).count("ge_calm_wait") == 1);
}

TEST_CASE("layout: the weapon wheel has its switch wherever a controller is used", "[layout]") {
  CHECK(ReachableSettings(Handheld()).count("ge_weapon_wheel") == 1);
  CHECK(ReachableSettings(Desktop()).count("ge_weapon_wheel") == 1);
}

TEST_CASE("layout: how the sticks feel is set on a page of its own, on every device", "[layout]") {
  const char* const kStickSettings[] = {"ge_stick_right_speed", "ge_stick_right_curve",
                                        "ge_stick_right_dead_zone", "ge_stick_left_dead_zone",
                                        "ge_stick_right_invert"};
  for (bool android : {false, true}) {
    const std::set<std::string> have = ReachableSettings(android ? Handheld() : Desktop());
    for (const char* name : kStickSettings) {
      INFO(name);
      CHECK(have.count(name) == 1);
    }
  }
  const ge::menu::Page* page = ge::menu::FindPage(ge::menu::DefaultLayout(), "controls.sticks");
  REQUIRE(page != nullptr);
  CHECK(std::string_view(page->title) == "STICKS");
}

TEST_CASE("layout: rumble can be switched off and turned down on every device", "[layout]") {
  for (bool android : {false, true}) {
    const std::set<std::string> have = ReachableSettings(android ? Handheld() : Desktop());
    CHECK(have.count("ge_rumble") == 1);
    CHECK(have.count("ge_rumble_strength") == 1);
  }
  // Where it goes is a choice only where there are two places it could go.
  CHECK(ReachableSettings(Handheld()).count("ge_rumble_with") == 1);
  CHECK(ReachableSettings(Desktop()).count("ge_rumble_with") == 0);
}

TEST_CASE("layout: gyro aiming is offered where there is a gyroscope to aim with", "[layout]") {
  const char* const kGyroSettings[] = {"ge_gyro_aim", "ge_gyro_speed", "ge_gyro_invert_turn",
                                       "ge_gyro_invert_tilt"};
  Env with = Handheld();
  with.gyro = true;
  const std::set<std::string> have = ReachableSettings(with);
  const std::set<std::string> without = ReachableSettings(Handheld());
  Env desk = Desktop();
  desk.gyro = true;  // a desktop is not held in the hands, whatever it reports
  const std::set<std::string> desktop = ReachableSettings(desk);
  for (const char* name : kGyroSettings) {
    INFO(name);
    CHECK(have.count(name) == 1);
    CHECK(without.count(name) == 0);
    CHECK(desktop.count(name) == 0);
  }
}

TEST_CASE("layout: the second-screen row needs a second screen", "[layout]") {
  for (bool android : {false, true}) {
    Env e = android ? Handheld() : Desktop();
    e.second_screen = true;
    CHECK(ReachableSettings(e).count("ge_ds_weapon_menu") == 1);
    e.second_screen = false;
    CHECK(ReachableSettings(e).count("ge_ds_weapon_menu") == 0);
  }
}

TEST_CASE("layout: no page is empty and no row does nothing", "[layout]") {
  const Layout& layout = DefaultLayout();
  std::set<std::string> ids;
  for (const Page& page : layout.pages) {
    for (const Row& row : page.rows) {
      INFO(row.id);
      CHECK(ids.insert(row.id).second);  // ids are unique
      const bool has_setting = row.setting != nullptr && row.setting[0] != '\0';
      const bool has_action = row.kind == RowKind::kAction && row.action != ActionId::kNone;
      const bool has_page = row.kind == RowKind::kSubPage && FindPage(layout, row.page) != nullptr;
      CHECK((has_setting || has_action || has_page));
      CHECK(row.label[0] != '\0');
    }
  }
  for (const Env& env : {Desktop(), Handheld()}) {
    std::set<const Page*> pages;
    for (const Section& s : layout.sections) {
      pages.insert(FindPage(layout, s.page));
    }
    for (const Row* row : Reachable(env)) {
      if (row->kind == RowKind::kSubPage) {
        pages.insert(FindPage(layout, row->page));
      }
    }
    for (const Page* page : pages) {
      REQUIRE(page != nullptr);
      INFO(page->id);
      const bool any = std::any_of(page->rows.begin(), page->rows.end(),
                                   [&](const Row& r) { return Visible(r, env); });
      CHECK(any);
    }
  }
}

TEST_CASE("layout: names fit the display font", "[layout]") {
  const Layout& layout = DefaultLayout();
  for (const Section& s : layout.sections) {
    INFO(s.name);
    CHECK(DisplayFontCovers(s.name));
  }
  for (const Page& page : layout.pages) {
    INFO(page.title);
    CHECK(DisplayFontCovers(page.title));
    for (const Row& row : page.rows) {
      INFO(row.label);
      CHECK(DisplayFontCovers(row.label));
      for (const Option& o : row.options) {
        INFO(o.label);
        CHECK(DisplayFontCovers(o.label));
      }
    }
  }
  CHECK(DisplayFontCovers("1920 x 1080"));
  CHECK(DisplayFontCovers(""));
  CHECK_FALSE(DisplayFontCovers("80%"));
  CHECK_FALSE(DisplayFontCovers("Anti-aliasing"));
  CHECK_FALSE(DisplayFontCovers("0.50"));
}

TEST_CASE("layout: restart is marked where a restart is needed", "[layout]") {
  const Env desktop = Desktop();
  const Env handheld = Handheld();
  for (const char* name : {"window_width", "resolution_scale", "gpu", "ge_online_enable", "ge_username",
                           "ge_online_server", "ge_online_port"}) {
    INFO(name);
    const Row* row = RowFor(desktop, name);
    REQUIRE(row != nullptr);
    CHECK(row->restart);
  }
  const Row* refresh = RowFor(handheld, "android_refresh_hz");
  REQUIRE(refresh != nullptr);
  CHECK(refresh->restart);
  for (const char* name : {"swap_post_effect", "anisotropic_override", "audio_volume"}) {
    INFO(name);
    const Row* row = RowFor(desktop, name);
    REQUIRE(row != nullptr);
    CHECK_FALSE(row->restart);
  }
}

// A setting is "waiting for a restart" while it differs from the value the
// game started with. Those values have to be noted when the game starts, not
// the first time the menu happens to be opened: the game changes one by itself
// (it gives up the larger resolution when the device runs hot), and a menu
// opened after that must still say a restart is waiting.
TEST_CASE("layout: the settings that wait for a restart can be listed at the start", "[layout]") {
  const std::vector<std::string> names = RestartSettings(DefaultLayout());
  const std::set<std::string> have(names.begin(), names.end());
  CHECK(have.size() == names.size());  // each named once
  for (const char* name : {"resolution_scale", "window_width", "window_height", "gpu",
                           "android_refresh_hz", "ge_online_enable"}) {
    INFO(name);
    CHECK(have.count(name) == 1);
  }
  for (const char* name : {"swap_post_effect", "anisotropic_override", "ge_heat_step_down"}) {
    INFO(name);
    CHECK(have.count(name) == 0);
  }
  // Every setting a restart row can change is in the list, whatever shows the row.
  for (const Page& page : DefaultLayout().pages) {
    for (const Row& row : page.rows) {
      if (!row.restart) {
        continue;
      }
      INFO(row.id);
      if (row.setting != nullptr) {
        CHECK(have.count(row.setting) == 1);
      }
      for (const Option& option : row.options) {
        for (const Assign& assign : option.set) {
          if (assign.name != nullptr) {
            CHECK(have.count(assign.name) == 1);
          }
        }
      }
    }
  }
}

TEST_CASE("layout: screen refresh offers what the screen offers", "[layout]") {
  Env env = Handheld();
  const Row* row = RowFor(env, "android_refresh_hz");
  REQUIRE(row != nullptr);
  std::vector<OptionView> options = OptionsFor(*row, env);
  REQUIRE(options.size() == 3);
  CHECK(options[0].label == "AUTOMATIC");
  CHECK(options[1].label == "60 Hz");
  CHECK(options[2].label == "120 Hz");
  CHECK(options[0].set == std::vector<std::pair<std::string, std::string>>{{"android_refresh_hz", "0"}});
  CHECK(options[1].set == std::vector<std::pair<std::string, std::string>>{{"android_refresh_hz", "60"}});
  CHECK(options[2].set == std::vector<std::pair<std::string, std::string>>{{"android_refresh_hz", "120"}});

  env.refresh_rates.clear();
  options = OptionsFor(*row, env);
  REQUIRE(options.size() == 1);
  CHECK(options[0].label == "AUTOMATIC");
}

TEST_CASE("layout: resolution sets width and height together", "[layout]") {
  const Env env = Desktop();
  const Row* row = RowFor(env, "window_width");
  REQUIRE(row != nullptr);
  const std::vector<OptionView> options = OptionsFor(*row, env);
  const auto it = std::find_if(options.begin(), options.end(),
                               [](const OptionView& o) { return o.label == "1920 x 1080"; });
  REQUIRE(it != options.end());
  CHECK(it->set == std::vector<std::pair<std::string, std::string>>{{"window_width", "1920"},
                                                                    {"window_height", "1080"}});
}

// Measured on the Odin 3 Portal: on Android the window size changes nothing (the
// picture is drawn at 1280 x 720 whatever it says, same image, same GPU load),
// and the scale is what changes the size the game is drawn at. So a handheld
// gets one row that says what is drawn. Three times is left off its list: twice
// already runs the Portal at about 45 frames a second.
TEST_CASE("layout: on a handheld the resolution row changes what is really drawn", "[layout]") {
  const Env env = Handheld();
  const std::set<std::string> have = ReachableSettings(env);
  CHECK(have.count("window_width") == 0);
  CHECK(have.count("window_height") == 0);

  const Row* row = RowFor(env, "resolution_scale");
  REQUIRE(row != nullptr);
  CHECK(std::string(row->label) == "RESOLUTION");
  CHECK(row->restart);
  const std::vector<OptionView> options = OptionsFor(*row, env);
  REQUIRE(options.size() == 2);
  CHECK(options[0].label == "1280 x 720");
  CHECK(options[0].set ==
        std::vector<std::pair<std::string, std::string>>{{"resolution_scale", "1"}});
  CHECK(options[1].label == "2560 x 1440");
  CHECK(options[1].set ==
        std::vector<std::pair<std::string, std::string>>{{"resolution_scale", "2"}});
}

TEST_CASE("layout: a desktop keeps its window size and its sharpness", "[layout]") {
  const Env env = Desktop();
  REQUIRE(RowFor(env, "window_width") != nullptr);
  const Row* row = RowFor(env, "resolution_scale");
  REQUIRE(row != nullptr);
  CHECK(std::string(row->label) == "SHARPNESS");
  CHECK(OptionsFor(*row, env).size() == 3);
}

// Below 60 the game runs in slow motion: it counts screen refreshes as time, so
// 30 a second is half speed (measured: 30 frames a second shown, the game's own
// clock still at 16,667 us a frame). Above 60 the engine holds it at 60.
TEST_CASE("layout: no frame limit is offered", "[layout]") {
  CHECK(ReachableSettings(Desktop()).count("max_fps") == 0);
  CHECK(ReachableSettings(Handheld()).count("max_fps") == 0);
}

TEST_CASE("layout: a handheld can be told to keep its resolution when it runs hot", "[layout]") {
  CHECK(ReachableSettings(Handheld()).count("ge_heat_step_down") == 1);
  CHECK(ReachableSettings(Desktop()).count("ge_heat_step_down") == 0);  // no heat reading there
}

TEST_CASE("layout: a screenshot can be saved, everywhere", "[layout]") {
  CHECK(HasAction(Handheld(), ActionId::kScreenshot));
  CHECK(HasAction(Desktop(), ActionId::kScreenshot));
}

namespace {
// The rows of a page that show, top to bottom.
std::vector<const Row*> Showing(const char* page_id, const Env& env) {
  std::vector<const Row*> rows;
  const Page* page = FindPage(DefaultLayout(), page_id);
  REQUIRE(page != nullptr);
  for (const Row& row : page->rows) {
    if (Visible(row, env)) {
      rows.push_back(&row);
    }
  }
  return rows;
}
}  // namespace

// The two rows reached for in the middle of a mission, so right under RESUME.
TEST_CASE("layout: a checkpoint is saved and loaded at the top of the game page, everywhere",
          "[layout]") {
  for (const Env& env : {Handheld(), Desktop()}) {
    const auto rows = Showing("game", env);
    REQUIRE(rows.size() >= 3);
    CHECK(rows[0]->action == ActionId::kResume);
    CHECK(rows[1]->action == ActionId::kSaveCheckpoint);
    CHECK(std::string(rows[1]->label) == "SAVE CHECKPOINT");
    CHECK(rows[2]->action == ActionId::kLoadCheckpoint);
    CHECK(std::string(rows[2]->label) == "LOAD CHECKPOINT");
  }
}

// What made room for them: on a handheld the screenshot and the two rows that
// close the game for one of the app's other screens share a page of their own.
TEST_CASE("layout: on a handheld the screenshot and file rows are one row down", "[layout]") {
  const auto rows = Showing("game.files", Handheld());
  REQUIRE(rows.size() == 3);
  CHECK(rows[0]->action == ActionId::kScreenshot);
  CHECK(rows[1]->action == ActionId::kSaves);
  CHECK(rows[2]->action == ActionId::kChangeFolder);

  bool opens = false;
  for (const Row* row : Showing("game", Handheld())) {
    opens = opens || (row->kind == RowKind::kSubPage && std::string(row->page) == "game.files");
  }
  CHECK(opens);
}

// A desktop has neither of those two screens, and a page of one row is no
// page: its screenshot row heads the advanced page.
TEST_CASE("layout: on a desktop the screenshot row heads the advanced page", "[layout]") {
  const auto rows = Showing("game.advanced", Desktop());
  REQUIRE_FALSE(rows.empty());
  CHECK(rows[0]->action == ActionId::kScreenshot);

  for (const Row* row : Showing("game", Desktop())) {
    CHECK_FALSE((row->kind == RowKind::kSubPage && std::string(row->page) == "game.files"));
  }
  // And on a handheld that page does not offer it twice.
  for (const Row* row : Showing("game.advanced", Handheld())) {
    CHECK(row->action != ActionId::kScreenshot);
  }
}

// The page a player opens to leave or to save: nothing on it should need
// scrolling to, least of all QUIT GAME.
TEST_CASE("layout: the game page fits on the screen without scrolling", "[layout]") {
  const Page* page = FindPage(DefaultLayout(), "game");
  REQUIRE(page != nullptr);
  for (const Env& env : {Handheld(), Desktop()}) {
    int showing = 0;
    for (const Row& row : page->rows) {
      showing += Visible(row, env) ? 1 : 0;
    }
    CHECK(showing <= 6);
  }
}

// More than one controller. Off, every controller plays player 1: what a
// player alone wants, with the handheld's own controls and a controller on the
// sofa being one and the same player. On, each controller that is used is a
// player of its own. A desktop's controller drivers seat each one already.
TEST_CASE("layout: a handheld can give each controller a player of its own", "[layout]") {
  const Row* row = RowFor(Handheld(), "input_player_per_controller");
  REQUIRE(row != nullptr);
  CHECK(row->kind == RowKind::kToggle);
  // No note is drawn under a row: the name has to say what it does.
  CHECK(std::string(row->label) == "A PLAYER FOR EACH CONTROLLER");
  CHECK(RowFor(Desktop(), "input_player_per_controller") == nullptr);

  // On the controls page itself, after the rows that were there before it.
  const auto rows = Showing("controls", Handheld());
  REQUIRE(!rows.empty());
  CHECK(rows.back() == row);
}

// On Android the logs are in a folder only the app can open; on a desktop they
// are ordinary files beside the game, to be attached like any other.
TEST_CASE("layout: the logs can be shared where the app keeps them to itself", "[layout]") {
  CHECK(HasAction(Handheld(), ActionId::kShareLogs));
  CHECK_FALSE(HasAction(Desktop(), ActionId::kShareLogs));
}

TEST_CASE("layout: picture styles come from the game", "[layout]") {
  const Env env = Desktop();
  const Row* row = RowFor(env, "@picture_style");
  REQUIRE(row != nullptr);
  const std::vector<OptionView> options = OptionsFor(*row, env);
  REQUIRE(options.size() == 2);
  CHECK(options[0].label == "OFF");
  CHECK(options[1].label == "FILM");
  CHECK(options[1].set == std::vector<std::pair<std::string, std::string>>{{"@picture_style", "1"}});
}

TEST_CASE("layout: every note fits its box", "[layout]") {
  // The note under the rows holds two lines of small print: about 160 characters.
  for (const Page& page : DefaultLayout().pages) {
    for (const Row& row : page.rows) {
      INFO(row.id);
      CHECK(std::string_view(row.note).size() <= 160);
      CHECK(std::string_view(row.note).size() > 0);
    }
  }
}

TEST_CASE("layout: a row for a setting this build does not have is left out", "[layout]") {
  Env env = Desktop();
  REQUIRE(RowFor(env, "gpu") != nullptr);
  REQUIRE(RowFor(env, "window_width") != nullptr);

  env.missing_settings = {"gpu"};
  CHECK(RowFor(env, "gpu") == nullptr);
  CHECK(RowFor(env, "window_width") != nullptr);

  // A choice that sets two settings needs both of them.
  env.missing_settings = {"window_height"};
  CHECK(RowFor(env, "window_width") == nullptr);
  CHECK(RowFor(env, "gpu") != nullptr);
}
