#define PET_AQUARIUM 1
#define PET_AUDIO_CUES 1
#define PET_RESOURCES 1
#define PET_FEEDING 1
#include "desktop_arc.h"
#include "music_level.h"
#include "spinner_scan.h"
#include "spinner_picker.h"
#include "frame_region.h"
#include <cassert>
#include <vector>

using namespace vp8_daily;
int main() {
  static_assert(toy_surface(FocusPage::spinner) && toy_surface(FocusPage::aquarium));
  static_assert(!toy_surface(FocusPage::toys));
  MenuBootKey boot;
  FocusTouch idle_menu;
  PageScan page;
  assert(page.wait(100000,0,0)<0 && !page.due(33332,0));
  page.sent(100200,100000,16940,true);
  assert(page.next==116940 && page.locked==1);
  assert(!page.due(106939,100000) && page.due(106940,100000));
  assert(page.wait(114000,100000,16940)==2940);
  assert(page.wait(117940,116940,16940)==0);
  assert(page.wait(120940,116940,16940)==12940);
  page.sent(200000,100000,16940,false);
  assert(!page.next && page.missed==1 && page.due(233333,200000));
  PageIntervals periods;
  periods.costs(100,250,450,550,1000);
  assert(periods.frames==1 && periods.input==150 && periods.draw==200 && periods.hold==100 && periods.tx==450);
  periods.observe(100); periods.observe(17100); periods.pause();
  periods.observe(400000); periods.observe(416800);
  assert(periods.count==2 && periods.elapsed==33800 && periods.peak==17000);
  SpinnerScan scan;
  assert(scan.delay(20000,0,0)<0);
  assert(scan.delay(20000,21000,16800)<0);
  assert(scan.delay(20000,19000,8000)<0);
  assert(scan.delay(60000,19000,16800)<0);
  for (int us : {14000,16667,16800,19000}) {
    for (int phase=0;phase<us;phase+=31) {
      const int wait=scan.delay(100000+phase,100000,us);
      assert(wait>=0 && wait<=SpinnerScan::wait_limit);
      const int send=(phase+wait)%us;
      assert(send>=us/3 && send<=us*3/5);
      // For a linear transfer the lead at both ends bounds every row.
      assert(send>us*76/466);
      assert(send+15000<us+(us-1000)*390/466);
    }
  }
  scan.submitted(105600,100000,16800,8000,true);
  assert(scan.target==139200 && scan.locked==1);
  assert(scan.lead(120000)==0 && scan.lead(140000)==0);
  Spinner slow;
  slow.speed=-2.f;
  slow.angle=.1f;
  const float projected=slow.display_angle(scan.lead(127200));
  slow.angle+=Spinner::coast_arc(slow.speed,.004f);
  slow.speed+=.004f*(.57f+.13f*2.f);
  assert(std::abs(projected-slow.display_angle(scan.lead(131200)))<1e-6f);
  slow.down=true;
  assert(slow.display_angle(12000)==slow.angle);
  slow.down=false;
  slow.last=130000;
  slow.demo_until=131000;
  slow.speed=.0000035f;
  assert(std::abs(slow.display_angle(12000)-slow.angle)<1e-6f);
  for (int left : {1000,70000,500000,1985000,2020000,4000000}) {
    const float arc=Spinner::demo_arc(left,64000,14.f);
    assert(arc>=0 && arc<=.897f);
    const float split=Spinner::demo_arc(left,17000,14.f)+Spinner::demo_arc(left-17000,47000,14.f);
    assert(std::abs(arc-split)<.00001f);
  }
  SpinnerScan cold;
  for (int i=0;i<3;++i) {
    cold.submitted(105600,100000,16800,900,true);
    cold.cadence(true,900,16200,105600);
    assert(cold.probe(true)==(i<2) && !cold.fast);
  }
  assert(cold.retries==1 && cold.rejected==3 && !cold.budget().blocked);
  for (int attempt=1;attempt<=2;++attempt) {
    cold.frames=cold.budget().retry_at-1;
    assert(!cold.probe(true));
    ++cold.frames;
    assert(cold.probe(true) && !cold.probe(false));
    for (int j=0;j<3;++j) cold.cadence(true,900,16200,105600);
  }
  assert(cold.budget().blocked && !cold.probe(true));
  SpinnerScan severe;
  severe.submitted(105600,100000,16800,900,true);
  severe.cadence(true,900,19000,105600);
  assert(severe.budget().blocked && !severe.retries);
  severe.select(false,true);
  assert(severe.probe(true) && !severe.fast);
  for (int i=0;i<4;++i) {
    severe.submitted(105600,100000,16800,900,true);
    severe.cadence(true,900,12000,105600);
  }
  assert(severe.fast);
  severe.select(true,true);
  assert(!severe.fast && !severe.consecutive && severe.probe(true));
  severe.submitted(105600,100000,16800,900,true);
  severe.cadence(true,900,19000,105600);
  assert(!severe.probe(true));
  severe.select(false,true);
  assert(severe.probe(true));
  severe.select(false,false);
  assert(!severe.probe(true));
  SpinnerScan adaptive;
  for (int i=0;i<4;++i) {
    const int edge=100000+i*33600;
    adaptive.submitted(edge+5600,edge,16800,900,true);
    adaptive.cadence(true,900,13200,edge+5600);
    assert(adaptive.fast==(i==3));
    assert(adaptive.target==edge+5600+(i==3?16800:33600));
  }
  adaptive.submitted(223200,217600,16800,900,true);
  adaptive.cadence(true,900,16200,223200);
  assert(!adaptive.fast && !adaptive.probe(true) && adaptive.target==256800);
  assert(adaptive.retries==1 && adaptive.paint_us>=12000);
  adaptive.frames=adaptive.budget().retry_at;
  assert(adaptive.probe(true));
  for (int i=0;i<4;++i) {
    adaptive.submitted(105600,100000,16800,900,true);
    adaptive.cadence(true,900,13000,105600);
    assert(adaptive.fast==(i==3));
  }
  adaptive.submitted(124000,116800,16800,900,false);
  adaptive.cadence(true,900,13000,124000);
  assert(!adaptive.fast && !adaptive.probe(true) && adaptive.consecutive==0);
  for (int interval:{16900,17000,34000,16900}) adaptive.interval(interval);
  assert(adaptive.longest==2 && adaptive.short_intervals==3);
  assert(!scan.due(120000,100000) && scan.due(130000,100000));
  assert(scan.delay(138000,133600,16800)==1200);
  scan.submitted(139200,0,0,8000,false);
  assert(!scan.target && scan.missed==1 && scan.due(170000,139200));
  // CPU drawing overlaps the transfer span. A single spike must not
  // disable streaming; repeated overruns revert for this visit.
  assert(scan.mean(scan.cpu_us)==0);
  scan.record(5000,1200,6000,24000,true);
  scan.record(5000,1000,8000,15000,true);
  assert(scan.streaming() && scan.mean(scan.hold_us)==1100 && scan.overruns==0);
  for (int i=0;i<3;++i) scan.record(14000,500,1000,26000,true);
  scan.record(18000,2000,9000,14000,false);
  assert(!scan.streaming() && scan.frames==6 && scan.streamed==5);
  SpinnerWake wake, stripe;
  stripe.observe(500,499,550);
  stripe.observe(500,551,550);
  assert(!stripe.count && !stripe.mean());
  stripe.observe(500,530,550);
  stripe.observe(0xfffffff0u,0xfffffffcu,6);
  wake.merge(stripe);
  assert(wake.count==2 && wake.mean()==15 && wake.peak==20);
  SpinnerTiming timing;
  timing.motion(17000,16900,true,true);
  timing.motion(50000,16900,false,true);
  assert(timing.drag.count==1 && !timing.drag.late && timing.drag.elapsed==17000);
  assert(timing.trail.count==2 && timing.trail.late==1 && timing.trail.elapsed==67000);
  timing.observe(1000,5000,16000,18000,35000,16932,true);
  timing.observe(35000,42000,60000,69000,86000,16932,false);
  timing.observe(86000,88000,98000,101000,120000,16932,true);
  assert(timing.slow.count==2 && timing.slow.elapsed==68000 && !timing.slow.late);
  assert(timing.fast.count==1 && timing.fast.elapsed==51000 && timing.fast.late==1);
  assert(timing.peak==51000 && timing.input==7000 && timing.prepare==18000 &&
         timing.hold==9000 && timing.transfer==17000);
  for (int us : {14000,16932,19000}) {
    SpinnerScan pacing;
    int64_t clock=10*us+us/3;
    pacing.submitted(clock,10*us,us,21000,true);
    assert(pacing.prepare_at()>clock+us);
    for (int i=0;i<1000;++i) {
      const auto deadline=pacing.target;
      clock+=us-2200+i%1800;
      while (!pacing.due(clock,0)) clock+=1000+i%1100;
      assert(clock>deadline-us && pacing.lead(clock)==deadline-clock);
      const int prep=us-5100+(i*311)%2400;
      clock+=prep;
      const int wait=pacing.delay(clock,clock-clock%us,us);
      assert(wait>=0 && wait<=SpinnerScan::wait_limit);
      clock+=wait;
      assert(clock>=deadline && clock%us>=us/3 && clock%us<=us*3/5);
      pacing.submitted(clock,clock-clock%us,us,prep,true);
      assert(pacing.target==deadline+2*us);
    }
  }
  const auto verify_extent=[](const auto &table,int radius) {
    for (int y=0;y<int(table.size());++y) {
      const auto span=[&](int r){ return int(std::sqrt(float(std::max(0,r*r-y*y)))); };
      assert(table[y].lo==span(radius-24) && table[y].hi==span(radius+24));
    }
  };
  verify_extent(rotor_detail::blade_edges,1008);
  verify_extent(rotor_detail::gap_edges,640);
  bool boot_confirmed=false;
  for (int i=0; i<16; ++i) {
    const bool confirm = boot.observe(i>=5 && i<10, i*10000);
    if (!toy_surface(FocusPage::spinner) && idle_menu.held()) boot = {};
    if (confirm) boot_confirmed=true;
  }
  assert(boot_confirmed);
  static_assert(menu_parent(FocusPage::spinner)==FocusPage::toys);
  static_assert(menu_parent(FocusPage::aquarium)==FocusPage::toys);
  static_assert(menu_parent(FocusPage::toys)==FocusPage::launcher);
  static_assert(!fold_player(false,false,true,3000000));
  static_assert(!fold_player(true,true,false,3000000));
  static_assert(!fold_player(true,false,false,2499999));
  static_assert(fold_player(true,false,false,2500000));
  static_assert(fold_player(true,false,true,0));
  for (const auto &icon : launcher_icons(true,true,FocusPage::toys)) {
    if (icon.control == FocusControl::none) break;
    FocusTouch touch;
    touch.observe(FocusPage::toys,true,false,0,0,true,true);
    touch.observe(FocusPage::toys,true,true,icon.x+33,icon.y+33,true,true);
    assert(touch.observe(FocusPage::toys,true,false,0,0,true,true)==icon.control);
  }
  const int16_t pcm[]{-32768,-32768,32767,32767}, silence[]{0,0};
  unsigned level = round_audio::music_energy(pcm,0);
  assert(level>95 && level<=100);
  for (int i=0; i<20; ++i) level = round_audio::music_energy(silence,level);
  assert(!level);
  // +screen X is -sensor Y. Each leg accelerates then brakes. Reversing
  // order must preserve the faster direction, regardless of the first pulse.
  const auto swipe=[](int sign,bool fast_first,bool single,bool equal) {
    Spinner test;
    int64_t t=10000;
    const auto sample=[&](int a) {
      t+=20000;
      test.step(t,true,false,0,0,{t,0,-a,1000,0});
    };
    sample(0);
    const auto leg=[&](int direction,bool fast) {
      const int n=fast?4:8, force=direction*(fast?600:150);
      for (int i=0;i<n;++i) sample(force);
      for (int i=0;i<n;++i) sample(-force);
    };
    leg(sign,fast_first);
    assert(!test.speed);
    if (!single) leg(-sign,equal || !fast_first);
    assert(!test.speed);
    for (int i=0;i<12;++i) sample(0);
    return test.speed;
  };
  for (int sign : {-1,1}) {
    assert(swipe(sign,true,false,false)*sign>0);
    assert(swipe(sign,false,false,false)*sign<0);
    assert(!swipe(sign,true,false,true));
    assert(!swipe(sign,true,true,false));
  }
  // Saturated strokes never reach the old quiet-window integrator.
  // Alternate extrema without resting, including a shorter return.
  const auto continuous=[](int sign,int back,int peaks,int strength=4000) {
    Spinner test;
    int64_t t=10000;
    const auto sample=[&](int a) {
      test.step(t,true,false,0,0,{t,0,-a,940,0});
      t+=20000;
    };
    sample(0);
    for(int i=0;i<peaks;++i) {
      const int direction=i%2 ? -sign : sign;
      sample(direction*strength);
      sample(direction*strength);
      for(int j=2;j<(i%2 ? back : 6);++j) sample(direction*200);
      if(i<2) assert(!test.speed);
    }
    return test.speed;
  };
  for (int sign : {-1,1}) {
    assert(!continuous(sign,12,2));
    assert(!continuous(sign,6,7));
    assert(continuous(sign,12,5)*sign>0);
    assert(continuous(sign,3,7)*sign<0);
    assert(continuous(sign,12,5,800)*sign>0);
  }
  Spinner flick;
  flick.step(10000,true,false,0,0,{10000,0,0,1000,0});
  flick.step(50000,true,false,0,0,{50000,0,-900,1000,0});
  flick.step(60000,true,false,0,0,{50000,0,-900,1000,0});
  flick.step(90000,true,false,0,0,{90000,0,900,1000,0});
  assert(!flick.speed);
  flick.step(400000,true,true,233,233,{});
  flick.step(450000,true,true,233,233,{450000,1200,0,1000,-180000});
  assert(!flick.speed && flick.brake);
  flick.step(470000,true,false,0,0,{});
  flick.step(530000,true,true,233,233,{});
  flick.step(580000,true,false,0,0,{});
  assert(flick.demo_until && flick.speed>0);
  flick.step(8580000,true,false,0,0,{});
  assert(!flick.demo_until && !flick.speed);
  flick.step(8620000,true,false,0,0,{8400000,900,0,1000,200000});
  assert(!flick.speed);

  Spinner charge;
  charge.step(10000,true,false,0,0,{});
  for (int i=0;i<3;++i) {
    const int t=20000+i*80000;
    const float prior=charge.speed;
    charge.step(t,true,true,333,233,{});
    charge.step(t+20000+i*4000,true,true,329,263,{});
    charge.step(t+40000,true,false,0,0,{});
    assert(charge.speed>prior && charge.speed<=charge.ceiling());
  }
  charge.speed=Spinner::limit;
  charge.delivered(66667);
  assert(charge.speed<=Spinner::turn*2 && !charge.trail());
  for (int i=0;i<100;++i) charge.delivered(33333);
  charge.impulse(18);
  charge.impulse(18);
  assert(charge.trail() && charge.speed>25);
  int ticks=0;
  while (charge.speed && ++ticks<2000) charge.step(220000+ticks*10000,true,false,0,0,{});
  assert(ticks>1200 && ticks<1800);

  Spinner s;
  s.step(10000,true,true,333,233,{});
  assert(!s.tracking);
  s.step(20000,true,false,0,0,{});
  s.step(30000,true,true,333,233,{});
  s.step(50000,true,true,330,263,{});
  assert(s.speed>0 && s.angle>0);
  s.step(70000,true,true,330,203,{});
  assert(s.speed<0);
  s.step(90000,true,false,0,0,{});
  assert(s.speed<0 && std::abs(s.speed)<Spinner::limit);
  s.step(100000,true,true,233,233,{100000,0,0,1000,180000});
  assert(!s.speed);
  s.step(115000,true,false,0,0,{115000,0,0,1000,20000});
  assert(!s.speed);
  s.step(230000,true,false,0,0,{230000,0,0,1000,-200000});
  assert(!s.speed);
  for (int i=1;i<=4;++i) {
    const auto t=230000+i*40000;
    s.step(t,true,false,0,0,{t,0,0,1000,-200000});
  }
  assert(s.speed>0);
  for (int i=1; i<=190; ++i) s.step(390000+i*50000,true,false,0,0,{});
  assert(s.speed==0);
  s.step(10200000,true,true,133,234,{});
  s.step(10220000,true,true,133,232,{});
  assert(s.speed>0 && s.speed<2);
  constexpr int side=400;
  std::vector<uint16_t> pixels(side*side), other(side*side);
  FocusCanvas screen(pixels.data());
  std::vector<uint16_t> outer(RotorAtlas::first_bytes/2), inner(RotorAtlas::second_bytes/2);
  RotorAtlas atlas{outer.data(),inner.data()};
  static_assert(RotorAtlas::first_bytes<=240000 && RotorAtlas::second_bytes<=240000);
  static_assert(RotorAtlas::band_width==314);
  assert(!atlas.prepared(s));
  std::vector<uint16_t> band(20*314+2);
  {
    ScreenFilter filter;
    auto a=outer,b=inner;
    RotorAtlas tinted{a.data(),b.data(),&filter};
    Spinner test{};
    for (auto tone:{ScreenTone{0,true},ScreenTone{100,false},ScreenTone{50,true}}) {
      filter.prepare(tone);
      tinted.theme=-1;
      for (unsigned theme:{2u,1u,0u,2u}) for (int i=0;i<12;++i) {
        test.theme=theme;
        test.brake=i==4 || i==5;
        test.angle=i*.371f;
        test.speed=(i%3-1)*24.f;
        screen.rotor(test,&atlas);
        filter.apply(pixels.data(),pixels.size());
        FocusCanvas(other.data()).rotor(test,&tinted);
        assert(pixels==other);
        const RotorAtlas::Pose pose(test);
        for (int y=44;y<358;y+=20) {
          const int rows=std::min(20,358-y);
          FocusCanvas::rotor_band(band.data()+1,y,rows,test,tinted,pose);
          for (int j=0;j<rows;++j)
            assert(std::equal(band.data()+1+j*314,band.data()+1+(j+1)*314,pixels.data()+(y-1+j)*400+43));
        }
      }
    }
    atlas.theme=-1;
  }
  for (unsigned i=0;i<3;++i) {
    assert(s.theme==i);
    s.speed=i==1 ? -24.f : 24.f;
    screen.rotor(s);
    std::fill(other.begin(),other.end(),0);
    for (int y=0; y<400; y+=20)
      FocusCanvas(other.data()+400*y,400,y,20).rotor(s);
    assert(other==pixels);
    for (int y=140; y<=260; ++y)
      for (int x=140; x<=260; ++x)
        if ((x-200)*(x-200)+(y-200)*(y-200)<=60*60) assert(pixels[y*400+x]);
    for (int j=1;j<=36;++j) {
      s.angle=j*Spinner::turn/36;
      screen.rotor(s);
      for (int y=0;y<400;++y) for (int x=0;x<400;++x)
        if (x<40||x>=360||y<40||y>=360) assert(pixels[y*400+x]==other[y*400+x]);
    }
    screen.rotor(s,&atlas);
    auto retained=pixels;
    auto previous=RotorAtlas::full_area;
    for (int j=0;j<48;++j) {
      s.angle=j*Spinner::turn/48;
      s.speed=j%4 ? 6.f : (j%3-1)*23.f;
      screen.rotor(s,&atlas,false);
      for (int y=0;y<400;y+=20)
        FocusCanvas(other.data()+400*y,400,y,20).rotor(s,&atlas);
      assert(pixels==other);
      assert(atlas.prepared(s));
      const RotorAtlas::Pose pose(s);
      const auto box=RotorAtlas::bounds(pose);
      if (pose.trail) for (int blade=0;blade<3;++blade) {
        const int x=201+pose.glow_x[blade], y=201+pose.glow_y[blade];
        assert(box.left<=x-64 && box.right>x+64);
        assert(box.top<=y-64 && box.bottom>y+64);
      }
      const auto damage=RotorAtlas::damage(previous,box);
      previous=box;
      assert(!((damage.left|damage.right|damage.top|damage.bottom)&1));
      for (int y=damage.top;y<damage.bottom;y+=20) {
        const int rows=std::min(20,damage.bottom-y), width=damage.width();
        std::fill(band.begin(),band.end(),0xbeef);
        FocusCanvas::rotor_band(band.data()+1,y,rows,s,atlas,pose,damage);
        assert(band.front()==0xbeef && band[1+rows*width]==0xbeef);
        for (int row=0;row<rows;++row)
          std::copy_n(band.data()+1+row*width,width,retained.data()+400*(y-1+row)+damage.left-1);
      }
      assert(retained==pixels);
      std::fill(other.begin(),other.end(),0xbeef);
      FocusCanvas(other.data()).rotor_center(s,atlas,pose);
      const FrameRegion window{44,44,358,358};
      assert(other[122*400+200]==0xbeef && other[283*400+200]==0xbeef);
      for (int y=44;y<358;y+=20) {
        const int rows=std::min(20,358-y);
        std::fill(band.begin(),band.end(),0xbeef);
        FocusCanvas::rotor_band(band.data()+1,y,rows,s,atlas,pose);
        if (y>=FocusCanvas::rotor_top && y<FocusCanvas::rotor_bottom)
          window.copy_native(band.data()+1,other.data(),y,rows);
        assert(band.front()==0xbeef && band[1+rows*314]==0xbeef);
        for (int j=0;j<rows;++j)
          assert(std::equal(band.data()+1+j*314,band.data()+1+(j+1)*314,
                            pixels.data()+400*(y-1+j)+43));
      }
      for (int y=145;y<255;++y) for (int x=145;x<255;++x)
        if ((x-200)*(x-200)+(y-200)*(y-200)<55*55) assert(pixels[y*400+x]);
    }
    s.theme=(s.theme+1)%3;
  }
  assert(!s.theme);
  s.speed=0;
  s.angle=0;
  screen.rotor(s);
  // The upper rim crosses the pixel center. The outer sample stays black.
  assert(!pixels[44*side+200] && pixels[45*side+200] && pixels[46*side+200]);
  assert(pixels[45*side+200]!=pixels[46*side+200]);
  other=pixels;
  s.angle=.001f;
  screen.rotor(s);
  assert(other!=pixels);
  // A 0.001 radian step is smaller than half a pixel at a blade center.
  // The cached interior stays fixed but the edge coverage must still move.
  s.angle=0;
  screen.rotor(s,&atlas);
  other=pixels;
  s.angle=.001f;
  screen.rotor(s,&atlas,false);
  assert(other!=pixels);
  for (int i=0;i<180;++i) {
    s.angle=i*Spinner::turn/540;
    screen.rotor(s,&atlas,false);
    const int u=std::lround(1472*std::sin(s.angle));
    const int v=-std::lround(1472*std::cos(s.angle));
    for (int j=-45;j<=45;++j) {
      const float a=s.angle+j*Spinner::turn/360;
      const int x=std::lround((u+16*62*std::sin(a))/16);
      const int y=std::lround((v-16*62*std::cos(a))/16);
      assert(pixels[(200+y)*side+200+x]);
    }
  }
  s.step(10240000,true,false,0,0,{});
  s.step(10260000,true,true,253,409,{});
  s.step(10300000,true,false,0,0,{});
  assert(s.theme==0);
  assert(!pixels[376*side+180] && !pixels[376*side+200] && !pixels[376*side+220]);
  SpinnerPicker picker;
  using PE=SpinnerPicker::Event;
  for (int sign : {-1,1}) {
    const auto direction=sign<0 ? PE::next : PE::previous;
    SpinnerPicker::Swipe drag;
    const auto move=[&](int ms,int x,int y=0,bool valid=true) {
      return drag.observe(ms*1000,valid,true,233+x*sign,233+y);
    };
    const auto lift=[&](int ms){return drag.observe(ms*1000,true,false,0,0);};
    move(0,0); move(60,30); assert(lift(95)==direction);
    move(200,0); move(410,52,38); move(430,41,35); assert(lift(460)==direction);
    move(500,0); move(570,80,43); move(590,0,0,false); assert(lift(610)==direction);
    move(700,0); move(780,65); move(810,15); assert(lift(850)==PE::settle);
    move(900,0); move(970,33,62); assert(lift(990)==PE::settle);
    move(1000,0); move(1050,45); move(1120,0,0,false); assert(lift(1130)==PE::none);
    drag.begin(1200000,233,233,true);
    move(1260,50); assert(lift(1300)==direction);
    drag.begin(1400000,233,233,true); assert(lift(1410)==PE::none);
  }
  std::vector<uint16_t> thumbs(SpinnerPicker::bytes/2+2,0xbabe), scratch(400*20+2,0xfade);
  for (int i=0;i<60;++i) picker.prepare(thumbs.data()+1,scratch.data()+1);
  assert(picker.ready() && thumbs.front()==0xbabe && thumbs.back()==0xbabe);
  assert(scratch.front()==0xfade && scratch.back()==0xfade);
  const auto press=[&](int ms,bool down,int x=233,bool key=false) {
    return picker.observe(ms*1000,true,down,x,233,key);
  };
  assert(press(0,false)==PE::none);
  assert(press(10,true)==PE::none && press(620,true)==PE::none);
  assert(press(660,true)==PE::open_picker);
  assert(press(710,true)==PE::none && press(740,false)==PE::none);
  assert(picker.selection.open() && picker.due(850000));
  assert(!picker.draw(other.data(),thumbs.data()+1,850000));
  assert(other[200*400+200] && other[356*400+179]);
  {
    ScreenFilter filter;
    filter.prepare({85,true});
    auto tinted=picker;
    auto tiles=thumbs;
    tinted.filter=&filter;
    tinted.built=0;
    while (!tinted.ready()) tinted.prepare(tiles.data()+1,scratch.data()+1);
    auto expected=other;
    filter.apply(expected.data(),expected.size());
    tinted.flat=false;
    tinted.draw(pixels.data(),tiles.data()+1,850000);
    assert(pixels==expected);
    std::vector<uint16_t> buf(402*20+2);
    for (unsigned theme=0;theme<3;++theme) {
      tinted.selection=SpinnerPicker::Selection(theme);
      tinted.selection.begin(0);
      for (int drag : {-115,-62,-1,0,7,74,115}) {
        tinted.last_drag=drag;
        tinted.compose(expected.data(),tiles.data()+1,0,400,400);
        for (int start : {0,76}) for (int y=start;y<(start ? 364 : 402);y+=20) {
          const int rows=std::min(20,(start ? 364 : 402)-y);
          std::fill(buf.begin(),buf.end(),0xaffe);
          tinted.band(buf.data()+1,tiles.data()+1,y,rows);
          assert(buf.front()==0xaffe && buf[1+rows*402]==0xaffe);
          for (int j=0;j<rows;++j) for (int x=0;x<402;++x) {
            const int row=y+j;
            const auto ink=row && row<401 && x && x<401 ? expected[(row-1)*400+x-1] : 0;
            assert(buf[1+j*402+x]==ink);
          }
        }
      }
    }
  }
  assert(!picker.due(900000));
  assert(press(900,true)==PE::none && press(960,true,142)==PE::none);
  auto moving_picker=picker;
  moving_picker.rendered=959000;
  assert(!moving_picker.due(978999) && moving_picker.due(979000));
  assert(press(980,false)==PE::next && picker.selection.shown()==1);
  const auto first=other[200*400+200];
  assert(picker.draw(other.data(),thumbs.data()+1,1200000));
  assert(other[200*400+200]!=first);
  const auto flat=other;
  picker.flat=false;
  assert(!picker.draw(other.data(),thumbs.data()+1,1200000));
  assert(flat==other);
  assert(press(1250,true)==PE::none && press(1300,false)==PE::confirm);
  assert(picker.finished(1500000));
  picker.visible=false;
  picker.touch={};
  assert(press(1510,true)==PE::none && press(1550,false)==PE::none);
  assert(press(1600,true)==PE::none && press(2300,true)==PE::open_picker);
  press(2340,false);
  press(2400,true); press(2490,true,90); press(2550,false);
  assert(picker.selection.shown()==2);
  for (int drag : {-72,0,72}) {
    picker.selection.settle(1,drag,2700000);
    assert(picker.selection.shown()==2);
    for (int t=0;t<=180000;t+=10000) picker.draw(other.data(),thumbs.data()+1,2700000+t);
  }
  picker.cancel(3000000);
  for (int t=0;t<=180000;t+=6000)
    assert(!picker.draw(other.data(),thumbs.data()+1,3000000+t));
  assert(picker.selection.shown()==1 && picker.finished(3200000));
  picker.visible=false;
  press(3300,false); press(3400,true); press(4100,true);
  assert(press(4130,true,233,true)==PE::none);
  press(4200,false);
  assert(press(4300,false,233,true)==PE::confirm);
  assert(!picker.selection.open());
  DesktopArc arc;
  for (int remaining : {0, 1200}) {
    arc.update({},remaining,80000000);
    std::fill(pixels.begin(),pixels.end(),0);
    arc.draw(pixels.data(),400,0,400);
    for (int y=0; y<400; ++y)
      if (!arc.intersects(y,1))
        assert(std::all_of(pixels.begin()+400*y,pixels.begin()+400*(y+1),[](auto p){return !p;}));
  }
  for (unsigned phase=0;phase<48;++phase) {
    std::fill(pixels.begin(),pixels.end(),0);
    screen.song(U"林间",100,100,phase);
    std::fill(other.begin(),other.end(),0);
    for (int y=0;y<400;y+=20)
      FocusCanvas(other.data()+400*y,400,y,20).song(U"林间",100,100,phase);
    assert(pixels==other);
    for (int y=0; y<400; ++y) for (int x=0;x<400;++x)
      if (pixels[400*y+x]) assert(x>=44 && x<357 && y>=66 && y<355);
  }
}
