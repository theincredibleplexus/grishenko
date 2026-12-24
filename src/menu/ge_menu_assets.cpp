// The menu's fonts and logo. See ge_menu_assets.h.

#include "ge_menu_assets.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

#include <rex/logging/macros.h>

#include "ge_menu_image.h"
#include "ge_menu_model.h"

// Made when the game is built (cmake/ge_embed.cmake). The display font and
// the logo are the owner's artwork and may not be there: their size is then 0.
#include "ge_embed_display_font.h"
#include "ge_embed_logo.h"
#include "ge_embed_type_bold.h"
#include "ge_embed_type_regular.h"

namespace ge::menu {
namespace {

Fonts g_fonts;

// Basic Latin. Notes and hints are written with nothing outside it.
const ImWchar kGlyphs[] = {0x0020, 0x007E, 0};

ImFont* AddFont(ImFontAtlas* atlas, const unsigned char* data, size_t size, float pixels) {
  ImFontConfig config;
  config.FontDataOwnedByAtlas = false;  // the bytes are part of the program
  config.PixelSnapH = true;
  // Small text gains from being sampled twice as finely across; large text
  // does not, and would only make the atlas bigger.
  config.OversampleH = pixels < 40.0f ? 2 : 1;
  config.OversampleV = 1;
  return atlas->AddFontFromMemoryTTF(const_cast<unsigned char*>(data), static_cast<int>(size),
                                     pixels, &config, kGlyphs);
}

}  // namespace

void ConfigureFonts(ImFontAtlas* atlas, float u) {
  if (atlas == nullptr) {
    return;
  }
  if (!std::isfinite(u) || u <= 0) {
    u = 1;
  }
  u = std::clamp(u, 0.5f, 2.5f);
  const auto px = [u](float units) { return std::round(units * u); };

  g_fonts = {};
  g_fonts.baked_u = u;
  g_fonts.type_bold = AddFont(atlas, kGeEmbed_type_bold, kGeEmbed_type_bold_size, px(36));
  g_fonts.type_bold_large = AddFont(atlas, kGeEmbed_type_bold, kGeEmbed_type_bold_size, px(64));
  g_fonts.body = AddFont(atlas, kGeEmbed_type_regular, kGeEmbed_type_regular_size, px(32));
  g_fonts.small_print = AddFont(atlas, kGeEmbed_type_regular, kGeEmbed_type_regular_size, px(26));
  if (kGeEmbed_display_font_size > 0) {
    g_fonts.title = AddFont(atlas, kGeEmbed_display_font, kGeEmbed_display_font_size, px(64));
    g_fonts.label = AddFont(atlas, kGeEmbed_display_font, kGeEmbed_display_font_size, px(36));
    g_fonts.display_font = g_fonts.title != nullptr && g_fonts.label != nullptr;
  }
  if (!g_fonts.display_font) {
    g_fonts.title = g_fonts.type_bold_large;
    g_fonts.label = g_fonts.type_bold;
  }
  REXKRNL_INFO("GEMENU fonts: made for u={:.3f}, display_font={}", u,
               g_fonts.display_font ? "yes" : "no (typewriter font in its place)");
}

const Fonts& GetFonts() {
  return g_fonts;
}

ImFont* FontFor(std::string_view text, bool large) {
  if (g_fonts.display_font && DisplayFontCovers(text)) {
    return large ? g_fonts.title : g_fonts.label;
  }
  return large ? g_fonts.type_bold_large : g_fonts.type_bold;
}

void Logo::Ensure(rex::ui::ImmediateDrawer* drawer, float u) {
  if (tried_ || drawer == nullptr) {
    return;
  }
  tried_ = true;
  if (kGeEmbed_logo_size == 0) {
    REXKRNL_INFO("GEMENU logo: unavailable (none was built in)");
    return;
  }
  const Image full = DecodeImage(kGeEmbed_logo, kGeEmbed_logo_size);
  if (full.empty()) {
    REXKRNL_WARN("GEMENU logo: unavailable (the picture built in could not be read)");
    return;
  }
  if (!std::isfinite(u)) {
    u = 1;
  }
  // As wide as it is drawn (the logo's place in the menu is 380 units wide),
  // so it is put on the screen pixel for pixel.
  const int width = static_cast<int>(std::lround(380.0f * std::clamp(u, 0.5f, 2.5f)));
  const Image mask = BoxDownscale(full, width);
  if (mask.empty()) {
    REXKRNL_WARN("GEMENU logo: unavailable (could not be resized)");
    return;
  }
  texture_ = drawer->CreateTexture(static_cast<uint32_t>(mask.w), static_cast<uint32_t>(mask.h),
                                   rex::ui::ImmediateTextureFilter::kLinear, false,
                                   mask.rgba.data());
  if (texture_ == nullptr) {
    REXKRNL_WARN("GEMENU logo: unavailable (the graphics layer refused the picture)");
    return;
  }
  aspect_ = static_cast<float>(mask.w) / static_cast<float>(mask.h);
  REXKRNL_INFO("GEMENU logo: {}x{} from {}x{}", mask.w, mask.h, full.w, full.h);
}

void Logo::Release() {
  texture_.reset();
  tried_ = false;
}

Logo& GetLogo() {
  static Logo logo;
  return logo;
}

}  // namespace ge::menu
