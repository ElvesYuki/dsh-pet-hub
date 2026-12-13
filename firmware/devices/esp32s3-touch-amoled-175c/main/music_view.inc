// Included inside the display owner's namespace. The menu owns the frame buffers
// for the entire visit, including the lifetime of the borrowed action 93 clip.
void convert(const vpx_image_t &, unsigned, uint16_t *, vp8_daily::SourceRegion);

class MusicView {
  using Screen = vp8_daily::MusicScreen;
  Screen screen;
  Decoder decoder;
  vp8_cache::Clip clip;
  const vpx_image_t *image{};
  size_t offset = 32;
  unsigned ordinal{};
  int64_t next_frame{};
  bool dirty = true;

  bool decode() {
    if (clip.size() < 32) return false;
    const auto count = vp8_cache::load32(clip.data() + 24);
    if (!count || count > max_samples) return false;
    if (ordinal == count) {
      ordinal = 0;
      offset = 32;
    }
    if (clip.size() - offset < 12) return false;
    const auto size = vp8_cache::load32(clip.data() + offset);
    offset += 12;
    if (!size || size > 22000 || size > clip.size() - offset) return false;
    std::memcpy(packet, clip.data() + offset, size);
    if (vpx_codec_decode(&decoder.ctx, packet, size, nullptr, 0) != VPX_CODEC_OK) return false;
    offset += size;
    ++ordinal;
    vpx_codec_iter_t iter = nullptr;
    image = vpx_codec_get_frame(&decoder.ctx, &iter);
    return image && image->fmt == VPX_IMG_FMT_I420 && image->d_w == 400 && image->d_h == 400 &&
           !vpx_codec_get_frame(&decoder.ctx, &iter);
  }

 public:
  void enter(const vp8_ota::MusicLoader &load) {
    clip = load();
    if (!clip.empty() && (!decoder.init(400) || !decode())) image = nullptr;
  }

  bool input(int64_t now, bool valid, bool pressed, int x, int y) {
    using Action = Screen::Action;
    const auto pos = round_audio::music_position();
    const bool held = screen.held();
    const auto style = screen.picker.shown();
    const auto action = screen.observe(now, valid, pressed, x, y, pos.playing, pos.track,
                                       round_audio::music_tracks, image != nullptr);
    dirty |= held || pressed || style != screen.picker.shown();
    switch (action) {
      case Action::toggle: round_audio::toggle_music(); break;
      case Action::previous: round_audio::skip_music(false); break;
      case Action::next: round_audio::skip_music(true); break;
      case Action::select: round_audio::select_music(screen.cursor); break;
      case Action::exit: return true;
      case Action::none: break;
    }
    return false;
  }

  bool due(int64_t now, bool playing) const {
    return now >= next_frame && (dirty || (playing && !screen.browsing && !screen.picker.open()) ||
                                 screen.picker.moving(now) || screen.held());
  }

  void draw(int64_t now, uint16_t *thumbnail, bool muted) {
    const auto pos = round_audio::music_position();
    const bool preview = screen.picker.open();
    const bool pet = screen.picker.shown() == Screen::Style::pet;
    if (image && pet && !preview && !screen.browsing && pos.playing && !decode()) {
      image = nullptr;
      screen.picker = Screen::Picker{};
    }
    const bool show_frame = image && (preview || pet) && !screen.browsing;
    if (show_frame) convert(*image, 400, rgb, {0, 0, 400, 400});
    vp8_daily::MusicCanvas(rgb).draw(screen, now, pos, round_audio::music_blocks(pos.track),
                                    round_audio::music_level(), show_frame, thumbnail, muted);
    dirty = screen.picker.moving(now);
    next_frame = now + (preview ? 20000 : 41667);
  }
};
