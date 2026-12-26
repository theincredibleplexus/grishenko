/**
 * @file        tests/unit/graphics/command_idle_test.cpp
 * @brief       Unit tests for rex::graphics::CommandIdleWait, how long the
 *              graphics command thread waits when it has run out of commands.
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 */

#include <chrono>
#include <cstdint>

#include <catch2/catch_test_macros.hpp>

#include <rex/graphics/command_idle.h>

using rex::graphics::CommandIdleWait;
using std::chrono::milliseconds;

TEST_CASE("Out of commands, the command thread first only yields", "[command_idle]") {
  REQUIRE(CommandIdleWait(0) == milliseconds(0));
  REQUIRE(CommandIdleWait(1) == milliseconds(0));
  REQUIRE(CommandIdleWait(500) == milliseconds(0));
}

TEST_CASE("Still out of commands, it waits five milliseconds at a time for a second",
          "[command_idle]") {
  REQUIRE(CommandIdleWait(501) == milliseconds(5));
  REQUIRE(CommandIdleWait(600) == milliseconds(5));
  REQUIRE(CommandIdleWait(700) == milliseconds(5));
}

TEST_CASE("Idle for longer than that, it waits a tenth of a second at a time", "[command_idle]") {
  REQUIRE(CommandIdleWait(701) == milliseconds(100));
  REQUIRE(CommandIdleWait(100000) == milliseconds(100));
  REQUIRE(CommandIdleWait(UINT32_MAX) == milliseconds(100));
}
