// Optional cross-decoder check with host libvpx and the generated regions.inc.
#include "frame_region.h"
#include "ota_cache.h"
#include "regions.inc"
#include <cassert>
#include <fstream>
#include <vector>
#include <vpx/vp8dx.h>
#include <vpx/vpx_decoder.h>

int main(int argc, char **argv) {
  using namespace vp8_ota;
  assert(argc == 2);
  std::ifstream input(argv[1], std::ios::binary);
  std::vector<uint8_t> bytes(media_bytes);
  assert(input.read(reinterpret_cast<char *>(bytes.data()), bytes.size()));
  uint64_t area = 0, frames = 0;
  unsigned clips = 0;
  for (size_t pos = object_begin; pos < bytes.size(); pos += sector) {
    if (std::memcmp(bytes.data()+pos, "RPVP8IV1", 8)) continue;
    const auto size = load32(bytes.data()+pos+12);
    const auto count = load32(bytes.data()+pos+16);
    assert(pos + sector + size <= bytes.size());
    auto data = std::span(bytes).subspan(pos+sector, size);
    const auto digest = sha256(data);
    const auto *map = std::find_if(std::begin(region_maps), std::end(region_maps),
        [&](const auto &candidate) { return candidate.digest == digest; });
    assert(map != std::end(region_maps) && map->frames == count && validate_ivf(data, count));
    vpx_codec_ctx_t ctx{};
    vpx_codec_dec_cfg_t cfg{1, 400, 400};
    assert(vpx_codec_dec_init(&ctx, vpx_codec_vp8_dx(), &cfg, 0) == VPX_CODEC_OK);
    std::vector<uint8_t> reconstructed(240000);
    size_t at = 32;
    for (unsigned i = 0; i < count; ++i) {
      const unsigned n = load32(data.data()+at);
      assert(vpx_codec_decode(&ctx, data.data()+at+12, n, nullptr, 0) == VPX_CODEC_OK);
      at += n + 12;
      vpx_codec_iter_t iter = nullptr;
      const auto *img = vpx_codec_get_frame(&ctx, &iter);
      assert(img && img->fmt == VPX_IMG_FMT_I420 && img->d_w == 400 && img->d_h == 400);
      const auto src = map->tiles[i].source();
      area += src.width * src.height;
      ++frames;
      auto *row = reconstructed.data();
      for (int p = 0; p < 3; ++p) {
        const unsigned scale = p ? 2 : 1;
        for (unsigned y = 0; y < 400 / scale; ++y) {
          const auto *actual = img->planes[p] + y * img->stride[p];
          if (y >= src.y/scale && y < (src.y+src.height)/scale)
            std::memcpy(row + src.x/scale, actual + src.x/scale, src.width/scale);
          assert(!std::memcmp(row, actual, 400/scale));
          row += 400/scale;
        }
      }
    }
    vpx_codec_destroy(&ctx);
    ++clips;
  }
  assert(clips == std::size(region_maps));
  std::printf("libvpx %u clips, %.2f%% aligned conversion area\n", clips, 100.0*area/(frames*160000));
}
