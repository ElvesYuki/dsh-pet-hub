#pragma once
#include "aquarium_touch.h"
#include "focus_menu_ui.h"

namespace vp8_daily {
struct SpinnerPicker {
  static constexpr int count=3, side=200, rows=16;
  static constexpr int bytes=count*side*side*2;
  using Selection=ThemeSelection<unsigned,count>;
  using Event=AquariumTouch::Event;
  Selection selection{};
  AquariumTouch touch{};
  bool visible{}, dirty{}, flat{};
  const ScreenFilter *filter{};
  int built{}, last_drag{};
  int64_t rendered{};

  using Swipe=AquariumTouch::Swipe;
  Swipe swipe{};
  unsigned swipes{}, returns{}, ends{};
  Event observe(int64_t now,bool valid,bool pressed,int x,int y,bool boot) {
    if (visible && !selection.open()) return Event::none;
    auto event=visible ? swipe.observe(now,valid,pressed,x,y)
                       : touch.observe(now,valid,pressed,x,y,false);
    if (visible && ready() && boot && valid && !pressed && !swipe.down && !swipe.lost)
      event=Event::confirm;
    if (event==Event::open_picker) {
      visible=true;
      flat=false;
      swipe.begin(now,x,y,true);
      selection.begin(now);
    } else if (event==Event::previous || event==Event::next || event==Event::settle) {
      const auto before=selection.shown();
      selection.settle(event==Event::next ? 1 : event==Event::previous ? -1 : 0,swipe.offset(),now);
      if (event==Event::settle) ++returns;
      else if (selection.shown()==before) ++ends;
      else ++swipes;
    } else if (event==Event::confirm) {
      if (!ready()) return Event::none;
      selection.confirm(now);
    }
    if (visible && event!=Event::none) dirty=true;
    return event;
  }
  void cancel(int64_t now) {
    selection.cancel(now);
    touch={};
    swipe={};
    dirty=true;
  }
  bool finished(int64_t now) const { return visible && !selection.open() && !selection.moving(now); }
  bool ready() const { return built==count*side; }
  static constexpr uint16_t mix(uint16_t from,uint16_t to,int weight) {
    const auto lanes=[](unsigned c) {
      c=((c>>8)|(c<<8))&65535;
      return (c | (c<<16)) & 0x07e0f81fu;
    };
    const unsigned v=((lanes(from)*(32-weight)+lanes(to)*weight)>>5)&0x07e0f81fu;
    const uint16_t c=v|(v>>16);
    return uint16_t(c<<8|c>>8);
  }
  // Both DMA buffers have drained. Resample 16 rows of the original
  // 320px rotor crop to 10 final-size rows, once per picker thumbnail.
  void prepare(uint16_t *tiles,uint16_t *scratch) {
    if (ready()) return;
    Spinner pose{};
    pose.theme=built/side;
    FocusCanvas(scratch,400,40+(built%side)*8/5,rows).rotor(pose);
    for (int j=0;j<10;++j) for (int x=0;x<side;++x) {
      const int u=x*16+3, v=j*16+3;
      const auto *p=scratch+400*(v/10)+40+u/10;
      const int fx=(u%10*32+5)/10, fy=(v%10*32+5)/10;
      tiles[(built+j)*side+x]=mix(mix(p[0],p[1],fx),mix(p[400],p[401],fx),fy);
    }
    if (filter) filter->apply(tiles+built*side,10*side);
    built+=10;
  }
  bool due(int64_t now,int64_t interval=20000) const {
    // Render the last snapped frame even when the last in-motion frame
    // landed just before the end of the transition.
    return ready() && (dirty || (now-rendered>=interval &&
        (selection.moving(rendered) || last_drag!=swipe.drag())));
  }
  static void ring(uint16_t *pixels,int cx,unsigned theme,bool selected,const ScreenFilter *filter,int first,int end,int stride) {
    constexpr uint16_t colors[]={focus_rgb565(239,198,181),focus_rgb565(138,184,235),focus_rgb565(112,224,211)};
    constexpr int r=120;
    const auto ink=selected ? colors[theme] : mix(0,colors[theme],13);
    uint16_t coverage[33];
    for (int a=0;a<=32;++a) coverage[a]=ScreenFilter::color(filter,mix(0,ink,a));
    for (int y=std::max(-r-1,first-200);y<std::min(r+2,end-200);++y) {
      const int d=r*r-y*y;
      const int hi=int(std::sqrt(float(d+3*r)));
      const int lo=int(std::sqrt(float(std::max(0,d-3*r))));
      auto *row=pixels+(200+y-first)*stride;
      for (int x=lo;x<=hi;++x) {
        const int a=std::clamp((3*r-std::abs(x*x-d))*32/(2*r),0,32);
        const auto color=coverage[a];
        if (unsigned(cx+x)<400) row[cx+x]=color;
        if (unsigned(cx-x)<400) row[cx-x]=color;
      }
    }
  }
  bool draw(uint16_t *pixels,const uint16_t *tiles,int64_t now,bool stream=false) {
    rendered=now;
    dirty=false;
    last_drag=swipe.drag();
    const auto view=selection.view(now,last_drag);
    const bool settled=selection.open() && view.side==Selection::preview_side;
    const bool partial=flat && settled;
    flat=settled;
    if (!partial || !stream) compose(pixels,tiles,0,400,400);
    return partial;
  }
  // The drag sample is frozen by draw() before the TE wait. Include the
  // one-pixel panel border even when a prompt expands the update to full size.
  void band(uint16_t *out,const uint16_t *tiles,int y,int rows) const {
    compose(out,tiles,y-1,y-1+rows,402);
  }
  void compose(uint16_t *pixels,const uint16_t *tiles,int begin,int limit,int stride) const {
    const auto view=selection.view(rendered,last_drag);
    const bool settled=flat;
    const int width=side+(view.side-Selection::preview_side)*120/(Selection::full_side-Selection::preview_side);
    const int pitch=260+width-side;
    const int shift=view.shift*260/Selection::card_pitch;
    std::memset(pixels,0,(limit-begin)*stride*sizeof(*pixels));
    pixels+=(stride-400)/2;
    uint8_t index[320];
    if (!settled) for (int x=0;x<width;++x) index[x]=x*side/width;
    for (int delta : {-1,1,0}) {
      const int theme=int(selection.shown())+delta;
      if (theme<0 || theme>=count || (delta && !selection.open())) continue;
      const int cx=200+shift+delta*pitch;
      const int left=cx-width/2, top=(400-width)/2;
      const int first=std::max(0,-left), end=std::min(width,400-left);
      if (first>=end && !settled) continue;
      const auto *src=tiles+theme*side*side;
      if (first<end) for (int y=std::max(0,begin-top);y<std::min(width,limit-top);++y) {
        auto *out=pixels+(top+y-begin)*stride+(left+first);
        if (settled) std::copy_n(src+y*side+first,end-first,out);
        else for (int x=first;x<end;++x) out[x-first]=src[index[y]*side+index[x]];
      }
      if (settled && cx>=-121 && cx<521) ring(pixels,cx,theme,delta==0,filter,begin,limit,stride);
    }
    if (settled) for (int i=0;i<count;++i) {
      const bool active=unsigned(i)==selection.shown();
      const int radius=active ? 5 : 3;
      for (int y=std::max(-radius,begin-356);y<std::min(radius+1,limit-356);++y) for (int x=-radius;x<=radius;++x)
        pixels[(356+y-begin)*stride+200+(i-1)*21+x]=ScreenFilter::color(filter,mix(0,active ? focus_rgb565(210,246,250) : focus_rgb565(81,122,132),
            std::clamp(16+(radius*radius-x*x-y*y)*16/radius,0,32)));
    }
  }
};
}
