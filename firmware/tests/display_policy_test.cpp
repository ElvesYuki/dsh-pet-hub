// Production launcher profile, without the experimental chat shortcut.
#define PET_AQUARIUM 1
#define PET_AUDIO_CUES 1
#define PET_FEEDING 1
#include "aquarium.h"
#include "sleep_wake.h"
#include <cassert>
#include <vector>

using namespace vp8_daily;

int main() {
  static_assert(sleeping_brightness(10 * minute_us - 1) == 24);
  static_assert(sleeping_brightness(10 * minute_us) == 18);
  static_assert(sleeping_brightness(30 * minute_us - 1) == 18);
  static_assert(sleeping_brightness(30 * minute_us) == 12);
  DisplayProfile profile;
  assert(profile.valid() && profile.percent(-1) == 100);
  assert(profile.percent(1319) == 100 && profile.percent(1320) == 25);
  assert(profile.percent(0) == 25 && profile.percent(419) == 25 && profile.percent(420) == 100);
  assert(profile.tone(0) == ScreenTone{});
  auto custom = profile;
  custom.automatic = 0;
  custom.shift = DisplayMode::automatic;
  custom.dark = DisplayMode::on;
  assert(custom.percent(0) == 100 && custom.tone(0).warmth == 50 && custom.tone(0).dark);
  assert(!custom.tone(-1).warmth && custom.tone(-1).dark);
  custom.start = 12;
  custom.end = 14;
  assert(!custom.at_night(179) && custom.at_night(180) && !custom.at_night(210));
  custom.adjust_time(true, 1);
  custom.adjust_time(true, 1);
  assert(custom.start == 15);
  int saves = 0;
  const auto store = [&](DisplayProfile) { ++saves; return true; };
  assert(profile.commit(profile, store) && saves == 0);
  assert(!profile.commit(custom, [](DisplayProfile) {return false;}) && profile.day == 100 && profile.automatic);
  custom.end = custom.start;
  assert(!profile.commit(custom, store) && !saves);
  custom = profile;
  custom.day = 0;
  assert(!profile.commit(custom, store));
  custom.day = 50;
  assert(profile.commit(custom, store) && saves == 1 && profile.day == 50);
  for (int p = 1; p <= 100; ++p) {
    int last = 0;
    for (int base : {0,12,18,24,48,153}) {
      const auto level = scaled_brightness(base,p);
      assert(level >= last && level <= base && (p != 100 || level == base));
      last = level;
    }
  }
  static_assert(scaled_brightness(153, 50) == 77 && scaled_brightness(12, 25) == 3);
  BrightnessScale scale;
  scale.set(25, 500, false);
  assert(scale.value(500)==100 && scale.value(1000500)==63 && scale.value(2000500)==25);
  scale.set(75, 2000500, true);
  assert(scale.value(2000500)==75);
  ScreenFilter filter;
  std::vector<uint16_t> colors(65536);
  for (bool dark : {true,false}) for (int warmth=100;warmth>=0;--warmth) {
    filter.prepare({warmth,dark});
    auto channel=[&](int v,int knee,int weight) {
      if (dark && v>knee) v=knee+(v-knee)/2;
      return (v*(10000-weight*warmth)+5000)/10000;
    };
    for (int i=0;i<65536;++i) {
      const auto expected=(channel(i>>11,10,0)<<11)|(channel((i>>5)&63,21,21)<<5)|channel(i&31,10,58);
      assert(ScreenFilter::color(filter.active()?&filter:nullptr,__builtin_bswap16(i))==__builtin_bswap16(expected));
    }
  }
  for (auto tone : {ScreenTone{}, ScreenTone{100,false}, ScreenTone{0,true}, ScreenTone{50,true}, ScreenTone{}}) {
    filter.prepare(tone);
    for (int i = 0; i < 65536; ++i) colors[i] = i;
    filter.apply(colors.data(), colors.size());
    for (int i = 0; i < 65536; ++i) {
      int pixel = __builtin_bswap16(i), result = __builtin_bswap16(colors[i]);
      if (tone == ScreenTone{}) assert(result == pixel);
      assert((result>>11) <= (pixel>>11) && ((result>>5)&63) <= ((pixel>>5)&63) && (result&31) <= (pixel&31));
      if (!tone.dark) assert((result>>11) == (pixel>>11));
    }
    if (tone.warmth == 100) assert(__builtin_bswap16(colors.back()) == ((31<<11)|(50<<5)|13));
    if (tone.dark) assert(colors.back() != 65535);
  }
  MenuIdle idle{5000000000LL};
  assert(idle.brightness(idle.last + minute_us - 1, false, 153) == 153);
  assert(idle.brightness(idle.last + minute_us, false, 153) == 48);
  assert(idle.brightness(idle.last + 20 * minute_us, true, 153) == 153);
  assert(idle.brightness(idle.last + 500000, false, 153) == 153);

  DisplaySettings settings;
  int writes = 0;
  const auto save = [&](uint8_t) { ++writes; return true; };
  assert(!settings.off_due(24 * 60 * minute_us));
  assert(!settings.select(1, save) && !writes);
  assert(!settings.select(60, [](uint8_t) { return false; }) && !settings.minutes);
  for (auto t : {30, 60, 120, 0}) {
    assert(settings.select(t, save));
    assert(settings.select(t, save));
    assert(!settings.off_due(t * minute_us - 1));
    assert(settings.off_due(t * minute_us) == (t != 0));
  }
  assert(writes == 4);
  PanelPower power{153};
  int enabled = 0, disabled = 0, changes = 0;
  const auto toggle = [&](bool on) { ++(on ? enabled : disabled); return true; };
  const auto brightness = [&](uint8_t) { ++changes; return true; };
  for (auto value : {153, 24, 24, 18, 12}) assert(power.brightness(value, brightness));
  assert(changes == 3);
  SleepGuard guard;
  guard.begin(0);
  for (unsigned elapsed = 0; elapsed < 3600000; elapsed += 40) {
    assert(guard.advance(SleepStep::input, elapsed));
    assert(power.enable(false, toggle));
    assert(!guard.poll(elapsed + 39));
  }
  assert(!enabled && disabled == 1);
  assert(!power.enable(true, [](bool) { return false; }));
  assert(power.enable(true, toggle) && enabled == 1);
  assert(power.brightness(12, brightness) && changes == 4);
  assert(!power.enable(false, [](bool) { return false; }));
  assert(power.enable(true, toggle) && enabled == 2);
  assert(!power.brightness(153, [](uint8_t) { return false; }));
  assert(power.brightness(153, brightness) && changes == 5);

  static_assert(menu_parent(FocusPage::display) == FocusPage::settings);
  static_assert(menu_parent(FocusPage::volume) == FocusPage::settings);
  static_assert(menu_parent(FocusPage::settings) == FocusPage::launcher);
  static_assert(menu_parent(FocusPage::music) == FocusPage::launcher);
  for (bool network : {false, true}) for (bool audio : {false, true}) {
    for (auto page : {FocusPage::launcher, FocusPage::settings, FocusPage::display}) {
      const bool home = page == FocusPage::launcher;
      const auto icons = launcher_icons(network, audio, page);
      const int count = page == FocusPage::display ? 6 : home ? 5 + 2 * int(audio) : 2 + int(network) + int(audio);
      assert(icons[0].control == (home ? FocusControl::pet : page == FocusPage::display ? FocusControl::brightness : FocusControl::display));
      assert(icons[count].control == FocusControl::none);
      for (int i = 0; i < count; ++i) {
        const auto icon = icons[i];
        assert(icon.control != FocusControl::none);
        assert(menu_confirmation(page, icon.control) == icon.control);
        assert(launcher_selection(icon.control, network, audio, FocusControl::next_icon, page) ==
               icons[(i+1)%count].control);
        assert(launcher_selection(icon.control, network, audio, FocusControl::previous_icon, page) ==
               icons[(i+count-1)%count].control);
        FocusTouch gesture;
        gesture.observe(page, true, false, 0, 0, network, audio);
        gesture.observe(page, true, true, icon.x+33, icon.y+33, network, audio);
        assert(gesture.observe(page, true, false, 0, 0, network, audio) == icon.control);
        for (int j = 0; j < i; ++j) {
          const int x = icon.x - icons[j].x, y = icon.y - icons[j].y;
          assert(x*x + y*y > (icon.hit_radius + icons[j].hit_radius)*(icon.hit_radius + icons[j].hit_radius));
        }
      }
    }
  }
  FocusTouch swipe;
  const auto sub = FocusPage::settings;
  swipe.observe(sub, true, false, 0, 0, true, true);
  swipe.observe(sub, true, true, 177, 233, true, true);
  swipe.observe(sub, true, true, 105, 233, true, true);
  assert(swipe.observe(sub, true, false, 0, 0, true, true) == FocusControl::next_icon);
  swipe.observe(sub, true, true, 177, 233, true, true);
  assert(swipe.observe(sub, true, false, 0, 0, false, true) == FocusControl::none);
  const auto tap = [](FocusPage page, int x, int y) {
    FocusTouch touch;
    touch.observe(page, true, false, 0, 0, true, true);
    touch.observe(page, true, true, x + focus_origin, y + focus_origin, true, true);
    return touch.observe(page, true, false, 0, 0, true, true);
  };
  assert(tap(FocusPage::launcher, 263, 309) == FocusControl::settings);
  assert(tap(sub, 200, 102) == FocusControl::display);
  assert(tap(sub, 200, 298) == FocusControl::back);
  assert(tap(sub, 144, 200) == FocusControl::network);
  assert(tap(sub, 256, 200) == FocusControl::volume);
  assert(tap(FocusPage::display, 147, 296) == FocusControl::back);
  std::vector<uint16_t> frame(400*400 + 2, 0x1234);
  FocusCanvas canvas(frame.data()+1);
  for (auto page : {FocusPage::launcher, FocusPage::settings, FocusPage::display}) {
    const auto icons = launcher_icons(true, true, page);
    canvas.draw(page, 1500, true, true, 6, icons[0].control);
    for (int y=0; y<400; ++y) for (int x=0; x<400; ++x) {
      if (page != FocusPage::launcher && y < 45) continue;
      const bool hit = std::any_of(icons.begin(), icons.end(), [&](auto icon) {
        return icon.control != FocusControl::none && icon.contains(x, y);
      });
      assert((frame[1+y*400+x] != 0) == hit);
    }
  }
  for (int i = 0; i < 4; ++i) {
    const auto button = display_option(i);
    assert(tap(FocusPage::timeout, button.x+62, button.y+36) == display_choices[i]);
    canvas.draw(FocusPage::timeout, 0, false, true, 7, FocusControl::display, {}, off_minutes[i], i == 3);
    assert(frame.front() == 0x1234 && frame.back() == 0x1234);
    for (int y=0; y<400; ++y) for (int x=0; x<400; ++x)
      if (frame[1+y*400+x]) assert((x-200)*(x-200)+(y-200)*(y-200)<233*233);
  }

  DisplayEditor editor{profile};
  FocusTouch drag;
  drag.observe(FocusPage::brightness,true,false,0,0);
  drag.observe(FocusPage::brightness,true,true,233,279);
  assert(drag.captured_slider() == FocusControl::night_slider);
  drag.observe(FocusPage::brightness,true,true,450,180);
  editor.drag(drag.captured_slider(),417,1000);
  assert(editor.draft.night == 100 && profile.night == 25);
  assert(drag.observe(FocusPage::brightness,true,false,0,0) == FocusControl::night_slider);
  editor.step(1,2000);
  assert(editor.draft.night == 100);
  editor.drag(FocusControl::day_slider,-10,3000);
  assert(editor.draft.day == 1);
  editor.drag(FocusControl::warmth_slider,200,4000);
  assert(editor.draft.warmth == 50);
  assert(!editor.select(FocusPage::night_shift,FocusControl::back));
  editor.restore(profile);
  assert(editor.draft == profile && !editor.preview_until);
  editor.step(-1, 5000);
  assert(editor.draft.warmth == 49 && editor.draft.day == profile.day);
  editor.restore(profile);
  for (auto page : display_pages) {
    assert(menu_parent(page) == FocusPage::display);
    assert(tap(page,200,337) == FocusControl::back);
    canvas.draw(page,0,false,true,7,FocusControl::none,{},30,true,editor);
    assert(frame.front() == 0x1234 && frame.back() == 0x1234);
  }
  for (int i = 0; i < 3; ++i) {
    auto choice = tap(FocusPage::night_shift,96+i*104,122);
    editor.select(FocusPage::night_shift,choice);
    assert(editor.draft.shift == DisplayMode(i));
    editor.select(FocusPage::dark,tap(FocusPage::dark,96+i*104,180));
    assert(editor.draft.dark == DisplayMode(i));
  }
  editor.select(FocusPage::schedule,tap(FocusPage::schedule,200,90));
  assert(!editor.draft.automatic);
  editor.select(FocusPage::schedule,tap(FocusPage::schedule,315,160));
  assert(editor.draft.start == 89);
  editor.draft.end = 0;
  editor.select(FocusPage::schedule,tap(FocusPage::schedule,84,237));
  assert(editor.draft.end == 95);
  for (int i = 0; i < 1440; ++i)
    assert(profile.at_night(i) == (i >= 1320 || i < 420));
  for (auto ch : std::u32string_view(U"显示亮度日间夜览深色时段自动暖开始结束降关屏返回保存失败+−"))
    assert(focus_characters.find(ch) != std::u32string_view::npos);

  Aquarium tank;
  tank.feed(232, 232, AquariumTheme::reef);
  constexpr int side = Aquarium::side;
  std::vector<uint16_t> scene(side*side), moved(side*side);
  for (auto theme : {AquariumTheme::reef, AquariumTheme::jelly, AquariumTheme::hunt, AquariumTheme::whale}) {
    tank.draw(scene.data(), theme);
    tank.draw(moved.data(), theme, {-2, 2});
    assert(scene != moved);
    for (int i=0; i<side*side; ++i)
      assert((scene[i] == Aquarium::food_ink) == (moved[i] == Aquarium::food_ink));
  }
}
