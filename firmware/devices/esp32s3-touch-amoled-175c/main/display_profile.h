#pragma once

#include <algorithm>
#include <array>
#include <cstdint>

namespace vp8_daily {
enum class DisplayMode : uint8_t { off, on, automatic };
struct ScreenTone {
  int warmth{};
  bool dark{};
  bool operator==(const ScreenTone &) const = default;
};

// Wire format in pet_display/profile1. Times are quarter hours since midnight.
struct DisplayProfile {
  uint8_t day{100}, night{25}, automatic{1}, start{88}, end{28}, warmth{50};
  DisplayMode shift{}, dark{};
  bool operator==(const DisplayProfile &) const = default;
  bool valid() const {
    return day >= 1 && day <= 100 && night >= 1 && night <= 100 && automatic <= 1 &&
           start < 96 && end < 96 && start != end && warmth <= 100 &&
           shift <= DisplayMode::automatic && dark <= DisplayMode::automatic;
  }
  bool at_night(int minute) const {
    if (minute < 0 || minute >= 1440) return false;
    const int slot = minute / 15;
    return start < end ? slot >= start && slot < end : slot >= start || slot < end;
  }
  int percent(int minute) const { return automatic && at_night(minute) ? night : day; }
  ScreenTone tone(int minute) const {
    const auto enabled = [&](DisplayMode mode) {
      return mode == DisplayMode::on || (mode == DisplayMode::automatic && at_night(minute));
    };
    return {enabled(shift) ? warmth : 0, enabled(dark)};
  }
  void adjust_time(bool from, int delta) {
    auto &slot = from ? start : end;
    do { slot = (slot + delta + 96) % 96; } while (start == end);
  }
  template<class Save>
  bool commit(const DisplayProfile &next, Save save) {
    if (!next.valid() || (next != *this && !save(next))) return false;
    *this = next;
    return true;
  }
};
static_assert(sizeof(DisplayProfile) == 8);

constexpr uint8_t scaled_brightness(int base, int percent) {
  return base == 0 ? 0 : std::max(2, (base * percent + 50) / 100);
}

// Blend only the multiplier. A wake or sleep animation still owns its base level.
struct BrightnessScale {
  int from{100}, target{100};
  int64_t since{};
  int value(int64_t now) const {
    const auto elapsed = std::clamp<int64_t>(now - since, 0, 2000000);
    return from + (target - from) * elapsed / 2000000;
  }
  void set(int percent, int64_t now, bool immediate) {
    if (immediate || target != percent) {
      from = immediate ? percent : value(now);
      target = percent;
      since = now;
    }
  }
};

// Input and output are panel byte order. Keep source palettes in their original colors.
class ScreenFilter {
 public:
  void prepare(ScreenTone tone) {
    if (tone == tone_) return;
    tone_ = tone;
    const auto channel = [&](int v, int max, int attenuation) {
      // Soft knee: leave shadows intact and compress the top two thirds.
      if (tone.dark && v > max / 3) v -= (v - max / 3 + 1) / 2;
      return (v * (10000 - attenuation * tone.warmth) + 5000) / 10000;
    };
    const auto swap = [](uint16_t v) { return uint16_t(v << 8 | v >> 8); };
    for (int i = 0; i < 32; ++i) {
      red_[i] = swap(channel(i, 31, 0) << 11);
      blue_[i] = swap(channel(i, 31, 58));
    }
    for (int i = 0; i < 64; ++i) green_[i] = swap(channel(i, 63, 21) << 5);
  }
  bool active() const { return tone_.dark || tone_.warmth; }
  uint16_t map(unsigned p) const {
    return red_[(p >> 3) & 31] | green_[((p & 7) << 3) | (p >> 13)] | blue_[(p >> 8) & 31];
  }
  static uint16_t color(const ScreenFilter *active_filter, uint16_t p) {
    return active_filter ? active_filter->map(p) : p;
  }
  void apply(uint16_t *pixels, int count) const {
    if (!active()) return;
    for (int i = 0; i < count; ++i) pixels[i] = map(pixels[i]);
  }
 private:
  ScreenTone tone_{};
  uint16_t red_[32], green_[64], blue_[32];
};
} // namespace vp8_daily
