#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <span>

namespace round_audio {
// The low bits hold state. A generation change fences inference from a previous
// listening window, including an inference completed during a maintenance exit.
class WakeWindow {
 public:
  bool listen(bool enabled) {
    auto current = value_.load();
    for (;;) {
      const auto state = current & mask;
      if (enabled ? state != off : state == off) return false;
      const auto next = ((current & ~mask) + generation) | (enabled ? armed : off);
      if (value_.compare_exchange_weak(current, next)) return true;
    }
  }

  uint32_t ticket() const {
    const auto current = value_.load();
    return (current & mask) == armed ? current : 0;
  }

  bool detected(uint32_t ticket) {
    return (ticket & mask) == armed && value_.compare_exchange_strong(ticket, (ticket & ~mask) | pending);
  }

  bool take() {
    auto current = value_.load();
    return (current & mask) == pending && value_.compare_exchange_strong(current, current & ~mask);
  }

 private:
  static constexpr uint32_t off = 0, armed = 1, pending = 2, mask = 3, generation = 4;
  std::atomic<uint32_t> value_{};
};

class WakePcm {
 public:
  static constexpr unsigned limit = 1024;
  bool configure(unsigned samples) {
    reset();
    frames_ = samples <= limit ? samples : 0;
    return frames_ > 0;
  }

  void reset() {
    used_ = 0;
    pcm_.fill(0);
  }

  // The I2S input is interleaved stereo. WakeNet9 consumes consecutive left samples.
  bool push(std::span<const int16_t> stereo, const auto &detect) {
    if (!frames_ || stereo.size() % 2) return false;
    for (size_t i = 0; i < stereo.size(); i += 2) {
      pcm_[used_++] = stereo[i];
      if (used_ == frames_) {
        used_ = 0;
        if (detect(pcm_.data())) return true;
      }
    }
    return false;
  }

 private:
  std::array<int16_t, limit> pcm_{};
  unsigned frames_{}, used_{};
};
} // namespace round_audio
