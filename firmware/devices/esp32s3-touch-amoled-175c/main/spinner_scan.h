#pragma once
#include <algorithm>
#include <cstdint>

namespace vp8_daily {
// At 40 MHz quad SPI a 314 x 314 RGB565 update takes at least 9.86 ms.
// The moving region occupies panel rows [76,390). Follow the scan rather
// than starting a transfer as it is about to reach the first changed row.
struct SpinnerScan {
  int64_t target{};
  int64_t paint_us=8000;
  unsigned locked{}, missed{};
  int period{}, max_transfer{};
  unsigned frames{}, streamed{}, late{}, overruns{};
  unsigned trials{}, singles{}, consecutive{}, short_intervals{}, cold_misses{};
  unsigned retries{}, rejected{}, longest{}, run{};
  bool fast{};
  enum class Mode { coast, spin, drag };
  struct Budget {
    unsigned retry_at{}, retries{};
    bool blocked{};
  };
  Budget budgets[3]{};
  Mode mode=Mode::coast;
  const Budget &budget() const { return budgets[unsigned(mode)]; }
  void select(bool tracking,bool high) {
    const Mode next=tracking ? Mode::drag : high ? Mode::spin : Mode::coast;
    if (next==mode) return;
    mode=next;
    // A budget miss while dragging must not take away fast coasting.
    // Admit each new workload only after its own consecutive successes.
    fast=false;
    cold_misses=consecutive=0;
    if (budget().blocked || frames<budget().retry_at)
      paint_us=std::max<int64_t>(paint_us,12000);
  }
  // These are per-probe measurements. Painting and DMA overlap, so tx
  // already includes both. Input is the last loop only, not idle time.
  struct ProbeCosts {
    int64_t prep{}, draw{}, dma{}, filter{}, tx{}, input{}, pixels{};
    void add(int64_t p,int64_t d,int64_t wait,int64_t f,int64_t transfer,int64_t poll,int area) {
      prep+=p; draw+=d; dma+=wait; filter+=f; tx+=transfer; input+=poll; pixels+=area;
    }
  } costs;
  unsigned average(int64_t total) const { return trials ? unsigned(total/trials) : 0; }
  void interval(int64_t us) {
    if (period && us<period*3/2) {
      ++short_intervals;
      longest=std::max(longest,++run);
    } else run=0;
  }
  int64_t trial_max{};
  // Probe all eligible motion. Keep the two-scan deadline
  // until several consecutive complete transfers fit a single scan.
  bool probe(bool eligible) const {
    return eligible && target && period && streaming() && !budget().blocked && frames>=budget().retry_at;
  }
  void cadence(bool direct,int64_t prep,int64_t tx,int64_t start) {
    if (!direct || !target || !period) {
      fast=false;
      consecutive=0;
      cold_misses=0;
      return;
    }
    ++trials;
    trial_max=std::max(trial_max,prep+tx);
    const int64_t budget=target-period-start;
    if (tx>period*11/10 || prep+tx+1100>period || budget<tx+700) {
      ++rejected;
      // Leave the short cadence immediately on a miss. A brief scheduling
      // spike should not disable probing forever. Bound the number of
      // attempts per mode and reserve enough time to prepaint the hub.
      if (tx>period*11/10 || fast || ++cold_misses>=3) {
        auto &guard=budgets[unsigned(mode)];
        guard.blocked=tx>period*11/10 || guard.retries>=2;
        if (!guard.blocked) {
          ++retries;
          guard.retry_at=frames+12*(++guard.retries);
        }
        cold_misses=0;
        paint_us=std::max<int64_t>(paint_us,12000);
      }
      fast=false;
      consecutive=0;
      return;
    }
    if (++consecutive>=4) {
      fast=true;
      target-=period;
      ++singles;
      cold_misses=0;
    }
  }
  int64_t cpu_us{}, hold_us{}, dma_us{}, transfer_us{};
  // Stay on the proven canvas path after repeated slow transfers. Only
  // switch at frame boundaries; a new visit starts a fresh measurement.
  bool streaming() const { return overruns<3; }
  void record(int64_t paint,int64_t wait,int64_t dma,int64_t tx,bool bands) {
    ++frames;
    cpu_us+=paint;
    hold_us+=wait;
    dma_us+=dma;
    transfer_us+=tx;
    max_transfer=std::max(max_transfer,int(tx));
    if (bands) {
      ++streamed;
      if (tx>(period ? period*6/5 : 20000)) ++overruns;
      else if (overruns) --overruns;
    }
  }
  unsigned mean(int64_t total) const { return frames ? unsigned(total/frames) : 0; }
  static constexpr int64_t wait_limit=17000;
  static constexpr bool valid(int64_t now,int64_t edge,int us) {
    return us>=14000 && us<=19000 && edge>0 && now>=edge && now-edge<us*2;
  }
  // Sample the pose for the same TE phase despite variations in touch polling.
  // An expired or distant deadline must never extrapolate a missed frame.
  int64_t lead(int64_t now) const {
    return period && target>now && target-now<=period ? target-now : 0;
  }
  // Keep a little headroom for polling and scheduling jitter. Never
  // prepare a synchronized frame more than one scan in advance.
  int64_t prepare_at() const {
    return target-std::min<int64_t>(period-500,paint_us+3000);
  }
  bool due(int64_t now,int64_t last) const {
    if (target && now<target+19000) return now>=prepare_at();
    return now-last>=30000;
  }
  // Return microseconds until the next safe start, or -1 for free running.
  int delay(int64_t now,int64_t edge,int us) const {
    if (!valid(now,edge,us)) return -1;
    const auto phase=(now-edge)%us;
    const int start=us/3;
    if (target>now && target-now<us) return int(target-now);
    if (phase<start) return int(start-phase);
    if (phase>us*3/5) return int(us+start-phase);
    return 0;
  }
  void submitted(int64_t now,int64_t edge,int us,int64_t paint,bool synced) {
    const auto cost=std::clamp<int64_t>(paint,1000,21000);
    // React immediately to expensive poses; release the reserve gradually.
    paint_us=std::max(cost,(3*paint_us+cost)/4);
    if (!synced) { target=0; ++missed; return; }
    period=us;
    ++locked;
    target=now-(now-edge)%us+2*us+us/3;
  }
};

// Start a cropped update close to the next scan edge. Variable-size
// transfers must not accumulate a new full frame delay after completion.
struct PageScan {
  int64_t next{};
  unsigned locked{}, missed{};
  // Budget touch sampling as well as composition before the scan edge.
  int64_t prepare_at() const { return next-10000; }
  bool due(int64_t now,int64_t previous) const {
    return next ? now>=prepare_at() : now-previous>=33333;
  }
  int wait(int64_t now,int64_t edge,int period) const {
    if (!SpinnerScan::valid(now,edge,period)) return -1;
    const int phase=int((now-edge)%period);
    if (next>now && next-now<=period) return int(next-now);
    return phase<=2300 ? 0 : period-phase;
  }
  void sent(int64_t now,int64_t edge,int period,bool sync) {
    if (!sync) { next=0; ++missed; return; }
    next=now-(now-edge)%period+period;
    ++locked;
  }
};

struct PageIntervals {
  unsigned frames{},input{},draw{},hold{},tx{};
  void costs(int64_t start,int64_t paint,int64_t ready,int64_t send,int64_t end) {
    ++frames;
    input+=paint-start;
    draw+=ready-paint;
    hold+=send-ready;
    tx+=end-send;
  }
  int64_t last{}, elapsed{}, peak{};
  unsigned count{};
  void observe(int64_t now) {
    if (last) {
      const auto gap=now-last;
      elapsed+=gap;
      peak=std::max(peak,gap);
      ++count;
    }
    last=now;
  }
  void pause() { last=0; }
};

// Only count a completion within this wait. A stripe already completed
// while drawing its successor does not measure task resumption latency.
struct SpinnerWake {
  uint32_t count{}, peak{};
  uint64_t total{};
  void observe(uint32_t before,uint32_t complete,uint32_t after) {
    if (complete-before>after-before) return;
    const auto latency=after-complete;
    ++count;
    total+=latency;
    peak=std::max(peak,latency);
  }
  void merge(const SpinnerWake &frame) {
    count+=frame.count;
    total+=frame.total;
    peak=std::max(peak,frame.peak);
  }
  unsigned mean() const { return count ? unsigned(total/count) : 0; }
};

// Snapshot only the slowest interval. The four spans are disjoint and
// include input/polling, preparation, phase wait, and the complete transfer.
struct SpinnerTiming {
  struct Bucket {
    unsigned count{}, late{};
    int64_t elapsed{};
    void add(int64_t us,bool delayed) {
      ++count;
      elapsed+=us;
      if (delayed) ++late;
    }
  };
  Bucket slow{}, fast{}, drag{}, trail{};
  void motion(int64_t interval,int period,bool tracking,bool glow) {
    const bool late=period && interval>period*5/2;
    // These overlap the speed buckets and must not be summed with them.
    if (tracking) drag.add(interval,late);
    if (glow) trail.add(interval,late);
  }
  int64_t peak{}, input{}, prepare{}, hold{}, transfer{};
  void observe(int64_t previous,int64_t start,int64_t ready,int64_t submit,
               int64_t sent,int period,bool low_speed) {
    const auto interval=sent-previous;
    (low_speed ? slow : fast).add(interval,period && interval>period*5/2);
    if (interval<=peak) return;
    peak=interval;
    input=start-previous;
    prepare=ready-start;
    hold=submit-ready;
    transfer=sent-submit;
  }
};
}
