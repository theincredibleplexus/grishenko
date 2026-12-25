// Moving around the menu and changing things in it, with nothing drawn.

#include <clocale>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "menu/ge_menu_back.h"
#include "menu_test_support.h"

using namespace ge::menu;
using namespace ge::menu::testing;

namespace {

constexpr Device kPad = Device::kPad;
constexpr Device kKeys = Device::kKeyboard;
constexpr Device kTouch = Device::kTouch;

}  // namespace

TEST_CASE("nav: opens on the first section, first row", "[nav]") {
  FakeSettings s;
  FakeActions a;
  Menu menu(DefaultLayout(), HandheldEnv(), s, a);
  CHECK(menu.section() == 0);
  CHECK(menu.selected() == 0);
  CHECK(menu.depth() == 0);
  CHECK(menu.mode() == Menu::Mode::kBrowse);
  CHECK_FALSE(menu.close_requested());
  CHECK(std::string(menu.page().id) == "sound");
  CHECK(s.sets == 0);
}

TEST_CASE("nav: up and down move one row and stop at the ends", "[nav]") {
  FakeSettings s;
  FakeActions a;
  Menu menu(DefaultLayout(), HandheldEnv(), s, a);
  menu.SelectSection(1, kPad);
  menu.Handle(Input::kUp, kPad);
  CHECK(menu.selected() == 0);
  menu.Handle(Input::kDown, kPad);
  CHECK(menu.selected() == 1);
  const int count = static_cast<int>(menu.rows().size());
  for (int i = 0; i < count + 5; ++i) {
    menu.Handle(Input::kDown, kPad);
  }
  CHECK(menu.selected() == count - 1);
}

TEST_CASE("nav: next and previous section stop at the ends and go to the first row", "[nav]") {
  FakeSettings s;
  FakeActions a;
  Menu menu(DefaultLayout(), HandheldEnv(), s, a);
  menu.Handle(Input::kPrevSection, kPad);
  CHECK(menu.section() == 0);
  for (int expect = 1; expect <= 3; ++expect) {
    menu.Handle(Input::kDown, kPad);
    menu.Handle(Input::kNextSection, kPad);
    CHECK(menu.section() == expect);
    CHECK(menu.selected() == 0);
    CHECK(menu.depth() == 0);
  }
  menu.Handle(Input::kNextSection, kPad);
  CHECK(menu.section() == 3);
  menu.Handle(Input::kPrevSection, kPad);
  CHECK(menu.section() == 2);
}

TEST_CASE("nav: changing section leaves a sub-page", "[nav]") {
  FakeSettings s;
  FakeActions a;
  Menu menu(DefaultLayout(), HandheldEnv(), s, a);
  REQUIRE(Select(menu, "picture.adjust.brightness"));
  CHECK(menu.depth() == 1);
  menu.Handle(Input::kNextSection, kPad);
  CHECK(menu.section() == 2);
  CHECK(menu.depth() == 0);
  menu.Handle(Input::kPrevSection, kPad);
  CHECK(menu.depth() == 0);
  CHECK(std::string(menu.page().id) == "picture");
}

TEST_CASE("nav: the selected row stays in view", "[nav]") {
  FakeSettings s;
  FakeActions a;
  Menu menu(DefaultLayout(), HandheldEnv(), s, a);
  REQUIRE(Select(menu, "picture.adjust.on"));
  REQUIRE(menu.selected() == 0);
  REQUIRE(menu.scroll_top() == 0);
  for (int i = 0; i < 6; ++i) {
    menu.Handle(Input::kDown, kPad);
    CHECK(menu.selected() - menu.scroll_top() < Menu::kVisibleRows);
    CHECK(menu.selected() >= menu.scroll_top());
  }
  CHECK(menu.selected() == 6);
  CHECK(menu.scroll_top() == 1);
  for (int i = 0; i < 20; ++i) {
    menu.Handle(Input::kDown, kPad);
    CHECK(menu.selected() - menu.scroll_top() < Menu::kVisibleRows);
  }
  for (int i = 0; i < 30; ++i) {
    menu.Handle(Input::kUp, kPad);
    CHECK(menu.selected() >= menu.scroll_top());
  }
  CHECK(menu.selected() == 0);
  CHECK(menu.scroll_top() == 0);
}

TEST_CASE("nav: the wheel scrolls the page and the selection follows it", "[nav]") {
  FakeSettings s;
  FakeActions a;
  Menu menu(DefaultLayout(), HandheldEnv(), s, a);
  REQUIRE(Select(menu, "picture.adjust.on"));
  const int count = static_cast<int>(menu.rows().size());
  menu.Scroll(3);
  CHECK(menu.scroll_top() == 3);
  CHECK(menu.selected() == 3);
  menu.Scroll(100);
  CHECK(menu.scroll_top() == count - Menu::kVisibleRows);
  menu.Scroll(-100);
  CHECK(menu.scroll_top() == 0);
  CHECK(menu.selected() < Menu::kVisibleRows);
}

TEST_CASE("nav: a toggle flips with accept, goes off with left and on with right, and is saved",
          "[nav]") {
  FakeSettings s;
  s.v["ge_fps_overlay"] = "false";
  FakeActions a;
  Menu menu(DefaultLayout(), HandheldEnv(), s, a);
  REQUIRE(Select(menu, "picture.framerate"));
  CHECK(Selected(menu).value == "OFF");
  CHECK_FALSE(Selected(menu).on);
  menu.Handle(Input::kAccept, kPad);
  CHECK(s.v["ge_fps_overlay"] == "true");
  CHECK(s.saves == 1);
  CHECK(Selected(menu).value == "ON");
  CHECK(Selected(menu).on);
  menu.Handle(Input::kLeft, kPad);
  CHECK(s.v["ge_fps_overlay"] == "false");
  CHECK(s.saves == 2);
  menu.Handle(Input::kLeft, kPad);  // already off: nothing to do
  CHECK(s.saves == 2);
  menu.Handle(Input::kRight, kPad);
  CHECK(s.v["ge_fps_overlay"] == "true");
  CHECK(s.saves == 3);
}

TEST_CASE("nav: a choice steps with left and right and stops at the ends", "[nav]") {
  FakeSettings s;
  s.v["swap_post_effect"] = "none";
  FakeActions a;
  Menu menu(DefaultLayout(), HandheldEnv(), s, a);
  REQUIRE(Select(menu, "picture.antialiasing"));
  CHECK(Selected(menu).value == "OFF");
  menu.Handle(Input::kLeft, kPad);  // already the first
  CHECK(s.saves == 0);
  menu.Handle(Input::kRight, kPad);
  CHECK(s.v["swap_post_effect"] == "fxaa");
  CHECK(Selected(menu).value == "FXAA");
  menu.Handle(Input::kRight, kPad);
  CHECK(s.v["swap_post_effect"] == "fxaa_extreme");
  CHECK(s.saves == 2);
  menu.Handle(Input::kRight, kPad);  // already the last
  CHECK(s.v["swap_post_effect"] == "fxaa_extreme");
  CHECK(s.saves == 2);
  menu.Handle(Input::kLeft, kPad);
  CHECK(s.v["swap_post_effect"] == "fxaa");
}

TEST_CASE("nav: accept on a choice opens its list; accept picks, back cancels", "[nav]") {
  FakeSettings s;
  s.v["swap_post_effect"] = "none";
  FakeActions a;
  Menu menu(DefaultLayout(), HandheldEnv(), s, a);
  REQUIRE(Select(menu, "picture.antialiasing"));
  menu.Handle(Input::kAccept, kPad);
  REQUIRE(menu.mode() == Menu::Mode::kList);
  CHECK(menu.list() == std::vector<std::string>{"OFF", "FXAA", "FXAA EXTREME"});
  CHECK(menu.list_selected() == 0);
  menu.Handle(Input::kUp, kPad);
  CHECK(menu.list_selected() == 0);
  menu.Handle(Input::kDown, kPad);
  CHECK(menu.list_selected() == 1);
  menu.Handle(Input::kAccept, kPad);
  CHECK(menu.mode() == Menu::Mode::kBrowse);
  CHECK(s.v["swap_post_effect"] == "fxaa");
  CHECK(s.saves == 1);

  menu.Handle(Input::kAccept, kPad);
  REQUIRE(menu.mode() == Menu::Mode::kList);
  CHECK(menu.list_selected() == 1);
  menu.Handle(Input::kDown, kPad);
  menu.Handle(Input::kBack, kPad);
  CHECK(menu.mode() == Menu::Mode::kBrowse);
  CHECK(s.v["swap_post_effect"] == "fxaa");
  CHECK(s.saves == 1);
  CHECK_FALSE(menu.close_requested());
}

TEST_CASE("nav: a long list scrolls to keep its selection in view", "[nav]") {
  FakeSettings s;
  s.v["@picture_style"] = "0";
  FakeActions a;
  Menu menu(DefaultLayout(), TenStylesEnv(), s, a);
  REQUIRE(Select(menu, "picture.style"));
  menu.Handle(Input::kAccept, kPad);
  REQUIRE(menu.mode() == Menu::Mode::kList);
  REQUIRE(menu.list().size() == 10);
  for (int i = 0; i < 20; ++i) {
    menu.Handle(Input::kDown, kPad);
    CHECK(menu.list_selected() - menu.list_top() < Menu::kVisibleRows);
    CHECK(menu.list_selected() >= menu.list_top());
  }
  CHECK(menu.list_selected() == 9);
  CHECK(menu.list_top() == 4);
  menu.Handle(Input::kAccept, kPad);
  CHECK(s.v["@picture_style"] == "9");
}

TEST_CASE("nav: a slider moves by its step and stops at its ends", "[nav]") {
  FakeSettings s;
  s.v["audio_volume"] = "100";
  FakeActions a;
  Menu menu(DefaultLayout(), HandheldEnv(), s, a);
  REQUIRE(Select(menu, "sound.volume"));
  CHECK(Selected(menu).value == "100");
  CHECK(Selected(menu).fraction == 1.0);
  menu.Handle(Input::kLeft, kPad);
  CHECK(s.v["audio_volume"] == "95");
  CHECK(s.saves == 1);
  menu.Handle(Input::kRight, kPad);
  menu.Handle(Input::kRight, kPad);
  CHECK(s.v["audio_volume"] == "100");
  CHECK(s.saves == 2);  // the second press changed nothing

  s.v["audio_volume"] = "0";
  menu.Handle(Input::kLeft, kPad);
  CHECK(s.v["audio_volume"] == "0");
  CHECK(s.saves == 2);
  CHECK(Selected(menu).fraction == 0.0);
}

TEST_CASE("nav: a dragged slider snaps to its step and is saved once, on release", "[nav]") {
  FakeSettings s;
  s.v["audio_volume"] = "100";
  FakeActions a;
  Menu menu(DefaultLayout(), HandheldEnv(), s, a);
  REQUIRE(Select(menu, "sound.volume"));
  const int i = menu.selected();
  menu.SetSliderFraction(i, 0.5);
  CHECK(s.v["audio_volume"] == "50");
  CHECK(s.saves == 0);
  menu.SetSliderFraction(i, 0.52);
  CHECK(s.v["audio_volume"] == "50");
  menu.SetSliderFraction(i, 2.0);  // dragged off the end
  CHECK(s.v["audio_volume"] == "100");
  menu.SetSliderFraction(i, 0.31);
  CHECK(s.v["audio_volume"] == "30");
  CHECK(s.saves == 0);
  menu.ReleaseSlider();
  CHECK(s.saves == 1);
  menu.ReleaseSlider();  // nothing was dragged since
  CHECK(s.saves == 1);
}

TEST_CASE("nav: picture adjustments are not saved until Save look", "[nav]") {
  FakeSettings s;
  s.v["postfx_brightness"] = "0.00";
  FakeActions a;
  Menu menu(DefaultLayout(), HandheldEnv(), s, a);
  REQUIRE(Select(menu, "picture.adjust.brightness"));
  menu.Handle(Input::kRight, kPad);
  CHECK(s.v["postfx_brightness"] == "0.05");
  CHECK(Selected(menu).value == "0.05");
  CHECK(s.saves == 0);
  menu.SetSliderFraction(menu.selected(), 1.0);
  menu.ReleaseSlider();
  CHECK(s.v["postfx_brightness"] == "1.00");
  CHECK(s.saves == 0);
  REQUIRE(Select(menu, "picture.adjust.save"));
  menu.Handle(Input::kAccept, kPad);
  CHECK(a.done == std::vector<ActionId>{ActionId::kSaveLook});
}

TEST_CASE("nav: a sub-page opens with accept and back returns to the row that opened it", "[nav]") {
  FakeSettings s;
  FakeActions a;
  Menu menu(DefaultLayout(), HandheldEnv(), s, a);
  menu.SelectSection(1, kPad);
  const int opener = IndexOf(menu, "picture.adjust_open");
  REQUIRE(opener >= 0);
  MoveTo(menu, opener);
  menu.Handle(Input::kAccept, kPad);
  CHECK(menu.depth() == 1);
  CHECK(std::string(menu.page().id) == "picture.adjust");
  CHECK(menu.selected() == 0);
  menu.Handle(Input::kDown, kPad);
  menu.Handle(Input::kBack, kPad);
  CHECK(menu.depth() == 0);
  CHECK(std::string(menu.page().id) == "picture");
  CHECK(menu.selected() == opener);
  CHECK_FALSE(menu.close_requested());
}

TEST_CASE("nav: back at the top asks to close; close always does", "[nav]") {
  FakeSettings s;
  FakeActions a;
  {
    Menu menu(DefaultLayout(), HandheldEnv(), s, a);
    menu.Handle(Input::kBack, kPad);
    CHECK(menu.close_requested());
  }
  {
    Menu menu(DefaultLayout(), HandheldEnv(), s, a);
    REQUIRE(Select(menu, "picture.adjust.on"));
    menu.Handle(Input::kClose, kPad);
    CHECK(menu.close_requested());
  }
}

TEST_CASE("nav: an action row does its action", "[nav]") {
  FakeSettings s;
  FakeActions a;
  Menu menu(DefaultLayout(), HandheldEnv(), s, a);
  REQUIRE(Select(menu, "game.resume"));
  menu.Handle(Input::kAccept, kPad);
  REQUIRE(Select(menu, "game.quit"));
  menu.Handle(Input::kAccept, kPad);
  REQUIRE(Select(menu, "game.advanced.reset_benchmark"));
  menu.Handle(Input::kAccept, kPad);
  REQUIRE(Select(menu, "game.advanced.change_folder"));
  menu.Handle(Input::kLeft, kPad);   // left and right do nothing on an action
  menu.Handle(Input::kRight, kPad);
  menu.Handle(Input::kAccept, kPad);
  REQUIRE(Select(menu, "game.online_screen"));
  menu.Handle(Input::kAccept, kPad);
  CHECK(a.done == std::vector<ActionId>{ActionId::kResume, ActionId::kQuit, ActionId::kResetBenchmark,
                                        ActionId::kChangeFolder, ActionId::kOnline});
}

TEST_CASE("nav: the restart row comes and goes", "[nav]") {
  FakeSettings s;
  s.v["resolution_scale"] = "1";
  FakeActions a;
  Menu menu(DefaultLayout(), HandheldEnv(), s, a);
  REQUIRE(Select(menu, "picture.drawn"));
  CHECK_FALSE(menu.restart_pending());
  CHECK_FALSE(menu.rows()[0].restart_row);

  menu.Handle(Input::kRight, kPad);
  CHECK(s.v["resolution_scale"] == "2");
  CHECK(menu.restart_pending());
  REQUIRE(menu.rows()[0].restart_row);
  CHECK(menu.rows()[0].label == "RESTART TO APPLY");
  CHECK(std::string(Selected(menu).row->id) == "picture.drawn");  // still on the row it was on

  // It shows on the section's sub-pages too, and not in other sections.
  REQUIRE(Select(menu, "picture.adjust.on"));
  CHECK(menu.rows()[0].restart_row);
  menu.SelectSection(0, kPad);
  CHECK_FALSE(menu.rows()[0].restart_row);
  CHECK(menu.restart_pending());  // still owed; the row is shown where the change was made

  REQUIRE(Select(menu, "picture.drawn"));
  MoveTo(menu, 0);
  menu.Handle(Input::kAccept, kPad);
  CHECK(a.done == std::vector<ActionId>{ActionId::kRestart});

  REQUIRE(Select(menu, "picture.drawn"));
  menu.Handle(Input::kLeft, kPad);
  CHECK(s.v["resolution_scale"] == "1");
  CHECK_FALSE(menu.restart_pending());
  CHECK_FALSE(menu.rows()[0].restart_row);
  CHECK(std::string(Selected(menu).row->id) == "picture.drawn");
}

TEST_CASE("nav: a saved value that is not a listed choice is shown as it is", "[nav]") {
  FakeSettings s;
  s.v["window_width"] = "1366";
  s.v["window_height"] = "768";
  s.v["swap_post_effect"] = "weird";
  FakeActions a;
  Menu menu(DefaultLayout(), DesktopEnv(), s, a);  // the window size is a desktop row
  REQUIRE(Select(menu, "picture.resolution"));
  CHECK(Selected(menu).value == "1366 x 768");
  CHECK(s.sets == 0);
  CHECK(s.saves == 0);

  menu.Handle(Input::kAccept, kPad);  // the list opens with nothing picked out
  REQUIRE(menu.mode() == Menu::Mode::kList);
  CHECK(menu.list_selected() == 0);
  menu.Handle(Input::kBack, kPad);
  CHECK(s.sets == 0);

  menu.Handle(Input::kRight, kPad);  // moves to the listed size nearest the saved one
  CHECK(s.v["window_width"] == "1280");
  CHECK(s.v["window_height"] == "720");
  CHECK(Selected(menu).value == "1280 x 720");
  CHECK(s.saves == 1);

  REQUIRE(Select(menu, "picture.antialiasing"));
  CHECK(Selected(menu).value == "weird");
  menu.Handle(Input::kRight, kPad);  // not a number: the first choice
  CHECK(s.v["swap_post_effect"] == "none");
}

TEST_CASE("nav: a handheld with a scale not on its list shows it and steps to a listed one",
          "[nav]") {
  FakeSettings s;
  s.v["resolution_scale"] = "3";  // set by hand in the settings file
  FakeActions a;
  Menu menu(DefaultLayout(), HandheldEnv(), s, a);
  REQUIRE(Select(menu, "picture.drawn"));
  CHECK(Selected(menu).value == "3");
  CHECK(s.sets == 0);
  menu.Handle(Input::kLeft, kPad);  // to the listed one nearest it
  CHECK(s.v["resolution_scale"] == "2");
  CHECK(Selected(menu).value == "2560 x 1440");
  menu.Handle(Input::kLeft, kPad);
  CHECK(s.v["resolution_scale"] == "1");
  CHECK(Selected(menu).value == "1280 x 720");
}

TEST_CASE("nav: a screen refresh the screen does not offer is shown as it is", "[nav]") {
  FakeSettings s;
  s.v["android_refresh_hz"] = "90";
  FakeActions a;
  Menu menu(DefaultLayout(), HandheldEnv(), s, a);  // offers 60 and 120
  REQUIRE(Select(menu, "picture.refresh"));
  CHECK(Selected(menu).value == "90");
  CHECK(s.sets == 0);
  CHECK_FALSE(menu.restart_pending());
}

TEST_CASE("nav: a controller-button row waits for the next press", "[nav]") {
  FakeSettings s;
  s.v["ge_pad_a"] = "A";
  FakeActions a;
  Menu menu(DefaultLayout(), HandheldEnv(), s, a);
  REQUIRE(Select(menu, "controls.pad.a"));
  CHECK(Selected(menu).value == "A");
  menu.Handle(Input::kAccept, kPad);
  REQUIRE(menu.mode() == Menu::Mode::kCapturePad);
  CHECK(Selected(menu).value == "PRESS A BUTTON");
  const int row = menu.selected();
  menu.Handle(Input::kAccept, kPad);  // pad inputs are not menu inputs while it waits
  menu.Handle(Input::kBack, kPad);
  menu.Handle(Input::kDown, kPad);
  CHECK(menu.mode() == Menu::Mode::kCapturePad);
  CHECK(menu.selected() == row);
  menu.CapturePad("X");
  CHECK(menu.mode() == Menu::Mode::kBrowse);
  CHECK(a.pad == std::vector<std::pair<std::string, std::string>>{{"ge_pad_a", "X"}});

  menu.Handle(Input::kAccept, kPad);
  REQUIRE(menu.mode() == Menu::Mode::kCapturePad);
  menu.Tick(2.0);
  CHECK(menu.mode() == Menu::Mode::kCapturePad);
  menu.Tick(3.1);  // nobody pressed anything
  CHECK(menu.mode() == Menu::Mode::kBrowse);
  CHECK(a.pad.size() == 1);

  menu.Handle(Input::kAccept, kPad);
  REQUIRE(menu.mode() == Menu::Mode::kCapturePad);
  menu.Handle(Input::kBack, kKeys);  // Escape, or Android's Back
  CHECK(menu.mode() == Menu::Mode::kBrowse);
  CHECK(a.pad.size() == 1);
  CHECK_FALSE(menu.close_requested());

  menu.CapturePad("Y");  // not waiting: ignored
  CHECK(a.pad.size() == 1);
}

TEST_CASE("nav: a keyboard-key row takes the next key", "[nav]") {
  FakeSettings s;
  s.v["ge_key_a"] = "Space";
  FakeActions a;
  Menu menu(DefaultLayout(), DesktopEnv(), s, a);
  REQUIRE(Select(menu, "controls.keys.a"));
  CHECK(Selected(menu).value == "Space");
  menu.Handle(Input::kAccept, kKeys);
  REQUIRE(menu.mode() == Menu::Mode::kCaptureKey);
  CHECK(Selected(menu).value == "PRESS A KEY");
  menu.CaptureKey("F");
  CHECK(menu.mode() == Menu::Mode::kBrowse);
  CHECK(s.v["ge_key_a"] == "F");
  CHECK(s.saves == 1);

  menu.Handle(Input::kAccept, kKeys);
  REQUIRE(menu.mode() == Menu::Mode::kCaptureKey);
  menu.Tick(60.0);  // a key has no time limit
  CHECK(menu.mode() == Menu::Mode::kCaptureKey);
  menu.Handle(Input::kBack, kKeys);
  CHECK(menu.mode() == Menu::Mode::kBrowse);
  CHECK(s.v["ge_key_a"] == "F");
  CHECK(s.saves == 1);
}

TEST_CASE("nav: text rows check what was typed", "[nav]") {
  FakeSettings s;
  s.v["ge_username"] = "Natalya";
  s.v["ge_online_server"] = "10.0.0.2";
  s.v["ge_online_port"] = "31000";
  FakeActions a;
  Menu menu(DefaultLayout(), DesktopEnv(), s, a);

  REQUIRE(Select(menu, "game.online.name"));
  menu.Handle(Input::kAccept, kKeys);
  REQUIRE(menu.mode() == Menu::Mode::kText);
  CHECK(menu.text() == "Natalya");
  menu.CommitText("");  // a name is needed: keep the old one
  CHECK(menu.mode() == Menu::Mode::kBrowse);
  CHECK(s.v["ge_username"] == "Natalya");
  CHECK(s.saves == 0);
  menu.Handle(Input::kAccept, kKeys);
  menu.CommitText("Bond");
  CHECK(s.v["ge_username"] == "Bond");
  CHECK(s.saves == 1);
  menu.Handle(Input::kAccept, kKeys);
  menu.CommitText("AlecTrevelyanJanus006");  // 21 letters, the limit is 15
  CHECK(s.v["ge_username"] == "AlecTrevelyanJa");
  menu.Handle(Input::kAccept, kKeys);
  menu.Handle(Input::kBack, kKeys);
  CHECK(menu.mode() == Menu::Mode::kBrowse);
  CHECK(s.v["ge_username"] == "AlecTrevelyanJa");
  CHECK_FALSE(menu.close_requested());

  REQUIRE(Select(menu, "game.online.server"));
  menu.Handle(Input::kAccept, kKeys);
  menu.CommitText("");
  CHECK(s.v["ge_online_server"] == "127.0.0.1");

  REQUIRE(Select(menu, "game.online.port"));
  for (const char* bad : {"99999", "abc", "0", "", "12a"}) {
    s.v["ge_online_port"] = "4000";
    menu.Handle(Input::kAccept, kKeys);
    menu.CommitText(bad);
    INFO(bad);
    CHECK(s.v["ge_online_port"] == "31000");
  }
  menu.Handle(Input::kAccept, kKeys);
  menu.CommitText("4000");
  CHECK(s.v["ge_online_port"] == "4000");
  CHECK(menu.restart_pending());
}

TEST_CASE("nav: tapping selects, and acts on what it selects", "[nav]") {
  FakeSettings s;
  s.v["ge_fps_overlay"] = "false";
  s.v["audio_volume"] = "100";
  FakeActions a;
  Menu menu(DefaultLayout(), HandheldEnv(), s, a);
  menu.SelectSection(1, kTouch);
  CHECK(menu.section() == 1);
  menu.SelectSection(9, kTouch);  // no such section
  CHECK(menu.section() == 1);

  const int toggle = IndexOf(menu, "picture.framerate");
  REQUIRE(toggle >= 0);
  menu.ActivateRow(toggle, kTouch);
  CHECK(menu.selected() == toggle);
  CHECK(s.v["ge_fps_overlay"] == "true");

  const int opener = IndexOf(menu, "picture.adjust_open");
  menu.ActivateRow(opener, kTouch);
  CHECK(menu.depth() == 1);

  menu.SelectSection(0, kTouch);
  menu.ActivateRow(0, kTouch);  // a tap on a slider's row selects it and changes nothing
  CHECK(s.v["audio_volume"] == "100");
  menu.ActivateRow(57, kTouch);  // no such row
  CHECK(menu.selected() == 0);

  menu.SelectSection(1, kTouch);
  menu.ActivateRow(IndexOf(menu, "picture.antialiasing"), kTouch);
  REQUIRE(menu.mode() == Menu::Mode::kList);
  menu.PickOption(2);
  CHECK(menu.mode() == Menu::Mode::kBrowse);
  CHECK(s.v["swap_post_effect"] == "fxaa_extreme");
  menu.PickOption(1);  // no list is open: ignored
  CHECK(s.v["swap_post_effect"] == "fxaa_extreme");
}

TEST_CASE("nav: the last device used is remembered", "[nav]") {
  FakeSettings s;
  FakeActions a;
  Menu menu(DefaultLayout(), HandheldEnv(), s, a);
  menu.Handle(Input::kDown, kPad);
  CHECK(menu.last_device() == Device::kPad);
  menu.Handle(Input::kDown, kKeys);
  CHECK(menu.last_device() == Device::kKeyboard);
  menu.ActivateRow(0, kTouch);
  CHECK(menu.last_device() == Device::kTouch);
  menu.SelectSection(1, kPad);
  CHECK(menu.last_device() == Device::kPad);
  menu.NoteDevice(Device::kKeyboard);  // what the menu was opened with
  CHECK(menu.last_device() == Device::kKeyboard);
}

TEST_CASE("nav: an open list scrolls under the wheel or a dragging finger", "[nav]") {
  FakeSettings s;
  s.v["@picture_style"] = "0";
  FakeActions a;
  Menu menu(DefaultLayout(), TenStylesEnv(), s, a);
  REQUIRE(Select(menu, "picture.style"));
  menu.Handle(Input::kAccept, kPad);
  REQUIRE(menu.mode() == Menu::Mode::kList);
  REQUIRE(menu.list().size() == 10);
  menu.Scroll(1);
  CHECK(menu.list_top() == 1);
  CHECK(menu.list_selected() == 1);  // the selection is carried along, staying in view
  menu.Scroll(100);
  CHECK(menu.list_top() == 4);
  CHECK(menu.list_selected() == 4);
  menu.Scroll(-2);
  CHECK(menu.list_top() == 2);
  CHECK(menu.list_selected() == 4);
  menu.Scroll(-100);
  CHECK(menu.list_top() == 0);
  CHECK(menu.list_selected() == 4);
  CHECK(s.sets == 0);
  CHECK(menu.scroll_top() == 0);  // the page under the list did not move
}

TEST_CASE("nav: a picture style is applied by its index", "[nav]") {
  FakeSettings s;
  s.v["@picture_style"] = "0";
  FakeActions a;
  Menu menu(DefaultLayout(), HandheldEnv(), s, a);
  REQUIRE(Select(menu, "picture.style"));
  CHECK(Selected(menu).value == "OFF");
  menu.Handle(Input::kAccept, kPad);
  REQUIRE(menu.mode() == Menu::Mode::kList);
  CHECK(menu.list() == std::vector<std::string>{"OFF", "FILM"});
  menu.PickOption(1);
  CHECK(s.v["@picture_style"] == "1");
  CHECK(Selected(menu).value == "FILM");

  s.v["@picture_style"] = "";  // adjusted by hand since
  CHECK(Selected(menu).value == "CUSTOM");
}

TEST_CASE("nav: rows hidden on this platform cannot be reached", "[nav]") {
  FakeSettings s;
  FakeActions a;
  for (const Env& env : {HandheldEnv(), DesktopEnv()}) {
    Menu menu(DefaultLayout(), env, s, a);
    for (int section = 0; section < 4; ++section) {
      menu.SelectSection(section, kPad);
      for (const RowView& view : menu.rows()) {
        INFO(view.row->id);
        CHECK(Visible(*view.row, env));
      }
    }
    CHECK(Select(menu, "game.online.name") == !env.android);
    CHECK(Select(menu, "controls.touch.show") == env.android);
    CHECK(Select(menu, "game.advanced.change_folder") == env.android);
    CHECK(Select(menu, "game.online_screen") == env.android);
  }
}

TEST_CASE("nav: numbers are read and written the same where the decimal mark is a comma", "[nav]") {
  // Some systems switch the program to the user's own number format at
  // startup. Settings are always stored with a full stop.
  const std::string before = std::setlocale(LC_NUMERIC, nullptr);
  const char* comma = nullptr;
  for (const char* name : {"de-DE", "de_DE.UTF-8", "de_DE", "German_Germany.1252", "fr-FR"}) {
    if (std::setlocale(LC_NUMERIC, name) != nullptr) {
      comma = name;
      break;
    }
  }
  if (comma == nullptr) {
    SKIP("no comma-decimal number format is installed here");
  }
  FakeSettings s;
  s.v["postfx_brightness"] = "0.50";
  s.v["ge_touch_look_sens"] = "2.5";
  FakeActions a;
  Menu menu(DefaultLayout(), HandheldEnv(), s, a);
  REQUIRE(Select(menu, "picture.adjust.brightness"));
  const std::string shown = Selected(menu).value;
  const double fraction = Selected(menu).fraction;
  menu.Handle(Input::kRight, kPad);
  const std::string stepped = s.v["postfx_brightness"];
  REQUIRE(Select(menu, "controls.touch.speed"));
  menu.Handle(Input::kLeft, kPad);
  const std::string speed = s.v["ge_touch_look_sens"];
  std::setlocale(LC_NUMERIC, before.c_str());

  CHECK(shown == "0.50");
  CHECK(fraction == 0.75);
  CHECK(stepped == "0.55");
  CHECK(speed == "2.4");
}

// A value saved by hand can be longer than the row lets anyone type. What is
// handed to the text box must already fit the row, or the box is given more
// than it has room for.
TEST_CASE("nav: a saved text longer than its row allows is cut when typing begins", "[nav]") {
  FakeSettings s;
  s.v["ge_username"] = std::string(40, 'x');
  s.v["ge_online_server"] = std::string(79, 's');
  s.v["ge_online_port"] = "-2147483648";
  FakeActions a;
  Menu menu(DefaultLayout(), DesktopEnv(), s, a);

  for (const char* id : {"game.online.name", "game.online.server", "game.online.port"}) {
    INFO(id);
    REQUIRE(Select(menu, id));
    const int limit = Selected(menu).row->max_len;
    REQUIRE(limit > 0);
    const std::string saved = s.v[Selected(menu).row->setting];
    REQUIRE(saved.size() > static_cast<size_t>(limit));
    menu.Handle(Input::kAccept, kKeys);
    REQUIRE(menu.mode() == Menu::Mode::kText);
    CHECK(menu.text() == saved.substr(0, static_cast<size_t>(limit)));
    menu.Handle(Input::kBack, kKeys);  // looking changes nothing
    CHECK(s.v[Selected(menu).row->setting] == saved);
  }
  CHECK(s.sets == 0);
  CHECK(s.saves == 0);
}

// The restart row appears above the rows, so everything moves down one place
// under the finger that made the change. A second tap in the same place must
// not restart the game.
TEST_CASE("nav: a tap where the restart row has just appeared does not restart", "[nav]") {
  FakeSettings s;
  s.v["resolution_scale"] = "1";
  FakeActions a;
  Menu menu(DefaultLayout(), HandheldEnv(), s, a);
  menu.SelectSection(1, kTouch);
  const int drawn = IndexOf(menu, "picture.drawn");
  REQUIRE(drawn >= 0);
  menu.ActivateRow(drawn, kTouch);
  REQUIRE(menu.mode() == Menu::Mode::kList);
  menu.PickOption(1);
  REQUIRE(menu.rows()[0].restart_row);

  menu.ActivateRow(0, kTouch);  // the same instant
  CHECK(a.done.empty());
  menu.Tick(Menu::kRestartGuardSeconds * 0.5);
  menu.ActivateRow(0, kTouch);  // still too soon
  CHECK(a.done.empty());
  CHECK(std::string(Selected(menu).row->id) == "picture.drawn");  // and nothing moved

  menu.Tick(Menu::kRestartGuardSeconds * 0.5);
  menu.ActivateRow(0, kTouch);  // it has been there to be seen
  CHECK(a.done == std::vector<ActionId>{ActionId::kRestart});
}

// The row is new again each time it comes back, and a controller is not held
// up: its highlight stays on the row that was changed, so reaching the restart
// row takes a deliberate move.
TEST_CASE("nav: the restart row's wait starts again when it reappears, and is for taps only", "[nav]") {
  FakeSettings s;
  s.v["resolution_scale"] = "1";
  FakeActions a;
  Menu menu(DefaultLayout(), HandheldEnv(), s, a);
  REQUIRE(Select(menu, "picture.drawn"));
  menu.Handle(Input::kRight, kPad);
  REQUIRE(menu.rows()[0].restart_row);
  menu.Tick(Menu::kRestartGuardSeconds);
  menu.Handle(Input::kLeft, kPad);  // changed back: the row goes
  REQUIRE_FALSE(menu.rows()[0].restart_row);
  menu.Tick(0.016);
  menu.Handle(Input::kRight, kPad);  // and comes back
  REQUIRE(menu.rows()[0].restart_row);

  menu.ActivateRow(0, kTouch);
  CHECK(a.done.empty());

  MoveTo(menu, 0);
  menu.Handle(Input::kAccept, kPad);
  CHECK(a.done == std::vector<ActionId>{ActionId::kRestart});
}

// Android's Back, and Escape. Until the game's picture is up there is only a
// loading or an error screen, drawn over where the menu would be: a menu opened
// then cannot be seen, so Back leaves the game instead, as the error screen
// tells the player to.
TEST_CASE("back: it leaves before the game is on screen, and works the menu after", "[nav][back]") {
  CHECK(WhatBackDoes(/*menu_open=*/false, /*game_on_screen=*/false) == BackAction::kLeaveGame);
  CHECK(WhatBackDoes(false, true) == BackAction::kOpenMenu);
  CHECK(WhatBackDoes(true, true) == BackAction::kStepBackInMenu);
  // A menu that is open is always answered, whatever the screen is said to be.
  CHECK(WhatBackDoes(true, false) == BackAction::kStepBackInMenu);
}
