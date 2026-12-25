// Draws the pause menu. See ge_menu_view.h.

#include "ge_menu_view.h"

#include "ge_menu_palette.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <string_view>
#include <vector>

namespace ge::menu {
namespace {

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

// weight thickens the strokes by that many pixels: the display font is drawn
// with hairlines, and names and titles need more body than that.
void Text(const Pen& pen, ImFont* font, float size, ImVec2 pos, ImU32 colour,
          std::string_view text, float weight = 0) {
  if (font == nullptr || text.empty()) {
    return;
  }
  const ImVec2 at(std::round(pos.x), std::round(pos.y));
  pen.dl->AddText(font, size, at, colour, text.data(), text.data() + text.size());
  if (weight > 0) {
    pen.dl->AddText(font, size, ImVec2(at.x + weight, at.y), colour, text.data(),
                    text.data() + text.size());
  }
}

// Text with its left edge at x, centred on the line y.
float TextLeft(const Pen& pen, ImFont* font, float size, float x, float mid_y, ImU32 colour,
               std::string_view text, float weight = 0) {
  const ImVec2 box = Measure(font, size, text);
  Text(pen, font, size, ImVec2(x, mid_y - box.y * 0.5f), colour, text, weight);
  return box.x;
}

float TextRight(const Pen& pen, ImFont* font, float size, float x1, float mid_y, ImU32 colour,
                std::string_view text, float weight = 0) {
  const ImVec2 box = Measure(font, size, text);
  Text(pen, font, size, ImVec2(x1 - box.x, mid_y - box.y * 0.5f), colour, text, weight);
  return box.x;
}

void TextCentred(const Pen& pen, ImFont* font, float size, const Rect& r, ImU32 colour,
                 std::string_view text) {
  const ImVec2 box = Measure(font, size, text);
  Text(pen, font, size,
       ImVec2((r.x0 + r.x1 - box.x) * 0.5f, (r.y0 + r.y1 - box.y) * 0.5f), colour, text);
}

// Text set with extra room between its letters, as a rubber stamp is cut.
float SpacedWidth(ImFont* font, float size, std::string_view text, float gap) {
  float w = 0;
  for (size_t i = 0; i < text.size(); ++i) {
    w += Measure(font, size, text.substr(i, 1)).x + (i + 1 < text.size() ? gap : 0.0f);
  }
  return w;
}

void SpacedText(const Pen& pen, ImFont* font, float size, ImVec2 pos, ImU32 colour,
                std::string_view text, float gap) {
  if (font == nullptr) {
    return;
  }
  float x = pos.x;
  for (size_t i = 0; i < text.size(); ++i) {
    const std::string_view letter = text.substr(i, 1);
    pen.dl->AddText(font, size, ImVec2(x, pos.y), colour, letter.data(), letter.data() + 1);
    x += Measure(font, size, letter).x + gap;
  }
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

// A soft shadow under a shape: the shape drawn a few times, each a little
// larger and fainter, moved down by drop. colour's alpha is how dark the
// shadow is right at the shape's edge. Whatever casts it must be opaque.
void Shadow(const Pen& pen, const Rect& r, float rounding, float blur, float drop, ImU32 colour) {
  constexpr int kLayers = 4;
  const ImU32 alpha = (colour >> IM_COL32_A_SHIFT) & 0xFF;
  const ImU32 layer = (colour & ~IM_COL32_A_MASK) |
                      (std::max<ImU32>(1, alpha / kLayers) << IM_COL32_A_SHIFT);
  for (int i = kLayers; i >= 1; --i) {
    const float grow = blur * 0.6f * static_cast<float>(i) / kLayers;
    pen.dl->AddRectFilled(ImVec2(r.x0 - grow, r.y0 - grow + drop),
                          ImVec2(r.x1 + grow, r.y1 + grow + drop), layer, rounding + grow);
  }
}

// Recolours what was added to the draw list since first_vertex so that it
// runs from one colour at y0 to another at y1. Each point keeps its own
// transparency, so smoothed edges stay smooth.
void ShadeDown(ImDrawList* dl, int first_vertex, float y0, float y1, ImU32 top, ImU32 bottom) {
  const float span = y1 - y0;
  if (!(span > 0)) {
    return;
  }
  const auto channel = [](ImU32 a, ImU32 b, int shift, float t) {
    const float from = static_cast<float>((a >> shift) & 0xFF);
    const float to = static_cast<float>((b >> shift) & 0xFF);
    return static_cast<ImU32>(std::lround(from + (to - from) * t)) << shift;
  };
  for (int i = first_vertex; i < dl->VtxBuffer.Size; ++i) {
    ImDrawVert& v = dl->VtxBuffer[i];
    const float t = std::clamp((v.pos.y - y0) / span, 0.0f, 1.0f);
    v.col = (v.col & IM_COL32_A_MASK) | channel(top, bottom, IM_COL32_R_SHIFT, t) |
            channel(top, bottom, IM_COL32_G_SHIFT, t) | channel(top, bottom, IM_COL32_B_SHIFT, t);
  }
}

void FillDown(const Pen& pen, const Rect& r, ImU32 top, ImU32 bottom, float rounding,
              ImDrawFlags flags = 0) {
  const int first = pen.dl->VtxBuffer.Size;
  pen.dl->AddRectFilled(Min(r), Max(r), top, rounding, flags);
  ShadeDown(pen.dl, first, r.y0, r.y1, top, bottom);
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
  const float corner = 18 * u;
  const float edge = std::max(1.5f, 2 * u);

  pen.dl->AddRectFilled(Min(m.screen), Max(m.screen), kDim);
  Shadow(pen, m.folder, corner, 56 * u, 20 * u, IM_COL32(0, 0, 0, 170));

  // The folder's tab, standing a little above its top edge.
  const Rect tab = {m.folder.x0 + 44 * u, m.folder.y0 - 20 * u, m.folder.x0 + 360 * u,
                    m.folder.y0 + corner};
  pen.dl->AddRectFilled(Min(tab), Max(tab), kRailTop, 12 * u, ImDrawFlags_RoundCornersTop);
  pen.dl->AddRect(Min(tab), Max(tab), kFolderEdge, 12 * u, ImDrawFlags_RoundCornersTop, edge);

  FillDown(pen, m.folder, kFolderTop, kFolderBottom, corner);
  FillDown(pen, m.left, kRailTop, kRailBottom, corner, ImDrawFlags_RoundCornersLeft);
  // The fold between the left column and the page: a crease with light on
  // its far side.
  pen.dl->AddRectFilled(ImVec2(m.left.x1 - 2.5f * u, m.left.y0 + edge),
                        ImVec2(m.left.x1, m.left.y1 - edge), kCrease);
  pen.dl->AddRectFilled(ImVec2(m.left.x1, m.left.y0 + edge),
                        ImVec2(m.left.x1 + std::max(1.0f, u), m.left.y1 - edge), kSheen);
  pen.dl->AddRectFilled(ImVec2(m.folder.x0 + corner, m.folder.y0 + edge),
                        ImVec2(m.folder.x1 - corner, m.folder.y0 + edge + std::max(1.0f, 1.5f * u)),
                        kSheen);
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
  const float edge = std::max(1.5f, 2 * u);
  const float hair = std::max(1.0f, 1.5f * u);
  const std::span<const Section> sections = menu.layout().sections;
  for (int i = 0; i < static_cast<int>(sections.size()); ++i) {
    const Rect r = m.Section(i);
    const bool on = i == menu.section();
    const std::string_view name = sections[static_cast<size_t>(i)].name;
    const float text_x = r.x0 + 46 * u;
    if (on) {
      // The open section is the page's own colour and runs into it, across
      // the fold.
      const Rect band = {r.x0 + edge, r.y0, r.x1 + std::max(1.0f, u), r.y1};
      FillDown(pen, band, kFolderTop, IM_COL32(216, 201, 159, 255), 0);
      pen.dl->AddRectFilled(ImVec2(band.x0, band.y0 - hair), ImVec2(r.x1, band.y0), kCrease);
      pen.dl->AddRectFilled(ImVec2(band.x0, band.y1), ImVec2(r.x1, band.y1 + hair), kCrease);
      pen.dl->AddRectFilled(Min(band), ImVec2(band.x0 + 10 * u, band.y1), kRed);
    }
    ImFont* font = FontFor(name, false);
    const float size = FitSize(font, m.label_size * 1.25f, name, r.x1 - text_x - 20 * u);
    TextLeft(pen, font, size, text_x, MidY(r), on ? kInk : kInkSoft, name, on ? 0.6f * u : 0.0f);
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
  ImFont* font = pen.fonts.type_bold;
  if (font == nullptr) {
    return;
  }
  const float gap = 4 * u;
  float size = 33 * u;
  const float room = r.w() - 70 * u;
  const float natural = SpacedWidth(font, size, word, gap);
  if (natural > room && natural > 0) {
    size = std::max(size * 0.6f, size * room / natural);
  }
  const ImVec2 box(SpacedWidth(font, size, word, gap), Measure(font, size, word).y);
  const ImVec2 mid((r.x0 + r.x1) * 0.5f, (r.y0 + r.y1) * 0.5f);
  const Rect frame = {mid.x - box.x * 0.5f - 30 * u, mid.y - box.y * 0.5f - 22 * u,
                      mid.x + box.x * 0.5f + 30 * u, mid.y + box.y * 0.5f + 22 * u};
  const Rect inner = {frame.x0 + 7 * u, frame.y0 + 7 * u, frame.x1 - 7 * u, frame.y1 - 7 * u};

  const int first = pen.dl->VtxBuffer.Size;
  Outline(pen, frame, kStamp, 7 * u, std::max(2.0f, 4.5f * u));
  Outline(pen, inner, kStamp, 3 * u, std::max(1.0f, 1.5f * u));
  SpacedText(pen, font, size, ImVec2(mid.x - box.x * 0.5f, mid.y - box.y * 0.5f), kStamp, word, gap);
  // Where the ink did not take: specks of the card underneath. The same
  // specks every time, so the stamp does not shimmer.
  uint32_t seed = 7;
  const auto next = [&seed]() {
    seed = seed * 1664525u + 1013904223u;
    return static_cast<float>((seed >> 8) & 0xFFFF) / 65535.0f;
  };
  for (int i = 0; i < 46; ++i) {
    const float x = frame.x0 + next() * frame.w();
    const float y = frame.y0 + next() * frame.h();
    const float size_x = (2 + next() * 5) * u;
    const float size_y = size_x * (0.6f + next() * 0.8f);
    const ImU32 alpha = static_cast<ImU32>(140 + next() * 115);
    pen.dl->AddRectFilled(ImVec2(x, y), ImVec2(x + size_x, y + size_y),
                          (kRailBottom & ~IM_COL32_A_MASK) | (alpha << IM_COL32_A_SHIFT),
                          std::min(size_x, size_y) * 0.5f);
  }
  Rotate(pen.dl, first, mid, -0.122f);  // 7 degrees
}

// --- the page ---------------------------------------------------------------

// The foot of the left column: the time, and the battery where there is one.
// Quiet on purpose -- soft ink, no card -- and red only when the battery is
// running out. The display font has no colon or percent sign, so the two dots
// and the battery are drawn.
void DrawStatus(const Pen& pen, const Clock& clock, const Battery& battery) {
  if (!clock.known && !battery.known) {
    return;
  }
  const float u = pen.u;
  const Rect& r = pen.m.status;
  const float mid = MidY(r);
  ImFont* font = FontFor("0", false);
  // The display font's digits are short (about half the size asked for) and
  // sit on the line, so they are set large; at this size their middle is the
  // middle of the line. Its baseline is about a fifth of the size below the middle of
  // the line (measured), which is what lines AM / PM up with the digits.
  const float size = 40 * u;
  const float suffix_size = 22 * u;  // ("small" is a macro in the Windows headers)
  const float suffix_drop = 0.2f * (size - suffix_size);
  const float weight = 0.45f * u;
  const ImU32 ink = kInkSoft;
  const ImU32 battery_ink = RunningOut(battery) ? kRed : kInkSoft;

  const float dots_w = 16 * u;
  const float suffix_gap = 8 * u;
  float clock_w = 0;
  if (clock.known) {
    clock_w = Measure(font, size, clock.hours).x + dots_w + Measure(font, size, clock.minutes).x;
    if (!clock.suffix.empty()) {
      clock_w += suffix_gap + Measure(font, suffix_size, clock.suffix).x;
    }
  }
  const std::string percent = battery.known ? std::to_string(battery.percent) : std::string();
  const float body_w = 46 * u;
  const float body_h = 24 * u;
  const float cap_w = 5 * u;
  const float bolt_w = 14 * u;
  const float icon_gap = 10 * u;
  float battery_w = 0;
  if (battery.known) {
    battery_w = body_w + cap_w + icon_gap + Measure(font, size, percent).x;
    if (battery.charging) {
      battery_w += bolt_w + 6 * u;
    }
  }
  const float between = clock.known && battery.known ? 44 * u : 0;
  float x = std::round((r.x0 + r.x1 - (clock_w + between + battery_w)) * 0.5f);

  if (clock.known) {
    x += TextLeft(pen, font, size, x, mid, ink, clock.hours, weight);
    const float dot = 2.6f * u;
    const float dx = x + dots_w * 0.5f;
    pen.dl->AddCircleFilled(ImVec2(dx, mid - 5.5f * u), dot, ink, 12);
    pen.dl->AddCircleFilled(ImVec2(dx, mid + 5.5f * u), dot, ink, 12);
    x += dots_w;
    x += TextLeft(pen, font, size, x, mid, ink, clock.minutes, weight);
    if (!clock.suffix.empty()) {
      x += suffix_gap;
      x += TextLeft(pen, font, suffix_size, x, mid + suffix_drop, ink, clock.suffix, weight);
    }
    x += between;
  }
  if (battery.known) {
    if (battery.charging) {
      // A suffix_size bolt: two triangles, tip to tip.
      const float top = mid - 12 * u;
      pen.dl->AddTriangleFilled(ImVec2(x + 9 * u, top), ImVec2(x + 1 * u, top + 13 * u),
                                ImVec2(x + 8 * u, top + 13 * u), battery_ink);
      pen.dl->AddTriangleFilled(ImVec2(x + 13 * u, top + 10 * u), ImVec2(x + 6 * u, top + 10 * u),
                                ImVec2(x + 5 * u, top + 24 * u), battery_ink);
      x += bolt_w + 6 * u;
    }
    const Rect body = {x, mid - body_h * 0.5f, x + body_w, mid + body_h * 0.5f};
    const float line = std::max(1.5f, 2.5f * u);
    Outline(pen, body, battery_ink, 5 * u, line);
    pen.dl->AddRectFilled(ImVec2(body.x1 + 1 * u, mid - 5 * u), ImVec2(body.x1 + cap_w, mid + 5 * u),
                          battery_ink, 2 * u);
    const float inset = 5 * u;
    const float room = body_w - inset * 2;
    const float filled = room * static_cast<float>(battery.percent) / 100.0f;
    if (filled >= 1.0f) {
      pen.dl->AddRectFilled(ImVec2(body.x0 + inset, body.y0 + inset),
                            ImVec2(body.x0 + inset + filled, body.y1 - inset), battery_ink, 1.5f * u);
    }
    x += body_w + cap_w + icon_gap;
    TextLeft(pen, font, size, x, mid, battery_ink, percent, weight);
  }
}

void DrawTitle(const Pen& pen, const Menu& menu) {
  const Metrics& m = pen.m;
  const float u = pen.u;
  const float rule = std::max(1.5f, 3 * u);
  const std::string_view title = menu.page().title;
  const float mid = m.title.y0 + (m.title.h() - rule) * 0.5f;
  float right = m.title.x1;
  if (menu.depth() > 0) {
    // Where Back leads: the section this page belongs to.
    const std::span<const Section> sections = menu.layout().sections;
    if (menu.section() >= 0 && menu.section() < static_cast<int>(sections.size())) {
      const std::string_view parent = sections[static_cast<size_t>(menu.section())].name;
      ImFont* font = FontFor(parent, false);
      const float size = m.label_size * 0.9f;
      const float w = TextRight(pen, font, size, right, mid, kInkSoft, parent);
      Chevron(pen, right - w - 22 * u, mid, 11 * u, -1, kInkSoft);
      right -= w + 60 * u;
    }
  }
  ImFont* font = FontFor(title, true);
  const float size = FitSize(font, m.title_size, title, right - m.title.x0);
  TextLeft(pen, font, size, m.title.x0, mid, kInk, title, 0.7f * u);
  pen.dl->AddRectFilled(ImVec2(m.title.x0, m.title.y1 - rule), Max(m.title), kInk);
}

// The plate a value sits on, its right edge at x1. Plates share a width so
// they line up down the page (ValuePlateWidth). Returns its left edge.
float ValuePlate(const Pen& pen, float x1, float mid_y, std::string_view text, bool arrows,
                 bool waiting, float room) {
  const float u = pen.u;
  const float h = 66 * u;
  const float pad = (arrows ? 60 : 30) * u;
  ImFont* font = FontFor(text, false);
  const float w = ValuePlateWidth(Measure(font, pen.m.label_size, text).x, pad, 372 * u, room);
  const float size = FitSize(font, pen.m.label_size, text, std::max(40 * u, w - pad * 2));
  const Rect plate = {x1 - w, mid_y - h * 0.5f, x1, mid_y + h * 0.5f};
  pen.dl->AddRectFilled(Min(plate), Max(plate), kPlate, h * 0.5f);
  Outline(pen, plate, waiting ? kRed : kPlateEdge, h * 0.5f, std::max(1.5f, 2 * u));
  TextCentred(pen, font, size, plate, waiting ? kRed : kInk, text);
  if (arrows) {
    Chevron(pen, plate.x0 + 34 * u, mid_y, 11 * u, -1, kInk);
    Chevron(pen, plate.x1 - 34 * u, mid_y, 11 * u, 1, kInk);
  }
  return plate.x0;
}

// A row's card. The picked one is paper, edged in red and lifted off the page.
void RowCard(const Pen& pen, const Rect& r, bool selected) {
  const float u = pen.u;
  const float corner = 14 * u;
  if (selected) {
    Shadow(pen, r, corner, 20 * u, 8 * u, kLift);
    pen.dl->AddRectFilled(Min(r), Max(r), kPaper, corner);
    Outline(pen, r, kRed, corner, std::max(2.0f, 3.5f * u));
    return;
  }
  pen.dl->AddRectFilled(ImVec2(r.x0, r.y0 + 2 * u), ImVec2(r.x1, r.y1 + 2.5f * u), kRowShade, corner);
  pen.dl->AddRectFilled(Min(r), Max(r), kRowFill, corner);
  pen.dl->AddRectFilled(ImVec2(r.x0 + corner, r.y0 + 1.5f * u),
                        ImVec2(r.x1 - corner, r.y0 + 1.5f * u + std::max(1.0f, 2 * u)), kSheen);
  Outline(pen, r, kRowEdge, corner, std::max(1.0f, 1.5f * u));
}

void DrawRow(const Pen& pen, const Rect& r, int slot, const RowView& view, bool selected) {
  const Metrics& m = pen.m;
  const float u = pen.u;
  const float mid = MidY(r);
  const float inset = 32 * u;

  RowCard(pen, r, selected);

  const RowKind kind = view.row != nullptr ? view.row->kind : RowKind::kAction;
  float value_x0 = r.x1 - inset;  // where the value begins; the name must end before it
  const float half = r.w() * 0.5f;

  if (view.restart_row) {
    Chevron(pen, r.x1 - inset - 12 * u, mid, 14 * u, 1, kRed);
    value_x0 = r.x1 - inset - 40 * u;
  } else {
    switch (kind) {
      case RowKind::kToggle: {
        // A switch, so that on and off are told apart from a list of choices
        // at a glance; the word beside it says which.
        const float w = 108 * u;
        const float h = 56 * u;
        const Rect groove = {r.x1 - inset - w, mid - h * 0.5f, r.x1 - inset, mid + h * 0.5f};
        pen.dl->AddRectFilled(Min(groove), Max(groove), view.on ? kRed : kSwitchOff, h * 0.5f);
        Outline(pen, groove, view.on ? kRedEdge : kSwitchEdge, h * 0.5f, std::max(1.5f, 2 * u));
        const float knob = 22 * u;
        const float knob_x = view.on ? groove.x1 - 6 * u - knob : groove.x0 + 6 * u + knob;
        pen.dl->AddCircleFilled(ImVec2(knob_x, mid + 2 * u), knob + u, kKnobShade, 32);
        pen.dl->AddCircleFilled(ImVec2(knob_x, mid), knob, kPaper, 32);
        ImFont* font = FontFor(view.value, false);
        const float word_x1 = groove.x0 - 24 * u;
        value_x0 = word_x1 - TextRight(pen, font, m.label_size, word_x1, mid, kInk, view.value);
        break;
      }
      case RowKind::kChoice:
        value_x0 = ValuePlate(pen, r.x1 - inset, mid, view.value, true, false, half);
        break;
      case RowKind::kPadBind: {
        const bool waiting = view.value == "PRESS A BUTTON";
        const std::string shown = waiting ? view.value : PadButtonLabel(view.value);
        value_x0 = ValuePlate(pen, r.x1 - inset, mid, shown, false, waiting, half);
        break;
      }
      case RowKind::kKeyBind: {
        const bool waiting = view.value == "PRESS A KEY";
        const std::string shown = view.value.empty() ? std::string("NONE") : Upper(view.value);
        value_x0 = ValuePlate(pen, r.x1 - inset, mid, shown, false, waiting, half);
        break;
      }
      case RowKind::kText:
        value_x0 = ValuePlate(pen, r.x1 - inset, mid, view.value.empty() ? "NONE" : view.value,
                              false, false, half);
        break;
      case RowKind::kSlider: {
        const Rect track = m.SliderTrack(slot);
        const float bar = 12 * u;
        const float f = static_cast<float>(std::clamp(view.fraction, 0.0, 1.0));
        const float knob_x = track.x0 + track.w() * f;
        pen.dl->AddRectFilled(ImVec2(track.x0, mid - bar * 0.5f), ImVec2(track.x1, mid + bar * 0.5f),
                              kTrack, bar * 0.5f);
        // The groove is cut into the card: shade along its upper lip.
        pen.dl->AddRectFilled(ImVec2(track.x0 + bar * 0.5f, mid - bar * 0.5f),
                              ImVec2(track.x1 - bar * 0.5f, mid - bar * 0.5f + std::max(1.0f, 2.5f * u)),
                              kTrackShade);
        if (f > 0) {
          pen.dl->AddRectFilled(ImVec2(track.x0, mid - bar * 0.5f), ImVec2(knob_x, mid + bar * 0.5f),
                                kRed, bar * 0.5f);
        }
        pen.dl->AddCircleFilled(ImVec2(knob_x, mid + 2 * u), 24 * u, kKnobShade, 32);
        pen.dl->AddCircleFilled(ImVec2(knob_x, mid), 23 * u, kPaper, 32);
        pen.dl->AddCircleFilled(ImVec2(knob_x, mid), 19 * u, kRed, 32);
        // Numbers are typed: the display font has no decimal point, and its
        // figures are small beside its capitals.
        TextRight(pen, pen.fonts.type_bold, 34 * u, r.x1 - inset, mid, kInk, view.value);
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
  TextLeft(pen, font, size, r.x0 + inset, mid, view.restart_row ? kRed : kInk, view.label,
           0.45f * u);
}

void DrawScrollMark(const Pen& pen, const Rect& area, int count, int top, int shown) {
  if (count <= shown || count <= 0) {
    return;
  }
  const float u = pen.u;
  const float x0 = area.x1 + 12 * u;
  const float w = std::max(2.0f, 6 * u);
  pen.dl->AddRectFilled(ImVec2(x0, area.y0), ImVec2(x0 + w, area.y1), kMarkTrack, w * 0.5f);
  const float span = area.h();
  const float y0 = area.y0 + span * static_cast<float>(top) / static_cast<float>(count);
  const float y1 = area.y0 + span * static_cast<float>(top + shown) / static_cast<float>(count);
  pen.dl->AddRectFilled(ImVec2(x0, y0), ImVec2(x0 + w, y1), kMarkThumb, w * 0.5f);
}

void DrawRows(const Pen& pen, const Menu& menu, const std::vector<RowView>& rows) {
  const int top = menu.scroll_top();
  const int count = static_cast<int>(rows.size());
  // The picked row is drawn last: it is lifted, and its shadow falls on its
  // neighbours.
  int picked_slot = -1;
  for (int slot = 0; slot < Metrics::kSlots && top + slot < count; ++slot) {
    const int index = top + slot;
    if (index == menu.selected()) {
      picked_slot = slot;
      continue;
    }
    DrawRow(pen, pen.m.Row(slot), slot, rows[static_cast<size_t>(index)], false);
  }
  if (picked_slot >= 0) {
    DrawRow(pen, pen.m.Row(picked_slot), picked_slot, rows[static_cast<size_t>(top + picked_slot)],
            true);
  }
  DrawScrollMark(pen, pen.m.rows_area, count, top, Metrics::kSlots);
}

void DrawListItem(const Pen& pen, const Rect& r, std::string_view text, bool selected) {
  const float u = pen.u;
  const float corner = 14 * u;
  if (selected) {
    Shadow(pen, r, corner, 20 * u, 8 * u, kLift);
    pen.dl->AddRectFilled(Min(r), Max(r), kPaper, corner);
    Outline(pen, r, kRed, corner, std::max(2.0f, 3.5f * u));
  } else {
    pen.dl->AddRectFilled(Min(r), Max(r), kPlate, corner);
    Outline(pen, r, kPlateEdge, corner, std::max(1.0f, 1.5f * u));
  }
  ImFont* font = FontFor(text, false);
  const float size = FitSize(font, pen.m.label_size, text, r.w() - 80 * u);
  TextCentred(pen, font, size, r, kInk, text);
}

void DrawList(const Pen& pen, const Menu& menu) {
  const Metrics& m = pen.m;
  const std::vector<std::string> items = menu.list();
  const int top = menu.list_top();
  const int count = static_cast<int>(items.size());
  pen.dl->AddRectFilled(Min(m.rows_area), Max(m.rows_area), kSheet, 14 * pen.u);
  int picked_slot = -1;
  for (int slot = 0; slot < Metrics::kSlots && top + slot < count; ++slot) {
    const int index = top + slot;
    if (index == menu.list_selected()) {
      picked_slot = slot;
      continue;
    }
    DrawListItem(pen, m.ListItem(slot), items[static_cast<size_t>(index)], false);
  }
  if (picked_slot >= 0) {
    DrawListItem(pen, m.ListItem(picked_slot), items[static_cast<size_t>(top + picked_slot)], true);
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
  const float bar = std::max(2.0f, 6 * u);
  pen.dl->AddRectFilled(ImVec2(m.note.x0, m.note.y0 + 14 * u),
                        ImVec2(m.note.x0 + bar, m.note.y1 - 14 * u), kRed, bar * 0.5f);
  ImFont* font = flash ? pen.fonts.type_bold : pen.fonts.small_print;
  if (font == nullptr) {
    return;
  }
  const float x = m.note.x0 + bar + 20 * u;
  const float wrap = m.note.x1 - 8 * u - x;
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
  const float key_h = 44 * u;
  ImFont* key_font = pen.fonts.type_bold;
  const float key_size = 24 * u;
  float x = m.hint.x0;
  for (const Hint& hint : hints) {
    for (const std::string& key : hint.keys) {
      const float w = std::max(key_h, Measure(key_font, key_size, key).x + 28 * u);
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
  if (state.caption != ge::hold::Caption::kNone) {
    const std::string_view caption = state.caption == ge::hold::Caption::kPaused
                                         ? "GAME PAUSED"
                                         : "ONLINE - NOT PAUSED";
    ImFont* font = FontFor(caption, false);
    const float size = FitSize(font, metrics.label_size, caption, metrics.caption.w());
    TextCentred(pen, font, size, metrics.caption, kRed, caption);
  }
  DrawStatus(pen, state.clock, state.battery);

  DrawTitle(pen, menu);
  const std::vector<RowView> rows = menu.rows();
  DrawRows(pen, menu, rows);
  if (menu.mode() == Menu::Mode::kList) {
    DrawList(pen, menu);
  }
  // Under the rows: only a short message about something just done ("Look
  // saved."), which nothing else on the page would show. The selected row's
  // explanation (its note) is deliberately not drawn on any page; the owner
  // asked for those lines to go.
  if (!state.flash.empty()) {
    DrawNote(pen, state.flash, true);
  }
  DrawHintBar(pen, menu, state);
}

}  // namespace ge::menu
