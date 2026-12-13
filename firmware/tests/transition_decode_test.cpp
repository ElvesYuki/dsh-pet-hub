#include "transition_decode.h"
#include <array>
#include <cassert>
#include <thread>

int main() {
  using Slot = vp8_daily::TransitionSlot<uint8_t>;
  Slot slot;
  std::array<uint8_t, Slot::capacity> scratch{};
  std::array<uint8_t, 13> clip{};
  const uint8_t *cursor = clip.data(), *end = cursor + clip.size();
  assert(!slot.claim(nullptr) && slot.claim(scratch.data()));
  assert(!slot.submit(cursor, end, 0)); // empty
  clip[0] = 2;
  assert(!slot.submit(cursor, end, 0)); // truncated
  clip[3] = 255;
  assert(!slot.submit(cursor, end, 0));
  clip[3] = 0;
  clip[0] = 1;
  assert(!slot.submit(cursor, end-2, 0));
  assert(cursor == clip.data());

  unsigned elapsed{};
  uint8_t pixel{};
  auto work = [&]() {
    int tick = 0;
    return slot.process([&](const uint8_t *data, unsigned n) {
      assert(n == 1);
      pixel = data[0];
      return &pixel;
    }, [&]() { return tick++; });
  };
  assert(!work());
  constexpr unsigned loops = 100;
  std::thread decoder([&] {
    for (unsigned i = 0; i < 241*loops; ++i) {
      while (slot.state() != Slot::State::pending) std::this_thread::yield();
      assert(work());
    }
  });
  for (unsigned i = 0; i < 241*loops; ++i) {
    const unsigned ordinal = i % 241;
    clip.back() = uint8_t(ordinal);
    cursor = clip.data();
    assert(slot.submit(cursor, end, ordinal) && cursor == end);
    while (slot.state() == Slot::State::pending) std::this_thread::yield();
    assert(!slot.result(ordinal+1, elapsed));
    assert(*slot.result(ordinal, elapsed) == ordinal && elapsed == 1);
  }
  decoder.join();

  // Caller cancels and immediately reuses its input, without reusing the slot.
  cursor = clip.data();
  assert(slot.submit(cursor, end, 0));
  clip.back() = 1;
  const auto *again = clip.data();
  assert(!slot.submit(again, end, 1) && !slot.claim(scratch.data()));
  assert(!slot.result(0, elapsed));
  assert(work() && *slot.result(0, elapsed) == 240);
  assert(!slot.claim(scratch.data()));
  slot.release();
  assert(slot.claim(scratch.data()) && !slot.result(0, elapsed));
  assert(slot.submit(again, end, 0));
  assert(slot.process([](auto, auto) -> uint8_t * { return nullptr; }, [] { return 0; }));
  assert(!slot.result(0, elapsed));
  slot.release();
}
