// The rules for how strong the game's rumble is passed on.

#include <catch2/catch_test_macros.hpp>

#include <cstdint>

#include "ge_rumble_rules.h"

using ge::rumble::Scaled;
using ge::rumble::WithFromSetting;

TEST_CASE("rumble: switched off, nothing is passed on", "[rumble]") {
  CHECK(Scaled(65535, false, 100.0) == 0);
  CHECK(Scaled(1, false, 200.0) == 0);
  CHECK(Scaled(0, false, 100.0) == 0);
}

TEST_CASE("rumble: at full strength it is passed on as the game asked", "[rumble]") {
  for (const int speed : {0, 1, 257, 30000, 65535}) {
    CHECK(Scaled(static_cast<uint16_t>(speed), true, 100.0) == speed);
  }
}

TEST_CASE("rumble: the strength is a percentage of what the game asked", "[rumble]") {
  CHECK(Scaled(40000, true, 50.0) == 20000);
  CHECK(Scaled(65535, true, 10.0) == 6554);
  CHECK(Scaled(40000, true, 0.0) == 0);
}

TEST_CASE("rumble: turned up past full it stops at the most a motor can do", "[rumble]") {
  CHECK(Scaled(20000, true, 200.0) == 40000);
  CHECK(Scaled(40000, true, 200.0) == 65535);
  CHECK(Scaled(65535, true, 150.0) == 65535);
}

TEST_CASE("rumble: a small request is not lost by turning it down", "[rumble]") {
  // Nothing means stop to a controller; a request must not turn into one.
  CHECK(Scaled(3, true, 10.0) == 1);
  CHECK(Scaled(1, true, 1.0) == 1);
}

TEST_CASE("rumble: a strength out of range is brought back into it", "[rumble]") {
  CHECK(Scaled(40000, true, -50.0) == 0);
  CHECK(Scaled(20000, true, 5000.0) == 40000);
}

TEST_CASE("rumble: where it goes is read from the setting's words", "[rumble]") {
  CHECK(WithFromSetting("auto") == ge::rumble::With::kAutomatic);
  CHECK(WithFromSetting("controller") == ge::rumble::With::kController);
  CHECK(WithFromSetting("device") == ge::rumble::With::kDevice);
  CHECK(WithFromSetting("DEVICE") == ge::rumble::With::kDevice);
  CHECK(WithFromSetting("") == ge::rumble::With::kAutomatic);
  CHECK(WithFromSetting("somewhere") == ge::rumble::With::kAutomatic);
}
