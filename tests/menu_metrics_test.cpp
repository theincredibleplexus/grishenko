// Where the menu's parts sit on screens of different sizes, and which part a
// touch lands on.

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "menu/ge_menu_metrics.h"
#include "menu/ge_menu_nav.h"

using namespace ge::menu;
using Catch::Approx;

namespace {

constexpr std::pair<float, float> kScreens[] = {
    {1920, 1080}, {1280, 720}, {2560, 1440}, {3840, 2160}, {2400, 1080}, {1024, 768}, {640, 480},
};

constexpr float kSlack = 0.01f;  // rounding in float sums, in pixels

bool Inside(const Rect& inner, const Rect& outer, float margin = 0) {
  return inner.x0 >= outer.x0 + margin - kSlack && inner.y0 >= outer.y0 + margin - kSlack &&
         inner.x1 <= outer.x1 - margin + kSlack && inner.y1 <= outer.y1 - margin + kSlack &&
         inner.w() > 0 && inner.h() > 0;
}

bool Overlap(const Rect& a, const Rect& b) {
  return a.x0 < b.x1 - kSlack && b.x0 < a.x1 - kSlack && a.y0 < b.y1 - kSlack &&
         b.y0 < a.y1 - kSlack;
}

float MidX(const Rect& r) { return (r.x0 + r.x1) * 0.5f; }
float MidY(const Rect& r) { return (r.y0 + r.y1) * 0.5f; }

}  // namespace

TEST_CASE("metrics: one unit for everything", "[metrics]") {
  for (const auto& [w, h] : kScreens) {
    INFO(w << "x" << h);
    const Metrics m = ComputeMetrics(w, h);
    CHECK(m.u == Approx(std::min(h / 1080.0f, w / 1920.0f)));
    CHECK(m.title_size == Approx(64 * m.u));
    CHECK(m.label_size == Approx(36 * m.u));
    CHECK(m.body_size >= 32 * m.u - kSlack);
    CHECK(m.small_size >= 24 * m.u - kSlack);
    CHECK(m.row_h >= 112 * m.u - kSlack);
    CHECK(m.section_h >= 112 * m.u - kSlack);
    CHECK(m.row_gap >= 0);
    CHECK(Metrics::kSlots == Menu::kVisibleRows);
  }
}

TEST_CASE("metrics: everything is on the screen", "[metrics]") {
  for (const auto& [w, h] : kScreens) {
    INFO(w << "x" << h);
    const Metrics m = ComputeMetrics(w, h);
    CHECK(m.screen.x0 == 0);
    CHECK(m.screen.y0 == 0);
    CHECK(m.screen.x1 == w);
    CHECK(m.screen.y1 == h);
    CHECK(Inside(m.folder, m.screen, 16 * m.u));
    CHECK(Inside(m.left, m.folder));
    CHECK(Inside(m.panel, m.folder));
    CHECK(Inside(m.hint, m.folder));
    CHECK(Inside(m.title, m.panel));
    CHECK(Inside(m.rows_area, m.panel));
    CHECK(Inside(m.note, m.panel));
    CHECK(Inside(m.logo, m.left));
    CHECK(Inside(m.stamp, m.left));
    CHECK(Inside(m.caption, m.left));
    CHECK(Inside(m.status, m.left));
    CHECK(m.status.h() >= 44 * m.u - kSlack);  // room for a line of the label size
    for (int i = 0; i < 4; ++i) {
      CHECK(Inside(m.Section(i), m.left));
      CHECK(m.Section(i).h() == Approx(m.section_h));
    }
    // The same arrangement on every screen: the folder is centred.
    CHECK(MidX(m.folder) == Approx(w * 0.5f));
    CHECK(MidY(m.folder) == Approx(h * 0.5f));
  }
}

TEST_CASE("metrics: nothing overlaps", "[metrics]") {
  for (const auto& [w, h] : kScreens) {
    INFO(w << "x" << h);
    const Metrics m = ComputeMetrics(w, h);
    for (int s = 0; s < Metrics::kSlots; ++s) {
      INFO("row " << s);
      const Rect row = m.Row(s);
      CHECK(Inside(row, m.rows_area));
      CHECK(row.x0 == Approx(m.rows_area.x0));
      CHECK(row.x1 == Approx(m.rows_area.x1));
      CHECK(row.h() == Approx(m.row_h));
      CHECK_FALSE(Overlap(row, m.title));
      CHECK_FALSE(Overlap(row, m.note));
      CHECK_FALSE(Overlap(row, m.hint));
      for (int t = s + 1; t < Metrics::kSlots; ++t) {
        CHECK_FALSE(Overlap(row, m.Row(t)));
      }
      CHECK(Inside(m.SliderTrack(s), row));
      CHECK(Inside(m.ListItem(s), m.rows_area));
      CHECK(m.ListItem(s).h() >= 112 * m.u - kSlack);
    }
    CHECK_FALSE(Overlap(m.title, m.rows_area));
    CHECK_FALSE(Overlap(m.rows_area, m.note));
    CHECK_FALSE(Overlap(m.note, m.hint));
    CHECK_FALSE(Overlap(m.panel, m.hint));
    CHECK_FALSE(Overlap(m.left, m.panel));
    CHECK_FALSE(Overlap(m.left, m.hint));
    CHECK_FALSE(Overlap(m.logo, m.stamp));
    CHECK_FALSE(Overlap(m.logo, m.caption));
    CHECK_FALSE(Overlap(m.stamp, m.caption));
    CHECK_FALSE(Overlap(m.status, m.caption));
    CHECK_FALSE(Overlap(m.status, m.stamp));
    CHECK(m.status.y0 >= m.caption.y1);  // the clock and battery sit under the caption
    for (int i = 0; i < 4; ++i) {
      INFO("section " << i);
      CHECK_FALSE(Overlap(m.Section(i), m.logo));
      CHECK_FALSE(Overlap(m.Section(i), m.stamp));
      CHECK_FALSE(Overlap(m.Section(i), m.caption));
      CHECK_FALSE(Overlap(m.Section(i), m.status));
      for (int j = i + 1; j < 4; ++j) {
        CHECK_FALSE(Overlap(m.Section(i), m.Section(j)));
      }
    }
  }
}

TEST_CASE("metrics: touches land where they look", "[metrics]") {
  for (const auto& [w, h] : kScreens) {
    INFO(w << "x" << h);
    const Metrics m = ComputeMetrics(w, h);
    const std::array<bool, 6> plain = {};
    const std::array<bool, 6> second_is_slider = {false, true, false, false, false, false};

    Hit hit = HitTest(m, MidX(m.Row(2)), MidY(m.Row(2)), 4, plain, false, 0);
    CHECK(hit.kind == Hit::kRow);
    CHECK(hit.index == 2);

    hit = HitTest(m, MidX(m.Section(1)), MidY(m.Section(1)), 4, plain, false, 0);
    CHECK(hit.kind == Hit::kSection);
    CHECK(hit.index == 1);
    hit = HitTest(m, MidX(m.Section(3)), MidY(m.Section(3)), 3, plain, false, 0);
    CHECK(hit.kind == Hit::kNone);  // only three sections

    const Rect track = m.SliderTrack(1);
    hit = HitTest(m, track.x0 + track.w() * 0.25f, MidY(track), 4, second_is_slider, false, 0);
    CHECK(hit.kind == Hit::kSliderTrack);
    CHECK(hit.index == 1);
    CHECK(hit.fraction == Approx(0.25).margin(0.01));
    // The ends are reachable with a thumb: just past the end is the end.
    hit = HitTest(m, track.x1 + 10 * m.u, MidY(track), 4, second_is_slider, false, 0);
    CHECK(hit.kind == Hit::kSliderTrack);
    CHECK(hit.fraction == Approx(1.0));
    hit = HitTest(m, track.x0 - 10 * m.u, MidY(track), 4, second_is_slider, false, 0);
    CHECK(hit.kind == Hit::kSliderTrack);
    CHECK(hit.fraction == Approx(0.0));
    // The name end of a slider's row is the row, and the same place on a row
    // that is not a slider is the row too.
    hit = HitTest(m, m.Row(1).x0 + 20 * m.u, MidY(track), 4, second_is_slider, false, 0);
    CHECK(hit.kind == Hit::kRow);
    CHECK(hit.index == 1);
    hit = HitTest(m, track.x0 + track.w() * 0.25f, MidY(track), 4, plain, false, 0);
    CHECK(hit.kind == Hit::kRow);

    hit = HitTest(m, 4 * m.u, 4 * m.u, 4, plain, false, 0);
    CHECK(hit.kind == Hit::kOutside);
    hit = HitTest(m, w - 4 * m.u, h - 4 * m.u, 4, plain, true, 3);
    CHECK(hit.kind == Hit::kOutside);

    hit = HitTest(m, MidX(m.title), MidY(m.title), 4, plain, false, 0);
    CHECK(hit.kind == Hit::kNone);
    hit = HitTest(m, MidX(m.logo), MidY(m.logo), 4, plain, false, 0);
    CHECK(hit.kind == Hit::kNone);

    const std::array<bool, 2> two = {};
    hit = HitTest(m, MidX(m.Row(4)), MidY(m.Row(4)), 4, two, false, 0);
    CHECK(hit.kind == Hit::kNone);  // only two rows are showing

    hit = HitTest(m, MidX(m.ListItem(3)), MidY(m.ListItem(3)), 4, plain, true, 6);
    CHECK(hit.kind == Hit::kListItem);
    CHECK(hit.index == 3);
    hit = HitTest(m, MidX(m.ListItem(3)), MidY(m.ListItem(3)), 4, plain, true, 3);
    CHECK(hit.kind == Hit::kNone);  // the list has three items
    // While the list is open nothing under it can be touched.
    for (int s = 0; s < Metrics::kSlots; ++s) {
      hit = HitTest(m, m.Row(s).x0 + 2 * m.u, MidY(m.Row(s)), 4, plain, true, 6);
      CHECK(hit.kind != Hit::kRow);
    }
    hit = HitTest(m, MidX(m.Section(1)), MidY(m.Section(1)), 4, plain, true, 6);
    CHECK(hit.kind == Hit::kNone);
  }
}

TEST_CASE("metrics: a screen with no size is survived", "[metrics]") {
  for (const auto& [w, h] : {std::pair<float, float>{0, 0}, {-5, 100}, {100, 0}}) {
    const Metrics m = ComputeMetrics(w, h);
    CHECK(std::isfinite(m.u));
    CHECK(m.u >= 0);
    const std::array<bool, 6> sliders = {true, true, true, true, true, true};
    const Hit hit = HitTest(m, 0, 0, 4, sliders, false, 0);
    CHECK(std::isfinite(hit.fraction));
  }
}

// A finger that goes down on a slider's track may be about to move the slider
// or to scroll the page. Nothing is decided until it has travelled; then the
// way it went says which.
TEST_CASE("metrics: a finger on a slider's track slides it or scrolls the page, by its direction",
          "[metrics]") {
  const float slop = 30;
  CHECK(ClassifyTrackDrag(0, 0, slop) == TrackDrag::kUndecided);
  CHECK(ClassifyTrackDrag(20, -20, slop) == TrackDrag::kUndecided);  // 28 travelled
  CHECK(ClassifyTrackDrag(31, 0, slop) == TrackDrag::kSlide);
  CHECK(ClassifyTrackDrag(-45, 20, slop) == TrackDrag::kSlide);
  CHECK(ClassifyTrackDrag(0, 31, slop) == TrackDrag::kScroll);
  CHECK(ClassifyTrackDrag(20, -45, slop) == TrackDrag::kScroll);
  CHECK(ClassifyTrackDrag(-30, 30, slop) == TrackDrag::kScroll);  // a tie scrolls: that changes no setting
  // Numbers that are not numbers decide nothing.
  CHECK(ClassifyTrackDrag(std::nanf(""), 40, slop) == TrackDrag::kUndecided);
  CHECK(ClassifyTrackDrag(40, std::nanf(""), slop) == TrackDrag::kUndecided);
  CHECK(ClassifyTrackDrag(40, 0, std::nanf("")) == TrackDrag::kUndecided);
}

// Values sit on plates of one shared width so their edges line up down the
// page. A value too long for it gets a wider plate rather than smaller text,
// and no plate is wider than the room its row allows.
TEST_CASE("metrics: value plates share a width unless the text needs more", "[metrics]") {
  const float pad = 60;
  const float shared = 348;
  const float room = 660;
  CHECK(ValuePlateWidth(40, pad, shared, room) == Approx(348));    // "OFF"
  CHECK(ValuePlateWidth(228, pad, shared, room) == Approx(348));   // fits exactly
  CHECK(ValuePlateWidth(300, pad, shared, room) == Approx(420));   // text and its padding
  CHECK(ValuePlateWidth(900, pad, shared, room) == Approx(660));   // the row's room is the limit
  CHECK(ValuePlateWidth(40, pad, shared, 200) == Approx(200));     // a narrow row: its room wins
  // Sizes that are not sizes give the shared width, inside the room.
  CHECK(ValuePlateWidth(std::nanf(""), pad, shared, room) == Approx(348));
  CHECK(ValuePlateWidth(-50, pad, shared, room) == Approx(348));
  CHECK(ValuePlateWidth(40, std::nanf(""), shared, room) == Approx(348));
  CHECK(ValuePlateWidth(40, pad, shared, -10) == Approx(0));
  CHECK(std::isfinite(ValuePlateWidth(40, pad, std::nanf(""), std::nanf(""))));
}
