// Reading a PNG. The only file that includes the reader (thirdparty/stb), kept
// to itself so its warnings and its size stay out of everything else.

#include "ge_menu_image.h"

#include <climits>

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#pragma clang diagnostic ignored "-Wcast-qual"
#pragma clang diagnostic ignored "-Wsign-conversion"
#pragma clang diagnostic ignored "-Wimplicit-fallthrough"
#endif
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC  // the engine carries readers of its own; keep this one private
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#include "stb/stb_image.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

namespace ge::menu {

Image DecodeImage(const uint8_t* data, size_t size) {
  if (data == nullptr || size == 0 || size > static_cast<size_t>(INT_MAX)) {
    return {};
  }
  const int length = static_cast<int>(size);
  int w = 0;
  int h = 0;
  int channels = 0;
  if (stbi_info_from_memory(data, length, &w, &h, &channels) == 0 || w <= 0 || h <= 0 ||
      w > kMaxImageSide || h > kMaxImageSide) {
    return {};
  }
  stbi_uc* pixels = stbi_load_from_memory(data, length, &w, &h, &channels, 4);
  if (pixels == nullptr) {
    return {};
  }
  Image image;
  image.w = w;
  image.h = h;
  image.rgba.assign(pixels, pixels + static_cast<size_t>(w) * static_cast<size_t>(h) * 4);
  stbi_image_free(pixels);
  return image;
}

}  // namespace ge::menu
