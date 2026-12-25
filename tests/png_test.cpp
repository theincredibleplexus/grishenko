// Writing a screenshot as a PNG: whatever is written has to read back as the
// same picture, through a reader that was not written with it (the game's own
// PNG reader, which is stb_image).

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "ge_png.h"
#include "menu/ge_menu_image.h"

namespace {

// A picture as the engine hands one over: four bytes a pixel (red, green,
// blue, and one that means nothing), rows `stride` bytes apart.
struct Picture {
  uint32_t w = 0;
  uint32_t h = 0;
  size_t stride = 0;
  std::vector<uint8_t> data;
  uint8_t* at(uint32_t x, uint32_t y) { return data.data() + y * stride + x * 4; }
};

Picture Blank(uint32_t w, uint32_t h, size_t extra = 0) {
  Picture p;
  p.w = w;
  p.h = h;
  p.stride = static_cast<size_t>(w) * 4 + extra;
  p.data.assign(p.stride * h, 0xEE);  // padding and the fourth byte hold rubbish
  return p;
}

template <typename Colour>
Picture Paint(uint32_t w, uint32_t h, size_t extra, Colour colour) {
  Picture p = Blank(w, h, extra);
  for (uint32_t y = 0; y < h; ++y) {
    for (uint32_t x = 0; x < w; ++x) {
      uint8_t* px = p.at(x, y);
      colour(x, y, px);
      px[3] = static_cast<uint8_t>(x * 7 + y * 13);  // must not reach the file
    }
  }
  return p;
}

Picture Flat(uint32_t w, uint32_t h) {
  return Paint(w, h, 0, [](uint32_t, uint32_t, uint8_t* px) {
    px[0] = 40;
    px[1] = 90;
    px[2] = 200;
  });
}

Picture Gradient(uint32_t w, uint32_t h) {
  return Paint(w, h, 12, [w, h](uint32_t x, uint32_t y, uint8_t* px) {
    px[0] = static_cast<uint8_t>(x * 255 / (w - 1));
    px[1] = static_cast<uint8_t>(y * 255 / (h - 1));
    px[2] = static_cast<uint8_t>((x + y) * 255 / (w + h - 2));
  });
}

Picture Noise(uint32_t w, uint32_t h) {
  uint32_t seed = 12345;
  return Paint(w, h, 4, [&seed](uint32_t, uint32_t, uint8_t* px) {
    for (int c = 0; c < 3; ++c) {
      seed = seed * 1664525u + 1013904223u;
      px[c] = static_cast<uint8_t>(seed >> 24);
    }
  });
}

// Runs of the same few pixels at every distance up to well past the 32 K the
// format can look back, so long matches, far matches and too-far ones all occur.
Picture Stripes(uint32_t w, uint32_t h) {
  return Paint(w, h, 0, [](uint32_t x, uint32_t y, uint8_t* px) {
    const uint32_t band = (x / 37 + y / 5) % 9;
    px[0] = static_cast<uint8_t>(band * 28);
    px[1] = static_cast<uint8_t>(255 - band * 20);
    px[2] = static_cast<uint8_t>((y % 3) * 100);
  });
}

void CheckReadsBack(Picture& p, int filter, const char* what) {
  INFO(what << " " << p.w << "x" << p.h << " filter " << filter);
  const std::vector<uint8_t> file = ge::png::Encode(p.data.data(), p.w, p.h, p.stride, filter);
  REQUIRE(file.size() > 8 + 25 + 12 + 12);
  const ge::menu::Image back = ge::menu::DecodeImage(file.data(), file.size());
  REQUIRE_FALSE(back.empty());
  REQUIRE(back.w == static_cast<int>(p.w));
  REQUIRE(back.h == static_cast<int>(p.h));
  size_t wrong = 0;
  for (uint32_t y = 0; y < p.h; ++y) {
    for (uint32_t x = 0; x < p.w; ++x) {
      const uint8_t* want = p.at(x, y);
      const uint8_t* got = back.rgba.data() + (static_cast<size_t>(y) * p.w + x) * 4;
      if (got[0] != want[0] || got[1] != want[1] || got[2] != want[2] || got[3] != 255) {
        ++wrong;
      }
    }
  }
  CHECK(wrong == 0);
}

}  // namespace

TEST_CASE("png: what is written reads back as the same picture", "[png]") {
  // -1 lets the writer choose a filter for each row; 0 to 4 force one, so each
  // is exercised whatever the choice would have been.
  for (int filter = -1; filter <= 4; ++filter) {
    Picture one = Paint(1, 1, 0, [](uint32_t, uint32_t, uint8_t* px) {
      px[0] = 1;
      px[1] = 2;
      px[2] = 3;
    });
    CheckReadsBack(one, filter, "one pixel");
    Picture narrow = Noise(1, 40);
    CheckReadsBack(narrow, filter, "one column");
    Picture wide = Noise(40, 1);
    CheckReadsBack(wide, filter, "one row");
    Picture flat = Flat(300, 200);
    CheckReadsBack(flat, filter, "flat");
    Picture gradient = Gradient(64, 48);
    CheckReadsBack(gradient, filter, "gradient");
    Picture noise = Noise(97, 53);
    CheckReadsBack(noise, filter, "noise");
    Picture stripes = Stripes(640, 90);
    CheckReadsBack(stripes, filter, "stripes");
  }
}

TEST_CASE("png: a frame the size of the game's reads back", "[png]") {
  Picture frame = Paint(1280, 720, 0, [](uint32_t x, uint32_t y, uint8_t* px) {
    // Sky, a horizon, textured ground: smooth areas, hard edges and detail.
    const bool ground = y > 400;
    const uint32_t grain = (x * 2654435761u ^ y * 40503u) >> 27;
    px[0] = static_cast<uint8_t>(ground ? 60 + grain : 90 + y / 8);
    px[1] = static_cast<uint8_t>(ground ? 70 + grain * 2 : 120 + y / 6);
    px[2] = static_cast<uint8_t>(ground ? 50 + grain : 200);
  });
  CheckReadsBack(frame, -1, "frame");
}

TEST_CASE("png: flat and smooth pictures take far less room than their pixels", "[png]") {
  Picture flat = Flat(300, 200);
  const size_t flat_size = ge::png::Encode(flat.data.data(), flat.w, flat.h, flat.stride).size();
  CHECK(flat_size * 50 < static_cast<size_t>(300) * 200 * 3);
  Picture gradient = Gradient(640, 360);
  const size_t gradient_size =
      ge::png::Encode(gradient.data.data(), gradient.w, gradient.h, gradient.stride).size();
  CHECK(gradient_size * 4 < static_cast<size_t>(640) * 360 * 3);
}

TEST_CASE("png: noise is not made much larger", "[png]") {
  Picture noise = Noise(200, 100);
  const size_t size = ge::png::Encode(noise.data.data(), noise.w, noise.h, noise.stride).size();
  CHECK(size < static_cast<size_t>(200) * 100 * 3 * 115 / 100);
}

TEST_CASE("png: the file is framed as a PNG", "[png]") {
  Picture p = Gradient(8, 8);
  const std::vector<uint8_t> file = ge::png::Encode(p.data.data(), p.w, p.h, p.stride);
  REQUIRE(file.size() > 45);
  const uint8_t signature[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
  CHECK(std::memcmp(file.data(), signature, 8) == 0);
  CHECK(std::memcmp(file.data() + 12, "IHDR", 4) == 0);
  CHECK(file[24] == 8);  // bits a channel
  CHECK(file[25] == 2);  // red, green, blue: no opacity
  const uint8_t end[12] = {0, 0, 0, 0, 'I', 'E', 'N', 'D', 0xAE, 0x42, 0x60, 0x82};
  CHECK(std::memcmp(file.data() + file.size() - 12, end, 12) == 0);
}

TEST_CASE("png: nothing to write gives no file", "[png]") {
  Picture p = Gradient(8, 8);
  CHECK(ge::png::Encode(nullptr, 8, 8, 32).empty());
  CHECK(ge::png::Encode(p.data.data(), 0, 8, 32).empty());
  CHECK(ge::png::Encode(p.data.data(), 8, 0, 32).empty());
  CHECK(ge::png::Encode(p.data.data(), 8, 8, 31).empty());   // rows that overlap
  CHECK(ge::png::Encode(p.data.data(), 20000, 8, 80000).empty());  // wider than any screen
}

TEST_CASE("png: a screenshot is named by when it was taken", "[png]") {
  CHECK(ge::png::ScreenshotName(2026, 12, 25, 13, 5, 9) == "GoldenEye-20261225-130509.png");
  CHECK(ge::png::ScreenshotName(2027, 1, 2, 0, 0, 0) == "GoldenEye-20270102-000000.png");
}
