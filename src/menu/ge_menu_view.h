// Draws the pause menu: a manila dossier with the logo printed on it, the
// sections down its left column and the page of rows on the right.
//
// Drawing only. Where things sit comes from Metrics, what they say from Menu.

#pragma once

#include <string>

#include <imgui.h>

#include "ge_menu_assets.h"
#include "ge_menu_metrics.h"
#include "ge_menu_nav.h"

namespace ge::menu {

struct ViewState {
  // True only while the game underneath is really stopped; the caption
  // "GAME PAUSED" is drawn then and never otherwise.
  bool game_held = false;
  // A short message shown in place of the selected row's note ("Saved").
  std::string flash;
  // The controller button that closes the menu, as the hint bar should name
  // it ("SELECT"). Empty: no such button.
  std::string close_button;
};

void DrawMenu(ImDrawList* dl, const Menu& menu, const Metrics& metrics, const Fonts& fonts,
              const Logo& logo, const ViewState& state);

// How a controller button's stored name is shown ("DUp" is "D PAD UP").
std::string PadButtonLabel(std::string_view source);

}  // namespace ge::menu
