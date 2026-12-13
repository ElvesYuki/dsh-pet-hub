#pragma once

#include "touch_gesture.h"

namespace vp8_daily {
constexpr unsigned expect_meal_index = 8, eat_meal_index = 9;
constexpr bool meal_clip(unsigned index) { return index == expect_meal_index || index == eat_meal_index; }

// Only a new physical tap feeds. A diagnostic wave keeps its original meaning.
constexpr Input meal_gesture(unsigned index, Input gesture) {
  if (!meal_clip(index) || gesture != Input::wave) return gesture;
  return index == expect_meal_index ? Input::feed_tap : Input::none;
}

template<class Play, class TakeInput>
Input play_meal(Play play, TakeInput take_input) {
  for (int attempt = 0; attempt < 2; ++attempt) {
    const bool ok = play(expect_meal_index);
    const auto input = take_input();
    if (input != Input::feed_tap && input != Input::none) return input;
    if (!ok) return Input::none;
    if (input == Input::feed_tap) {
      play(eat_meal_index);
      return take_input();
    }
  }
  return Input::none;
}
} // namespace vp8_daily
