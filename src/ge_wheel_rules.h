// ge - ReXGlue Recompiled Project
//
// The weapon wheel: hold the weapon button and the carried weapons appear in
// a circle, point at one with the left stick (or step round with the d-pad),
// let go of the button and it is in hand. A quick press of the button still
// does what it always did in the game: the next weapon.
//
// These are the rules, with nothing of the engine in them so that they can be
// tested by themselves (tests/wheel_rules_test.cpp). ge_wheel.cpp feeds them
// the controller and ge_wheel_view.cpp draws the result.
//
// The game carries on while the wheel is open. It is a faster way of doing
// what the button already does in the middle of play, not a pause.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

namespace ge::wheel {

struct Tuning {
  // How long the button is held before the wheel opens. Until then nobody
  // knows whether this is a press or a hold, so the game is not shown it.
  uint32_t hold_ms = 250;
  // Letting go this soon after it opens, having pointed at nothing, was a
  // slow press and not a change of mind: the game gets its press.
  uint32_t grace_ms = 200;
  // No reading for this long (the game stood still, or was loading): whatever
  // was going on is forgotten.
  uint32_t stale_ms = 400;
  // How many readings the game is shown a press for.
  int tap_polls = 2;
  // The stick, out of 32767: at rest inside the first, pointing beyond the
  // second.
  int rest = 8000;
  int point = 16000;
  // How far past the line between two places the stick must go before the
  // pointer moves to the neighbour, as a share of a place's width.
  float stay = 0.12f;
};

// The d-pad, in the bits the controller reports it in.
inline constexpr uint8_t kUp = 0x1;
inline constexpr uint8_t kDown = 0x2;
inline constexpr uint8_t kLeft = 0x4;
inline constexpr uint8_t kRight = 0x8;

// One reading of the controller, and what is known of the game.
struct In {
  uint32_t now_ms = 0;
  bool button = false;    // the weapon button is down
  bool can_open = false;  // in play, with weapons to choose between
  int stick_x = 0;        // the left stick; right is positive
  int stick_y = 0;        // up is positive
  uint8_t dpad = 0;
  int count = 0;          // weapons on the wheel
  int in_hand = -1;       // the place of the one in hand, if known
};

struct Out {
  bool button = false;      // whether the game is to see the weapon button down
  bool take_stick = false;  // the left stick is the pointer: the game sees it at rest
  bool take_dpad = false;
  bool open = false;
  int pointed = -1;         // the place pointed at
  int chosen = -1;          // on one reading only: the place that was chosen
};

// The weapons on the wheel, by the game's own numbers.
inline constexpr int kMaxPlaces = 32;

struct Places {
  int count = 0;
  uint8_t ids[kMaxPlaces] = {};

  // The place of a weapon, or -1.
  constexpr int Find(int id) const {
    for (int i = 0; i < count; ++i) {
      if (ids[i] == id) {
        return i;
      }
    }
    return -1;
  }
};

// The carried weapons in the order they go round the wheel: by number, which
// is the game's own order and keeps like with like (fists, pistols, automatics,
// rifles, explosives). A weapon keeps its neighbours however it was picked up.
inline Places Arrange(const uint8_t* carried, int carried_count) {
  Places places;
  for (int i = 0; i < carried_count && places.count < kMaxPlaces; ++i) {
    if (places.Find(carried[i]) < 0) {
      places.ids[places.count++] = carried[i];
    }
  }
  std::sort(places.ids, places.ids + places.count);
  return places;
}

// A name as one or two lines for a narrow space: split at the space that
// leaves the two lines nearest in length. One word stays on one line.
constexpr std::pair<std::string_view, std::string_view> SplitName(std::string_view name) {
  size_t best = std::string_view::npos;
  size_t best_longer = name.size() + 1;
  for (size_t i = 0; i < name.size(); ++i) {
    if (name[i] != ' ') {
      continue;
    }
    const size_t longer = std::max(i, name.size() - i - 1);
    if (longer < best_longer) {
      best = i;
      best_longer = longer;
    }
  }
  if (best == std::string_view::npos) {
    return {name, {}};
  }
  return {name.substr(0, best), name.substr(best + 1)};
}

// The most characters a name on the wheel has.
inline constexpr int kLongestName = 24;

// The game's own text for an item, made fit for the wheel: its first line, in
// capitals, with only the letters, figures and spaces the display font has.
// Empty if there is nothing to show or if it has a character the font lacks
// (an accented letter, another alphabet), so that the caller can fall back on
// a name of its own instead of showing one with holes in it.
inline std::string TidyName(std::u16string_view raw) {
  std::string name;
  bool gap = false;
  for (const char16_t c : raw) {
    if (c == u'\0' || c == u'\n' || c == u'\r') {
      break;
    }
    if (c > 0x7E) {
      return {};
    }
    char shown = 0;
    if (c >= u'a' && c <= u'z') {
      shown = static_cast<char>(c - u'a' + 'A');
    } else if ((c >= u'A' && c <= u'Z') || (c >= u'0' && c <= u'9')) {
      shown = static_cast<char>(c);
    } else if (c == u'\'') {
      continue;  // BOND'S reads better as BONDS than as BOND S
    } else {
      gap = true;  // a space, a bracket, a dash
      continue;
    }
    if (gap && !name.empty()) {
      name += ' ';
    }
    gap = false;
    name += shown;
  }
  if (name.size() > static_cast<size_t>(kLongestName)) {
    const size_t word_end = name.rfind(' ', kLongestName);
    name.resize(word_end == std::string::npos ? kLongestName : word_end);
  }
  return name;
}

// Which of count places a direction points at. Place 0 is at the top and they
// go round clockwise, evenly spaced. -1 if there is no direction or no place.
inline int PlaceAt(float x, float y_up, int count) {
  if (count <= 0 || (x == 0 && y_up == 0)) {
    return -1;
  }
  constexpr float kTurn = 6.28318530718f;
  float angle = std::atan2(x, y_up);  // 0 at the top, growing clockwise
  if (angle < 0) {
    angle += kTurn;
  }
  const int place = static_cast<int>(std::lround(angle / (kTurn / static_cast<float>(count))));
  return place % count;
}

class Wheel {
 public:
  Wheel() = default;
  explicit Wheel(const Tuning& tuning) : t_(tuning) {}

  // Call with every reading of the controller.
  Out Step(const In& in) {
    Out out;
    const bool gap = started_ && in.now_ms - last_ms_ > t_.stale_ms;
    started_ = true;
    last_ms_ = in.now_ms;
    const uint8_t pressed = static_cast<uint8_t>(in.dpad & ~dpad_before_);
    dpad_before_ = in.dpad;

    if (gap && phase_ != Phase::kIdle) {
      phase_ = Phase::kSpent;
    }

    switch (phase_) {
      case Phase::kIdle:
        if (!in.button) {
          break;
        }
        if (!in.can_open) {
          phase_ = Phase::kGames;
          out.button = true;
          break;
        }
        phase_ = Phase::kUndecided;
        since_ms_ = in.now_ms;
        break;

      case Phase::kGames:
        if (in.button) {
          out.button = true;
        } else {
          phase_ = Phase::kIdle;
        }
        break;

      case Phase::kSpent:
        if (!in.button) {
          phase_ = Phase::kIdle;
        }
        break;

      case Phase::kUndecided:
        if (!in.button) {
          ShowPress(out);
          break;
        }
        if (!in.can_open) {
          phase_ = Phase::kGames;
          out.button = true;
          break;
        }
        if (in.now_ms - since_ms_ < t_.hold_ms) {
          break;
        }
        phase_ = Phase::kOpen;
        since_ms_ = in.now_ms;
        pointed_ = -1;
        stick_is_pointer_ = false;
        [[fallthrough]];

      case Phase::kOpen:
        StepOpen(in, pressed, out);
        break;

      case Phase::kPress:
        out.button = true;
        if (--press_left_ <= 0) {
          phase_ = Phase::kIdle;
        }
        break;
    }
    return out;
  }

  // Closes it without choosing. A button still down does nothing more until
  // it has been let go.
  void Cancel() {
    if (phase_ != Phase::kIdle) {
      phase_ = Phase::kSpent;
    }
  }

  bool open() const { return phase_ == Phase::kOpen; }
  // Nothing in progress: no press being followed, nothing being shown.
  bool idle() const { return phase_ == Phase::kIdle; }

 private:
  enum class Phase {
    kIdle,
    kGames,      // this press is the game's own: the wheel could not open
    kSpent,      // this press has done all it will do
    kUndecided,  // down, and not yet long enough to be a hold
    kOpen,
    kPress,      // showing the game the quick press it was not shown at the time
  };

  void ShowPress(Out& out) {
    out.button = true;
    press_left_ = t_.tap_polls - 1;
    phase_ = press_left_ > 0 ? Phase::kPress : Phase::kIdle;
  }

  void StepOpen(const In& in, uint8_t pressed, Out& out) {
    if (!in.can_open || in.count <= 0) {
      phase_ = in.button ? Phase::kSpent : Phase::kIdle;
      return;
    }

    // A stick that was already pushed when the wheel opened is still moving
    // the player. It becomes the pointer once it has been let go.
    const int64_t x = in.stick_x;
    const int64_t y = in.stick_y;
    const int64_t reach = x * x + y * y;
    if (!stick_is_pointer_) {
      stick_is_pointer_ = reach < static_cast<int64_t>(t_.rest) * t_.rest;
    } else if (reach >= static_cast<int64_t>(t_.point) * t_.point) {
      pointed_ = Aim(static_cast<float>(x), static_cast<float>(y), in.count);
    }

    int step = 0;
    if ((pressed & (kRight | kDown)) != 0) {
      ++step;
    }
    if ((pressed & (kLeft | kUp)) != 0) {
      --step;
    }
    if (step != 0) {
      const int from = pointed_ >= 0 ? pointed_ : (in.in_hand >= 0 ? in.in_hand : 0);
      pointed_ = ((from + step) % in.count + in.count) % in.count;
    }
    if (pointed_ >= in.count) {
      pointed_ = -1;
    }

    if (!in.button) {
      if (pointed_ >= 0) {
        if (pointed_ != in.in_hand) {
          out.chosen = pointed_;
        }
        phase_ = Phase::kIdle;
      } else if (in.now_ms - since_ms_ <= t_.grace_ms) {
        ShowPress(out);
      } else {
        phase_ = Phase::kIdle;
      }
      return;
    }

    out.open = true;
    out.pointed = pointed_;
    out.take_dpad = true;
    out.take_stick = stick_is_pointer_;
  }

  // The place the stick points at. The pointer stays on its place until the
  // stick is clearly over the line into a neighbour, so that a stick held
  // near the line does not make it flicker.
  int Aim(float x, float y, int count) const {
    if (pointed_ >= 0 && pointed_ < count) {
      constexpr float kTurn = 6.28318530718f;
      const float width = kTurn / static_cast<float>(count);
      float off = std::atan2(x, y) - width * static_cast<float>(pointed_);
      while (off > kTurn / 2) {
        off -= kTurn;
      }
      while (off < -kTurn / 2) {
        off += kTurn;
      }
      if (std::fabs(off) <= width * (0.5f + t_.stay)) {
        return pointed_;
      }
    }
    return PlaceAt(x, y, count);
  }

  Tuning t_;
  Phase phase_ = Phase::kIdle;
  bool started_ = false;
  uint32_t last_ms_ = 0;
  uint32_t since_ms_ = 0;  // when the button went down, then when the wheel opened
  uint8_t dpad_before_ = 0;
  int press_left_ = 0;
  int pointed_ = -1;
  bool stick_is_pointer_ = false;
};

}  // namespace ge::wheel
