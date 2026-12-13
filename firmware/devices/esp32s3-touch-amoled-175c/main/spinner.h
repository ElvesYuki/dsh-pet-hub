#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace vp8_daily {
struct SpinnerMotion {
  int64_t at{};
  int32_t x_mg{}, y_mg{}, z_mg{}, twist_mdps{};
};

// A clipped accelerometer cannot give reliable integrated velocity. On
// repeated strokes, compare travel times between opposite acceleration
// extrema instead. A single push and brake supplies only two extrema.
struct SpinnerCycle {
  struct Peak { int value{}; int64_t at{}; };
  Peak first{}, middle{}, current{};
  bool strong_motion{};
  unsigned peak_count{};
  int64_t last{}, fired{};
  void clear() { first=middle=current={}; strong_motion=false; peak_count=0; }
  float read(int value,int64_t now,bool clipped) {
    if (now-last>160000 || (current.at && now-current.at>700000) ||
        (middle.at && now-middle.at>770000)) clear();
    last=now;
    strong_motion |= clipped;
    if (!current.at) {
      if (std::abs(value)>=340) current={value,now};
      return 0;
    }
    if (current.value*value>0 && std::abs(value)>std::abs(current.value))
      current={value,now};
    const int projected=current.value>0 ? value : -value;
    if (projected>std::abs(current.value)*2/3) return 0;
    float push=0;
    if (!middle.at || middle.value*current.value<0) {
      ++peak_count;
      if (first.at && (strong_motion || peak_count>=4) && now-fired>=300000) {
        const int64_t out=middle.at-first.at, back=current.at-middle.at;
        const int64_t fast=std::min(out,back), slow=std::max(out,back);
        if (fast>=55000 && slow<=640000 && slow-fast>=45000 && slow*4>=fast*5 &&
            std::max(std::abs(first.value),std::abs(current.value))>=(strong_motion ? 900 : 480) &&
            std::abs(middle.value)>=(strong_motion ? 700 : 420)) {
          const int direction=(out<back ? first.value : middle.value);
          push=std::copysign(std::clamp(1500000.f/fast,5.f,16.f),float(direction));
          fired=now;
        }
      }
      first=middle;
      middle=current;
    } else if (std::abs(current.value)>std::abs(middle.value)) middle=current;
    current=projected<=-340 ? Peak{value,now} : Peak{};
    if (push) { first={}; strong_motion=false; peak_count=1; }
    return push;
  }
};

// Device calibration: raising the right edge gives negative sensor Y.
// Integrate a complete out-and-back motion, removing constant acceleration
// bias from the known zero velocity at both ends. Velocities are in mm/s.
struct SpinnerSweep {
  SpinnerMotion base{};
  int64_t start{}, active{}, cooldown{}, twist_start{};
  float velocity{};
  struct Sample { float seconds, v; } samples[64];
  unsigned count{};
  void reset() { base={}; count=0; twist_start=0; velocity=0; }
  float finish() const {
    const float duration=samples[count-1].seconds;
    if (duration<.16f || count<6) return 0;
    float right=0,left=0,forward=0,back=0,prev=0;
    for (unsigned i=0;i<count;++i) {
      const auto [time,v]=samples[i];
      const float corrected=v-velocity*time/duration;
      right=std::max(right,corrected);
      left=std::max(left,-corrected);
      forward+=std::max(0.f,corrected)*(time-prev);
      back+=std::max(0.f,-corrected)*(time-prev);
      prev=time;
    }
    const float fast=std::max(left,right), slow=std::min(left,right);
    if (fast<235 || slow<70 || fast<slow*1.35f || fast-slow<95 ||
        std::min(forward,back)<12 || std::max(forward,back)>2.8f*std::min(forward,back))
      return 0;
    return std::copysign(std::clamp(fast*.021f,5.f,18.f),right-left);
  }
  float read(SpinnerMotion m, int64_t dt) {
    if (m.at<cooldown) return 0;
    const int g2=m.x_mg*m.x_mg+m.y_mg*m.y_mg+m.z_mg*m.z_mg;
    if (g2<350*350 || g2>2600*2600) {
      reset(); cooldown=m.at+180000; return 0;
    }
    if (!base.at) { base=m; return 0; }
    const int a=base.y_mg-m.y_mg;
    const int cross=std::max(std::abs(m.x_mg-base.x_mg),std::abs(m.z_mg-base.z_mg));
    const bool lateral=std::abs(a)>100 && std::abs(a)>cross;
    if (!count && !lateral) {
      base.x_mg+=(m.x_mg-base.x_mg)/4;
      base.y_mg+=(m.y_mg-base.y_mg)/4;
      base.z_mg+=(m.z_mg-base.z_mg)/4;
      // Preserve deliberate wrist rotation without firing on a flick's first sample.
      if (std::abs(m.twist_mdps)>65000 && std::abs(a)<70 && cross<100) {
        if (!twist_start) twist_start=m.at;
        if (m.at-twist_start>=120000) return -m.twist_mdps*(6.2831853f/360000.f)*3.f*(dt*1e-6f);
      } else twist_start=0;
      return 0;
    }
    twist_start=0;
    if (!count) start=m.at-dt;
    if (std::abs(a)>75) active=m.at;
    if (m.at-start>1150000 || cross>720 || count>=64) {
      reset(); cooldown=m.at+150000; return 0;
    }
    velocity+=a*dt*9.80665e-6f;
    samples[count++]={(m.at-start)*1e-6f,velocity};
    if (m.at-active<100000) return 0;
    const float push=finish();
    reset(); cooldown=m.at+100000;
    return push;
  }
};

// Radians and seconds, clockwise positive in screen space.
struct Spinner {
  static constexpr float turn = 6.283185307f;
  static constexpr float limit = 4*turn;
  float angle{}, speed{}, previous_angle{}, stroke{}, peak{};
  int64_t last{}, contact{}, last_drag{}, last_tap{}, demo_until{};
  int64_t frame_us=40000, quiet_until{};
  SpinnerMotion previous{};
  SpinnerSweep sweep{};
  SpinnerCycle cycle{};
  int64_t cycle_until{};
  unsigned right_pushes{}, left_pushes{};
  unsigned theme{};
  bool armed{}, down{}, brake{}, tracking{}, tap{}, second{};

  // Integrate the quadratic tail over the actual sample interval.
  // A frame spanning the transition gets both the cruise and easing parts.
  static float demo_arc(int64_t left_us,int64_t span_us,float cap) {
    const float end=std::max<int64_t>(0,left_us-span_us)*1e-6f;
    const float start=std::max<int64_t>(0,left_us)*1e-6f;
    const float knee=cap>=14.f ? 2.f : std::sqrt(cap/3.5f);
    const float a=std::min(start,knee), b=std::min(end,knee);
    return std::min(14.f,cap)*std::max(0.f,start-std::max(end,knee))
         +(a-b)*(a*a+a*b+b*b)*(3.5f/3.f);
  }
  static float coast_arc(float v,float dt) {
    if (!v) return 0;
    const float drag=.57f+.13f*std::abs(v);
    const float span=std::min(dt,std::abs(v)/drag);
    return (v-std::copysign(.5f*drag*span,v))*span;
  }
  float display_angle(int64_t lead_us) const {
    if (down || brake || tracking || lead_us<=0) return angle;
    return angle+(demo_until ? demo_arc(demo_until-last,lead_us,ceiling())
                             : coast_arc(speed,lead_us*1e-6f));
  }
  // Keep below 80% of half a blade pitch per delivered frame.
  float ceiling() const { return std::min(limit, turn*1e6f/(7.5f*frame_us)); }
  void delivered(int64_t interval) {
    if (interval<=0) return;
    const auto sample=std::clamp<int64_t>(interval,33333,250000);
    frame_us=std::max(sample,(frame_us*7+sample)/8);
    speed=std::clamp(speed,-ceiling(),ceiling());
  }
  int trail() const {
    if (frame_us>50000 || brake) return 0;
    return std::clamp(int((std::abs(speed)-9.f)*2),0,frame_us>41000 ? 6 : 24);
  }
  void impulse(float push) {
    demo_until=last_tap=0;
    const float cap=ceiling();
    if (speed*push>0) push*=1.f-.85f*std::abs(speed)/cap;
    speed=std::clamp(speed+push,-cap,cap);
  }
  void observe(int64_t now, SpinnerMotion m) {
    if (!m.at || m.at<=previous.at || m.at>now || now-m.at>=120000) return;
    const auto old=previous;
    previous=m;
    if (down || !armed || m.at<quiet_until) { cycle.clear(); sweep.reset(); return; }
    if (!old.at || m.at-old.at>=120000) { cycle.clear(); sweep.reset(); }
    const bool clipped=std::abs(m.y_mg)>2200 || std::abs(m.x_mg)>2200 || std::abs(m.z_mg)>2200;
    const float kick=cycle.read(-m.y_mg,m.at,clipped);
    if (clipped || kick) cycle_until=m.at+380000;
    if (kick) {
      if (kick>0) ++right_pushes; else ++left_pushes;
      impulse(kick);
    }
    if (m.at<cycle_until) { sweep.reset(); return; }
    const float push=sweep.read(m,m.at-old.at);
    if (push) {
      if (std::abs(push)>=5.f) {
        if (push>0) ++right_pushes; else ++left_pushes;
      }
      impulse(push);
    }
  }

  void step(int64_t now, bool valid, bool pressed, int x, int y, SpinnerMotion motion) {
    const int64_t span=last ? std::clamp<int64_t>(now-last,0,120000) : 0;
    const float dt=span*1e-6f;
    last=now;
    if (valid && !pressed) {
      if (down) {
        quiet_until=now+100000;
        if (tap && now-contact<=220000) {
          if (second) {
            demo_until=now+8000000;
            last_tap=0;
          } else last_tap=now;
        }
      }
      down=brake=tracking=tap=second=false;
      armed=true;
    }
    if (valid && pressed && armed) {
      const int dx=x-233, dy=y-233;
      const int radius2=dx*dx+dy*dy;
      if (!down) {
        cycle.clear();
        sweep.reset();
        brake=tap=radius2<=44*44;
        second=tap && last_tap && now-last_tap<=320000;
        last_tap=0;
        demo_until=0;
        contact=last_drag=now;
        down=true;
      }
      if (radius2>48*48) tap=false;
      if (!brake && radius2>=48*48 && radius2<=187*187) {
        const float cursor=std::atan2(float(dy),float(dx));
        const auto elapsed=now-contact;
        if (tracking && elapsed>0 && elapsed<120000) {
          const float delta=std::remainder(cursor-previous_angle,turn);
          if (std::abs(delta)>.009f) {
            // Charge only the extra strength of this stroke, not each touch poll.
            if (delta*stroke<0) stroke=peak=0;
            stroke+=delta;
            const float strength=std::min(18.f,std::min(std::abs(stroke)*32.f,
                                                        std::abs(delta)*.65e6f/elapsed));
            if (strength>peak) impulse(std::copysign(strength-peak,delta));
            peak=std::max(peak,strength);
            angle+=delta;
            last_drag=now;
          } else if (now-last_drag>90000) speed=stroke=peak=0;
        } else stroke=peak=0;
        previous_angle=cursor;
        contact=now;
        tracking=true;
      } else tracking=false;
    }
    if (brake) speed=0;
    observe(now,motion);
    if (!tracking && !brake) {
      if (demo_until) {
        // Ease to rest during the last two seconds, even after a missed frame.
        const float remaining=std::clamp((demo_until-now)*.5e-6f,0.f,1.f);
        const auto elapsed=std::clamp<int64_t>(now-(demo_until-8000000),0,span);
        angle+=demo_arc(demo_until-now+elapsed,elapsed,ceiling());
        speed=std::min(14.f*remaining*remaining,ceiling());
        if (now>=demo_until) demo_until=0;
      } else {
        // Bearing friction plus speed-dependent drag.
        angle+=coast_arc(speed,dt);
        const float v=std::abs(speed);
        speed=std::copysign(std::max(0.f,v-dt*(.57f+.13f*v)),speed);
      }
    }
    angle=std::remainder(angle,turn);
  }
};
} // namespace vp8_daily
