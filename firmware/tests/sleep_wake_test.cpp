#include "sleep_wake.h"
#include <cassert>
#include <vector>

namespace {
void test_sleep_guard() {
  using namespace vp8_daily;
  SleepGuard guard;
  assert(!guard.poll(5000));
  unsigned count = 0;
  for (const auto blocked : {SleepStep::setup, SleepStep::input, SleepStep::decode,
                             SleepStep::convert, SleepStep::present, SleepStep::dma, SleepStep::cleanup}) {
    // Cross both the packed clock boundary and the full 32-bit millisecond wrap.
    for (const unsigned start : {0u, (1u << 28) - 1000, UINT32_MAX - 1000}) {
      guard.begin(start);
      assert(guard.advance(blocked, start));
      assert(!guard.poll(start - 1)); // concurrent frame boundary
      assert(!guard.poll(start + 1999));
      assert(guard.poll(start + 2000));
      assert(!guard.poll(start + 15000));
      assert(!guard.advance(SleepStep::input, start + 15001));
      assert(guard.timeouts == ++count && guard.last == unsigned(blocked));
      assert(!guard.end(start + 15001));
      assert(!guard.poll(start + 20000));
    }
  }
  guard.begin(0);
  for (unsigned t = 0; t < 100000; t += 50) {
    assert(guard.advance(SleepStep::input, t));
    assert(guard.advance(SleepStep::decode, t + 3));
    assert(guard.advance(SleepStep::dma, t + 20));
    assert(!guard.poll(t + 49));
  }
  // Changing stages must not extend a stalled frame's deadline.
  assert(guard.advance(SleepStep::input, 100000));
  assert(guard.advance(SleepStep::convert, 101999));
  assert(guard.poll(102000));
  assert(!guard.end(102000));
  unsigned attempts = 0;
  auto event = play_sleep_cycle([&](unsigned index, bool) {
    ++attempts;
    return index == sleep_start_index;
  }, [&] { return attempts == 2 ? Input::open_menu : Input::none; },
     [](Input input) { assert(input == Input::open_menu); });
  assert(event == Input::open_menu && attempts == 2);
}

void test_sleep_transitions() {
  using namespace vp8_daily;
  static_assert(!sleep_playback(4) && !sleep_playback(8));
  static_assert(sleep_playback(5) && sleep_playback(6) && sleep_playback(7));
  SleepProgress counters;
  for (unsigned stage : {sleep_start_index, sleep_loop_index, sleep_end_index}) {
    counters.presented(stage);
    // With no maintenance poll, neither the next frame nor clip teardown
    // may erase a timeout, even across a wrapped millisecond clock.
    SleepGuard guard;
    constexpr unsigned start = UINT32_MAX - 250;
    guard.begin(start);
    assert(!guard.advance(SleepStep::input, start + 2000));
    assert(!guard.end(start + 2001) && guard.last == unsigned(SleepStep::setup));
    guard.begin(0);
    assert(guard.advance(SleepStep::input, 1));
    assert(guard.advance(SleepStep::dma, 10));
    assert(!guard.advance(SleepStep::input, 2001));
    assert(!guard.end(2002) && guard.last == unsigned(SleepStep::dma));
    guard.begin(3000);
    assert(guard.advance(SleepStep::cleanup, 3050));
    assert(!guard.end(5000) && guard.last == unsigned(SleepStep::cleanup));
    guard.begin(5100);
    assert(guard.advance(SleepStep::input, 5101));
    assert(guard.end(5199) && !guard.snapshot() && guard.timeouts == 3);
  }
  assert(counters.entered_frames == 1 && counters.displayed == 1 && counters.wake_frames == 1);
  for (auto failed : {sleep_start_index, sleep_loop_index, sleep_end_index}) {
    for (auto pending : {Input::none, Input::open_menu, Input::wake_external}) {
      unsigned stage = 0;
      const auto result = play_sleep_cycle([&](unsigned index, bool yield) {
        assert(index <= failed && yield == (index == sleep_end_index));
        stage = index;
        return index != failed;
      }, [&] {
        if (stage == failed) return pending;
        return stage == sleep_loop_index ? Input::wake_touch : Input::none;
      }, [](Input) {});
      assert(stage == failed && result == pending);
    }
  }
  for (auto wake : {Input::wake_touch, Input::wake_lift, Input::wake_voice}) {
    unsigned attempts = 0;
    const auto result = play_sleep_cycle([&](unsigned, bool) { ++attempts; return false; },
        [&] { return wake; }, [&](Input event) { assert(event == wake); });
    assert(result == Input::none && attempts == 1);
  }
}

void test_long_sleep() {
  using namespace vp8_daily;
  for (const unsigned frames : {2u, 241u, 1450u}) {
    SleepWindow window{frames};
    std::vector<uint32_t> cost(frames);
    unsigned prepared = 0, shown = 0;
    int64_t first = 0, last = 0;
    constexpr int64_t start = 5'000'000'000LL;
    for (unsigned i = 0; i < 24 * 60 * 60 * 24; ++i) {
      const bool wrap = window.rewind(prepared);
      assert(wrap == (i != 0 && i % frames == 0));
      assert(prepared == i % frames && shown < frames);
      if (shown) {
        assert(cost[shown - 1] == i - 1);
        assert(first + int64_t(shown) * 41667 == last + 41667);
      }
      ++prepared;
      last = start + int64_t(i) * 41667;
      if (!shown) first = last;
      cost[shown++] = i;
      window.rebase(shown, first, last, cost.data());
    }
  }
  unsigned normal = 241;
  assert(!SleepWindow{}.rewind(normal) && normal == 241);
  for (auto wake : {Input::wake_touch, Input::wake_lift, Input::open_menu, Input::wake_external}) {
    unsigned laps = 0, exits = 0;
    Input event = Input::none;
    const auto next = play_sleep_cycle([&](unsigned index, bool yield) {
      if (index == sleep_loop_index && ++laps == 10000) event = wake;
      if (index == sleep_end_index) { ++exits; assert(yield); }
      return true;
    }, [&] { auto input = event; event = Input::none; return input; },
       [&](Input input) { assert(input == wake); });
    const bool local = wake == Input::wake_touch || wake == Input::wake_lift;
    assert(exits == unsigned(local) && next == (local ? Input::none : wake));
  }
}

void test_drift() {
  using namespace vp8_daily;
  SleepDrift drift;
  int64_t now = 5000000000LL;
  drift.begin(now);
  int64_t last = now;
  PixelOffset previous{};
  bool east = false, west = false, north = false, south = false;
  for (int i = 0; i < 86400; ++i, now += 1000000) {
    const auto p = drift.sample(now);
    assert(p.x * p.x + p.y * p.y <= 24 * 24);
    if (p == previous) continue;
    assert(now - last >= 30000000 && now - last <= 60000000);
    assert(std::abs(previous.x - p.x) + std::abs(previous.y - p.y) == 1);
    east |= p.x == 24;
    west |= p.x == -24;
    north |= p.y == -24;
    south |= p.y == 24;
    assert(SleepScale::recenter(p, AppearanceRamp::dim) == p);
    assert(SleepScale::recenter(p, AppearanceRamp::awake) == PixelOffset{});
    previous = p;
    last = now;
  }
  assert(east && west && north && south);
  // First step of each new session, independent of the previous final position.
  const PixelOffset starts[]{{0, 1}, {-1, 0}, {0, -1}, {1, 0}};
  for (auto expected : starts) {
    drift.begin(now);
    assert(drift.sample(now) == PixelOffset{});
    now += 600000000;
    const auto step = drift.sample(now);
    assert(step == expected);
  }
}

void test_scale() {
  using vp8_daily::SleepScale;
  constexpr int width = 402;
  std::vector<uint16_t> pixels(400 * 400, 1);
  pixels.front() = 2;
  pixels.back() = 3;
  std::array<uint16_t, width> row;
  SleepScale scale;
  for (int side = 384; side <= 400; side += 2) {
    scale.prepare(side);
    const int border = 1 + (400 - side) / 2;
    for (int y = 0; y < width; ++y) {
      row.fill(UINT16_MAX);
      scale.row(row.data(), pixels.data(), width, 1, y);
      for (int x = 0; x < width; ++x) {
        if (x < border || x >= width - border || y < border || y >= width - border) assert(row[x] == 0);
        else if (x == border && y == border) assert(row[x] == 2);
        else if (x == width - border - 1 && y == width - border - 1) assert(row[x] == 3);
        else assert(row[x] == 1);
      }
    }
  }
  for (const auto offset : {vp8_daily::PixelOffset{24, 0}, {-24, 0}, {0, 24}, {0, -24}, {16, -17}, {-17, 16}}) {
    for (int side = 384; side <= 400; side += 2) {
      scale.prepare(side);
      const int border = (width - side) / 2;
      for (int y = 0; y < width; ++y) {
        row.fill(UINT16_MAX);
        scale.row(row.data(), pixels.data(), width, 1, y, offset);
        for (int x = 0; x < width; ++x) {
          const int sx = x - border - offset.x, sy = y - border - offset.y;
          if (x == 0 || x == 401 || y == 0 || y == 401 || sx < 0 || sx >= side || sy < 0 || sy >= side)
            assert(row[x] == 0);
          else assert(row[x] >= 1 && row[x] <= 3);
        }
      }
    }
  }
  std::fill(pixels.begin(), pixels.end(), 1);
  for (int i = 0; i < 400; ++i) pixels[i] = i;
  scale.prepare(384);
  scale.row(row.data(), pixels.data(), width, 1, 9);
  for (int x = 9; x < width - 9; ++x) {
    assert(row[x] + row[width - 1 - x] == 399);
    if (x > 9) assert(row[x] > row[x - 1]);
  }
}
} // namespace

int main() {
  using namespace vp8_daily;
  {
    SleepTransferEstimate estimate;
    estimate.observe(30000, 21000);
    assert(estimate.us == 9000);
    estimate.observe(50000, 0);
    assert(estimate.us == 11000);
    estimate.observe(500, 600);
    assert(estimate.us == 11000);
    estimate.observe(1000, 0);
    assert(estimate.us == 9000);
    estimate.observe(13000, 0);
    assert(estimate.us == 10000);
    SleepStats stats;
    uint32_t gaps[3]{};
    assert(!stats.finish(gaps, false).frames);
    stats.poll(10);
    assert(!stats.poll_due(20009) && stats.poll_due(20010));
    stats.poll(70010);
    stats.record(gaps, 10000, 20, 30, 40, true);
    stats.record(gaps, 50000, 10, 20, 30, true);
    stats.record(gaps, 150000, 10, 20, 30, false);
    stats.record(gaps, 180000, 20, 30, 40, false);
    const auto f = stats.finish(gaps, false);
    assert(f.frames == 4 && f.span == 170000 && f.p50 == 40000 && f.p95 == 100000);
    assert(f.ramp_gaps == 1 && f.ramp_span == 40000 && f.long_gaps == 1 && f.poll_max == 70000);
    assert(f.peak.frame == 3 && f.peak.poll_frame == 1 && f.peak.present == 30);
    assert(f.decode_avg == 15 && f.convert_avg == 25 && f.present_avg == 35);
    stats.record(gaps, 700000, 1, 2, 3, false);
    const auto single = stats.finish(gaps, true);
    assert(single.frames == 1 && single.cancelled && !single.span && !single.p95 && !single.poll_max);
  }
  Inactivity clock;
  clock.activity(3000000);
  assert(!clock.request_preload(47999999));
  assert(clock.request_preload(48000000));
  assert(!clock.request_preload(60000000));
  assert(!clock.due(62999999));
  assert(clock.due(63000000));
  clock.activity(64000000);
  assert(!clock.request_preload(108999999));
  assert(clock.request_preload(109000000));
  assert(!clock.request_preload(109000001));
  assert(!clock.due(65000000));
  assert(clock.due(124000000));

  WakeContact wake;
  using Result = WakeContact::Result;
  assert(wake.observe(false, true, true, 1000) == Result::pass);
  assert(wake.observe(true, false, true, 2000) == Result::pass);
  assert(wake.observe(true, true, false, 3000) == Result::pass);
  assert(wake.observe(true, true, true, 4000) == Result::wake);
  assert(wake.observe(false, false, false, 5000) == Result::swallow);
  assert(wake.observe(false, true, true, 6000) == Result::swallow);
  assert(wake.observe(false, true, false, 7000) == Result::swallow);
  assert(wake.observe(false, true, true, 8000) == Result::pass);
  assert(wake.observe(true, true, true, 9000) == Result::wake);
  assert(sleeping(sleep_start_index) && sleeping(sleep_loop_index) && !sleeping(sleep_end_index));

  AppearanceRamp fade;
  constexpr uint8_t normal = 153;
  constexpr int64_t begin = 15000;
  assert(fade.next(begin) == -1);
  fade.arm(AppearanceRamp::dim, AppearanceRamp::awake);
  auto previous = fade.next(begin);
  assert(AppearanceRamp::brightness(previous, normal) > sleep_brightness);
  assert(SleepScale::side_for(previous) == 384);
  fade.sent(begin, previous, true);
  assert(fade.next(begin + 5000) == -1);
  for (int64_t elapsed = AppearanceRamp::interval_us; elapsed < AppearanceRamp::duration_us;
       elapsed += AppearanceRamp::interval_us) {
    const auto now = begin + elapsed;
    const auto level = fade.next(now);
    assert(level > previous && level < AppearanceRamp::awake);
    assert(SleepScale::side_for(level) >= SleepScale::side_for(previous));
    fade.sent(now, level, true);
    previous = level;
  }
  const auto after = begin + AppearanceRamp::duration_us + AppearanceRamp::interval_us;
  assert(fade.pending() && fade.next(after) == AppearanceRamp::awake);
  fade.sent(after, AppearanceRamp::awake, true);
  assert(!fade.pending());
  assert(SleepScale::side_for(AppearanceRamp::awake) == 400);
  assert(AppearanceRamp::brightness(AppearanceRamp::awake, normal) == normal);

  fade.arm(AppearanceRamp::awake, AppearanceRamp::dim);
  const auto first_dim = fade.next(0);
  fade.sent(0, first_dim, true);
  const auto dimmed = fade.next(170000);
  assert(dimmed < first_dim && SleepScale::side_for(dimmed) < 400);
  fade.sent(170000, dimmed, true);
  assert(fade.next(AppearanceRamp::duration_us) == AppearanceRamp::dim);
  fade.sent(AppearanceRamp::duration_us, AppearanceRamp::dim, false);
  assert(fade.pending() && fade.next(AppearanceRamp::duration_us + 500) == -1);
  const auto retry = AppearanceRamp::duration_us + AppearanceRamp::interval_us;
  assert(fade.next(retry) == AppearanceRamp::dim);
  fade.sent(retry, AppearanceRamp::dim, true);
  assert(!fade.pending());

  fade.arm(dimmed, AppearanceRamp::awake);
  const auto reversed = fade.next(0);
  assert(reversed > dimmed && reversed < first_dim);
  test_sleep_guard();
  test_sleep_transitions();
  test_long_sleep();
  test_drift();
  test_scale();
}
