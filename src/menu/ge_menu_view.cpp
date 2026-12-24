// Draws the pause menu. See ge_menu_view.h.

#include "ge_menu_view.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <string_view>
#include <vector>

namespace ge::menu {
namespace {

// The dossier's colours.
constexpr ImU32 kDim = IM_COL32(8, 7, 6, 158);             // the game behind
constexpr ImU32 kShadow = IM_COL32(0, 0, 0, 70);
constexpr ImU32 kFolder = IM_COL32(216, 201, 160, 255);    // manila
constexpr ImU32 kFolderEdge = IM_COL32(143, 127, 87, 255);
constexpr ImU32 kRail = IM_COL32(198, 181, 136, 255);      // the left column, a shade darker
constexpr ImU32 kInk = IM_COL32(42, 37, 30, 255);
constexpr ImU32 kInkSoft = IM_COL32(91, 79, 56, 255);
constexpr ImU32 kRed = IM_COL32(168, 38, 28, 255);
constexpr ImU32 kRowFill = IM_COL32(255, 255, 255, 56);
constexpr ImU32 kRowEdge = IM_COL32(143, 127, 87, 140);
constexpr ImU32 kRowSelFill = IM_COL32(168, 38, 28, 31);
constexpr ImU32 kTrack = IM_COL32(154, 138, 96, 255);
constexpr ImU32 kKnobEdge = IM_COL32(241, 231, 200, 255);
constexpr ImU32 kPlate = IM_COL32(239, 229, 198, 255);     // the lighter card values sit on
constexpr ImU32 kNoteFill = IM_COL32(255, 255, 255, 64);
constexpr ImU32 kStamp = IM_COL32(168, 38, 28, 150);
constexpr ImU32 kSheet = IM_COL32(216, 201, 160, 235);     // under an open list

struct Pen {
  ImDrawList* dl;
  const Metrics& m;
  const Fonts& fonts;
  float u;
};

ImVec2 Measure(ImFont* font, float size, std::string_view text) {
  if (font == nullptr || text.empty()) {
    return ImVec2(0, size);
  }
  return font->CalcTextSizeA(size, FLT_MAX, 0.0f, text.data(), text.data() + text.size());
}

// The size at which text fits a width, no smaller than 60% of what was asked.
float FitSize(ImFont* font, float size, std::string_view text, float max_w) {
  const float w = Measure(font, size, text).x;
  if (w <= max_w || w <= 0) {
    return size;
  }
  return std::max(size * 0.6f, size * max_w / w);
}

void Text(const Pen& pen, ImFont* font, float size, ImVec2 pos, ImU32 colour,
          std::string_view text) {
  if (font == nullptr || text.empty()) {
    return;
  }
  pen.dl->AddText(font, size, ImVec2(std::round(pos.x), std::round(pos.y)), colour, text.data(),
                  text.data() + text.size());
}

// Text with its left edge at x, centred on the line y.
float TextLeft(const Pen& pen, ImFont* font, float size, float x, float mid_y, ImU32 colour,
               std::string_view text) {
  const ImVec2 box = Measure(font, size, text);
  Text(pen, font, size, ImVec2(x, mid_y - box.y * 0.5f), colour, text);
  return box.x;
}

float TextRight(const Pen& pen, ImFont* font, float size, float x1, float mid_y, ImU32 colour,
                std::string_view text) {
  const ImVec2 box = Measure(font, size, text);
  Text(pen, font, size, ImVec2(x1 - box.x, mid_y - box.y * 0.5f), colour, text);
  return box.x;
}

void TextCentred(const Pen& pen, ImFont* font, float size, const Rect& r, ImU32 colour,
                 std::string_view text) {
  const ImVec2 box = Measure(font, size, text);
  Text(pen, font, size,
       ImVec2((r.x0 + r.x1 - box.x) * 0.5f, (r.y0 + r.y1 - box.y) * 0.5f), colour, text);
}

ImVec2 Min(const Rect& r) { return ImVec2(r.x0, r.y0); }
ImVec2 Max(const Rect& r) { return ImVec2(r.x1, r.y1); }
float MidY(const Rect& r) { return (r.y0 + r.y1) * 0.5f; }

// An outline drawn wholly inside the rectangle, so neighbours never touch it.
void Outline(const Pen& pen, const Rect& r, ImU32 colour, float rounding, float thickness) {
  const float h = thickness * 0.5f;
  pen.dl->AddRect(ImVec2(r.x0 + h, r.y0 + h), ImVec2(r.x1 - h, r.y1 - h), colour,
                  std::max(0.0f, rounding - h), 0, thickness);
}

// A small arrowhead pointing left (-1) or right (+1), centred at (cx, cy).
void Chevron(const Pen& pen, float cx, float cy, float half, int direction, ImU32 colour) {
  const float d = static_cast<float>(direction);
  pen.dl->AddTriangleFilled(ImVec2(cx + d * half * 0.7f, cy), ImVec2(cx - d * half * 0.7f, cy - half),
                            ImVec2(cx - d * half * 0.7f, cy + half), colour);
}

std::string Upper(std::string_view text) {
  std::string out(text);
  for (char& c : out) {
    c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
  }
  return out;
}

// --- the folder and its left column -----------------------------------------

void DrawFolder(const Pen& pen) {
  const Metrics& m = pen.m;
  const float u = pen.u;
  const float corner = 19 * u;
  const float edge = std::max(2.0f, 6 * u);

  pen.dl->AddRectFilled(Min(m.screen), Max(m.screen), kDim);

  // A soft shadow under the folder.
  for (int i = 3; i >= 1; --i) {
    const float grow = static_cast<float>(i) * 5 * u;
    pen.dl->AddRectFilled(ImVec2(m.folder.x0 - grow, m.folder.y0 - grow + 10 * u),
                          ImVec2(m.folder.x1 + grow, m.folder.y1 + grow + 10 * u), kShadow,
                          corner + grow);
  }

  // The folder's tab, standing a little above its top edge.
  const Rect tab = {m.folder.x0 + 44 * u, m.folder.y0 - 18 * u, m.folder.x0 + 360 * u,
                    m.folder.y0 + corner};
  pen.dl->AddRectFilled(Min(tab), Max(tab), kRail, 12 * u, ImDrawFlags_RoundCornersTop);
  pen.dl->AddRect(Min(tab), Max(tab), kFolderEdge, 12 * u, ImDrawFlags_RoundCornersTop, edge * 0.6f);

  pen.dl->AddRectFilled(Min(m.folder), Max(m.folder), kFolder, corner);
  pen.dl->AddRectFilled(Min(m.left), Max(m.left), kRail, corner, ImDrawFlags_RoundCornersLeft);
  pen.dl->AddRectFilled(ImVec2(m.left.x1 - edge * 0.5f, m.left.y0),
                        ImVec2(m.left.x1 + edge * 0.5f, m.left.y1), kFolderEdge);
  Outline(pen, m.folder, kFolderEdge, corner, edge);
}

void DrawLogo(const Pen& pen, const Logo& logo) {
  const Rect& r = pen.m.logo;
  if (logo.available() && logo.aspect() > 0) {
    float w = r.w();
    float h = w / logo.aspect();
    if (h > r.h()) {
      h = r.h();
      w = h * logo.aspect();
    }
    const float x0 = std::round((r.x0 + r.x1 - w) * 0.5f);
    const float y0 = std::round((r.y0 + r.y1 - h) * 0.5f);
    // Printed straight onto the folder, in its own colours: flattened to one
    // ink its two overlapping words run together.
    pen.dl->AddImage(logo.id(), ImVec2(x0, y0), ImVec2(x0 + w, y0 + h), ImVec2(0, 0), ImVec2(1, 1),
                     IM_COL32_WHITE);
    return;
  }
  const std::string_view name = "GRISHENKO";
  ImFont* font = FontFor(name, true);
  const float size = FitSize(font, pen.m.title_size, name, r.w());
  TextCentred(pen, font, size, r, kInk, name);
}

void DrawSections(const Pen& pen, const Menu& menu) {
  const Metrics& m = pen.m;
  const float u = pen.u;
  const float edge = std::max(2.0f, 6 * u);
  const std::span<const Section> sections = menu.layout().sections;
  for (int i = 0; i < static_cast<int>(sections.size()); ++i) {
    const Rect r = m.Section(i);
    const bool on = i == menu.section();
    const std::string_view name = sections[static_cast<size_t>(i)].name;
    float text_x = r.x0 + 44 * u;
    if (on) {
      // The open section is the page's own colour and runs into it.
      pen.dl->AddRectFilled(Min(r), ImVec2(r.x1 + edge * 0.5f, r.y1), kFolder);
      pen.dl->AddRectFilled(Min(r), ImVec2(r.x1 + edge * 0.5f, r.y0 + edge * 0.6f), kFolderEdge);
      pen.dl->AddRectFilled(ImVec2(r.x0, r.y1 - edge * 0.6f), ImVec2(r.x1 + edge * 0.5f, r.y1),
                            kFolderEdge);
      pen.dl->AddRectFilled(Min(r), ImVec2(r.x0 + 16 * u, r.y1), kRed);
    }
    ImFont* font = FontFor(name, false);
    const float size = FitSize(font, m.label_size * 1.25f, name, r.x1 - text_x - 20 * u);
    TextLeft(pen, font, size, text_x, MidY(r), on ? kInk : kInkSoft, name);
  }
}

// Rotates everything added to the draw list since `first_vertex` about a point.
void Rotate(ImDrawList* dl, int first_vertex, ImVec2 about, float radians) {
  const float c = std::cos(radians);
  const float s = std::sin(radians);
  for (int i = first_vertex; i < dl->VtxBuffer.Size; ++i) {
    ImVec2& p = dl->VtxBuffer[i].pos;
    const float x = p.x - about.x;
    const float y = p.y - about.y;
    p = ImVec2(about.x + x * c - y * s, about.y + x * s + y * c);
  }
}

void DrawStamp(const Pen& pen) {
  const Rect& r = pen.m.stamp;
  const float u = pen.u;
  const std::string_view word = "CLASSIFIED";
  ImFont* font = FontFor(word, false);
  const float size = FitSize(font, pen.m.label_size, word, r.w() - 60 * u);
  const ImVec2 box = Measure(font, size, word);
  const Rect frame = {(r.x0 + r.x1 - box.x) * 0.5f - 22 * u, (r.y0 + r.y1 - box.y) * 0.5f - 12 * u,
                      (r.x0 + r.x1 + box.x) * 0.5f + 22 * u, (r.y0 + r.y1 + box.y) * 0.5f + 12 * u};
  const int first = pen.dl->VtxBuffer.Size;
  Outline(pen, frame, kStamp, 8 * u, std::max(2.0f, 5 * u));
  TextCentred(pen, font, size, frame, kStamp, word);
  Rotate(pen.dl, first, ImVec2((r.x0 + r.x1) * 0.5f, (r.y0 + r.y1) * 0.5f), -0.087f);  // 5 degrees
}

// --- the page ---------------------------------------------------------------

void DrawTitle(const Pen& pen, const Menu& menu) {
  const Metrics& m = pen.m;
  const float u = pen.u;
  const float rule = std::max(2.0f, 6 * u);
  const std::string_view title = menu.page().title;
  float right = m.title.x1;
  if (menu.depth() > 0) {
    // Where Back leads: the section this page belongs to.
    const std::span<const Section> sections = menu.layout().sections;
    if (menu.section() >= 0 && menu.section() < static_cast<int>(sections.size())) {
      const std::string_view parent = sections[static_cast<size_t>(menu.section())].name;
      ImFont* font = FontFor(parent, false);
      const float size = m.label_size * 0.9f;
      const float mid = m.title.y0 + (m.title.h() - rule) * 0.5f;
      const float w = TextRight(pen, font, size, right, mid, kInkSoft, parent);
      Chevron(pen, right - w - 22 * u, mid, 11 * u, -1, kInkSoft);
      right -= w + 60 * u;
    }
  }
  ImFont* font = FontFor(title, true);
  const float size = FitSize(font, m.title_size, title, right - m.title.x0);
  TextLeft(pen, font, size, m.title.x0, m.title.y0 + (m.title.h() - rule) * 0.5f, kInk, title);
  pen.dl->AddRectFilled(ImVec2(m.title.x0, m.title.y1 - rule), Max(m.title), kInk);
}

// A rounded card holding a value, its right edge at x1. Returns its left edge.
float ValueCard(const Pen& pen, float x1, float mid_y, std::string_view text, bool arrows,
                bool waiting, float max_w) {
  const float u = pen.u;
  const float h = 68 * u;
  const float pad = (arrows ? 62 : 30) * u;
  ImFont* font = FontFor(text, false);
  const float size = FitSize(font, pen.m.label_size, text, std::max(40 * u, max_w - pad * 2));
  const ImVec2 box = Measure(font, size, text);
  const float w = std::max(box.x + pad * 2, 150 * u);
  const Rect card = {x1 - w, mid_y - h * 0.5f, x1, mid_y + h * 0.5f};
  pen.dl->AddRectFilled(Min(card), Max(card), kPlate, h * 0.5f);
  Outline(pen, card, waiting ? kRed : kInk, h * 0.5f, std::max(1.5f, 4 * u));
  TextCentred(pen, font, size, card, waiting ? kRed : kInk, text);
  if (arrows) {
    Chevron(pen, card.x0 + 32 * u, mid_y, 11 * u, -1, kInk);
    Chevron(pen, card.x1 - 32 * u, mid_y, 11 * u, 1, kInk);
  }
  return card.x0;
}

void DrawRow(const Pen& pen, const Rect& r, int slot, const RowView& view, bool selected) {
  const Metrics& m = pen.m;
  const float u = pen.u;
  const float corner = 19 * u;
  const float mid = MidY(r);
  const float inset = 32 * u;

  pen.dl->AddRectFilled(Min(r), Max(r), selected ? kRowSelFill : kRowFill, corner);
  if (selected) {
    Outline(pen, r, kRed, corner, std::max(2.0f, 7 * u));
  } else {
    Outline(pen, r, kRowEdge, corner, std::max(1.0f, 3 * u));
  }

  const RowKind kind = view.row != nullptr ? view.row->kind : RowKind::kAction;
  float value_x0 = r.x1 - inset;  // where the value begins; the name must end before it
  const float half = r.w() * 0.5f;

  if (view.restart_row) {
    Chevron(pen, r.x1 - inset - 12 * u, mid, 14 * u, 1, kRed);
    value_x0 = r.x1 - inset - 40 * u;
  } else {
    switch (kind) {
      case RowKind::kToggle: {
        const float w = 150 * u;
        const float h = 68 * u;
        const Rect plate = {r.x1 - inset - w, mid - h * 0.5f, r.x1 - inset, mid + h * 0.5f};
        pen.dl->AddRectFilled(Min(plate), Max(plate), view.on ? kRed : kPlate, h * 0.5f);
        Outline(pen, plate, view.on ? kRed : kInk, h * 0.5f, std::max(1.5f, 4 * u));
        ImFont* font = FontFor(view.value, false);
        TextCentred(pen, font, m.label_size, plate, view.on ? kPlate : kInk, view.value);
        value_x0 = plate.x0;
        break;
      }
      case RowKind::kChoice:
        value_x0 = ValueCard(pen, r.x1 - inset, mid, view.value, true, false, half);
        break;
      case RowKind::kPadBind: {
        const bool waiting = view.value == "PRESS A BUTTON";
        const std::string shown = waiting ? view.value : PadButtonLabel(view.value);
        value_x0 = ValueCard(pen, r.x1 - inset, mid, shown, false, waiting, half);
        break;
      }
      case RowKind::kKeyBind: {
        const bool waiting = view.value == "PRESS A KEY";
        const std::string shown = view.value.empty() ? std::string("NONE") : Upper(view.value);
        value_x0 = ValueCard(pen, r.x1 - inset, mid, shown, false, waiting, half);
        break;
      }
      case RowKind::kText:
        value_x0 = ValueCard(pen, r.x1 - inset, mid, view.value.empty() ? "NONE" : view.value,
                             false, false, half);
        break;
      case RowKind::kSlider: {
        const Rect track = m.SliderTrack(slot);
        const float bar = 18 * u;
        const float f = static_cast<float>(std::clamp(view.fraction, 0.0, 1.0));
        const float knob_x = track.x0 + track.w() * f;
        pen.dl->AddRectFilled(ImVec2(track.x0, mid - bar * 0.5f), ImVec2(track.x1, mid + bar * 0.5f),
                              kTrack, bar * 0.5f);
        if (f > 0) {
          pen.dl->AddRectFilled(ImVec2(track.x0, mid - bar * 0.5f), ImVec2(knob_x, mid + bar * 0.5f),
                                kRed, bar * 0.5f);
        }
        pen.dl->AddCircleFilled(ImVec2(knob_x, mid), 28 * u, kKnobEdge, 32);
        pen.dl->AddCircleFilled(ImVec2(knob_x, mid), 22 * u, kRed, 32);
        ImFont* font = FontFor(view.value, false);
        TextRight(pen, font, m.label_size, r.x1 - inset, mid, kInk, view.value);
        value_x0 = track.x0 - 28 * u;
        break;
      }
      case RowKind::kSubPage:
        Chevron(pen, r.x1 - inset - 12 * u, mid, 14 * u, 1, kInk);
        value_x0 = r.x1 - inset - 40 * u;
        break;
      case RowKind::kAction:
        break;
    }
  }

  ImFont* font = FontFor(view.label, false);
  const float room = value_x0 - (r.x0 + inset) - 24 * u;
  const float size = FitSize(font, m.label_size, view.label, room);
  TextLeft(pen, font, size, r.x0 + inset, mid, view.restart_row ? kRed : kInk, view.label);
}

void DrawScrollMark(const Pen& pen, const Rect& area, int count, int top, int shown) {
  if (count <= shown || count <= 0) {
    return;
  }
  const float u = pen.u;
  const float x0 = area.x1 + 12 * u;
  const float w = std::max(2.0f, 8 * u);
  pen.dl->AddRectFilled(ImVec2(x0, area.y0), ImVec2(x0 + w, area.y1), kRowEdge, w * 0.5f);
  const float span = area.h();
  const float y0 = area.y0 + span * static_cast<float>(top) / static_cast<float>(count);
  const float y1 = area.y0 + span * static_cast<float>(top + shown) / static_cast<float>(count);
  pen.dl->AddRectFilled(ImVec2(x0, y0), ImVec2(x0 + w, y1), kInkSoft, w * 0.5f);
}

void DrawRows(const Pen& pen, const Menu& menu, const std::vector<RowView>& rows) {
  const int top = menu.scroll_top();
  const int count = static_cast<int>(rows.size());
  for (int slot = 0; slot < Metrics::kSlots && top + slot < count; ++slot) {
    const int index = top + slot;
    DrawRow(pen, pen.m.Row(slot), slot, rows[static_cast<size_t>(index)], index == menu.selected());
  }
  DrawScrollMark(pen, pen.m.rows_area, count, top, Metrics::kSlots);
}

void DrawList(const Pen& pen, const Menu& menu) {
  const Metrics& m = pen.m;
  const float u = pen.u;
  const std::vector<std::string> items = menu.list();
  const int top = menu.list_top();
  const int count = static_cast<int>(items.size());
  pen.dl->AddRectFilled(Min(m.rows_area), Max(m.rows_area), kSheet, 19 * u);
  for (int slot = 0; slot < Metrics::kSlots && top + slot < count; ++slot) {
    const int index = top + slot;
    const Rect r = m.ListItem(slot);
    const bool selected = index == menu.list_selected();
    const std::string& text = items[static_cast<size_t>(index)];
    pen.dl->AddRectFilled(Min(r), Max(r), kPlate, 19 * u);
    if (selected) {
      pen.dl->AddRectFilled(Min(r), Max(r), kRowSelFill, 19 * u);
      Outline(pen, r, kRed, 19 * u, std::max(2.0f, 7 * u));
    } else {
      Outline(pen, r, kInk, 19 * u, std::max(1.0f, 3 * u));
    }
    ImFont* font = FontFor(text, false);
    const float size = FitSize(font, m.label_size, text, r.w() - 80 * u);
    TextCentred(pen, font, size, r, kInk, text);
  }
  const Rect column = {m.ListItem(0).x0, m.rows_area.y0, m.ListItem(0).x1, m.rows_area.y1};
  DrawScrollMark(pen, column, count, top, Metrics::kSlots);
}

void DrawNote(const Pen& pen, std::string_view text, bool flash) {
  const Metrics& m = pen.m;
  const float u = pen.u;
  if (text.empty()) {
    return;
  }
  const float bar = std::max(2.0f, 10 * u);
  pen.dl->AddRectFilled(Min(m.note), Max(m.note), kNoteFill);
  pen.dl->AddRectFilled(Min(m.note), ImVec2(m.note.x0 + bar, m.note.y1), kRed);
  ImFont* font = flash ? pen.fonts.type_bold : pen.fonts.small_print;
  if (font == nullptr) {
    return;
  }
  const float x = m.note.x0 + bar + 22 * u;
  const float wrap = m.note.x1 - 20 * u - x;
  // Two lines at the usual size; a longer note is set a little smaller, never
  // below the smallest size the design allows.
  float size = m.small_size;
  ImVec2 box = font->CalcTextSizeA(size, FLT_MAX, wrap, text.data(), text.data() + text.size());
  if (box.y > m.note.h() - 8 * u) {
    size = std::max(24 * u, size * 0.92f);
    box = font->CalcTextSizeA(size, FLT_MAX, wrap, text.data(), text.data() + text.size());
  }
  const float y = m.note.y0 + std::max(4 * u, (m.note.h() - box.y) * 0.5f);
  pen.dl->PushClipRect(Min(m.note), Max(m.note), true);
  pen.dl->AddText(font, size, ImVec2(std::round(x), std::round(y)), flash ? kRed : kInk, text.data(),
                  text.data() + text.size(), wrap);
  pen.dl->PopClipRect();
}

// --- the hint bar -----------------------------------------------------------

struct Hint {
  std::vector<std::string> keys;
  std::string_view does;
};

void DrawHints(const Pen& pen, const std::vector<Hint>& hints) {
  const Metrics& m = pen.m;
  const float u = pen.u;
  const float mid = MidY(m.hint);
  const float key_h = 46 * u;
  ImFont* key_font = pen.fonts.type_bold;
  const float key_size = 26 * u;
  float x = m.hint.x0;
  for (const Hint& hint : hints) {
    for (const std::string& key : hint.keys) {
      const float w = std::max(key_h, Measure(key_font, key_size, key).x + 26 * u);
      const Rect cap = {x, mid - key_h * 0.5f, x + w, mid + key_h * 0.5f};
      pen.dl->AddRectFilled(Min(cap), Max(cap), kInk, key_h * 0.5f);
      TextCentred(pen, key_font, key_size, cap, kPlate, key);
      x += w + 8 * u;
    }
    ImFont* font = FontFor(hint.does, false);
    x += 6 * u;
    x += TextLeft(pen, font, m.label_size * 0.8f, x, mid, kInk, hint.does);
    x += 44 * u;
  }
}

void DrawHintBar(const Pen& pen, const Menu& menu, const ViewState& state) {
  const Device device = menu.last_device();
  if (device == Device::kTouch) {
    return;  // fingers need no legend
  }
  const bool pad = device == Device::kPad;
  std::vector<Hint> hints;
  switch (menu.mode()) {
    case Menu::Mode::kBrowse:
      if (pad) {
        hints.push_back({{"LB", "RB"}, "SECTION"});
        hints.push_back({{"A"}, "CHANGE"});
        // From a section's first page, going back closes the menu.
        if (menu.depth() > 0) {
          hints.push_back({{"B"}, "BACK"});
          if (!state.close_button.empty()) {
            hints.push_back({{state.close_button}, "CLOSE"});
          }
        } else {
          hints.push_back({{"B"}, "CLOSE"});
        }
      } else {
        hints.push_back({{"ARROWS"}, "MOVE"});
        hints.push_back({{"ENTER"}, "CHANGE"});
        hints.push_back({{"TAB"}, "SECTION"});
        hints.push_back({{"ESC"}, menu.depth() > 0 ? "BACK" : "CLOSE"});
      }
      break;
    case Menu::Mode::kList:
      hints.push_back({{pad ? "A" : "ENTER"}, "CHOOSE"});
      hints.push_back({{pad ? "B" : "ESC"}, "CANCEL"});
      break;
    case Menu::Mode::kCapturePad:
      hints.push_back({{}, "PRESS THE BUTTON TO USE"});
      break;
    case Menu::Mode::kCaptureKey:
      hints.push_back({{}, "PRESS THE KEY TO USE"});
      hints.push_back({{"ESC"}, "CANCEL"});
      break;
    case Menu::Mode::kText:
      hints.push_back({{"ENTER"}, "SAVE"});
      hints.push_back({{"ESC"}, "CANCEL"});
      break;
  }
  DrawHints(pen, hints);
}

}  // namespace

std::string PadButtonLabel(std::string_view source) {
  struct Name {
    std::string_view stored;
    std::string_view shown;
  };
  static constexpr Name kNames[] = {
      {"Back", "SELECT"},    {"Start", "START"},        {"DUp", "D PAD UP"},
      {"DDown", "D PAD DOWN"}, {"DLeft", "D PAD LEFT"}, {"DRight", "D PAD RIGHT"},
      {"L3", "LEFT STICK"},  {"R3", "RIGHT STICK"},     {"", "NONE"},
  };
  for (const Name& name : kNames) {
    if (source == name.stored) {
      return std::string(name.shown);
    }
  }
  return Upper(source);
}

void DrawMenu(ImDrawList* dl, const Menu& menu, const Metrics& metrics, const Fonts& fonts,
              const Logo& logo, const ViewState& state) {
  if (dl == nullptr || metrics.u <= 0) {
    return;
  }
  const Pen pen{dl, metrics, fonts, metrics.u};

  DrawFolder(pen);
  DrawLogo(pen, logo);
  DrawSections(pen, menu);
  DrawStamp(pen);
  if (state.game_held) {
    const std::string_view caption = "GAME PAUSED";
    ImFont* font = FontFor(caption, false);
    const float size = FitSize(font, metrics.label_size, caption, metrics.caption.w());
    TextCentred(pen, font, size, metrics.caption, kRed, caption);
  }

  DrawTitle(pen, menu);
  const std::vector<RowView> rows = menu.rows();
  DrawRows(pen, menu, rows);
  if (menu.mode() == Menu::Mode::kList) {
    DrawList(pen, menu);
  }
  if (!state.flash.empty()) {
    DrawNote(pen, state.flash, true);
  } else if (menu.selected() >= 0 && menu.selected() < static_cast<int>(rows.size())) {
    DrawNote(pen, rows[static_cast<size_t>(menu.selected())].note, false);
  }
  DrawHintBar(pen, menu, state);
}

}  // namespace ge::menu
