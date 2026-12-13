#include "ota_cache.h"
#include "ota_transfer.h"
#include "firmware_offer.h"
#include "ota_idle_policy.h"
#include <cassert>
#include <fstream>
#include <string_view>
#include <vector>

using namespace vp8_ota;
struct ReadOnly {
  std::vector<uint8_t> &image;
  bool read(uint32_t offset, std::span<uint8_t> out) {
    if (offset > image.size() || out.size() > image.size() - offset) return false;
    std::copy_n(image.begin() + offset, out.size(), out.begin());
    return true;
  }
};

int main(int argc, char **argv) {
  static_assert(app_bytes == 3 * 1024 * 1024 && media_address == 0x200000 + 2 * app_bytes);
#if PET_RESOURCES
  static_assert(media_address + media_bytes == 0x2000000);
#else
  static_assert(media_address + media_bytes == 0x1fb0000);
#endif
  vp8_lan::Setting offer{};
  offer[0] = offer[8] = offer[28] = offer[36] = 1;
  offer[4] = 6;
  vp8_lan::put32(offer.data() + 32, app_bytes);
  assert(vp8_lan::valid_firmware_offer(offer));
  vp8_lan::put32(offer.data() + 32, app_bytes + sector);
  assert(!vp8_lan::valid_firmware_offer(offer));
  vp8_lan::put32(offer.data() + 32, app_bytes - 1);
  assert(!vp8_lan::valid_firmware_offer(offer));
#if PET_RESOURCES
  assert(argc == 2 || (argc == 3 && std::string_view(argv[2]) == "--mixed"));
#else
  assert(argc == 2);
#endif
  std::ifstream file(argv[1], std::ios::binary);
  std::vector<uint8_t> image(media_bytes), buffer(object_capacity);
  assert(file.read(reinterpret_cast<char *>(image.data()), image.size()) && file.peek() == EOF);
  Cache<ReadOnly> cache(ReadOnly{image});
  assert(cache.mount() == 2);
  unsigned count = 0, used = 0;
  for (unsigned id = 0; id < 96; ++id) {
    const auto *o = cache.find({0, id});
    if (!o) continue;
    const auto *other = cache.find(o->key, true);
    assert(other && *o == *other && cache.load(*o, buffer));
    ++count;
    used += o->footprint();
  }
  assert(count == 54);
#if PET_RESOURCES
  for (unsigned i : {0u, 1u}) {
    const auto track = *cache.find(resource_key(Kind::music, i));
    assert(track.bytes == (i ? 79194 : 69814));
    assert(cache.load(track, buffer) && track == *cache.find(track.key, true));
    used += track.footprint();
    image[track.offset + sector] ^= 1;
    assert(!cache.load(track, buffer) && cache.load(*cache.find({0, i}), buffer));
    image[track.offset + sector] ^= 1;
    image[track.offset + 16] ^= 1;
    assert(!cache.load(track, buffer));
    image[track.offset + 16] ^= 1;
  }
  assert(used + 1076 * 1024 == active_budget);
  if (argc == 3) {
    for (auto kind : {Kind::sound, Kind::image, Kind::icon, Kind::font, Kind::theme, Kind::data}) {
      const auto *o = cache.find(resource_key(kind, 0));
      assert(o && o->bytes == 1 && cache.load(*o, buffer) && buffer[0] == uint8_t(kind));
      used += o->footprint();
    }
    assert(used + 1028 * 1024 == active_budget);
  }
#else
  assert(used + 916 * 1024 == active_budget);
#endif
  for (unsigned id : {0,1,2,3,4,41,42,43,56,57,58,67,71,78,79,80,83,85})
    assert(cache.find({0, id}));
  uint16_t from = 0;
  for (auto id : swipe_actions) {
    assert(browse_action(from, vp8_daily::Input::next,
                         [&](uint16_t key) { return cache.find({0,key}); }) == id);
    from = id;
  }
  const auto meal = *cache.find({0, 85});
  image[meal.offset + sector] ^= 1;
  assert(!cache.load(meal, buffer));
  image[0] ^= 1;
  assert(cache.mount() == 1);
  image[root_bytes] ^= 1;
  assert(cache.mount() == 0);
}
