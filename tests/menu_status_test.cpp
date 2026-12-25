// The clock and the battery reading at the foot of the menu's left column.

#include <catch2/catch_test_macros.hpp>

#include "menu/ge_menu_status.h"

using namespace ge::menu;

TEST_CASE("status: the clock on a 24 hour device", "[status]") {
  CHECK(ClockFor(21, 5, true) == Clock{true, "21", "05", ""});
  CHECK(ClockFor(0, 0, true) == Clock{true, "00", "00", ""});
  CHECK(ClockFor(9, 30, true) == Clock{true, "09", "30", ""});
  CHECK(ClockFor(23, 59, true) == Clock{true, "23", "59", ""});
}

TEST_CASE("status: the clock on a 12 hour device", "[status]") {
  CHECK(ClockFor(0, 5, false) == Clock{true, "12", "05", "AM"});
  CHECK(ClockFor(9, 30, false) == Clock{true, "9", "30", "AM"});
  CHECK(ClockFor(11, 59, false) == Clock{true, "11", "59", "AM"});
  CHECK(ClockFor(12, 0, false) == Clock{true, "12", "00", "PM"});
  CHECK(ClockFor(13, 7, false) == Clock{true, "1", "07", "PM"});
  CHECK(ClockFor(23, 59, false) == Clock{true, "11", "59", "PM"});
}

TEST_CASE("status: a time that is not one shows no clock", "[status]") {
  for (const auto& [h, m] : {std::pair{24, 0}, {-1, 0}, {3, 60}, {3, -1}}) {
    INFO(h << ":" << m);
    CHECK_FALSE(ClockFor(h, m, true).known);
    CHECK_FALSE(ClockFor(h, m, false).known);
  }
}

// The shell sends one number: the charge in percent, plus 1000 while charging,
// or -1 where it cannot say (a desktop).
TEST_CASE("status: the battery from the shell's number", "[status]") {
  CHECK(BatteryFor(82) == Battery{true, 82, false});
  CHECK(BatteryFor(1082) == Battery{true, 82, true});
  CHECK(BatteryFor(0) == Battery{true, 0, false});
  CHECK(BatteryFor(100) == Battery{true, 100, false});
  CHECK(BatteryFor(1100) == Battery{true, 100, true});
  for (int raw : {-1, -5, 101, 999, 1101, 2000, 100000}) {
    INFO(raw);
    CHECK_FALSE(BatteryFor(raw).known);
  }
}

TEST_CASE("status: a battery running out is marked, unless it is charging", "[status]") {
  CHECK(RunningOut(Battery{true, 15, false}));
  CHECK(RunningOut(Battery{true, 3, false}));
  CHECK_FALSE(RunningOut(Battery{true, 16, false}));
  CHECK_FALSE(RunningOut(Battery{true, 5, true}));
  CHECK_FALSE(RunningOut(Battery{false, 0, false}));
}
