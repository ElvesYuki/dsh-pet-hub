// Optional host check with libvpx and an authorized 400x400 sleep loop.
#include "cache_store.h"
#include "sleep_wake.h"
#include <cassert>
#include <fstream>
#include <iterator>
#include <vector>
#include <vpx/vp8dx.h>
#include <vpx/vpx_decoder.h>

int main(int argc, char **argv) {
  assert(argc == 2);
  std::ifstream input(argv[1], std::ios::binary);
  std::vector<uint8_t> data(std::istreambuf_iterator<char>{input}, {});
  constexpr unsigned frames = 241, laps = 100;
  assert(vp8_cache::validate_ivf(data, frames));
  vpx_codec_ctx_t ctx{};
  vpx_codec_dec_cfg_t cfg{1, 400, 400};
  assert(vpx_codec_dec_init(&ctx, vpx_codec_vp8_dx(), &cfg, 0) == VPX_CODEC_OK);
  std::vector<uint8_t> reference(frames * 240000);
  vp8_daily::SleepWindow window{frames};
  unsigned prepared = 0;
  size_t at = 32;
  for (unsigned i = 0; i < frames * laps; ++i) {
    if (window.rewind(prepared)) {
      assert(at == data.size());
      at = 32;
    }
    const auto size = vp8_cache::load32(data.data() + at);
    at += 12;
    assert(vpx_codec_decode(&ctx, data.data() + at, size, nullptr, 0) == VPX_CODEC_OK);
    at += size;
    vpx_codec_iter_t iter = nullptr;
    const auto *img = vpx_codec_get_frame(&ctx, &iter);
    assert(img && img->fmt == VPX_IMG_FMT_I420 && img->d_w == 400 && img->d_h == 400);
    auto *ref = reference.data() + prepared * 240000;
    for (int plane = 0; plane < 3; ++plane) {
      const int side = plane ? 200 : 400;
      for (int y = 0; y < side; ++y) {
        const auto *row = img->planes[plane] + y * img->stride[plane];
        if (i < frames) std::memcpy(ref, row, side);
        else assert(std::memcmp(ref, row, side) == 0);
        ref += side;
      }
    }
    assert(!vpx_codec_get_frame(&ctx, &iter));
    ++prepared;
  }
  assert(at == data.size() && vpx_codec_destroy(&ctx) == VPX_CODEC_OK);
}
