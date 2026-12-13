#include "audio_cue.h"

#include <cassert>
#include <limits>

int main() {
  using namespace round_audio;
  CueGate gate;
  assert(!gate.enabled() && !gate.presented(0, 2, 1));
  assert(!gate.button(0));
  static_assert(gain_db(1) == -24 && gain_db(default_level) == -12 && gain_db(max_level) == 0);
  for (int level = 2; level <= max_level; ++level) assert(gain_db(level) - gain_db(level - 1) == 4);
  gate.set_enabled(true);
  assert(gate.button(0)->sound == Sound::button);
  assert(gate.enabled());
  assert(gate.presented(0, 1, 1)->sound == Sound::think && !gate.presented(1, 2, 1));
  const auto cue = gate.presented(0, 2, 1000);
  assert(cue && gate.admit(*cue, 1000));
  assert(!gate.ready(*cue, 1000, 180999));
  assert(gate.ready(*cue, 1000, 181000));
  assert(!gate.ready(*cue, 121000, 301000));
  gate.set_enabled(true);
  assert(gate.admit(*cue, 300999));
  assert(!gate.admit(*cue, 301000) && !gate.admit(*cue, 999));
  assert(!gate.admit(Cue{Sound::work, cue->generation, -1}, std::numeric_limits<int64_t>::max()));
  gate.set_enabled(false);
  assert(!gate.ready(*cue, 1000, 181000));
  assert(!gate.audible(*cue) && !gate.presented(0, 2, 2000));
  gate.set_enabled(true);
  assert(!gate.admit(*cue, 2000));
  const auto fresh = gate.presented(0, 2, 2000);
  assert(fresh && gate.admit(*fresh, 2000));

  assert(fresh->sound == Sound::work);
  assert(gate.presented(0, 41, 2001)->sound == Sound::wait);
  assert(!gate.presented(0, 41, 2002));
  assert(!gate.presented(0, 43, 2003));
  assert(!gate.presented(0, 2, 2004));
  assert(gate.presented(0, 3, 2005)->sound == Sound::complete);
  for (auto action : {0, 4, 42, 43}) assert(!gate.presented(0, action, 2006));
  assert(gate.presented(0, 41, 2007));
  gate.disconnect();
  assert(!gate.audible(*fresh) && gate.enabled());
  assert(gate.presented(0, 2, 2008)->sound == Sound::work);
}
