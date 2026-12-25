// Screen measurements for the pause menu. See ge_menu_metrics.h.

#include "ge_menu_metrics.h"

#include <algorithm>
#include <cmath>

#include "ge_menu_nav.h"

namespace ge::menu {
namespace {

static_assert(Metrics::kSlots == Menu::kVisibleRows, "the page shows as many rows as there are slots");

// The arrangement, in units, inside the 1920 by 1080 box.
constexpr float kBoxW = 1920;
constexpr float kBoxH = 1080;

constexpr float kFolderX0 = 40;
constexpr float kFolderX1 = 1880;
constexpr float kFolderY0 = 28;
constexpr float kFolderY1 = 1052;

constexpr float kLeftW = 440;
constexpr float kLogoInset = 30;
constexpr float kLogoY0 = 56;
constexpr float kLogoH = 116;
constexpr float kSectionsY0 = 204;
constexpr float kSectionH = 112;
constexpr float kStampInset = 50;
constexpr float kStampY0 = 700;
constexpr float kStampH = 110;
constexpr float kCaptionY0 = 846;
constexpr float kCaptionH = 56;
constexpr float kStatusY0 = 942;
constexpr float kStatusH = 56;

constexpr float kPanelPad = 36;  // between the left column and the page, and at the right edge
constexpr float kPanelY0 = 48;
constexpr float kTitleH = 84;
constexpr float kBlockGap = 12;
constexpr float kRowH = 112;
constexpr float kRowGap = 8;
constexpr float kNoteH = 84;
constexpr float kHintGap = 12;
constexpr float kHintH = 60;

constexpr float kTrackStart = 0.46f;  // of the row's width
constexpr float kTrackEndInset = 170;  // room for the number after the track
constexpr float kTrackReach = 28;      // a touch this far past either end is that end
constexpr float kListInset = 60;

}  // namespace

Metrics ComputeMetrics(float width, float height) {
  Metrics m;
  const bool usable = std::isfinite(width) && std::isfinite(height) && width > 0 && height > 0;
  const float u = usable ? std::min(height / kBoxH, width / kBoxW) : 0.0f;
  const float ox = usable ? (width - kBoxW * u) * 0.5f : 0.0f;
  const float oy = usable ? (height - kBoxH * u) * 0.5f : 0.0f;
  const auto box = [=](float x0, float y0, float x1, float y1) {
    return Rect{ox + x0 * u, oy + y0 * u, ox + x1 * u, oy + y1 * u};
  };

  m.u = u;
  m.screen = usable ? Rect{0, 0, width, height} : Rect{};
  m.folder = box(kFolderX0, kFolderY0, kFolderX1, kFolderY1);

  const float left_x1 = kFolderX0 + kLeftW;
  m.left = box(kFolderX0, kFolderY0, left_x1, kFolderY1);
  m.logo = box(kFolderX0 + kLogoInset, kLogoY0, left_x1 - kLogoInset, kLogoY0 + kLogoH);
  m.stamp = box(kFolderX0 + kStampInset, kStampY0, left_x1 - kStampInset, kStampY0 + kStampH);
  m.caption = box(kFolderX0 + kLogoInset, kCaptionY0, left_x1 - kLogoInset, kCaptionY0 + kCaptionH);
  m.status = box(kFolderX0 + kLogoInset, kStatusY0, left_x1 - kLogoInset, kStatusY0 + kStatusH);

  const float px0 = left_x1 + kPanelPad;
  const float px1 = kFolderX1 - kPanelPad;
  const float title_y1 = kPanelY0 + kTitleH;
  const float rows_y0 = title_y1 + kBlockGap;
  const float rows_y1 = rows_y0 + Metrics::kSlots * kRowH + (Metrics::kSlots - 1) * kRowGap;
  const float note_y0 = rows_y1 + kBlockGap;
  const float note_y1 = note_y0 + kNoteH;
  const float hint_y0 = note_y1 + kHintGap;
  m.panel = box(px0, kPanelY0, px1, note_y1);
  m.title = box(px0, kPanelY0, px1, title_y1);
  m.rows_area = box(px0, rows_y0, px1, rows_y1);
  m.note = box(px0, note_y0, px1, note_y1);
  m.hint = box(px0, hint_y0, px1, hint_y0 + kHintH);

  m.title_size = 64 * u;
  m.label_size = 36 * u;
  m.body_size = 32 * u;
  m.small_size = 26 * u;
  m.row_h = kRowH * u;
  m.row_gap = kRowGap * u;
  m.section_h = kSectionH * u;
  m.sections_top_ = oy + kSectionsY0 * u;
  return m;
}

Rect Metrics::Section(int index) const {
  const float y0 = sections_top_ + static_cast<float>(index) * section_h;
  return {left.x0, y0, left.x1, y0 + section_h};
}

Rect Metrics::Row(int slot) const {
  const float y0 = rows_area.y0 + static_cast<float>(slot) * (row_h + row_gap);
  return {rows_area.x0, y0, rows_area.x1, y0 + row_h};
}

Rect Metrics::SliderTrack(int slot) const {
  const Rect row = Row(slot);
  return {row.x0 + row.w() * kTrackStart, row.y0, row.x1 - kTrackEndInset * u, row.y1};
}

Rect Metrics::ListItem(int slot) const {
  const Rect row = Row(slot);
  return {row.x0 + kListInset * u, row.y0, row.x1 - kListInset * u, row.y1};
}

Hit HitTest(const Metrics& m, float x, float y, int sections, std::span<const bool> row_is_slider,
            bool list_open, int list_shown) {
  Hit hit;
  if (!m.folder.contains(x, y)) {
    hit.kind = Hit::kOutside;
    return hit;
  }
  if (list_open) {
    const int shown = std::min(list_shown, Metrics::kSlots);
    for (int slot = 0; slot < shown; ++slot) {
      if (m.ListItem(slot).contains(x, y)) {
        hit.kind = Hit::kListItem;
        hit.index = slot;
        return hit;
      }
    }
    return hit;
  }
  for (int i = 0; i < sections; ++i) {
    if (m.Section(i).contains(x, y)) {
      hit.kind = Hit::kSection;
      hit.index = i;
      return hit;
    }
  }
  const int rows = std::min(static_cast<int>(row_is_slider.size()), Metrics::kSlots);
  for (int slot = 0; slot < rows; ++slot) {
    if (!m.Row(slot).contains(x, y)) {
      continue;
    }
    hit.index = slot;
    hit.kind = Hit::kRow;
    if (row_is_slider[static_cast<size_t>(slot)]) {
      const Rect track = m.SliderTrack(slot);
      const float reach = kTrackReach * m.u;
      if (track.w() > 0 && x >= track.x0 - reach && x < track.x1 + reach) {
        hit.kind = Hit::kSliderTrack;
        hit.fraction = std::clamp((x - track.x0) / track.w(), 0.0f, 1.0f);
      }
    }
    return hit;
  }
  return hit;
}

TrackDrag ClassifyTrackDrag(float dx, float dy, float slop) {
  // Written so that a number that is not a number decides nothing.
  if (!(slop >= 0) || !(dx * dx + dy * dy > slop * slop)) {
    return TrackDrag::kUndecided;
  }
  return std::fabs(dx) > std::fabs(dy) ? TrackDrag::kSlide : TrackDrag::kScroll;
}

float ValuePlateWidth(float text_w, float pad, float shared_w, float room) {
  // Written so that a number that is not a number leaves the shared width.
  float w = shared_w > 0 ? shared_w : 0.0f;
  const float needed = text_w + pad * 2;
  if (needed > w) {
    w = needed;
  }
  return std::min(w, room > 0 ? room : 0.0f);
}

}  // namespace ge::menu
