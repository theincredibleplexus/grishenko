// ge - ReXGlue Recompiled Project
//
// Writing a picture as a PNG. See ge_png.h.

#include "ge_png.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>

namespace ge::png {
namespace {

constexpr int kChannels = 3;  // red, green, blue

// ---- checksums ------------------------------------------------------------

const std::array<uint32_t, 256>& CrcTable() {
  static const std::array<uint32_t, 256> table = [] {
    std::array<uint32_t, 256> t{};
    for (uint32_t n = 0; n < 256; ++n) {
      uint32_t c = n;
      for (int k = 0; k < 8; ++k) {
        c = (c & 1u) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
      }
      t[n] = c;
    }
    return t;
  }();
  return table;
}

uint32_t Crc(uint32_t crc, const uint8_t* data, size_t size) {
  const auto& table = CrcTable();
  crc = ~crc;
  for (size_t i = 0; i < size; ++i) {
    crc = table[(crc ^ data[i]) & 0xFFu] ^ (crc >> 8);
  }
  return ~crc;
}

uint32_t Adler(const std::vector<uint8_t>& data) {
  uint32_t a = 1;
  uint32_t b = 0;
  size_t i = 0;
  while (i < data.size()) {
    const size_t end = std::min(data.size(), i + 5552);  // the most before the sums can overflow
    for (; i < end; ++i) {
      a += data[i];
      b += a;
    }
    a %= 65521u;
    b %= 65521u;
  }
  return (b << 16) | a;
}

// ---- deflate, with the format's fixed code table ----------------------------

class Bits {
 public:
  explicit Bits(std::vector<uint8_t>& out) : out_(out) {}

  // Plain values go in lowest bit first.
  void Put(uint32_t value, int count) {
    acc_ |= static_cast<uint64_t>(value) << held_;
    held_ += count;
    while (held_ >= 8) {
      out_.push_back(static_cast<uint8_t>(acc_));
      acc_ >>= 8;
      held_ -= 8;
    }
  }

  // Codes go in highest bit first.
  void PutCode(uint32_t code, int length) {
    uint32_t reversed = 0;
    for (int i = 0; i < length; ++i) {
      reversed = (reversed << 1) | ((code >> i) & 1u);
    }
    Put(reversed, length);
  }

  void Finish() {
    if (held_ > 0) {
      out_.push_back(static_cast<uint8_t>(acc_));
      acc_ = 0;
      held_ = 0;
    }
  }

 private:
  std::vector<uint8_t>& out_;
  uint64_t acc_ = 0;
  int held_ = 0;
};

// A literal byte, the end of the block (256) or a length's symbol (257 to 285).
void PutSymbol(Bits& bits, int symbol) {
  if (symbol <= 143) {
    bits.PutCode(0x30u + static_cast<uint32_t>(symbol), 8);
  } else if (symbol <= 255) {
    bits.PutCode(0x190u + static_cast<uint32_t>(symbol - 144), 9);
  } else if (symbol <= 279) {
    bits.PutCode(static_cast<uint32_t>(symbol - 256), 7);
  } else {
    bits.PutCode(0xC0u + static_cast<uint32_t>(symbol - 280), 8);
  }
}

constexpr int kLengthBase[29] = {3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
                                 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
constexpr int kLengthExtra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2,
                                  2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
constexpr int kDistBase[30] = {1,   2,   3,   4,   5,   7,    9,    13,   17,   25,
                               33,  49,  65,  97,  129, 193,  257,  385,  513,  769,
                               1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
constexpr int kDistExtra[30] = {0, 0, 0, 0, 1, 1, 2, 2,  3,  3,  4,  4,  5,  5,  6,
                                6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

constexpr int kMinMatch = 3;
constexpr int kMaxMatch = 258;
constexpr int kWindow = 32768;

void PutMatch(Bits& bits, int length, int distance) {
  int l = 28;
  while (kLengthBase[l] > length) {
    --l;
  }
  PutSymbol(bits, 257 + l);
  if (kLengthExtra[l] > 0) {
    bits.Put(static_cast<uint32_t>(length - kLengthBase[l]), kLengthExtra[l]);
  }
  int d = 29;
  while (kDistBase[d] > distance) {
    --d;
  }
  bits.PutCode(static_cast<uint32_t>(d), 5);
  if (kDistExtra[d] > 0) {
    bits.Put(static_cast<uint32_t>(distance - kDistBase[d]), kDistExtra[d]);
  }
}

// One block holding all of `data`, as a zlib stream appended to `out`.
void Deflate(const std::vector<uint8_t>& data, std::vector<uint8_t>& out) {
  constexpr int kHashBits = 15;
  constexpr int kChain = 12;  // how many earlier places with the same start are tried
  const size_t n = data.size();
  std::vector<int32_t> head(size_t{1} << kHashBits, -1);
  std::vector<int32_t> prev(kWindow, -1);
  const auto hash = [&data](size_t i) {
    const uint32_t v = static_cast<uint32_t>(data[i]) | (static_cast<uint32_t>(data[i + 1]) << 8) |
                       (static_cast<uint32_t>(data[i + 2]) << 16);
    return (v * 2654435761u) >> (32 - kHashBits);
  };
  const auto remember = [&](size_t i) {
    if (i + kMinMatch <= n) {
      const uint32_t h = hash(i);
      prev[i & (kWindow - 1)] = head[h];
      head[h] = static_cast<int32_t>(i);
    }
  };

  out.push_back(0x78);  // deflate, 32 K window
  out.push_back(0x01);  // no preset dictionary; makes the two bytes a multiple of 31
  Bits bits(out);
  bits.Put(1, 1);  // the last block
  bits.Put(1, 2);  // fixed codes

  size_t i = 0;
  while (i < n) {
    int best_length = 0;
    int best_distance = 0;
    if (i + kMinMatch <= n) {
      const int most = static_cast<int>(std::min<size_t>(kMaxMatch, n - i));
      int32_t candidate = head[hash(i)];
      for (int tries = 0; candidate >= 0 && tries < kChain; ++tries) {
        const size_t back = i - static_cast<size_t>(candidate);
        if (back > kWindow) {
          break;  // this place and every earlier one is out of reach
        }
        int length = 0;
        while (length < most && data[static_cast<size_t>(candidate) + length] == data[i + length]) {
          ++length;
        }
        if (length > best_length) {
          best_length = length;
          best_distance = static_cast<int>(back);
          if (length == most) {
            break;
          }
        }
        candidate = prev[static_cast<size_t>(candidate) & (kWindow - 1)];
      }
    }
    if (best_length >= kMinMatch) {
      PutMatch(bits, best_length, best_distance);
      for (int k = 0; k < best_length; ++k) {
        remember(i + static_cast<size_t>(k));
      }
      i += static_cast<size_t>(best_length);
    } else {
      PutSymbol(bits, data[i]);
      remember(i);
      ++i;
    }
  }
  PutSymbol(bits, 256);
  bits.Finish();

  const uint32_t adler = Adler(data);
  for (int shift = 24; shift >= 0; shift -= 8) {
    out.push_back(static_cast<uint8_t>(adler >> shift));
  }
}

// ---- PNG ----------------------------------------------------------------------

int Paeth(int a, int b, int c) {
  const int p = a + b - c;
  const int pa = std::abs(p - a);
  const int pb = std::abs(p - b);
  const int pc = std::abs(p - c);
  if (pa <= pb && pa <= pc) {
    return a;
  }
  return pb <= pc ? b : c;
}

// One row through one of PNG's five filters. `above` is null for the top row.
// Returns how large the result is, as the sum of its bytes read as signed: the
// usual guide to which filter will compress best.
uint32_t FilterRow(int filter, const uint8_t* row, const uint8_t* above, size_t bytes,
                   uint8_t* out) {
  uint32_t weight = 0;
  for (size_t i = 0; i < bytes; ++i) {
    const int a = i >= kChannels ? row[i - kChannels] : 0;
    const int b = above != nullptr ? above[i] : 0;
    const int c = above != nullptr && i >= kChannels ? above[i - kChannels] : 0;
    int predicted = 0;
    switch (filter) {
      case 1: predicted = a; break;
      case 2: predicted = b; break;
      case 3: predicted = (a + b) / 2; break;
      case 4: predicted = Paeth(a, b, c); break;
      default: break;
    }
    const uint8_t value = static_cast<uint8_t>(row[i] - predicted);
    out[i] = value;
    weight += value < 128 ? value : 256u - value;
  }
  return weight;
}

void PutBe32(std::vector<uint8_t>& out, uint32_t value) {
  for (int shift = 24; shift >= 0; shift -= 8) {
    out.push_back(static_cast<uint8_t>(value >> shift));
  }
}

void PutChunk(std::vector<uint8_t>& out, const char* type, const std::vector<uint8_t>& body) {
  PutBe32(out, static_cast<uint32_t>(body.size()));
  const size_t start = out.size();
  out.insert(out.end(), type, type + 4);
  out.insert(out.end(), body.begin(), body.end());
  PutBe32(out, Crc(0, out.data() + start, out.size() - start));
}

}  // namespace

std::vector<uint8_t> Encode(const uint8_t* rgbx, uint32_t width, uint32_t height, size_t stride,
                            int force_filter) {
  if (rgbx == nullptr || width == 0 || height == 0 || width > kMaxSide || height > kMaxSide ||
      stride < static_cast<size_t>(width) * 4) {
    return {};
  }
  const size_t row_bytes = static_cast<size_t>(width) * kChannels;

  // The pixels without their fourth byte, then each row filtered, with the
  // filter's number in front of it.
  std::vector<uint8_t> rgb(row_bytes * height);
  for (uint32_t y = 0; y < height; ++y) {
    const uint8_t* in = rgbx + static_cast<size_t>(y) * stride;
    uint8_t* out = rgb.data() + static_cast<size_t>(y) * row_bytes;
    for (uint32_t x = 0; x < width; ++x) {
      out[0] = in[0];
      out[1] = in[1];
      out[2] = in[2];
      in += 4;
      out += kChannels;
    }
  }
  std::vector<uint8_t> filtered((row_bytes + 1) * height);
  std::vector<uint8_t> trial(row_bytes);
  for (uint32_t y = 0; y < height; ++y) {
    const uint8_t* row = rgb.data() + static_cast<size_t>(y) * row_bytes;
    const uint8_t* above = y > 0 ? row - row_bytes : nullptr;
    uint8_t* out = filtered.data() + static_cast<size_t>(y) * (row_bytes + 1);
    if (force_filter >= 0 && force_filter <= 4) {
      out[0] = static_cast<uint8_t>(force_filter);
      FilterRow(force_filter, row, above, row_bytes, out + 1);
      continue;
    }
    uint32_t best = 0;
    for (int filter = 0; filter <= 4; ++filter) {
      const uint32_t weight = FilterRow(filter, row, above, row_bytes, trial.data());
      if (filter == 0 || weight < best) {
        best = weight;
        out[0] = static_cast<uint8_t>(filter);
        std::copy(trial.begin(), trial.end(), out + 1);
      }
    }
  }
  rgb = {};

  std::vector<uint8_t> file;
  file.reserve(filtered.size() / 3 + 1024);
  const uint8_t signature[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
  file.insert(file.end(), signature, signature + 8);

  std::vector<uint8_t> header;
  PutBe32(header, width);
  PutBe32(header, height);
  header.push_back(8);  // bits a channel
  header.push_back(2);  // red, green, blue
  header.push_back(0);  // deflate
  header.push_back(0);  // the five row filters
  header.push_back(0);  // not interlaced
  PutChunk(file, "IHDR", header);

  std::vector<uint8_t> packed;
  packed.reserve(filtered.size() / 3 + 1024);
  Deflate(filtered, packed);
  filtered = {};
  PutChunk(file, "IDAT", packed);
  PutChunk(file, "IEND", {});
  return file;
}

std::string ScreenshotName(int year, int month, int day, int hour, int minute, int second) {
  char name[64];
  std::snprintf(name, sizeof(name), "GoldenEye-%04d%02d%02d-%02d%02d%02d.png", year, month, day,
                hour, minute, second);
  return name;
}

}  // namespace ge::png
