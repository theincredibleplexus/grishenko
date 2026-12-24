// ge - ReXGlue Recompiled Project
//
// The weapon wheel at work: fed the first controller by the game's own
// thread, it decides what the game sees of the weapon button, asks for the
// chosen weapon, and keeps a picture of itself for whoever draws it. The
// rules are in ge_wheel_rules.h.

#pragma once

#include <functional>

#include "ge_wheel_rules.h"

namespace ge::wheel {

// The first controller as the game is about to read it, as far as the wheel
// cares: the game's weapon button, the left stick and the d-pad.
struct Pad {
  bool button = false;
  int stick_x = 0;
  int stick_y = 0;  // up is positive
  uint8_t dpad = 0;
};

// The game's thread, with every reading of the first controller and before
// the game acts on it. Says what to change in that reading.
//
// in_play is asked only while the weapon button is down or the wheel is
// busy: true if a mission is being played and the player has control (not the
// watch, not a cutscene).
Out OnPad(const Pad& pad, bool (*in_play)(void* context), void* context);

// What the wheel is showing.
struct View {
  bool open = false;
  Places places;
  int pointed = -1;
  int in_hand = -1;        // the place of the weapon in hand
  uint32_t opened_ms = 0;  // by NowMs
  uint32_t seen_ms = 0;    // the last reading of the controller, by NowMs
};
View GetView();  // any thread

// Closes it without choosing (the settings menu is opening). Any thread.
void Close();

// Called when the wheel opens or closes, on whichever thread caused it. The
// drawing is put up and taken down from this.
void SetChangeHandler(std::function<void()> on_change);

// Milliseconds on the clock the wheel keeps time by.
uint32_t NowMs();

}  // namespace ge::wheel
