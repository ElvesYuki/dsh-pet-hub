#pragma once

#include "aquarium_touch.h"
#include "pixel_shift.h"
#include "focus_menu_ui.h"
#include "aquarium_hunt.h"

#include <initializer_list>
#include <cstring>

namespace vp8_daily {

class Aquarium {
  struct Neon { uint16_t core, halo; };
  static constexpr Neon neon(unsigned r, unsigned g, unsigned b) {
    return {focus_rgb565(r, g, b), focus_rgb565(r / 6, g / 6, b / 6)};
  }

 public:
  static constexpr int side = 156, panel_side = 466, radius = 75;
  static constexpr int64_t frame_us = 16940, dim_frame_us = 66000;
  static constexpr auto food_ink = focus_rgb565(254, 182, 80);

  // 156 × 3 covers the 466-pixel panel after cropping one pixel on each edge.
  static void expand_rows(uint16_t *target, const uint16_t *scene, int y, int rows,
                          int left=0, int width=panel_side,const ScreenFilter *filter=nullptr) {
    for (int row=0; row<rows; ++row) {
      auto *out=target+row*width;
      if (row && (y+row+1)%3) {
        std::copy_n(out-width,width,out);
        continue;
      }
      const auto *src=scene+((y+row+1)/3)*side+(left+1)/3;
      const int lead=std::min(width,(3-(left+1)%3)%3);
      int x=0;
      if (lead) {
        std::fill_n(out,lead,ScreenFilter::color(filter,*src++));
        x=lead;
      }
      for (;x+3<=width;x+=3) out[x]=out[x+1]=out[x+2]=ScreenFilter::color(filter,*src++);
      if (x<width) std::fill(out+x,out+width,ScreenFilter::color(filter,*src));
    }
  }

  struct Fish {
    float x, y;
    int facing;
    float turn{};  // 0 = broadside, 1 = facing the viewer
    bool turning{};

    void swim(float target_x,float target_y,float speed,float dt,float duration) {
      const float dx=target_x-x, dy=target_y-y;
      const float forward=dx*facing;
      // Small reversals accumulate at the pivot instead of moving backwards.
      // The turn may unwind if a new pellet changes the target midway.
      if (forward<-.35f) turning=true;
      if (forward>.35f) turning=false;
      const bool pivot=turning || turn>0;
      if (pivot) {
        turn=std::max(0.f,turn+(turning ? 2.f : -2.f)*dt/duration);
        if (turn>=1.f) {
          facing=-facing;
          turn=2.f-turn;
          turning=false;
        }
      }
      const float along=(!pivot && forward>0) ? dx : 0.f;
      const float distance=std::sqrt(along*along+dy*dy);
      const float travel=std::min(1.f,speed*dt/std::max(1.f,distance));
      x+=along*travel;
      y+=dy*travel;
    }
  };

  void feed(int x, int y, AquariumTheme theme) {
    if (food_age_ >= 0 && food_age_ < .6f) return;
    food_x_ = float(std::clamp((x + 1) / 3, 30, 125));
    food_y_ = float(std::clamp((y + 1) / 3, 25, 115));
    food_age_ = 0;
    nearest_ = 0;
    for (unsigned i = 1; i < fish_count(theme); ++i)
      if (distance_squared(fish_[i]) < distance_squared(fish_[nearest_])) nearest_ = i;
  }

  void step(float seconds) {
    const float dt = std::clamp(seconds, 0.f, .12f);
    time_ += dt;
    if (food_age_ >= 0) {
      food_age_ += dt;
      food_y_ = std::min(124.f, food_y_ + 7 * dt);
      if (food_age_ >= 4 || (food_age_ > .35f && distance_squared(fish_[nearest_]) < 5 * 5)) food_age_ = -1;
    }
    for (unsigned i = 0; i < fish_.size(); ++i) {
      auto &fish = fish_[i];
      const float phase = time_ * (.38f + .07f * i) + 2.1f * i;
      const bool feeding = food_age_ >= 0 && i == nearest_;
      const float x = feeding ? food_x_ : 78 + (33 - 2 * i) * std::sin(phase);
      const float y = feeding ? food_y_ : 40 + 13 * i + 9 * std::cos(phase * 1.4f + i);
      fish.swim(x,y,feeding ? 35.f : 18.f,dt,.36f);
    }
    whale_.swim(75+9*std::sin(time_*.7f),88+4*std::cos(time_),9.f,dt,.60f);
  }

  // The picker uses the original flattened scene. In the tank each actor
  // keeps the same 3x texels, but its origin can move by one panel pixel.
  struct Sprite {
    int x{},y{},w{},h{},pose{};
    float turn{};
    const uint16_t *data{};
    bool same(const Sprite &b) const {
      return x==b.x && y==b.y && w==b.w && h==b.h && pose==b.pose && turn==b.turn;
    }
  };
  using Actors=std::array<Sprite,5>;
  void draw(uint16_t *pixels, AquariumTheme theme, PixelOffset floor = {},
            Actors *actors=nullptr,uint16_t *tiles=nullptr) const {
    Canvas screen{pixels};
    std::fill_n(pixels, side * side, uint16_t{});
    const auto bottom = theme == AquariumTheme::reef ? reef_floor : blue_floor;
    for (int y = 0; y < side; ++y) {
      const int edge = edges[y];
      if (edge) std::fill_n(pixels + y * side + side / 2 - edge, edge * 2, y < 110 + floor.y ? water : bottom);
    }
    draw_floor(screen, theme, floor);
    draw_bubbles(screen);
    const bool hunt = theme == AquariumTheme::hunt;
    const bool reef = theme == AquariumTheme::reef;
    constexpr std::array reef_colors{
      neon(100, 255, 208), neon(194, 242, 101), neon(70, 175, 252), neon(255, 142, 85)};
    constexpr std::array night_colors{
      neon(127, 183, 255), neon(252, 204, 101), neon(74, 236, 232), neon(210, 160, 255)};
    const auto layer=[&](unsigned index,const Fish &f,int flick) {
      if (!actors) return screen;
      const bool big=index==4;
      const int dx=big?33:12, dy=big?25:7, w=2*dx+1, h=big?40:15;
      std::fill_n(tiles,w*h,uint16_t{});
      const int pose=((int(theme)*2+(f.facing>0))*5+flick+2);
      (*actors)[index]={int(std::lround(f.x*3))-3*dx-1,int(std::lround(f.y*3))-3*dy-1,w,h,pose,f.turn,tiles};
      Canvas tile{tiles,int(f.x)-dx,int(f.y)-dy,w,h};
      tiles+=w*h;
      return tile;
    };
    static_assert(4*25*15+67*40<=side*side);
    for (unsigned i = 0; i < fish_count(theme); ++i) {
      const auto &fish = fish_[i];
      const int flick=int(2 * std::sin(time_ * 8 + i));
      draw_fish(layer(i,fish,flick), fish, i == 0 && !hunt ? 4 : 3,
                reef ? reef_colors[i] : night_colors[i], flick);
    }
    if (reef) {
      draw_crab(screen, 53 + int(7 * std::sin(time_)), 118);
      draw_crab(screen, 94 + int(7 * std::cos(time_)), 127);
    } else {
      draw_jelly(screen, (hunt ? 113 : 83) + int(12 * std::sin(time_ * .9f)), 51 + int(5 * std::cos(time_)), 1);
      draw_jelly(screen, (hunt ? 59 : 116) + int(5 * std::cos(time_)), (hunt ? 65 : 79) + int(5 * std::sin(time_ * .8f)), -1);
      if (hunt) aquarium_hunt::draw(screen, time_);
      if (theme == AquariumTheme::whale)
        draw_whale(layer(4,whale_,0),whale_);
    }
    if (food_age_ >= 0) {
      for (int i = -1; i <= 1; ++i) screen.dot(int(food_x_) + 2 * i, int(food_y_) + i * i, food_ink);
    }
  }

  // Draw only a narrow annulus after 3x expansion. Coordinates are panel
  // pixels, independent of the 156 px scene and of the DMA strip height.
  struct Rims {
    int top{}, bottom{panel_side}, left{}, right{panel_side};
    Actors actors{};
    // Non-null only while the fixed-scale preview owns the RGB workspace.
    uint16_t *canvas{};
    const uint16_t *tiles[3]{};
    void compose_rows(int y,int rows) const {
      constexpr int n=AquariumSelection::preview_side, top=(side-n)/2;
      const int first=std::max(top,(y+1)/3),end=std::min(top+n,(y+rows)/3+1);
      for (int row=first;row<end;++row) {
        auto *dst=canvas+row*side;
        std::memset(dst,0,side*sizeof(*dst));
        const int span=edges[row];
        for (int i=0;i<count;++i) {
          const int x=(circles[i].x+1)/3-n/2;
          const int lo=std::max(x,side/2-span),hi=std::min(x+n,side/2+span);
          if (lo<hi) std::copy_n(tiles[i]+((row-top)*n+lo-x),hi-lo,dst+lo);
        }
      }
    }
    bool empty() const { return left>=right || top>=bottom; }
    struct Circle { int x; uint16_t ink; bool operator==(const Circle &) const = default; };
    Circle circles[3]{};
    int count{}, r{};
    void add(int center,int width,uint16_t ink) {
      if (!ink) return;
      r=(width*3*radius+side/2)/side-1;
      circles[count++]={3*center-1,ink};
    }
    static constexpr uint16_t mix(uint16_t from,uint16_t to,int weight) {
      const auto lanes=[](unsigned c) {
        c=((c>>8)|(c<<8))&65535;
        return (c | (c<<16)) & 0x07e0f81fu;
      };
      const unsigned v=((lanes(from)*(32-weight)+lanes(to)*weight)>>5)&0x07e0f81fu;
      const uint16_t c=v|(v>>16);
      return uint16_t(c<<8|c>>8);
    }
    void paint(uint16_t *out,int top,int rows,int start=0,int width=panel_side,
               const uint16_t *scene=nullptr,const ScreenFilter *filter=nullptr) const {
      // The scene stays raw for food occlusion and the inner AA edge.
      const auto source=[&](int x,int y,uint16_t current) {
        return filter ? scene[(y+1)/3*side+(start+x+1)/3] : current;
      };
      for (const auto &a:actors) {
        if (!a.data || a.x>=start+width || a.x+3*a.w<=start) continue;
        const int lo=std::max(0,(start-a.x)/3), hi=std::min(a.w,(start+width-a.x+2)/3);
        for (int y=std::max(top,a.y);y<std::min(top+rows,a.y+3*a.h);++y) {
          const auto *src=a.data+((y-a.y)/3)*a.w;
          auto *line=out+(y-top)*width;
          for (int i=lo;i<hi;++i) {
            const auto ink=src[i];
            if (!ink) continue;
            const auto color=ScreenFilter::color(filter,ink);
            const int at=a.x+3*i-start;
            for (int x=std::max(0,at);x<std::min(width,at+3);++x)
            {
              const auto under=source(x,y,line[x]);
              if (under!=food_ink && under!=0) line[x]=color;
            }
          }
        }
      }
      if (!count) return;
      const int start_x=start;
      constexpr int cy=panel_side/2;
      for (int y=top;y<top+rows;++y) {
        const int dy=y-cy, yy=dy*dy;
        if (std::abs(dy)>r+9) continue;
        const int end=int(std::sqrt(float((r+9)*(r+9)-yy)));
        const int start=int(std::sqrt(float(std::max(0,(r-4)*(r-4)-yy))));
        auto *line=out+(y-top)*width;
        for (int i=0;i<count;++i) {
          const auto [cx,ink]=circles[i];
          if (cx+end<start_x || cx-end>=start_x+width) continue;
          const auto solid=ScreenFilter::color(filter,ink);
          for (int dx=start;dx<=end;++dx) {
            // Signed radial distance in 1/32 px across the two AA edges.
            const int depth=(r*r-yy-dx*dx)*16/r;
            const auto put=[&](int x) {
              x-=start_x;
              if (unsigned(x)>=unsigned(width)) return;
              if (depth>=112) return;
              if (depth<=-16) { line[x]=0; return; }
              if (depth<16) line[x]=mix(0,ink,16+depth);
              else if (depth<=80) { line[x]=solid; return; }
              else line[x]=mix(source(x,y,line[x]),ink,112-depth);
              if (filter) line[x]=filter->map(line[x]);
            };
            put(cx+dx);
            if (dx) put(cx-dx);
          }
        }
      }
    }
  };

  // Compare the unfiltered scene. Rims are painted later in panel coordinates,
  // so include both old and new halos even when the source rows are identical.
  struct Damage {
    // Preserve scan order and keep each panel window aligned to even pixels.
    static constexpr int height=60;
    struct Window {
      int16_t left=panel_side,top=panel_side,right=0,bottom=0;
      bool empty() const { return left>=right || top>=bottom; }
    };
    std::array<Window,(panel_side+height-1)/height> windows{};
    Rims old{};
    bool valid{};
    void update(Rims &rims, const uint16_t *scene, uint16_t *previous) {
      windows={};
      if (valid) {
        int l=panel_side,t=panel_side,r=0,b=0;
        const auto include=[&](int x,int y,int end_x,int end_y) {
          l=std::min(l,x); t=std::min(t,y);
          r=std::max(r,end_x); b=std::max(b,end_y);
          const int last=std::min(panel_side,end_y+1)&~1;
          for (int row=std::max(0,y)&~1;row<last;) {
            auto &w=windows[row/height];
            w.left=std::min<int>(w.left,std::max(0,x)&~1);
            w.right=std::max<int>(w.right,std::min(panel_side,end_x+1)&~1);
            w.top=std::min<int>(w.top,row);
            row=std::min(last,(row/height+1)*height);
            w.bottom=std::max<int>(w.bottom,row);
          }
        };
        for (int y=0;y<side;++y) {
          const auto *a=scene+y*side;
          auto *p=previous+y*side;
          if (!std::memcmp(a,p,side*sizeof(*a))) continue;
          int first=0,end=side;
          while (a[first]==p[first]) ++first;
          while (a[end-1]==p[end-1]) --end;
          include(3*first-1,3*y-1,3*end-1,3*y+2);
          std::copy(a+first,a+end,p+first);
        }
        for (unsigned i=0;i<rims.actors.size();++i) {
          const auto &a=rims.actors[i], &prior=old.actors[i];
          if (a.same(prior)) continue;
          for (auto *item:{&a,&prior}) if (item->w)
            include(item->x,item->y,item->x+3*item->w,item->y+3*item->h);
        }
        if (old.count!=rims.count || old.r!=rims.r ||
            !std::equal(old.circles,old.circles+old.count,rims.circles)) {
          // Bound both silhouettes, including the native outer erase band.
          for (const auto *frame:{&old,&rims}) {
            const int extent=frame->r+9;
            for (int i=0;i<frame->count;++i) {
              const int x=frame->circles[i].x;
              if (x+extent>=0 && x-extent<panel_side)
                include(x-extent,panel_side/2-extent,x+extent+1,panel_side/2+extent+1);
            }
          }
        }
        rims.left=std::max(0,l)&~1; rims.right=std::min(panel_side,r+1)&~1;
        rims.top=std::max(0,t)&~1; rims.bottom=std::min(panel_side,b+1)&~1;
      } else {
        std::copy_n(scene,side*side,previous);
        valid=true;
      }
      old=rims; // Only metadata is compared. The tile buffer is reused.
    }
  };

  struct Preview {
    uint16_t *tiles{};
    static constexpr int bytes=2*side*side*aquarium_theme_count;
    int64_t until[aquarium_theme_count]{};
  };

  // The caller lends a second tile from the menu's existing RGB workspace.
  Rims draw_selection(uint16_t *pixels, uint16_t *scratch, const AquariumSelection &selection,
                      int64_t now, int drag, Preview *preview=nullptr,bool stream=false) const {
    Rims rims;
    const auto current = selection.shown();
    const auto floor = desktop_shift(2, now);
    const auto view = selection.view(now, drag);
    if (view.side == side && !view.shift) { draw(pixels, current, floor, &rims.actors, scratch); return rims; }
    // Use a short-lived snapshot only during fixed-scale movement.
    const bool cached=preview && view.side==AquariumSelection::preview_side;
    const auto card=[&](AquariumTheme theme) {
      const int index=int(theme);
      if (cached) {
        auto *tile=preview->tiles+index*side*side;
        if (now>=preview->until[index]) {
          draw(tile,theme,floor);
          // Nearest-neighbour downsampling always reads at or ahead of
          // the write cursor, so the compact preview can share its source.
          constexpr int n=AquariumSelection::preview_side;
          for (int y=0;y<n;++y) for (int x=0;x<n;++x)
            tile[y*n+x]=tile[(y*side/n)*side+x*side/n];
          preview->until[index]=now+100000;
        }
        return tile;
      }
      draw(scratch,theme,floor);
      return scratch;
    };
    const Canvas screen{pixels};
    if (cached && stream) {
      rims.canvas=pixels;
      constexpr int margin=(side-AquariumSelection::preview_side)/2;
      std::memset(pixels,0,margin*side*sizeof(*pixels));
      std::memset(pixels+(side-margin)*side,0,margin*side*sizeof(*pixels));
      rims.top=70;
      rims.bottom=424;
    } else std::fill_n(pixels, side * side, uint16_t{});
    const auto place=[&](AquariumTheme theme,int center) {
      const auto *tile=card(theme);
      if (rims.canvas) rims.tiles[rims.count]=tile;
      else place_card(screen,tile,center,view.side,cached);
    };
    if (selection.open()) {
      const int pitch = AquariumSelection::card_pitch + (view.side - AquariumSelection::preview_side) / 2;
      for (int delta : {-1, 1}) {
        const int theme = int(current) + delta;
        if (theme < 0 || theme >= aquarium_theme_count) continue;
        const int center = side / 2 + delta * pitch + view.shift;
        if (center + view.side / 2 <= 0 || center - view.side / 2 >= side) continue;
        place(AquariumTheme(theme),center);
        rims.add(center,view.side,view.hints ? focus_rgb565(27, 76, 88) : 0);
      }
    }
    place(current,side/2+view.shift);
    rims.add(side/2+view.shift,view.side,view.hints ? focus_rgb565(67, 139, 154) : 0);
    if (view.hints) draw_picker(screen, current);
    return rims;
  }

 private:
  struct Point { int x, y; };
  static constexpr uint16_t water = focus_rgb565(1, 5, 8), reef_floor = focus_rgb565(6, 15, 17),
                            blue_floor = focus_rgb565(6, 13, 22);
  static constexpr auto edges = [] {
    std::array<uint8_t, side> table{};
    for (int y = 0, x = 0; y <= side / 2; ++y) {
      const int dy = side / 2 - y;
      while ((x + 1) * (x + 1) + dy * dy <= radius * radius) ++x;
      table[y] = x;
      if (y) table[side - y] = x;
    }
    return table;
  }();
  struct Canvas {
    uint16_t *pixels;
    int left{},top{},width{side},height{side};
    void dot(int x, int y, uint16_t ink, bool halo = false) const {
      if (y < 0 || y >= side || x < side / 2 - edges[y] || x >= side / 2 + edges[y]) return;
      if (unsigned(x-left)>=unsigned(width) || unsigned(y-top)>=unsigned(height)) return;
      auto &cell = pixels[(y-top)*width+x-left];
      if (!halo || !cell || cell == water || cell == reef_floor || cell == blue_floor) cell = ink;
    }
    void light(int x, int y, Neon ink) const {
      dot(x - 1, y, ink.halo, true);
      dot(x + 1, y, ink.halo, true);
      dot(x, y - 1, ink.halo, true);
      dot(x, y + 1, ink.halo, true);
      dot(x, y, ink.core);
    }
    void trace(int x, int y, std::initializer_list<Point> points, Neon ink, int facing = 1, int scale = 1) const {
      auto p = points.begin();
      int a = x + facing * p->x * scale, b = y + p->y * scale;
      light(a, b, ink);
      for (++p; p != points.end(); ++p) {
        const int end_x = x + facing * p->x * scale, end_y = y + p->y * scale;
        const int dx = std::abs(end_x - a), dy = -std::abs(end_y - b);
        const int sx = a < end_x ? 1 : -1, sy = b < end_y ? 1 : -1;
        int error = dx + dy;
        while (a != end_x || b != end_y) {
          const int twice = 2 * error;
          if (twice >= dy) { error += dy; a += sx; }
          if (twice <= dx) { error += dx; b += sy; }
          light(a, b, ink);
        }
      }
    }
  };

  static void place_card(const Canvas &screen, const uint16_t *source, int center, int width,bool cached) {
    const int left = center - width / 2, top = (side - width) / 2;
    const int begin = std::max(0, left), end = std::min(side, left + width);
    std::array<uint8_t, side> columns;
    if (!cached) for (int x = begin; x < end; ++x) columns[x] = (x - left) * side / width;
    for (int row = 0; row < width; ++row) {
      const int span=edges[top+row];
      const int lo=std::max(begin,side/2-span), hi=std::min(end,side/2+span);
      if (lo>=hi) continue;
      auto *dst=screen.pixels+(top+row)*side;
      if (cached) std::copy_n(source+(row*width+lo-left),hi-lo,dst+lo);
      else {
        const auto *line=source+row*side/width*side;
        for (int x=lo;x<hi;++x) dst[x]=line[columns[x]];
      }
    }
  }

  static unsigned fish_count(AquariumTheme theme) {
    return theme == AquariumTheme::reef ? 4 : theme == AquariumTheme::hunt ? 1 : 3;
  }

  float distance_squared(const Fish &fish) const {
    const float dx = fish.x - food_x_, dy = fish.y - food_y_;
    return dx * dx + dy * dy;
  }

  void draw_floor(const Canvas &screen, AquariumTheme theme, PixelOffset floor) const {
    constexpr auto mint = focus_rgb565(53, 143, 132), dusk = focus_rgb565(56, 102, 130);
    const auto plant = theme == AquariumTheme::reef ? mint : dusk;
    for (int i = 0; i < 12; ++i) {
      const int x = 24 + i * 9, base = 122 + floor.y - std::abs(x - 78) / 14;
      const int height = 16 + (i * 17) % 21;
      const int sway = int(4 * std::sin(time_ + i));
      for (int dy = 0; dy < height; ++dy) {
        const int stem = x + floor.x + sway * dy / height;
        if ((dy + i) % 4 != 1) screen.dot(stem, base - dy, plant);
        if (dy % 7 == 3) {
          const int direction = i % 2 ? 1 : -1;
          screen.dot(stem + direction, base - dy, plant);
          screen.dot(stem + 2 * direction, base - dy - 1, plant);
          screen.dot(stem + 3 * direction, base - dy - 2, plant);
        }
      }
    }
    for (int i = 0; i < 27; ++i)
      screen.dot(26 + floor.x + i * 43 % 101, 123 + floor.y + i * 7 % 11,
                 focus_rgb565(27, 57, 66));
  }

  void draw_bubbles(const Canvas &screen) const {
    constexpr auto ink = neon(67, 237, 221);
    for (int i = 0; i < 15; ++i) {
      const int x = 29 + i * 47 % 98 + int(2 * std::sin(time_ + i));
      const int rise = int(std::fmod(time_ * (10 + i % 4), 103.f)) + 37 * i;
      const int y = 123 - rise % 103;
      if (i % 3) screen.dot(x, y, ink.core);
      else screen.trace(x, y, {{0, -2}, {2, 0}, {0, 2}, {-2, 0}, {0, -2}}, ink);
    }
  }

  static void draw_fish(const Canvas &s,const Fish &fish,int width,Neon color,int flick) {
    const int x=int(fish.x), y=int(fish.y), face=fish.facing;
    constexpr auto eye=focus_rgb565(216,255,238);
    if (fish.turn>=.65f) {
      s.trace(x,y,{{-3,0},{-2,-3},{0,-4},{2,-3},{3,0},{2,3},{0,4},{-2,3},{-3,0}},color);
      for (int sign:{-1,1}) {
        s.trace(x,y,{{3,0},{5,2+flick},{2,2}},color,sign);
        s.dot(x+sign*2,y-1,eye);
      }
      s.dot(x,y+1,color.core);
      return;
    }
    const int w=width-int(std::lround(fish.turn*(width-1)));
    const int tail=w+7-int(std::lround(fish.turn*6));
    s.trace(x,y,{{-w-2,0},{-w,-3},{1,-4},{w+1,-2},{w+2,0},{w,3},{0,4},{-w,3},{-w-2,0}},color,face);
    s.trace(x,y,{{-w-2,0},{-tail,-4+flick},{-tail,4+flick},{-w-2,0}},color,face);
    s.trace(x,y,{{-3,-3},{-1,-6},{1,-4}},color,face);
    s.dot(x+face*(w-1),y-1,eye);
  }

  static void draw_crab(const Canvas &s, int x, int y) {
    constexpr auto red = neon(247, 99, 62);
    s.trace(x, y, {{-7, 0}, {-5, -3}, {5, -3}, {7, 0}, {4, 2}, {-4, 2}, {-7, 0}}, red);
    for (int face : {-1,1}) {
      s.trace(x, y, {{6, -1}, {9, -3}, {10, -6}, {12, -4}, {10, -3}, {8, -6}}, red, face);
      s.trace(x, y, {{3, 2}, {6, 5}, {8, 5}}, red, face);
      s.trace(x, y, {{0, 2}, {3, 4}}, red, face);
      s.light(x + face * 3, y - 4, neon(250, 207, 132));
    }
  }

  void draw_jelly(const Canvas &s, int x, int y, int direction) const {
    const auto color = direction > 0 ? neon(216,139,253) : neon(82,201,255);
    s.trace(x, y, {{-9, 1}, {-7, -3}, {-3, -6}, {3, -6}, {7, -4}, {9, 0}, {8, 2}, {4, 1}, {1, 3}, {-3, 1}, {-6, 2}, {-9, 1}}, color);
    s.trace(x, y, {{-6, 0}, {-2, -2}, {3, -2}, {6, -1}}, color);
    for (int i=0;i<4;++i) {
      const int at = -6 + i * 4, wave = int(3 * std::sin(time_ * 2.3f + i));
      s.trace(x, y, {{at, 2}, {at+wave, 6}, {at+wave-1, 9}, {at+wave+1, 13+i%2*3}}, color);
    }
  }

  static void draw_whale(const Canvas &s,const Fish &whale) {
    const int x=int(whale.x), y=int(whale.y), face=whale.facing;
    const int inset=int(std::lround(whale.turn*7));
    constexpr auto blue = neon(74, 190, 255), belly = neon(135, 225, 246), faint = neon(45, 125, 204);
    constexpr auto body = focus_rgb565(8, 26, 44);
    for (int row = -10; row <= 11; ++row) {
      const int half = int(19 * std::sqrt(1.f - float(row * row) / (12 * 12)));
      const int span=half*(19-inset)/19;
      for (int column=-span+1;column<=span+1;++column) s.dot(x+face*column,y+row,body);
    }
    if (whale.turn>=.72f) {
      for (int sign:{-1,1}) {
        s.trace(x,y,{{0,-12},{6,-11},{11,-7},{14,0},{12,7},{6,12},{0,13}},blue,sign);
        s.trace(x,y,{{12,4},{18,9},{14,9},{10,7}},faint,sign);
        s.trace(x,y,{{0,6},{5,5},{8,3}},belly,sign);
        s.light(x+sign*8,y-2,belly);
        s.trace(x,y,{{0,-12},{0,-18},{sign*3,-22},{sign*6,-23}},belly);
      }
      return;
    }
    // Project the complete outline, including the spout and eye, around
    // the same pivot as the filled body. No extra framebuffer is needed.
    const auto project=[&](int dx) { return face*dx*(19-inset)/19; };
    const auto line=[&](std::initializer_list<Point> points,Neon ink) {
      for (auto b=points.begin()+1;b!=points.end();++b) {
        const auto &a=*(b-1);
        s.trace(x,y,{{project(a.x),a.y},{project(b->x),b->y}},ink);
      }
    };
    line({{-20, -1}, {-17, -6}, {-11, -10}, {-2, -12}, {9, -12}, {17, -8}, {22, -2}, {22, 4},
                 {18,10},{11,13},{0,13},{-9,10},{-16,6},{-20,-1}},blue);
    line({{-19, 0}, {-26, -2}, {-31, -6}, {-32, -11}, {-28, -10}, {-24, -7}, {-24, -12}, {-20, -12},
                 {-20,-8},{-22,-5},{-18,-3}},blue);
    line({{-12, 6}, {-6, 9}, {3, 10}, {12, 10}, {18, 7}, {21, 4}}, belly);
    line({{-4, 4}, {-7, 10}, {-12, 11}, {-10, 7}, {-8, 5}}, faint);
    line({{15, 2}, {18, 3}, {21, 2}}, belly);
    s.light(x+project(13),y-3,belly);
    line({{8, -12}, {9, -17}, {9, -20}, {7, -23}, {4, -24}}, belly);
    line({{9, -17}, {12, -22}, {15, -23}}, belly);
    s.dot(x+project(5),y-19,blue.core);
    s.dot(x+project(16),y-19,blue.core);
  }

  static void draw_picker(const Canvas &s, AquariumTheme theme) {
    constexpr auto bright = neon(209, 247, 249), dim = neon(83, 125, 132);
    const int selected = int(theme);
    for (int i=0;i<aquarium_theme_count;++i) {
      const auto color = i == selected ? bright : dim;
      s.trace(66+i*8, 138, {{0, -1}, {1, 0}, {0, 1}, {-1, 0}, {0, -1}}, color);
    }
  }

  Fish whale_{75,92,1};
  std::array<Fish, 4> fish_{{{57,39,1},{100,57,-1},{61,73,1},{105,84,-1}}};
  float time_{}, food_x_{}, food_y_{}, food_age_ = -1;
  unsigned nearest_{};
};
} // namespace vp8_daily
