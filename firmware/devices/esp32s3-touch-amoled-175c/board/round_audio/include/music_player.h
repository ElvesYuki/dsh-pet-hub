#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <string_view>

namespace round_audio {
constexpr unsigned music_frames = 128, music_block_bytes = 3 + music_frames / 2;
struct MusicEntry {
  unsigned song;
  bool pcm;
  std::u32string_view title;
};
inline constexpr MusicEntry playlist[]{
#if PET_MUSIC_AB
  {0, true, U"林间原声"}, {0, false, U"林间压缩"},
  {1, true, U"晚风原声"}, {1, false, U"晚风压缩"},
  {2, false, U"静音"}
#elif PET_RESOURCES
  {0, true, U"林间"}, {1, true, U"晚风"}
#else
  {0, false, U"林间"}, {1, false, U"晚风"}, {2, false, U"静音"}
#endif
};
constexpr unsigned music_tracks = std::size(playlist);
inline constexpr std::array<uint8_t, music_block_bytes> silent_music_block{};
constexpr unsigned silent_music_blocks = 8 * 16000 / music_frames;

// Drain the natural tail. After muting, enqueue more silence than the DMA ring can hold.
// Always attempt amplifier shutdown, including when a codec or I/O operation fails.
template<class Active, class WriteZero, class Mute, class Close>
bool finish_music_output(bool ok, unsigned dma_depth, Active active, WriteZero write_zero,
                         Mute mute, Close close) {
  for (unsigned i = 0; ok && i < dma_depth && active(); ++i) ok = write_zero();
  ok = mute() && ok; // Attempt mute even after a failed write.
  for (unsigned i = 0; ok && i <= dma_depth; ++i) ok = write_zero();
  const bool closed = close();
  return ok && closed;
}

struct OutputPadding {
  unsigned before_open{}, after_close{};
};
constexpr unsigned music_dma_depth = 8;
constexpr OutputPadding music_padding{music_dma_depth + 1, 4};

// The caller owns a single worker. No unmute until the amplifier has settled
// and its volume is restored. Even a partial startup must shut the PA down.
template<class Active, class Mute, class Power, class Settle, class Volume, class Stream, class Zero>
bool play_output(unsigned depth, Active active, Mute mute, Power power, Settle settle,
                 Volume volume, Stream stream, Zero zero, OutputPadding padding = {}) {
  if (!active()) return true;
  bool ok = mute(true);
  for (unsigned i = 0; ok && i < padding.before_open && active(); ++i)
    ok = zero();
  if (ok && active()) ok = power(true);
  if (ok && active()) settle();
  if (ok && active()) ok = volume();
  if (ok && active()) ok = mute(false);
  if (ok && active()) ok = stream();
  if (!finish_music_output(ok, depth, active, zero, [&] { return mute(true); }, [&] { return power(false); }))
    return false;
  for (unsigned i = 0; i < padding.after_close; ++i)
    if (!zero()) return false;
  return true;
}

inline void fade_resume(std::span<int16_t> stereo) {
  constexpr int fade = 80; // 5 ms at 16 kHz
  for (int i = 0; i < std::min<int>(fade, stereo.size()/2); ++i) {
    stereo[2*i] = int(stereo[2*i]) * i / fade;
    stereo[2*i+1] = int(stereo[2*i+1]) * i / fade;
  }
}

struct MusicSource {
  std::span<const uint8_t> bytes;
  unsigned blocks;
  bool pcm16{};
  static MusicSource original(std::span<const uint8_t> data) {
    constexpr size_t bytes_per_block = music_frames * 2;
    if (data.size() % bytes_per_block) return {};
    return {data, unsigned(data.size() / bytes_per_block), true};
  }
  // The silence track stores one independently decodable block for its entire duration.
  std::span<const uint8_t> block(unsigned index) const {
    if (pcm16 || index >= blocks) return {};
    const size_t offset = bytes.size() == music_block_bytes ? 0 : size_t(index) * music_block_bytes;
    return bytes.subspan(offset, music_block_bytes);
  }
};

struct MusicPosition {
  unsigned track{}, block{}, revision{};
  bool playing{};
  unsigned session{}; // Exit or mute invalidates even a rapid restart.

  void pause() { playing = false; ++revision; }
  void interrupt() { pause(); ++session; }
  void reset() { interrupt(); block = 0; }
  void toggle(unsigned blocks) {
    if (block >= blocks) block = 0;
    playing = !playing;
    ++revision;
  }
  void skip(bool forward) {
    track = (track + (forward ? 1 : music_tracks - 1)) % music_tracks;
    block = 0;
    ++revision;
  }
  bool advance(unsigned epoch, unsigned blocks) {
    if (!playing || epoch != revision) return false;
    block += blocks;
    return true;
  }
};

// The output guard has already closed the PA and written its first four
// blocks. Separate that edge from the end of active I2S writes by 304 ms.
template<class Read, class Zero>
bool extend_music_silence(unsigned session, Read read, Zero zero) {
  constexpr unsigned total_blocks = 38;
  for (unsigned i = music_padding.after_close; i < total_blocks; ++i) {
    const auto pos = read();
    if (pos.playing || pos.session != session) break;
    if (!zero()) return false;
  }
  return true;
}

// Each block starts with a signed little-endian sample and an IMA step index.
// Its remaining 127 samples are encoded low nibble first; the final high nibble is padding.
inline bool decode_music_block(std::span<const uint8_t> src, std::span<int16_t, music_frames * 2> stereo) {
  constexpr int steps[]{7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,
    55,60,66,73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,
    408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,
    2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,
    8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,22385,24623,27086,29794,32767};
  constexpr int adjustment[]{-1,-1,-1,-1,2,4,6,8};
  if (src.size() != music_block_bytes || src[2] > 88) return false;
  int sample = int16_t(src[0] | (unsigned(src[1]) << 8)), index = src[2];
  stereo[0] = stereo[1] = sample;
  for (unsigned i = 1; i < music_frames; ++i) {
    const int code = (src[3 + (i-1)/2] >> ((i-1)%2 * 4)) & 15;
    const int step = steps[index];
    const int delta = (step >> 3) + ((code & 4) ? step : 0) +
                      ((code & 2) ? step >> 1 : 0) + ((code & 1) ? step >> 2 : 0);
    sample = std::clamp(sample + ((code & 8) ? -delta : delta), -32768, 32767);
    index = std::clamp(index + adjustment[code & 7], 0, 88);
    stereo[2*i] = stereo[2*i+1] = int16_t(sample);
  }
  return true;
}
// Two blocks fit the worker's 25 ms I/O deadline at 16 kHz.
constexpr unsigned music_batch_blocks = 2;
using MusicPcm = std::array<int16_t, music_batch_blocks * music_frames * 2>;

inline unsigned decode_music_pcm(const MusicSource &source, unsigned at, MusicPcm &pcm) {
  if (at >= source.blocks) return 0;
  const unsigned count = std::min(music_batch_blocks, source.blocks - at);
  if (source.pcm16) {
    const size_t offset = size_t(at) * music_frames * 2;
    if (offset + count * music_frames * 2 > source.bytes.size()) return 0;
    for (unsigned i = 0; i < count * music_frames; ++i) {
      const auto *p = source.bytes.data() + offset + 2*i;
      pcm[2*i] = pcm[2*i+1] = int16_t(p[0] | (unsigned(p[1]) << 8));
    }
    return count;
  }
  for (unsigned i = 0; i < count; ++i) {
    auto stereo = std::span(pcm).subspan(i * music_frames * 2).first<music_frames * 2>();
    if (!decode_music_block(source.block(at + i), stereo)) return 0;
  }
  return count;
}

// 8 ms per block. Drain the ring before stepping the DAC down over silence.
constexpr unsigned drain_blocks = music_dma_depth + 1;
constexpr unsigned quiet_blocks = drain_blocks + 4;
constexpr unsigned muted_blocks = 2; // Natural end: 13 + 2 + 9 guard blocks.
constexpr unsigned pause_blocks = 68; // 544 ms to resume before the guard takes over.

inline void fade_end(std::span<int16_t> stereo) {
  const int last = int(stereo.size()/2) - 1;
  for (int i = 0; i <= last; ++i) {
    for (int channel = 0; channel < 2; ++channel)
      stereo[2*i+channel] = int(stereo[2*i+channel]) * (last-i) / last;
  }
}

// The same worker owns the amp across live skips. Read the latest command
// after every blocking write. Never hold the settings lock across an I/O call.
template<class Read, class Source, class Write, class Commit, class Zero, class Mute, class Attenuate>
bool stream_music(unsigned session, MusicPcm &pcm, Read read, Source source, Write write,
                  Commit commit, Zero zero, Mute mute, Attenuate attenuate) {
  MusicPosition last{};
  bool streaming = false;
  unsigned silence = 0;
  unsigned limit = pause_blocks;
  bool fade_in = true;
  for (;;) {
    const auto pos = read();
    if (pos.session != session) return true;
    if (streaming && (last.revision != pos.revision || !pos.playing)) {
      const auto old = source(last.track);
      limit = last.block >= old.blocks ? quiet_blocks + muted_blocks : pause_blocks;
      fade_in = !pos.playing || pos.track == last.track;
      if (last.block < old.blocks) {
        const auto count = decode_music_pcm(old, last.block, pcm);
        if (!count) return false;
        // Preserve the short live skip. Pauses use the full batch when available.
        const unsigned blocks = pos.playing ? 1 : count;
        auto tail = std::span(pcm).first(blocks * music_frames * 2);
        fade_end(tail);
        if (!write(tail)) return false;
      }
      streaming = false;
      continue;
    }
    if (!pos.playing) {
      fade_in = true;
      if (silence >= drain_blocks && silence < quiet_blocks &&
          !attenuate(12 * (silence - drain_blocks + 1))) return false;
      if (silence == quiet_blocks && !mute(true)) return false;
      if (silence >= limit) return true;
      if (!zero()) return false;
      ++silence;
      continue;
    }
    if (silence > drain_blocks && !attenuate(0)) return false;
    if (silence > quiet_blocks && !mute(false)) return false;
    silence = 0;
    const auto track = source(pos.track);
    const auto count = decode_music_pcm(track, pos.block, pcm);
    if (!count) return false;
    auto samples = std::span(pcm).first(count * music_frames * 2);
    if (fade_in) {
      const int frames = int(samples.size()/2);
      for (int i = 0; i < frames; ++i)
        for (int ch = 0; ch < 2; ++ch)
          samples[2*i+ch] = int(samples[2*i+ch]) * i / (frames-1);
      fade_in = false;
    }
    if (!write(samples)) return false;
    last = pos;
    last.block += count;
    streaming = true;
    commit(pos.revision, count, track.blocks);
  }
}
} // namespace round_audio
