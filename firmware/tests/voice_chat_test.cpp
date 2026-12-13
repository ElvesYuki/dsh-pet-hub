#define PET_AUDIO_CUES 1
#define PET_CHAT_PREVIEW 1
#define PET_FEEDING 1

#include "focus_menu.h"
#include "voice_chat.h"

#include <cassert>

namespace {
using namespace round_audio;

struct Clock {
  int64_t time{};
  int64_t now() const { return time; }
  void wait() { time += 100000; }
};

struct Audio {
  ChatControl &control;
  Clock &clock;
  unsigned release_after{3}, reads{}, writes{}, capture_closed{}, reply_closed{};
  bool cancelled_while_playing{}, fail_capture{}, fail_write{};
  bool drained{};

  bool begin_capture() {
    assert(control.state.load() == ChatState::connecting);
    return true;
  }
  bool read_capture(std::span<int16_t> pcm) {
    assert(control.state.load() == ChatState::listening);
    clock.time += 8000;
    std::fill(pcm.begin(), pcm.end(), ++reads);
    if (reads == release_after) control.release();
    return !fail_capture;
  }
  bool finish_capture() { ++capture_closed; return true; }
  bool begin_reply(const auto &cancelled) {
    assert(!cancelled());
    assert(control.state.load() == ChatState::waiting);
    return true;
  }
  bool write_reply(std::span<const int16_t> pcm) {
    assert(!pcm.empty());
    assert(control.state.load() == (writes ? ChatState::speaking : ChatState::waiting));
    ++writes;
    if (cancelled_while_playing) control.cancel();
    return !fail_write;
  }
  bool finish_reply(bool drain, const auto &) {
    drained = drain;
    ++reply_closed;
    return true;
  }
};

struct Peer {
  ChatLoopbackPeer loopback;
  size_t uploaded{};
  unsigned submitted{}, closed{};
  bool disconnect{}, silent{}, stall_after_first{}, delivered{}, fail_open{};

  bool open() { return !fail_open; }
  bool send(std::span<const int16_t> pcm) {
    uploaded += pcm.size();
    return loopback.send(pcm);
  }
  bool submit() { ++submitted; return loopback.submit(); }
  ReplyBlock receive(std::span<int16_t> pcm) {
    if (disconnect) return {ReplyState::failed};
    if (silent || (stall_after_first && delivered)) return {ReplyState::pending};
    const auto block = loopback.receive(pcm);
    delivered |= block.state == ReplyState::samples;
    return block;
  }
  void close() { ++closed; loopback.close(); }
};

struct Turn {
  ChatControl control;
  Clock clock;
  Audio audio{control, clock};
  Peer peer;

  Turn() { control.start(); }
  void run() {
    run_chat_turn(control, audio, peer, clock);
    assert(peer.closed == 1);
  }
};
} // namespace

int main() {
  {
    Turn turn;
    turn.run();
    assert(turn.peer.submitted == 1 && turn.peer.uploaded == 384);
    assert(turn.audio.capture_closed == 1 && turn.audio.writes == 3 && turn.audio.drained);
    assert(turn.control.state.load() == ChatState::idle);
  }
  {
    Turn turn;
    turn.audio.release_after = 0;
    turn.run();
    assert(turn.peer.uploaded == chat_sample_rate * chat_capture_seconds);
    assert(turn.audio.writes == 63 && turn.audio.drained);
  }
  {
    Turn turn;
    turn.control.release();
    turn.run();
    assert(!turn.peer.submitted && !turn.audio.reads);
  }
  {
    Turn turn;
    turn.control.cancel();
    turn.control.release();
    turn.run();
    assert(!turn.peer.submitted && !turn.audio.reads);
    assert(turn.control.state.load() == ChatState::idle);
  }
  {
    Turn turn;
    turn.audio.cancelled_while_playing = true;
    turn.run();
    assert(turn.audio.writes == 1 && turn.audio.reply_closed == 1 && !turn.audio.drained);
    assert(turn.control.state.load() == ChatState::idle);
    turn.peer.closed = turn.audio.writes = 0;
    turn.audio.cancelled_while_playing = false;
    turn.audio.release_after = turn.audio.reads + 1;
    turn.control.start();
    turn.run();
    assert(turn.audio.writes == 1 && turn.audio.drained);
  }
  {
    Turn turn;
    turn.peer.silent = true;
    turn.run();
    assert(!turn.audio.writes && turn.clock.time == 10024000);
    assert(turn.control.state.load() == ChatState::failed);
  }
  {
    Turn turn;
    turn.peer.stall_after_first = true;
    turn.run();
    assert(turn.audio.writes == 1 && turn.clock.time == 2024000);
    assert(turn.audio.reply_closed == 1 && !turn.audio.drained);
    assert(turn.control.state.load() == ChatState::failed);
  }
  {
    Turn turn;
    turn.peer.disconnect = true;
    turn.run();
    assert(!turn.audio.writes && turn.control.state.load() == ChatState::failed);
  }
  {
    Turn turn;
    turn.audio.fail_capture = true;
    turn.run();
    assert(turn.audio.capture_closed == 1 && !turn.peer.submitted);
    assert(turn.control.state.load() == ChatState::failed);
  }
  {
    Turn turn;
    turn.audio.fail_write = true;
    turn.run();
    assert(turn.audio.reply_closed == 1 && !turn.audio.drained);
    assert(turn.control.state.load() == ChatState::failed);
  }
  {
    Turn turn;
    turn.peer.fail_open = true;
    turn.run();
    assert(!turn.audio.reads && !turn.audio.writes);
    assert(turn.control.state.load() == ChatState::failed);
  }
  {
    ChatLoopbackPeer peer;
    std::array<int16_t, chat_block_samples> block{};
    constexpr unsigned sent = chat_sample_rate / 2 + chat_block_samples;
    assert(peer.open());
    for (unsigned i = 0; i < sent; ++i) {
      const int16_t sample = i;
      assert(peer.send(std::span(&sample, 1)));
    }
    assert(peer.submit());
    for (unsigned i = chat_block_samples; i < sent;) {
      const auto reply = peer.receive(block);
      assert(reply.state == ReplyState::samples);
      assert(reply.samples > 0 && reply.samples <= sent - i);
      for (size_t k = 0; k < reply.samples; ++k) assert(block[k] == int16_t(i++));
    }
    assert(peer.receive(block).state == ReplyState::done);
    peer.close();
    assert(peer.open() && !peer.submit());
  }

  using namespace vp8_daily;
  for (bool network : {false, true}) {
    const auto icons = launcher_icons(network, true);
    unsigned hit_chat = 0;
    for (const auto &icon : icons) {
      if (icon.control == FocusControl::none) continue;
      FocusTouch touch;
      touch.observe(FocusPage::launcher, true, false, 0, 0, network, true);
      touch.observe(FocusPage::launcher, true, true, icon.x + focus_origin, icon.y + focus_origin, network, true);
      assert(touch.observe(FocusPage::launcher, true, false, 0, 0, network, true) == icon.control);
      hit_chat += icon.control == FocusControl::chat;
      for (const auto &other : icons) {
        if (&other == &icon || other.control == FocusControl::none) continue;
        const auto dx = icon.x - other.x, dy = icon.y - other.y;
        assert(dx*dx + dy*dy > (icon.hit_radius + other.hit_radius)*(icon.hit_radius + other.hit_radius));
      }
    }
    assert(hit_chat == 1);
  }
}
