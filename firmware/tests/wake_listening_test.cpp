#include "sleep_wake.h"
#include "wake_listening.h"

#include <array>
#include <cassert>

int main() {
  using namespace round_audio;
  WakeWindow window;
  assert(!window.ticket() && !window.take());
  assert(window.listen(true) && !window.listen(true));
  const auto before_pairing = window.ticket();
  assert(window.listen(false) && !window.detected(before_pairing));
  assert(window.listen(true) && !window.detected(before_pairing));
  const auto current = window.ticket();
  assert(current && current != before_pairing);
  assert(window.detected(current) && !window.ticket() && !window.detected(current));
  assert(window.take() && !window.take());
  assert(window.listen(true));
  assert(!window.detected(current));
  assert(window.detected(window.ticket()) && window.listen(false) && !window.take());

  WakePcm frames;
  assert(!frames.configure(0));
  assert(!frames.configure(WakePcm::limit + 1));
  assert(frames.configure(512));
  std::array<int16_t, 256> stereo{};
  for (int i = 0; i < 128; ++i) {
    stereo[2*i] = int16_t(i);
    stereo[2*i+1] = -1;
  }
  unsigned detections = 0;
  auto detect = [&](int16_t *pcm) {
    ++detections;
    for (unsigned i = 0; i < 512; ++i) assert(pcm[i] == int16_t(i % 128));
    return true;
  };
  assert(!frames.push(stereo, detect) && !frames.push(stereo, detect));
  frames.reset();
  assert(!frames.push(std::span(stereo).first(255), detect));
  for (int i = 0; i < 3; ++i) assert(!frames.push(stereo, detect));
  assert(detections == 0);
  assert(frames.push(stereo, detect) && detections == 1);

  using namespace vp8_daily;
  unsigned played = 0;
  const auto input = play_sleep_cycle([&](unsigned index, bool yield) {
    ++played;
    assert((played == 1 && index == sleep_start_index && !yield) ||
           (played == 2 && index == sleep_loop_index && !yield) ||
           (played == 3 && index == sleep_end_index && yield));
    return true;
  }, [&] {
    if (played == 2) return Input::wake_voice;
    if (played == 3) return Input::control_ready;
    return Input::none;
  }, [](Input value) { assert(value == Input::wake_voice); });
  assert(played == 3 && input == Input::control_ready);
}
