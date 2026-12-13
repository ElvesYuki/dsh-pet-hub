#pragma once
#include <cstdint>
#include <span>

namespace round_audio {
// Stereo PCM, one channel suffices for the duplicated mono output.
inline unsigned music_energy(std::span<const int16_t> samples, unsigned previous) {
  if (samples.empty()) return 0;
  uint64_t sum = 0;
  for (size_t i = 0; i < samples.size(); i += 2) {
    const int x = samples[i];
    sum += x < 0 ? -x : x;
  }
  const unsigned mean = sum / ((samples.size()+1)/2);
  const unsigned value = mean * 100 / (mean + 640);
  return value > previous ? value : (previous * 3 + value) / 4;
}
} // namespace round_audio
