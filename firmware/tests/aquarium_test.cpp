#define PET_AQUARIUM 1
#define PET_AUDIO_CUES 1
#define PET_CHAT_PREVIEW 1
#define PET_FEEDING 1
#include "aquarium.h"

#include <cassert>
#include <cstdio>
#include <vector>

int main(int argc, char **argv) {
  using namespace vp8_daily;
  constexpr auto none = FocusControl::none;
  AquariumTouch touch;
  using Event = AquariumTouch::Event;
  const auto observe = [&](int64_t time, bool pressed, int x, int y, bool selecting = false, bool valid = true) {
    return touch.observe(time, valid, pressed, x, y, selecting);
  };
  assert(observe(0, true, 200, 110) == Event::none); // The opening press does not feed.
  assert(observe(10000, false, 0, 0) == Event::none);
  assert(observe(20000, true, 160, 140) == Event::none);
  assert(observe(40000, false, 0, 0) == Event::feed);
  assert(touch.x() == 160 && touch.y() == 140);
  assert(observe(60000, true, 200, 110) == Event::none && observe(70000, true, 240, 110) == Event::none);
  assert(observe(80000, false, 0, 0) == Event::none);
  assert(observe(90000, true, 200, 110) == Event::none && observe(100000, true, 0, 0, false, false) == Event::none);
  assert(observe(110000, false, 0, 0) == Event::none);
  assert(observe(120000, true, 0, 0) == Event::none && observe(130000, false, 0, 0) == Event::none);
  assert(observe(200000, true, 223, 219) == Event::none);
  assert(observe(849999, true, 229, 219) == Event::none);
  assert(observe(850000, true, 229, 219) == Event::open_picker);
  assert(observe(910000, true, 150, 219, true) == Event::none);
  assert(observe(970000, false, 0, 0, true) == Event::next);
  assert(observe(1000000, true, 223, 219, true) == Event::none);
  assert(observe(1050000, true, 152, 231, true) == Event::none);
  assert(touch.drag() == -23);
  assert(observe(1100000, false, 0, 0, true) == Event::next);
  assert(touch.drag() == 0 && touch.swipe_offset() == -23);
  assert(observe(1200000, true, 223, 219, true) == Event::none);
  assert(observe(1250000, true, 301, 233, true) == Event::none);
  assert(observe(1300000, false, 0, 0, true) == Event::previous);
  assert(observe(1400000, true, 223, 219, true) == Event::none);
  assert(observe(1420000, true, 231, 219, true) == Event::none && !touch.drag());
  assert(observe(1430000, false, 0, 0, true) == Event::confirm);
  assert(observe(1500000, true, 42, 219, true) == Event::none);
  assert(observe(1540000, false, 0, 0, true) == Event::none);  // Outside the preview.
  assert(observe(1600000, true, 223, 219, true) == Event::none);
  assert(observe(1650000, true, 197, 220, true) == Event::none);
  assert(observe(1670000, false, 0, 0, true) == Event::next);
  assert(observe(1700000, true, 223, 219, true) == Event::none);
  assert(observe(1750000, true, 185, 219, true) == Event::none);
  assert(observe(1760000, true, 0, 0, true, false) == Event::none);
  assert(observe(1800000, false, 0, 0, true) == Event::next);
  for (int dir:{-1,1}) {
    const auto t=3000000+dir*600000;
    observe(t,true,230,220,true);
    observe(t+240000,true,230+dir*55,259,true);
    observe(t+270000,true,230+dir*39,258,true);
    assert(observe(t+310000,false,0,0,true)==(dir<0?Event::next:Event::previous));
    observe(t+400000,true,230,220,true);
    observe(t+440000,true,230+dir*50,220,true);
    observe(t+470000,true,230+dir*5,220,true);
    assert(observe(t+500000,false,0,0,true)==Event::settle);
    observe(t+600000,true,230,220,true);
    assert(observe(t+670000,true,0,0,true,false)==Event::settle);
    assert(observe(t+710000,false,0,0,true)==Event::none);
  }

  AquariumSelection selection;
  constexpr auto zoom = AquariumSelection::motion_us;
  selection.begin(0);
  assert(selection.view(0, 0).side == Aquarium::side);
  assert(selection.view(zoom / 2, 0).side < Aquarium::side);
  assert(selection.view(zoom, 0).side == AquariumSelection::preview_side);
  assert(selection.view(zoom, 36).shift == 12);
  selection.settle(-1, 36, zoom);
  assert(selection.shown() == AquariumTheme::reef && selection.view(zoom, 0).shift == 12);
  assert(selection.view(2 * zoom, 0).shift == 0);
  selection.settle(1, -44, 2 * zoom);
  assert(selection.shown() == AquariumTheme::jelly);
  assert(selection.view(2 * zoom, 0).shift == AquariumSelection::card_pitch - 44);
  assert(selection.view(3 * zoom, 0).shift == 0);
  selection.cancel(3 * zoom);
  assert(!selection.open() && selection.shown() == AquariumTheme::reef);
  assert(selection.view(4 * zoom, 0).side == Aquarium::side);
  selection.begin(4 * zoom);
  selection.settle(1, -44, 5 * zoom);
  assert(selection.confirm(6 * zoom) && selection.shown() == AquariumTheme::jelly);
  selection.begin(7 * zoom);
  assert(!selection.confirm(8 * zoom));
  AquariumSelection end(AquariumTheme::whale);
  end.begin(0);
  end.settle(1, -44, zoom);
  assert(end.shown() == AquariumTheme::whale && end.view(zoom, 0).shift == -14);
  AquariumSelection quick;
  quick.begin(0);
  const auto before_cancel = quick.view(zoom / 2, 0);
  quick.cancel(zoom / 2);
  assert(quick.view(zoom / 2, 0).side == before_cancel.side);

  constexpr auto icons = launcher_icons(true, true);
  constexpr unsigned visible = 8;
  static_assert(icons[visible].control == none);
  for (unsigned i = 0; i < visible; ++i) {
    assert(icons[i].control != none);
    assert(launcher_selection(icons[i].control, true, true, FocusControl::next_icon) ==
           icons[(i + 1) % visible].control);
    for (unsigned j = i + 1; j < visible; ++j) {
      const int dx = icons[i].x - icons[j].x, dy = icons[i].y - icons[j].y;
      const int distance = icons[i].hit_radius + icons[j].hit_radius;
      assert(dx * dx + dy * dy >= distance * distance);
    }
  }
  assert(std::any_of(icons.begin(), icons.end(), [](auto icon) { return icon.control == FocusControl::toys; }));

  for (auto item : {FocusControl::chat, FocusControl::settings})
    assert(std::any_of(icons.begin(), icons.end(), [&](auto icon) { return icon.control == item; }));
  const auto sub = launcher_icons(true, true, FocusPage::settings);
  assert(sub[0].control == FocusControl::display);
  for (float dt:{.033f,.066f,.12f}) for (int sign:{-1,1}) {
    for (float duration:{.36f,.60f}) {
      Aquarium::Fish swimmer{78,50,sign};
      swimmer.swim(78-.25f*sign,50,18,dt,duration);
      assert(swimmer.x==78 && swimmer.facing==sign && swimmer.turn==0);
      bool seen_front=false, advanced=false;
      for (int tick=0;tick<40;++tick) {
        const float before=swimmer.x;
        swimmer.swim(before-sign*.8f,50,18,dt,duration);
        seen_front |= swimmer.turn>=.65f;
        if (before!=swimmer.x) {
          assert(seen_front && swimmer.facing==-sign && swimmer.turn==0);
          assert((swimmer.x-before)*swimmer.facing>0);
          advanced=true;
        }
      }
      assert(advanced);
      // A new target during the pivot must not cause a backwards step.
      for (int tick=0;tick<1000;++tick) {
        const float before=swimmer.x;
        const bool pellet=tick%75<18;
        swimmer.swim(pellet ? 38.f : 78+33*std::sin(tick*dt*.38f),pellet ? 108 : 40,
                     pellet ? 35 : 18,dt,duration);
        assert(swimmer.turn>=0 && swimmer.turn<=1);
        assert((swimmer.x-before)*swimmer.facing>=0);
        if (swimmer.turn>0) assert(before==swimmer.x);
      }
    }
  }
  Aquarium fish, unfed;
  constexpr uint16_t guard = 0xac5e;
  constexpr int side = Aquarium::side, panel = Aquarium::panel_side;
  std::vector<uint16_t> pixels(side * side + 2, guard), ordinary(pixels.size()), expanded(panel * 4 + 2, guard);
  for (int theme=0;theme<aquarium_theme_count;++theme) {
    Aquarium live;
    AquariumSelection view{AquariumTheme(theme)};
    Aquarium::Damage damage;
    std::vector<uint16_t> scene(side*side), scratch(scene), previous(scene);
    std::vector<uint16_t> full(panel*panel), retained(full.size(),guard);
    auto segmented=retained;
    {
      Aquarium moving;
      AquariumSelection sel{AquariumTheme(theme)};
      sel.begin(0);
      std::vector<uint16_t> tiles(Aquarium::Preview::bytes/2+2,guard), copy(scene);
      Aquarium::Preview cache{tiles.data()+1};
      moving.draw_selection(scene.data(),scratch.data(),sel,200000,-48,&cache);
      moving.draw_selection(copy.data(),scratch.data(),sel,200000,-48);
      assert(scene==copy);
      moving.step(.09f);
      moving.draw_selection(copy.data(),scratch.data(),sel,299999,-48,&cache);
      assert(scene==copy);
      moving.draw_selection(scene.data(),scratch.data(),sel,300000,-48,&cache);
      moving.draw_selection(copy.data(),scratch.data(),sel,300000,-48);
      assert(scene==copy && cache.until[theme]==400000);
      // Compare cached crops with the uncached renderer through edge resistance,
      // partial neighbours and both directions, without advancing the scene.
      for (int drag=-120;drag<=120;drag+=3) {
        moving.draw_selection(scene.data(),scratch.data(),sel,310000,drag,&cache);
        moving.draw_selection(copy.data(),scratch.data(),sel,310000,drag);
        assert(scene==copy);
        ScreenFilter filter;
        filter.prepare({85,true});
        auto expected=full;
        const auto ref=moving.draw_selection(copy.data(),scratch.data(),sel,310000,drag);
        Aquarium::expand_rows(expected.data(),copy.data(),0,panel,0,panel,&filter);
        ref.paint(expected.data(),0,panel,0,panel,copy.data(),&filter);
        std::fill(scene.begin(),scene.end(),guard);
        const auto direct=moving.draw_selection(scene.data(),scratch.data(),sel,310000,drag,&cache,true);
        assert(direct.canvas && direct.count==ref.count);
        for (int y=direct.top;y<direct.bottom;y+=20) {
          const int rows=std::min(20,direct.bottom-y);
          auto *out=full.data()+y*panel;
          direct.compose_rows(y,rows);
          Aquarium::expand_rows(out,scene.data(),y,rows,0,panel,&filter);
          direct.paint(out,y,rows,0,panel,scene.data(),&filter);
        }
        assert(full==expected);
      }
      assert(tiles.front()==guard && tiles.back()==guard);
    }
    unsigned partial=0;
    int64_t sent=0,boxed=0;
    std::vector<uint16_t> stripe(panel*20+2,guard);
    int last_x=0;
    bool single_step=false;
    for (int i=0;i<360;++i) {
      const auto now=i*Aquarium::frame_us;
      if (i==8) live.feed(110,200,view.shown());
      if (i==36) view.begin(now);
      if (i==56 || i==76 || i==96) view.settle(1,-44,now);
      if (i==116) view.confirm(now);
      if (i==175) view.begin(now);
      if (i==198) view.settle(-1,44,now);
      if (i==216) view.cancel(now);
      live.step(Aquarium::frame_us/1e6f);
      auto rims=live.draw_selection(scene.data(),scratch.data(),view,now,i==55 ? -36 : 0);
      if (i<36 && i && std::abs(rims.actors[0].x-last_x)==1) single_step=true;
      last_x=rims.actors[0].x;
      Aquarium::expand_rows(full.data(),scene.data(),0,panel);
      rims.paint(full.data(),0,panel);
      if (i%7==0 || i==55) {
        ScreenFilter filter;
        filter.prepare({i%2 ? 100 : 50,i%3!=0});
        auto expected=full;
        filter.apply(expected.data(),panel*panel);
        for (int y=0;y<panel;y+=20) {
          const int rows=std::min(20,panel-y), left=i%6, width=panel-2*left;
          auto *out=stripe.data()+1;
          Aquarium::expand_rows(out,scene.data(),y,rows,left,width,&filter);
          rims.paint(out,y,rows,left,width,scene.data(),&filter);
          for (int j=0;j<rows;++j)
            assert(std::equal(out+j*width,out+(j+1)*width,expected.data()+(y+j)*panel+left));
        }
        std::fill(stripe.begin(),stripe.end(),guard);
      }
      damage.update(rims,scene.data(),previous.data());
      assert(previous==scene);
      if (!i) segmented=full;
      else {
        int bottom=0;
        for (const auto &w:damage.windows) {
          if (w.empty()) continue;
          assert(w.top>=bottom && w.bottom<=panel && w.left>=0 && w.right<=panel);
          assert(!((w.left|w.right|w.top|w.bottom)&1));
          bottom=w.bottom;
          const int span=w.right-w.left;
          sent+=span*(w.bottom-w.top);
          for (int y=w.top;y<w.bottom;y+=20) {
            const int rows=std::min(20,w.bottom-y);
            auto *out=stripe.data()+1;
            Aquarium::expand_rows(out,scene.data(),y,rows,w.left,span);
            rims.paint(out,y,rows,w.left,span);
            for (int j=0;j<rows;++j)
              std::copy_n(out+j*span,span,segmented.data()+(y+j)*panel+w.left);
          }
        }
        assert(segmented==full);
        if (!rims.empty()) boxed+=(rims.right-rims.left)*(rims.bottom-rims.top);
      }
      if (rims.empty()) { assert(full==retained); continue; }
      assert(rims.top>=0 && rims.bottom<=panel && rims.left>=0 && rims.right<=panel);
      assert(!((rims.top|rims.bottom|rims.left|rims.right)&1));
      const int width=rims.right-rims.left;
      partial+=width<panel;
      for (int row=rims.top;row<rims.bottom;row+=20) {
        auto *out=stripe.data()+1;
        const int rows=std::min(20,rims.bottom-row);
        out[width*rows]=guard;
        Aquarium::expand_rows(out,scene.data(),row,rows,rims.left,width);
        rims.paint(out,row,rows,rims.left,width);
        assert(stripe.front()==guard && out[width*rows]==guard);
        for (int j=0;j<rows;++j)
          std::copy_n(out+j*width,width,retained.data()+panel*(row+j)+rims.left);
      }
      assert(full==retained);
    }
    assert(partial>0 && single_step && sent<boxed);
  }
  auto *frame = pixels.data() + 1;
  const auto texel = [&](int x, int y) { return frame[y * side + x]; };
  fish.draw(frame, AquariumTheme::reef);
  assert(texel(0, 0) == 0 && texel(77, 10) != 0);
  fish.feed(148, 112, AquariumTheme::reef);
  fish.feed(270, 115, AquariumTheme::reef); // A rapid repeat does not move the current pellet.
  fish.draw(frame, AquariumTheme::reef);
  assert(texel(49, 37) == Aquarium::food_ink);
  for (int i = 0; i < 18; ++i) { fish.step(.066f); unfed.step(.066f); }
  fish.draw(frame, AquariumTheme::reef);
  unfed.draw(ordinary.data() + 1, AquariumTheme::reef);
  assert(!std::equal(frame, frame + side * side, ordinary.data() + 1));
  for (int i = 0; i < 65; ++i) fish.step(.066f);
  fish.draw(frame, AquariumTheme::reef);
  for (int y = 0; y < side; ++y) for (int x = 0; x < side; ++x) {
    const int dx = x - side / 2, dy = y - side / 2;
    if (dx * dx + dy * dy > Aquarium::radius * Aquarium::radius) assert(texel(x, y) == 0);
    assert(texel(x, y) != Aquarium::food_ink);
  }
  for (const auto theme : {AquariumTheme::jelly, AquariumTheme::hunt, AquariumTheme::whale}) {
    fish.draw(ordinary.data() + 1, theme);
    assert(!std::equal(frame, frame + side * side, ordinary.data() + 1));
    std::copy_n(ordinary.data() + 1, side * side, frame);
  }
  const auto whale_ink = focus_rgb565(74, 190, 255);
  assert(std::count(frame, frame + side * side, whale_ink) > 100);
  fish.draw(ordinary.data() + 1, AquariumTheme::jelly);
  assert(std::count(ordinary.data()+1, ordinary.data()+1+side*side, whale_ink)==0);
  Aquarium actor;
  actor.draw(frame, AquariumTheme::hunt);
  assert(std::count(frame, frame + side * side, aquarium_hunt::ink('y')) > 100);
  assert(std::count(frame, frame + side * side, aquarium_hunt::ink('P')) > 100);
  assert(std::count(frame, frame + side * side, aquarium_hunt::ink('G')) > 30);
  actor.step(.12f);
  actor.draw(ordinary.data() + 1, AquariumTheme::hunt);
  assert(!std::equal(frame + side * 84, frame + side * 123, ordinary.data() + 1 + side * 84));
  AquariumSelection carousel(AquariumTheme::hunt);
  carousel.begin(0);
  actor.draw_selection(frame, ordinary.data() + 1, carousel, zoom, 0);
  assert(texel(78, 25) == 0 && texel(78, 50) != 0);  // Scaled center scene.
  assert(texel(76, 16) == 0 && texel(82, 137) != 0);  // Dots, with no theme letters above.
  assert(texel(5, 78) != 0 && texel(150, 78) != 0);  // Both neighbors peek in.
  assert(ordinary.front() == 0 && ordinary.back() == 0);
  // A flood starting inside the selected tank must never reach its exterior,
  // including intermediate zoom sizes and a partially dragged card.
  constexpr auto rim=focus_rgb565(67,139,154);
  for (int theme=0;theme<aquarium_theme_count;++theme) {
    AquariumSelection preview{AquariumTheme(theme)};
    preview.begin(0);
    int last=0;
    for (int t=0;t<=zoom;t+=1000) {
      const auto view=preview.view(t,0);
      if (!view.hints || view.side==last) continue;
      last=view.side;
      for (int drag:{-10,0,10}) {
        const auto rings=actor.draw_selection(frame,ordinary.data()+1,preview,t,drag);
        const int cx=233+3*preview.view(t,drag).shift, cy=233;
        std::vector<uint16_t> full(panel*panel), strips(panel*panel+2,guard);
        Aquarium::expand_rows(full.data(),frame,0,panel);
        rings.paint(full.data(),0,panel);
        for (int y=0;y<panel;y+=20) {
          const int rows=std::min(20,panel-y);
          auto *dst=strips.data()+1+y*panel;
          Aquarium::expand_rows(dst,frame,y,rows);
          rings.paint(dst,y,rows);
        }
        assert(strips.front()==guard && strips.back()==guard);
        assert(std::equal(full.begin(),full.end(),strips.begin()+1));
        assert(rings.r>=151 && rings.r<=160);
        const int r=rings.r;
        // Compare the outer curve at all four poles. It fades at r and
        // bends away from the tangent within 14 pixels.
        for (int dx=0;dx<=20;++dx) {
          auto shade=full[(cy-r)*panel+cx+dx];
          assert(shade==full[(cy+r)*panel+cx-dx]);
          assert(shade==full[(cy+dx)*panel+cx+r]);
          if (dx==0) assert(shade && shade!=rim);
          if (dx>=14) assert(!shade);
        }
        std::vector<unsigned char> seen(panel*panel);
        std::vector<int> queue{cy*panel+cx};
        seen[queue[0]]=1;
        for (size_t k=0;k<queue.size();++k) {
          const int at=queue[k];
          const int dx=at%panel-cx, dy=at/panel-cy;
          assert(dx*dx+dy*dy<r*r);
          for (int delta:{-1,1,-panel,panel}) {
            const int next=at+delta;
            if (seen[next] || full[next]==rim) continue;
            seen[next]=1;
            queue.push_back(next);
          }
        }
        assert(queue.size()>67000);
      }
    }
    assert(last==AquariumSelection::preview_side);
  }
  std::fill_n(frame, side * side, uint16_t{});
  frame[side * side - 1] = 0x1234;
  Aquarium::expand_rows(expanded.data()+1, frame, panel-4, 4);
  assert(expanded.front()==guard && expanded.back()==guard);
  assert(expanded[panel*4] == 0x1234 && expanded[panel*4-2] == 0);
  assert(pixels.front() == guard && pixels.back() == guard);

  for (int i=0;i<side*side;++i) frame[i]=i;
  for (int y=0;y<=panel-4;++y) {
    Aquarium::expand_rows(expanded.data()+1,frame,y,4);
    for (int i=0;i<4*panel;++i)
      assert(expanded[i+1]==frame[(y+i/panel+1)/3*side+(i%panel+1)/3]);
  }
  if (argc != 3) return 0;
  // Emit the same RGB565 frames as the firmware for a local visual review.
  auto *hunt = std::fopen(argv[1], "wb"), *picker = std::fopen(argv[2], "wb");
  assert(hunt && picker);
  std::vector<uint16_t> panel_pixels(panel*panel);
  const auto write = [&](FILE *output,Aquarium::Rims rims={}) {
    Aquarium::expand_rows(panel_pixels.data(), frame, 0, panel);
    rims.paint(panel_pixels.data(),0,panel);
    assert(std::fwrite(panel_pixels.data(), sizeof(*frame), panel_pixels.size(), output) == panel_pixels.size());
  };
  fish = {};
  carousel = AquariumSelection(AquariumTheme::jelly);
  for (int i = 0; i < 135; ++i) {
    const int64_t now = i * 33000LL;
    if (i == 18) carousel.begin(now);
    if (i == 48 || i == 85) carousel.settle(1, -54, now);
    if (i == 104) carousel.confirm(now);
    int drag = 0;
    if (i >= 39 && i < 48) drag = (39 - i) * 6;
    if (i >= 76 && i < 85) drag = (76 - i) * 6;
    fish.draw(frame, AquariumTheme::hunt);
    write(hunt);
    write(picker,fish.draw_selection(frame, ordinary.data() + 1, carousel, now, drag));
    fish.step(.033f);
  }
  assert(std::fclose(hunt) == 0 && std::fclose(picker) == 0);
}
