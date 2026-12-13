#pragma once

#include "desktop_status.h"
#include "focus_menu.h"
#include "focus_labels.inc"
#include "focus_numbers.inc"
#if PET_AQUARIUM
#include "spinner.h"
#include "frame_region.h"
#endif
#if PET_AUDIO_CUES
#include "music_player.h"
#endif

#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <cmath>
#include <optional>
#include <string_view>

namespace vp8_daily {
constexpr uint16_t focus_rgb565(unsigned r, unsigned g, unsigned b) {
  const auto rgb = uint16_t((r >> 3) << 11 | (g >> 2) << 5 | (b >> 3));
  return uint16_t(rgb >> 8 | rgb << 8);
}

#if PET_AQUARIUM
namespace rotor_detail {
inline constexpr int grain[4][4]{{-3,1,-2,2},{3,-1,4,0},{-2,2,-3,1},{4,0,3,-1}};
// Exact integer extents in sixteenths of a pixel. The span decreases
// monotonically, so the compiler can generate the table in linear time.
struct Extent { uint16_t lo, hi; };
template<int Radius> constexpr auto extents() {
  constexpr int outer=Radius+24, inner=Radius-24;
  std::array<Extent,outer> result{};
  int lo=inner, hi=outer;
  for (int y=0;y<outer;++y) {
    while (lo && lo*lo+y*y>inner*inner) --lo;
    while (hi*hi+y*y>outer*outer) --hi;
    result[y]={uint16_t(lo),uint16_t(hi)};
  }
  return result;
}
inline constexpr auto blade_edges=extents<1008>();
inline constexpr auto gap_edges=extents<640>();
// Glow alpha is exactly zero at r² <= 900. Skip that disk without
// touching the cached image or the output plane.
inline constexpr auto clear_core=[] {
  std::array<int8_t,65> span{};
  int x=30;
  for (int y=0;y<=64;++y) {
    while (x>=0 && x*x+y*y>900) --x;
    span[y]=int8_t(x);
  }
  return span;
}();
// Each opaque blade contains a radius-58 disk even after phase rounding.
// The nearest concave cut is over 102 px from its center and its edge
// band reaches less than 42 px. Skip that disk when drawing the trail.
inline constexpr auto opaque_core=[] {
  std::array<int8_t,59> span{};
  int x=58;
  for (int y=0;y<=58;++y) {
    while (x*x+y*y>58*58) --x;
    span[y]=int8_t(x);
  }
  return span;
}();
constexpr int lighting(int depth,int normal) {
  const auto magnitude=[](int n){ return n<0 ? -n : n; };
  return std::max(0,60-magnitude(depth-24))*(82+normal/2)/64
      +(256-depth)*(normal-23)/512
      +std::max(0,120-magnitude(depth-132))*(40+normal)/512;
}
// Outside this tone range all 16 dither phases saturate identically.
inline constexpr auto edge_light=[] {
  std::array<int8_t,36*233> table{};
  for (int d=-11;d<=24;++d) for (int n=-116;n<=116;++n)
    table[(d+11)*233+n+116]=int8_t(std::clamp(lighting(d,n),-84,116));
  return table;
}();
}
// Cache the shaded half-pixel phases in the two unused menu I420 planes.
struct RotorAtlas {
  static constexpr int blade=129, waist=111, hub=183;
  static constexpr int first_bytes=2*4*(blade*blade+waist*waist);
  static constexpr int second_bytes=2*(hub*hub+2*blade*blade+193+24*193);
  uint16_t *outer{}, *inner{};
  const ScreenFilter *filter{};
  int theme=-1, cap=-1;
  uint8_t cap_width[53]{}, half[92]{}, rim[65]{}, recess[42]{}, cut[56]{};
  uint16_t *tip(int p) const { return outer+p*blade*blade; }
  uint16_t *gap(int p) const { return outer+4*blade*blade+p*waist*waist; }
  uint16_t *glow(int p) const { return inner+hub*hub+p*blade*blade; }
  // Freeze all trigonometry for the frame before the first DMA transaction.
  struct Stamp {
    int sx, sy, cx, cy, phase;
    Stamp() = default;
    Stamp(float angle,float radius) {
      const float x=radius*std::sin(angle), y=-radius*std::cos(angle);
      sx=std::lround(16*x); sy=std::lround(16*y);
      const int u=std::lround(2*x), v=std::lround(2*y);
      cx=u>>1; cy=v>>1; phase=(u&1)+2*(v&1);
    }
  };
  struct Pose {
    Stamp tips[3], gaps[3];
    int glow_x[3]{}, glow_y[3]{}, trail{};
    explicit Pose(const Spinner &s,int64_t lead_us=0) : trail(s.trail()) {
      const float angle=s.display_angle(lead_us);
      for (int i=0;i<3;++i) {
        const float a=angle+i*(Spinner::turn/3);
        tips[i]=Stamp(a,92.f);
        gaps[i]=Stamp(a+Spinner::turn/6,111.322f);
        if (trail) {
          const float t=a-std::copysign(trail*.014f,s.speed);
          glow_x[i]=std::lround(92*std::sin(t));
          glow_y[i]=-std::lround(92*std::cos(t));
        }
      }
    }
  };
  static constexpr FrameRegion full_area{44,44,358,358};
  // The cap and concave cuts stay inside the hub. Include both fractional
  // edge pixels beyond each 64 px tip, and round out to even panel bounds.
  static FrameRegion bounds(const Pose &pose) {
    FrameRegion box{108,108,294,294};
    const auto include=[&](int x,int y,int radius) {
      box.left=std::min(box.left,(201+x-radius)&~1);
      box.top=std::min(box.top,(201+y-radius)&~1);
      box.right=std::max(box.right,(201+x+radius+2)&~1);
      box.bottom=std::max(box.bottom,(201+y+radius+2)&~1);
    };
    for (int i=0;i<3;++i) {
      include(pose.tips[i].cx,pose.tips[i].cy,66);
      if (pose.trail) include(pose.glow_x[i],pose.glow_y[i],64);
    }
    return {std::max(44,box.left),std::max(44,box.top),
            std::min(358,box.right),std::min(358,box.bottom)};
  }
  static FrameRegion damage(FrameRegion old,FrameRegion now) {
    return {std::min(old.left,now.left),std::min(old.top,now.top),
            std::max(old.right,now.right),std::max(old.bottom,now.bottom)};
  }
  // The centered [44,358) panel window begins at canvas coordinate 43.
  static constexpr int offset=43, band_width=314;
  bool prepared(const Spinner &s) const {
    return theme==int(s.theme) && cap==int(s.brake);
  }
  uint16_t *palette() const { return glow(2); }
  uint16_t *coverage(int depth) const { return palette()+(depth+12)*193; }
#if defined(__XTENSA__) && defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize ("O3")
#endif
  void draw(uint16_t *pixels,int stride,int top,int bottom,const Pose &pose,int origin) const {
    const int left=std::max(-157,origin-200);
    const int right=std::min(157,origin+stride-200);
    const auto row=[&](int y){ return pixels+(y-top)*stride+200-origin; };
    for (int y=std::max(top,-157);y<std::min(bottom,157);++y) {
      auto *dst=row(y);
      if (std::abs(y)>91) {
        std::memset(dst+left,0,(right-left)*sizeof(uint16_t));
        continue;
      }
      const int h=half[std::abs(y)];
      std::memset(dst+left,0,(-h-left)*sizeof(uint16_t));
      // Outside the cap the hub grain repeats every four rows. Keep those
      // reads local. Atlas storage never aliases the canvas or DMA strips.
      const int source_y=std::abs(y)>52 ? 56+(y&3) : y;
      std::memcpy(dst-h,inner+(source_y+91)*hub+91-h,(2*h+1)*sizeof(uint16_t));
      std::memset(dst+h+1,0,(right-h-1)*sizeof(uint16_t));
    }
    for (int i=0;i<3;++i) {
      const auto stamp=[&](const Stamp &position,bool concave) {
        const auto [sx,sy,cx,cy,phase]=position;
        const int radius_px=concave ? 55 : 64;
        const auto *src=concave ? gap(phase) : tip(phase);
        for (int y=std::max(top,cy-radius_px);y<std::min(bottom,cy+radius_px+1);++y) {
          const int dy=y-cy;
          const int h=std::abs(y)<=91 ? half[std::abs(y)] : -1;
          const int span=concave ? cut[std::abs(dy)] : rim[std::abs(dy)];
          const auto copy=[&](int first,int last) {
            if (first>last) return;
            const int offset=(dy+radius_px)*(2*radius_px+1)+radius_px+first-cx;
            std::memcpy(row(y)+first,src+offset,(last-first+1)*sizeof(uint16_t));
          };
          if (concave) copy(std::max(-h,cx-span),std::min(h,cx+span));
          else {
            // Recess pixels are baked into each tip. Extend the outward
            // run into the hub only where the recess is visible.
            int l=-h-1, r=h+1;
            if (std::abs(dy)<=41) {
              const int w=recess[std::abs(dy)];
              const int center=std::abs(y)<=52 ? cap_width[std::abs(y)] : -1;
              int first=cx-w, last=cx+w;
              if (center>=0 && std::abs(cx)-w<=center) {
                if (cx<0) last=std::min(last,-center-1);
                else first=std::max(first,center+1);
              }
              if (first<=last) {
                if (last>=h) r=std::min(r,first);
                else if (first<=-h) l=std::max(l,last);
                else copy(first,last);
              }
            }
            copy(cx-span,std::min(l,cx+span));
            copy(std::max(r,cx-span),cx+span);
          }
          // Only the narrow silhouette band needs exact subpixel coverage.
          // The two sides of the join use the same 1/16 px geometry, while
          // the shaded interior still comes from the four cached phases.
          const int distance=std::abs(y*16-sy);
          const int edge_radius=concave ? 640 : 1008;
          if (distance<edge_radius+24) {
            const int yy=distance*distance;
            const auto [lo,hi]=concave ? rotor_detail::gap_edges[distance]
                                        : rotor_detail::blade_edges[distance];
            const auto edge=[&](int left,int right) {
              for (int x=left;x<=right;++x) {
                if ((std::abs(x)<=h)!=concave) continue;
                const int dx=x*16-sx, dy=y*16-sy;
                const int d=dx*dx+yy-edge_radius*edge_radius;
                const int depth=concave ? d/1280 : -d/2016;
                if (depth<=-12) { row(y)[x]=0; continue; }
                const int normal=concave ? (dx+2*dy)/13 : -(dx+2*dy)/20;
                // The exact edge spans bound depth to [-24,24] and
                // |normal| to 116. Interior pixels need no alpha blend.
                const int tone=rotor_detail::edge_light[(depth+11)*233+normal+116];
                const auto *colors=coverage(std::min(depth,12));
                row(y)[x]=colors[std::clamp(80+tone+rotor_detail::grain[y&3][x&3],0,192)];
              }
            };
            edge((sx-hi+15)>>4,(sx-lo)>>4);
            edge((sx+lo+15)>>4,(sx+hi)>>4);
          }
        }
      };
      stamp(pose.tips[i],false);
      stamp(pose.gaps[i],true);
    }
    const int trail=pose.trail;
    if (trail) for (int i=0;i<3;++i) {
      const int cx=pose.glow_x[i], cy=pose.glow_y[i];
      for (int y=std::max(top,cy-64);y<std::min(bottom,cy+65);++y) {
        const int h=rim[std::abs(y-cy)];
        const auto *source=glow(trail>=13)+(y-cy+64)*blade+64;
        auto *out=row(y)+cx;
        const int hole=rotor_detail::clear_core[std::abs(y-cy)];
        const int dy=std::abs(y-pose.tips[i].cy);
        const int offset=pose.tips[i].cx-cx;
        const int core=dy<=58 ? rotor_detail::opaque_core[dy] : -1;
        const auto paint=[&](int lo,int hi) {
          for (int x=lo;x<=hi;++x) if (!out[x]) out[x]=source[x];
        };
        const auto exposed=[&](int lo,int hi) {
          if (core<0) { paint(lo,hi); return; }
          paint(lo,std::min(hi,offset-core-1));
          paint(std::max(lo,offset+core+1),hi);
        };
        exposed(-h,std::min(-1,-hole-1));
        exposed(std::max(0,hole+1),h);
      }
    }
  }
};
#if defined(__XTENSA__) && defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
#endif

class FocusCanvas {
 public:
  explicit FocusCanvas(uint16_t *pixels, int stride = focus_canvas, int first = 0, int rows = focus_canvas)
      : pixels_(pixels), stride_(stride), first_(first), end_(first + rows) {}

  void draw(FocusPage page, int remaining, bool running, std::optional<bool> online = std::nullopt,
            std::optional<int> volume = std::nullopt, FocusControl selected = FocusControl::none, PlayerDisplay player = {},
            uint8_t timeout_minutes = 0, bool save_failed = false, [[maybe_unused]] const DisplayEditor &editor = {}) {
    box({0, 0, focus_canvas, focus_canvas}, black);
    if (honeycomb(page)) {
      if (page == FocusPage::display) label(U"显示", 200, 13, soft);
      if (page == FocusPage::toys) label(U"玩具盒", 200, 45, soft);
      if (page == FocusPage::settings) label(U"设置", 200, 13, soft);
      for (const auto &icon : launcher_icons(online.has_value(), volume.has_value(), page))
        draw_launcher_icon(icon, running, online.value_or(false), icon.control == selected);
      return;
    }

#if PET_AQUARIUM
    if (adjustable(page) || page == FocusPage::dark || page == FocusPage::schedule) {
      draw_profile(page, editor);
      if (save_failed) label(U"保存失败", 200, 277, amber);
      box(volume_back, card, 24);
      label(U"返回", 200, 325, white);
      return;
    }
    if (page == FocusPage::timeout) {
      label(U"睡眠后关屏", 200, 52, white);
      constexpr std::string_view numbers[]{"", "30", "60", "120"};
      for (int i = 0; i < int(display_choices.size()); ++i) {
        const auto rect = display_option(i);
        const bool active = timeout_minutes == off_minutes[i];
        const auto ink = active ? mint : white;
        const int cx = rect.x + rect.w / 2;
        box(rect, active ? mint : card, 22);
        if (active) box({rect.x+2, rect.y+2, rect.w-4, rect.h-4}, green_card, 20);
        if (i == 0) label(U"常亮", cx, rect.y + 24, ink);
        else {
          digits(numbers[i], cx - 25, rect.y + 24, countdown_advance, ink, countdown_glyphs);
          label(U"分钟", cx + (i == 3 ? 25 : 17), rect.y + 24, ink);
        }
      }
      if (save_failed) label(U"保存失败", 200, 274, amber);
      box(volume_back, card, 24);
      label(U"返回", 200, 325, white);
      return;
    }
#else
    (void)timeout_minutes;
    (void)save_failed;
#endif
    if (page == FocusPage::music) {
      const int level = volume.value_or(0);
      label(U"音乐", 200, 28, soft);
      circle(200, 96, 39, volume_colors.fill);
#if PET_RESOURCES && PET_AUDIO_CUES && PET_AQUARIUM
      if (player.playing) label(U"宠物", 200, 84, volume_colors.ink);
      else
#endif
        music_note(200, 95, volume_colors.ink);
#if PET_AUDIO_CUES
      if (player.track < round_audio::music_tracks) label(round_audio::playlist[player.track].title, 200, 142, white);
#else
      constexpr std::array titles{U"林间", U"晚风", U"静音"};
      if (player.track < titles.size()) label(titles[player.track], 200, 142, white);
#endif
      box({92, 178, 216, 4}, track, 2);
      if (player.progress) box({92, 178, int(player.progress), 4}, mint);
      time(0, player.elapsed, 116, 185, telemetry_advance, soft, telemetry_glyphs);
      time(0, player.duration, 284, 185, telemetry_advance, soft, telemetry_glyphs);
      for (int dir : {-1, 1}) {
        const int x = 200 + dir * 99;
        circle(x, 251, 28, card);
        play_triangle(x, 251, dir, 8, soft);
        box({x + dir * 9 - 1, 243, 3, 17}, soft);
      }
      circle(200, 250, 38, mint);
      if (player.playing) {
        box({189, 238, 7, 25}, green_card, 2);
        box({204, 238, 7, 25}, green_card, 2);
      } else play_triangle(202, 250, 1, 13, green_card);
      if (level == 0) label(U"请调音量", 200, 288, amber);
      else {
        for (int n = 0; n < 7; ++n)
          box({166 + 10*n, 304 - n, 6, 4+n}, n < level ? mint : track, 2);
      }
      volume_key_hint(true, level < 7);
      volume_key_hint(false, level > 0);
      box(volume_back, card, 24);
      label(U"返回", 200, 326, white);
      return;
    }

    if (page == FocusPage::volume) {
      const int value = volume.value_or(0);
      label(U"音量", 200, 40, soft);
      const char digit = char('0' + value);
      digits({&digit, 1}, 200, 79, timer_advance, white, timer_glyphs);
      for (int i = 0; i < 7; ++i)
        box({171, 266 - 18 * i, 58, 13}, i < value ? mint : track, 6);
      volume_key_hint(true, value < 7);
      volume_key_hint(false, value > 0);
      const int back_y = volume_back.y + volume_back.h / 2;
      box({141, back_y - 21, 118, 42}, card, 21);
      for (int i = -6; i <= 6; ++i)
        box({161 + std::abs(i), back_y + i, 3, 1}, soft);
      label(U"返回", 211, back_y - 12, white);
      return;
    }

    constexpr int duration = FocusTimer::seconds_per_session;
    const int ticks = running ? std::clamp(remaining, 0, duration) * 178 / duration : 178;
    for (int tick = 0; tick < 178; ++tick) {
      constexpr double step = 3.141592653589793 / 90;
      circle(200 + int(std::sin(step * tick) * 111), 173 - int(std::cos(step * tick) * 111),
             3, tick < ticks ? mint : track);
    }
    label(U"专注", 200, 120, soft);
    time(remaining / 60, remaining % 60, 200, 159, timer_advance, white, timer_glyphs);
    box(timer_button, running ? card : green_card, 25);
    label(running ? U"取消" : U"开始", 200, timer_button.y + 14, running ? soft : mint);
  }

#if PET_AUDIO_CUES
  void song(std::u32string_view title, unsigned progress, unsigned energy, unsigned phase) {
    constexpr auto lilac = focus_rgb565(195, 183, 254);
    constexpr auto violet = focus_rgb565(48, 40, 83);
    const int rise = int(phase % 48);
    for (int dir : {-1, 1}) {
      const int dy = dir < 0 ? rise : (rise+24)%48;
      const int x = 200 + dir * (121 + std::abs(24-dy)/2);
      const int y = 155 - dy - int(energy)/6;
      if (y+18 >= first_ && y-18 < end_) music_note(x, y, dy < 32 ? lilac : soft);
    }
    if (end_ <= song_card.y || first_ >= song_card.y + song_card.h) return;
    box(song_card, lilac, 31);
    circle(123, 322, 22, violet);
    for (int i = -2; i <= 2; ++i) {
      const int h = 2 + int(energy) * (12 - 3*std::abs(i)) / 100;
      box({122+i*6, 322-h, 3, 2*h+1}, lilac, 1);
    }
    label(title.substr(0, 5), 219, 302, violet);
    box({160, 335, 118, 4}, soft, 2);
    const int length = int(std::min(100u,progress)*118/100);
    if (length) box({160,335,length,4}, violet);
  }
#endif

#if PET_AQUARIUM
  // A packed band is valid only for a prepared atlas. Theme and brake
  // changes use the regular canvas before any new strips are submitted.
  // Prepaint the busy center in the existing 400px canvas. Both bounds
  // are panel coordinates aligned to the 20-row DMA strips starting at 44.
  static constexpr int rotor_top=124, rotor_bottom=284;
  void rotor_center(const Spinner &s,RotorAtlas &cache,const RotorAtlas::Pose &pose) {
    FocusCanvas(pixels_+(rotor_top-1)*stride_,stride_,rotor_top-1,rotor_bottom-rotor_top)
        .rotor(s,&cache,false,&pose);
  }
  static void rotor_band(uint16_t *out,int panel_y,int rows,const Spinner &s,
                         RotorAtlas &cache,const RotorAtlas::Pose &pose,
                         FrameRegion area=RotorAtlas::full_area) {
    FocusCanvas(out,area.width(),panel_y-1,rows).rotor(s,&cache,false,&pose,area.left-1);
  }
  void rotor(const Spinner &s, RotorAtlas *cache=nullptr, bool full=true,
             const RotorAtlas::Pose *band=nullptr,int origin=0) {
    // Four fractional bits keep the silhouettes moving smoothly at low speeds.
    struct Point { int x, y; };
    Point gaps[3], lobes[3];
    constexpr int colors[][3]{{248,232,227}, {88,116,154}, {112,222,210}};
    const auto &base = colors[s.theme];
    uint16_t local_shade[193];
    auto *shade=cache ? cache->palette() : local_shade;
    if (!cache || cache->theme!=int(s.theme)) for (int i=0; i<=192; ++i) {
      const auto channel = [&](int n) {
        const int v = base[n];
        return i <= 80 ? v*(i+144)/224 : v + (255-v)*(i-80)/112;
      };
      shade[i] = focus_rgb565(channel(0),channel(1),channel(2));
    }
    const auto blend = [](uint16_t from, uint16_t to, int alpha) {
      if (alpha >= 32) return to;
      if (alpha <= 0) return from;
      const auto lanes = [](unsigned v) {
        const unsigned p = ((v << 8) | (v >> 8)) & 65535;
        return (p | (p << 16)) & 0x07e0f81fu;
      };
      const unsigned v = ((lanes(from)*(32-alpha)+lanes(to)*alpha)>>5) & 0x07e0f81fu;
      const uint16_t c = v | (v>>16);
      return uint16_t(c<<8 | c>>8);
    };
    if (full || !cache) box({0,0,400,400}, black);
    const int trail=s.trail();
    const auto tint = [&](int x, int y, int value) {
      return shade[std::clamp(80+value+rotor_detail::grain[y&3][x&3],0,192)];
    };
    const auto material = [&](int x, int y, int depth, int normal) -> uint16_t {
      if (depth <= -12) return black;
      int tone = cache ? 0 : -(x+2*y)/28;
      if (depth < 256) {
        tone += (cache ? 0 : trail)*(256-depth)/288;
        if (cache && depth<=24 && normal>=-116 && normal<=116)
          tone+=rotor_detail::edge_light[(depth+11)*233+normal+116];
        else tone+=rotor_detail::lighting(depth,normal);
      }
      return blend(black,tint(x,y,tone),16+depth*4/3);
    };
    const auto well_color=[&](int x,int y,int dx,int dy) {
      const int r=(dx*dx+dy*dy)/256;
      const int lip=std::max(0,660-std::abs(r-940));
      const int glow=std::max(0,420-std::abs(r-760));
      const int l=(dx+2*dy)/16;
      return tint(x,y,(cache ? 0 : -(x+2*y)/28)+(1600-r)/70+lip*(l-20)/2048+glow*std::max(0,l)/700);
    };
    const int top=first_-200, bottom=end_-200;
    if (cache && cache->theme!=int(s.theme)) {
      auto &c=*cache;
      for (int depth=-11;depth<12;++depth) for (int tone=0;tone<193;++tone)
        c.coverage(depth)[tone]=blend(black,shade[tone],16+depth*4/3);
      const auto widths=[](auto &dst,int squared) {
        int i=0;
        for (auto &v:dst) { v=int(std::sqrt(float(squared-i*i))); ++i; }
      };
      widths(c.cap_width,2704);
      widths(c.half,8370);
      widths(c.rim,4096);
      widths(c.cut,3025);
      widths(c.recess,1681);
      for (int y=-91;y<=91;++y) for (int x=-91;x<=91;++x)
        c.inner[(y+91)*183+x+91]=tint(x,y,0);
      for (int p=0;p<4;++p) {
        for (int y=-64;y<=64;++y) for (int x=-64;x<=64;++x) {
          const int dx=x*16-(p&1)*8,dy=y*16-(p>>1)*8,r=dx*dx+dy*dy;
          const int at=(y+64)*129+x+64;
          int depth=(1008*1008-r)/2016;
          if (depth<256) depth+=depth*depth/2016;
          c.tip(p)[at]=x*x+y*y<=41*41 ? well_color(x,y,dx,dy) :
              r>1024*1024 ? black : material(x,y,depth,-(dx+2*dy)*(1008+depth)/20321);
          if (std::abs(x)<=55 && std::abs(y)<=55) {
            int d=(r-640*640)/1280;
            if (d<320) d-=d*d/1280;
            c.gap(p)[(y+55)*111+x+55]=material(x,y,d,(dx+2*dy)/13*(640-d)/640);
          }
          if (p<2) {
            const int rr=x*x+y*y;
            const int glow=std::max(0,std::min(4096-rr,(rr-900)*2));
            c.glow(p)[at]=blend(black,shade[104],glow*(p ? 21 : 9)/5500);
          }
        }
      }
      // Leave the raw shade table intact for subsequent brake changes.
      std::copy_n(shade,193,c.coverage(12));
      if (c.filter) {
        c.filter->apply(c.outer,c.first_bytes/2);
        c.filter->apply(c.inner,c.hub*c.hub+2*c.blade*c.blade);
        c.filter->apply(c.coverage(-11),24*193);
      }
      cache->theme=s.theme;
      cache->cap=-1;
    }
    if (band) cache->draw(pixels_,stride_,top,bottom,*band,origin);
    else if (cache) cache->draw(pixels_,stride_,top,bottom,RotorAtlas::Pose(s),origin);
    else {
    const auto surface=[&](int x,int y,int depth,int normal) {
      if (depth>-12) pixels_[(200+y-first_)*stride_+200+x]=material(x,y,depth,normal);
    };
    // A fading band behind each blade. Scan just the annulus,
    // leaving the center fixed and avoiding a second framebuffer.
    if (trail) {
      for (int i=0;i<3;++i) {
        const float a=s.angle+i*(Spinner::turn/3)-std::copysign(trail*.014f,s.speed);
        const int cx=std::lround(92*std::sin(a)), cy=-std::lround(92*std::cos(a));
        for (int y=std::max(top,cy-63);y<std::min(bottom,cy+64);++y) {
          const int yy=(y-cy)*(y-cy);
          const int outer=int(std::sqrt(float(4096-yy)));
          const int inner=int(std::sqrt(float(std::max(0,900-yy))));
          for (int dx=inner;dx<=outer;++dx) {
            const int r=dx*dx+yy;
            const int glow=std::max(0,std::min(4096-r,(r-900)*2));
            const int alpha=glow*trail/5500;
            if (!alpha) continue;
            for (int x : {cx-dx,cx+dx}) {
              auto &p=pixels_[(200+y-first_)*stride_+200+x];
              p=blend(p,shade[104],alpha);
              if (!dx) break;
            }
          }
        }
      }
    }
    constexpr int join2 = 8370; // radius through lobe/waist tangencies
    for (int i=0;i<3;++i) {
      const float a=s.angle+i*(Spinner::turn/3);
      const auto at = [](float angle, float radius) {
        return Point{int(std::lround(16*radius*std::sin(angle))),
                     -int(std::lround(16*radius*std::cos(angle)))};
      };
      const auto c=lobes[i]=at(a,92.f);
      gaps[i]=at(a+Spinner::turn/6,111.322f);
      const int cx=c.x/16, cy=c.y/16;
      for (int y=std::max(top,cy-65); y<std::min(bottom,cy+66); ++y) {
        const int dy=y*16-c.y;
        for (int x=cx-65; x<=cx+65; ++x) {
          const int dx=x*16-c.x;
          const int r=dx*dx+dy*dy;
          if (r > 1024*1024 || x*x+y*y <= join2) continue;
          // Correct the squared-distance approximation on both sides
          // of the join so the reflected band keeps a consistent width.
          int depth=(1008*1008-r)/2016;
          if (depth<256) depth+=depth*depth/2016;
          surface(x,y,depth,-(dx+2*dy)*(1008+depth)/20321);
        }
      }
    }
    for (int y=std::max(top,-91); y<std::min(bottom,92); ++y) {
      const int half=int(std::sqrt(float(join2-y*y)));
      for (int x=-half;x<=half;++x) {
        int depth=320, normal=0;
        for (const auto g : gaps) {
          const int dx=x*16-g.x, dy=y*16-g.y;
          const int d=(dx*dx+dy*dy-640*640)/1280;
          if (d < depth) { depth=d; normal=(dx+2*dy)/13; }
        }
        if (depth<320) {
          depth-=depth*depth/1280;
          normal=normal*(640-depth)/640;
        }
        surface(x,y,depth,normal);
      }
    }
    // Recesses and central cap share the same fixed upper-left light.
    for (int i=0;i<3;++i) {
      const auto [cx,cy]=lobes[i];
      for (int y=std::max(top,cy/16-41);y<std::min(bottom,cy/16+42);++y)
        for (int x=cx/16-41;x<=cx/16+41;++x) {
          const int dx=x*16-cx, dy=y*16-cy;
          const int r=(dx*dx+dy*dy)/256;
          if (r>=1600) continue;
          pixels_[(200+y-first_)*stride_+200+x]=well_color(x,y,dx,dy);
        }
    }
    }
    if (cache && cache->filter && cache->cap==int(s.brake)) return;
    // The center is fixed. Update its cached disk only when the press changes.
    if (!cache || cache->cap!=int(s.brake)) {
    for (int y=std::max(top,-52);y<std::min(bottom,53);++y)
      for (int x=-52;x<=52;++x) {
        const int r=x*x+y*y;
        if (r>2704) continue;
        const int l=-(x+2*y);
        const int face=(s.brake ? 5-l/5 : 26+l/3)+std::max(0,400-std::abs(r-1620))*(l+80)/880;
        const int shadow=(2704-r)*(l-110)/(s.brake ? 4096 : 2048);
        const int weight=std::clamp((s.brake ? 1940 : 2100)-r,0,256);
        const auto ink=tint(x,y,(weight*face+(256-weight)*shadow)/256);
        pixels_[(200+y-first_)*stride_+200+x]=ink;
        if (cache) cache->inner[(y+91)*183+x+91]=ink;
      }
    if (cache && top<=-52 && bottom>52) cache->cap=int(s.brake);
    }
    const auto dot = [&](int x,int y,int radius,uint16_t ink) {
      for (int j=-radius;j<=radius;++j) {
        if (y+j<first_ || y+j>=end_) continue;
        for (int i=-radius;i<=radius;++i) {
          auto &p=pixels_[(y+j-first_)*stride_+x+i-origin];
          p=blend(p,ink,16+(radius*radius-i*i-j*j)*12/radius);
        }
      }
    };
    if (s.theme == 2) {
      dot(200,207,12,shade[33]);
      for (int i : {-1,1}) {
        dot(200+i*16,197,5,shade[33]);
        dot(200+i*6,188,5,shade[33]);
      }
    }
    // Blend the paw in source colors before caching the finished disk.
    if (cache && cache->filter) {
      for (int y=std::max(top,-52);y<std::min(bottom,53);++y) {
        const int h=cache->cap_width[std::abs(y)];
        auto *row=pixels_+(200+y-first_)*stride_+200-h-origin;
        cache->filter->apply(row,2*h+1);
        std::copy_n(row,2*h+1,cache->inner+(91+y)*183+91-h);
      }
    }
  }
#endif

  void voice_hint(std::u32string_view caption, bool recording) {
    if (end_ <= voice_pad.y || first_ >= voice_pad.y + voice_pad.h) return;
    box(voice_pad, recording ? focus_rgb565(104, 51, 47) : green_card, voice_pad.h / 2);
    label(caption, 200, voice_pad.y + 14, white);
  }

 private:
  friend class DesktopArc;
  static constexpr auto black = focus_rgb565(0, 0, 0);
  static constexpr auto card = focus_rgb565(20, 27, 24);
  static constexpr auto green_card = focus_rgb565(24, 50, 40);
  static constexpr auto white = focus_rgb565(239, 245, 239);
  static constexpr auto soft = focus_rgb565(167, 185, 178);
  static constexpr auto amber = focus_rgb565(235, 199, 144);
  static constexpr auto battery_amber = focus_rgb565(255, 209, 74);
  static constexpr auto mint = focus_rgb565(146, 224, 192);
  static constexpr auto track = focus_rgb565(36, 57, 49);

  void box(FocusBox area, uint16_t value, int radius = 0) {
    for (int y = std::max(area.y, first_); y < std::min(area.y + area.h, end_); ++y) {
      const int dy = std::max({area.y + radius - y, y - (area.y + area.h - 1 - radius), 0});
      int inset = 0;
      while (inset < radius && (radius - inset) * (radius - inset) + dy * dy > radius * radius) ++inset;
      auto *row = pixels_ + (y - first_) * stride_;
      std::fill_n(row + area.x + inset, std::max(0, area.w - 2 * inset), value);
    }
  }
  void circle(int cx, int cy, int radius, uint16_t value) {
    for (int y = std::max(cy - radius, first_); y <= std::min(cy + radius, end_ - 1); ++y) {
      int x = radius;
      while (x * x + (y-cy) * (y-cy) > radius * radius) --x;
      std::fill_n(pixels_ + (y - first_) * stride_ + cx - x, 2 * x + 1, value);
    }
  }
  struct IconColors {
    uint16_t fill, rim, ink;
  };

  static constexpr IconColors pet_colors{focus_rgb565(228, 211, 179), focus_rgb565(243, 228, 201),
                                         focus_rgb565(68, 52, 37)};
  static constexpr IconColors focus_colors{focus_rgb565(35, 63, 53), focus_rgb565(59, 88, 74), mint};
  static constexpr IconColors volume_colors{focus_rgb565(52, 48, 62), focus_rgb565(78, 71, 88),
                                            focus_rgb565(220, 208, 235)};
  static constexpr IconColors online_colors{focus_rgb565(32, 58, 64), focus_rgb565(53, 81, 88),
                                            focus_rgb565(170, 219, 221)};
  static constexpr IconColors offline_colors{focus_rgb565(42, 46, 46), focus_rgb565(64, 70, 70), soft};

  void bubble(const LauncherIcon &icon, IconColors colors, bool selected) {
    circle(icon.x, icon.y, icon.hit_radius, selected ? mint : colors.rim);
    circle(icon.x, icon.y, icon.hit_radius - (selected ? 3 : 1), colors.fill);
  }

  // A ninety-degree wave, used upright for Wi-Fi and facing right for a speaker.
  void wave(int x, int y, int radius, bool right, uint16_t ink) {
    for (int side = -radius; side <= radius; ++side) {
      const int reach = int(std::sqrt(radius * radius - side * side));
      if (std::abs(side) <= reach)
        circle(x + (right ? reach : side), y + (right ? side : -reach), 2, ink);
    }
  }

  void music_note(int x, int y, uint16_t ink) {
    box({x-7, y-14, 20, 5}, ink, 1);
    box({x-7, y-12, 4, 23}, ink);
    box({x+9, y-13, 4, 20}, ink);
    circle(x-10, y+10, 6, ink);
    circle(x+6, y+7, 6, ink);
  }

  void play_triangle(int x, int y, int direction, int radius, uint16_t ink) {
    for (int col = 0; col < 2*radius; ++col) {
      const int half = radius - col/2;
      box({x + direction*(col-radius), y-half, 1, 2*half+1}, ink);
    }
  }

#if PET_AQUARIUM
  void draw_profile(FocusPage page, const DisplayEditor &editor) {
    const auto &profile = editor.draft;
    const auto bar = [&](FocusControl id, std::u32string_view title, int value) {
      const int y = slider_box(id == FocusControl::day_slider).y + 27;
      const auto ink = id == FocusControl::warmth_slider ? amber : editor.active == id ? mint : soft;
      label(title, 94, y-56, ink);
      char number[4];
      auto end = std::to_chars(number, number+3, value).ptr;
      *end++ = '%';
      digits({number, size_t(end-number)}, 298, y-53, telemetry_advance, ink, telemetry_glyphs);
      const int min = id == FocusControl::warmth_slider ? 0 : 1;
      const int length = (value-min)*260/(100-min);
      box({70, y-5, 260, 10}, track, 5);
      box({70, y-5, length, 10}, ink);
      circle(70+length, y, 13, ink);
    };
    if (page == FocusPage::brightness) {
      label(U"亮度", 200, 30, white);
      bar(FocusControl::day_slider, U"日间", profile.day);
      bar(FocusControl::night_slider, U"夜间", profile.night);
    } else if (page == FocusPage::schedule) {
      label(U"夜间时段", 200, 26, white);
      box(auto_button, profile.automatic ? green_card : card, 24);
      label(profile.automatic ? U"自动降亮  开" : U"自动降亮  关", 200, 87, profile.automatic ? mint : soft);
      for (int i = 0; i < 4; ++i) {
        const auto b = time_button(i);
        box(b, card, 24);
        label(i%2 ? U"+" : U"−", b.x+30, b.y+16, white);
      }
      for (int i = 0; i < 2; ++i) {
        const int t = i ? profile.end : profile.start;
        label(i ? U"结束" : U"开始", 151, 155+70*i, soft);
        time(t/4, t%4*15, 230, 155+70*i, countdown_advance, white, countdown_glyphs);
      }
    } else {
      const bool dark = page == FocusPage::dark;
      label(dark ? U"深色" : U"夜览", 200, 38, white);
      constexpr std::u32string_view names[]{U"关", U"开", U"自动"};
      for (int i = 0; i < 3; ++i) {
        const auto b = mode_button(i, dark);
        const bool on = (dark ? profile.dark : profile.shift) == DisplayMode(i);
        box(b, on ? green_card : card, 24);
        label(names[i], b.x+48, b.y+20, on ? mint : white);
      }
      if (!dark) bar(FocusControl::warmth_slider, U"暖度", profile.warmth);
    }
  }
#endif

  void draw_launcher_icon(const LauncherIcon &icon, bool running, bool online, bool selected) {
    const int x = icon.x, y = icon.y - 12;
    std::u32string_view name;
    uint16_t caption = white;
    switch (icon.control) {
      case FocusControl::pet:
        bubble(icon, pet_colors, selected);
        caption = pet_colors.ink;
        circle(x - 5, y + 6, 8, pet_colors.ink);
        circle(x + 5, y + 6, 8, pet_colors.ink);
        circle(x, y + 1, 8, pet_colors.ink);
        circle(x - 15, y - 6, 5, pet_colors.ink);
        circle(x - 6, y - 14, 5, pet_colors.ink);
        circle(x + 6, y - 14, 5, pet_colors.ink);
        circle(x + 15, y - 6, 5, pet_colors.ink);
        name = U"宠物";
        break;
      case FocusControl::meal: {
        constexpr IconColors rice{focus_rgb565(85, 59, 47), focus_rgb565(116, 84, 65), white};
        bubble(icon, rice, selected);
        for (int row = 0; row < 30; ++row) {
          const int half = 5 + std::min(row, 24) / 2;
          box({x - half, y - 16 + row, 2 * half + 1, 1}, rice.ink);
        }
        box({x - 6, y + 2, 13, 13}, focus_rgb565(44, 60, 50), 2);
        name = U"饭团";
        break;
      }
      case FocusControl::focus:
        bubble(icon, focus_colors, selected);
        circle(x, y + 1, 17, focus_colors.ink);
        circle(x, y + 1, 13, focus_colors.fill);
        box({x - 1, y - 8, 3, 11}, white, 1);
        box({x - 1, y, 10, 3}, white, 1);
        box({x - 5, y - 21, 11, 4}, white, 2);
        if (running) circle(x + 25, y - 17, 4, focus_colors.ink);
        name = U"专注";
        break;
      case FocusControl::volume:
        bubble(icon, volume_colors, selected);
        box({x - 21, y - 6, 11, 13}, volume_colors.ink, 2);
        for (int i = 0; i < 12; ++i) box({x - 12 + i, y - 5 - i, 1, 11 + 2 * i}, volume_colors.ink);
        wave(x, y, 10, true, volume_colors.ink);
        wave(x, y, 19, true, volume_colors.ink);
        name = U"音量";
        break;
      case FocusControl::music:
        bubble(icon, volume_colors, selected);
        music_note(x, y, volume_colors.ink);
        name = U"音乐";
        break;
#if PET_AQUARIUM
      case FocusControl::settings: {
        constexpr IconColors gear{focus_rgb565(44, 54, 70), focus_rgb565(81, 96, 118), focus_rgb565(202, 222, 249)};
        bubble(icon, gear, selected);
        for (auto [dx, dy] : std::array<std::array<int, 2>, 8>{{
              {0,-16},{11,-11},{16,0},{11,11},{0,16},{-11,11},{-16,0},{-11,-11}}})
          circle(x + dx, y + dy, 4, gear.ink);
        circle(x, y, 16, gear.ink);
        circle(x, y, 8, gear.fill);
        caption = gear.ink;
        name = U"设置";
        break;
      }
      case FocusControl::back:
        bubble(icon, offline_colors, selected);
        box({x - 14, y - 2, 32, 5}, soft, 2);
        for (int dy = -13; dy <= 13; ++dy)
          circle(x - 15 + std::abs(dy), y + dy, 2, soft);
        caption = soft;
        name = U"返回";
        break;
      case FocusControl::brightness:
        bubble(icon, pet_colors, selected);
        circle(x, y, 10, pet_colors.ink);
        for (int i : {-1, 1}) {
          circle(x+17*i, y, 2, pet_colors.ink);
          circle(x, y+17*i, 2, pet_colors.ink);
          for (int j : {-1, 1}) circle(x+12*i, y+12*j, 2, pet_colors.ink);
        }
        caption = pet_colors.ink;
        name = U"亮度";
        break;
      case FocusControl::dark:
        bubble(icon, offline_colors, selected);
        circle(x, y, 16, soft);
        circle(x, y, 13, offline_colors.fill);
        for (int i = 0; i < 14; ++i) {
          const int h = int(std::sqrt(196-i*i));
          box({x+i, y-h, 1, 2*h+1}, soft);
        }
        name = U"深色";
        break;
      case FocusControl::schedule:
        bubble(icon, focus_colors, selected);
        circle(x, y, 17, mint);
        circle(x, y, 14, focus_colors.fill);
        box({x-1, y-10, 3, 12}, mint);
        box({x, y-1, 10, 3}, mint);
        name = U"时段";
        break;
      case FocusControl::timeout:
        bubble(icon, online_colors, selected);
        circle(x, y, 16, online_colors.ink);
        circle(x, y, 13, online_colors.fill);
        box({x-7, y-18, 15, 14}, online_colors.fill);
        box({x-2, y-19, 5, 19}, online_colors.ink, 2);
        name = U"关屏";
        break;
      case FocusControl::night_shift:
      case FocusControl::display:
        bubble(icon, volume_colors, selected);
        circle(x, y, 16, volume_colors.ink);
        circle(x + 7, y - 6, 14, volume_colors.fill);
        circle(x + 12, y - 10, 3, amber);
        caption = volume_colors.ink;
        name = icon.control == FocusControl::display ? U"显示" : U"夜览";
        break;
      case FocusControl::toys:
      case FocusControl::spinner: {
        constexpr IconColors colors{focus_rgb565(51, 43, 77), focus_rgb565(87, 72, 119), focus_rgb565(211, 194, 255)};
        bubble(icon, colors, selected);
        for (int i : {-1, 0, 1}) {
          const int cy = y + (i ? 9 : -16);
          circle(x + i*15, cy, 11, colors.ink);
          circle(x + i*15, cy, 5, colors.fill);
        }
        circle(x, y, 9, colors.ink);
        name = icon.control == FocusControl::toys ? U"玩具盒" : U"陀螺";
        break;
      }
      case FocusControl::aquarium: {
        constexpr IconColors tank{focus_rgb565(14, 53, 65), focus_rgb565(38, 89, 99), focus_rgb565(133, 226, 204)};
        bubble(icon, tank, selected);
        for (int i = 0; i < 13; ++i) box({x - 25 + i, y - 10 + i / 2, 1, 21 - i}, tank.ink);
        circle(x + 3, y, 14, tank.ink);
        circle(x + 11, y - 3, 2, tank.fill);
        circle(x + 21, y - 10, 2, tank.ink);
        name = U"鱼缸";
        break;
      }
#endif
#if PET_CHAT_PREVIEW
      case FocusControl::chat:
        bubble(icon, online_colors, selected);
        box({x - 19, y - 16, 38, 26}, online_colors.ink, 8);
        box({x - 12, y + 5, 6, 10}, online_colors.ink, 2);
        for (const int n : {-9, 0, 9}) circle(x + n, y - 3, 2, online_colors.fill);
        name = U"聊天";
        break;
#endif
      case FocusControl::voice:
        bubble(icon, volume_colors, selected);
        box({x - 7, y - 18, 15, 23}, volume_colors.ink, 7);
        for (int i = -12; i <= 12; ++i)
          circle(x + i, y + 12 - i*i/16, 2, volume_colors.ink);
        box({x - 1, y + 13, 3, 6}, volume_colors.ink);
        box({x - 7, y + 18, 15, 3}, volume_colors.ink);
        name = U"录音";
        break;
      case FocusControl::network: {
        const auto colors = online ? online_colors : offline_colors;
        bubble(icon, colors, selected);
        wave(x, y + 12, 26, false, colors.ink);
        wave(x, y + 12, 16, false, colors.ink);
        circle(x, y + 11, 4, colors.ink);
        name = online ? U"在线" : U"离线";
        break;
      }
      default:
        return;
    }
    label(name, x, icon.y + 13, caption);
  }

  // Front view with USB down. Both callouts point along the case button axes.
  void volume_key_hint(bool upper, bool active) {
    constexpr int center = focus_canvas / 2, radius = 217;
    const auto accent = active ? mint : track;
    const auto symbol = active ? white : soft;
    // Trace the bezel at the same angle as the case key, mirrored for the lower key.
    for (int dy = 113; dy <= 151; ++dy) {
      const int dx = int(std::lround(std::sqrt(radius * radius - dy * dy)));
      circle(center + dx, center + (upper ? -dy : dy), 2, accent);
    }
    const int x = 347, y = center + (upper ? -114 : 114);
    box({x - 8, y - 1, 17, 3}, symbol, 1);
    if (upper) box({x - 1, y - 8, 3, 17}, symbol, 1);
  }
  void weather_icon(Weather weather, int x, int y) {
    if (weather == Weather::clear) {
      circle(x, y, 5, amber);
      for (const auto &p : std::array{std::array{0, -9}, std::array{0, 9}, std::array{-9, 0},
          std::array{9, 0}, std::array{-6, -6}, std::array{6, -6}, std::array{-6, 6}, std::array{6, 6}})
        circle(x + p[0], y + p[1], 1, amber);
      return;
    }
    circle(x - 4, y, 4, soft);
    circle(x + 1, y - 2, 6, soft);
    circle(x + 6, y, 4, soft);
    box({x - 5, y + 1, 13, 4}, soft);
    if (weather == Weather::rain) {
      box({x - 3, y + 7, 2, 3}, mint);
      box({x + 4, y + 7, 2, 3}, mint);
    } else if (weather == Weather::snow) {
      circle(x - 3, y + 9, 1, white);
      circle(x + 4, y + 9, 1, white);
    }
  }
  void battery_icon(int percent, bool usb_power, uint16_t fill) {
    box({0, 2, 20, 11}, soft, 3);
    box({2, 4, 16, 7}, black, 1);
    if (percent > 0) box({3, 5, std::max(1, percent * 14 / 100), 5}, fill);
    box({21, 5, 2, 5}, soft);
    if (!usb_power) return;
    constexpr unsigned bolt[]{
      0b0010000, 0b0011000, 0b0001100, 0b0111110, 0b0110000, 0b0011000, 0b0001000,
    };
    for (int row = 0; row < int(std::size(bolt)); ++row)
      for (int col = 0; col < 7; ++col)
        if (bolt[row] >> col & 1) box({6 + col, 3 + row, 3, 3}, black);
    for (int row = 0; row < int(std::size(bolt)); ++row)
      for (int col = 0; col < 7; ++col)
        if (bolt[row] >> col & 1) box({7 + col, 4 + row, 1, 1}, white);
  }
  template <size_t Count, size_t Height>
  void time(int a, int b, int x, int y, int advance, uint16_t ink, const uint64_t (&glyphs)[Count][Height]) {
    const auto digit = [](int n) { return char('0' + n); };
    const char value[]{digit(a / 10), digit(a % 10), ':', digit(b / 10), digit(b % 10)};
    digits({value, sizeof(value)}, x, y, advance, ink, glyphs);
  }
  template <size_t Count, size_t Height>
  void digits(std::string_view value, int cx, int y, int advance, uint16_t ink,
              const uint64_t (&glyphs)[Count][Height]) {
    const int first_row = std::max(0, first_ - y);
    const int end_row = std::min(int(Height), end_ - y);
    if (first_row >= end_row) return;
    int x = cx - int(value.size()) * advance / 2;
    for (const auto ch : value) {
      const auto glyph = focus_digits.find(ch);
      if (glyph < Count) {
        for (int row = first_row; row < end_row; ++row) {
          auto bits = glyphs[glyph][row];
          int column = x;
          while (bits) {
            const int skipped = std::countr_zero(bits);
            bits >>= skipped;
            column += skipped;
            const int length = std::countr_one(bits);
            auto *dest = pixels_ + (y + row - first_) * stride_;
            std::fill_n(dest + column, length, ink);
            bits >>= length;
            column += length;
          }
        }
      }
      x += advance;
    }
  }
  void label(std::u32string_view value, int cx, int y, uint16_t ink) {
    int x = cx - int(value.size()) * 24 / 2;
    for (const auto ch : value) {
      const auto index = focus_characters.find(ch);
      if (index != std::u32string_view::npos) {
        for (int row = 0; row < 24; ++row)
          for (int col = 0; col < 24; ++col)
            if (focus_labels[index][row] & (1u << (23 - col))) box({x + col, y + row, 1, 1}, ink);
      }
      x += 24;
    }
  }

  uint16_t *pixels_;
  int stride_, first_, end_;
};
} // namespace vp8_daily
