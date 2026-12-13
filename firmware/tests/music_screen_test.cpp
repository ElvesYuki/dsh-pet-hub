#define PET_AQUARIUM 1
#define PET_AUDIO_CUES 1
#define PET_RESOURCES 1
#include "music_canvas.h"
#include <cassert>
#include <vector>

using namespace vp8_daily;
using Action = MusicScreen::Action;
using Style = MusicScreen::Style;

int main() {
  MusicScreen screen;
  int64_t now = 10000000;
  bool playing = true, available = true;
  auto sample = [&](bool down, int x = 233, int y = 233, bool valid = true) {
    return screen.observe(now, valid, down, x, y, playing, 0, 2, available);
  };
  auto swipe = [&](int x, int y) {
    sample(true);
    now += 90000;
    sample(true, x, y);
    now += 10000;
    return sample(false);
  };
  sample(false);
  now += 1999999;
  sample(false);
  assert(screen.picker.shown() == Style::disc);
  ++now;
  sample(false);
  assert(screen.picker.shown() == Style::pet);
  sample(true);
  now += 1999999;
  sample(true);
  assert(!screen.picker.open());
  ++now;
  sample(true);
  assert(screen.picker.open());
  assert(sample(false) == Action::none && screen.picker.open());
  assert(swipe(340, 233) == Action::none && screen.picker.shown() == Style::disc);
  sample(true);
  assert(sample(false) == Action::none && screen.picked && !screen.picker.open());
  now += 4000000;
  sample(false);
  assert(screen.picker.shown() == Style::disc);
  assert(swipe(125, 230) == Action::next);
  assert(swipe(335, 230) == Action::previous);
  assert(swipe(230, 100) == Action::none && screen.browsing);
  assert(swipe(230, 100) == Action::none && screen.cursor == 1);
  sample(true);
  assert(sample(false) == Action::select && !screen.browsing);
  assert(swipe(233, 330) == Action::exit);
  screen = MusicScreen{};
  sample(true);
  now += 80000;
  sample(true, 233, 233, false);
  now += 2200000;
  sample(true);
  assert(!screen.picker.open() && sample(false) == Action::none);
  sample(true);
  assert(sample(false) == Action::toggle);
  playing = false;
  sample(false);
  now += 3000000;
  sample(false);
  assert(screen.picker.shown() == Style::disc);
  available = false;
  playing = true;
  sample(false);
  now += 3000000;
  sample(false);
  assert(screen.picker.shown() == Style::disc);

  std::vector<uint16_t> frame(400 * 400), thumb(200 * 200);
  MusicCanvas canvas(frame.data());
  round_audio::MusicPosition pos{};
  pos.playing = true;
  canvas.draw(screen, now, pos, 100, 50, false, thumb.data(), false);
  assert(frame[171 * 400 + 200] != 0);
  screen.picker.begin(now);
  for (int i = 0; i < 35; ++i) {
    canvas.draw(screen, now, pos, 100, 50, true, thumb.data(), false);
    if (i == 15) screen.picker.settle(1, -60, now);
    now += 20000;
  }
  screen.picker.confirm(now);
  canvas.draw(screen, now, pos, 100, 50, true, thumb.data(), false);
  screen.browsing = true;
  canvas.draw(screen, now, pos, 100, 50, false, thumb.data(), false);
  assert(frame[200 * 400 + 85] != 0);
}
