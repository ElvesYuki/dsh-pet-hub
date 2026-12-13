#include "frame_region.h"
#include "sleep_wake.h"
#include "display_profile.h"
#include <cassert>
#include <vector>
using namespace vp8_daily;
int main() {
  assert((TileBounds{0,0,20,20}.window() == FrameRegion{}));
  assert((TileBounds{2,3,1,4}.window() == FrameRegion{}));
  assert((TileBounds{0,0,21,20}.window() == FrameRegion{}));
  std::vector<uint16_t> native(400*400);
  for (unsigned i=0; i<native.size(); ++i) native[i] = i+1;
  std::vector<uint16_t> stripe(402 * 20);
  for (unsigned l = 0; l < 20; ++l) for (unsigned r = l + 1; r <= 20; ++r) {
    for (unsigned i = 0; i < stripe.size(); ++i) stripe[i] = i;
    const auto rect = TileBounds{uint8_t(l), 0, uint8_t(r), 20}.window();
    const auto src = TileBounds{uint8_t(l), 0, uint8_t(r), 20}.source();
    assert(src.x % 16 == 0 && src.width % 16 == 0 && src.x <= l * 20);
    assert(src.x + src.width <= 400 && src.x + src.width >= r * 20);
    for (int y : {0, 182, 382}) {
      std::vector<uint16_t> packed(20*rect.width());
      rect.copy_native(packed.data(), native.data(), y, 20);
      for (int i = 0; i < 20; ++i) for (int x = rect.left; x < rect.right; ++x) {
        const int j = y+i;
        const auto expected = (j && j < 401 && x && x < 401) ? native[(j-1)*400+x-1] : 0;
        assert(packed[i*rect.width()+x-rect.left] == expected);
      }
    }
    rect.pack(stripe.data(), 20);
    for (int y = 0; y < 20; ++y) for (int x = 0; x < rect.width(); ++x)
      assert(stripe[y * rect.width() + x] == y * 402 + rect.left + x);
  }
  SleepScale scale;
  scale.prepare(384);
  // Compare against the independent pixel-centre equation, not another packed row.
  for (int shift = -18; shift <= 18; ++shift) {
    for (int x0=0; x0<400; x0+=2) {
      const int n = std::min(78, 402-x0);
      scale.row(stripe.data(), native.data(), 402, 1, 9, {shift,0}, x0, n);
      for (int x=x0; x<x0+n; ++x) {
        const int local = x-9-shift;
        const int expected = (x>0 && x<=400 && local>=0 && local<384)
          ? native[(2*local+1)*400/768] : 0;
        assert(stripe[x-x0]==expected);
      }
    }
  }
  for (int shift = -24; shift <= 24; ++shift) for (int j = 0; j < 384; ++j) {
    const auto tile = uint8_t(((2*j + 1)*400/768) / 20);
    const auto rect = scale.dim_window(TileBounds{tile,tile,uint8_t(tile+1),uint8_t(tile+1)}.window(), {shift,shift});
    assert(!(rect.top % 2 || rect.left % 2 || rect.bottom % 2 || rect.right % 2));
    assert(rect.top >= 0 && rect.left >= 0 && rect.bottom <= 402 && rect.right <= 402);
    const int pos = j + 9 + shift;
    if (pos > 0 && pos <= 400) assert(pos >= rect.left && pos < rect.right);
  }
  std::vector<uint16_t> canvas(400 * 400);
  // Compare a packed DMA row to full rendering, including both panel borders.
  for (unsigned i = 0; i < canvas.size(); ++i) canvas[i] = uint16_t(i * 37u);
  std::array<uint16_t,402> full{}, cropped{};
  ScreenFilter filter;
  for (auto tone : {ScreenTone{}, ScreenTone{70,true}}) {
    filter.prepare(tone);
    for (int shift = -24; shift <= 24; ++shift) {
      const PixelOffset offset{shift,-shift};
      for (int y = 0; y < 402; y += 3) {
        scale.row(full.data(), canvas.data(), 402, 1, y, offset);
        filter.apply(full.data(), 402);
        for (auto bounds : {TileBounds{0,0,1,20}, {3,3,17,17}, {19,0,20,20}, {0,0,20,20}}) {
          const auto area = scale.dim_window(bounds.window(), offset);
          cropped.fill(0x1234);
          scale.row(cropped.data(), canvas.data(), 402, 1, y, offset, area.left, area.width());
          filter.apply(cropped.data(), area.width());
          assert(std::equal(full.begin()+area.left, full.begin()+area.right, cropped.begin()));
          if (area.width() < 402) assert(cropped[area.width()] == 0x1234);
        }
      }
    }
  }
  std::vector<uint8_t> a(160000), b(160000);
  auto diff = [&](bool valid) { return menu_changes(canvas.data(), a.data(), b.data(), valid); };
  assert(diff(false) == FrameRegion{});
  for (int y : {0,1,198,199,200,201,398,399}) for (int x : {0,17,198,399}) {
    ++canvas[y * 400 + x];
    const auto rect = diff(true);
    assert(rect.left <= x+1 && rect.right > x+1 && rect.top <= y+1 && rect.bottom > y+1);
    assert(rect.bottom <= 402 && rect.right <= 402 && rect.width() == 22);
    assert(!(rect.top % 2 || rect.bottom % 2));
  }
}
