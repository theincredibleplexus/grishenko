// Stand-ins for the game's settings and actions, and a way to walk the menu
// to a row by its id using only the inputs a player has.

#pragma once

#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "menu/ge_menu_nav.h"

namespace ge::menu::testing {

struct FakeSettings : SettingsPort {
  std::map<std::string, std::string, std::less<>> v;      // current values
  std::map<std::string, std::string, std::less<>> start;  // first value seen for each name
  int sets = 0;
  int saves = 0;

  std::string Get(std::string_view name) override {
    auto it = v.find(name);
    return it == v.end() ? std::string() : it->second;
  }
  std::string StartValue(std::string_view name) override {
    auto it = start.find(name);
    if (it == start.end()) {
      it = start.emplace(std::string(name), Get(name)).first;
    }
    return it->second;
  }
  void Set(std::string_view name, std::string_view value) override {
    ++sets;
    v[std::string(name)] = std::string(value);
  }
  void Save() override { ++saves; }
};

struct FakeActions : ActionsPort {
  std::vector<ActionId> done;
  std::vector<std::pair<std::string, std::string>> pad;

  void Do(ActionId id) override { done.push_back(id); }
  void AssignPad(std::string_view setting, std::string_view source) override {
    pad.emplace_back(std::string(setting), std::string(source));
  }
};

inline Env DesktopEnv() {
  Env e;
  e.second_screen = true;
  e.picture_styles = {"Off", "Film"};
  return e;
}

inline Env HandheldEnv() {
  Env e;
  e.android = true;
  e.refresh_rates = {60, 120};
  e.picture_styles = {"Off", "Film"};
  return e;
}

// A handheld whose game offers ten picture styles: the menu's one long list.
inline Env TenStylesEnv() {
  Env e = HandheldEnv();
  e.picture_styles = {"Off", "One", "Two", "Three", "Four", "Five", "Six", "Seven", "Eight", "Nine"};
  return e;
}

inline int IndexOf(const Menu& menu, std::string_view id) {
  const std::vector<RowView> rows = menu.rows();
  for (size_t i = 0; i < rows.size(); ++i) {
    if (id == rows[i].row->id) {
      return static_cast<int>(i);
    }
  }
  return -1;
}

inline void MoveTo(Menu& menu, int index) {
  for (int guard = 0; guard < 200 && menu.selected() < index; ++guard) {
    menu.Handle(Input::kDown, Device::kPad);
  }
  for (int guard = 0; guard < 200 && menu.selected() > index; ++guard) {
    menu.Handle(Input::kUp, Device::kPad);
  }
}

// Looks on the page showing, then in each sub-page it can open.
inline bool FindFromHere(Menu& menu, std::string_view id) {
  const int here = IndexOf(menu, id);
  if (here >= 0) {
    MoveTo(menu, here);
    return true;
  }
  const size_t count = menu.rows().size();
  for (size_t i = 0; i < count; ++i) {
    if (menu.rows()[i].row->kind != RowKind::kSubPage) {
      continue;
    }
    MoveTo(menu, static_cast<int>(i));
    menu.Handle(Input::kAccept, Device::kPad);
    if (FindFromHere(menu, id)) {
      return true;
    }
    menu.Handle(Input::kBack, Device::kPad);
  }
  return false;
}

// Walks to a row from wherever the menu is. False if this platform has no such row.
inline bool Select(Menu& menu, std::string_view id) {
  for (int s = 0; s < 4; ++s) {
    menu.SelectSection(s, Device::kPad);
    if (FindFromHere(menu, id)) {
      return true;
    }
  }
  return false;
}

inline RowView Selected(const Menu& menu) {
  return menu.rows()[static_cast<size_t>(menu.selected())];
}

}  // namespace ge::menu::testing
