#pragma once

#include <algorithm>
#include <cstdint>
#include <cstdlib>

namespace vp8_daily {

enum class AquariumTheme : uint8_t { reef, jelly, hunt, whale };
inline constexpr int aquarium_theme_count = 4;

template<class Theme,int Count>
class ThemeSelection {
 public:
  static constexpr int card_pitch = 120;
  static constexpr int full_side = 156, preview_side = 106;
  static constexpr int64_t motion_us = 180000;
  struct View { int side, shift; bool hints; };

  explicit ThemeSelection(Theme active = Theme(0)) : active_(active), shown_(active) {}
  Theme shown() const { return shown_; }
  bool open() const { return open_; }
  void begin(int64_t now) {
    zoom_from_ = view(now, 0).side;
    shown_ = active_;
    zoom_at_ = now;
    open_ = true;
  }
  void settle(int delta, int drag, int64_t now) {
    const int previous = int(shown_);
    const int next = std::clamp(previous + delta, 0, Count - 1);
    snap_from_ = view(now, drag).shift + (next - previous) * card_pitch;
    snap_at_ = now;
    shown_ = Theme(next);
  }
  void cancel(int64_t now) { shown_ = active_; close(now); }
  bool confirm(int64_t now) {
    if (!open_) return false;
    const bool changed = active_ != shown_;
    active_ = shown_;
    close(now);
    return changed;
  }
  View view(int64_t now, int drag) const {
    const int target = open_ ? preview_side : full_side;
    const int zoom = remaining(zoom_from_ - target, now - zoom_at_);
    if ((shown_ == Theme(0) && drag > 0) ||
        (shown_ == Theme(Count-1) && drag < 0)) drag /= 3;
    const int shift = open_ ? remaining(snap_from_, now - snap_at_) + drag : 0;
    return {target + zoom, shift, open_ && zoom <= 5};
  }
  bool moving(int64_t now) const {
    return now - zoom_at_ < motion_us || now - snap_at_ < motion_us;
  }

 private:
  static int remaining(int value, int64_t elapsed) {
    const int64_t t = motion_us - std::clamp(elapsed, int64_t{0}, motion_us);
    return int(value * t * t / (motion_us * motion_us));
  }
  void close(int64_t now) {
    if (!open_) return;
    zoom_from_ = view(now, 0).side;
    open_ = false;
    zoom_at_ = now;
    snap_from_ = 0;
  }
  Theme active_, shown_;
  bool open_{};
  int snap_from_{}, zoom_from_ = full_side;
  int64_t zoom_at_ = -motion_us, snap_at_ = -motion_us;
};

using AquariumSelection=ThemeSelection<AquariumTheme,aquarium_theme_count>;

class AquariumTouch {
 public:
  enum class Event { none, feed, open_picker, previous, next, settle, confirm };
  static constexpr int64_t hold_us = 650000;
  int x() const { return x_; }
  int y() const { return y_; }
  // The opening hold may flow into a swipe but its release never
  // confirms a choice. Only a new, centered tap can confirm.
  struct Swipe {
    bool down{}, opening{}, lost{}, moved{};
    int x{}, y{}, dx{}, peak{}, vertical{};
    int64_t start{}, last{}, reached{};
    void begin(int64_t now,int px,int py,bool held=false) {
      *this={};
      down=true;
      opening=held;
      x=px; y=py;
      last=start=now;
    }
    int offset() const {
      return moved && std::abs(dx)*4>=vertical*5 ? std::clamp(dx*6/13,-110,110) : 0;
    }
    int drag() const { return down ? offset() : 0; }
    Event observe(int64_t now,bool valid,bool pressed,int px,int py,int radius=125) {
      if (!valid) {
        if (!down || now-last<=65000) return Event::none;
        down=false;
        lost=true;
        return Event::settle;
      }
      if (lost) {
        if (!pressed) lost=false;
        return Event::none;
      }
      if (pressed) {
        if (!down) begin(now,px,py);
        last=now;
        dx=px-x;
        vertical=std::max(vertical,std::abs(py-y));
        moved|=vertical>13 || std::abs(dx)>13;
        if (std::abs(dx)>std::abs(peak) || (dx*peak<0 && std::abs(dx)>18)) {
          peak=dx;
          reached=now;
        }
        return Event::none;
      }
      if (!down) return Event::none;
      down=false;
      const int travel=std::abs(peak);
      const bool quick=reached-start<=145000 && now-start<=210000;
      const bool horizontal=travel*4>=vertical*5;
      // Ignore a little finger roll at lift, but respect a deliberate
      // return to the origin or a change of direction.
      if (travel>=(quick ? 26 : 38) && horizontal && dx*peak>0 &&
          std::abs(dx)>=std::max(16,travel-std::max(18,travel/3)))
        return peak<0 ? Event::next : Event::previous;
      if (moved) return Event::settle;
      const int rx=x-233, ry=y-233;
      if (!opening && now-start<400000 && rx*rx+ry*ry<=radius*radius) return Event::confirm;
      return Event::none;
    }
  };
  bool held() const { return down_ || !armed_ || swipe_.down || swipe_.lost; }
  int drag() const { return swipe_.down ? swipe_offset() : 0; }
  int swipe_offset() const { return swipe_.offset() ? std::clamp(swipe_.dx/3,-72,72) : 0; }

  Event observe(int64_t now, bool valid, bool pressed, int x, int y, bool selecting) {
    if (selecting) {
      x=std::clamp(x,0,465);
      y=std::clamp(y,0,465);
      if (valid && pressed && !swipe_.down && !swipe_.lost) {
        const int rx=x-233, ry=y-233;
        if (!armed_ || rx*rx+ry*ry>218*218) swipe_.lost=true;
      }
      const auto event=swipe_.observe(now,valid,pressed,x,y,160);
      if (valid && !pressed) armed_=true;
      return event;
    }
    if (!valid) {
      armed_ = down_ = false;
      return Event::none;
    }
    if (!pressed) {
      armed_ = true;
      if (!down_) return Event::none;
      down_ = false;
      return moved_ || now-began_>=hold_us ? Event::none : Event::feed;
    }
    if (!armed_) return Event::none;
    x = std::clamp(x, 0, 465);
    y = std::clamp(y, 0, 465);
    if (!down_) {
      const int rx = x - 233, ry = y - 233;
      if (rx * rx + ry * ry > 218 * 218) { armed_ = false; return Event::none; }
      x_ = x;
      y_ = y;
      began_ = now;
      dx_ = max_dy_ = 0;
      moved_ = false;
      down_ = true;
    }
    dx_ = x - x_;
    max_dy_ = std::max(max_dy_, std::abs(y - y_));
    moved_ |= std::abs(dx_) > 16 || max_dy_ > 16;
    if (!moved_ && now - began_ >= hold_us) {
      armed_ = down_ = false;
      swipe_.begin(now,x,y,true);
      return Event::open_picker;
    }
    return Event::none;
  }

 private:
  Swipe swipe_{};
  bool armed_{}, down_{}, moved_{};
  int x_{}, y_{}, dx_{}, max_dy_{};
  int64_t began_{};
};
} // namespace vp8_daily
