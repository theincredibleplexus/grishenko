// ge - ReXGlue Recompiled Project
//
// A line put up over the game for a few seconds. See ge_notice.h.

#include "ge_notice.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <mutex>
#include <utility>

#include <imgui.h>

#include <rex/logging.h>

#include "ge_notice_rules.h"
#include "menu/ge_menu_assets.h"
#include "menu/ge_menu_metrics.h"
#include "menu/ge_menu_palette.h"

namespace ge::notice {
namespace {

std::mutex g_lock;
std::string g_heading;    // under g_lock
std::string g_line;       // under g_lock
uint32_t g_since_ms = 0;  // under g_lock
bool g_any = false;       // under g_lock
std::function<void()> g_changed;  // under g_lock; called outside it
std::atomic<bool> g_menu_open{false};

void TellChanged() {
  std::function<void()> changed;
  {
    std::lock_guard<std::mutex> lock(g_lock);
    changed = g_changed;
  }
  if (changed) {
    changed();
  }
}

uint32_t NowMs() {
  static const auto start = std::chrono::steady_clock::now();
  return static_cast<uint32_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                   std::chrono::steady_clock::now() - start)
                                   .count());
}

// The notice and how strongly to draw it; strength 0 when there is none.
float Current(std::string* heading, std::string* line) {
  std::lock_guard<std::mutex> lock(g_lock);
  if (!g_any) {
    return 0.0f;
  }
  const uint32_t now = NowMs();
  if (now - g_since_ms >= kShowMs) {
    g_any = false;
    return 0.0f;
  }
  if (heading != nullptr && line != nullptr) {
    *heading = g_heading;
    *line = g_line;
  }
  // Never quite nothing while it is up, so the first frame does not take it
  // for gone.
  return std::max(Strength(now, g_since_ms), 0.02f);
}

}  // namespace

void Show(std::string heading, std::string line) {
  REXKRNL_INFO("GENOTICE {}: {}", heading, line);
  {
    std::lock_guard<std::mutex> lock(g_lock);
    g_heading = std::move(heading);
    g_line = std::move(line);
    g_since_ms = NowMs();
    g_any = true;
  }
  TellChanged();
}

bool Showing() { return Current(nullptr, nullptr) > 0.0f; }

void SetMenuOpen(bool open) { g_menu_open.store(open, std::memory_order_relaxed); }

static bool MenuOpen() { return g_menu_open.load(std::memory_order_relaxed); }

void SetChangeHandler(std::function<void()> changed) {
  std::lock_guard<std::mutex> lock(g_lock);
  g_changed = std::move(changed);
}

}  // namespace ge::notice

namespace ge {
namespace {

using namespace ge::menu;

// Sizes, in the menu's unit (a 1920 by 1080 box fits the screen).
constexpr float kTop = 54;        // from the top of the screen to the slip
constexpr float kRoom = 1320;     // the widest the text may run before it wraps
constexpr float kPadX = 44;
constexpr float kPadY = 24;
constexpr float kHeadingSize = 42;
constexpr float kLineSize = 36;  // the size of a row's name in the menu
constexpr float kBetween = 10;    // from the heading to the line under it
constexpr float kWeight = 0.45f;  // the display font's hairlines, thickened as the menu does
constexpr float kMenuSize = 32;   // over the menu: heading and line side by side, one size

ImU32 Faded(ImU32 colour, float strength) {
  const float alpha = static_cast<float>((colour >> IM_COL32_A_SHIFT) & 0xFF) * strength;
  return (colour & ~IM_COL32_A_MASK) |
         (static_cast<ImU32>(std::lround(alpha)) << IM_COL32_A_SHIFT);
}

}  // namespace

NoticeDialog::NoticeDialog(rex::ui::ImGuiDrawer* drawer) : rex::ui::ImGuiDialog(drawer) {}

void NoticeDialog::OnDraw(ImGuiIO& io) {
  std::string heading;
  std::string line;
  const float strength = notice::Current(&heading, &line);
  if (strength <= 0.0f || (heading.empty() && line.empty())) {
    // Gone: the app takes this drawing down, between frames.
    if (!told_gone_) {
      told_gone_ = true;
      notice::TellChanged();
    }
    return;
  }
  told_gone_ = false;

  const Metrics metrics = ComputeMetrics(io.DisplaySize.x, io.DisplaySize.y);
  const float u = metrics.u;
  ImFont* heading_font = FontFor(heading, false);
  ImFont* line_font = FontFor(line, false);
  if (heading_font == nullptr || line_font == nullptr) {
    return;
  }
  ImDrawList* dl = ImGui::GetForegroundDrawList();
  const float round = 6 * u;
  const auto slip = [&](ImVec2 a, ImVec2 b) {
    dl->AddRectFilled(ImVec2(a.x + 5 * u, a.y + 7 * u), ImVec2(b.x + 5 * u, b.y + 7 * u),
                      Faded(kLift, strength), round);
    dl->AddRectFilled(a, b, Faded(kPaper, strength), round);
    dl->AddRect(a, b, Faded(kPlateEdge, strength), round, 0, std::max(1.5f, 2 * u));
  };
  // The display font's hairlines are thickened as the menu does: drawn twice.
  const auto draw = [&](ImFont* font, float size, ImVec2 at, ImU32 colour, const std::string& text,
                        float wrap) {
    if (text.empty()) {
      return;
    }
    const char* begin = text.data();
    const char* end = begin + text.size();
    const ImVec2 pos(std::round(at.x), std::round(at.y));
    dl->AddText(font, size, pos, colour, begin, end, wrap);
    dl->AddText(font, size, ImVec2(pos.x + kWeight * u, pos.y), colour, begin, end, wrap);
  };
  const auto measure = [](ImFont* font, float size, const std::string& text, float wrap) {
    if (text.empty()) {
      return ImVec2(0, 0);
    }
    return font->CalcTextSizeA(size, FLT_MAX, wrap, text.data(), text.data() + text.size());
  };

  if (notice::MenuOpen()) {
    // Over the menu: one line in the strip under the rows, where the menu's
    // own short messages go, so no row, title or button hint is covered.
    const Rect& strip = metrics.note;
    const float gap = heading.empty() || line.empty() ? 0.0f : 34 * u;
    const float pad = 36 * u;
    float size = kMenuSize * u;
    float heading_w = measure(heading_font, size, heading, 0.0f).x;
    float line_w = measure(line_font, size, line, 0.0f).x;
    const float room = strip.w() - pad * 2;
    if (heading_w + gap + line_w > room && room > 0) {
      size *= room / (heading_w + gap + line_w);  // a long one is set smaller, never cut
      heading_w = measure(heading_font, size, heading, 0.0f).x;
      line_w = measure(line_font, size, line, 0.0f).x;
    }
    const float text_h = measure(heading_font, size, heading.empty() ? line : heading, 0.0f).y;
    const float w = std::ceil(heading_w + gap + line_w + pad * 2);
    const float h = std::min(strip.h(), std::ceil(text_h + 36 * u));
    const float x0 = std::round((strip.x0 + strip.x1 - w) * 0.5f);
    const float y0 = std::round((strip.y0 + strip.y1 - h) * 0.5f);
    slip(ImVec2(x0, y0), ImVec2(x0 + w, y0 + h));
    const float text_y = y0 + (h - text_h) * 0.5f;
    draw(heading_font, size, ImVec2(x0 + pad, text_y), Faded(kInk, strength), heading, 0.0f);
    draw(line_font, size, ImVec2(x0 + pad + heading_w + gap, text_y), Faded(kInkSoft, strength),
         line, 0.0f);
    return;
  }

  // Over the game: top and centre, a heading with the line under it, sliding
  // down a little as it comes and back up as it goes.
  const float room = std::min(kRoom * u, io.DisplaySize.x - (kPadX * 2 + 40) * u);
  const ImVec2 heading_box = measure(heading_font, kHeadingSize * u, heading, room);
  const ImVec2 line_box = measure(line_font, kLineSize * u, line, room);
  const float between = heading.empty() || line.empty() ? 0.0f : kBetween * u;
  const float w = std::ceil(std::max(heading_box.x, line_box.x) + kPadX * 2 * u);
  const float h = std::ceil(heading_box.y + between + line_box.y + kPadY * 2 * u);
  const float x0 = std::round((io.DisplaySize.x - w) * 0.5f);
  const float y0 = std::round((kTop - 14 * (1.0f - strength)) * u);
  slip(ImVec2(x0, y0), ImVec2(x0 + w, y0 + h));
  const float text_x = x0 + kPadX * u;
  const float top = y0 + kPadY * u;
  draw(heading_font, kHeadingSize * u, ImVec2(text_x, top), Faded(kInk, strength), heading, room);
  draw(line_font, kLineSize * u, ImVec2(text_x, top + heading_box.y + between),
       Faded(kInk, strength), line, room);
}

}  // namespace ge
