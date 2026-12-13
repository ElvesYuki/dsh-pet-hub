#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace vp8_daily {
// One owner, one decoder. The decoder never borrows the clip, RGB canvas,
// or a caller's stack. Its image is borrowed only until the next submit.
template<class Image>
class TransitionSlot {
 public:
  static constexpr size_t capacity = 22000;
  enum class State { idle, writable, pending, complete };
  bool claim(uint8_t *scratch) {
    if (!scratch || state_.load() != State::idle) return false;
    packet_ = scratch;
    state_.store(State::writable);
    return true;
  }
  bool submit(const uint8_t *&cursor, const uint8_t *end, unsigned ordinal) {
    const auto state = state_.load();
    if (state != State::writable && state != State::complete) return false;
    if (end - cursor < 12) return false;
    const uint32_t n = uint32_t(cursor[0]) | uint32_t(cursor[1]) << 8 |
                       uint32_t(cursor[2]) << 16 | uint32_t(cursor[3]) << 24;
    if (!n || n > capacity || n > size_t(end - cursor - 12)) return false;
    std::memcpy(packet_, cursor + 12, n);
    cursor += 12 + n;
    size_ = n;
    ordinal_ = ordinal;
    state_.store(State::pending);
    return true;
  }
  template<class Decode, class Clock>
  bool process(Decode decode, Clock clock) {
    if (state_.load() != State::pending) return false;
    const auto start = clock();
    image_ = decode(packet_, size_);
    duration_ = unsigned(clock() - start);
    state_.store(State::complete);
    return true;
  }
  const Image *result(unsigned ordinal, unsigned &duration) const {
    if (state_.load() != State::complete || ordinal_ != ordinal) return nullptr;
    duration = duration_;
    return image_;
  }
  State state() const { return state_.load(); }
  // Called only after the decoder was destroyed, or task creation failed.
  uint8_t *scratch() const { return packet_; }
  void release() { state_.store(State::idle); }
 private:
  std::atomic<State> state_{State::idle};
  uint8_t *packet_{};
  const Image *image_{};
  unsigned ordinal_{}, size_{}, duration_{};
};
} // namespace vp8_daily
