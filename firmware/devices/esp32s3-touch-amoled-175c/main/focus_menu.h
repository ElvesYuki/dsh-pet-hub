#pragma once

#include "display_policy.h"
#include "display_profile.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>

namespace vp8_daily {
class FocusTimer {
 public:
  static constexpr int seconds_per_session = 25 * 60;
  void start(int64_t now) {
    if (!active()) deadline_ = now + int64_t(seconds_per_session) * 1000000;
  }
  void cancel() { deadline_ = 0; }
  bool active() const { return deadline_ != 0; }
  bool expired(int64_t now) const { return active() && now >= deadline_; }
  bool take_completion(int64_t now) {
    if (!expired(now)) return false;
    cancel();
    return true;
  }
  int remaining(int64_t now) const {
    return !active() ? seconds_per_session : expired(now) ? 0 : int((deadline_ - now + 999999) / 1000000);
  }

 private:
  int64_t deadline_{};
};

enum class FocusPage { launcher, timer, volume, music, toys, spinner, aquarium, display, settings, brightness, night_shift, dark, schedule, timeout };
enum class FocusControl { none, pet, meal, focus, timer_button, network, volume, voice, music, chat, track_previous, track_toggle, track_next, companion, back, previous_icon, next_icon, toys, spinner, aquarium, settings, display, always_on, off_30, off_60, off_120,
  brightness, night_shift, dark, schedule, timeout, day_slider, night_slider, warmth_slider,
  mode_off, mode_on, mode_auto, auto_toggle, start_minus, start_plus, end_minus, end_plus };

struct FocusBox {
  int x, y, w, h;
  constexpr bool contains(int px, int py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};

constexpr int focus_canvas = 400, focus_origin = 33;
constexpr std::array display_choices{FocusControl::always_on, FocusControl::off_30,
                                     FocusControl::off_60, FocusControl::off_120};
constexpr FocusBox display_option(int i) { return {70 + 136 * (i % 2), 106 + 86 * (i / 2), 124, 72}; }
constexpr FocusBox volume_back{116, 311, 168, 52};

constexpr std::array display_pages{FocusPage::brightness, FocusPage::night_shift, FocusPage::dark,
                                   FocusPage::schedule, FocusPage::timeout};
constexpr std::array display_items{FocusControl::brightness, FocusControl::night_shift, FocusControl::dark,
                                   FocusControl::schedule, FocusControl::timeout};
constexpr std::array modes{FocusControl::mode_off, FocusControl::mode_on, FocusControl::mode_auto};
constexpr std::array times{FocusControl::start_minus, FocusControl::start_plus,
                           FocusControl::end_minus, FocusControl::end_plus};
constexpr FocusBox time_button(int i) { return {54 + 232*(i%2), 139 + 70*(i/2), 60, 56}; }
constexpr FocusBox auto_button{90, 71, 220, 56};
constexpr FocusBox mode_button(int i, bool dark) { return {48 + 104*i, dark ? 149 : 91, 96, 64}; }
constexpr FocusBox slider_box(bool upper) { return {57, upper ? 115 : 219, 286, 54}; }
constexpr bool slider(FocusControl c) {
  return c == FocusControl::day_slider || c == FocusControl::night_slider || c == FocusControl::warmth_slider;
}
constexpr bool adjustable(FocusPage p) { return p == FocusPage::brightness || p == FocusPage::night_shift; }

struct DisplayEditor {
  DisplayProfile draft;
  FocusControl active{FocusControl::day_slider};
  int64_t preview_until{};
  uint8_t &amount() {
    if (active == FocusControl::warmth_slider) return draft.warmth;
    return active == FocusControl::night_slider ? draft.night : draft.day;
  }
  void drag(FocusControl c, int x, int64_t now) {
    active = c;
    const int min = c == FocusControl::warmth_slider ? 0 : 1;
    amount() = min + (std::clamp(x - 70, 0, 260) * (100-min) + 130) / 260;
    preview_until = now + 1500000;
  }
  void step(int delta, int64_t now) {
    amount() = std::clamp(amount() + delta, active == FocusControl::warmth_slider ? 0 : 1, 100);
    preview_until = now + 1500000;
  }
  void restore(const DisplayProfile &saved) {
    draft = saved;
    preview_until = 0;
  }
  bool select(FocusPage page, FocusControl c) {
    if (c == FocusControl::none) return false;
    if (page == FocusPage::schedule) {
      if (c == FocusControl::auto_toggle) draft.automatic ^= 1;
      else {
        const auto choice = std::find(times.begin(), times.end(), c);
        if (choice == times.end()) return false;
        const int index = choice - times.begin();
        draft.adjust_time(index < 2, index%2 ? 1 : -1);
      }
    } else if (page == FocusPage::night_shift || page == FocusPage::dark) {
      const auto choice = std::find(modes.begin(), modes.end(), c);
      if (choice == modes.end()) return false;
      (page == FocusPage::dark ? draft.dark : draft.shift) = DisplayMode(choice - modes.begin());
    } else return false;
    preview_until = 0;
    return true;
  }
};

constexpr FocusBox voice_pad{116, 288, 168, 52};

class VoiceTouch {
 public:
  enum class Event { none, begin, release, cancel };
  Event observe(bool valid, bool pressed, int x, int y) {
    const bool was_held = held_;
    if (!valid || !pressed) {
      held_ = false;
      armed_ = valid;
      return was_held ? (valid ? Event::release : Event::cancel) : Event::none;
    }
    const bool inside = voice_pad.contains(x - focus_origin, y - focus_origin);
    if (armed_) {
      armed_ = false;
      held_ = inside;
      if (held_) return Event::begin;
    } else if (held_ && !inside) {
      held_ = false;
      return Event::cancel;
    }
    return Event::none;
  }

 private:
  bool armed_{}, held_{};
};

struct LauncherIcon {
  FocusControl control{};
  int x{}, y{};
  static constexpr int radius = 60;
  int hit_radius = radius;
  constexpr bool contains(int px, int py) const {
    const int dx = px - x, dy = py - y;
    return dx * dx + dy * dy <= hit_radius * hit_radius;
  }
};

#if PET_FEEDING
constexpr bool has_meal = true;
#else
constexpr bool has_meal = false;
#endif

#if PET_AUDIO_CUES
constexpr bool has_voice = true;
#else
constexpr bool has_voice = false;
#endif

constexpr unsigned humming_index = 10;
constexpr unsigned humming_action = 93;
constexpr FocusBox song_card{88, 291, 224, 62};
constexpr bool fold_player(bool playing, bool held, bool explicit_fold, int64_t quiet_us) {
  return playing && !held && (explicit_fold || quiet_us >= 2500000);
}
constexpr FocusBox companion_button{155, 54, 90, 86};
constexpr FocusBox track_previous{65, 216, 72, 70}, track_toggle{155, 204, 90, 92},
                   track_next{263, 216, 72, 70};

struct PlayerDisplay {
  unsigned track{}, elapsed{}, duration{}, progress{};
  bool playing{};
  bool operator==(const PlayerDisplay &) const = default;
};

using LauncherIcons = std::array<LauncherIcon, 9>;

// Full-screen toys own their touches. The unused menu recognizer still
// waits for an initial release and must not keep resetting the BOOT key.
constexpr bool toy_surface(FocusPage page) {
  return page == FocusPage::aquarium || page == FocusPage::spinner;
}

constexpr bool honeycomb(FocusPage page) {
  return page == FocusPage::launcher || page == FocusPage::toys || page == FocusPage::settings || page == FocusPage::display;
}

constexpr FocusPage menu_parent(FocusPage page) {
#if PET_AQUARIUM
  if (page == FocusPage::spinner || page == FocusPage::aquarium) return FocusPage::toys;
  for (auto child : display_pages) if (page == child) return FocusPage::display;
  if (page == FocusPage::display || page == FocusPage::volume) return FocusPage::settings;
#else
  (void)page;
#endif
  return FocusPage::launcher;
}

constexpr LauncherIcons launcher_icons(bool has_network, bool has_audio,
                                       [[maybe_unused]] FocusPage page = FocusPage::launcher) {
  using enum FocusControl;
#if PET_AQUARIUM
  LauncherIcons icons{};
  std::size_t count = 0;
  const auto add = [&](FocusControl control, int x, int y, int r) { icons[count++] = {control, x, y, r}; };
  if (page == FocusPage::toys)
    return {{{aquarium, 132, 154, 56}, {spinner, 268, 154, 56}, {back, 200, 277, 50}}};
  if (page == FocusPage::display) {
    return {{{brightness, 147, 104, 48}, {night_shift, 253, 104, 48}, {dark, 306, 200, 48},
             {schedule, 253, 296, 48}, {back, 147, 296, 48}, {timeout, 94, 200, 48}}};
  }
  if (page == FocusPage::settings) {
    const bool both = has_audio && has_network;
    add(display, 200, 102, 46);
    if (has_audio) add(volume, both ? 256 : 200, 200, 46);
    add(back, 200, 298, 46);
    if (has_network) add(network, both ? 144 : 200, 200, 46);
    return icons;
  }
  // The center stays fixed. Walk clockwise around the available outer cells.
  std::array<FocusControl, 7> ring{};
  int n = 0;
  if (has_voice && has_audio) ring[n++] = music;
  if (has_meal) ring[n++] = meal;
  ring[n++] = focus;
  ring[n++] = settings;
  if (has_voice && has_audio) ring[n++] = voice;
  ring[n++] = toys;
#if PET_CHAT_PREVIEW
  if (has_audio) ring[n++] = chat;
#endif
  add(pet, 200, 200, 55);
  // Regular polygons for 3–7 surrounding icons, precomputed for integer hit testing.
  constexpr int positions[5][7][2]{
    {{200,72},{311,264},{89,264}},
    {{200,72},{328,200},{200,328},{72,200}},
    {{125,96},{275,96},{322,240},{200,328},{78,240}},
    {{137,91},{263,91},{326,200},{263,309},{137,309},{74,200}},
    {{139,73},{261,73},{337,169},{310,288},{200,341},{90,288},{63,169}}
  };
  for (int i = 0; i < n; ++i) {
    const auto &pos = positions[n - 3][i];
    add(ring[i], pos[0], pos[1], 55);
  }
  return icons;
#else
  if (has_voice && has_audio) {
#if PET_CHAT_PREVIEW
    LauncherIcons icons{};
    std::size_t count = 0;
    const auto add = [&](FocusControl control, int x, int y) {
      icons[count++] = {control, x, y, 49};
    };
    add(pet, 200, 68);
    if (has_meal) add(meal, 303, 118);
    add(focus, 329, 229);
    add(volume, 257, 319);
    add(voice, 143, 319);
    if (has_network) add(network, 71, 229);
    add(chat, 97, 118);
    add(music, 200, 200);
    return icons;
#endif
    if (has_meal && has_network)
      return {{{pet,134,86}, {meal,266,86}, {focus,332,200}, {volume,266,314},
               {voice,134,314}, {network,68,200}, {music,200,200}}};
    if (has_meal || has_network)
      return {{{pet,134,86}, {has_meal ? meal : focus,266,86}, {has_meal ? focus : network,332,200},
               {volume,266,314}, {voice,134,314}, {music,68,200}}};
    return {{{pet,134,85}, {focus,266,85}, {music,200,200}, {voice,134,315}, {volume,266,315}}};
  }
  if constexpr (has_meal) {
    if (has_network && has_audio)
      return {{{pet, 134, 85}, {meal, 266, 85}, {focus, 200, 200}, {volume, 134, 315}, {network, 266, 315}}};
    if (has_network || has_audio)
      return {{{pet, 200, 85}, {meal, 134, 200}, {focus, 266, 200}, {has_audio ? volume : network, 200, 315}, {}}};
    return {{{pet, 200, 124}, {meal, 134, 239}, {focus, 266, 239}, {}, {}}};
  }
  if (has_network && has_audio)
    return {{{pet, 200, 85}, {focus, 134, 200}, {volume, 266, 200}, {network, 200, 315}, {}}};
  if (has_network || has_audio)
    return {{{pet, 200, 124}, {focus, 134, 239}, {has_audio ? volume : network, 266, 239}, {}, {}}};
  return {{{pet, 134, 200}, {focus, 266, 200}, {}, {}, {}}};
#endif
}

constexpr FocusControl launcher_selection(FocusControl current, bool network, bool audio,
                                         FocusControl direction = FocusControl::none,
                                         FocusPage page = FocusPage::launcher) {
  const auto icons = launcher_icons(network, audio, page);
  int count = 0;
  while (std::size_t(count) < icons.size() && icons[count].control != FocusControl::none) ++count;
  int index = 0;
  for (int i = 0; i < count; ++i)
    if (icons[i].control == current) index = i;
  if (direction == FocusControl::next_icon) index = (index + 1) % count;
  if (direction == FocusControl::previous_icon) index = (index + count - 1) % count;
  return icons[index].control;
}

constexpr FocusControl menu_confirmation(FocusPage page, FocusControl launcher_icon) {
  if (honeycomb(page)) return launcher_icon;
  return page == FocusPage::timer ? FocusControl::timer_button : FocusControl::none;
}

constexpr FocusBox timer_button{114, 314, 172, 52};
constexpr FocusBox desktop_focus{133, 374, 200, 64}; // physical screen coordinates

class DesktopFocusTouch {
 public:
  bool observe(bool active, bool valid, bool pressed, int x, int y, int64_t now) {
    if (!valid) return false;
    if (!pressed) {
      const bool open = captured_ && eligible_ && active && now - started_ <= 400000;
      *this = {};
      return open;
    }
    if (!down_) {
      captured_ = eligible_ = active && desktop_focus.contains(x, y);
      started_ = now;
      start_x_ = x;
      start_y_ = y;
    } else if (!desktop_focus.contains(x, y) || std::abs(x - start_x_) > 20 || std::abs(y - start_y_) > 20) {
      eligible_ = false;
    }
    down_ = true;
    return false;
  }
  bool captured() const { return captured_; }

 private:
  bool down_{}, captured_{}, eligible_{};
  int64_t started_{};
  int start_x_{}, start_y_{};
};

// Start disarmed so a key already held when the page opens is ignored.
class MenuBootKey {
 public:
  bool observe(bool down, int64_t now) {
    if (!sampled_ || down != raw_) {
      sampled_ = true;
      raw_ = down;
      changed_ = now;
    }
    if (now - changed_ < 35000) return false;
    if (!down && !armed_) { armed_ = true; return false; }
    if (!armed_ || stable_ == down) return false;
    stable_ = down;
    if (down) { started_ = changed_; return false; }
    return changed_ - started_ <= 650000;
  }
 private:
  bool sampled_{}, raw_{}, stable_{}, armed_{};
  int64_t changed_{}, started_{};
};

class FocusTouch {
 public:
  FocusControl captured_slider() const { return slider(target_) ? target_ : FocusControl::none; }
  bool held() const { return down_ || waiting_for_release_; }

  FocusControl observe(FocusPage page, bool valid, bool pressed, int x, int y, bool has_network = false, bool has_audio = false) {
    if (honeycomb(page) && down_ &&
        (network_at_press_ != has_network || audio_at_press_ != has_audio)) {
      target_ = swipe_ = FocusControl::none;
      swipe_eligible_ = false;
    }
    if (!valid) return FocusControl::none;
    if (!pressed) {
      const auto released = swipe_ == FocusControl::none ? target_ : swipe_;
      waiting_for_release_ = false;
      down_ = false;
      target_ = swipe_ = FocusControl::none;
      return released;
    }
    if (waiting_for_release_) return FocusControl::none;
    x -= focus_origin;
    y -= focus_origin;
    auto control = FocusControl::none;
    if (honeycomb(page)) {
      for (const auto &icon : launcher_icons(has_network, has_audio, page))
        if (icon.control != FocusControl::none && icon.contains(x, y)) control = icon.control;
    } else if (page == FocusPage::brightness || page == FocusPage::night_shift || page == FocusPage::dark) {
      if (volume_back.contains(x, y)) control = FocusControl::back;
      if (page == FocusPage::brightness) {
        if (slider_box(true).contains(x, y)) control = FocusControl::day_slider;
        if (slider_box(false).contains(x, y)) control = FocusControl::night_slider;
      } else {
        for (int i = 0; i < 3; ++i)
          if (mode_button(i, page == FocusPage::dark).contains(x, y)) control = modes[i];
        if (page == FocusPage::night_shift && slider_box(false).contains(x, y)) control = FocusControl::warmth_slider;
      }
    } else if (page == FocusPage::schedule) {
      if (volume_back.contains(x, y)) control = FocusControl::back;
      if (auto_button.contains(x, y)) control = FocusControl::auto_toggle;
      for (int i = 0; i < 4; ++i)
        if (time_button(i).contains(x, y)) control = times[i];
    } else if (page == FocusPage::timeout) {
      if (volume_back.contains(x, y)) control = FocusControl::back;
      for (int i = 0; i < int(display_choices.size()); ++i)
        if (display_option(i).contains(x, y)) control = display_choices[i];
    } else if (page == FocusPage::music) {
      if (volume_back.contains(x, y)) control = FocusControl::back;
#if PET_RESOURCES && PET_AUDIO_CUES && PET_AQUARIUM
      if (companion_button.contains(x, y)) control = FocusControl::companion;
#endif
      if (track_previous.contains(x, y)) control = FocusControl::track_previous;
      if (track_toggle.contains(x, y)) control = FocusControl::track_toggle;
      if (track_next.contains(x, y)) control = FocusControl::track_next;
    } else if (page == FocusPage::volume) {
      if (volume_back.contains(x, y)) control = FocusControl::back;
    } else if (page == FocusPage::timer && timer_button.contains(x, y)) {
      control = FocusControl::timer_button;
    }
    if (!down_) {
      target_ = control;
      network_at_press_ = has_network;
      audio_at_press_ = has_audio;
      start_x_ = x;
      start_y_ = y;
      swipe_eligible_ = honeycomb(page);
    } else {
      if (!slider(target_) && control != target_) target_ = FocusControl::none;
      if (swipe_eligible_) {
        if (std::abs(y - start_y_) > 30) {
          swipe_ = FocusControl::none;
          swipe_eligible_ = false;
        } else if (std::abs(x - start_x_) >= 50) {
          swipe_ = x < start_x_ ? FocusControl::next_icon : FocusControl::previous_icon;
          target_ = FocusControl::none;
        }
      }
    }
    down_ = true;
    return FocusControl::none;
  }

 private:
  bool waiting_for_release_ = true;
  bool down_ = false, network_at_press_{}, audio_at_press_{};
  bool swipe_eligible_{};
  int start_x_{}, start_y_{};
  FocusControl target_ = FocusControl::none, swipe_ = FocusControl::none;
};
} // namespace vp8_daily
