// Shrinking and masking. See ge_menu_image.h. Reading the file is in
// ge_menu_image_decode.cpp, the one file that includes the PNG reader.

#include "ge_menu_image.h"

#include <algorithm>
#include <cmath>

namespace ge::menu {
namespace {

// The source pixels one output pixel is made from, along one axis, and how
// much of each it covers.
struct Span {
  int first = 0;
  std::vector<double> weight;
};

std::vector<Span> Spans(int from, int to) {
  std::vector<Span> spans(static_cast<size_t>(to));
  const double scale = static_cast<double>(from) / static_cast<double>(to);
  for (int i = 0; i < to; ++i) {
    const double start = i * scale;
    const double end = std::min((i + 1) * scale, static_cast<double>(from));
    Span& span = spans[static_cast<size_t>(i)];
    span.first = std::min(static_cast<int>(std::floor(start)), from - 1);
    for (int p = span.first; p < from && p < end; ++p) {
      const double covered = std::min(end, p + 1.0) - std::max(start, static_cast<double>(p));
      span.weight.push_back(std::max(covered, 0.0));
    }
    if (span.weight.empty()) {
      span.weight.push_back(1.0);
    }
  }
  return spans;
}

uint8_t ToByte(double value) {
  return static_cast<uint8_t>(std::clamp(std::lround(value), 0L, 255L));
}

}  // namespace

Image BoxDownscale(const Image& src, int target_w) {
  if (src.empty() || target_w <= 0) {
    return {};
  }
  if (target_w >= src.w) {
    return src;
  }
  Image out;
  out.w = target_w;
  out.h = std::max(1, static_cast<int>(std::lround(static_cast<double>(src.h) * target_w / src.w)));
  out.rgba.resize(static_cast<size_t>(out.w) * static_cast<size_t>(out.h) * 4);

  const std::vector<Span> xs = Spans(src.w, out.w);
  const std::vector<Span> ys = Spans(src.h, out.h);
  for (int oy = 0; oy < out.h; ++oy) {
    const Span& sy = ys[static_cast<size_t>(oy)];
    for (int ox = 0; ox < out.w; ++ox) {
      const Span& sx = xs[static_cast<size_t>(ox)];
      // Colour is weighted by opacity, so a see-through pixel lends none.
      double r = 0, g = 0, b = 0, a = 0, area = 0;
      for (size_t j = 0; j < sy.weight.size(); ++j) {
        const size_t row = static_cast<size_t>(sy.first) + j;
        const uint8_t* p = &src.rgba[(row * static_cast<size_t>(src.w) +
                                      static_cast<size_t>(sx.first)) * 4];
        for (size_t i = 0; i < sx.weight.size(); ++i, p += 4) {
          const double w = sy.weight[j] * sx.weight[i];
          const double wa = w * p[3];
          r += wa * p[0];
          g += wa * p[1];
          b += wa * p[2];
          a += wa;
          area += w;
        }
      }
      uint8_t* q = &out.rgba[(static_cast<size_t>(oy) * static_cast<size_t>(out.w) +
                              static_cast<size_t>(ox)) * 4];
      if (a > 0) {
        q[0] = ToByte(r / a);
        q[1] = ToByte(g / a);
        q[2] = ToByte(b / a);
      }
      q[3] = area > 0 ? ToByte(a / area) : 0;
    }
  }
  return out;
}

Image MakeInkMask(const Image& src) {
  if (src.empty()) {
    return {};
  }
  Image out = src;
  for (size_t i = 0; i + 3 < out.rgba.size(); i += 4) {
    out.rgba[i] = 255;
    out.rgba[i + 1] = 255;
    out.rgba[i + 2] = 255;
  }
  return out;
}

}  // namespace ge::menu
