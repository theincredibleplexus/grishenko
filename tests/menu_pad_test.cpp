// Turning the controller's state into menu inputs.

#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "ge_pad_snapshot.h"
#include "menu/ge_menu_pad.h"

using namespace ge::menu;
using In = std::vector<Input>;

namespace {

constexpr uint16_t kPadUp = 0x0001;
constexpr uint16_t kPadDown = 0x0002;
constexpr uint16_t kPadLeft = 0x0004;
constexpr uint16_t kPadRight = 0x0008;
constexpr uint16_t kPadLB = 0x0100;
constexpr uint16_t kPadRB = 0x0200;
constexpr uint16_t kPadA = 0x1000;
constexpr uint16_t kPadB = 0x2000;

PadSample Buttons(uint16_t buttons) {
  PadSample s;
  s.buttons = buttons;
  return s;
}

PadSample Stick(int x, int y) {
  PadSample s;
  s.lx = static_cast<int8_t>(x);
  s.ly = static_cast<int8_t>(y);
  return s;
}

}  // namespace

TEST_CASE("pad: a button press is reported once however long it is held", "[pad]") {
  PadReader pad;
  CHECK(pad.Update(Buttons(kPadA), 0.2) == In{Input::kAccept});
  CHECK(pad.Update(Buttons(kPadA), 0.2) == In{});
  CHECK(pad.Update(Buttons(kPadA), 0.2) == In{});
  CHECK(pad.Update(Buttons(0), 0.2) == In{});
  CHECK(pad.Update(Buttons(kPadB), 0.2) == In{Input::kBack});
  CHECK(pad.Update(Buttons(kPadB | kPadLB), 0.2) == In{Input::kPrevSection});
  CHECK(pad.Update(Buttons(kPadRB), 5.0) == In{Input::kNextSection});
  CHECK(pad.Update(Buttons(kPadRB), 5.0) == In{});
}

TEST_CASE("pad: directions repeat, first after 0.40 s then every 0.09 s", "[pad]") {
  {
    PadReader pad;
    CHECK(pad.Update(Buttons(kPadDown), 0.10) == In{Input::kDown});  // update 1
    CHECK(pad.Update(Buttons(kPadDown), 0.10) == In{});
    CHECK(pad.Update(Buttons(kPadDown), 0.10) == In{});
    CHECK(pad.Update(Buttons(kPadDown), 0.10) == In{});
    CHECK(pad.Update(Buttons(kPadDown), 0.10) == In{Input::kDown});  // 0.40 s held
    CHECK(pad.Update(Buttons(kPadDown), 0.10) == In{Input::kDown});
    CHECK(pad.Update(Buttons(0), 0.10) == In{});
    CHECK(pad.Update(Buttons(kPadDown), 0.10) == In{Input::kDown});  // a new press starts over
    CHECK(pad.Update(Buttons(kPadDown), 0.10) == In{});
  }
  {
    PadReader pad;
    CHECK(pad.Update(Buttons(kPadUp), 0.05) == In{Input::kUp});
    for (int i = 0; i < 7; ++i) {
      CHECK(pad.Update(Buttons(kPadUp), 0.05) == In{});  // 0.05 .. 0.35 s
    }
    CHECK(pad.Update(Buttons(kPadUp), 0.05) == In{Input::kUp});  // 0.40 s
    CHECK(pad.Update(Buttons(kPadUp), 0.05) == In{});            // 0.05 s more
    CHECK(pad.Update(Buttons(kPadUp), 0.05) == In{Input::kUp});  // 0.10 s more: past 0.09
  }
  {
    // One very long frame is one step, not a burst.
    PadReader pad;
    CHECK(pad.Update(Buttons(kPadRight), 0.016) == In{Input::kRight});
    CHECK(pad.Update(Buttons(kPadRight), 3.0) == In{Input::kRight});
    CHECK(pad.Update(Buttons(kPadRight), 0.016) == In{});
  }
}

TEST_CASE("pad: the stick acts like the d-pad, with a dead zone and no chatter", "[pad]") {
  PadReader pad;
  CHECK(pad.Update(Stick(0, -70), 0.05) == In{Input::kDown});
  CHECK(pad.Update(Stick(0, -50), 0.05) == In{});  // eased off, still down
  CHECK(pad.Update(Stick(0, -30), 0.05) == In{});  // let go
  CHECK(pad.Update(Stick(0, -50), 0.05) == In{});  // not far enough to count again
  CHECK(pad.Update(Stick(0, -70), 0.05) == In{Input::kDown});
  CHECK(pad.Update(Stick(70, 0), 0.05) == In{Input::kRight});
  CHECK(pad.Update(Stick(0, 70), 0.05) == In{Input::kUp});
  CHECK(pad.Update(Stick(-70, 0), 0.05) == In{Input::kLeft});
  CHECK(pad.Update(Stick(0, 0), 0.05) == In{});
  CHECK(pad.Update(Stick(-128, 0), 0.05) == In{Input::kLeft});
}

TEST_CASE("pad: a stick pushed at an angle moves one way, the way it leans most", "[pad]") {
  PadReader pad;
  CHECK(pad.Update(Stick(70, -110), 0.05) == In{Input::kDown});  // scrolling down, not changing a value
  CHECK(pad.Update(Stick(100, -90), 0.05) == In{});              // still down until it is let go
  CHECK(pad.Update(Stick(0, 0), 0.05) == In{});
  CHECK(pad.Update(Stick(110, -70), 0.05) == In{Input::kRight});
}

TEST_CASE("pad: what is held when the menu opens does not count until released", "[pad]") {
  PadReader pad;
  pad.Reset();
  CHECK(pad.Update(Buttons(kPadA | kPadDown), 0.2) == In{});
  CHECK(pad.Update(Buttons(kPadA | kPadDown), 0.2) == In{});
  CHECK(pad.Update(Buttons(kPadA | kPadDown), 0.2) == In{});  // held past the repeat time: still nothing
  CHECK(pad.Update(Buttons(0), 0.2) == In{});
  CHECK(pad.Update(Buttons(kPadA), 0.2) == In{Input::kAccept});

  pad.Reset();
  CHECK(pad.Update(Stick(0, -100), 0.2) == In{});
  CHECK(pad.Update(Stick(0, -100), 0.5) == In{});
  CHECK(pad.Update(Stick(0, 0), 0.2) == In{});
  CHECK(pad.Update(Stick(0, -100), 0.2) == In{Input::kDown});

  pad.Reset();
  CHECK(pad.Update(Buttons(kPadB), 0.2) == In{});
  CHECK(pad.Update(Buttons(kPadB | kPadA), 0.2) == In{Input::kAccept});  // a new press counts at once
}

TEST_CASE("pad: d-pad and stick together count once", "[pad]") {
  PadReader pad;
  PadSample both = Stick(0, -100);
  both.buttons = kPadDown;
  CHECK(pad.Update(both, 0.05) == In{Input::kDown});
  CHECK(pad.Update(Buttons(kPadDown), 0.05) == In{});  // the stick let go, the d-pad did not
  CHECK(pad.Update(Buttons(0), 0.05) == In{});
}

TEST_CASE("pad: a snapshot survives packing", "[pad]") {
  using namespace ge::inputmap;
  Snapshot s;
  s.buttons = 0xF3FF;
  s.left_trigger = 255;
  s.right_trigger = 1;
  s.left_x = -127;
  s.left_y = 127;
  const Snapshot back = UnpackSnapshot(PackSnapshot(s));
  CHECK(back.buttons == 0xF3FF);
  CHECK(back.left_trigger == 255);
  CHECK(back.right_trigger == 1);
  CHECK(back.left_x == -127);
  CHECK(back.left_y == 127);
  CHECK(PackSnapshot(Snapshot{}) == 0);

  CHECK(StickToByte(-32768) == -127);
  CHECK(StickToByte(32767) == 127);
  CHECK(StickToByte(0) == 0);
  CHECK(StickToByte(16384) == 63);
  CHECK(StickToByte(-16384) == -63);
}
