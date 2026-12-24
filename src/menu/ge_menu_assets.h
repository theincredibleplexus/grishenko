// The menu's fonts and logo.
//
// Their bytes are compiled into the game (see the end of CMakeLists.txt). The
// typewriter font is always there. The display font and the logo are the
// builder's own files and may be absent: the typewriter font then stands in
// for the display font and available() is false for the logo.

#pragma once

#include <memory>
#include <string_view>

#include <imgui.h>

#include <rex/ui/immediate_drawer.h>

namespace ge::menu {

struct Fonts {
  ImFont* title = nullptr;            // display font, 64u
  ImFont* label = nullptr;            // display font, 36u
  ImFont* type_bold = nullptr;        // typewriter bold, 36u
  ImFont* type_bold_large = nullptr;  // typewriter bold, 64u
  ImFont* body = nullptr;             // typewriter, 32u
  ImFont* small_print = nullptr;      // typewriter, 26u
  bool display_font = false;          // false: title and label are the typewriter bold
  float baked_u = 1;                  // the unit the sizes above were made for
};

// Adds the fonts to the atlas at sizes for a screen whose unit is u, measured
// in real pixels. Call once, from the app's OnConfigureFonts. The engine's own
// small font stays first in the atlas, so other overlays are unchanged.
void ConfigureFonts(ImFontAtlas* atlas, float u);
const Fonts& GetFonts();

// The font to draw a name or a value in: the display font if there is one and
// it has every character of the text, otherwise the typewriter bold.
ImFont* FontFor(std::string_view text, bool large);

// The logo, in its own colours, to be printed straight onto the folder.
class Logo {
 public:
  // Reads, shrinks and uploads the logo the first time it is called with a
  // drawer. u is the screen's unit in real pixels.
  void Ensure(rex::ui::ImmediateDrawer* drawer, float u);
  bool available() const { return texture_ != nullptr; }
  ImTextureID id() const { return reinterpret_cast<ImTextureID>(texture_.get()); }
  float aspect() const { return aspect_; }  // width over height
  // Must be called before the drawer that made the texture goes away.
  void Release();

 private:
  std::unique_ptr<rex::ui::ImmediateTexture> texture_;
  float aspect_ = 1;
  bool tried_ = false;
};
Logo& GetLogo();

}  // namespace ge::menu
