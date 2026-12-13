#pragma once

#include "aquarium_touch.h"

namespace vp8_daily {
class MusicScreen {
 public:
  enum class Style { disc, pet };
  enum class Action { none, toggle, previous, next, select, exit };
  using Picker = ThemeSelection<Style, 2>;
  Picker picker;
  bool browsing{};
  unsigned cursor{};
  bool picked{};
  static constexpr int64_t delay_us = 2000000;

  int drag() const { return picker.open() ? touch.drag() : 0; }
  bool held() const { return touch.down || touch.lost; }
  int progress(int64_t now) const {
    if (!touch.down || touch.moved || browsing || picker.open()) return 0;
    return int(std::clamp<int64_t>((now - touch.start - 300000) * 100 / 1700000, 0, 100));
  }

  Action observe(int64_t now, bool valid, bool pressed, int x, int y,
                 bool playing, unsigned track, unsigned count, bool pet_available) {
    using Event = AquariumTouch::Event;
    if (!playing || !valid || pressed || held() || browsing || picker.open()) {
      idle_since = -1;
    } else if (!picked && !auto_shown && pet_available) {
      if (idle_since < 0) idle_since = now;
      if (now - idle_since >= delay_us) {
        picker = Picker(Style::pet);
        auto_shown = true;
      }
    }
    if (valid && pressed && !touch.lost) last_y = y;
    const auto event = touch.observe(now, valid, pressed, x, y, picker.open() ? 133 : 233);
    if (picker.open()) {
      if (event == Event::confirm) {
        picker.confirm(now);
        picked = true;
      } else if (event == Event::previous || event == Event::next || event == Event::settle) {
        const int delta = event == Event::previous ? -1 : event == Event::next ? 1 : 0;
        picker.settle(delta, touch.offset(), now);
      }
      return Action::none;
    }
    if (valid && pressed && touch.down && !touch.moved && !browsing &&
        pet_available && now - touch.start >= delay_us) {
      touch.begin(now, x, y, true);
      picker.begin(now);
      return Action::none;
    }
    if (!valid || touch.lost || !count) return Action::none;
    const int dy = last_y - touch.y;
    const bool vertical = event == Event::settle && std::abs(dy) >= 40 &&
                          std::abs(dy) * 4 >= std::abs(touch.peak) * 5;
    if (browsing) {
      if (event == Event::previous) browsing = false;
      if (vertical) {
        if (dy < 0 && cursor + 1 < count) ++cursor;
        else if (dy > 0 && cursor) --cursor;
        else if (dy > 0) browsing = false;
      }
      if (event == Event::confirm && std::abs(touch.y - 233) <= 42) {
        browsing = false;
        return Action::select;
      }
      return Action::none;
    }
    if (vertical) {
      if (dy > 0) return Action::exit;
      browsing = true;
      cursor = track;
    }
    if (event == Event::next) return Action::next;
    if (event == Event::previous) return Action::previous;
    if (event == Event::confirm) return Action::toggle;
    return Action::none;
  }

 private:
  AquariumTouch::Swipe touch;
  int last_y{};
  int64_t idle_since = -1;
  bool auto_shown{};
};
} // namespace vp8_daily
