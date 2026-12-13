#define PET_FEEDING 1
#include "feeding.h"
#include "focus_menu_ui.h"

#include <cassert>
#include <vector>

using namespace vp8_daily;

int main() {
  for (bool network : {false, true}) for (bool audio : {false, true}) {
    const auto icons = launcher_icons(network, audio);
    auto selection = FocusControl::pet;
    unsigned count = 0;
    for (const auto &icon : icons) {
      if (icon.control == FocusControl::none) continue;
      ++count;
      assert(selection == icon.control);
      selection = launcher_selection(selection, network, audio, FocusControl::next_icon);
      for (const auto &other : icons) {
        if (other.control == icon.control || other.control == FocusControl::none) continue;
        const int dx = other.x - icon.x, dy = other.y - icon.y;
        assert(dx * dx + dy * dy > 4 * LauncherIcon::radius * LauncherIcon::radius);
      }
    }
    assert(selection == FocusControl::pet && count == 3u + network + audio);
    const auto meal = icons[1];
    assert(menu_confirmation(FocusPage::launcher, meal.control) == FocusControl::meal);
    std::vector<uint16_t> pixels(focus_canvas * focus_canvas);
    FocusCanvas(pixels.data()).draw(FocusPage::launcher, 1500, false,
        network ? std::optional{true} : std::nullopt, audio ? std::optional{3} : std::nullopt, meal.control);
    assert(pixels[(meal.y - LauncherIcon::radius) * focus_canvas + meal.x] != 0);
    FocusTouch menu;
    const auto select = [&](bool down) {
      return menu.observe(FocusPage::launcher, true, down, meal.x + focus_origin, meal.y + focus_origin, network, audio);
    };
    assert(select(true) == FocusControl::none && select(false) == FocusControl::none);
    assert(select(true) == FocusControl::none && select(false) == FocusControl::meal);
  }

  TouchGesture gesture;
  const auto tap = [&](unsigned stage, bool down, int64_t time) {
    return meal_gesture(stage, gesture.observe(true, down, 200, 200, time));
  };
  assert(tap(expect_meal_index, false, 0) == Input::none);
  assert(tap(expect_meal_index, true, 10000) == Input::none);
  assert(tap(expect_meal_index, false, 60000) == Input::feed_tap);
  assert(tap(eat_meal_index, true, 80000) == Input::none && tap(eat_meal_index, false, 120000) == Input::none);
  assert(meal_gesture(0, Input::wave) == Input::wave);

  auto check = [](std::vector<Input> inputs, std::vector<unsigned> expected, Input outcome, int fail = -1) {
    std::vector<unsigned> played;
    unsigned consumed = 0;
    const auto result = play_meal([&](unsigned stage) {
      played.push_back(stage);
      return int(played.size()) != fail;
    }, [&] { return inputs.at(consumed++); });
    assert(consumed == inputs.size() && played == expected && result == outcome);
  };
  const auto wait = expect_meal_index, eat = eat_meal_index;
  using enum Input;
  check({none, none}, {wait, wait}, none);
  check({feed_tap, none}, {wait, eat}, none);
  check({none, feed_tap, none}, {wait, wait, eat}, none);
  check({control_ready}, {wait}, control_ready);
  check({feed_tap, control_ready}, {wait, eat}, control_ready);
  check({feed_tap, open_menu}, {wait, eat}, open_menu);
  check({wave}, {wait}, wave);
  check({feed_tap}, {wait}, none, 1);
  check({feed_tap, none}, {wait, eat}, none, 2);
}
