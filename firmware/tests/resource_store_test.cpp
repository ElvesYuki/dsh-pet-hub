#include "ota_cache.h"
#include <cassert>
#include <vector>

using namespace vp8_ota;
struct Flash {
  std::vector<uint8_t> &image;
  bool &fail_marker;
  uint32_t *fault{};
  bool read(uint32_t at, std::span<uint8_t> out) {
    if (fault && *fault == at) { *fault = UINT32_MAX; return false; }
    std::copy_n(image.begin() + at, out.size(), out.data());
    return true;
  }
  bool write(uint32_t at, std::span<const uint8_t> data) {
    if (fail_marker && at < object_begin && data.size() == root_marker.size()) return false;
    std::copy(data.begin(), data.end(), image.begin() + at);
    return true;
  }
  bool erase(uint32_t at, uint32_t size) {
    assert(at % sector == 0 && size % sector == 0);
    std::fill_n(image.begin() + at, size, 0xff);
    return true;
  }
};

int main() {
  std::vector<uint8_t> image(media_bytes, 0xff), work(sector), out(object_capacity);
  bool fail = false;
  uint32_t fault = UINT32_MAX;
  Flash flash{image, fail, &fault};
  Cache cache(flash);
  static_assert(max_objects == 512 && sizeof(RootBytes) == 28736);
  RootBytes root;
  Root full{1}, recovered;
  for (unsigned i = 0; i < max_objects; ++i)
    full.objects[full.count++] = {resource_key(Kind::data, i), 1, object_begin + i * sector * 2, 1, 0, {1}};
  assert(encode_root(full, root) && decode_root(root, recovered));
  assert(recovered.count == 512 && recovered.objects == full.objects);
  ++full.count;
  assert(!encode_root(full, root));
  assert(encode_root(Root{1}, root));
  for (uint32_t at : {0u, root_bytes}) {
    flash.write(at, root);
    flash.write(at + root_bytes - root_marker.size(), root_marker);
  }
  assert(cache.mount() == 2);
  auto install = [&](Key key, unsigned version, const std::vector<uint8_t> &data, bool cancel = false) {
    Object obj{key, version, 0, uint32_t(data.size()), 0, sha256(data)};
    unsigned pos = 0;
    return cache.install(obj, {}, work, out, [&](std::span<uint8_t> dest) {
      std::copy_n(data.begin() + pos, dest.size(), dest.begin());
      pos += dest.size();
      return true;
    }, [&] { return cancel && pos > 0; });
  };
  const auto music = resource_key(Kind::music, 0);
  std::vector<uint8_t> track(67, 0);
  assert(install(music, 1, track) == Result::Saved);
  assert(install(music, 1, track) == Result::Existing);
  for (auto address : {root_bytes, uint32_t(2 * root_bytes - root_marker.size())}) {
    fault = address;
    assert(cache.mount() == 1 && !cache.find(music));
    auto before = image;
    assert(install(resource_key(Kind::data, 33), 1, {1}) == Result::Failed);
    assert(image == before);
    assert(cache.mount() == 2 && cache.load(*cache.find(music), out));
  }
  auto bad = cache.find(music)->offset;
  image[bad + sector] ^= 1;
  assert(install(music, 1, track, true) == Result::Cancelled);
  assert(cache.find(music)->offset == bad);
  assert(install(music, 1, track) == Result::Saved);
  assert(cache.mount() == 2 && cache.find(music)->offset != bad && cache.load(*cache.find(music), out));
  assert(install(music, 0, track) == Result::Invalid);
  assert(install({0, 0}, 1, track) == Result::Invalid);
  assert(install({static_base + 8, 0}, 1, track) == Result::Invalid);
  assert(install(resource_key(Kind::music, 65535), 1, track) == Result::Invalid);
  assert(install(music, 2, {0}) == Result::Invalid);
  track[2] = 89;
  assert(install(music, 2, track) == Result::Failed);
  assert(cache.load(*cache.find(music), out) && out[2] == 0);
  track[2] = 88;
  assert(install(music, 1, track) == Result::Invalid);
  assert(install(music, 2, track, true) == Result::Cancelled);
  assert(cache.mount() == 2 && cache.find(music)->version == 1);
  fail = true;
  assert(install(music, 2, track) == Result::Failed);
  fail = false;
  assert(cache.mount() == 1 && cache.find(music)->version == 1);
  assert(install(music, 2, track) == Result::Saved);
  assert(cache.mount() == 2 && cache.load(*cache.find(music), out) && out[2] == 88);
  assert(install(music, 1, track) == Result::Invalid);
  for (auto kind : {Kind::sound, Kind::image, Kind::icon, Kind::font, Kind::theme, Kind::data}) {
    auto key = resource_key(kind, 0);
    assert(install(key, 1, {uint8_t(kind)}) == Result::Saved);
    assert(cache.load(*cache.find(key), out) && out[0] == uint8_t(kind));
  }
  assert(!cache.find({0, 0}));
  std::vector<uint8_t> large(object_capacity, 42);
  for (unsigned i = 1; i <= 46; ++i)
    assert(install(resource_key(Kind::data, i), 1, large) == Result::Saved);
  assert(install(resource_key(Kind::data, 47), 1, large) == Result::Full);
  assert(cache.mount() && cache.load(*cache.find(music), out) && out[2] == 88);
  // A valid hash cannot grant an old VP8-only directory the new layout.
  std::memcpy(root.data(), "RPVP8RT1", 8);
  const auto digest = sha256(std::span(root).first(root.size() - Digest{}.size()));
  std::copy(digest.begin(), digest.end(), root.end() - digest.size());
  Root decoded;
  assert(!decode_root(root, decoded));
}
