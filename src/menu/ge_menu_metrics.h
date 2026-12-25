// Where the pause menu's parts sit on the screen, and which part a touch
// lands on.
//
// Everything is measured in one unit, u, chosen so that a box of 1920u by
// 1080u fits the screen. The box is centred, so every screen shows the same
// arrangement and the game stays visible around the folder.
//
// Unit-tested in tests/menu_metrics_test.cpp.

#pragma once

#include <cstdint>
#include <span>

namespace ge::menu {

struct Rect {
  float x0 = 0;
  float y0 = 0;
  float x1 = 0;
  float y1 = 0;
  float w() const { return x1 - x0; }
  float h() const { return y1 - y0; }
  bool contains(float x, float y) const { return x >= x0 && x < x1 && y >= y0 && y < y1; }
};

struct Metrics {
  static constexpr int kSlots = 6;  // rows in view at once; Menu::kVisibleRows

  float u = 1;
  Rect screen;
  Rect folder;     // the dossier
  Rect left;       // its left column: logo, sections, stamp
  Rect panel;      // the page: title, rows, note
  Rect title;
  Rect rows_area;
  Rect note;       // the selected row's explanation
  Rect hint;       // which button does what
  Rect logo;
  Rect stamp;
  Rect caption;    // kept free for "GAME PAUSED"
  Rect status;     // the clock and the battery, at the foot of the left column
  float title_size = 64;
  float label_size = 36;  // section names
  float body_size = 32;   // row names and values
  float small_size = 26;  // notes and hints
  float row_h = 112;
  float row_gap = 8;
  float section_h = 112;

  Rect Section(int index) const;
  Rect Row(int slot) const;          // slot 0..kSlots-1
  Rect SliderTrack(int slot) const;  // the part of a slider's row that drags
  Rect ListItem(int slot) const;     // an open list is drawn over the rows, in the same slots

 private:
  friend Metrics ComputeMetrics(float width, float height);
  float sections_top_ = 0;
};

Metrics ComputeMetrics(float width, float height);

struct Hit {
  enum Kind : uint8_t { kNone, kOutside, kSection, kRow, kSliderTrack, kListItem };
  Kind kind = kNone;
  int index = 0;       // section, or slot
  float fraction = 0;  // kSliderTrack: 0 at the start of the track, 1 at its end
};

// row_is_slider has one entry for each row showing, top to bottom. While a
// list is open only its items can be touched.
Hit HitTest(const Metrics& metrics, float x, float y, int sections,
            std::span<const bool> row_is_slider, bool list_open, int list_shown);

// What a finger that went down on a slider's track is doing, from how far it
// has travelled since (dx, dy). Until it has travelled more than slop nothing
// is decided, and lifting it then is a tap on the track. After that, mostly
// sideways moves the slider and anything else scrolls the page.
enum class TrackDrag : uint8_t { kUndecided, kSlide, kScroll };
TrackDrag ClassifyTrackDrag(float dx, float dy, float slop);

// How wide the plate under a value is, in pixels. Values share one width so
// their edges line up down the page; a value whose text (text_w, with pad on
// each side) needs more gets a wider plate, and none is wider than room.
float ValuePlateWidth(float text_w, float pad, float shared_w, float room);

}  // namespace ge::menu
