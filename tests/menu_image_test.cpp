// Reading a picture, shrinking it and turning it into ink.

#include <cstdint>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "menu/ge_menu_image.h"

using namespace ge::menu;

namespace {

// A 1 by 1 picture of one opaque red pixel, as a PNG file.
constexpr uint8_t kRedPixelPng[] = {
    0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A, 0x00, 0x00, 0x00, 0x0D, 0x49, 0x48, 0x44, 0x52,
    0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01, 0x08, 0x06, 0x00, 0x00, 0x00, 0x1F, 0x15, 0xC4,
    0x89, 0x00, 0x00, 0x00, 0x0D, 0x49, 0x44, 0x41, 0x54, 0x78, 0xDA, 0x63, 0xF8, 0xCF, 0xC0, 0xF0,
    0x1F, 0x00, 0x05, 0x00, 0x01, 0xFF, 0x56, 0xC7, 0x2F, 0x0D, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45,
    0x4E, 0x44, 0xAE, 0x42, 0x60, 0x82,
};

Image Solid(int w, int h, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
  Image image;
  image.w = w;
  image.h = h;
  image.rgba.resize(static_cast<size_t>(w) * static_cast<size_t>(h) * 4);
  for (size_t i = 0; i < image.rgba.size(); i += 4) {
    image.rgba[i] = r;
    image.rgba[i + 1] = g;
    image.rgba[i + 2] = b;
    image.rgba[i + 3] = a;
  }
  return image;
}

void Put(Image& image, int x, int y, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
  const size_t i = (static_cast<size_t>(y) * static_cast<size_t>(image.w) + static_cast<size_t>(x)) * 4;
  image.rgba[i] = r;
  image.rgba[i + 1] = g;
  image.rgba[i + 2] = b;
  image.rgba[i + 3] = a;
}

std::vector<int> Pixel(const Image& image, int x, int y) {
  const size_t i = (static_cast<size_t>(y) * static_cast<size_t>(image.w) + static_cast<size_t>(x)) * 4;
  return {image.rgba[i], image.rgba[i + 1], image.rgba[i + 2], image.rgba[i + 3]};
}

bool HalfWay(int v) { return v == 127 || v == 128; }

}  // namespace

TEST_CASE("image: shrinking averages the pixels it merges", "[image]") {
  Image src = Solid(4, 2, 0, 0, 0, 255);
  for (int y = 0; y < 2; ++y) {
    Put(src, 2, y, 255, 255, 255, 255);
    Put(src, 3, y, 255, 255, 255, 255);
  }
  const Image half = BoxDownscale(src, 2);
  REQUIRE(half.w == 2);
  REQUIRE(half.h == 1);
  CHECK(Pixel(half, 0, 0) == std::vector<int>{0, 0, 0, 255});
  CHECK(Pixel(half, 1, 0) == std::vector<int>{255, 255, 255, 255});

  Image mixed = Solid(2, 2, 255, 0, 0, 255);
  Put(mixed, 1, 0, 0, 0, 255, 255);
  Put(mixed, 0, 1, 0, 0, 255, 255);
  const Image one = BoxDownscale(mixed, 1);
  REQUIRE(one.w == 1);
  REQUIRE(one.h == 1);
  const std::vector<int> p = Pixel(one, 0, 0);
  CHECK(HalfWay(p[0]));
  CHECK(p[1] == 0);
  CHECK(HalfWay(p[2]));
  CHECK(p[3] == 255);

  // A see-through pixel lends no colour to the ones it is merged with: red
  // beside nothing is fainter red, not red mixed with whatever the nothing was.
  Image edge = Solid(2, 1, 255, 0, 0, 255);
  Put(edge, 1, 0, 0, 255, 0, 0);
  const Image faint = BoxDownscale(edge, 1);
  const std::vector<int> q = Pixel(faint, 0, 0);
  CHECK(q[0] == 255);
  CHECK(q[1] == 0);
  CHECK(q[2] == 0);
  CHECK(HalfWay(q[3]));
}

TEST_CASE("image: shrinking keeps the shape and never enlarges", "[image]") {
  const Image logo = Solid(3253, 986, 10, 20, 30, 255);
  const Image small = BoxDownscale(logo, 400);
  CHECK(small.w == 400);
  CHECK(small.h == 121);
  CHECK(small.rgba.size() == 400u * 121u * 4u);
  CHECK(Pixel(small, 399, 120) == std::vector<int>{10, 20, 30, 255});
  CHECK(Pixel(small, 0, 0) == std::vector<int>{10, 20, 30, 255});

  const Image same = BoxDownscale(logo, 5000);
  CHECK(same.w == 3253);
  CHECK(same.h == 986);

  // Not a whole number of source pixels per pixel.
  const Image odd = BoxDownscale(Solid(7, 5, 200, 100, 50, 255), 3);
  CHECK(odd.w == 3);
  CHECK(odd.h == 2);
  CHECK(Pixel(odd, 2, 1) == std::vector<int>{200, 100, 50, 255});

  CHECK(BoxDownscale(Image{}, 10).empty());
  CHECK(BoxDownscale(logo, 0).empty());
  const Image thin = BoxDownscale(Solid(1000, 1, 1, 2, 3, 255), 10);  // never shrinks to no height
  CHECK(thin.w == 10);
  CHECK(thin.h == 1);
}

TEST_CASE("image: the ink mask keeps coverage and drops colour", "[image]") {
  Image src = Solid(2, 1, 10, 20, 30, 200);
  Put(src, 1, 0, 9, 9, 9, 0);
  const Image mask = MakeInkMask(src);
  REQUIRE(mask.w == 2);
  REQUIRE(mask.h == 1);
  CHECK(Pixel(mask, 0, 0) == std::vector<int>{255, 255, 255, 200});
  CHECK(Pixel(mask, 1, 0) == std::vector<int>{255, 255, 255, 0});
  CHECK(MakeInkMask(Image{}).empty());
}

TEST_CASE("image: a picture that cannot be read gives nothing, not a crash", "[image]") {
  CHECK(DecodeImage(nullptr, 0).empty());
  CHECK(DecodeImage(nullptr, 100).empty());
  CHECK(DecodeImage(kRedPixelPng, 0).empty());

  const std::vector<uint8_t> junk(64, 0xAB);
  CHECK(DecodeImage(junk.data(), junk.size()).empty());

  CHECK(DecodeImage(kRedPixelPng, 40).empty());  // cut short

  const Image red = DecodeImage(kRedPixelPng, sizeof(kRedPixelPng));
  REQUIRE(red.w == 1);
  REQUIRE(red.h == 1);
  CHECK(Pixel(red, 0, 0) == std::vector<int>{255, 0, 0, 255});

  // A header that claims a picture far too big to be a logo is refused before
  // anything is allocated for it.
  std::vector<uint8_t> huge(kRedPixelPng, kRedPixelPng + sizeof(kRedPixelPng));
  huge[16] = 0x00; huge[17] = 0x01; huge[18] = 0x00; huge[19] = 0x00;  // width 65536
  CHECK(DecodeImage(huge.data(), huge.size()).empty());
}
