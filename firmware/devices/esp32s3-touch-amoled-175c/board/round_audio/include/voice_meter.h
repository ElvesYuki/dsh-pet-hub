#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <span>

namespace round_audio {
// Only for the explicit A/B test. Retain aggregate levels, never right-channel PCM.
struct VoiceMeter {
  struct Level {
    int64_t sum{}, squares{};
    unsigned count{}, clipped{};
    void add(int v) {
      sum += v;
      squares += v*v;
      ++count;
      if (v == -32768 || v == 32767) ++clipped;
    }
    void merge(const Level &other) {
      sum += other.sum;
      squares += other.squares;
      count += other.count;
      clipped += other.clipped;
    }
    int dc() const { return count ? int(sum / count) : 0; }
    unsigned ac_rms() const {
      if (!count) return 0;
      const auto variance = (squares * count - sum * sum) / count / count;
      return unsigned(std::lround(std::sqrt(double(variance))));
    }
  };
  using Pair = std::array<Level, 2>;
  Pair head{}, middle{};
  // First and last eight 8 ms blocks, without overlap on short recordings.
  std::array<Pair, 8> recent{};
  unsigned blocks{};
  void observe(std::span<const int16_t> stereo) {
    Pair block{};
    for (size_t i = 0; i < stereo.size(); ++i) block[i%2].add(stereo[i]);
    if (blocks < recent.size()) {
      for (int i = 0; i < 2; ++i) head[i].merge(block[i]);
    } else {
      auto &slot = recent[blocks % recent.size()];
      for (int i = 0; i < 2; ++i) middle[i].merge(slot[i]);
      slot = block;
    }
    ++blocks;
  }
  Pair tail() const {
    Pair result{};
    for (const auto &block : recent)
      for (int i = 0; i < 2; ++i) result[i].merge(block[i]);
    return result;
  }
};
} // namespace round_audio
