#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>

namespace vp8_daily {
// Half-open coordinates in the aligned 402px panel window. Keep both origin
// and width even. The 400px canvas starts at (1,1) inside the window.
struct FrameRegion {
  int left = 0, top = 0, right = 402, bottom = 402;
  int width() const { return right - left; }
  bool operator==(const FrameRegion &) const = default;
  // Copy the visible span directly into the packed DMA buffer, including black border pixels.
  void copy_native(uint16_t *out, const uint16_t *src, int y, int rows) const {
    const int x0 = std::max(left, 1), x1 = std::min(right, 401);
    for (int i = 0; i < rows; ++i, out += width()) {
      if (y + i == 0 || y + i == 401) { std::fill_n(out, width(), 0); continue; }
      if (!left) out[0] = 0;
      if (right == 402) out[width() - 1] = 0;
      std::copy_n(src + (y + i - 1) * 400 + (x0 - 1), x1 - x0, out + (x0 - left));
    }
  }
  void pack(uint16_t *stripe, int rows) const {
    if (width() == 402) return;
    for (int i = 0; i < rows; ++i)
      std::memmove(stripe + i * width(), stripe + i * 402 + left, width() * sizeof(uint16_t));
  }
};
struct SourceRegion {
  unsigned x, y, width, height;
};
struct TileBounds {
  uint8_t x, y, end_x, end_y;
  SourceRegion source() const {
    const auto area = window();
    const auto left = unsigned(area.left) & ~15u;
    const auto end = (unsigned(area.right - 2) + 15u) & ~15u;
    return {left, unsigned(area.top), end - left, unsigned(area.bottom - area.top - 2)};
  }
  FrameRegion window() const {
    if (x >= end_x || y >= end_y || end_x > 20 || end_y > 20) return {};
    return {20 * x, 20 * y, 20 * end_x + 2, 20 * end_y + 2};
  }
};
struct RegionMap {
  std::array<uint8_t, 32> digest;
  unsigned frames;
  const TileBounds *tiles;
};

// A menu owns both scratch planes while the playback pipeline is stopped.
inline FrameRegion menu_changes(const uint16_t *pixels, uint8_t *first, uint8_t *second, bool valid) {
  int l = 400, t = 400, r = 0, b = 0;
  for (int y = 0; y < 400; ++y) {
    auto *line = (y < 200 ? first : second) + (y % 200) * 800;
    const auto *src = pixels + y * 400;
    if (valid && !std::memcmp(line, src, 800)) continue;
    if (valid) {
      int x = 0, end = 400;
      while (!std::memcmp(line + x * 2, src + x, 40)) x += 20;
      while (!std::memcmp(line + (end - 20) * 2, src + end - 20, 40)) end -= 20;
      l = std::min(l, x);
      r = std::max(r, end);
      t = std::min(t, y & ~1);
      b = (y + 1) | 1;
    }
    std::memcpy(line, src, 800);
  }
  if (!valid || r <= l) return {};
  return {l, t, r + 2, b + 1};
}
} // namespace vp8_daily
