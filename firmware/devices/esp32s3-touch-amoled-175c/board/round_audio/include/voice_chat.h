#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <span>

namespace round_audio {
enum class ChatState { idle, connecting, listening, waiting, speaking, failed };
enum class ChatInput { held, released, cancelled };
enum class ReplyState { pending, samples, done, failed };
struct ReplyBlock {
  ReplyState state;
  size_t samples{};
};

inline constexpr unsigned chat_sample_rate = 16000;
inline constexpr unsigned chat_block_samples = 128;
inline constexpr unsigned chat_capture_seconds = 60;

struct ChatControl {
  std::atomic<ChatInput> input{ChatInput::cancelled};
  std::atomic<ChatState> state{ChatState::idle};

  void start() {
    input.store(ChatInput::held);
    state.store(ChatState::connecting);
  }
  void release() {
    auto expected = ChatInput::held;
    input.compare_exchange_strong(expected, ChatInput::released);
  }
  void cancel() { input.store(ChatInput::cancelled); }
};

// The peer belongs to one turn. Its calls must be bounded and close must discard
// any in-flight reply. Audio and peer blocks are borrowed only for each call.
template <class Audio, class Peer, class Clock>
void run_chat_turn(ChatControl &control, Audio &audio, Peer &peer, Clock &clock) {
  using enum ChatInput;
  const auto cancelled_now = [&] { return control.input.load() == cancelled; };
  std::array<int16_t, chat_block_samples> pcm{};
  const auto run = [&] {
    if (control.input.load() != held) return true;
    if (!peer.open()) return false;
    if (control.input.load() != held) return true;
    if (!audio.begin_capture()) return false;
    control.state.store(ChatState::listening);
    const int64_t capture_until = clock.now() + int64_t(chat_capture_seconds) * 1000000;
    constexpr size_t capture_limit = chat_capture_seconds * chat_sample_rate;
    size_t captured = 0;
    bool ok = true;
    while (control.input.load() == held && captured < capture_limit && clock.now() < capture_until) {
      if (!audio.read_capture(pcm)) { ok = false; break; }
      if (cancelled_now()) break;
      if (!peer.send(pcm)) { ok = false; break; }
      captured += pcm.size();
    }
    ok = audio.finish_capture() && ok;
    if (cancelled_now()) return true;
    if (!ok) return false;
    if (!captured) return true;
    if (!peer.submit()) return false;

    control.state.store(ChatState::waiting);
    const int64_t playback_until = clock.now() + 90000000;
    int64_t next_block_until = clock.now() + 10000000;
    bool output_started = false;
    bool finished = false;
    while (!cancelled_now() && clock.now() < playback_until && clock.now() < next_block_until) {
      const auto block = peer.receive(pcm);
      if (block.state == ReplyState::done) { finished = output_started; break; }
      if (block.state == ReplyState::failed) break;
      if (block.state == ReplyState::pending) { clock.wait(); continue; }
      if (!block.samples || block.samples > pcm.size()) break;
      if (!output_started) {
        if (!audio.begin_reply(cancelled_now)) break;
        output_started = true;
      }
      if (cancelled_now() || !audio.write_reply(std::span(pcm).first(block.samples))) break;
      control.state.store(ChatState::speaking);
      next_block_until = clock.now() + 2000000;
    }
    const bool stopped = !output_started || audio.finish_reply(finished, cancelled_now);
    return (finished || cancelled_now()) && stopped;
  };
  const bool ok = run();
  peer.close();
  volatile int16_t *sample = pcm.data();
  for (size_t i = 0; i < pcm.size(); ++i) sample[i] = 0;
  control.state.store(ok || cancelled_now() ? ChatState::idle : ChatState::failed);
}

// Offline peer. Retains a short tail, then returns it through the same reply
// interface a transport adapter will use. No data is sent off the device.
class ChatLoopbackPeer {
 public:
  bool open() { return true; }
  bool send(std::span<const int16_t> samples) {
    for (const auto sample : samples) {
      tail_[written_ % tail_.size()] = sample;
      ++written_;
    }
    return true;
  }
  bool submit() {
    read_ = written_ - std::min(written_, tail_.size());
    return read_ < written_;
  }
  ReplyBlock receive(std::span<int16_t> output) {
    const auto count = std::min(output.size(), written_ - read_);
    for (size_t i = 0; i < count; ++i) output[i] = tail_[read_++ % tail_.size()];
    return {count ? ReplyState::samples : ReplyState::done, count};
  }
  void close() {
    volatile int16_t *tail = tail_.data();
    for (size_t i = 0; i < tail_.size(); ++i) tail[i] = 0;
    written_ = read_ = 0;
  }

 private:
  std::array<int16_t, chat_sample_rate / 2> tail_{};
  size_t written_{}, read_{};
};
} // namespace round_audio
