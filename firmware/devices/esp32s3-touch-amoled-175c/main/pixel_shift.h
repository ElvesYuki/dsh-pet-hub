#pragma once

#include <array>
#include <cstdint>

namespace vp8_daily {
struct PixelOffset {
  int x{}, y{};
  bool operator==(const PixelOffset &) const = default;
};

// Visit the whole square in alternating row directions, then retrace it.
// Start in the middle and reverse at the endpoints without jumping.
constexpr PixelOffset desktop_shift(int radius, int64_t now_us) {
  const int side = 2 * radius + 1;
  const int last = side * side - 1;
  const int phase = int((now_us / 60000000 + last / 2) % (2 * last));
  const int cell = phase <= last ? phase : 2 * last - phase;
  const int row = cell / side;
  const int col = cell % side;
  return {(row % 2 ? side - 1 - col : col) - radius, row - radius};
}

class SleepDrift {
 public:
  static constexpr int radius = 24;

  void begin(int64_t now_us) {
    // A long session can rotate many times. Keep the next entry independent.
    turn_ = entry_;
    entry_ = (entry_ + 1) % 4;
    point_ = {};
    target_ = 0;
    schedule(now_us);
  }

  PixelOffset sample(int64_t now_us) {
    // Never catch up missed ticks in a burst after a stall.
    if (now_us >= next_) {
      const auto goal = path[target_];
      if (point_.x != goal.x) point_.x += goal.x > point_.x ? 1 : -1;
      else point_.y += goal.y > point_.y ? 1 : -1;
      if (point_ == goal && ++target_ == path.size()) {
        target_ = 0;
        turn_ = (turn_ + 1) % 4;
      }
      schedule(now_us);
    }
    return offset();
  }

  PixelOffset offset() const {
    auto p = point_;
    for (unsigned i = 0; i < turn_; ++i) p = {-p.y, p.x};
    return p;
  }

 private:
  // Axis-aligned legs within the disk. Return to the origin before rotating.
  static constexpr std::array<PixelOffset, 11> path{{
    {8,0}, {8,-6}, {16,-6}, {16,0}, {radius,0}, {19,0},
    {19,12}, {5,12}, {5,18}, {0,18}, {0,0}
  }};
  void schedule(int64_t now_us) {
    interval_ = (interval_ + 13) % 31;
    next_ = now_us + (30 + interval_) * 1000000LL;
  }
  PixelOffset point_{};
  int64_t next_{};
  unsigned target_{}, turn_{}, entry_{}, interval_{};
};
} // namespace vp8_daily
