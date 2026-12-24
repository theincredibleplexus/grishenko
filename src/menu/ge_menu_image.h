// Pictures for the menu: read one from a PNG file's bytes, shrink it, and turn
// it into a mask that can be printed in any ink colour.
//
// Nothing here includes the engine. Unit-tested in tests/menu_image_test.cpp.

#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace ge::menu {

struct Image {
  int w = 0;
  int h = 0;
  std::vector<uint8_t> rgba;  // w * h * 4 bytes, rows from the top, colour not multiplied by opacity
  bool empty() const { return w <= 0 || h <= 0 || rgba.empty(); }
};

// The longest side a picture may have. A logo is nowhere near it; a damaged
// or hostile file that claims more is refused before anything is allocated.
inline constexpr int kMaxImageSide = 8192;

// Reads a PNG. Empty on any failure.
Image DecodeImage(const uint8_t* data, size_t size);

// Shrinks to target_w pixels wide by averaging, keeping the shape. Never
// enlarges: a picture already that narrow comes back as it is.
Image BoxDownscale(const Image& src, int target_w);

// White everywhere, with the source's opacity as coverage: draw it tinted and
// the picture appears printed in that colour.
Image MakeInkMask(const Image& src);

}  // namespace ge::menu
