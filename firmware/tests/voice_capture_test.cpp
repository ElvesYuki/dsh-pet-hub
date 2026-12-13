#define PET_AUDIO_CUES 1
#define PET_FEEDING 1
#include "focus_menu_ui.h"
#include "voice_capture.h"
#include "voice_meter.h"

#include <array>
#include <cassert>
#include <cmath>
#include <vector>

using namespace vp8_daily;
using namespace round_audio;

int main() {
  VoiceCapture turn;
  const auto render = [](std::span<const int16_t> input, size_t chunk, bool silence = false) {
    std::vector<int16_t> result(2 * input.size(), -1);
    VoicePlayback playback;
    for (size_t i = 0; i < input.size();) {
      const size_t n = std::min(chunk, input.size()-i);
      const auto count = playback.render(input, std::span(result).subspan(i*2, n*2), silence);
      assert(count == n);
      i += count;
    }
    assert(!playback.render(input, result, silence));
    return result;
  };
  assert(render({},256).empty());
  for (size_t count : {1,2,79,128,255,256,257,64000}) {
    std::vector<int16_t> input(count);
    for (size_t i = 0; i < count; ++i) input[i] = i%11 < 5 ? -32768 : 32767;
    const auto output = render(input,256);
    assert(output == render(input,17));
    assert(!output.front() && !output.back());
    for (size_t i = 0; i < count; ++i) assert(output[2*i] == output[2*i+1]);
    assert(render(input,256,true) == std::vector<int16_t>(count*2));
    std::fill(input.begin(),input.end(),12000);
    assert(render(input,256) == std::vector<int16_t>(count*2));
  }
  const auto response = [&](int hz) {
    std::vector<int16_t> tone(16000);
    for (size_t i=0; i<tone.size(); ++i)
      tone[i] = int16_t(10000*std::sin(i*hz*2.0*3.141592653589793/16000));
    const auto filtered = render(tone,256);
    return double(measure_voice_level(filtered).rms) / measure_voice_level(tone).rms;
  };
  assert(response(20)<0.26 && response(1000)>0.95 && response(6000)<0.18);
  VoiceMeter meter;
  std::array<int16_t,256> captured{};
  for (int j = 0; j < 500; ++j) {
    for (int i = 0; i < 128; ++i) {
      captured[2*i] = j < 8 ? -32768 : j >= 492 ? 32767 : (i%2 ? -400 : 600);
      captured[2*i+1] = 32767;
    }
    meter.observe(captured);
    if (j == 4) assert(meter.head[0].count == 640 && !meter.tail()[0].count);
  }
  assert(meter.head[0].dc() == -32768 && meter.head[0].clipped == 1024);
  assert(meter.middle[0].dc() == 100 && meter.middle[0].ac_rms() == 500);
  assert(meter.middle[0].count == 64000-2048 && !meter.middle[0].clipped);
  assert(meter.middle[1].clipped == meter.middle[1].count && !meter.middle[1].ac_rms());
  assert(meter.tail()[0].dc() == 32767 && meter.tail()[0].clipped == 1024);
  turn.begin();
  assert(turn.advance(VoiceState::starting, VoiceState::recording));
  turn.release();
  assert(!turn.advance(VoiceState::recording, VoiceState::full));
  assert(turn.advance(VoiceState::released, VoiceState::playing));
  turn.cancel();
  turn.release();
  assert(!turn.advance(VoiceState::released, VoiceState::playing));
  turn.finish(false);
  assert(turn.state() == VoiceState::idle);
  turn.begin();
  assert(turn.advance(VoiceState::starting, VoiceState::recording));
  assert(turn.advance(VoiceState::recording, VoiceState::full));
  assert(!turn.expire(9999999) && turn.expire(10000000));
  turn.release();
  assert(turn.state() == VoiceState::cancelled);
  turn.finish(true);
  turn.begin();
  assert(turn.advance(VoiceState::starting, VoiceState::recording));
  assert(turn.advance(VoiceState::recording, VoiceState::full));
  turn.release();
  assert(!turn.expire(10000000) && turn.advance(VoiceState::released, VoiceState::playing));
  turn.finish(false);
  assert(turn.state() == VoiceState::failed);
  turn.begin();
  assert(turn.advance(VoiceState::starting, VoiceState::recording));
  assert(turn.state() == VoiceState::recording);

  assert(!VoiceCapture::capture_full(63999, 3999999));
  assert(VoiceCapture::capture_full(64000, 0) && VoiceCapture::capture_full(1, 4000000));
  turn.cancel();
  turn.finish(true);
  turn.begin();
  turn.release();
  assert(!turn.advance(VoiceState::starting, VoiceState::recording));

  const std::array<int16_t, 6> stereo{-32768, 1, 4, -6, 32767, 7};
  std::array<int16_t, 4> mono{0, 0, 0, -17};
  assert(VoiceCapture::append_left(mono, stereo) == 3);
  assert((mono == std::array<int16_t, 4>{-32768, 4, 32767, -17}));
  assert(VoiceCapture::append_left(std::span(mono).last(1), stereo) == 1 && mono.back() == -32768);

  const auto tone_gain = [](int hz) {
    std::array<int16_t, 2048> signal{};
    double source = 0, filtered = 0;
    for (size_t i = 0; i < signal.size(); ++i)
      signal[i] = int16_t(16000 * std::sin(i * hz * 2.0 * 3.141592653589793 / 16000));
    for (size_t i = 16; i < signal.size(); ++i) {
      const double sample = voice_playback_sample(signal, i);
      source += double(signal[i]) * signal[i];
      filtered += sample * sample;
    }
    return std::sqrt(filtered / source);
  };
  assert(tone_gain(1000) > 0.98 && tone_gain(3000) > 0.85);
  assert(tone_gain(6000) < 0.18 && tone_gain(7000) < 0.05);
  std::array<int16_t, 140> impulse{};
  impulse[127] = 1024;
  assert(voice_playback_sample(impulse, 127) == 5 && voice_playback_sample(impulse, 131) == 590);
  std::array<int16_t, 9> extremes{-32768, 32767, 32767, -32768, -32768, -32768, 32767, 32767, -32768};
  assert(voice_playback_sample(extremes, 8) == -32768);
  for (auto &sample : extremes) sample = int16_t(-1 - sample);
  assert(voice_playback_sample(extremes, 8) == 32767);

  assert(measure_voice_level({}).rms == 0);
  assert(measure_voice_level(std::array<int16_t, 4>{}).peak == 0);
  const auto mixed = measure_voice_level(std::array<int16_t, 2>{0, 1000});
  assert(mixed.rms == 707 && mixed.peak == 1000);
  const std::vector<int16_t> full_scale(VoiceCapture::capacity, -32768);
  const auto loud = measure_voice_level(full_scale);
  assert(loud.rms == 32768 && loud.peak == 32768);
  turn.begin();
  turn.release();
  assert(turn.advance(VoiceState::released, VoiceState::reference));
  turn.cancel();
  assert(!turn.advance(VoiceState::reference, VoiceState::playing));

  VoiceTouch touch;
  using E = VoiceTouch::Event;
  const int x = focus_origin + voice_pad.x + 20, y = focus_origin + voice_pad.y + 20;
  assert(touch.observe(true, true, x, y) == E::none);
  assert(touch.observe(true, false, x, y) == E::none);
  assert(touch.observe(true, true, x, y) == E::begin);
  assert(touch.observe(true, true, x, y) == E::none);
  assert(touch.observe(true, false, 0, 0) == E::release);
  assert(touch.observe(true, true, x, y) == E::begin);
  assert(touch.observe(false, false, 0, 0) == E::cancel);
  assert(touch.observe(true, true, x, y) == E::none);
  assert(touch.observe(true, false, 0, 0) == E::none);
  assert(touch.observe(true, true, x, y) == E::begin);
  assert(touch.observe(true, true, 1, 1) == E::cancel);
  assert(touch.observe(true, false, 0, 0) == E::none);

  for (bool network : {false, true}) for (bool audio : {false, true}) {
    auto selected = FocusControl::pet;
    unsigned voices = 0;
    const auto icons = launcher_icons(network, audio);
    for (const auto &icon : icons) {
      if (icon.control == FocusControl::none) continue;
      assert(selected == icon.control);
      selected = launcher_selection(selected, network, audio, FocusControl::next_icon);
      if (icon.control == FocusControl::voice) ++voices;
      for (const auto &other : icons) {
        if (other.control == FocusControl::none || other.control == icon.control) continue;
        const int dx = icon.x - other.x, dy = icon.y - other.y;
        assert(dx*dx + dy*dy > 4 * icon.radius * icon.radius);
      }
    }
    assert(voices == unsigned(audio) && selected == FocusControl::pet);
  }
  std::vector<uint16_t> full(400*400), stripes(400*400);
  FocusCanvas(full.data()).voice_hint(U"按住录音", false);
  for (int first = 0; first < 400; first += 8)
    FocusCanvas(stripes.data() + first*400, 400, first, 8).voice_hint(U"按住录音", false);
  assert(full == stripes && full[voice_pad.y*400 + 200] != 0);
}
