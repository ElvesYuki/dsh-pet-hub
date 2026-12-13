#if PET_FEEDING
#include "feeding.h"
#endif
#include "frame_region.h"
#include "round_display.h"
#include "round_display_probe.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "vpx/vp8dx.h"
#include "vpx/vpx_decoder.h"
#include "pet_sha256.h"
#if PET_AUDIO_CUES
#include "round_audio.h"
#endif
#if !VP8_OTA
#include "expected.h"
#endif
#if VP8_FLASH_PROBE
#include "cache_firmware.h"
#endif
#if VP8_OTA
#include "ota_firmware.h"
#include "ota_cache.h"
#endif
#if VP8_RETAINED
#include "touch_gesture.h"
#include "daily_policy.h"
#include "round_touch.h"
#if VP8_SLEEP_WAKE
#include "sleep_wake.h"
#include "transition_decode.h"
#endif
#if VP8_FOCUS_MENU
#include "desktop_arc.h"
#include "round_boot_key.h"
#include <new>
#if PET_AQUARIUM
#include "aquarium.h"
#include "spinner_scan.h"
#include "spinner_picker.h"
#if PET_RESOURCES && PET_AUDIO_CUES && PET_AQUARIUM
#include "music_canvas.h"
#endif
#include "nvs.h"
#include "nvs_flash.h"
#endif
#endif
#include "driver/usb_serial_jtag.h"
#endif
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#if VP8_BOOT_PAIRING
#include <string_view>
#endif
#if VP8_PIPELINE
#include "freertos/queue.h"
#include "esp_rom_sys.h"
#include <atomic>
extern "C" {
#include "muse_yuv.h"
}
#endif

#if !VP8_FLASH_PROBE
#if !VP9_REFERENCE_PROBE
extern const uint8_t idle232_start[] asm("_binary_0_232_ivf_start");
extern const uint8_t idle232_end[] asm("_binary_0_232_ivf_end");
#endif
extern const uint8_t idle400_start[] asm("_binary_0_400_ivf_start");
extern const uint8_t idle400_end[] asm("_binary_0_400_ivf_end");
extern const uint8_t action400_start[] asm("_binary_67_400_ivf_start");
extern const uint8_t action400_end[] asm("_binary_67_400_ivf_end");
#endif

namespace {
#if PET_FRAME_REGIONS
#include "regions.inc"
#endif
constexpr unsigned frames = 241;
constexpr unsigned max_samples = 1450;
constexpr unsigned strip = 20;
SemaphoreHandle_t dma_done;
#if PET_FRAME_REGIONS && PET_AQUARIUM && VP8_PIPELINE
// Only relaxed aligned loads and stores. Verify ISR code stays in IRAM on target.
static std::atomic<uint32_t> display_dma_mode{}, spinner_dma_at{};
// One presenter owns the two stripes until its last completion or error.
struct DisplayDmaScope {
  explicit DisplayDmaScope(bool measure_rotor) {
    display_dma_mode.store(measure_rotor ? 2u : 1u,std::memory_order_relaxed);
  }
  ~DisplayDmaScope() { display_dma_mode.store(0,std::memory_order_relaxed); }
};
#endif
esp_lcd_panel_handle_t panel;
uint16_t *rgb, *stripe;
uint8_t *packet;
uint32_t *metrics;
int64_t started;
#if VP8_PIPELINE
esp_lcd_panel_io_handle_t raw_io;
uint16_t *stripe_extra;
#if VP8_VISUAL_PROBE
constexpr int buffer_count = 3;
constexpr unsigned visual_side = PET_MEDIA_SIDE;
constexpr unsigned i420_bytes = visual_side * visual_side * 3 / 2;
constexpr unsigned stage_count = 5;
using Buffer = uint8_t *;
std::array<Buffer, buffer_count> yuv_slots{};
#else
uint16_t *rgb_extra;
using Buffer = uint16_t *;
#if VP8_RATE_PROBE
uint16_t *rgb_lookahead;
constexpr int buffer_count = 3;
#else
constexpr int buffer_count = 2;
#endif
#endif
#endif
#if !VP8_VISUAL_PROBE
constexpr unsigned stage_count = 4;
#endif

#if VP8_RETAINED
#if VP8_TOUCH_SWIPE
vp8_daily::TouchGesture touch_gesture;
#else
vp8_daily::TouchEdge touch_edge;
#endif
vp8_daily::Input daily_input = vp8_daily::Input::none;
#if VP8_SLEEP_WAKE
vp8_daily::WakeContact wake_contact;
#endif
#if VP8_FOCUS_MENU
#if PET_AUDIO_CUES
std::atomic<bool> voice_mode{}, voice_retry{};
vp8_daily::VoiceTouch voice_touch;
int64_t voice_last_contact{};
#if PET_CHAT_PREVIEW
std::atomic<bool> chat_mode{};
bool chat_pending{};
#if PET_VOICE_WAKE
bool wake_chat_pending{};
int64_t wake_capture_until{};
#endif

std::u32string_view chat_caption(round_audio::ChatState state) {
  using enum round_audio::ChatState;
  if (!round_audio::enabled()) return U"请调音量";
  switch (state) {
    case connecting: return U"准备中";
    case listening: return U"正在听";
    case waiting: return U"思考中";
    case speaking: return U"说话中";
    case failed: return U"请重试";
    default: return U"按住说话";
  }
}

void update_chat_touch(vp8_daily::VoiceTouch::Event event, [[maybe_unused]] int64_t now) {
  using enum vp8_daily::VoiceTouch::Event;
#if PET_VOICE_WAKE
  if (event == begin || event == cancel) wake_capture_until = 0;
  if (wake_capture_until && now >= wake_capture_until) {
    wake_capture_until = 0;
    chat_pending = false;
    round_audio::release_chat();
  }
#endif
  switch (event) {
    case begin:
      round_audio::cancel_chat();
      chat_pending = true;
      break;
    case release:
      chat_pending = false;
      round_audio::release_chat();
      break;
    case cancel:
      chat_pending = false;
      round_audio::cancel_chat();
      break;
    default: break;
  }
  if (chat_pending && round_audio::begin_chat()) chat_pending = false;
}
#endif

void leave_voice() {
#if PET_VOICE_WAKE
  round_audio::listen_for_wake(false);
  wake_chat_pending = false;
  wake_capture_until = 0;
#endif
#if PET_CHAT_PREVIEW
  if (chat_mode.exchange(false)) round_audio::cancel_chat();
  chat_pending = false;
#endif
  if (voice_mode.exchange(false)) round_audio::cancel_voice();
  voice_touch = {};
}

std::u32string_view voice_caption(round_audio::VoiceState state) {
  using enum round_audio::VoiceState;
  if (!round_audio::enabled()) return U"请调音量";
  switch (state) {
    case starting: return U"准备中";
    case recording: return U"录音中";
    case reference: return U"静音";
    case full: return U"松手回听";
    case released:
    case playing: return U"回听中";
    case failed: return U"录音失败";
    default: return voice_retry.load() ? U"请重试" : U"按住录音";
  }
}
#endif
bool wait_for_pet_release{};
vp8_daily::DesktopFocusTouch desktop_focus_touch;
std::atomic<int> desktop_focus_seconds{};
vp8_daily::DesktopArc *desktop_arc;
#endif

bool usb_wave() {
#if VP8_OTA
  return vp8_ota::take_wave();
#elif VP8_ACTION_UPDATE
  return vp8_cache::take_serial_wave();
#else
  constexpr char command[] = "WAVE\n";
  static size_t at = 0;
  static bool malformed = false;
  uint8_t bytes[32];
  const int length = usb_serial_jtag_read_bytes(bytes, sizeof(bytes), 0);
  bool matched = false;
  for (int i = 0; i < length; ++i) {
    if (!malformed && bytes[i] == command[at]) ++at;
    else malformed = true;
    if (bytes[i] == '\n') {
      matched |= !malformed && at == sizeof(command) - 1;
      malformed = false;
      at = 0;
    }
  }
  return matched;
#endif
}

void poll_daily_input(unsigned current, [[maybe_unused]] bool yield_to_task) {
#if VP8_OTA
#if PET_AUDIO_CUES && VP8_FOCUS_MENU
  if (vp8_ota::checking() || vp8_ota::pairing_prompt()) leave_voice();
#endif
  if (vp8_ota::checking()) return;
#endif
#if VP8_FOCUS_MENU
  if (daily_input == vp8_daily::Input::none && vp8_ota::take_menu_key() && !vp8_ota::pairing_prompt()) {
#if PET_AUDIO_CUES
    leave_voice();
#endif
    daily_input = vp8_daily::Input::open_menu;
    return;
  }
#endif
  const auto sample = round_touch_read();
  const auto now = esp_timer_get_time();
#if PET_VOICE_WAKE
  round_audio::listen_for_wake(current == vp8_daily::sleep_loop_index &&
      daily_input == vp8_daily::Input::none && !vp8_ota::pairing_prompt());
  if (wake_chat_pending && !vp8_daily::sleeping(current) && !vp8_ota::pairing_prompt()) {
    wake_chat_pending = false;
    chat_pending = true;
    wake_capture_until = now + 6000000;
    voice_last_contact = now;
    voice_touch = {};
    chat_mode.store(true);
    voice_mode.store(true);
  }
#endif
#if VP8_VPC1_USB_PROBE || VP8_VPC1_LAN
  vp8_ota::control_contact(sample.valid, sample.pressed);
#endif
#if VP8_SENSOR_QUERY
  vp8_ota::observe_touch(sample.valid, sample.pressed, sample.x, sample.y, now);
#endif
#if VP8_SLEEP_WAKE
  static int64_t last_sleep_poll = -1;
  static unsigned last_sleep_clip = 0;
  using Contact = vp8_daily::WakeContact::Result;
  if (sample.valid && sample.pressed) vp8_ota::note_sleep_activity(now);
  const auto contact = wake_contact.observe(vp8_daily::sleeping(current), sample.valid, sample.pressed, now);
#if VP8_FOCUS_MENU
  bool ignore_touch = wait_for_pet_release;
#if PET_AUDIO_CUES
  if (voice_mode.load()) {
    ignore_touch = true;
    if (sample.valid && sample.pressed) voice_last_contact = now;
#if PET_CHAT_PREVIEW
    if (chat_mode.load()) {
      const auto state = round_audio::chat_state();
      if (state != round_audio::ChatState::idle && state != round_audio::ChatState::failed)
        voice_last_contact = now;
    }
#endif
    if (now - voice_last_contact > 20000000 || vp8_daily::sleeping(current)) {
      leave_voice();
    } else {
      vp8_ota::note_sleep_activity(now);
      using Event = vp8_daily::VoiceTouch::Event;
      const auto event = voice_touch.observe(sample.valid, sample.pressed, sample.x, sample.y);
#if PET_CHAT_PREVIEW
      if (chat_mode.load()) update_chat_touch(event, now);
      else
#endif
      switch (event) {
        case Event::begin: voice_retry.store(!round_audio::begin_voice()); break;
        case Event::release: round_audio::release_voice(); break;
        case Event::cancel: round_audio::cancel_voice(); break;
        default: break;
      }
    }
  }
#endif
  if (ignore_touch && sample.valid && !sample.pressed) wait_for_pet_release = false;
  const auto remaining = vp8_ota::focus_seconds(now);
  desktop_focus_seconds.store(remaining, std::memory_order_relaxed);
  bool desktop_owned = desktop_focus_touch.captured();
  if (contact == Contact::pass && !ignore_touch && !vp8_ota::pairing_prompt()) {
    const auto open = desktop_focus_touch.observe(remaining > 0, sample.valid, sample.pressed,
                                                  sample.x, sample.y, now);
    desktop_owned |= desktop_focus_touch.captured();
    if (open && daily_input == vp8_daily::Input::none) {
      daily_input = vp8_daily::Input::open_focus;
      return;
    }
  } else {
    desktop_focus_touch = {};
  }
#endif
  if (vp8_daily::sleeping(current)) {
    const auto gap = last_sleep_poll >= 0 && last_sleep_clip == current ? now - last_sleep_poll : -1;
    last_sleep_poll = now;
    last_sleep_clip = current;
    if (daily_input != vp8_daily::Input::none) return;
    if (contact == Contact::wake) {
      vp8_ota::note_wake_touch(now, gap);
      daily_input = vp8_daily::Input::wake_touch;
    }
    else if (usb_wave()) daily_input = vp8_daily::Input::wave;
    else if ((daily_input = vp8_ota::take_power_reaction(true)) == vp8_daily::Input::none &&
             vp8_ota::sleep_external_wake()) daily_input = vp8_daily::Input::wake_external;
#if VP8_LIFT_WAKE
    if (daily_input == vp8_daily::Input::none && vp8_ota::take_lift_wake()) {
      wake_contact.guard_lift(now);
      daily_input = vp8_daily::Input::wake_lift;
    }
#endif
#if PET_VOICE_WAKE
    if (daily_input == vp8_daily::Input::none && round_audio::take_voice_wake()) {
      daily_input = vp8_daily::Input::wake_voice;
      wake_chat_pending = true;
      puts("@AUDIO WAKE DETECTED");
    }
    if (daily_input != vp8_daily::Input::none) round_audio::listen_for_wake(false);
#endif
    return;
  }
  last_sleep_poll = -1;
  vp8_ota::request_wake_preload(now);
#endif
#if VP8_TOUCH_SWIPE
#if VP8_SLEEP_WAKE
  const bool take_touch = contact == Contact::pass
#if VP8_FOCUS_MENU
                          && !ignore_touch && !desktop_owned
#endif
                          ;
  auto input = take_touch ? touch_gesture.observe(sample.valid, sample.pressed, sample.x, sample.y, now)
                          : vp8_daily::Input::none;
#else
  auto input = touch_gesture.observe(sample.valid, sample.pressed, sample.x, sample.y, now);
#endif
#else
  auto input = touch_edge.observe(sample.valid, sample.pressed, now) ? vp8_daily::Input::wave : vp8_daily::Input::none;
#endif
  const bool diagnostic = usb_wave();
  if (daily_input != vp8_daily::Input::none) return;
  const auto touch = input != vp8_daily::Input::none;
  if (diagnostic && !touch) input = vp8_daily::Input::wave;
#if PET_FEEDING
  if (touch) input = vp8_daily::meal_gesture(current, input);
  if (input == vp8_daily::Input::feed_tap) daily_input = input;
#endif
  if (input == vp8_daily::Input::wave && current != vp8_daily::wave) {
    daily_input = input;
    printf("@VP8_DAILY REQUEST source=%s at_us=%lld\n", touch ? "touch" : "usb", now - started);
  }
#if VP8_TOUCH_SWIPE
  if (input == vp8_daily::Input::next || input == vp8_daily::Input::previous) {
    daily_input = input;
    printf("@VP8_DAILY SWIPE direction=%s at_us=%lld\n",
           input == vp8_daily::Input::next ? "left" : "right", now - started);
  }
#endif
#if VP8_PLAYFUL_INTERACTIONS
  if (input == vp8_daily::Input::surprise || input == vp8_daily::Input::petting) daily_input = input;
#if VP8_FOCUS_MENU
  if (daily_input == vp8_daily::Input::none && current == vp8_daily::idle && vp8_ota::focus_due(now))
    daily_input = vp8_daily::Input::focus_due;
#endif
  if (daily_input == vp8_daily::Input::none)
    daily_input = vp8_ota::take_power_reaction(current == vp8_daily::idle);
#endif
#if VP8_LOCAL_MOTION
  const auto motion = vp8_ota::take_local_motion(daily_input == vp8_daily::Input::none &&
      !touch_gesture.pressed());
  if (motion != vp8_daily::Input::none) daily_input = motion;
#endif
#if VP8_VPC1_USB_PROBE || VP8_VPC1_LAN
  if (daily_input == vp8_daily::Input::none && vp8_ota::control_turn(current == vp8_daily::idle || yield_to_task))
    daily_input = vp8_daily::Input::control_ready;
#endif
}
#endif

struct Sample {
  const char *name;
  const uint8_t *start, *end;
  unsigned side;
  const char (*hash)[65];
  const vp8_daily::TileBounds *regions{};
  vp8_daily::SourceRegion source(unsigned ordinal) const {
    return regions ? regions[ordinal].source() : vp8_daily::SourceRegion{0, 0, side, side};
  }
};

struct Decoder {
  vpx_codec_ctx_t ctx{};
  bool initialized = false;
  ~Decoder() { if (initialized) vpx_codec_destroy(&ctx); }
  bool init(unsigned side) {
    vpx_codec_dec_cfg_t cfg{1, side, side};
#if VP9_REFERENCE_PROBE
    const auto iface = vpx_codec_vp9_dx();
#else
    const auto iface = vpx_codec_vp8_dx();
#endif
    initialized = vpx_codec_dec_init(&ctx, iface, &cfg, 0) == VPX_CODEC_OK;
    return initialized;
  }
};

bool IRAM_ATTR done(esp_lcd_panel_io_handle_t, esp_lcd_panel_io_event_data_t *, void *) {
  BaseType_t higher = pdFALSE;
#if PET_FRAME_REGIONS && PET_AQUARIUM && VP8_PIPELINE
  const auto mode=display_dma_mode.load(std::memory_order_relaxed);
  if (mode==2) spinner_dma_at.store(uint32_t(esp_timer_get_time()),std::memory_order_relaxed);
#endif
  xSemaphoreGiveFromISR(dma_done, &higher);
#if PET_FRAME_REGIONS && PET_AQUARIUM && VP8_PIPELINE
  // IDF 6.0.2 lcd_spi_post_trans_color_cb discards the callback result.
  // Request a switch on interrupt exit only for a waiting presenter.
  if (mode && higher==pdTRUE) portYIELD_FROM_ISR();
#endif
  return higher == pdTRUE;
}

bool push(int x, int y, int w, int h) {
  return esp_lcd_panel_draw_bitmap(panel, x, y, x + w, y + h, stripe) == ESP_OK &&
    xSemaphoreTake(dma_done, pdMS_TO_TICKS(1000)) == pdTRUE;
}

bool blank() {
  std::fill_n(stripe, 466 * strip, 0);
  for (int y = 0; y < 466; y += strip)
    if (!push(0, y, 466, std::min(int(strip), 466 - y))) return false;
  return true;
}

void fill_stripe(uint16_t *target, const uint16_t *pixels, int side, int width, int border, int y, int rows) {
  for (int row = 0; row < rows; ++row) {
    auto *out = target + row * width;
    const int src = y + row - border;
    if (src < 0 || src >= side) {
      std::fill_n(out, width, 0);
    } else {
      if (border) out[0] = out[width - 1] = 0;
      std::copy_n(pixels + src * side, side, out + border);
    }
  }
}

#if VP8_BOOT_PAIRING
void overlay_boot_prompt(uint16_t *target, int width, int y, int rows,uint16_t white=UINT16_MAX) {
  struct Glyph { char letter; std::array<uint8_t, 7> mask; };
  constexpr Glyph glyphs[]{
    {'B', {30, 17, 17, 30, 17, 17, 30}}, {'C', {14, 17, 16, 16, 16, 17, 14}},
    {'E', {31, 16, 16, 30, 16, 16, 31}}, {'N', {17, 25, 25, 21, 19, 19, 17}},
    {'O', {14, 17, 17, 17, 17, 17, 14}}, {'P', {30, 17, 17, 30, 16, 16, 16}},
    {'R', {30, 17, 17, 30, 20, 18, 17}}, {'S', {15, 16, 16, 14, 1, 1, 30}},
    {'T', {31, 4, 4, 4, 4, 4, 4}},
  };
  constexpr std::string_view message = "PRESS BOOT ONCE";
  constexpr int scale = 4, pitch = 6 * scale, text_width = message.size() * pitch;
  const int left = (width - text_width) / 2, top = width / 2 - 14;
  for (int row = 0; row < rows; ++row) {
    const int offset = y + row - top;
    if (offset < -10 || offset >= 7 * scale + 10) continue;
    auto *line = target + row * width + left;
    std::fill_n(line - 8, text_width + 16, 0);
    if (offset < 0 || offset >= 7 * scale) continue;
    for (size_t i = 0; i < message.size(); ++i) {
      const auto glyph = std::find_if(std::begin(glyphs), std::end(glyphs),
        [letter = message[i]](const Glyph &entry) { return entry.letter == letter; });
      if (glyph == std::end(glyphs)) continue;
      const auto mask = glyph->mask[offset / scale];
      for (int col = 0; col < 5; ++col)
        if (mask & (16 >> col)) std::fill_n(line + i * pitch + col * scale, scale, white);
    }
  }
}
#endif

#if VP8_SLEEP_WAKE
// Exactly one presenter: the playback owner for all three sleep clips, otherwise the joined worker.
using vp8_daily::SleepStep;
bool sleep_step(SleepStep step) {
  return vp8_daily::sleep_guard.advance(step, unsigned(esp_timer_get_time() / 1000));
}
int panel_appearance = vp8_daily::AppearanceRamp::awake;
int displayed_sleep_side = vp8_daily::SleepScale::native_side;
vp8_daily::SleepScale sleep_scale;
vp8_daily::SleepDrift sleep_drift;
#if PET_AQUARIUM
vp8_daily::PanelPower panel_power{0}; // panel init leaves brightness off
vp8_daily::DisplayProfile profile;
vp8_daily::BrightnessScale brightness_scale;
vp8_daily::ScreenTone current_tone;
vp8_daily::ScreenFilter screen_filter;
uint8_t panel_base = round_display_normal_brightness;

void load_profile() {
  nvs_handle_t handle;
  if (nvs_flash_init() != ESP_OK || nvs_open("pet_display", NVS_READONLY, &handle) != ESP_OK) return;
  vp8_daily::DisplayProfile saved;
  size_t size = sizeof(saved);
  if (nvs_get_blob(handle, "profile1", &saved, &size) == ESP_OK && size == sizeof(saved) && saved.valid())
    profile = saved;
  nvs_close(handle);
}

bool save_profile(const vp8_daily::DisplayProfile &next) {
  nvs_handle_t handle;
  if (nvs_open("pet_display", NVS_READWRITE, &handle) != ESP_OK) return false;
  const bool ok = nvs_set_blob(handle, "profile1", &next, sizeof(next)) == ESP_OK && nvs_commit(handle) == ESP_OK;
  nvs_close(handle);
  return ok;
}

void update_profile(int64_t now, vp8_daily::DisplayEditor *preview = nullptr, bool immediate = false) {
  const auto minute = vp8_ota::desktop_status().minute;
  auto tone = profile.tone(minute);
  int percent = profile.percent(minute);
  if (preview && now < preview->preview_until) {
    if (preview->active == vp8_daily::FocusControl::warmth_slider) tone.warmth = preview->draft.warmth;
    else percent = preview->amount();
    immediate = true;
  }
  brightness_scale.set(percent, now, immediate);
  current_tone = tone;
  screen_filter.prepare(tone);
}
#else
vp8_daily::PanelPower panel_power{round_display_normal_brightness};
#endif

bool panel_enable(bool on) {
  return panel_power.enable(on, [](bool enabled) {
    const bool ok = esp_lcd_panel_disp_on_off(panel, enabled) == ESP_OK;
    if (ok) printf("@VP8_SLEEP PANEL on=%d\n", int(enabled));
    return ok;
  });
}

bool panel_brightness(uint8_t value) {
#if PET_AQUARIUM
  panel_base = value;
  value = vp8_daily::scaled_brightness(value, brightness_scale.value(esp_timer_get_time()));
#endif
  return panel_enable(true) && panel_power.brightness(value, [](uint8_t brightness) {
    return round_display_brightness(brightness) == ESP_OK;
  });
}

#if PET_AQUARIUM
vp8_daily::DisplaySettings &display_settings() {
  // First accessed by the playback owner after NVS initialization.
  static vp8_daily::DisplaySettings settings = [] {
    vp8_daily::DisplaySettings saved;
    nvs_handle_t handle;
    if (nvs_open("pet_display", NVS_READONLY, &handle) == ESP_OK) {
      uint8_t value{};
      if (nvs_get_u8(handle, "off_min", &value) == ESP_OK && saved.valid(value)) saved.minutes = value;
      nvs_close(handle);
    }
    return saved;
  }();
  return settings;
}

bool save_timeout(uint8_t minutes) {
  nvs_handle_t handle;
  if (nvs_open("pet_display", NVS_READWRITE, &handle) != ESP_OK) return false;
  const bool saved = nvs_set_u8(handle, "off_min", minutes) == ESP_OK && nvs_commit(handle) == ESP_OK;
  nvs_close(handle);
  return saved;
}
#endif

bool set_panel_appearance(int level) {
  using vp8_daily::AppearanceRamp;
  const auto brightness = AppearanceRamp::brightness(level, round_display_normal_brightness);
  if (!panel_brightness(brightness)) return false;
  panel_appearance = level;
  return true;
}
#endif

#if PET_FRAME_REGIONS && PET_AQUARIUM
struct SpinnerBands {
  const vp8_daily::Spinner &state;
  vp8_daily::RotorAtlas &atlas;
  vp8_daily::FocusCanvas &canvas;
  vp8_daily::RotorAtlas::Pose pose;
  bool active;
  bool direct;
  vp8_daily::FrameRegion area;
  int64_t paint{}, dma{}, filter{};
  vp8_daily::SpinnerWake wake{};
  void draw(uint16_t *out,int y,int rows) {
    const auto before=esp_timer_get_time();
    vp8_daily::FocusCanvas::rotor_band(out,y,rows,state,atlas,pose,area);
    paint+=esp_timer_get_time()-before;
  }
};
#endif

bool present(unsigned side, const uint16_t *pixels
#if VP8_FOCUS_MENU
             , bool desktop = false
#endif
#if PET_AQUARIUM
             , const vp8_daily::Aquarium::Rims *aquarium_pixels = nullptr
#endif
#if VP8_SLEEP_WAKE
             , vp8_daily::PixelOffset shift = {}
#endif
#if PET_FRAME_REGIONS
             , vp8_daily::FrameRegion area = {}
             , vp8_daily::SleepStats *stats = nullptr, unsigned stage = 0, bool yield_input = false
#if PET_AQUARIUM
             , SpinnerBands *bands = nullptr, bool toned = false, const vp8_daily::SpinnerPicker *cards = nullptr
#endif
#endif
             ) {
#if PET_AQUARIUM
#if !PET_FRAME_REGIONS
  constexpr bool toned=false;
#endif
  const auto *fish_filter=aquarium_pixels && screen_filter.active() ? &screen_filter : nullptr;
#endif
  const int base = (466 - side) / 2;
  const int x = base & ~1, width = side + 2 * (base - x);
#if VP8_SLEEP_WAKE
  using vp8_daily::SleepScale;
  const int visible = side == SleepScale::native_side ? SleepScale::side_for(panel_appearance) : int(side);
  if (visible != int(side)) sleep_scale.prepare(visible);
#endif
#if VP8_PIPELINE
  // Same panel gap as round_display; 0x3C resumes the same window on CO5300.
  const auto window = [](uint32_t cmd, int low, int end) {
    const uint8_t address[]{uint8_t(low >> 8), uint8_t(low), uint8_t((end - 1) >> 8), uint8_t(end - 1)};
    return esp_lcd_panel_io_tx_param(raw_io, 0x02000000 | (cmd << 8), address, sizeof(address)) == ESP_OK;
  };
  unsigned index = 0;
  bool pending = false;
  bool ok = true;
  const auto wait = [&] {
#if PET_FRAME_REGIONS
    const auto before = stats
#if PET_AQUARIUM
        || bands
#endif
        ? esp_timer_get_time() : 0;
#endif
    const bool ready = xSemaphoreTake(dma_done, pdMS_TO_TICKS(1000)) == pdTRUE;
#if PET_FRAME_REGIONS
    if (stats) stats->wait_us += unsigned(esp_timer_get_time() - before);
#if PET_AQUARIUM
    if (bands) {
      const auto after=esp_timer_get_time();
      bands->dma+=after-before;
      if (ready) bands->wake.observe(uint32_t(before),spinner_dma_at.load(std::memory_order_relaxed),uint32_t(after));
    }
#endif
#endif
    return ready;
  };
#endif
#if VP8_BOOT_PAIRING
  const auto prompt = side == visual_side ? vp8_ota::pairing_prompt() : 0;
#endif
#if VP8_FOCUS_MENU
  const bool overlays = desktop && side == vp8_daily::focus_canvas && !prompt;
#if PET_AUDIO_CUES
  const bool draw_voice = overlays && voice_mode.load();
  const auto voice_state = round_audio::voice_state();
  auto caption = draw_voice ? voice_caption(voice_state) : std::u32string_view{};
  bool recording = voice_state == round_audio::VoiceState::recording;
#if PET_CHAT_PREVIEW
  if (draw_voice && chat_mode.load()) {
    const auto state = round_audio::chat_state();
    caption = chat_caption(state);
    recording = state == round_audio::ChatState::listening;
  }
#endif
#endif
  [[maybe_unused]] const bool overlay_changed = overlays &&
      desktop_arc->update(vp8_ota::desktop_status(), desktop_focus_seconds.load(std::memory_order_relaxed),
                          esp_timer_get_time());
#endif
  int top = 0, bottom = width;
#if VP8_PIPELINE
  int left = 0, columns = width;
#endif
#if PET_FRAME_REGIONS
  static vp8_daily::ScreenTone last_tone{};
  static bool previous_transient{};
  static int last_visible{};
  static vp8_daily::PixelOffset last_shift{};
  const bool moved = visible != last_visible || shift != last_shift;
  last_visible = visible;
  last_shift = shift;
  if (visible == SleepScale::dim_side) area = sleep_scale.dim_window(area, shift);
  bool transient = prompt || side != 400 ||
                   (visible != int(side) && visible != SleepScale::dim_side);
#if PET_AUDIO_CUES
  transient |= draw_voice;
#endif
  if (!moved && !transient && !previous_transient && !overlay_changed && current_tone == last_tone) {
    top = area.top;
    bottom = area.bottom;
    left = area.left;
    columns = area.width();
  }
#if PET_AQUARIUM
  if (aquarium_pixels && !aquarium_pixels->empty() && !prompt && !moved && current_tone == last_tone) {
    left = aquarium_pixels->left;
    columns = aquarium_pixels->right-left;
    top = aquarium_pixels->top;
    bottom = aquarium_pixels->bottom;
  }
#endif
  previous_transient = transient;
  last_tone = current_tone;
#endif
#if VP8_PIPELINE
#if PET_FRAME_REGIONS && PET_AQUARIUM
  const DisplayDmaScope display_dma(bands != nullptr);
  // A prompt or tone transition can expand the window after preparation.
  if (bands && bands->active &&
      (top!=bands->area.top || bottom!=bands->area.bottom || left!=bands->area.left || columns!=bands->area.width())) {
    bands->active=false;
    bands->canvas.rotor(bands->state,&bands->atlas,true);
  }
#endif
  if (!window(0x2a, x + left + 6, x + left + 6 + columns) ||
      !window(0x2b, x + top, x + bottom)) return false;
  // Both address commands drain previous transactions before reuse.
  while (xSemaphoreTake(dma_done, 0) == pdTRUE) {}
#endif
  for (int y = top; y < bottom; y += strip) {
    const int rows = std::min(int(strip), bottom - y);
#if VP8_PIPELINE
    auto *out = index++ % 2 ? stripe_extra : stripe;
#if PET_AQUARIUM
#if PET_FRAME_REGIONS
    const bool direct = columns != width && visible == 400 && !aquarium_pixels &&
        (!overlays || !desktop_arc->intersects(y - (base - x), rows));
    if (cards) cards->band(out,pixels,y,rows);
    else if (bands && bands->active) {
      // The first strip (two for hybrid) was drawn before the TE wait. Reuse a buffer only
      // after the preceding iteration has consumed its DMA completion.
      using Canvas=vp8_daily::FocusCanvas;
      static_assert((Canvas::rotor_top-44)%strip==0 && (Canvas::rotor_bottom-44)%strip==0);
      if (!bands->direct && y>=Canvas::rotor_top && y<Canvas::rotor_bottom) area.copy_native(out,pixels,y,rows);
      else if (y>=top+(bands->direct ? 1 : 2)*int(strip)) bands->draw(out,y,rows);
    } else if (direct) area.copy_native(out, pixels, y, rows);
    else
#endif
    if (aquarium_pixels) {
      if (aquarium_pixels->canvas) aquarium_pixels->compose_rows(y,rows);
      vp8_daily::Aquarium::expand_rows(out, pixels, y, rows, left, columns, fish_filter);
      aquarium_pixels->paint(out,y,rows,left,columns,pixels,fish_filter);
    }
    else
#endif
#if VP8_SLEEP_WAKE
    if (visible != int(side)) {
      for (int row = 0; row < rows; ++row)
        sleep_scale.row(out + row * columns, pixels, width, base - x, y + row, shift, left, columns);
    } else
#endif
      fill_stripe(out, pixels, side, width, base - x, y, rows);
#if VP8_BOOT_PAIRING
    if (prompt) {
      uint16_t white=UINT16_MAX;
#if PET_AQUARIUM
      if ((toned || fish_filter) && screen_filter.active()) white=screen_filter.map(white);
#endif
      overlay_boot_prompt(out,width,y,rows,white);
    }
#endif
#if VP8_FOCUS_MENU
    if (overlays
#if PET_FRAME_REGIONS
        && !direct
#endif
        ) {
      const int border = base - x;
      desktop_arc->draw(out + border, width, y - border, rows);
#if PET_AUDIO_CUES
      if (draw_voice)
        vp8_daily::FocusCanvas(out + border, width, y - border, rows)
            .voice_hint(caption, recording);
#endif
    }
#endif
#if PET_AQUARIUM
#if PET_FRAME_REGIONS
    if (!aquarium_pixels && !direct && visible == int(side) && columns != width) area.pack(out, rows);
#endif
    if (!toned && !fish_filter) screen_filter.apply(out, rows * columns);
#endif
    // Prepare the next stripe during DMA, but wait before taking the SPI lock.
    if (pending && !wait()) return false;
    pending = false;
    const int command = y == top ? 0x32002c00 : 0x32003c00;
    if (esp_lcd_panel_io_tx_color(raw_io, command, out, size_t(rows) * columns * 2) != ESP_OK) {
      ok = false;
      break;
    }
    pending = true;
#if PET_FRAME_REGIONS
    // Only the inline presenter owns input. Finish the whole panel window before cancelling.
    if (stats && stage != vp8_daily::sleep_loop_index && daily_input == vp8_daily::Input::none) {
      const auto now = esp_timer_get_time();
      if (stats->poll_due(now)) {
        stats->poll(now);
        poll_daily_input(stage, yield_input);
        stats->input_us += unsigned(esp_timer_get_time() - now);
      }
    }
#endif
#else
    fill_stripe(stripe, pixels, side, width, base - x, y, rows);
    if (!push(x, x + y, width, rows)) return false;
#endif
  }
#if VP8_PIPELINE
  const bool displayed = (!pending || wait()) && ok;
#if VP8_SLEEP_WAKE
  if (displayed && side == SleepScale::native_side && visible != displayed_sleep_side) {
    displayed_sleep_side = visible;
    if (visible == SleepScale::dim_side || visible == SleepScale::native_side)
      printf("@VP8_SLEEP SIZE side=%d origin=%d\n", visible, (466 - visible) / 2);
  }
#endif
#if VP8_BOOT_PAIRING
  if (displayed && prompt) vp8_ota::pairing_prompt_drawn(prompt);
#endif
  return displayed;
#else
  return true;
#endif
}

#if VP8_FOCUS_MENU
#if PET_AQUARIUM
constexpr char aquarium_preferences[] = "pet_aquarium";
constexpr char aquarium_theme_key[] = "theme";

vp8_daily::AquariumTheme load_aquarium_theme() {
  using namespace vp8_daily;
  nvs_handle_t handle;
  uint8_t value = 0;
  if (nvs_open(aquarium_preferences, NVS_READONLY, &handle) == ESP_OK) {
    const auto result = nvs_get_u8(handle, aquarium_theme_key, &value);
    nvs_close(handle);
    if (result == ESP_OK && value < aquarium_theme_count) return AquariumTheme(value);
  }
  return AquariumTheme::reef;
}

void save_aquarium_theme(vp8_daily::AquariumTheme theme) {
  nvs_handle_t handle;
  if (nvs_open(aquarium_preferences, NVS_READWRITE, &handle) == ESP_OK) {
    const bool saved = nvs_set_u8(handle, aquarium_theme_key, uint8_t(theme)) == ESP_OK && nvs_commit(handle) == ESP_OK;
    nvs_close(handle);
    if (saved) return;
  }
  puts("@PET_AQUARIUM THEME_SAVE_FAILED");
}

constexpr char spinner_preferences[]="pet_spinner";
unsigned load_spinner_theme() {
  nvs_handle_t handle;
  uint8_t value=0;
  if (nvs_open(spinner_preferences,NVS_READONLY,&handle)!=ESP_OK) return 0;
  const auto result=nvs_get_u8(handle,"theme",&value);
  nvs_close(handle);
  return result==ESP_OK && value<vp8_daily::SpinnerPicker::count ? value : 0;
}
void save_spinner_theme(unsigned theme) {
  nvs_handle_t handle;
  if (nvs_open(spinner_preferences,NVS_READWRITE,&handle)==ESP_OK) {
    const bool ok=nvs_set_u8(handle,"theme",uint8_t(theme))==ESP_OK && nvs_commit(handle)==ESP_OK;
    nvs_close(handle);
    if (ok) return;
  }
  puts("@VP8_SPINNER_THEME_SAVE_FAILED");
}
#endif

#if PET_RESOURCES && PET_AUDIO_CUES && PET_AQUARIUM
#include "music_view.inc"
#endif

vp8_daily::FocusControl show_focus_menu(vp8_daily::FocusTimer &timer, vp8_daily::FocusPage page,
                                       [[maybe_unused]] const vp8_ota::MusicLoader &load_music) {
  using namespace vp8_daily;
#if PET_AUDIO_CUES
  leave_voice();
#endif
  touch_gesture = {};
  wake_contact = {};
  desktop_focus_touch = {};
  wait_for_pet_release = true;
#if PET_AQUARIUM
  update_profile(esp_timer_get_time());
#endif
  if (!set_panel_appearance(AppearanceRamp::awake)) {
    puts("@VP8_MENU BRIGHTNESS_FAILED");
    return FocusControl::none;
  }
  FocusCanvas screen{rgb};
  FocusTouch touch;
  bool redraw = true;
#if PET_FRAME_REGIONS
  bool menu_valid = false;
  static_assert(i420_bytes >= 160000);
#endif
  MenuBootKey boot_key;
  MenuIdle menu_idle{esp_timer_get_time()};
  uint8_t timeout_minutes = 0;
  bool save_failed = false;
#if PET_AQUARIUM
  timeout_minutes = display_settings().minutes;
  DisplayEditor editor{profile};
  auto drawn_tone = current_tone;
#endif
  auto highlighted = FocusControl::pet;
  const auto go_back = [&] {
#if PET_AQUARIUM
    if (adjustable(page)) update_profile(esp_timer_get_time(), nullptr, true);
    editor = DisplayEditor{profile};
    save_failed = false;
    if (page == FocusPage::spinner) highlighted = FocusControl::spinner;
    if (page == FocusPage::aquarium) highlighted = FocusControl::aquarium;
    if (page == FocusPage::toys) highlighted = FocusControl::toys;
    if (page == FocusPage::display) highlighted = FocusControl::display;
#endif
    if (page == FocusPage::settings) highlighted = FocusControl::settings;
    page = menu_parent(page);
    touch = {};
    boot_key = {};
    redraw = true;
  };
  int previous_seconds = -1;
  std::optional<bool> previous_online;
  std::optional<int> previous_volume;
  PlayerDisplay previous_player{};
#if PET_RESOURCES && PET_AUDIO_CUES && PET_AQUARIUM
  std::optional<MusicView> music_view;
#endif
#if PET_AQUARIUM
  static_assert(visual_side * visual_side >= 3 * Aquarium::side * Aquarium::side);
  static auto aquarium_theme = load_aquarium_theme();
  static Spinner spinner;
  static unsigned spinner_theme=load_spinner_theme();
  static_assert(SpinnerPicker::bytes<=i420_bytes && SpinnerPicker::rows<=strip && buffer_count>=3);
  auto *const previews=reinterpret_cast<uint16_t *>(yuv_slots[2]);
  SpinnerPicker picker;
  unsigned spinner_full=0, spinner_rebuild=0, peak_path=0, build_max=0;
  SpinnerScan scan;
  SpinnerTiming timing;
  SpinnerWake wake;
#if PET_FRAME_REGIONS
  static_assert(RotorAtlas::first_bytes<=i420_bytes && RotorAtlas::second_bytes<=i420_bytes);
  RotorAtlas atlas{reinterpret_cast<uint16_t *>(yuv_slots[0]),reinterpret_cast<uint16_t *>(yuv_slots[1])};
#endif
  int64_t spinner_frame = 0, spinner_sent = 0;
  float drawn_angle = 0;
  int drawn_trail = 0;
  unsigned spinner_intervals = 0;
  int64_t spinner_elapsed = 0, spinner_peak = 0;
  const auto report_spinner = [&](bool final) {
        printf("@VP8_WAKE waits=%u avg_us=%u max_us=%u\n",unsigned(wake.count),wake.mean(),unsigned(wake.peak));
        const auto &cost=scan.costs;
        printf("@VP8_PROBE prep=%u draw=%u dma=%u filter=%u tx=%u input=%u pixels=%u rejected=%u retries=%u longest=%u\n",
               scan.average(cost.prep),scan.average(cost.draw),scan.average(cost.dma),
               scan.average(cost.filter),scan.average(cost.tx),scan.average(cost.input),
               scan.average(cost.pixels),scan.rejected,scan.retries,scan.longest);
        printf("@VP8_CADENCE trials=%u max_us=%lld singles=%u short=%u swipes=%u settle=%u ends=%u\n",
               scan.trials,(long long)scan.trial_max,scan.singles,scan.short_intervals,
               picker.swipes,picker.returns,picker.ends);
        printf("@VP8_THEMES full=%u rebuild=%u build_max=%u peak_path=%u\n",
               spinner_full,spinner_rebuild,build_max,peak_path);
        printf("@VP8_MOTION drag=%u drag_us=%lld drag_late=%u trail=%u trail_us=%lld trail_late=%u\n",
               timing.drag.count,(long long)timing.drag.elapsed,timing.drag.late,
               timing.trail.count,(long long)timing.trail.elapsed,timing.trail.late);
        printf("@VP8_PACING slow=%u slow_us=%lld slow_late=%u fast=%u fast_us=%lld fast_late=%u input=%lld prep=%lld hold=%lld tx=%lld\n",
               timing.slow.count,(long long)timing.slow.elapsed,timing.slow.late,
               timing.fast.count,(long long)timing.fast.elapsed,timing.fast.late,
               (long long)timing.input,(long long)timing.prepare,(long long)timing.hold,(long long)timing.transfer);
        printf("@VP8_BANDS frames=%u direct=%u paint=%u hold=%u dma=%u transfer=%u late=%u\n",
               scan.frames,scan.streamed,scan.mean(scan.cpu_us),scan.mean(scan.hold_us),
               scan.mean(scan.dma_us),scan.mean(scan.transfer_us),scan.late);
        printf("@VP8_SPINNER intervals=%u elapsed_us=%lld peak_us=%lld right=%u left=%u te=%d locked=%u free=%u tx_us=%d final=%d\n", spinner_intervals,
               (long long)spinner_elapsed, (long long)spinner_peak, spinner.right_pushes, spinner.left_pushes,
               scan.period, scan.locked, scan.missed, scan.max_transfer, int(final));
  };
  [[maybe_unused]] auto previous_rotor=RotorAtlas::full_area;
  unsigned fish_swipes{}, fish_returns{}, fish_ends{};
  Aquarium aquarium;
  AquariumTouch aquarium_touch;
  AquariumSelection aquarium_selection;
  bool aquarium_displayed = false;
  int64_t aquarium_frame = 0;
  Aquarium::Damage fish_damage;
  bool fish_flat=false;
  PageScan page_scan;
  PageIntervals fish_timing, cards_timing, zoom_timing;
  static_assert(Aquarium::Preview::bytes<=i420_bytes);
  Aquarium::Preview tank_preview{previews};
  const auto report_page = [&](const char *name,const PageIntervals &timing) {
    const unsigned n=timing.frames;
    if (n) printf("@VP8_COST %s=%u input=%u draw=%u hold=%u tx=%u\n",name,n,
                  timing.input/n,timing.draw/n,timing.hold/n,timing.tx/n);
    printf("@VP8_UI %s=%u elapsed_us=%lld peak_us=%lld locked=%u missed=%u\n",name,timing.count,
           (long long)timing.elapsed,(long long)timing.peak,page_scan.locked,page_scan.missed);
  };
  const auto sync_page = [&] {
    const auto ready=esp_timer_get_time();
    for (;;) {
      const auto edge=round_scan_edge();
      const auto at=esp_timer_get_time();
      const int wait=page_scan.wait(at,edge.at,edge.period_us);
      if (wait<=0 || at-ready+wait>SpinnerScan::wait_limit) {
        page_scan.sent(at,edge.at,edge.period_us,wait==0);
        return;
      }
      vTaskDelay(std::max<TickType_t>(1,pdMS_TO_TICKS(wait/1000)));
    }
  };
#endif
  for (;;) {
    const auto now = esp_timer_get_time();
    if (timer.expired(now) || vp8_ota::pairing_prompt()) break;
    const bool power_pressed = vp8_ota::take_menu_key();
    const bool boot_down = round_boot_key_pressed();
    const bool boot_pressed = boot_key.observe(boot_down, now);
    const auto sample = round_touch_read();
    const bool activity = power_pressed || boot_down || boot_pressed || (sample.valid && sample.pressed);
    const auto brightness = menu_idle.brightness(now, activity, round_display_normal_brightness);
#if PET_AQUARIUM
    update_profile(now, &editor);
    if (current_tone != drawn_tone) {
      redraw=true;
#if PET_FRAME_REGIONS
      atlas.theme=-1;
      picker.built=0;
      picker.dirty=true;
#endif
    }
#if PET_FRAME_REGIONS
    atlas.filter=picker.filter=screen_filter.active() ? &screen_filter : nullptr;
#endif
    drawn_tone = current_tone;
    const bool step_slider = adjustable(page) && !sample.pressed && !touch.held() && (power_pressed != boot_pressed);
#endif
    if (!panel_brightness(brightness) && !panel_brightness(brightness)) {
      puts("@VP8_MENU BRIGHTNESS_FAILED");
      break;
    }
#if PET_AUDIO_CUES
    if (page == FocusPage::volume || page == FocusPage::music) {
      if (power_pressed != boot_pressed && !vp8_ota::pairing_prompt()) {
        round_audio::step_volume(power_pressed);  // Upper PWR raises volume, lower BOOT lowers it.
        if (page == FocusPage::volume) round_audio::button();
      }
    } else
#endif
    if (power_pressed && !adjustable(page)) {
#if PET_AQUARIUM
      if (page==FocusPage::spinner && picker.visible) {
        if (picker.selection.open()) picker.cancel(now);
        boot_key={};
        continue;
      }
#if VP8_LOCAL_MOTION
      if (page == FocusPage::spinner) vp8_ota::spinner_sampling(false);
#endif
      if (page == FocusPage::spinner) round_spinner_scan(false);
      if (page == FocusPage::spinner && (spinner_intervals || picker.swipes || picker.returns || picker.ends)) {
        report_spinner(true);
      }
      if (page == FocusPage::aquarium && aquarium_selection.open()) {
        aquarium_selection.cancel(now);
        aquarium_touch = {};
        boot_key = {};
        redraw = true;
        continue;
      }
#endif
      if (page == FocusPage::launcher) break;
#if PET_AQUARIUM
      if (aquarium_displayed) {
        round_spinner_scan(false);
        report_page("tank_zoom",zoom_timing);
        report_page("tank_cards",cards_timing);
        report_page("fish",fish_timing);
        if (!blank()) break;
        aquarium_displayed = false;
      }
#endif
      go_back();
    }
#if VP8_SENSOR_QUERY
    vp8_ota::observe_touch(sample.valid, sample.pressed, sample.x, sample.y, now);
#endif
    std::optional<bool> online;
#if VP8_DESKTOP_INTERNET
    online = vp8_ota::menu_network_online();
#endif
    std::optional<int> volume;
#if PET_AUDIO_CUES
    if (round_audio::available()) volume = round_audio::volume_level();
#endif
    const bool network_available = online.has_value(), volume_available = volume.has_value();
    const bool touching = (!toy_surface(page) && touch.held()) || sample.pressed;
    if (touching && page != FocusPage::volume) boot_key = {};
    const auto available_highlight = honeycomb(page) ?
        launcher_selection(highlighted, network_available, volume_available, FocusControl::none, page) : highlighted;
    if (available_highlight != highlighted) {
      highlighted = available_highlight;
      redraw = true;
    }
    bool custom_touch = toy_surface(page);
#if PET_RESOURCES && PET_AUDIO_CUES && PET_AQUARIUM
    custom_touch |= page == FocusPage::music;
#endif
    auto selected = custom_touch ? FocusControl::none :
        touch.observe(page, sample.valid, sample.pressed, sample.x, sample.y, network_available, volume_available);
    if (vp8_ota::pairing_prompt()) break;
#if PET_AQUARIUM
    if (adjustable(page) && sample.valid && sample.pressed && slider(touch.captured_slider())) {
      const auto before = editor.draft;
      const auto active = editor.active;
      editor.drag(touch.captured_slider(), sample.x - focus_origin, now);
      redraw |= before != editor.draft || active != editor.active;
    }
    if (step_slider) editor.step(power_pressed ? 1 : -1, now);
    if (step_slider || slider(selected) || editor.select(page, selected)) {
      save_failed = !profile.commit(editor.draft, save_profile);
      if (save_failed) editor.restore(profile);
      redraw = true;
    }
    if (page == FocusPage::spinner) {
#if VP8_VPC1_USB_PROBE || VP8_VPC1_LAN
      vp8_ota::control_contact(sample.valid, sample.pressed);
      if (!sample.pressed && vp8_ota::control_turn(true)) break;
#endif

      const auto sampled=esp_timer_get_time();
      const auto event=picker.observe(sampled,sample.valid,sample.pressed,sample.x,sample.y,boot_pressed);
      if (event==AquariumTouch::Event::open_picker) {
        if (spinner_sent && spinner_intervals) report_spinner(false);
        page_scan={};
        cards_timing=zoom_timing={};
        spinner_sent=scan.target=0;
        scan.run=scan.consecutive=0;
        scan.fast=false;
        spinner={};
        spinner.theme=spinner_theme;
#if VP8_LOCAL_MOTION
        vp8_ota::spinner_sampling(false);
#endif
      }
      if (picker.visible) {
        if (event==AquariumTouch::Event::confirm && spinner_theme!=picker.selection.shown()) {
          spinner_theme=picker.selection.shown();
          save_spinner_theme(spinner_theme);
        }
        if (picker.finished(sampled)) {
          report_page("rotor_zoom",zoom_timing);
          report_page("rotor_cards",cards_timing);
          picker.visible=false;
          picker.touch={};
          spinner.theme=spinner_theme;
          spinner.quiet_until=sampled+150000;
          boot_key={};
          redraw=true;
#if VP8_LOCAL_MOTION
          vp8_ota::spinner_sampling(true);
#endif
          continue;
        }
        if (!picker.ready()) {
          picker.prepare(previews,stripe);
        } else if ((picker.due(sampled,page_scan.next ? 0 : 33333) &&
                   (picker.dirty || page_scan.due(sampled,picker.rendered))) || redraw) {
          const auto paint=esp_timer_get_time();
#if PET_FRAME_REGIONS
          const bool partial=picker.draw(rgb,previews,sampled,true);
#else
          const bool partial=picker.draw(rgb,previews,sampled);
#endif
          // Capture motion during composition without consuming a release
          // or issuing a command in the middle of a display transaction.
          if (picker.selection.open() && esp_timer_get_time()-sampled>5000) {
            const auto extra=round_touch_read();
            if (extra.valid && extra.pressed)
              picker.swipe.observe(esp_timer_get_time(),true,true,extra.x,extra.y);
          }
          const auto ready=esp_timer_get_time();
          auto send=ready;
#if PET_FRAME_REGIONS
          // At fixed scale only the rings and the page dots can move.
          const FrameRegion cards=partial ? FrameRegion{0,76,402,364} : FrameRegion{};
          if (partial) { sync_page(); send=esp_timer_get_time(); }
          else page_scan.next=0;
          if (!present(focus_canvas,partial ? previews : rgb,false,nullptr,{},cards,nullptr,0,false,
                       nullptr,true,partial ? &picker : nullptr)) break;
#else
          if (!present(focus_canvas,rgb)) break;
#endif
          const auto end=esp_timer_get_time();
          auto &timing=partial ? cards_timing : zoom_timing;
          timing.costs(now,paint,ready,send,end);
          timing.observe(end);
          (partial ? zoom_timing : cards_timing).pause();
          redraw=false;
        } else if (!picker.selection.moving(picker.rendered) && picker.last_drag==picker.swipe.drag()) {
          zoom_timing.pause();
          cards_timing.pause();
        }
        if (!page_scan.next || !picker.ready() || !picker.due(esp_timer_get_time(),0) || esp_timer_get_time()<page_scan.prepare_at())
          vTaskDelay(picker.ready() && !picker.swipe.down && !picker.selection.moving(sampled)
                       ? std::max<TickType_t>(1,pdMS_TO_TICKS(3)) : 1);
        continue;
      }
      const bool brake = spinner.brake;
      spinner.step(sampled, sample.valid, sample.pressed, sample.x, sample.y, {});
#if VP8_LOCAL_MOTION
      for (;;) {
        const auto motion=vp8_ota::spinner_motion(sampled);
        if (!motion.at) break;
        spinner.observe(sampled,motion);
      }
#endif
      const bool moving = spinner.speed != 0;
      const bool stopped=!moving && spinner_sent && spinner_intervals;
      if (!moving) {
        spinner_sent = 0;
        scan.target = 0;
        scan.run=scan.consecutive=0;
        scan.fast=false;
      }
      const auto decision=esp_timer_get_time();
      bool painted = false;
      if (redraw || brake != spinner.brake ||
          ((spinner.angle != drawn_angle || spinner.trail() != drawn_trail) &&
           (!moving || scan.due(decision,spinner_frame)))) {
        spinner_frame = decision;
        drawn_angle = spinner.angle;
        drawn_trail = spinner.trail();
        painted = true;
#if PET_FRAME_REGIONS
        const auto paint_start=esp_timer_get_time();
        const bool building=atlas.theme!=int(spinner.theme);
        const bool stream=!redraw && moving && atlas.prepared(spinner) && scan.streaming();
        scan.select(spinner.tracking,std::abs(spinner.speed)>=9.f);
        const bool direct=scan.probe(stream && !spinner.brake && (!spinner.down || spinner.tracking));
        const RotorAtlas::Pose pose(spinner,stream ? scan.lead(sampled) : 0);
        const auto bounds=RotorAtlas::bounds(pose);
        const auto area=direct ? RotorAtlas::damage(previous_rotor,bounds) : RotorAtlas::full_area;
        SpinnerBands bands{spinner,atlas,screen,pose,stream,direct,area};
        if (stream) {
          if (!direct) screen.rotor_center(spinner,atlas,bands.pose);
          bands.draw(stripe,area.top,strip);
          if (!direct) bands.draw(stripe_extra,44+strip,strip);
        } else screen.rotor(spinner,&atlas,redraw);
        bands.paint=0; // Prepainted bands are included in ready - paint_start.
        const auto ready=esp_timer_get_time();
        if (redraw) ++spinner_full;
        if (building) {
          ++spinner_rebuild;
          build_max=std::max(build_max,unsigned(ready-paint_start));
        }
        if (!redraw) {
          // Wait before opening the window, never in the middle of a transfer.
          for (;;) {
            const auto edge=round_scan_edge();
            const auto clock=esp_timer_get_time();
            const int wait=scan.delay(clock,edge.at,edge.period_us);
            if (wait<=0 || clock-ready+wait>SpinnerScan::wait_limit) {
              scan.submitted(clock,edge.at,edge.period_us,ready-paint_start,wait==0);
              break;
            }
            vTaskDelay(std::max<TickType_t>(1,pdMS_TO_TICKS(wait/1000)));
          }
        } else scan.target=0;
        const auto transfer_start=esp_timer_get_time();
        const FrameRegion rotor_area = redraw ? FrameRegion{} : area;
        const bool presented=present(focus_canvas,rgb,false,nullptr,{},rotor_area,nullptr,0,false,
                                     redraw ? nullptr : &bands,true);
        if (!presented) break;
        wake.merge(bands.wake);
        const auto transfer_us=esp_timer_get_time()-transfer_start;
        previous_rotor=bands.active ? bounds : RotorAtlas::full_area;
        if (!redraw) scan.record(ready-paint_start+bands.paint,transfer_start-ready,
                                 bands.dma,transfer_us,bands.active);
        if (direct && bands.active && scan.target && scan.period)
          scan.costs.add(ready-paint_start,bands.paint,bands.dma,bands.filter,transfer_us,
                         paint_start-now,area.width()*(area.bottom-area.top));
        scan.cadence(direct && bands.active,ready-paint_start,transfer_us,transfer_start);
#else
        screen.rotor(spinner);
        if (!present(focus_canvas, rgb)) break;
#endif
        const auto sent = esp_timer_get_time();
        if (moving && spinner_sent) {
          const auto interval = sent-spinner_sent;
          if (scan.period && interval>scan.period*5/2) ++scan.late;
          scan.interval(interval);
#if PET_FRAME_REGIONS
          if (interval>timing.peak)
            peak_path=unsigned(redraw) | (unsigned(building)<<1) | (unsigned(stream)<<2) |
                      (unsigned(stream && !bands.active)<<3);
          timing.motion(interval,scan.period,spinner.tracking,drawn_trail!=0);
          timing.observe(spinner_sent,paint_start,ready,transfer_start,sent,scan.period,
                         std::abs(spinner.speed)<9.f);
#endif
          spinner.delivered(interval);
          ++spinner_intervals;
          spinner_elapsed += interval;
          spinner_peak = std::max(spinner_peak, interval);
        }
        spinner_sent = moving ? sent : 0;
        redraw = false;
      }
      if (stopped) report_spinner(false);
      if (!painted && !moving && !picker.ready() && sample.valid)
        picker.prepare(previews,stripe);
      // DMA completion already yielded. If preparation is due, don't
      // spend another tick before reading touch and motion.
      if (!painted || !moving || !scan.target || (!scan.fast && esp_timer_get_time()+1000<scan.prepare_at()))
        vTaskDelay(moving ? 1 : std::max<TickType_t>(1,pdMS_TO_TICKS(8)));
      continue;
    }
    if (selected == FocusControl::aquarium) {
      page = FocusPage::aquarium;
      touch = {};
      boot_key = {};
      fish_swipes=fish_returns=fish_ends=0;
      aquarium = {};
      fish_damage = {};
      fish_flat=false;
      fish_timing = {};
      cards_timing = zoom_timing = {};
      tank_preview={previews};
      page_scan = {};
      round_spinner_scan(true);
      aquarium_touch = {};
      aquarium_selection = AquariumSelection(aquarium_theme);
      aquarium_frame = now;
#if PET_FRAME_REGIONS
      menu_valid = false;
#endif
      redraw = true;
    }
    if (page == FocusPage::aquarium) {
#if VP8_VPC1_USB_PROBE || VP8_VPC1_LAN
      vp8_ota::control_contact(sample.valid, sample.pressed);
      if (!touching && vp8_ota::control_turn(true)) break;
#endif
      using enum AquariumTouch::Event;
      auto event = aquarium_touch.observe(now, sample.valid, sample.pressed, sample.x, sample.y, aquarium_selection.open());
      if (aquarium_selection.open() && boot_pressed && !power_pressed && !aquarium_touch.held()) event = confirm;
      const auto prior=aquarium_selection.shown();
      switch (event) {
        case feed: aquarium.feed(aquarium_touch.x(), aquarium_touch.y(), aquarium_selection.shown()); break;
        case open_picker: aquarium_selection.begin(now); break;
        case previous: aquarium_selection.settle(-1, aquarium_touch.swipe_offset(), now); break;
        case next: aquarium_selection.settle(1, aquarium_touch.swipe_offset(), now); break;
        case settle: aquarium_selection.settle(0, aquarium_touch.swipe_offset(), now); break;
        case confirm:
          if (aquarium_selection.confirm(now)) {
            aquarium_theme = aquarium_selection.shown();
            save_aquarium_theme(aquarium_theme);
          }
          break;
        case none: break;
      }
      redraw |= event != none;
      if (event==previous || event==next || event==settle) {
        if (event==settle) ++fish_returns;
        else if (prior==aquarium_selection.shown()) ++fish_ends;
        else ++fish_swipes;
        printf("@VP8_FISH swipes=%u settle=%u ends=%u theme=%u\n",
               fish_swipes,fish_returns,fish_ends,unsigned(aquarium_selection.shown()));
      }
      const int drag = aquarium_selection.open() ? aquarium_touch.drag() : 0;
      const bool picking=aquarium_selection.open() || aquarium_selection.moving(now) || drag;
      const bool active=brightness==round_display_normal_brightness || aquarium_selection.moving(now) || drag;
      const bool due=active ? page_scan.due(now,aquarium_frame) : now-aquarium_frame>=Aquarium::dim_frame_us;
      if (redraw || due) {
        const auto paint=esp_timer_get_time();
        aquarium.step(float(now - aquarium_frame) / 1000000.f);
        aquarium_frame = now;
        const bool sliding=aquarium_selection.open() && (drag || aquarium_selection.moving(now)) &&
                           aquarium_selection.view(now,drag).side==AquariumSelection::preview_side;
        auto rims=aquarium.draw_selection(rgb, rgb + Aquarium::side * Aquarium::side, aquarium_selection,
                                          now, drag, sliding ? &tank_preview : nullptr,
                                          sliding && !redraw && fish_flat);
#if PET_FRAME_REGIONS
        if (rims.canvas) fish_damage.valid=false;
        else fish_damage.update(rims,rgb,rgb+2*Aquarium::side*Aquarium::side);
#endif
        if (aquarium_selection.open() && esp_timer_get_time()-now>5000) {
          const auto extra=round_touch_read();
          if (extra.valid && extra.pressed)
            aquarium_touch.observe(esp_timer_get_time(),true,true,extra.x,extra.y,true);
        }
        if (rims.empty() && !redraw) {
          vTaskDelay(1);
          continue;
        }
        const auto ready=esp_timer_get_time();
        if (active) sync_page();
        else page_scan.next=0;
        const auto send=esp_timer_get_time();
        bool ok=true;
#if PET_FRAME_REGIONS
        if (!redraw && !picking && active) {
          // Each present drains its last DMA before the next address window.
          for (const auto &w:fish_damage.windows) {
            if (w.empty()) continue;
            rims.left=w.left; rims.right=w.right;
            rims.top=w.top; rims.bottom=w.bottom;
            if (!present(Aquarium::panel_side,rgb,false,&rims)) { ok=false; break; }
          }
        } else
#endif
          ok=present(Aquarium::panel_side,rgb,false,&rims);
        if (!ok) {
          aquarium_displayed = false;  // A failed DMA handoff cannot be followed by another push.
          puts("@VP8_MENU DISPLAY_FAILED");
          break;
        }
        const int64_t completed=esp_timer_get_time();
        const bool zoom=picking && !sliding && aquarium_selection.moving(now);
        if (active && (!picking || sliding || zoom))
          (zoom ? zoom_timing : sliding ? cards_timing : fish_timing).costs(now,paint,ready,send,completed);
        if (zoom) zoom_timing.observe(completed);
        else zoom_timing.pause();
        if (active && !picking) fish_timing.observe(completed);
        else fish_timing.pause();
        if (sliding)
          cards_timing.observe(completed);
        else cards_timing.pause();
        fish_flat=sliding;
        aquarium_displayed = true;
        redraw = false;
      }
      // Keep polling input at least every 10 ms while there is time left.
      const auto deadline = !active ? aquarium_frame+Aquarium::dim_frame_us :
          page_scan.next ? page_scan.prepare_at() : aquarium_frame+33333;
      const auto left = deadline - esp_timer_get_time();
      if (left>0 || !page_scan.next || !active)
        vTaskDelay(std::max<TickType_t>(1, pdMS_TO_TICKS(std::clamp<int64_t>(left / 1000, 0, aquarium_selection.open() ? (aquarium_touch.held()?1:3) : 10))));
      continue;
    }
#endif
    if (selected == FocusControl::next_icon || selected == FocusControl::previous_icon) {
      highlighted = launcher_selection(highlighted, network_available, volume_available, selected, page);
      redraw = true;
      selected = FocusControl::none;
    } else if (boot_pressed && !power_pressed && !touching && !redraw) {
      selected = menu_confirmation(page, highlighted);
    }
    if (honeycomb(page) && selected != FocusControl::none && highlighted != selected) {
      highlighted = selected;
      redraw = true;
    }
#if PET_AUDIO_CUES
    if (selected == FocusControl::music) {
      page = FocusPage::music;
      touch = {};
      boot_key = {};
      redraw = true;
    }
#if PET_RESOURCES && PET_AUDIO_CUES && PET_AQUARIUM
    if (page == FocusPage::music) {
#if VP8_VPC1_USB_PROBE || VP8_VPC1_LAN
      vp8_ota::control_contact(sample.valid, sample.pressed);
      if (sample.valid && !sample.pressed && vp8_ota::control_turn(true)) break;
#endif
      if (!music_view) music_view.emplace().enter(load_music);
      if (music_view->input(now, sample.valid, sample.pressed, sample.x, sample.y)) {
        selected = FocusControl::back;
        round_audio::stop_music();
        music_view.reset();
      }
    }
#else
    if (page == FocusPage::music) {
      if (selected == FocusControl::track_toggle) round_audio::toggle_music();
      if (selected == FocusControl::track_previous || selected == FocusControl::track_next) {
        round_audio::skip_music(selected == FocusControl::track_next);
      }
      if (selected == FocusControl::back) round_audio::stop_music();
    }
#endif
    if (selected == FocusControl::voice
#if PET_CHAT_PREVIEW
        || selected == FocusControl::chat
#endif
    ) {
#if PET_CHAT_PREVIEW
      chat_mode.store(selected == FocusControl::chat);
#endif
      voice_last_contact = now;
      voice_retry.store(false);
      voice_mode.store(true);
      break;
    }
    if (selected != FocusControl::none && page != FocusPage::music) round_audio::button();
#endif
#if VP8_DESKTOP_INTERNET
    if (selected == FocusControl::network) vp8_ota::toggle_menu_network();
#endif
    if (selected == FocusControl::meal) {
      wait_for_pet_release = false;  // Both touch selection and BOOT confirm on release.
      return selected;
    }
    if (selected == FocusControl::pet) {
      wait_for_pet_release = false;
      break;
    }
    if (selected == FocusControl::back) go_back();
#if PET_AQUARIUM
    if (selected == FocusControl::toys) {
      page = FocusPage::toys;
      highlighted = FocusControl::aquarium;
      touch = {};
      boot_key = {};
      redraw = true;
    }
    if (selected == FocusControl::spinner) {
      page = FocusPage::spinner;
      spinner = {};
      spinner.theme=spinner_theme;
      picker={};
      picker.selection=SpinnerPicker::Selection(spinner_theme);
      spinner_full=spinner_rebuild=peak_path=build_max=0;
      scan = {};
      timing = {};
      wake = {};
      round_spinner_scan(true);
#if VP8_LOCAL_MOTION
      vp8_ota::spinner_sampling(true);
#endif
#if PET_FRAME_REGIONS
      atlas.theme=-1;
#endif
      spinner_intervals = 0;
      spinner_elapsed = spinner_peak = spinner_sent = 0;
      spinner_frame = now;
      touch = {};
      boot_key = {};
      redraw = true;
#if PET_FRAME_REGIONS
      menu_valid = false;
#endif
      continue;
    }
#endif
    if (selected == FocusControl::settings) {
      page = FocusPage::settings;
      highlighted = FocusControl::display;
      touch = {};
      boot_key = {};
      redraw = true;
    }
#if PET_AQUARIUM
    if (selected == FocusControl::display) {
      boot_key = {};
      touch = {};
      page = FocusPage::display;
      highlighted = FocusControl::brightness;
      save_failed = false;
      redraw = true;
    }
    for (size_t i = 0; i < display_items.size(); ++i) {
      if (selected != display_items[i]) continue;
      page = display_pages[i];
      editor = DisplayEditor{profile};
      if (page == FocusPage::night_shift) editor.active = FocusControl::warmth_slider;
      if (page == FocusPage::brightness && profile.automatic && profile.at_night(vp8_ota::desktop_status().minute))
        editor.active = FocusControl::night_slider;
      boot_key = {};
      touch = {};
      save_failed = false;
      redraw = true;
    }
    if (page == FocusPage::timeout) {
      for (size_t i = 0; i < display_choices.size(); ++i) {
        if (selected != display_choices[i]) continue;
        auto &settings = display_settings();
        save_failed = !settings.select(off_minutes[i], save_timeout);
        timeout_minutes = settings.minutes;
        redraw = true;
      }
    }
#endif
    if (selected == FocusControl::volume) {
      boot_key = {};
      touch = {};
      page = FocusPage::volume;
      redraw = true;
    }
    if (selected == FocusControl::focus) {
      boot_key = {};
      touch = {};
      page = FocusPage::timer;
      redraw = true;
      puts("@VP8_MENU FOCUS");
    }
    if (selected == FocusControl::timer_button) {
      if (timer.active()) {
        timer.cancel();
        puts("@VP8_FOCUS CANCEL");
      } else {
        timer.start(now);
        puts("@VP8_FOCUS START seconds=1500");
      }
      break;
    }
    PlayerDisplay player{};
#if PET_AUDIO_CUES
    if (page == FocusPage::music) {
      if (!volume) break;
      round_audio::service_music();
      const auto pos = round_audio::music_position();
      const unsigned total = round_audio::music_blocks(pos.track);
#if PET_RESOURCES && PET_AUDIO_CUES && PET_AQUARIUM
      redraw |= music_view->due(now, pos.playing);
      player = {pos.track, 0, total / 125, 0, pos.playing};
#else
      // Each 128-frame block is 8 ms. The display follows submitted blocks.
      player = {pos.track, pos.block / 125, total / 125, total ? 216 * pos.block / total : 0, pos.playing};
#endif
    }
#endif
    const auto seconds = timer.remaining(now);
    if (redraw || (page == FocusPage::timer && seconds != previous_seconds) ||
        (page == FocusPage::music && (player != previous_player || volume != previous_volume)) ||
        (page == FocusPage::volume && volume != previous_volume) ||
        (honeycomb(page) && (online != previous_online || volume.has_value() != previous_volume.has_value()))) {
#if PET_AQUARIUM
      update_profile(esp_timer_get_time(), &editor, save_failed);
      if (!panel_brightness(brightness)) break;
      drawn_tone = current_tone;
#if PET_RESOURCES && PET_AUDIO_CUES && PET_AQUARIUM
      if (page == FocusPage::music) music_view->draw(now, previews, !volume.value_or(0));
      else
#endif
        screen.draw(page, seconds, timer.active(), online, volume, highlighted, player, timeout_minutes, save_failed, editor);
#else
      screen.draw(page, seconds, timer.active(), online, volume, highlighted, player, timeout_minutes, save_failed);
#endif
#if PET_FRAME_REGIONS
      const auto area = menu_changes(rgb, yuv_slots[0], yuv_slots[1], menu_valid);
      menu_valid = true;
      if (!present(focus_canvas, rgb, false, nullptr, {}, area)) {
#else
      if (!present(focus_canvas, rgb)) {
#endif
        puts("@VP8_MENU DISPLAY_FAILED");
        break;
      }
      previous_player = player;
      previous_seconds = seconds;
      previous_online = online;
      previous_volume = volume;
      redraw = false;
    }
    // Account for time spent painting during a gesture. Always yield at least one tick.
    const auto pause_ms = touching ? std::max<int64_t>(0, 16 - (esp_timer_get_time()-now)/1000) : 20;
    vTaskDelay(std::max<TickType_t>(1,pdMS_TO_TICKS(pause_ms)));
  }
#if PET_AUDIO_CUES
  if (page == FocusPage::music) round_audio::stop_music();
#endif
#if PET_AQUARIUM
#if VP8_LOCAL_MOTION
  if (page==FocusPage::spinner) vp8_ota::spinner_sampling(false);
#endif
  if (page==FocusPage::spinner || page==FocusPage::aquarium) round_spinner_scan(false);
  // Pairing and timer expiry can interrupt a drag before release.
  if (adjustable(page)) {
    update_profile(esp_timer_get_time(), nullptr, true);
    if (!panel_brightness(round_display_normal_brightness)) puts("@VP8_MENU BRIGHTNESS_FAILED");
  }
  if (aquarium_displayed && !blank()) puts("@PET_AQUARIUM CLEAR_FAILED");
#endif
  return FocusControl::none;
}
#endif

bool pixels_match(const vpx_image_t &image, unsigned side, const char *expected) {
  pet::Sha256 hash;
  for (unsigned p = 0; p < 3; ++p) {
    const unsigned width = p ? side / 2 : side;
    for (unsigned y = 0; y < width; ++y) hash.update(image.planes[p] + y * image.stride[p], width);
  }
  uint8_t digest[32];
  hash.finish(digest);
  char hex[65];
  for (unsigned i = 0; i < 32; ++i) std::snprintf(hex + 2 * i, 3, "%02x", digest[i]);
  return !std::strcmp(hex, expected);
}

void convert(const vpx_image_t &image, unsigned side, uint16_t *output,
             vp8_daily::SourceRegion src) {
#if VP8_PIPELINE
  if (image.stride[1] == image.stride[2] && image.stride[0] % 16 == 0 && image.stride[1] % 8 == 0 &&
      reinterpret_cast<uintptr_t>(image.planes[0]) % 16 == 0 &&
      reinterpret_cast<uintptr_t>(image.planes[1]) % 8 == 0 && reinterpret_cast<uintptr_t>(image.planes[2]) % 8 == 0) {
    const unsigned uv = src.y / 2 * image.stride[1] + src.x / 2;
    muse_yuv_1x(image.planes[0] + src.y * image.stride[0] + src.x, image.planes[1] + uv,
      image.planes[2] + uv, image.stride[0], image.stride[1], src.width, src.height,
      reinterpret_cast<uint8_t *>(output + src.y * side + src.x), side * 2);
    return;
  }
  puts("@VP8_SIMD_FALLBACK");
#endif
  const auto clamp = [](int v) { return std::clamp(v, 0, 255); };
  for (unsigned y = src.y; y < src.y + src.height; ++y) {
    const auto *luma = image.planes[0] + y * image.stride[0];
    const auto *u = image.planes[1] + (y / 2) * image.stride[1];
    const auto *v = image.planes[2] + (y / 2) * image.stride[2];
    auto *out = output + y * side;
    for (unsigned x = src.x; x < src.x + src.width; x += 2) {
      const int d = int(u[x / 2]) - 128, e = int(v[x / 2]) - 128;
      const int r = 409 * e + 128, g = -100 * d - 208 * e + 128, b = 516 * d + 128;
      for (unsigned i = 0; i < 2; ++i) {
        const int c = 298 * (int(luma[x + i]) - 16);
        const uint16_t color = uint16_t((clamp((c + r) >> 8) >> 3) << 11 |
          (clamp((c + g) >> 8) >> 2) << 5 | (clamp((c + b) >> 8) >> 3));
        out[x + i] = __builtin_bswap16(color);
      }
    }
  }
}

#if VP8_VISUAL_PROBE
vpx_image_t staged_image(Buffer data) {
  vpx_image_t image{};
  const unsigned luma_bytes = visual_side * visual_side;
  image.planes[0] = data;
  image.planes[1] = data + luma_bytes;
  image.planes[2] = data + luma_bytes + luma_bytes / 4;
  image.stride[0] = visual_side;
  image.stride[1] = image.stride[2] = visual_side / 2;
  return image;
}

vpx_image_t stage_i420(const vpx_image_t &source, Buffer target,
                       vp8_daily::SourceRegion src = {0, 0, visual_side, visual_side}) {
  auto staged = staged_image(target);
  for (int p = 0; p < 3; ++p) {
    const int width = staged.stride[p];
    const unsigned scale = p ? 2 : 1;
    const auto x = src.x / scale;
    for (unsigned row = src.y / scale; row < (src.y + src.height) / scale; ++row)
      std::memcpy(staged.planes[p] + row * width + x, source.planes[p] + row * source.stride[p] + x,
                  src.width / scale);
  }
  return staged;
}
#endif

#if VP8_SLEEP_WAKE
// The static mailbox outlives a cancelled clip. Only CPU0 submits packets.
// The worker waits for an explicit exit notification even on decode failure.
class TransitionDecode {
  using Slot = vp8_daily::TransitionSlot<vpx_image_t>;
  inline static Slot slot{};
  static constexpr uint32_t decode_bit = 1, exit_bit = 2;
  TaskHandle_t task{};
  unsigned copy_us{};

  static void worker(void *) {
    {
      Decoder decoder;
      const bool initialized = decoder.init(visual_side);
      for (;;) {
        uint32_t bits{};
        if (xTaskNotifyWait(0, UINT32_MAX, &bits, portMAX_DELAY) != pdTRUE) continue;
        if (bits & exit_bit) break;
        if (!(bits & decode_bit)) continue;
        slot.process([&](const uint8_t *bytes, unsigned size) -> const vpx_image_t * {
          if (!initialized || vpx_codec_decode(&decoder.ctx, bytes, size, nullptr, 0) != VPX_CODEC_OK)
            return nullptr;
          vpx_codec_iter_t iter = nullptr;
          const auto *frame = vpx_codec_get_frame(&decoder.ctx, &iter);
          return vpx_codec_get_frame(&decoder.ctx, &iter) ? nullptr : frame;
        }, esp_timer_get_time);
      }
    }
    heap_caps_free(slot.scratch());
    slot.release();
    vTaskDelete(nullptr);
  }

 public:
  bool begin() {
    if (slot.state() != Slot::State::idle) return false;
    auto *scratch = static_cast<uint8_t *>(heap_caps_aligned_alloc(
        16, Slot::capacity, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!slot.claim(scratch)) { heap_caps_free(scratch); return false; }
    // Below audio, above maintenance. The worker sleeps between packets.
    if (xTaskCreatePinnedToCore(worker, "vp8_prefetch", 12288, nullptr, 3, &task, 1) == pdPASS)
      return true;
    task = nullptr;
    heap_caps_free(scratch);
    slot.release();
    return false;
  }
  bool submit(const uint8_t *&cursor, const uint8_t *end, unsigned ordinal) {
    const auto start = esp_timer_get_time();
    if (!slot.submit(cursor, end, ordinal)) return false;
    copy_us = unsigned(esp_timer_get_time() - start);
    return xTaskNotify(task, decode_bit, eSetBits) == pdPASS;
  }
  template<class Continue>
  const vpx_image_t *take(unsigned ordinal, unsigned &elapsed, Continue keep_waiting) {
    while (slot.state() == Slot::State::pending) {
      // Extra polls must not arm a fresh frame deadline.
      if (!sleep_step(SleepStep::decode) || !keep_waiting()) return nullptr;
      vTaskDelay(1);
    }
    const auto *image = slot.result(ordinal, elapsed);
    elapsed += copy_us;
    return image;
  }
  ~TransitionDecode() {
    if (!task) return;
    xTaskNotify(task, exit_bit, eSetBits);
    // A late decode owns only its private memory. The next clip falls back
    // to synchronous decoding until that worker acknowledges its exit.
    const auto deadline = esp_timer_get_time() + 100000;
    while (slot.state() != Slot::State::idle && esp_timer_get_time() < deadline) vTaskDelay(1);
    if (slot.state() != Slot::State::idle) puts("@VP8_SLEEP PREFETCH_DRAIN_PENDING");
  }
};
#endif

struct FrameResult {
  const Sample &sample;
  unsigned fps;
  int64_t from, first = 0, last = 0;
  unsigned shown = 0, late = 0;
  size_t internal_largest = SIZE_MAX, psram_largest = SIZE_MAX;
#if VP8_VPC1_USB_PROBE || VP8_VPC1_LAN
  std::optional<vp8_control::Ticket> control_ticket{};
#endif
#if VP8_FOCUS_MENU
  bool desktop = false;
#endif
#if VP8_SLEEP_WAKE
  unsigned sleep_stage{}, sleep_ordinal{};
  bool yield_input{};
  vp8_daily::SleepStats stats{};
  vp8_daily::SleepTransferEstimate transfer_estimate{};
  unsigned present_us{};
  vp8_daily::SleepWindow repeat{};
  vp8_ota::WakeTiming wake_timing{};
  vp8_daily::AppearanceRamp appearance{};
  unsigned wake_fade_steps{};
  bool return_to_center{};
#if VP8_LIFT_WAKE
  bool sleep_loop{};
#endif

  void step_appearance() {
    const auto at = esp_timer_get_time();
    const int level = appearance.next(at);
    if (level < 0) return;
    const bool sent = set_panel_appearance(level);
    const auto completed = esp_timer_get_time();
    appearance.sent(at, level, sent);
    if (!sent) {
      printf("@VP8_SLEEP BRIGHTNESS_FAILED step=%d\n", level);
      return;
    }
    if (wake_timing.detected_us >= 0 && !wake_fade_steps++) wake_timing.brightness_us = completed;
    if (appearance.pending()) return;
    const auto base = vp8_daily::AppearanceRamp::brightness(level, round_display_normal_brightness);
#if PET_AQUARIUM
    printf("@VP8_SLEEP BRIGHTNESS level=%u\n", vp8_daily::scaled_brightness(base, brightness_scale.value(at)));
#else
    printf("@VP8_SLEEP BRIGHTNESS level=%u\n", base);
#endif
    if (wake_timing.detected_us >= 0) {
      printf("@VP8_SLEEP WAKE_FADE first_us=%lld full_us=%lld span_us=%lld steps=%u\n",
          wake_timing.brightness_us - wake_timing.detected_us, completed - wake_timing.detected_us,
          completed - appearance.started_at(), wake_fade_steps);
    }
  }
#endif
  void measure() {
    internal_largest = std::min(internal_largest, heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    psram_largest = std::min(psram_largest, heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  }
  bool display(const uint16_t *pixels
#if VP8_FAST_TOUCH
               , vp8_daily::FrameGate &gate
#endif
               ) {
#if VP8_FAST_TOUCH
    if (gate.cancelled()) return true;
#endif
#if VP8_PIPELINE
    if (shown) {
      auto previous_cost = metrics[2 * max_samples + shown - 1];
#if VP8_SLEEP_WAKE
      if (sleep_stage && transfer_estimate.us) previous_cost = transfer_estimate.us;
#endif
      const auto target = first + int64_t(shown) * 1000000 / fps - previous_cost;
      auto remaining = target - esp_timer_get_time();
      while (remaining > 1500) {
#if VP8_FAST_TOUCH
        if (gate.cancelled()) return true;
#endif
        vTaskDelay(1);
        remaining = target - esp_timer_get_time();
      }
      if (remaining > 0) esp_rom_delay_us(unsigned(remaining));
    }
#else
    if (shown) {
      const auto target = first + int64_t(shown) * 1000000 / fps;
      while (esp_timer_get_time() < target - 1000) vTaskDelay(1);
    }
#endif
#if VP8_VPC1_USB_PROBE || VP8_VPC1_LAN
    if (!shown && control_ticket && !vp8_ota::control_can_submit(*control_ticket)) {
      gate.cancel();
      return true;
    }
#endif
#if VP8_FAST_TOUCH
    if (!gate.begin()) return true;
#endif
#if VP8_SLEEP_WAKE
#if PET_AQUARIUM
    [[maybe_unused]] const auto preparing = sleep_stage ? esp_timer_get_time() : 0;
    update_profile(esp_timer_get_time());
    if (!panel_brightness(panel_base)) { gate.end(); return false; }
#endif
    if (appearance.pending()) step_appearance();
#endif
    const auto submitted = esp_timer_get_time();
#if VP8_SLEEP_WAKE
#if PET_FRAME_REGIONS
    if (sleep_stage) stats.prepare_us = unsigned(submitted - preparing);
#endif
    vp8_daily::PixelOffset shift{};
    if (repeat.frames && panel_appearance == vp8_daily::AppearanceRamp::dim)
      shift = sleep_drift.sample(submitted);
    else if (return_to_center)
      shift = vp8_daily::SleepScale::recenter(sleep_drift.offset(), panel_appearance);
    if (sleep_stage && !sleep_step(SleepStep::dma)) { gate.end(); return false; }
#endif
    const bool presented = present(sample.side, pixels
#if VP8_FOCUS_MENU
                                   , desktop
#endif
#if PET_AQUARIUM
                                   , nullptr
#endif
#if VP8_SLEEP_WAKE
                                   , shift
#endif
#if PET_FRAME_REGIONS
                                   , sample.regions ? sample.regions[sleep_stage ? sleep_ordinal : shown].window()
                                                                     : vp8_daily::FrameRegion{}
                                   , sleep_stage ? &stats : nullptr, sleep_stage, yield_input
#endif
                                   );
#if VP8_FAST_TOUCH
    gate.end();
#endif
    if (!presented) return false;
#if VP8_LIFT_WAKE
    if (sleep_loop && panel_appearance == vp8_daily::AppearanceRamp::dim) vp8_ota::arm_lift_wake();
#endif
    const auto ended = esp_timer_get_time();
    if (!shown) {
      first = ended;
#if VP8_VPC1_USB_PROBE || VP8_VPC1_LAN
      if (control_ticket && !gate.cancelled()) vp8_ota::control_first_dma(*control_ticket);
#endif
#if VP8_SLEEP_WAKE
      if (wake_timing.detected_us >= 0) {
        const auto touch = wake_timing.detected_us;
        const auto brightness = wake_timing.brightness_us < 0 ? -1 : wake_timing.brightness_us - touch;
        printf("@VP8_SLEEP WAKE_TIMING brightness_us=%lld clip_us=%lld dma_us=%lld poll_gap_us=%lld\n",
            brightness, from - touch, ended - touch, wake_timing.poll_gap_us);
      }
#endif
      printf("@VP8_FIRST %s local_us=%lld boot_to_dma_us=%lld\n", sample.name, ended - from, ended - started);
    } else {
      metrics[3 * max_samples + shown - 1] = ended - last;
      if (ended - last > 1000000 / fps + 1001) ++late;
    }
    last = ended;
    metrics[2 * max_samples + shown++] = ended - submitted;
#if VP8_SLEEP_WAKE
    if (sleep_stage) {
      present_us = unsigned(ended - submitted);
      transfer_estimate.observe(present_us, stats.input_us);
      vp8_daily::sleep_progress.presented(sleep_stage);
      repeat.rebase(shown, first, last, metrics + 2 * max_samples);
      return true;
    }
#endif
    if (shown % 24 == 1) measure();
    return true;
  }
  bool complete() const { return last - first >= 60000000; }
};

#if VP8_PIPELINE
struct Pipeline {
  FrameResult &result;
  QueueHandle_t free{};
  QueueHandle_t ready{};
  SemaphoreHandle_t done{};
#if VP8_VISUAL_PROBE
  SemaphoreHandle_t primed{};
#endif
  static constexpr TickType_t timeout = pdMS_TO_TICKS(2000);
  std::atomic<bool> stop{false};
  std::atomic<bool> aborting{false};
  void cancel_wait() {
    aborting.store(true);
    stop.store(true);
#if VP8_FAST_TOUCH
    gate.cancel();
#endif
  }
#if VP8_FAST_TOUCH
  vp8_daily::FrameGate gate{};
#endif
  bool ok = true;
  bool running = false;
  bool begin() {
    free = xQueueCreate(buffer_count, sizeof(Buffer));
    ready = xQueueCreate(buffer_count, sizeof(Buffer));
    done = xSemaphoreCreateBinary();
    if (!free || !ready || !done) return false;
#if VP8_VISUAL_PROBE
    primed = xSemaphoreCreateBinary();
    if (!primed) return false;
    for (const auto &slot : yuv_slots) xQueueSend(free, &slot, 0);
#else
    xQueueSend(free, &rgb, 0);
    xQueueSend(free, &rgb_extra, 0);
#if VP8_RATE_PROBE
    xQueueSend(free, &rgb_lookahead, 0);
#endif
#endif
    running = xTaskCreatePinnedToCore(worker, "vp8_display", 4608, this, 5, nullptr, 1) == pdPASS;
    return running;
  }
  template<class Receive>
  bool wait_for_frame(Receive receive) {
#if VP8_SLEEP_WAKE
    // Start brightening while decoding the first wake frame. Dimming starts with sleep playback.
    while (result.appearance.pending() && result.wake_timing.detected_us >= 0 && !gate.cancelled()) {
      result.step_appearance();
      if (receive(pdMS_TO_TICKS(vp8_daily::AppearanceRamp::interval_us / 1000))) return true;
    }
#endif
    if (receive(timeout)) return true;
    puts("@VP8_PIPE WAIT_TIMEOUT");
    cancel_wait();
    return false;
  }
  static void worker(void *arg) {
    auto &self = *static_cast<Pipeline *>(arg);
    Buffer buffer;
#if VP8_VISUAL_PROBE
    if (!self.wait_for_frame([&](auto ticks) { return xSemaphoreTake(self.primed, ticks) == pdTRUE; })) self.ok = false;
#endif
    while (!self.aborting.load() && self.wait_for_frame([&](auto ticks) { return xQueueReceive(self.ready, &buffer, ticks) == pdTRUE; }) && buffer) {
#if VP8_FAST_TOUCH
      if (self.gate.cancelled()) {
        if (xQueueSend(self.free, &buffer, 0) != pdTRUE) { self.cancel_wait(); break; }
        continue;
      }
#endif
      if (self.ok && !self.result.complete()) {
#if VP8_VISUAL_PROBE
        const auto from = esp_timer_get_time();
        // FIFO order and cancellation guarantee that the retained RGB canvas
        // always describes the preceding frame until a new clip starts.
        convert(staged_image(buffer), visual_side, rgb, self.result.sample.source(self.result.shown));
        metrics[max_samples + self.result.shown] = esp_timer_get_time() - from;
        // Conversion consumed the I420 plane; release it while RGB DMA proceeds.
        if (xQueueSend(self.free, &buffer, 0) != pdTRUE) { self.cancel_wait(); break; }
        buffer = nullptr;
#if VP8_FAST_TOUCH
        self.ok = self.result.display(rgb, self.gate);
#else
        self.ok = self.result.display(rgb);
#endif
#else
        self.ok = self.result.display(buffer);
#endif
      }
      if (!self.ok || self.result.complete()) self.stop.store(true);
      if (buffer && xQueueSend(self.free, &buffer, 0) != pdTRUE) { self.cancel_wait(); break; }
    }
    xSemaphoreGive(self.done);
    vTaskDelete(nullptr);
  }
  void finish() {
    if (!running) return;
#if VP8_VISUAL_PROBE
    xSemaphoreGive(primed);
#endif
    Buffer end = nullptr;
    if (!aborting.load() && xQueueSend(ready, &end, timeout) != pdTRUE) cancel_wait();
    // The worker borrows this stack frame. Never delete its queues or recycle
    // DMA buffers until it acknowledges cancellation, even after a slow SPI call.
    while (xSemaphoreTake(done, timeout) != pdTRUE) {
      if (!aborting.load()) puts("@VP8_PIPE JOIN_TIMEOUT");
      cancel_wait();
    }
    if (aborting.load()) ok = false;
    running = false;
  }
  ~Pipeline() {
    finish();
#if VP8_VISUAL_PROBE
    if (primed) vSemaphoreDelete(primed);
#endif
    if (done) vSemaphoreDelete(done);
    if (ready) vQueueDelete(ready);
    if (free) vQueueDelete(free);
  }
};
#endif

bool run(const Sample &sample, bool check, unsigned fps = 24, bool *paced = nullptr
#if VP8_RETAINED
         , unsigned daily_index = vp8_daily::idle, bool yield_to_task = false
#endif
         ) {
#if VP8_SLEEP_WAKE
  using vp8_daily::AppearanceRamp;
  if (!check && !panel_enable(true) && !panel_enable(true)) return false;
  if (!check && daily_index != vp8_daily::sleep_loop_index && daily_index != vp8_daily::sleep_end_index &&
      !set_panel_appearance(AppearanceRamp::awake) && !set_panel_appearance(AppearanceRamp::awake)) {
    puts("@VP8_SLEEP BRIGHTNESS_RESTORE_FAILED");
  }
#endif
#if VP8_OTA
  if (sample.end - sample.start < 32) return false;
  const unsigned frames = vp8_cache::load32(sample.start + 24);
  if (frames < 2 || frames > max_samples) return false;
#endif
  FrameResult result{sample, fps, esp_timer_get_time()};
#if VP8_VPC1_USB_PROBE || VP8_VPC1_LAN
  if (!check) result.control_ticket = vp8_ota::control_ticket();
#endif
#if VP8_FOCUS_MENU
  result.desktop = !vp8_daily::sleeping(daily_index);
#endif
#if VP8_SLEEP_WAKE
  if (!check && vp8_daily::sleep_playback(daily_index) && !vp8_ota::checking())
    result.sleep_stage = daily_index;
  if (daily_index == vp8_daily::sleep_loop_index) {
    if (result.sleep_stage) result.repeat.frames = frames;
    sleep_drift.begin(esp_timer_get_time());
    result.appearance.arm(panel_appearance, AppearanceRamp::dim);
#if VP8_LIFT_WAKE
    result.sleep_loop = true;
#endif
  } else if (daily_index == vp8_daily::sleep_end_index) {
    result.return_to_center = true;
    result.wake_timing = vp8_ota::take_wake_timing();
    result.appearance.arm(panel_appearance, AppearanceRamp::awake);
    if (result.sleep_stage && result.wake_timing.detected_us >= 0) result.step_appearance();
  }
#endif
#if VP8_SLEEP_WAKE
  result.yield_input = yield_to_task;
  TransitionDecode transition;
  // The looping clip also uses one private packet. At EOF there is no
  // pending submit: recheck input and panel power before restarting frame 0.
  const bool prefetch = result.sleep_stage && transition.begin();
  if (result.sleep_stage)
    printf("@VP8_SLEEP PREFETCH enabled=%u\n", unsigned(prefetch));
#else
  constexpr bool prefetch = false;
#endif
  Decoder decoder;
  if (!prefetch && !decoder.init(sample.side)) return false;
  printf("@VP8_BEGIN %s check=%u target_fps=%u\n", sample.name, check, fps);
  const auto *at = sample.start + 32;
#if VP8_PIPELINE
  Pipeline pipe{result};
#if VP8_SLEEP_WAKE
  const bool inline_sleep = result.sleep_stage != 0;
#else
  constexpr bool inline_sleep = false;
#endif
  if (!check && !inline_sleep && !pipe.begin()) return false;
#endif
  unsigned prepared = 0;
#if VP8_OTA
  const unsigned limit = vp8_ota::checking() ? std::min(frames, 8u) : frames;
#elif VP8_RETAINED
  const unsigned limit = frames;
#else
  const unsigned limit = max_samples;
#endif
#if VP8_SLEEP_WAKE
  int64_t dim_since = -1;
  vp8_daily::DisplaySettings sleep_settings;
#if PET_AQUARIUM
  if (result.repeat.frames) sleep_settings = display_settings();
#endif
  const auto keep_playing = [&] {
    const auto now = esp_timer_get_time();
    if (!result.stats.poll_due(now)) return true;
    result.stats.poll(now);
    if (result.repeat.frames) vp8_daily::sleep_progress.polls.fetch_add(1, std::memory_order_relaxed);
    poll_daily_input(daily_index, yield_to_task);
    if (daily_input == vp8_daily::Input::none) return true;
    pipe.gate.cancel();
    return false;
  };
  // The input poll remains before each decode, including the first frame after EOF.
  while (prepared < limit || result.repeat.rewind(prepared)) {
    if (inline_sleep) {
      if (!sleep_step(SleepStep::input)) return false;
      result.stats.poll(esp_timer_get_time());
      if (result.repeat.frames) vp8_daily::sleep_progress.polls.fetch_add(1, std::memory_order_relaxed);
    }
#else
  while (prepared < limit) {
#endif
#if VP8_RETAINED
    if (!check) {
      poll_daily_input(daily_index, yield_to_task);
#if VP8_FAST_TOUCH
      if (daily_input != vp8_daily::Input::none
#if VP8_VPC1_USB_PROBE || VP8_VPC1_LAN
          || (result.control_ticket && pipe.gate.cancelled())
#endif
          ) { pipe.gate.cancel(); break; }
#else
      if (daily_input != vp8_daily::Input::none && prepared >= 2) break;
#endif
    }
#endif
#if VP8_SLEEP_WAKE
    if (result.repeat.frames && panel_appearance == AppearanceRamp::dim) {
      const auto now = esp_timer_get_time();
      if (dim_since < 0) dim_since = now;
      const auto elapsed = now - dim_since;
      if (sleep_settings.off_due(elapsed)) {
        // No outstanding DMA here. Remain in the ordinary input arbitration
        // loop without touching the decoder, display or animation counters.
        if (!panel_enable(false)) return false;
        vTaskDelay(pdMS_TO_TICKS(40));
        continue;
      }
      if (!panel_brightness(vp8_daily::sleeping_brightness(elapsed))) return false;
    }
#endif
#if VP8_VISUAL_PROBE
    if (sample.side != visual_side) return false;
    Buffer target = yuv_slots[0];
#else
    uint16_t *target = rgb;
#endif
#if VP8_PIPELINE
    if (!check && !inline_sleep) {
      if (pipe.stop.load()) break;
      if (xQueueReceive(pipe.free, &target, Pipeline::timeout) != pdTRUE) {
        puts("@VP8_PIPE FREE_TIMEOUT");
        pipe.cancel_wait();
        return false;
      }
      if (pipe.stop.load()) break;
    }
#endif
#if VP8_SLEEP_WAKE
    if (inline_sleep && !sleep_step(SleepStep::decode)) return false;
#endif
    const unsigned ordinal = prepared % frames;
    if (!ordinal) at = sample.start + 32;
    unsigned decode_us{};
    const vpx_image_t *image{};
#if VP8_SLEEP_WAKE
    if (prefetch) {
      if (!ordinal && !transition.submit(at, sample.end, ordinal)) return false;
      image = transition.take(ordinal, decode_us, keep_playing);
      if (pipe.gate.cancelled()) break;
    } else
#endif
    {
      if (sample.end - at < 12) return false;
      const size_t size = size_t(at[0]) | size_t(at[1]) << 8 | size_t(at[2]) << 16 | size_t(at[3]) << 24;
      at += 12;
      if (size > 22000 || size > size_t(sample.end - at)) return false;
      const auto decode = esp_timer_get_time();
      std::memcpy(packet, at, size);
      if (vpx_codec_decode(&decoder.ctx, packet, unsigned(size), nullptr, 0) != VPX_CODEC_OK) {
        const auto detail = vpx_codec_error_detail(&decoder.ctx);
        printf("@VP8_DECODE_ERROR %s frame=%u reason=%s detail=%s\n", sample.name, ordinal,
               vpx_codec_error(&decoder.ctx), detail ? detail : "none");
        return false;
      }
      at += size;
      vpx_codec_iter_t iter = nullptr;
      image = vpx_codec_get_frame(&decoder.ctx, &iter);
      decode_us = unsigned(esp_timer_get_time() - decode);
      if (vpx_codec_get_frame(&decoder.ctx, &iter)) return false;
    }
    const auto decoded = esp_timer_get_time();
    if (!image || image->fmt != VPX_IMG_FMT_I420 || image->d_w != sample.side || image->d_h != sample.side)
      return false;
    if (check) {
#if VP8_VISUAL_PROBE
      const auto staged = stage_i420(*image, target);
      if (!pixels_match(staged, sample.side, sample.hash[ordinal])) {
#else
      if (!pixels_match(*image, sample.side, sample.hash[ordinal])) {
#endif
        printf("@VP8_BAD_HASH %s %u\n", sample.name, ordinal);
        return false;
      }
      if (++prepared == frames) break;
#if VP9_REFERENCE_PROBE
      vTaskDelay(1);
#else
      if (prepared % 16 == 0) vTaskDelay(1);
#endif
      continue;
    }
#if VP8_SLEEP_WAKE
    if (inline_sleep) {
      // The decoder cannot overwrite the borrowed image before convert finishes.
      result.sleep_ordinal = ordinal;
      if (!sleep_step(SleepStep::convert)) return false;
      if (result.repeat.frames) {
        vp8_daily::sleep_progress.decoded.fetch_add(1, std::memory_order_relaxed);
        if (!keep_playing()) break;
      }
      const auto converting = esp_timer_get_time();
      convert(*image, visual_side, rgb, sample.source(ordinal));
      const auto converted = esp_timer_get_time();
      if (!result.repeat.frames && !keep_playing()) break;
      ++prepared;
      if (prefetch && prepared < limit && !transition.submit(at, sample.end, prepared)) return false;
      if (!sleep_step(SleepStep::present) || !result.display(rgb, pipe.gate)) return false;
      result.stats.record(metrics + 4 * max_samples, result.last, decode_us, unsigned(converted - converting),
                          result.present_us, result.last - result.from <= AppearanceRamp::duration_us);
      if (daily_input != vp8_daily::Input::none) { pipe.gate.cancel(); break; }
      if (result.repeat.frames && prepared == frames) vp8_ota::publish_perf(result.sleep_stage, result.stats.finish(metrics + 4 * max_samples, false));
      vTaskDelay(1);
      continue;
    }
#endif
    metrics[prepared] = decode_us;
#if VP8_VISUAL_PROBE
    stage_i420(*image, target, sample.source(ordinal));
    metrics[4 * max_samples + prepared++] = esp_timer_get_time() - decoded;
#else
    convert(*image, sample.side, target, sample.source(ordinal));
    metrics[max_samples + prepared++] = esp_timer_get_time() - decoded;
#endif
#if VP8_PIPELINE
    if (xQueueSend(pipe.ready, &target, Pipeline::timeout) != pdTRUE) {
      pipe.cancel_wait();
      return false;
    }
#if VP8_VISUAL_PROBE
    // Idle owns a complete first canvas as soon as slot zero is staged.
    // Keep the existing two-frame lead for other actions and probes.
#if VP8_RETAINED
    const unsigned lead = daily_index == vp8_daily::idle ? 1u : 2u;
#else
    constexpr unsigned lead = 2;
#endif
    if (prepared == lead) xSemaphoreGive(pipe.primed);
#endif
#if VP8_RATE_PROBE || VP8_VISUAL_PROBE
    // CPU0's idle task and system work must run even when decode is the limiting stage.
    vTaskDelay(1);
#endif
#else
    if (!result.display(target)) return false;
    if (result.complete()) break;
#endif
  }
  if (check) {
    printf("@VP8_I420 %s verified=%u\n", sample.name, prepared);
#if VP9_REFERENCE_PROBE
    printf("@VP8_STACK %s check=1 main_min=%u\n", sample.name, unsigned(uxTaskGetStackHighWaterMark(nullptr)));
#endif
    return prepared == frames;
  }
#if VP8_PIPELINE
#if VP8_SLEEP_WAKE
  if (inline_sleep) {
    // Preserve any input already consumed at this boundary.
    if (!sleep_step(SleepStep::cleanup)) return false;
    result.stats.peak.cancel_input = unsigned(daily_input);
    if (result.stats.samples)
      vp8_ota::publish_perf(result.sleep_stage, result.stats.finish(metrics + 4 * max_samples, pipe.gate.cancelled()));
    if (!result.repeat.frames)
      return pipe.gate.cancelled() || (prepared == frames && result.shown == frames);
    // Re-enable before local wake, task preemption or a direct menu switch.
    if (!set_panel_appearance(panel_appearance)) return false;
    return pipe.gate.cancelled();
  }
#endif
  pipe.finish();
  if (!pipe.ok) return false;
#endif
#if VP8_RETAINED
#if VP8_FAST_TOUCH
  if (pipe.gate.cancelled()) {
    printf("@VP8_DAILY CANCEL clip=%s displayed=%u discarded=%u\n", sample.name, result.shown, prepared - result.shown);
    if (result.shown < 2) return true;
  } else
#endif
  if (result.shown < 2 || result.shown != prepared) return false;
  printf("@VP8_DAILY END clip=%s eof=%u\n", sample.name, unsigned(result.shown == frames));
#else
  if (!result.complete()) return false;
#endif
  result.measure();
  const unsigned shown = result.shown;
#if VP9_REFERENCE_PROBE
  printf("@VP8_STACK %s check=0 main_min=%u\n", sample.name, unsigned(uxTaskGetStackHighWaterMark(nullptr)));
#endif
  if (paced) *paced = result.late * 20 <= shown - 1 &&
      (shown - 1) * 1000000LL >= (result.last - result.first) * fps - 1000000LL;
  printf("@VP8_RESULT %s frames=%u span_us=%lld late=%u dropped=0 internal_min=%zu psram_min=%zu internal_block=%zu psram_block=%zu\n",
    sample.name, shown, result.last - result.first, result.late, heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
    heap_caps_get_minimum_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT), result.internal_largest, result.psram_largest);
  const char *names[]{"decode", "convert", "dma", "gap", "i420_copy"};
  for (unsigned i = 0; i < stage_count; ++i) {
    auto *values = metrics + i * max_samples;
    const unsigned count = shown - (i == 3);
    std::sort(values, values + count);
    printf("@VP8_STATS %s %s p95_us=%lu max_us=%lu\n", sample.name, names[i],
      (unsigned long)values[(95 * count + 99) / 100 - 1], (unsigned long)values[count - 1]);
  }
  return true;
}
}

extern "C" void app_main() {
#if VP8_OTA
  if (!vp8_ota::begin_boot()) return;
#endif
  started = esp_timer_get_time();
  esp_lcd_panel_io_handle_t io = nullptr;
  ESP_ERROR_CHECK(round_display_probe_init(&io, &panel));
#if VP8_PIPELINE
  raw_io = io;
  dma_done = xSemaphoreCreateCounting(2, 0);
  stripe_extra = static_cast<uint16_t *>(heap_caps_malloc(466 * strip * 2, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL));
  if (!stripe_extra || !dma_done) { puts("@VP8_NO_MEMORY"); return; }
#if VP8_VISUAL_PROBE
  for (auto &slot : yuv_slots) {
    slot = static_cast<Buffer>(heap_caps_aligned_alloc(16, i420_bytes, MALLOC_CAP_SPIRAM));
    if (!slot) { puts("@VP8_NO_MEMORY"); return; }
  }
#else
  rgb_extra = static_cast<uint16_t *>(heap_caps_aligned_alloc(16, visual_side * visual_side * sizeof(uint16_t), MALLOC_CAP_SPIRAM));
  if (!rgb_extra) { puts("@VP8_NO_MEMORY"); return; }
#endif
#if VP8_RATE_PROBE
  rgb_lookahead = static_cast<uint16_t *>(heap_caps_aligned_alloc(16, visual_side * visual_side * sizeof(uint16_t), MALLOC_CAP_SPIRAM));
  if (!rgb_lookahead) { puts("@VP8_NO_MEMORY"); return; }
#endif
#else
  dma_done = xSemaphoreCreateBinary();
#endif
  rgb = static_cast<uint16_t *>(heap_caps_aligned_alloc(16, visual_side * visual_side * sizeof(uint16_t), MALLOC_CAP_SPIRAM));
  stripe = static_cast<uint16_t *>(heap_caps_malloc(466 * strip * 2, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL));
  packet = static_cast<uint8_t *>(heap_caps_aligned_alloc(16, 22000, MALLOC_CAP_SPIRAM));
  metrics = static_cast<uint32_t *>(heap_caps_malloc(stage_count * max_samples * sizeof(uint32_t), MALLOC_CAP_SPIRAM));
  if (!dma_done || !rgb || !stripe || !packet || !metrics) { puts("@VP8_NO_MEMORY"); return; }
#if VP8_FOCUS_MENU
  auto *arc_memory = heap_caps_malloc(sizeof(vp8_daily::DesktopArc), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!arc_memory) { puts("@VP8_NO_MEMORY desktop_arc"); return; }
  desktop_arc = new (arc_memory) vp8_daily::DesktopArc;
#endif
  esp_lcd_panel_io_callbacks_t callbacks{};
  callbacks.on_color_trans_done = done;
  ESP_ERROR_CHECK(esp_lcd_panel_io_register_event_callbacks(io, &callbacks, nullptr));
  if (!blank()) { puts("@VP8_BLANK_ERROR"); return; }
#if PET_AQUARIUM
  load_profile();
  update_profile(esp_timer_get_time(), nullptr, true);
  if (!panel_brightness(round_display_normal_brightness)) { puts("@VP8_BOOT BRIGHTNESS_FAILED"); return; }
#else
  ESP_ERROR_CHECK(round_display_backlight(true));
#endif
#if VP8_FLASH_PROBE
#if VP8_RETAINED
  const auto touch_result = round_touch_init();
  if (touch_result != ESP_OK) { printf("@VP8_ERROR touch_init error=%ld\n", long(touch_result)); return; }
#if PET_AUDIO_CUES && !PET_RESOURCES
  round_audio::start();
#endif
#if VP8_OTA
  const auto play = vp8_ota::run;
#else
  const auto play = vp8_cache::run_from_flash;
#endif
  if (!play([](unsigned index, vp8_cache::Clip data, bool verify
#if VP8_OTA
              , bool yield_to_task, [[maybe_unused]] std::span<const uint8_t> digest
#endif
              ) {
    static constexpr const char *names[]{"0-400", "4-400", "1-400", "11-400"};
#if VP8_OTA
    // The retained cache verifies the object SHA. Reference I420 hashes belong to the probe.
    if (verify) return false;
    const char (*expected_hashes)[65] = nullptr;
#else
    static constexpr const char (*hashes[])[65]{hash_0_400, hash_4_400, hash_1_400, hash_11_400};
    const auto *expected_hashes = index < std::size(hashes) ? hashes[index] : nullptr;
#endif
    const char *name = index < std::size(names) ? names[index] : "extra-400";
#if VP8_SLEEP_WAKE
    static constexpr const char *sleep_names[]{"78-400", "79-400", "80-400"};
    if (index >= vp8_daily::sleep_start_index && index <= vp8_daily::sleep_end_index)
      name = sleep_names[index - vp8_daily::sleep_start_index];
#endif
#if PET_FEEDING
    if (index == vp8_daily::expect_meal_index) name = "expect-meal";
    if (index == vp8_daily::eat_meal_index) name = "eat-meal";
#endif
    Sample clip{name, data.data(),
                      data.data() + data.size(), visual_side, expected_hashes};
#if PET_FRAME_REGIONS
    if (data.size() >= 32 && digest.size() == 32) {
      for (const auto &map : region_maps)
        if (map.frames == vp8_cache::load32(data.data() + 24) &&
            std::equal(digest.begin(), digest.end(), map.digest.begin())) {
          clip.regions = map.tiles;
          break;
        }
    }
#endif
    return run(clip, verify, 24, nullptr, index
#if VP8_OTA
               , yield_to_task
#endif
               );
  }, [] {
    const auto requested = daily_input;
    daily_input = vp8_daily::Input::none;
#if VP8_OTA
    return requested;
#else
    return requested == vp8_daily::Input::wave;
#endif
  }
#if VP8_FOCUS_MENU
  , show_focus_menu
#endif
  )) {
    puts("@VP8_ERROR cache");
#if VP8_OTA
    vp8_ota::fail_boot();
#endif
    return;
  }
#else
  if (!vp8_cache::run_from_flash([](unsigned index, vp8_cache::Clip data, bool verify) {
    const Sample clip{index ? "67-400" : "0-400", data.data(), data.data() + data.size(), visual_side,
                      index ? hash_67_400 : hash_0_400};
    return run(clip, verify);
  })) { puts("@VP8_ERROR cache"); return; }
#endif
#else
  const Sample samples[]{
#if !VP9_REFERENCE_PROBE
    {"0-232", idle232_start, idle232_end, 232, hash_0_232},
#endif
    {"0-400", idle400_start, idle400_end, visual_side, hash_0_400},
    {"67-400", action400_start, action400_end, visual_side, hash_67_400},
  };
#if VP8_VISUAL_PROBE
  for (const auto &sample : samples) {
    if (sample.side != visual_side) continue;
    if (!run(sample, true)) { printf("@VP8_ERROR %s\n", sample.name); return; }
  }
  for (const auto &sample : samples) {
    if (sample.side != visual_side) continue;
    if (!run(sample, false)) { printf("@VP8_ERROR %s\n", sample.name); return; }
  }
#elif VP8_RATE_PROBE
  for (const auto &sample : samples) {
    if (sample.side != visual_side) continue;
    bool paced = false;
    if (!blank() || !run(sample, true) || !run(sample, false, 20, &paced) ||
        (!paced && !run(sample, false, 18, &paced))) {
      printf("@VP8_ERROR %s\n", sample.name);
      return;
    }
    printf("@VP8_RATE_GATE %s paced=%u\n", sample.name, paced);
  }
#else
  for (const auto &sample : samples) {
    if (!blank() || !run(sample, true) || !run(sample, false)) {
      printf("@VP8_ERROR %s\n", sample.name);
      return;
    }
  }
#endif
#endif
  puts("@VP8_DONE");
}
