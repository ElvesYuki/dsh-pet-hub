#pragma once

#include "music_screen.h"
#include "focus_menu_ui.h"

namespace vp8_daily {
class MusicCanvas {
  uint16_t *pixels;
  static constexpr auto lavender = focus_rgb565(203, 183, 255);
  static constexpr auto white = focus_rgb565(249, 245, 255);
  static constexpr auto plum = focus_rgb565(51, 38, 74);
  static constexpr auto muted = focus_rgb565(155, 145, 177);

  void dot(int x, int y, int radius, uint16_t color) {
    for (int dy = -radius; dy <= radius; ++dy) {
      if (unsigned(y + dy) >= 400) continue;
      const int dx = int(std::sqrt(float(radius * radius - dy * dy)));
      const int left = std::max(0, x - dx), right = std::min(399, x + dx);
      if (left <= right) std::fill_n(pixels + (y + dy) * 400 + left, right - left + 1, color);
    }
  }

  void label(std::u32string_view text, int y, uint16_t ink) {
    text = text.substr(0, 10);
    int x = 200 - 12 * int(text.size());
    for (const auto ch : text) {
      const auto index = focus_characters.find(ch);
      if (index != std::u32string_view::npos) {
        for (int row = 0; row < 24; ++row)
          for (int col = 0; col < 24; ++col)
            if (focus_labels[index][row] & (1u << (23 - col))) pixels[(y + row) * 400 + x + col] = ink;
      }
      x += 24;
    }
  }

  void ring(int cx, int cy, int radius, unsigned percent, uint16_t ink) {
    // One 1.2 degree rotation per step. Avoid trigonometry in the pixel loop.
    float x = 0, y = -float(radius);
    for (unsigned i = 0; i < 3 * std::min(percent, 100u); ++i) {
      dot(cx + std::lround(x), cy + std::lround(y), 2, ink);
      const float next_x = x * .99978068f - y * .02094242f;
      y = y * .99978068f + x * .02094242f;
      x = next_x;
    }
  }

  void disc(int cx, int cy, int radius, unsigned block) {
    dot(cx, cy, radius, plum);
    dot(cx, cy, radius - 3, focus_rgb565(25, 20, 35));
    for (int r = radius / 2; r < radius - 5; r += 7) ring(cx, cy, r, 100, focus_rgb565(41, 33, 54));
    dot(cx, cy, radius * 2 / 5, lavender);
    const float a = (block % 1000) * 0.006283185f;
    dot(cx + int(radius * .28f * std::sin(a)), cy - int(radius * .28f * std::cos(a)), 4, plum);
    dot(cx, cy, 8, plum);
    dot(cx, cy, 3, white);
  }

 public:
  explicit MusicCanvas(uint16_t *frame) : pixels(frame) {}

  // When supplied, the pet frame already occupies the output buffer.
  void draw(const MusicScreen &screen, int64_t now, const round_audio::MusicPosition &pos,
            unsigned blocks, unsigned level, bool has_frame, uint16_t *thumbnail, bool muted_audio) {
    using Style = MusicScreen::Style;
    const auto &picker = screen.picker;
    const unsigned progress = blocks ? unsigned(uint64_t(pos.block) * 100 / blocks) : 0;
    if (screen.browsing) {
      std::fill_n(pixels, 400 * 400, 0);
      for (unsigned i = 0; i < round_audio::music_tracks; ++i) {
        const int y = 200 + (int(i) - int(screen.cursor)) * 82;
        if (y < 35 || y > 365) continue;
        if (i == screen.cursor) {
          for (int row = -33; row <= 33; ++row) {
            const int edge = int(std::sqrt(float(1089 - row * row)));
            std::fill_n(pixels + 400 * (y + row) + 80 - edge, 240 + 2 * edge, plum);
          }
        }
        label(round_audio::playlist[i].title, y - 12, i == screen.cursor ? white : muted);
        if (i == pos.track) dot(85, y, 5, lavender);
      }
      return;
    }
    if (picker.open()) {
      if (has_frame) {
        for (int y = 0; y < 200; ++y)
          for (int x = 0; x < 200; ++x) thumbnail[y * 200 + x] = pixels[y * 800 + x * 2];
      }
      std::fill_n(pixels, 400 * 400, 0);
      const auto view = picker.view(now, screen.drag());
      const int radius = view.side;
      const int left = 200 + view.shift * 2 - 240 * int(picker.shown());
      disc(left, 200, radius - 5, pos.block);
      const int cx = left + 240;
      if (has_frame) {
        for (int y = -radius; y < radius; ++y) {
          const int reach = int(std::sqrt(float(radius * radius - y * y)));
          for (int x = std::max(-reach, -cx); x < std::min(reach, 400 - cx); ++x)
            pixels[(200 + y) * 400 + cx + x] =
                thumbnail[(y + radius) * 100 / radius * 200 + (x + radius) * 100 / radius];
        }
      }
      ring(cx, 200, radius, 100, lavender);
      if (view.hints) {
        dot(189, 350, 5, picker.shown() == Style::disc ? white : plum);
        dot(211, 350, 5, picker.shown() == Style::pet ? white : plum);
      }
      return;
    }
    if (has_frame && picker.shown() == Style::pet) {
      FocusCanvas(pixels).song(round_audio::playlist[pos.track].title, progress,
                               pos.playing ? level : 0, pos.block / 5);
    } else {
      std::fill_n(pixels, 400 * 400, 0);
      disc(200, 171, 126, pos.block);
      ring(200, 171, 132, progress, lavender);
      label(round_audio::playlist[pos.track].title, 321, white);
    }
    if (muted_audio) {
      label(U"请调音量", 188, white);
    } else if (!pos.playing) {
      dot(200, 200, 25, plum);
      for (int x : {191, 203})
        for (int y = 189; y < 211; ++y) std::fill_n(pixels + y * 400 + x, 6, white);
    }
    ring(200, 200, 196, screen.progress(now), white);
  }
};
} // namespace vp8_daily
