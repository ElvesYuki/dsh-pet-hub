#pragma once

#include <atomic>
#include <cstdint>
#include <optional>

namespace round_audio {
enum class Sound { think, work, wait, complete, button };
struct Cue {
  Sound sound;
  uint32_t generation;
  int64_t posted_us;
};

class CueGate {
 public:
  bool enabled() const { return generation_.load() & 1; }

  void set_enabled(bool value) {
    auto current = generation_.load();
    while (bool(current & 1) != value && !generation_.compare_exchange_weak(current, current + 1)) {}
  }

  std::optional<Cue> presented(unsigned role, unsigned action, int64_t now) {
    const bool resume = waiting_ && action == 2;
    if (role != 0) return std::nullopt;
    if (action == 41 && waiting_) return std::nullopt;
    if (action != 43) waiting_ = action == 41;
    const auto generation = generation_.load();
    if (!(generation & 1) || resume) return std::nullopt;
    switch (action) {
      case 1: return Cue{Sound::think, generation, now};
      case 2: return Cue{Sound::work, generation, now};
      case 41: return Cue{Sound::wait, generation, now};
      case 3: return Cue{Sound::complete, generation, now};
      default: return std::nullopt;
    }
  }

  // Called under the playback owner lock, as is presented().
  void disconnect() { waiting_ = false; generation_.fetch_add(2); }

  std::optional<Cue> button(int64_t now) const {
    const auto gen = generation_.load();
    if (!(gen & 1)) return std::nullopt;
    return Cue{Sound::button, gen, now};
  }

  static constexpr int64_t amp_settle_us = 180000;
  bool ready(Cue cue, int64_t enabled_at, int64_t now) const {
    return admit(cue, now) && enabled_at >= cue.posted_us && now >= enabled_at && now - enabled_at >= amp_settle_us;
  }

  bool audible(Cue cue) const { return (cue.generation & 1) && generation_.load() == cue.generation; }
  bool admit(Cue cue, int64_t now) const {
    return cue.posted_us >= 0 && now >= cue.posted_us && now - cue.posted_us < 300000 && audible(cue);
  }

 private:
  bool waiting_{};
  std::atomic<uint32_t> generation_{};
};

inline constexpr int default_level = 4, max_level = 7;
constexpr int gain_db(int level) { return (level - max_level) * 4; }
inline constexpr unsigned sample_rate = 16000, block_frames = 128;
} // namespace round_audio
