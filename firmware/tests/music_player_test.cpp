#define PET_AUDIO_CUES 1
#include "focus_menu_ui.h"
#include "music_player.h"

#include <cassert>
#include <fstream>
#include <string>
#include <iterator>
#include <vector>

#if PET_RESOURCES && !PET_MUSIC_AB
static void test_continuous_music() {
  using namespace round_audio;
  using namespace vp8_daily;
  MusicPosition stopped;
  PlayerDisplay before{}, after{};
  stopped.skip(true);
  after.track = stopped.track;
  assert(!stopped.playing && after != before);

  std::array<uint8_t, 4*music_frames*2> raw{};
  for (size_t i=0; i<raw.size(); i+=2) raw[i+1] = 32;
  const auto song = [&](unsigned) { return MusicSource::original(raw); };
  for (bool cancel : {false,true}) {
    bool running = true, closed = false;
    unsigned writes = 0;
    const auto unexpected = [] { assert(false); return false; };
    const bool ok = play_output(8,[&]{ return running; },[](bool muted){assert(muted); return true;},
        [&](bool on){ assert(!on); closed = true; return true; },unexpected,unexpected,unexpected,
        [&]{ ++writes; running = !cancel; return cancel; },music_padding);
    assert(ok == cancel && closed && writes == (cancel ? 14u : 1u));
  }

  // Interrupt at every boundary of the optional tail, including before
  // the first extra write. A failed transport must not be retried here.
  enum class Stop { resume, exit, mute, io_error };
  for (auto stop : {Stop::resume, Stop::exit, Stop::mute, Stop::io_error}) {
    for (unsigned at = 0; at < 34; ++at) {
      MusicPosition pos;
      pos.session = 7;
      unsigned sent = 0;
      const bool ok = extend_music_silence(7, [&] {
        if (sent == at) {
          if (stop == Stop::resume) pos.toggle(4);
          if (stop == Stop::exit) pos.reset();
          if (stop == Stop::mute) pos.interrupt();
        }
        return pos;
      }, [&] { return sent++ != at; });
      assert(ok == (stop != Stop::io_error));
      assert(sent == at + (stop == Stop::io_error ? 1u : 0u));
    }
  }

  enum class Event { end, skip, pause, short_tail, fail_post, early_resume, mid_resume, late_resume,
                     exit, zero_volume, fail_tail, fail_mute, fail_zero, fail_gain, fail_restore };
  const auto check = [&](Event action) {
    MusicPosition pos;
    unsigned drain = 0, post = 0, prime = 0, attenuation = 0;
    pos.toggle(4);
    MusicPcm batch;
    unsigned writes = 0, zeros = 0, pauses = 0, mutes = 0, unmutes = 0, opens = 0, closes = 0;
    const auto active = [&] { return pos.playing && !pos.session; };
    const auto mute = [&](bool value) {
      if (value) ++mutes;
      else { ++unmutes; assert(!attenuation); }
      return true;
    };
    const auto stream = [&] {
      return stream_music(0,batch,[&]{return pos;},[&](unsigned track) {
          auto source = song(track);
          if (action == Event::short_tail) source.blocks = 3;
          return source;
        },
        [&](std::span<const int16_t> samples) {
          assert(++writes <= 6 && attenuation == 0);
          if (writes == 1 || (writes == 3 && action != Event::skip))
            assert(samples.front() == 0 && samples.back() == 8192);
          if (writes == 3 && action == Event::skip) assert(samples.front() == 8192 && !zeros);
          if (writes == 1 && action != Event::end) {
            if (action == Event::skip) pos.skip(true);
            else pos.pause();
          } else if (writes == 2 && action != Event::end) {
            const unsigned frames = (action == Event::skip || action == Event::short_tail) ? 128 : 256;
            assert(samples.size() == 2*frames && samples.front() == 8192 && samples.back() == 0);
            for (unsigned i = 0; i < frames; ++i) {
              assert(samples[2*i] == samples[2*i+1]);
              if (i) assert(samples[2*i] < samples[2*i-2]);
            }
            if (action == Event::fail_tail) return false;
          }
          return true;
        },
        [&](unsigned epoch,unsigned count,unsigned total) {
          if (pos.advance(epoch,count) && pos.block == total) { pos.pause(); ++pauses; }
        },
        [&] {
          ++zeros;
          assert(zeros < 400);
          if (zeros == 1 && action == Event::exit) pos.reset();
          if (zeros == 1 && action == Event::zero_volume) pos.interrupt();
          if ((zeros == 4 && action == Event::early_resume) ||
              (zeros == drain_blocks + 2 && action == Event::mid_resume) ||
              (zeros == 62 && (action == Event::late_resume || action == Event::fail_restore))) pos.toggle(4);
          return action != Event::fail_zero;
        },
        [&](bool value) {
          if (value) {
            assert(attenuation == 48);
            if (action == Event::fail_mute) return false;
          }
          return mute(value);
        },
        [&](unsigned db) {
          if (db) {
            assert(db == attenuation + 12 && db <= 48);
            if (db == 12 && mutes == 1 && action != Event::early_resume)
              assert(zeros == drain_blocks || action == Event::mid_resume);
            if (action == Event::fail_gain) return false;
          } else {
            assert(attenuation == (action == Event::mid_resume ? 24u : 48u));
            if (action == Event::fail_restore) return false;
          }
          attenuation = db;
          return true;
        });
    };
    const bool ok = play_output(8,active,mute,
        [&](bool on){ if (on) { assert(prime == 9 && mutes == 1); ++opens; } else ++closes; return true; },
        []{},[]{return true;},stream,[&] {
          if (!opens) { ++prime; return true; }
          if (!closes) { ++drain; return true; }
          ++post;
          return action != Event::fail_post;
        },music_padding);
    if (ok) {
      assert(drain == 9 && post == 4);
      assert(extend_music_silence(0, [&]{ return pos; }, [&] {
        assert(closes == 1);
        ++post;
        return true;
      }));
      assert(post == (pos.session ? 4u : 38u));
      if (action == Event::pause) {
        assert((zeros + drain)*8 == 616);
        assert((zeros + drain + post)*8 == 920);
      }
      if (action == Event::end) assert((zeros + drain + post)*8 == 496);
    }
    if (action == Event::fail_post) assert(post == 1 && drain == 9);
    if (action == Event::end) assert((zeros + drain)*8 == 192);
    assert(opens == 1 && closes == 1 && (!pos.playing || action == Event::fail_restore));
    assert(ok == (action != Event::fail_gain && action != Event::fail_restore && action != Event::fail_post && action != Event::fail_zero && action != Event::fail_tail && action != Event::fail_mute));
    if (action == Event::skip) assert(writes == 4 && pauses == 1 && pos.track == 1 && pos.block == 4);
    if (action == Event::end) assert(writes == 2 && pauses == 1 && zeros == quiet_blocks + muted_blocks);
    if (action == Event::pause) assert(writes == 2 && zeros == pause_blocks);
    if (action == Event::early_resume || action == Event::mid_resume || action == Event::late_resume)
      assert(pauses == 1 && unmutes == (action == Event::late_resume ? 2u : 1u));
    if (action == Event::exit || action == Event::zero_volume) assert(zeros == 1 && pos.session);
  };
  for (auto event : {Event::end, Event::skip, Event::pause, Event::short_tail, Event::fail_post, Event::early_resume, Event::mid_resume, Event::late_resume,
                     Event::exit, Event::zero_volume, Event::fail_tail, Event::fail_mute, Event::fail_zero, Event::fail_gain, Event::fail_restore})
    check(event);
}
#endif

int main(int argc, char **argv) {
  using namespace round_audio;
  using namespace vp8_daily;
#if PET_RESOURCES && !PET_MUSIC_AB
  test_continuous_music();
#endif
  MusicPosition state;
  state.toggle(2);
  const auto first = state.revision;
  assert(state.advance(first, 1) && state.block == 1);
  state.pause();
  assert(!state.advance(first, 1));
  state.toggle(2);
  assert(state.block == 1 && state.advance(state.revision, 1));
  state.pause();
  state.toggle(2);
  assert(state.block == 0 && state.playing);
  const unsigned old = state.revision;
  state.skip(true);
  assert(state.track == 1 && state.playing && !state.advance(old, 2));
  state.skip(false);
  state.reset();
  assert(state.track == 0 && state.block == 0 && !state.playing);

  std::array<uint8_t, music_block_bytes> encoded{};
  std::array<int16_t, music_frames*2> stereo{};
  encoded[3] = 0xf7;
  assert(decode_music_block(encoded, stereo));
  assert(stereo[0] == 0 && stereo[2] == 11 && stereo[4] == -19);
  encoded[2] = 89;
  assert(!decode_music_block(encoded, stereo));
  assert(!decode_music_block({}, stereo));

  state.skip(false);
  assert(state.track == music_tracks-1);
#if PET_RESOURCES && !PET_MUSIC_AB
  static_assert(music_tracks == 2);
  static_assert(playlist[0].pcm && playlist[0].song == 0 && playlist[0].title == U"林间");
  static_assert(playlist[1].pcm && playlist[1].song == 1 && playlist[1].title == U"晚风");
  assert(state.track == 1 && !state.playing);
  state.toggle(2);
  const auto previous = state.revision;
  state.skip(true);
  assert(state.track == 0 && state.playing && !state.advance(previous, 1));
  state.skip(false);
  assert(state.track == 1 && state.playing && state.block == 0);
  state.pause();
#else
  assert(playlist[state.track].song == 2);
#endif
  const auto shutdown = [](bool natural, int fail, bool initial_ok = true) {
    std::string calls;
    const auto call = [&](char operation) {
      calls += operation;
      return int(calls.size()) != fail;
    };
    const bool ok = finish_music_output(initial_ok, 2, [=] { return natural; }, [&] { return call('z'); },
                                        [&] { return call('m'); }, [&] { return call('c'); });
    assert(ok == (initial_ok && fail == 0));
    return calls;
  };
  assert(shutdown(true, 0) == "zzmzzzc");
  assert(shutdown(false, 0) == "mzzzc");
  assert(shutdown(false, 0, false) == "mc");
  assert(shutdown(true, 1) == "zmc");
  assert(shutdown(false, 1) == "mc");
  assert(shutdown(false, 2) == "mzc");
  assert(shutdown(false, 5) == "mzzzc");
  const auto run = [](char cancel, char fail) {
    std::string calls;
    bool active = true;
    const auto op = [&](char action) {
      calls += action;
      if (action == cancel) active = false;
      return action != fail;
    };
    const bool ok = play_output(2, [&]{ return active; }, [&](bool m){ return op(m ? 'm' : 'u'); },
        [&](bool on){ return op(on ? 'p' : 'c'); }, [&]{ op('s'); }, [&]{ return op('v'); },
        [&]{ return op('a'); }, [&]{ return op('z'); });
    assert(ok == !fail);
    assert(calls.back() == 'c');
    return calls;
  };
  assert(run(0,0) == "mpsvuazzmzzzc");
  assert(run('s',0) == "mpsmzzzc");
  assert(run('v',0) == "mpsvmzzzc");
  assert(run('a',0) == "mpsvuamzzzc");
  assert(run(0,'m') == "mmc");
  assert(run(0,'p') == "mpmc");
  assert(run(0,'v') == "mpsvmc");
  assert(run(0,'u') == "mpsvumc");
  assert(run(0,'a') == "mpsvuamc");
  assert(run(0,'z') == "mpsvuazmc");
  MusicPcm resumed;
  resumed.fill(-16000);
  fade_resume(resumed);
  assert(resumed[0] == 0 && resumed[1] == 0 && resumed[80] == -8000 && resumed[81] == -8000);
  assert(resumed[160] == -16000 && resumed.back() == -16000);
  const MusicSource silence{silent_music_block, silent_music_blocks};
  assert(silence.blocks * music_frames == 8 * 16000);
  for (unsigned at = 0; at < silence.blocks; ++at) {
    stereo.fill(-1);
    assert(decode_music_block(silence.block(at), stereo));
    assert(std::all_of(stereo.begin(), stereo.end(), [](int sample) { return sample == 0; }));
  }
  assert(silence.block(silence.blocks).empty());
  state.skip(true);
  assert(state.track == 0);

#if PET_RESOURCES
  assert(argc == 5);
  assert(!MusicSource::original(encoded).blocks);
#if PET_MUSIC_AB
  static_assert(music_tracks == 5);
  constexpr std::u32string_view titles[]{U"林间原声", U"林间压缩", U"晚风原声", U"晚风压缩", U"静音"};
  for (unsigned i = 0; i < music_tracks; ++i) {
    const auto &entry = playlist[state.track];
    assert(state.track == i && entry.title == titles[i] && entry.song == i/2);
    assert(entry.pcm == (i == 0 || i == 2));
    for (auto ch : entry.title) assert(focus_characters.find(ch) != std::u32string_view::npos);
    assert(!state.playing && state.block == 0);
    state.skip(true);
  }
  assert(!state.track);
#endif
#else
  static_assert(music_tracks == 3);
  assert(argc == 3);
#endif
  for (int file = 1; file <= 2; ++file) {
    std::ifstream input(argv[file], std::ios::binary);
    std::vector<uint8_t> data{std::istreambuf_iterator<char>(input), {}};
    assert(data.size() > 8 * 125 * music_block_bytes && data.size() % music_block_bytes == 0);
    int peak = 0;
    for (size_t at = 0; at < data.size(); at += music_block_bytes) {
      assert(decode_music_block(std::span(data).subspan(at, music_block_bytes), stereo));
      for (unsigned i = 0; i < music_frames; ++i) {
        assert(stereo[2*i] == stereo[2*i+1]);
        peak = std::max(peak, std::abs(int(stereo[2*i])));
      }
    }
    MusicPcm pcm;
    const MusicSource source{data, unsigned(data.size() / music_block_bytes)};
    for (unsigned at = 0; at < source.blocks; at += music_batch_blocks) {
      const unsigned count = decode_music_pcm(source, at, pcm);
      assert(count == std::min(2u, source.blocks - at));
      for (unsigned i = 0; i < count; ++i) {
        assert(decode_music_block(source.block(at+i), stereo));
        assert(std::equal(stereo.begin(), stereo.end(), pcm.begin() + i * stereo.size()));
      }
    }
    assert(decode_music_pcm(source, source.blocks - 1, pcm) == 1);
    assert(decode_music_pcm(source, source.blocks, pcm) == 0);
#if PET_RESOURCES
    std::ifstream original(argv[file+2], std::ios::binary);
    std::vector<uint8_t> bytes{std::istreambuf_iterator<char>(original), {}};
    const auto raw = MusicSource::original(bytes);
    assert(raw.blocks == source.blocks && raw.pcm16);
    const unsigned frames = file == 1 ? 133280 : 151200;
    assert(raw.blocks == (frames + music_frames - 1) / music_frames);
    for (unsigned at = 0; at < raw.blocks; ++at) {
      const unsigned count = decode_music_pcm(raw, at, pcm);
      assert(count == std::min(2u, raw.blocks - at));
      for (unsigned i = 0; i < count*music_frames; ++i) {
        const auto pos = at*music_frames + i;
        const auto value = int16_t(bytes[pos*2] | unsigned(bytes[pos*2+1])<<8);
        assert(pcm[2*i] == value && pcm[2*i+1] == value);
        if (pos >= frames) assert(value == 0);
      }
      assert(decode_music_block(source.block(at), stereo));
      assert(stereo[0] == pcm[0]); // Exact predictor at the start of each IMA block.
    }
    assert(!decode_music_pcm(raw, raw.blocks, pcm));
    assert(!decode_music_pcm({{}, 1, true}, 0, pcm));
#endif
    assert(peak > 5000 && peak < 30000);
    assert(std::abs(stereo.back()) <= 20);
  }

  for (bool network : {false, true}) for (bool audio : {false, true}) {
    unsigned players = 0;
    auto selection = FocusControl::pet;
    for (const auto icon : launcher_icons(network, audio)) {
      if (icon.control == FocusControl::none) continue;
      assert(icon.control == selection);
      selection = launcher_selection(selection, network, audio, FocusControl::next_icon);
      if (icon.control == FocusControl::music) ++players;
    }
    assert(players == unsigned(audio) && selection == FocusControl::pet);
  }
  FocusTouch touch;
  const auto select = [&](FocusBox hit) {
    const int x = focus_origin + hit.x + hit.w/2, y = focus_origin + hit.y + hit.h/2;
    touch.observe(FocusPage::music, true, false, x, y);
    touch.observe(FocusPage::music, true, true, x, y);
    return touch.observe(FocusPage::music, true, false, x, y);
  };
  assert(select(track_previous) == FocusControl::track_previous);
  assert(select(track_next) == FocusControl::track_next);
  assert(select(track_toggle) == FocusControl::track_toggle);
  assert(select(volume_back) == FocusControl::back);
  std::vector<uint16_t> pixels(focus_canvas * focus_canvas);
  FocusCanvas screen(pixels.data());
  screen.draw(FocusPage::music, 0, false, true, 6, FocusControl::music, {1, 3, 9, 72, true});
#if PET_RESOURCES
  const auto second = pixels;
  screen.draw(FocusPage::music, 0, false, true, 6, FocusControl::music, {0, 3, 9, 72, true});
  assert(!std::equal(pixels.begin()+142*focus_canvas, pixels.begin()+166*focus_canvas,
                     second.begin()+142*focus_canvas));
#endif
  assert(pixels[178*focus_canvas + 97] != pixels[178*focus_canvas + 300]);
}
