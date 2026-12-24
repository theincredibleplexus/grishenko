// ge - ReXGlue Recompiled Project
//
// What each weapon is called on the weapon wheel.
//
// The numbers are the game's own (the same ones the weapon bridge in
// ge_gamestate.cpp reads). The names are spelled with letters, digits and
// spaces only, because the display font has nothing else: "PP7 SILENCED" and
// not "PP7 (silenced)".

#pragma once

#include <string>

namespace ge {

// Never null. A number with no name here comes back as an empty string; the
// caller then shows the number.
constexpr const char* WeaponName(int id) {
  switch (id) {
    case 0:  return "NO WEAPON";
    case 1:  return "UNARMED";
    case 2:  return "HUNTING KNIFE";
    case 3:  return "THROWING KNIFE";
    case 4:  return "PP7";
    case 5:  return "PP7 SILENCED";
    case 6:  return "DD44 DOSTOVEI";
    case 7:  return "KLOBB";
    case 8:  return "KF7 SOVIET";
    case 9:  return "ZMG 9MM";
    case 10: return "D5K DEUTSCHE";
    case 11: return "D5K SILENCED";
    case 12: return "PHANTOM";
    case 13: return "AR33 RIFLE";
    case 14: return "RCP90";
    case 15: return "SHOTGUN";
    case 16: return "AUTO SHOTGUN";
    case 17: return "SNIPER RIFLE";
    case 18: return "COUGAR MAGNUM";
    case 19: return "GOLDEN GUN";
    case 20: return "SILVER PP7";
    case 21: return "GOLD PP7";
    case 22: return "MOONRAKER LASER";
    case 23: return "WATCH LASER";
    case 24: return "GRENADE LAUNCHER";
    case 25: return "ROCKET LAUNCHER";
    case 26: return "HAND GRENADE";
    case 27: return "TIMED MINE";
    case 28: return "PROXIMITY MINE";
    case 29: return "REMOTE MINE";
    case 30: return "DETONATOR";
    case 31: return "TASER";
    default: return "";
  }
}

// What to show for a weapon: its name, or its number if it has none here.
inline std::string WeaponLabel(int id) {
  const char* name = WeaponName(id);
  if (name[0] != '\0') {
    return name;
  }
  return "ITEM " + std::to_string(id);
}

}  // namespace ge
