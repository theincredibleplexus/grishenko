// ge - ReXGlue Recompiled Project
//
// Draws the weapon wheel. See ge_wheel_view.h.

#include "ge_wheel_view.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>

#include <imgui.h>

#include "ge_weapon_names.h"
#include "ge_wheel.h"
#include "menu/ge_menu_assets.h"
#include "menu/ge_menu_metrics.h"
#include "menu/ge_menu_palette.h"

namespace ge {
namespace {

using namespace ge::menu;

constexpr float kTurn = 6.28318530718f;

// Sizes, in the menu's unit (a 1920 by 1080 box fits the screen).
constexpr float kOuter = 388;       // the ring the weapons' cards sit on
constexpr float kInner = 204;
// The widest a card is, as an angle each side of its middle. With six weapons
// or more the cards meet; with fewer they stay this size and stand apart,
// which reads as cards laid round a dial and not as a ring cut in halves.
constexpr float kWidest = 0.56f;
constexpr float kStandOut = 12;     // how far the place pointed at stands out
constexpr float kGap = 10;          // between two places, at the middle of the ring
constexpr float kSeal = 168;        // the disc in the middle
constexpr float kNameSize = 31;     // names on the ring
constexpr float kNameRoom = 178;    // the widest a name's line may be
constexpr float kSmallest = 0.62f;  // names are left off the ring rather than set smaller than this
constexpr float kSealName = 46;
constexpr float kSealRoom = 268;
constexpr uint32_t kFadeMs = 90;
// No reading of the controller for this long: the game is standing still or
// gone, and the wheel is not shown over it.
constexpr uint32_t kUnseenMs = 250;

constexpr ImU32 kVeil = IM_COL32(8, 7, 6, 92);  // the game behind, dimmed a little

struct Dial {
  ImDrawList* dl;
  ImVec2 c;
  float u;
  float fade;  // 0..1 as it appears

  ImU32 Ink(ImU32 colour) const {
    const float alpha = static_cast<float>((colour >> IM_COL32_A_SHIFT) & 0xFF) * fade;
    return (colour & ~IM_COL32_A_MASK) |
           (static_cast<ImU32>(std::lround(alpha)) << IM_COL32_A_SHIFT);
  }
};

// Wheel angles are 0 at the top and grow clockwise; the drawing library's are
// 0 at the right.
float Lib(float wheel_angle) { return wheel_angle - kTurn / 4; }

ImVec2 At(const Dial& d, float wheel_angle, float radius) {
  return ImVec2(d.c.x + std::sin(wheel_angle) * radius, d.c.y - std::cos(wheel_angle) * radius);
}

// The part of a ring between two angles and two radii, as a path.
void Sector(const Dial& d, float a0, float a1, float inner, float outer) {
  const int steps = std::max(4, static_cast<int>(std::ceil((a1 - a0) / kTurn * 120)));
  d.dl->PathArcTo(d.c, outer, Lib(a0), Lib(a1), steps);
  d.dl->PathArcTo(d.c, inner, Lib(a1), Lib(a0), steps);
}

void FillSector(const Dial& d, float a0, float a1, float inner, float outer, ImU32 colour) {
  Sector(d, a0, a1, inner, outer);
  d.dl->PathFillConcave(d.Ink(colour));
}

void EdgeSector(const Dial& d, float a0, float a1, float inner, float outer, ImU32 colour,
                float thickness) {
  Sector(d, a0, a1, inner, outer);
  d.dl->PathStroke(d.Ink(colour), ImDrawFlags_Closed, thickness);
}

float Width(ImFont* font, float size, std::string_view text) {
  if (font == nullptr || text.empty()) {
    return 0;
  }
  return font->CalcTextSizeA(size, FLT_MAX, 0.0f, text.data(), text.data() + text.size()).x;
}

// One or two lines, centred on a point. weight thickens the strokes by that
// many pixels (the display font is drawn in hairlines).
void Lines(const Dial& d, ImFont* font, float size, ImVec2 mid, ImU32 colour,
           std::string_view first, std::string_view second, float weight) {
  if (font == nullptr) {
    return;
  }
  const float line = size * 1.08f;
  const int count = second.empty() ? 1 : 2;
  float y = mid.y - line * static_cast<float>(count) * 0.5f + (line - size) * 0.5f;
  for (const std::string_view text : {first, second}) {
    if (text.empty()) {
      continue;
    }
    const ImVec2 at(std::round(mid.x - Width(font, size, text) * 0.5f), std::round(y));
    d.dl->AddText(font, size, at, d.Ink(colour), text.data(), text.data() + text.size());
    if (weight > 0) {
      d.dl->AddText(font, size, ImVec2(at.x + weight, at.y), d.Ink(colour), text.data(),
                    text.data() + text.size());
    }
    y += line;
  }
}

std::string NameOf(int id) { return WeaponLabel(id); }

// The size every name on the ring is set at, so that the longest fits its
// place; 0 if that would be too small to read, and the ring then goes without.
float RingNameSize(const wheel::View& view, float u) {
  const int n = view.places.count;
  const float mid = (kOuter + kInner) * 0.5f * u;
  float room = kNameRoom * u;
  // A card at the top or bottom is as wide as its angle makes it.
  const float half = std::min(kTurn / 2 / static_cast<float>(n), kWidest);
  room = std::min(room, 0.86f * 2 * mid * std::sin(half));
  float share = 1;
  for (int i = 0; i < n; ++i) {
    const std::string name = NameOf(view.places.ids[i]);
    const auto [first, second] = wheel::SplitName(name);
    ImFont* font = FontFor(name, false);
    const float w = std::max(Width(font, kNameSize * u, first), Width(font, kNameSize * u, second));
    if (w > room) {
      share = std::min(share, room / w);
    }
  }
  return share < kSmallest ? 0 : kNameSize * u * share;
}

void DrawRing(const Dial& d, const wheel::View& view) {
  const float u = d.u;
  const int n = view.places.count;
  const float width = kTurn / static_cast<float>(n);
  const float mid = (kOuter + kInner) * 0.5f;
  const float half = std::min(width * 0.5f - kGap * 0.5f / mid, kWidest);
  const float edge = std::max(1.0f, 1.5f * u);
  // What a card's shadow is drawn with: the same dial, moved down a little.
  Dial low = d;
  low.c.y += 7 * u;

  const float name_size = RingNameSize(view, u);
  for (int pass = 0; pass < 2; ++pass) {  // the place pointed at goes on top
    for (int i = 0; i < n; ++i) {
      const bool pointed = i == view.pointed;
      if (pointed != (pass == 1)) {
        continue;
      }
      const float centre = width * static_cast<float>(i);
      const float a0 = centre - half;
      const float a1 = centre + half;
      const float outer = (kOuter + (pointed ? kStandOut : 0)) * u;
      const float inner = kInner * u;

      // A soft shadow: the card's own shape, larger and lower, twice. The one
      // pointed at stands higher off the dial and casts more.
      for (int layer = 2; layer >= 1; --layer) {
        const float grow = (pointed ? 7.0f : 4.0f) * u * static_cast<float>(layer);
        FillSector(low, a0 - grow / (mid * u), a1 + grow / (mid * u), inner - grow, outer + grow,
                   pointed ? IM_COL32(0, 0, 0, 62) : IM_COL32(0, 0, 0, 40));
      }
      FillSector(d, a0, a1, inner, outer, pointed ? kPaper : kRowFill);
      if (i == view.in_hand) {
        // The weapon in hand: a red band along the inside edge.
        FillSector(d, a0, a1, inner, inner + 12 * u, kRed);
      }
      EdgeSector(d, a0, a1, inner, outer, pointed ? kRed : kRowEdge,
                 pointed ? std::max(2.0f, 3 * u) : edge);

      if (name_size > 0) {
        const std::string name = NameOf(view.places.ids[i]);
        const auto [first, second] = wheel::SplitName(name);
        const float radius = (mid + (pointed ? kStandOut * 0.5f : 0) + 4) * u;
        Lines(d, FontFor(name, false), name_size, At(d, centre, radius), kInk, first, second,
              std::max(0.6f, 0.9f * u));
      }
    }
  }
}

void DrawSeal(const Dial& d, const wheel::View& view, const Fonts& fonts) {
  const float u = d.u;
  const float r = kSeal * u;
  for (int i = 3; i >= 1; --i) {
    d.dl->AddCircleFilled(ImVec2(d.c.x, d.c.y + 8 * u), r + 7 * u * static_cast<float>(i),
                          d.Ink(IM_COL32(0, 0, 0, 34)), 96);
  }
  // Manila, lit from above like the folder.
  const int first_vertex = d.dl->VtxBuffer.Size;
  d.dl->AddCircleFilled(d.c, r, d.Ink(kFolderTop), 96);
  for (int i = first_vertex; i < d.dl->VtxBuffer.Size; ++i) {
    ImDrawVert& v = d.dl->VtxBuffer[i];
    const float t = std::clamp((v.pos.y - (d.c.y - r)) / (2 * r), 0.0f, 1.0f);
    const auto mix = [t](ImU32 a, ImU32 b, int shift) {
      const float from = static_cast<float>((a >> shift) & 0xFF);
      const float to = static_cast<float>((b >> shift) & 0xFF);
      return static_cast<ImU32>(std::lround(from + (to - from) * t)) << shift;
    };
    v.col = (v.col & IM_COL32_A_MASK) | mix(kFolderTop, kFolderBottom, IM_COL32_R_SHIFT) |
            mix(kFolderTop, kFolderBottom, IM_COL32_G_SHIFT) |
            mix(kFolderTop, kFolderBottom, IM_COL32_B_SHIFT);
  }
  d.dl->AddCircle(d.c, r, d.Ink(kFolderEdge), 96, std::max(1.5f, 2 * u));
  d.dl->AddCircle(d.c, r - 12 * u, d.Ink(kCrease), 96, std::max(1.0f, 1.2f * u));

  // The weapon pointed at; before anything is, the one in hand.
  const int shown = view.pointed >= 0 ? view.pointed : view.in_hand;
  if (shown < 0 || shown >= view.places.count) {
    return;
  }
  const std::string name = NameOf(view.places.ids[shown]);
  const auto [first, second] = wheel::SplitName(name);
  ImFont* font = FontFor(name, true);
  float size = kSealName * u;
  const float w = std::max(Width(font, size, first), Width(font, size, second));
  if (w > kSealRoom * u) {
    size *= kSealRoom * u / w;
  }
  const bool in_hand = shown == view.in_hand;
  Lines(d, font, size, ImVec2(d.c.x, d.c.y - (in_hand ? 14 * u : 0)), kInk, first, second,
        std::max(0.8f, 1.2f * u));

  if (in_hand && fonts.small_print != nullptr) {
    constexpr std::string_view kTag = "IN HAND";
    const float tag = 24 * u;
    const float tag_w = Width(fonts.small_print, tag, kTag);
    const float y = d.c.y + size * (second.empty() ? 0.62f : 1.16f) + 2 * u;
    d.dl->AddText(fonts.small_print, tag, ImVec2(std::round(d.c.x - tag_w * 0.5f), std::round(y)),
                  d.Ink(kStamp), kTag.data(), kTag.data() + kTag.size());
  }
}

// A small red pointer between the seal and the place pointed at.
void DrawPointer(const Dial& d, const wheel::View& view) {
  if (view.pointed < 0 || view.pointed >= view.places.count) {
    return;
  }
  const float u = d.u;
  const float angle = kTurn / static_cast<float>(view.places.count) * static_cast<float>(view.pointed);
  const float spread = 15 / kSeal;
  const ImVec2 tip = At(d, angle, (kInner - 6) * u);
  const ImVec2 left = At(d, angle - spread, (kSeal + 6) * u);
  const ImVec2 right = At(d, angle + spread, (kSeal + 6) * u);
  d.dl->AddTriangleFilled(tip, right, left, d.Ink(kRed));
}

}  // namespace

WheelDialog::WheelDialog(rex::ui::ImGuiDrawer* drawer) : rex::ui::ImGuiDialog(drawer) {}

void WheelDialog::OnDraw(ImGuiIO& io) {
  const wheel::View view = wheel::GetView();
  const uint32_t now = wheel::NowMs();
  if (!view.open || view.places.count < 2 || now - view.seen_ms > kUnseenMs) {
    return;
  }
  const Metrics metrics = ComputeMetrics(io.DisplaySize.x, io.DisplaySize.y);
  Dial d;
  d.dl = ImGui::GetForegroundDrawList();
  d.c = ImVec2(std::round(io.DisplaySize.x * 0.5f), std::round(io.DisplaySize.y * 0.5f));
  d.u = metrics.u;
  d.fade = std::clamp(static_cast<float>(now - view.opened_ms) / static_cast<float>(kFadeMs),
                      0.0f, 1.0f);

  d.dl->AddRectFilled(ImVec2(0, 0), io.DisplaySize, d.Ink(kVeil));
  DrawRing(d, view);
  DrawSeal(d, view, GetFonts());
  DrawPointer(d, view);
}

}  // namespace ge
