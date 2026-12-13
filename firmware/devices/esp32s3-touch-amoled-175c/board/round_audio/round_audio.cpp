#include "round_audio.h"
#include "music_level.h"
#include "audio_cue.h"
#include "voice_meter.h"
#if PET_VOICE_WAKE
#include "wake_listening.h"
#include "wake_model.h"
#endif

#include <algorithm>
#include <array>
#include <cstdio>
#include <span>
#include <mutex>

#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "driver/i2s_std.h"
#include "es8311_codec.h"
#include "es7210_adc.h"
#include "esp_heap_caps.h"

#include "esp_codec_dev_defaults.h"
#include "esp_timer.h"
#include "nvs_flash.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

#if PET_STORAGE_V2 && !PET_RESOURCES
#include "esp_partition.h"
#include "music_layout.h"
#include "pet_sha256.h"
#endif

extern "C" {
#if PET_RESOURCES
extern const uint8_t _binary_grove_pcm_start[], _binary_grove_pcm_end[];
extern const uint8_t _binary_breeze_pcm_start[], _binary_breeze_pcm_end[];
#endif
#if !PET_STORAGE_V2
extern const uint8_t _binary_grove_ima_start[], _binary_grove_ima_end[];
extern const uint8_t _binary_breeze_ima_start[], _binary_breeze_ima_end[];
#endif
extern const uint8_t _binary_think_pcm_start[], _binary_think_pcm_end[];
extern const uint8_t _binary_work_pcm_start[], _binary_work_pcm_end[];
extern const uint8_t _binary_button_pcm_start[], _binary_button_pcm_end[];
extern const uint8_t _binary_wait_pcm_start[], _binary_wait_pcm_end[];
extern const uint8_t _binary_complete_pcm_start[], _binary_complete_pcm_end[];
}

namespace round_audio {
namespace {
// 1.75C BSP 3.0.0. The amplifier is active high and held down by this worker.
constexpr gpio_num_t speaker_enable = GPIO_NUM_46;
constexpr unsigned dma_blocks = 8;
constexpr float microphone_gain_db = 24.0f; // Waveshare 1.75C spectrum analyzer ADC setting.
constexpr unsigned audio_priority = 4; // Short I/O bursts, below the display worker (5).
portMUX_TYPE overflow_lock = portMUX_INITIALIZER_UNLOCKED;
unsigned rx_overflows{};
unsigned dropped_blocks() {
  portENTER_CRITICAL(&overflow_lock);
  const unsigned count = rx_overflows;
  portEXIT_CRITICAL(&overflow_lock);
  return count;
}
bool IRAM_ATTR on_rx_overflow(i2s_chan_handle_t, i2s_event_data_t *, void *) {
  portENTER_CRITICAL_ISR(&overflow_lock);
  ++rx_overflows;
  portEXIT_CRITICAL_ISR(&overflow_lock);
  return false;
}

struct BlockTiming {
  int64_t previous{}, max_gap{};
  void complete() {
    const auto now = esp_timer_get_time();
    if (previous) max_gap = std::max(max_gap, now - previous);
    previous = now;
  }
};
constexpr uint32_t write_timeout_ms = 25;
CueGate gate;
std::mutex settings_lock;
// Flash commits serialize volume writers, never the PCM cursor.
std::mutex volume_lock;
constexpr char settings_space[] = "pet_audio", volume_key[] = "volume";
std::atomic<int> level{default_level};
std::atomic<bool> online{}, reserved{};
struct Request {
  Cue cue{};
  bool voice{}, compare{}, music{};
#if PET_CHAT_PREVIEW
  bool chat{};
#endif
};
VoiceCapture voice;
#if PET_CHAT_PREVIEW
ChatControl chat;
#endif
#if PET_VOICE_WAKE
WakeWindow wake_window;
WakePcm wake_pcm; // Only the audio worker reads or writes the PCM.
TaskHandle_t audio_task{};
#endif
std::atomic<unsigned> envelope{};
MusicPosition music; // Protected by settings_lock. Only the audio worker submits DMA blocks.
#if PET_MUSIC_AB
std::array<std::span<const uint8_t>, 2> tracks;
#elif PET_STORAGE_V2 && !PET_RESOURCES
// Read-only for the lifetime of the audio worker. Never serve an unverified copy.
static const uint8_t *songs;
static bool mount_music() {
  const auto *part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA,
      ESP_PARTITION_SUBTYPE_ANY, "pet_audio");
  if (!part || part->address != 0x1fb0000 || part->size != 320 * 1024) return false;
  // This partition sits above the bootloader's 24-bit cache mapping limit.
  auto *bytes = static_cast<uint8_t *>(heap_caps_malloc(song_bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (!bytes) return false;
  for (unsigned offset : {0u, 160u * 1024}) {
    unsigned at = 0;
    while (at < song_bytes) {
      const unsigned count = std::min(4096u, song_bytes - at);
      if (esp_partition_read(part, offset + at, bytes + at, count) != ESP_OK) break;
      at += count;
    }
    if (at != song_bytes) continue;
    pet::Sha256 sha;
    uint8_t digest[32];
    sha.update(bytes, song_bytes);
    sha.finish(digest);
    if (std::equal(std::begin(digest), std::end(digest), song_digest)) {
      songs = bytes;
      return true;
    }
  }
  heap_caps_free(bytes);
  return false;
}
#endif

MusicSource song(unsigned index) {
  if (index >= music_tracks) return {};
  const auto track = playlist[index].song;
#if PET_RESOURCES
  if (playlist[index].pcm) {
    if (track == 0) return MusicSource::original({_binary_grove_pcm_start, _binary_grove_pcm_end});
    return MusicSource::original({_binary_breeze_pcm_start, _binary_breeze_pcm_end});
  }
#endif
#if PET_RESOURCES && !PET_MUSIC_AB
  return {};
#else
#if PET_STORAGE_V2 && !PET_RESOURCES
  if (!songs && track < 2) return {{}, 0};
#endif
  std::span<const uint8_t> data;
  switch (track) {
#if PET_RESOURCES
    case 0: case 1: data = tracks[track]; break;
#elif PET_STORAGE_V2
    case 0: data = {songs, grove_bytes}; break;
    case 1: data = {songs + grove_bytes, song_bytes - grove_bytes}; break;
#else
    case 0: data = {_binary_grove_ima_start, _binary_grove_ima_end}; break;
    case 1: data = {_binary_breeze_ima_start, _binary_breeze_ima_end}; break;
#endif
    case 2: return {silent_music_block, silent_music_blocks};
    default: return {{}, 0};
  }
  return {data, unsigned(data.size() / music_block_bytes)};
#endif
}
static_assert(block_frames == music_frames);
int64_t compare_deadline{}; // Protected by settings_lock.
std::atomic<bool> comparing{};
StaticQueue_t storage{};
alignas(Request) uint8_t payload[sizeof(Request)]{};
QueueHandle_t requests{};

bool post(Request request) {
  if (xQueueSend(requests, &request, 0) != pdTRUE) return false;
#if PET_VOICE_WAKE
  wake_window.listen(false);
  xTaskNotifyGive(audio_task);
#endif
  return true;
}

std::span<const uint8_t> samples(Sound sound) {
  switch (sound) {
    case Sound::button: return {_binary_button_pcm_start, _binary_button_pcm_end};
    case Sound::think: return {_binary_think_pcm_start, _binary_think_pcm_end};
    case Sound::work: return {_binary_work_pcm_start, _binary_work_pcm_end};
    case Sound::wait: return {_binary_wait_pcm_start, _binary_wait_pcm_end};
    case Sound::complete: return {_binary_complete_pcm_start, _binary_complete_pcm_end};
  }
  return {};
}

enum class Result { played, muted, failed };

class Speaker {
 public:
  ~Speaker() {
    if (amp_configured_) gpio_set_level(speaker_enable, 0);
    if (adc_) audio_codec_delete_codec_if(adc_);
    if (mic_control_) audio_codec_delete_ctrl_if(mic_control_);
    if (rx_) i2s_del_channel(rx_);
    if (codec_) audio_codec_delete_codec_if(codec_);
    if (control_) audio_codec_delete_ctrl_if(control_);
    if (tx_) {
      if (tx_enabled_) i2s_channel_disable(tx_);
      i2s_del_channel(tx_);
    }
  }

  bool init() {
    gpio_config_t amplifier{};
    amplifier.pin_bit_mask = uint64_t(1) << speaker_enable;
    amplifier.mode = GPIO_MODE_OUTPUT;
    if (gpio_set_level(speaker_enable, 0) != ESP_OK || gpio_config(&amplifier) != ESP_OK) return false;
    amp_configured_ = true;
    i2c_master_bus_handle_t bus{};
    if (i2c_master_get_bus_handle(I2C_NUM_0, &bus) != ESP_OK ||
        i2c_master_probe(bus, ES8311_CODEC_DEFAULT_ADDR >> 1, 25) != ESP_OK) return false;
    i2s_chan_config_t channel = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO, I2S_ROLE_MASTER);
    channel.dma_desc_num = dma_blocks;
    channel.dma_frame_num = block_frames;
    channel.auto_clear = true;
    if (i2s_new_channel(&channel, &tx_, &rx_) != ESP_OK &&
        i2s_new_channel(&channel, &tx_, nullptr) != ESP_OK) return false;
    i2s_std_config_t format{};
    format.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(sample_rate);
    format.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO);
    format.gpio_cfg.mclk = GPIO_NUM_16;
    format.gpio_cfg.bclk = GPIO_NUM_9;
    format.gpio_cfg.ws = GPIO_NUM_45;
    format.gpio_cfg.dout = GPIO_NUM_8;
    format.gpio_cfg.din = rx_ ? GPIO_NUM_10 : I2S_GPIO_UNUSED;
    // IDF gives the clock to the first initialized direction. TX must keep driving
    // MCLK/BCLK/WS for normal cues even while the microphone DMA is stopped.
    if (i2s_channel_init_std_mode(tx_, &format) != ESP_OK) return false;
    if (rx_ && i2s_channel_init_std_mode(rx_, &format) == ESP_OK) {
      i2s_event_callbacks_t callbacks{};
      callbacks.on_recv_q_ovf = on_rx_overflow;
      rx_ready_ = i2s_channel_register_event_callback(rx_, &callbacks, nullptr) == ESP_OK;
    }
    if (i2s_channel_enable(tx_) != ESP_OK) return false;
    tx_enabled_ = true;
    audio_codec_i2c_cfg_t i2c{};
    i2c.port = I2C_NUM_0;
    i2c.addr = ES8311_CODEC_DEFAULT_ADDR;
    i2c.bus_handle = bus;
    control_ = audio_codec_new_i2c_ctrl(&i2c);
    if (!control_) return false;
    es8311_codec_cfg_t config{};
    config.ctrl_if = control_;
    config.codec_mode = ESP_CODEC_DEV_WORK_MODE_DAC;
    config.pa_pin = -1;
    config.use_mclk = true;
    codec_ = es8311_codec_new(&config);
    if (!codec_) return false;
    esp_codec_dev_sample_info_t samples{};
    samples.bits_per_sample = 16;
    samples.channel = 2;
    samples.sample_rate = sample_rate;
    return codec_->set_fs(codec_, &samples) == ESP_CODEC_DEV_OK && codec_->enable(codec_, true) == ESP_CODEC_DEV_OK &&
           codec_->set_vol(codec_, gain_db(default_level)) == ESP_CODEC_DEV_OK;
  }

  Result play(Cue cue) {
    if (!gate.admit(cue, esp_timer_get_time())) return Result::muted;
    if (!set_dac_mute(false) || !apply_volume()) return Result::failed;
    if (gpio_set_level(speaker_enable, 1) != ESP_OK) return Result::failed;
    // The NS4150B starts from shutdown on every cue (120 ms typical).
    // I2S remains clocked with auto-cleared silent DMA buffers during settling.
    const auto enabled_at = esp_timer_get_time();
    while (gate.admit(cue, esp_timer_get_time()) && esp_timer_get_time() - enabled_at < CueGate::amp_settle_us)
      vTaskDelay(std::max<TickType_t>(1, pdMS_TO_TICKS(5)));
    Result result = gate.ready(cue, enabled_at, esp_timer_get_time()) ? Result::played : Result::muted;
    const auto pcm = samples(cue.sound);
    for (size_t at = 0; result == Result::played && at < pcm.size() / 2; at += block_frames) {
      if (!gate.audible(cue)) { result = Result::muted; break; }
      block_.fill(0);
      for (size_t i = 0; i < block_frames && at + i < pcm.size() / 2; ++i) {
        const auto pos = 2 * (at + i);
        block_[2 * i] = block_[2 * i + 1] = int16_t(pcm[pos] | (unsigned(pcm[pos + 1]) << 8));
      }
      if (!write()) { result = Result::failed; break; }
    }
    block_.fill(0);
    // Drain already queued PCM before closing the amplifier after an uninterrupted cue.
    for (unsigned n = 0; n < dma_blocks && result == Result::played; ++n) {
      if (!gate.audible(cue)) result = Result::muted;
      else if (!write()) result = Result::failed;
    }
    if (gpio_set_level(speaker_enable, 0) != ESP_OK) return Result::failed;
    // Silence queued samples after mute before admitting another cue.
    if (result == Result::muted) {
      for (unsigned n = 0; n < dma_blocks; ++n) {
        if (!write()) return Result::failed;
      }
    }
    return result;
  }

  bool play_music() {
    const auto start = music_position();
#if PET_RESOURCES && !PET_MUSIC_AB
    const auto active = [&] {
      const auto pos = music_position();
      return gate.enabled() && pos.playing && pos.session == start.session;
    };
    bool started = false;
    const bool ok = output(active, [&](MusicPcm &pcm) {
      started = true;
      return stream_music(start.session, pcm, music_position, song,
          [&](std::span<const int16_t> samples) {
            if (!apply_volume() || !write_pcm(samples)) return false;
            envelope.store(music_energy(samples, envelope.load(std::memory_order_relaxed)), std::memory_order_relaxed);
            return true;
          },
          [](unsigned revision, unsigned count, unsigned total) {
            std::lock_guard lock(settings_lock);
            if (music.advance(revision, count) && music.block == total) music.pause();
          },
          [&] { return write(); },
          [&](bool mute) { return set_dac_mute(mute); },
          [&](unsigned attenuation) {
            if (!attenuation) return apply_volume(true);
            // Transient DAC gain only. Invalidate the cache for the next cue or song.
            const int db = gain_db(level.load()) - int(attenuation);
            applied_level_ = -1;
            return codec_->set_vol(codec_, db) == ESP_CODEC_DEV_OK;
          });
    }, music_padding);
    if (!ok || !started) return ok;
    // The amplifier is already off. A failed diagnostic tail is not a
    // playback failure. A subsequent active write still exercises recovery.
    if (!extend_music_silence(start.session, music_position, [&] { return write(); }))
      puts("@AUDIO TAIL_SHORT");
    return true;
#else
    const auto active = [&] {
      const auto current = music_position();
      return gate.enabled() && current.playing && current.revision == start.revision;
    };
    if (!active()) return true;
    const auto source = song(start.track);
#if PET_MUSIC_AB
    BlockTiming timing;
#endif
    const bool stopped = output(active, [&](MusicPcm &pcm) {
      for (unsigned at = start.block; at < source.blocks && active();) {
        const unsigned count = decode_music_pcm(source, at, pcm);
        auto samples = std::span(pcm).first(count * music_frames * 2);
        if (start.block && at == start.block) fade_resume(samples);
        if (!count || !apply_volume() || !write_pcm(samples)) return false;
#if PET_MUSIC_AB
        timing.complete();
#endif
        std::lock_guard lock(settings_lock);
        if (!music.advance(start.revision, count)) break;
        at += count;
      }
      return true;
    });
#if PET_MUSIC_AB
    printf("@AUDIO MUSIC track=%u tx_gap_us=%lld io_ok=%d\n", start.track, timing.max_gap, int(stopped));
#endif
    std::lock_guard lock(settings_lock);
    if (music.revision == start.revision) music.pause();
    return stopped;
#endif
  }

  bool voice_turn(bool compare) {
    if (voice.state() != VoiceState::starting) return true;
    auto *pcm = static_cast<int16_t *>(heap_caps_malloc(VoiceCapture::capacity * sizeof(int16_t),
                                                        MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!pcm) return false;
    size_t count{};
    BlockTiming rx_timing, tx_timing;
    const unsigned before = dropped_blocks();
    static VoiceMeter meter;
    if (compare) meter = {};
    const bool ok = capture(pcm, count, rx_timing, compare ? &meter : nullptr) &&
                    replay({pcm, count}, tx_timing, compare);
    if (compare && ok && voice.state() == VoiceState::playing) {
      const auto report = [](const char *part, const VoiceMeter::Pair &pair) {
        if (!pair[0].count) return;
        for (unsigned i = 0; i < pair.size(); ++i) {
          const auto &v = pair[i];
          printf("@AUDIO MIC part=%s slot=%u frames=%u dc=%d ac_rms=%u clipped=%u\n",
                 part, i, v.count, v.dc(), v.ac_rms(), v.clipped);
        }
      };
      report("head", meter.head);
      report("middle", meter.middle);
      report("tail", meter.tail());
    }
    printf("@AUDIO VOICE frames=%u rx_dropped=%u rx_gap_us=%lld tx_gap_us=%lld io_ok=%d\n",
           unsigned(count), dropped_blocks() - before, rx_timing.max_gap, tx_timing.max_gap, int(ok));
    // Remove recorded samples from both the PSRAM allocation and the worker scratch block.
    wipe(pcm, count);
    heap_caps_free(pcm);
    wipe(block_.data(), block_.size());
    return ok;
  }

#if PET_CHAT_PREVIEW
  void chat_turn() {
    struct Clock {
      int64_t now() const { return esp_timer_get_time(); }
      void wait() const { vTaskDelay(1); }
    } clock;
    static ChatLoopbackPeer peer;
    run_chat_turn(chat, *this, peer, clock);
    wipe(block_.data(), block_.size());
  }

  bool begin_capture() {
    static_assert(chat_block_samples == block_frames && chat_sample_rate == sample_rate);
    if (!init_mic()) return false;
    if (enable_microphone() && i2s_channel_enable(rx_) == ESP_OK) {
      chat_rx_overflows_ = dropped_blocks();
      return true;
    }
    adc_->enable(adc_, false);
    return false;
  }

  bool read_capture(std::span<int16_t> pcm) {
    size_t received{};
    if (i2s_channel_read(rx_, block_.data(), sizeof(block_), &received, write_timeout_ms) != ESP_OK ||
        received != sizeof(block_) || dropped_blocks() != chat_rx_overflows_) return false;
    return VoiceCapture::append_left(pcm, block_) == pcm.size();
  }

  bool finish_capture() {
    const bool stopped = i2s_channel_disable(rx_) == ESP_OK;
    return adc_->enable(adc_, false) == ESP_CODEC_DEV_OK && stopped;
  }

  bool begin_reply(const auto &cancelled) {
    if (!set_dac_mute(true) || gpio_set_level(speaker_enable, 1) != ESP_OK) return false;
    const auto ready = esp_timer_get_time() + CueGate::amp_settle_us;
    while (!cancelled() && esp_timer_get_time() < ready) vTaskDelay(1);
    if (!cancelled() && set_dac_mute(false) && apply_volume(true)) return true;
    gpio_set_level(speaker_enable, 0);
    return false;
  }

  bool write_reply(std::span<const int16_t> pcm) {
    for (size_t i = 0; i < pcm.size(); ++i) block_[2*i] = block_[2*i + 1] = pcm[i];
    return apply_volume() && write_pcm(std::span(block_).first(2 * pcm.size()));
  }

  bool finish_reply(bool drain, const auto &cancelled) {
    block_.fill(0);
    return finish_music_output(drain, dma_blocks, [&] { return !cancelled(); },
        [&] { return write(); }, [&] { return set_dac_mute(true); },
        [] { return gpio_set_level(speaker_enable, 0) == ESP_OK; });
  }
#endif

#if PET_VOICE_WAKE
  void pause_wake() {
    if (!wake_capture_) return;
    wake_capture_ = 0;
    if (!finish_capture()) {
      wake_ready_ = false;
      puts("@AUDIO WAKE CAPTURE_STOP_FAILED");
    }
    wake_model_.reset();
    wake_pcm.reset();
    wipe(block_.data(), block_.size());
  }

  bool service_wake() {
    const auto ticket = wake_window.ticket();
    if (wake_capture_ != ticket) pause_wake();
    if (!ticket || ticket == wake_failed_ticket_) return false;
    if (!wake_initialized_) {
      wake_initialized_ = true;
      wake_ready_ = wake_pcm.configure(wake_model_.open());
      puts(wake_ready_ ? "@AUDIO WAKE READY" : "@AUDIO WAKE UNAVAILABLE");
    }
    if (!wake_ready_) return false;
    if (!wake_capture_) {
      if (wake_window.ticket() != ticket) return true;
      if (!begin_capture()) {
        wake_failed_ticket_ = ticket;
        return false;
      }
      wake_capture_ = ticket;
    }
    size_t received{};
    if (i2s_channel_read(rx_, block_.data(), sizeof(block_), &received, write_timeout_ms) != ESP_OK ||
        received != sizeof(block_) || dropped_blocks() != chat_rx_overflows_) {
      wake_failed_ticket_ = ticket;
      pause_wake();
      return false;
    }
    if (wake_window.ticket() == ticket && !reserved.load() &&
        wake_pcm.push(block_, [&](int16_t *pcm) { return wake_model_.detect(pcm); })) {
      if (!reserved.load()) wake_window.detected(ticket);
      pause_wake();
    }
    return true;
  }
#endif

 private:
  static void wipe(volatile int16_t *data, size_t count) {
    for (size_t i = 0; i < count; ++i) data[i] = 0;
  }

  bool init_mic() {
    if (adc_) return true;
    i2c_master_bus_handle_t bus{};
    if (!rx_ready_ || i2c_master_get_bus_handle(I2C_NUM_0, &bus) != ESP_OK ||
        i2c_master_probe(bus, ES7210_CODEC_DEFAULT_ADDR >> 1, 25) != ESP_OK) return false;
    audio_codec_i2c_cfg_t i2c{};
    i2c.port = I2C_NUM_0;
    i2c.addr = ES7210_CODEC_DEFAULT_ADDR;
    i2c.bus_handle = bus;
    if (!mic_control_) mic_control_ = audio_codec_new_i2c_ctrl(&i2c);
    if (!mic_control_) return false;
    es7210_codec_cfg_t config{};
    config.ctrl_if = mic_control_;
    // Physical microphones feed MIC1/2; SDOUT1 is populated, SDOUT2 is NC.
    config.mic_selected = ES7210_SEL_MIC1 | ES7210_SEL_MIC2;
    adc_ = es7210_codec_new(&config);
    return adc_ != nullptr;
  }

  bool enable_microphone() {
    esp_codec_dev_sample_info_t format{};
    format.channel = 2;
    format.bits_per_sample = 16;
    format.sample_rate = sample_rate;
    return adc_->set_fs(adc_, &format) == ESP_CODEC_DEV_OK &&
           adc_->enable(adc_, true) == ESP_CODEC_DEV_OK &&
           adc_->set_mic_gain(adc_, microphone_gain_db) == ESP_CODEC_DEV_OK;
  }

  bool capture(int16_t *pcm, size_t &count, BlockTiming &timing, VoiceMeter *meter) {
    if (!init_mic()) return false;
    bool ok = enable_microphone();
    const bool reading = ok && voice.state() == VoiceState::starting;
    const bool rx_enabled = reading && i2s_channel_enable(rx_) == ESP_OK;
    if (reading && !rx_enabled) ok = false;
    if (rx_enabled) voice.advance(VoiceState::starting, VoiceState::recording);
    const auto started = esp_timer_get_time();
    while (rx_enabled && voice.state() == VoiceState::recording) {
      size_t received{};
      if (VoiceCapture::capture_full(count, esp_timer_get_time() - started)) break;
      if (i2s_channel_read(rx_, block_.data(), sizeof(block_), &received, write_timeout_ms) != ESP_OK ||
          received != sizeof(block_)) { ok = false; break; }
      timing.complete();
      if (meter) meter->observe(block_);
      count += VoiceCapture::append_left({pcm + count, VoiceCapture::capacity - count}, block_);
    }
    if (rx_enabled && i2s_channel_disable(rx_) != ESP_OK) ok = false;
    if (adc_->enable(adc_, false) != ESP_CODEC_DEV_OK) ok = false;
    if (ok && rx_enabled) voice.advance(VoiceState::recording, VoiceState::full);
    while (ok && voice.state() == VoiceState::full) {
      if (voice.expire(esp_timer_get_time() - started)) break;
      vTaskDelay(std::max<TickType_t>(1, pdMS_TO_TICKS(10)));
    }
    return ok;
  }

  bool replay(std::span<const int16_t> pcm, BlockTiming &timing, bool compare) {
    if (pcm.empty()) return true;
    auto previous = VoiceState::released;
    if (compare) {
      if (!voice.advance(previous, VoiceState::reference)) return true;
      BlockTiming reference_timing;
      if (!play_voice_leg(pcm, VoiceState::reference, reference_timing)) return false;
      previous = VoiceState::reference;
    }
    if (!voice.advance(previous, VoiceState::playing)) return true;
    const bool ok = play_voice_leg(pcm, VoiceState::playing, timing);
    if (compare && ok && voice.state() == VoiceState::playing) {
      const auto measurement = measure_voice_level(pcm);
      printf("@AUDIO COMPARE frames=%u level=%d rms=%u peak=%u\n",
             unsigned(pcm.size()), applied_level_, measurement.rms, measurement.peak);
    }
    return ok;
  }

  template<class Active, class Stream>
  bool output(Active active, Stream stream, OutputPadding padding = {}) {
    static_assert(block_frames == music_frames && sample_rate == 16000 && dma_blocks == music_dma_depth);
    const auto settle = [&] {
      const auto ready = esp_timer_get_time() + CueGate::amp_settle_us;
      while (active() && esp_timer_get_time() < ready) vTaskDelay(1);
    };
    block_.fill(0);
    return play_output(dma_blocks, active, [&](bool mute) { return set_dac_mute(mute); },
        [](bool on) { return gpio_set_level(speaker_enable, on) == ESP_OK; }, settle,
        [&] { return apply_volume(true); }, [&] { return stream(output_pcm_); },
        [&] { return write(); }, padding);
  }

  bool play_voice_leg(std::span<const int16_t> pcm, VoiceState leg, BlockTiming &timing) {
    const auto audible = [leg] { return gate.enabled() && voice.state() == leg; };
    const bool ok = output(audible, [&](MusicPcm &batch) {
      VoicePlayback playback;
      while (audible()) {
        const auto frames = playback.render(pcm, batch, leg == VoiceState::reference);
        if (!frames) break;
        if (!audible()) break;
        if (!apply_volume() || !write_pcm(std::span(batch).first(frames * 2))) return false;
        timing.complete();
      }
      return true;
    });
    wipe(output_pcm_.data(), output_pcm_.size());
    return ok;
  }

  bool set_dac_mute(bool mute) {
    if (dac_muted_ == mute) return true;
    // The locked ES8311 driver's mute() returns the read status even if the write fails.
    constexpr int reg = 0x31, mask = 0x60;
    int current{};
    dac_muted_.reset();
    if (codec_->get_reg(codec_, reg, &current) != ESP_CODEC_DEV_OK) return false;
    const int expected = (current & ~mask) | (mute ? mask : 0);
    if (current != expected && codec_->set_reg(codec_, reg, expected) != ESP_CODEC_DEV_OK) return false;
    if (codec_->get_reg(codec_, reg, &current) != ESP_CODEC_DEV_OK || (current & mask) != (expected & mask))
      return false;
    dac_muted_ = mute;
    return true;
  }

  bool apply_volume(bool restore = false) {
    const int desired = level.load();
    if (restore || desired != applied_level_) {
      if (codec_->set_vol(codec_, gain_db(desired)) != ESP_CODEC_DEV_OK) return false;
      applied_level_ = desired;
    }
    return true;
  }

  bool write() { return write_pcm(block_); }

  bool write_pcm(std::span<const int16_t> pcm) {
    size_t sent{};
    return i2s_channel_write(tx_, pcm.data(), pcm.size_bytes(), &sent, write_timeout_ms) == ESP_OK &&
           sent == pcm.size_bytes();
  }

  inline static MusicPcm output_pcm_; // Worker-only, off its 4 KiB task stack.
  std::optional<bool> dac_muted_; // Audio worker owns the DAC.
  int applied_level_ = default_level;
#if PET_CHAT_PREVIEW
  unsigned chat_rx_overflows_{};
#endif
#if PET_VOICE_WAKE
  WakeModel wake_model_;
  uint32_t wake_capture_{}, wake_failed_ticket_{};
  bool wake_initialized_{}, wake_ready_{};
#endif
  bool amp_configured_{}, tx_enabled_{};
  bool rx_ready_{};
  i2s_chan_handle_t tx_{}, rx_{};
  const audio_codec_ctrl_if_t *mic_control_{};
  const audio_codec_if_t *adc_{};
  const audio_codec_ctrl_if_t *control_{};
  const audio_codec_if_t *codec_{};
  std::array<int16_t, block_frames * 2> block_{};
};

int load_volume() {
  nvs_handle_t handle{};
  uint8_t value{};
  esp_err_t err = nvs_flash_init();
  if (err == ESP_OK) err = nvs_open(settings_space, NVS_READONLY, &handle);
  if (err == ESP_OK) {
    err = nvs_get_u8(handle, volume_key, &value);
    nvs_close(handle);
  }
  if (err == ESP_ERR_NVS_NOT_FOUND) return 0;
  if (err == ESP_OK && value <= max_level) return value;
  puts("@AUDIO SETTINGS_READ_FAILED");
  return 0;
}

// Call with volume_lock held. Publish the new setting only after durable commit.
bool change_volume(int next) {
  if (!online.load()) return false;
  if (next == volume_level()) return true;
  nvs_handle_t handle{};
  esp_err_t err = nvs_open(settings_space, NVS_READWRITE, &handle);
  if (err == ESP_OK) {
    err = nvs_set_u8(handle, volume_key, uint8_t(next));
    if (err == ESP_OK) err = nvs_commit(handle);
    nvs_close(handle);
  }
  if (err != ESP_OK) {
    puts("@AUDIO SETTINGS_WRITE_FAILED");
    return false;
  }
  std::lock_guard lock(settings_lock);
  if (next > 0) level.store(next);
  gate.set_enabled(next > 0);
  compare_deadline = 0;
  if (!next) music.interrupt();
  if (!next || comparing.load()) voice.cancel();
#if PET_CHAT_PREVIEW
  if (!next) chat.cancel();
#endif
#if PET_VOICE_WAKE
  if (!next) listen_for_wake(false);
#endif
  return true;
}

void worker(void *) {
  // Recreate the codec and channels only after the old Speaker is destroyed.
  for (unsigned attempt = 0; attempt < 3; ++attempt) {
    if (attempt) {
      vTaskDelay(pdMS_TO_TICKS(150 * attempt));
      puts("@AUDIO REINITIALIZING");
    }
    Speaker speaker;
    if (speaker.init()) {
      const int saved = load_volume();
      if (saved > 0) level.store(saved);
      gate.set_enabled(saved > 0);
      online.store(true);
      puts(saved ? "@AUDIO READY ENABLED" : "@AUDIO READY MUTED");
      for (;;) {
        Request request{};
#if PET_VOICE_WAKE
        if (xQueueReceive(requests, &request, 0) != pdTRUE) {
          if (!speaker.service_wake()) ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
          continue;
        }
        speaker.pause_wake();
#else
        if (xQueueReceive(requests, &request, portMAX_DELAY) != pdTRUE) continue;
#endif
#if PET_CHAT_PREVIEW
        if (request.chat) {
          speaker.chat_turn();
          reserved.store(false);
          continue;
        }
#endif
        if (request.music) {
          const bool ok = speaker.play_music();
          envelope.store(0, std::memory_order_relaxed);
          if (!ok) break;
          reserved.store(false);
          continue;
        }
        if (request.voice) {
          voice.finish(speaker.voice_turn(request.compare));
          comparing.store(false);
          reserved.store(false);
          continue;
        }
        const auto result = speaker.play(request.cue);
        if (result == Result::failed) break;
        reserved.store(false);
        if (result == Result::played) puts("@AUDIO CUE COMPLETE");
      }
    }
    {
      std::lock_guard volume(volume_lock);
      std::lock_guard lock(settings_lock);
      online.store(false);
      gate.set_enabled(false);
      music.interrupt();
      reserved.store(false);
    }
  }
  puts("@AUDIO UNAVAILABLE");
  vTaskDelete(nullptr);
}
} // namespace

#if PET_MUSIC_AB
void start(std::array<std::span<const uint8_t>, 2> verified) {
  tracks = verified;
#else
void start() {
#endif
#if PET_STORAGE_V2 && !PET_RESOURCES
  puts(mount_music() ? "@AUDIO MUSIC_READY" : "@AUDIO MUSIC_UNAVAILABLE");
#endif
  requests = xQueueCreateStatic(1, sizeof(Request), payload, &storage);
#if PET_VOICE_WAKE
  if (!requests || xTaskCreate(worker, "round_audio", 8192, nullptr, audio_priority, &audio_task) != pdPASS)
#else
  if (!requests || xTaskCreate(worker, "round_audio", 4096, nullptr, audio_priority, nullptr) != pdPASS)
#endif
    puts("@AUDIO UNAVAILABLE");
}

bool available() { return online.load(); }
bool enabled() { return available() && gate.enabled(); }

bool set_enabled(bool value) {
  std::lock_guard lock(volume_lock);
  return change_volume(value ? level.load() : 0);
}

void disconnect() { gate.disconnect(); }

static bool enqueue(std::optional<Cue> cue) {
  if (!cue || reserved.exchange(true)) return false;
  const Request request{*cue, false};
  if (post(request)) return true;
  reserved.store(false);
  return false;
}
int volume_level() { return enabled() ? level.load() : 0; }

void step_volume(bool up) {
  std::lock_guard lock(volume_lock);
  change_volume(std::clamp(volume_level() + (up ? 1 : -1), 0, max_level));
}

unsigned music_blocks(unsigned track) { return song(track).blocks; }

MusicPosition music_position() {
  std::lock_guard lock(settings_lock);
  return music;
}

unsigned music_level() { return envelope.load(std::memory_order_relaxed); }

void toggle_music() {
  std::lock_guard lock(settings_lock);
  if (enabled() && music_blocks(music.track)) music.toggle(music_blocks(music.track));
}

void skip_music(bool forward) {
  std::lock_guard lock(settings_lock);
  music.skip(forward);
}

void select_music(unsigned track) {
  std::lock_guard lock(settings_lock);
  if (!enabled() || track >= music_tracks || !music_blocks(track)) return;
  music.track = track;
  music.block = 0;
  music.playing = true;
  ++music.revision;
}

void stop_music() {
  std::lock_guard lock(settings_lock);
  music.reset();
}

// Menu ticks retry after an in-flight cue or a previous track releases the audio worker.
void service_music() {
  std::lock_guard lock(settings_lock);
  if (!music.playing || !enabled() || reserved.exchange(true)) return;
  const Request request{.music = true};
  if (!post(request)) reserved.store(false);
}

bool arm_voice_comparison() {
  std::lock_guard lock(settings_lock);
  if (!enabled() || reserved.load()) return false;
  compare_deadline = esp_timer_get_time() + 60000000;
  return true;
}

bool begin_voice() {
  std::unique_lock lock(settings_lock, std::try_to_lock);
  if (!lock || !enabled() || reserved.exchange(true)) return false;
  voice.begin();
  const bool compare = esp_timer_get_time() < compare_deadline;
  compare_deadline = 0;
  comparing.store(compare);
  const Request request{{}, true, compare};
  if (post(request)) return true;
  voice.finish(false);
  comparing.store(false);
  reserved.store(false);
  return false;
}

VoiceState voice_state() { return voice.state(); }
void release_voice() { voice.release(); }
void cancel_voice() { voice.cancel(); }

#if PET_CHAT_PREVIEW
bool begin_chat() {
  std::unique_lock lock(settings_lock, std::try_to_lock);
  if (!lock || !enabled() || reserved.exchange(true)) return false;
  chat.start();
  const Request request{.chat = true};
  if (post(request)) return true;
  chat.cancel();
  chat.state.store(ChatState::failed);
  reserved.store(false);
  return false;
}
void release_chat() { chat.release(); }
void cancel_chat() { chat.cancel(); }
ChatState chat_state() { return chat.state.load(); }
#endif

#if PET_VOICE_WAKE
void listen_for_wake(bool allowed) {
  if (wake_window.listen(allowed && enabled() && !reserved.load()) && audio_task) xTaskNotifyGive(audio_task);
}
bool take_voice_wake() { return enabled() && !reserved.load() && wake_window.take(); }
#endif

bool button() {
  return available() && enqueue(gate.button(esp_timer_get_time()));
}

void presented(unsigned role, unsigned action) {
  if (available()) enqueue(gate.presented(role, action, esp_timer_get_time()));
}
} // namespace round_audio
