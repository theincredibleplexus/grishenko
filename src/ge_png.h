// ge - ReXGlue Recompiled Project
//
// Writing a picture of the game as a PNG, for the menu's screenshot row.
//
// Written here, small and tested against the game's own PNG reader
// (tests/png_test.cpp), because the engine carries no PNG writer and no
// compression library to build one on. It compresses like a quick setting of
// any deflate: matches found through a short hash chain, the format's fixed
// code table. A 1280 x 720 frame of the game comes out near a megabyte.

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace ge::png {

// The largest side written. No screen the game draws to is near it; a size
// beyond it is a mistake somewhere, not a picture.
inline constexpr uint32_t kMaxSide = 16384;

// The picture as the engine hands it over: four bytes a pixel (red, green,
// blue, and one that is ignored), rows `stride` bytes apart, top row first.
// Returns the whole file, or nothing if there is no picture to write.
// `force_filter` is for tests: 0 to 4 uses that PNG row filter throughout,
// -1 picks the one that suits each row.
std::vector<uint8_t> Encode(const uint8_t* rgbx, uint32_t width, uint32_t height, size_t stride,
                            int force_filter = -1);

// "GoldenEye-20261225-130509.png": sorts by when it was taken.
std::string ScreenshotName(int year, int month, int day, int hour, int minute, int second);

}  // namespace ge::png
