// What Android's Back (and Escape) does, from where things stand.
//
// Unit-tested in tests/menu_nav_test.cpp.

#pragma once

#include <cstdint>

namespace ge::menu {

enum class BackAction : uint8_t {
  kStepBackInMenu,  // the menu is open: go back a level, or close it from the top
  kOpenMenu,
  kLeaveGame,
};

// game_on_screen is false while a loading or an error screen covers the game:
// a menu opened then could not be seen, and Back would seem to do nothing on a
// screen whose only advice is to close the app.
constexpr BackAction WhatBackDoes(bool menu_open, bool game_on_screen) {
  if (menu_open) {
    return BackAction::kStepBackInMenu;
  }
  return game_on_screen ? BackAction::kOpenMenu : BackAction::kLeaveGame;
}

}  // namespace ge::menu
