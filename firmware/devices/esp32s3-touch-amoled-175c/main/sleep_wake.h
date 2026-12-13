#pragma once

#include "touch_gesture.h"
#include "pixel_shift.h"
#include "frame_region.h"
#include "display_policy.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>

namespace vp8_daily {
constexpr unsigned sleep_start_index = 5, sleep_loop_index = 6, sleep_end_index = 7;
constexpr std::array<uint16_t, 3> sleep_actions{78, 79, 80};


// Producer and display own separate counters. Keep the previous DMA cost and
// the last presentation as the pacing anchor when recycling display metrics.
struct SleepWindow {
  unsigned frames{};
  bool rewind(unsigned &prepared) const {
    if (!frames || prepared != frames) return false;
    prepared = 0;
    return true;
  }
  void rebase(unsigned &shown, int64_t &first, int64_t last, uint32_t *cost) const {
    if (!frames || shown != frames) return;
    cost[0] = cost[shown - 1];
    shown = 1;
    first = last;
  }
};

// Only the deadline predictor excludes time spent polling during transfer.
// Preserve measured wall times for telemetry, including slow I2C transactions.
struct SleepTransferEstimate {
  unsigned us{};
  void observe(unsigned elapsed, unsigned input) {
    if (input >= elapsed) return;
    const unsigned sample = elapsed - input;
    if (!us) { us = sample; return; }
    // Bound a single outlier's influence to 2 ms in either direction.
    const auto delta = std::clamp<int64_t>(int64_t(sample) - us, -8000, 8000);
    us = unsigned(int64_t(us) + delta / 4);
  }
};

struct SleepPeak {
  unsigned frame{}, decode{}, convert{}, present{}, prepare{}, wait{}, input{}, poll_frame{}, cancel_input{};
};
struct FrameSummary {
  unsigned frames{}, ramp_gaps{}, p50{}, p95{}, maximum{}, long_gaps{};
  unsigned decode_avg{}, convert_avg{}, present_avg{}, cancelled{};
  int64_t span{}, ramp_span{}, poll_max{};
  SleepPeak peak{};
};

// One inline presenter reuses the normal I420 copy-time array for sleep gaps.
// The caller flushes at each clip boundary, including the low-light loop.
struct SleepStats {
  unsigned samples{}, long_gaps{}, warm{}, longest{}, prepare_us{}, wait_us{}, input_us{};
  SleepPeak peak{};
  int64_t first{}, last{}, previous_poll{}, max_poll_gap{}, warm_span{};
  uint64_t decode{}, convert{}, display{};
  bool poll_due(int64_t now) const { return now - previous_poll >= 20000; }
  void poll(int64_t now) {
    if (previous_poll && now - previous_poll > max_poll_gap) {
      max_poll_gap = now - previous_poll;
      peak.poll_frame = samples + 1;
    }
    previous_poll = now;
  }
  void record(uint32_t *gaps, int64_t end, unsigned decoded, unsigned converted,
              unsigned presented, bool ramp) {
    if (!samples) first = end;
    else {
      const auto gap = end - last;
      gaps[samples - 1] = uint32_t(gap);
      if (gap > longest) {
        longest = unsigned(gap);
        peak = {samples + 1, decoded, converted, presented, prepare_us, wait_us, input_us, peak.poll_frame};
      }
      if (gap > 2000000 / 24) ++long_gaps;
      if (ramp) { ++warm; warm_span += gap; }
    }
    last = end;
    ++samples;
    decode += decoded;
    convert += converted;
    display += presented;
    prepare_us = wait_us = input_us = 0;
  }
  FrameSummary finish(uint32_t *gaps, bool cancelled) {
    if (!samples) return {};
    const unsigned n = samples - 1;
    std::sort(gaps, gaps + n);
    const auto p = [&](unsigned percentile) {
      return n ? unsigned(gaps[(n * percentile + 99) / 100 - 1]) : 0u;
    };
    FrameSummary summary{samples, warm, p(50), p(95), p(100), long_gaps,
                         unsigned(decode/samples), unsigned(convert/samples), unsigned(display/samples),
                         unsigned(cancelled), last - first, warm_span, max_poll_gap, peak};
    *this = {};
    return summary;
  }
};

// Approximate, independent counters for the USB maintenance task. No display lock.
struct SleepProgress {
  std::atomic<unsigned> active{}, polls{}, decoded{}, displayed{}, failures{};
  std::atomic<unsigned> entered_frames{}, wake_frames{}, wake_returns{};
  void presented(unsigned index) {
    if (index == sleep_start_index) entered_frames.fetch_add(1, std::memory_order_relaxed);
    if (index == sleep_loop_index) displayed.fetch_add(1, std::memory_order_relaxed);
    if (index == sleep_end_index) wake_frames.fetch_add(1, std::memory_order_relaxed);
  }
};
inline SleepProgress sleep_progress;

// The playback owner publishes one frame deadline. Maintenance can request
// cancellation even while the owner is inside the LCD or touch driver.
enum class SleepStep : unsigned { idle, setup, input, decode, convert, present, dma, cleanup };

class SleepGuard {
 public:
  static constexpr unsigned limit_ms = 2000;
  void begin(unsigned now) {
    state.store(pack(now, SleepStep::setup));
  }
  bool end(unsigned now) {
    poll(now);
    return !(state.exchange(0) & cancelled);
  }
  bool advance(SleepStep next, unsigned now) {
    // A slow call may have returned before the maintenance task ran.
    // Check the old deadline before the next input poll can replace it.
    poll(now);
    auto previous = state.load();
    if (previous & cancelled) return false;
    const auto started = next == SleepStep::input ? now : previous;
    return state.compare_exchange_strong(previous, pack(started, next));
  }
  unsigned snapshot() const { return state.load(); }
  static unsigned phase(unsigned value) { return (value >> 28) & 7u; }
  static unsigned age(unsigned value, unsigned now) {
    // A concurrent frame may have started just after the clock sample.
    const unsigned elapsed = (now - value) & time_mask;
    return phase(value) && elapsed <= time_mask / 2 ? elapsed : 0;
  }
  bool poll(unsigned now) {
    auto value = snapshot();
    if (age(value, now) < limit_ms || (value & cancelled)) return false;
    if (!state.compare_exchange_strong(value, value | cancelled)) return false;
    last.store(phase(value));
    timeouts.fetch_add(1);
    return true;
  }
  std::atomic<unsigned> timeouts{}, last{};
 private:
  static constexpr unsigned cancelled = 1u << 31, time_mask = (1u << 28) - 1;
  static unsigned pack(unsigned time, SleepStep step) {
    return (time & time_mask) | (unsigned(step) << 28);
  }
  std::atomic<unsigned> state{};
};
inline SleepGuard sleep_guard;

class AppearanceRamp {
 public:
  static constexpr int dim = 0, awake = 1000;
  static constexpr int64_t interval_us = 18000;
  static constexpr int64_t duration_us = 400000;

  void arm(int initial, int target) {
    initial_ = current_ = initial;
    target_ = target;
    started_at_ = -1;
    next_step_ = 0;
  }
  bool pending() const { return current_ != target_; }
  int64_t started_at() const { return started_at_; }

  int next(int64_t now) {
    if (!pending() || now < next_step_) return -1;
    if (started_at_ < 0) started_at_ = now;
    // Relative weights for both brightness and size, in either direction.
    constexpr std::array<uint8_t, 13> curve{3, 8, 15, 25, 36, 48, 60, 71, 81, 89, 95, 98, 100};
    const auto elapsed = now - started_at_;
    if (elapsed >= duration_us) return target_;
    const auto position = elapsed * int64_t(curve.size() - 1);
    const auto index = position / duration_us;
    const auto between = position % duration_us;
    const auto weight = curve[index] * (duration_us - between) + curve[index + 1] * between;
    const auto level = initial_ + (target_ - initial_) * weight / (100 * duration_us);
    return level == current_ ? -1 : int(level);
  }

  void sent(int64_t now, int level, bool ok) {
    next_step_ = now + interval_us;
    if (ok) current_ = level;
  }

  static constexpr uint8_t brightness(int level, uint8_t normal) {
    return sleep_brightness + (normal - sleep_brightness) * level / awake;
  }

 private:
  int initial_ = awake, current_ = awake, target_ = awake;
  int64_t started_at_ = -1;
  int64_t next_step_{};
};

class SleepScale {
 public:
  static constexpr int native_side = 400;
  static constexpr int dim_side = 384;

  static constexpr int side_for(int level) {
    return dim_side + 2 * (((native_side - dim_side) / 2 * level + AppearanceRamp::awake / 2) /
                           AppearanceRamp::awake);
  }

  void prepare(int visible) {
    if (visible_ == visible) return;
    visible_ = visible;
    for (int i = 0; i < visible_ / 2; ++i) {
      map_[i] = (2 * i + 1) * native_side / (2 * visible_);
      map_[visible_ - 1 - i] = native_side - 1 - map_[i];
    }
  }

  static PixelOffset recenter(PixelOffset pos, int level) {
    const int weight = AppearanceRamp::awake - level;
    return {pos.x * weight / AppearanceRamp::awake, pos.y * weight / AppearanceRamp::awake};
  }

  // Invert the same monotone map used by row(). The tile window adds one
  // pixel on either side, while the actual source starts at coordinate 0.
  FrameRegion dim_window(FrameRegion window, PixelOffset shift) const {
    if (window == FrameRegion{} || visible_ != dim_side) return {};
    const auto edge = [&](int value, int delta) {
      const auto pos = std::lower_bound(map_.begin(), map_.begin() + visible_, value);
      return std::clamp(1 + (native_side - visible_) / 2 + delta + int(pos - map_.begin()), 1, 401);
    };
    FrameRegion out{edge(window.left, shift.x) & ~1, edge(window.top, shift.y) & ~1,
                    (edge(window.right - 2, shift.x) + 1) & ~1,
                    (edge(window.bottom - 2, shift.y) + 1) & ~1};
    return out.left < out.right && out.top < out.bottom ? out : FrameRegion{};
  }

  // Write only [start, start + count) in panel coordinates, tightly packed.
  void row(uint16_t *out, const uint16_t *pixels, int width, int native_border, int y,
           PixelOffset shift = {}, int start = 0, int count = 0) const {
    if (!count) count = width;
    const int border = native_border + (native_side - visible_) / 2;
    const int src = y - border - shift.y;
    const int left = border + shift.x;
    const int first = std::max(start, std::max(native_border, left));
    const int end = std::min(start + count, std::min(width - native_border, left + visible_));
    if (y < native_border || y >= width - native_border || src < 0 || src >= visible_ || first >= end) {
      std::fill_n(out, count, 0);
      return;
    }
    const auto *line = pixels + map_[src] * native_side;
    std::fill_n(out, first - start, 0);
    if (visible_ == dim_side) {
      // 400 -> 384 drops one source texel every 24 outputs. The first and
      // last runs are half-length. Use the exact map for clipped run starts.
      static_assert(native_side == 400 && dim_side == 384);
      int x = first;
      int until_skip = 24 - (x - left + 12) % 24;
      while (x < end) {
        const int n = std::min(until_skip, end - x);
        std::copy_n(line + map_[x - left], n, out + (x - start));
        x += n;
        until_skip = 24;
      }
    } else {
      for (int x = first; x < end; ++x) out[x - start] = line[map_[x - left]];
    }
    std::fill(out + (end - start), out + count, 0);
  }

 private:
  int visible_{};
  std::array<uint16_t, native_side> map_{};
};

inline constexpr bool sleep_playback(unsigned index) {
  return index >= sleep_start_index && index <= sleep_end_index;
}

inline bool sleeping(unsigned index) { return index == sleep_start_index || index == sleep_loop_index; }

// Only a local wake plays the exit clip. During that clip ordinary task arbitration resumes.
template<class Play, class TakeInput, class EndSleep>
Input play_sleep_cycle(Play play, TakeInput take_input, EndSleep end_sleep) {
  auto index = sleep_start_index;
  Input input;
  bool ok;
  for (;;) {
    ok = play(index, false);
    input = take_input();
    if (!ok || input != Input::none) break;
    index = sleep_loop_index;
  }
  end_sleep(input);
  if (input != Input::wake_touch && input != Input::wake_lift && input != Input::wake_voice) return input;
  if (!ok) return Input::none; // Already waking. Recover directly to idle on error.
  play(sleep_end_index, true);
  return take_input();
}

class Inactivity {
 public:
  void activity(int64_t now) {
    last_activity_ = now;
    preload_requested_ = false;
  }
  bool request_preload(int64_t now) {
    if (preload_requested_ || now - last_activity_ < 45000000) return false;
    preload_requested_ = true;
    return true;
  }
  bool due(int64_t now) const { return now - last_activity_ >= 60000000; }

 private:
  int64_t last_activity_{};
  bool preload_requested_{};
};

class WakeContact {
 public:
  enum class Result { pass, wake, swallow };
  void guard_lift(int64_t now) { lift_guard_until_ = now + 300000; }
  Result observe(bool sleeping, bool valid, bool pressed, int64_t now) {
    if (held_) {
      if (valid && !pressed) held_ = false;
      return Result::swallow;
    }
    if (!valid || !pressed) return Result::pass;
    if (now < lift_guard_until_) {
      held_ = true;
      return Result::swallow;
    }
    if (!sleeping) return Result::pass;
    held_ = true;
    return Result::wake;
  }

 private:
  bool held_{};
  int64_t lift_guard_until_{};
};
} // namespace vp8_daily
