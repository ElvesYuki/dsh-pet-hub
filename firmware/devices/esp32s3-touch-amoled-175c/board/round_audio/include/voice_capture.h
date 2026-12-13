#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <cmath>
#include <span>

namespace round_audio {
// Nine-tap windowed-sinc low pass for voice at 16 kHz (4.64 kHz cutoff).
// Index the whole utterance so a DMA block boundary never resets the filter.
inline int16_t voice_playback_sample(std::span<const int16_t> pcm, size_t at) {
  constexpr std::array<int16_t, 9> taps{5, -17, -42, 271, 590, 271, -42, -17, 5};
  int sum = 0;
  for (size_t i = 0; i < taps.size(); ++i)
    sum += taps[i] * pcm[at >= i ? at - i : 0];
  return static_cast<int16_t>(std::clamp(sum / 1024, -32768, 32767));
}

// Per utterance, never reset on a DMA boundary. Track the DC component in
// Q10 with a single pole at ~81 Hz. Apply the ramp after both filters.
class VoicePlayback {
 public:
  size_t render(std::span<const int16_t> pcm, std::span<int16_t> stereo, bool reference) {
    const size_t frames = std::min(stereo.size()/2, pcm.size() - at_);
    for (size_t i = 0; i < frames; ++i, ++at_) {
      int sample = 0;
      if (!reference) {
        const int input = voice_playback_sample(pcm, at_);
        if (!at_) dc_ = input * 1024;
        dc_ += (input * 1024 - dc_) / 32;
        constexpr int fade = 80;
        const int gain = int(std::min<size_t>({fade, at_, pcm.size()-1-at_}));
        sample = (input - dc_ / 1024) * gain / fade;
      }
      stereo[2*i] = stereo[2*i+1] = int16_t(std::clamp(sample, -32768, 32767));
    }
    return frames;
  }
 private:
  size_t at_{};
  int dc_{};
};

struct VoiceLevel {
  unsigned rms{}, peak{};
};

inline VoiceLevel measure_voice_level(std::span<const int16_t> pcm) {
  uint64_t energy = 0;
  unsigned peak = 0;
  for (int sample : pcm) {
    const unsigned magnitude = unsigned(std::abs(sample));
    energy += uint64_t(magnitude) * magnitude;
    peak = std::max(peak, magnitude);
  }
  return {pcm.empty() ? 0u : unsigned(std::lround(std::sqrt(double(energy) / pcm.size()))), peak};
}

enum class VoiceState { idle, starting, recording, full, released, reference, playing, cancelled, failed };

class VoiceCapture {
 public:
  static constexpr unsigned capacity = 16000 * 4;
  static constexpr bool capture_full(size_t count, int64_t elapsed_us) {
    return count >= capacity || elapsed_us >= 4000000;
  }
  static constexpr int64_t release_timeout_us = 10000000;
  VoiceState state() const { return state_.load(); }

  // The audio worker owns the reservation until all I/O and cleanup have finished.
  void begin() { state_.store(VoiceState::starting); }
  bool advance(VoiceState from, VoiceState to) { return state_.compare_exchange_strong(from, to); }
  void release() {
    if (!advance(VoiceState::starting, VoiceState::released) && !advance(VoiceState::recording, VoiceState::released))
      advance(VoiceState::full, VoiceState::released);
  }
  bool expire(int64_t elapsed_us) {
    return elapsed_us >= release_timeout_us && advance(VoiceState::full, VoiceState::cancelled);
  }
  void cancel() { state_.store(VoiceState::cancelled); }
  void finish(bool ok) {
    auto current = state();
    while (!state_.compare_exchange_weak(current, ok || current == VoiceState::cancelled
                                                      ? VoiceState::idle : VoiceState::failed)) {}
  }

  static size_t append_left(std::span<int16_t> space, std::span<const int16_t> stereo) {
    const size_t count = std::min(space.size(), stereo.size() / 2);
    for (size_t i = 0; i < count; ++i) space[i] = stereo[2 * i];
    return count;
  }

 private:
  std::atomic<VoiceState> state_{VoiceState::idle};
};
} // namespace round_audio
