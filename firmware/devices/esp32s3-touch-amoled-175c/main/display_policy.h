#pragma once

#include <array>
#include <cstdint>

namespace vp8_daily {
constexpr int64_t minute_us = 60000000;
constexpr std::array<uint8_t, 4> off_minutes{0, 30, 60, 120};

struct DisplaySettings {
  uint8_t minutes{};

  static constexpr bool valid(unsigned value) {
    for (auto choice : off_minutes) if (choice == value) return true;
    return false;
  }
  template<class Save>
  bool select(uint8_t value, Save save) {
    if (!valid(value) || (minutes != value && !save(value))) return false;
    minutes = value;
    return true;
  }
  bool off_due(int64_t elapsed) const {
    return minutes && elapsed >= minutes * minute_us;
  }
};

constexpr uint8_t sleep_brightness = 24;
constexpr uint8_t sleeping_brightness(int64_t elapsed) {
  return elapsed >= 30 * minute_us ? 12 : elapsed >= 10 * minute_us ? 18 : sleep_brightness;
}

struct MenuIdle {
  int64_t last;
  uint8_t brightness(int64_t now, bool activity, uint8_t normal) {
    if (activity) last = now;
    return now - last >= minute_us ? 48 : normal;
  }
};

// Owned by the presenter. Only cache confirmed writes. A failed DISPOFF may
// already have taken effect, so force DISPON before the next visible frame.
class PanelPower {
 public:
  explicit PanelPower(uint8_t initial) : brightness_(initial) {}
  template<class Switch>
  bool enable(bool on, Switch send) {
    if (known_ && on == on_) return true;
    known_ = send(on);
    if (known_) {
      on_ = on;
      if (on) brightness_known_ = false;
    }
    return known_;
  }
  template<class Write>
  bool brightness(uint8_t value, Write write) {
    if (brightness_known_ && value == brightness_) return true;
    brightness_known_ = write(value);
    if (brightness_known_) brightness_ = value;
    return brightness_known_;
  }
 private:
  bool on_{true}, known_{true}, brightness_known_{true};
  uint8_t brightness_;
};
} // namespace vp8_daily
