#pragma once

#include "focus_menu_ui.h"

#include <cmath>
#include <string_view>

namespace vp8_daily::aquarium_hunt {

// Hand-drawn pixel art. Each column is one pixel of the aquarium canvas.
inline constexpr std::string_view sponge[]{
  "..#####....#####....###..",
  ".#yyyyy####yyyyy####yyy#.",
  "#yYyyyyyyyyyyyyyyyyyyyyy#",
  "#yoyyyyyyyyyyyyyyoyyyoy#.",
  ".#yyy####yy####yyyyyyyy#.",
  ".#yy#wwww##wwww#yyyyoy#.",
  "#yyy#wwBw##wwBw#yyyyyyy#",
  "#yyy#wwkB##wwkB#yyyyyyy#",
  ".#yy#wwBB##wwBB#yyyyyyy#",
  ".#yyy####yy####yYYYyyy#.",
  "#yooyyyRRyyyyyYyyRYyyyy#",
  "#yyyyy#yyyyYYYYYyy#yyoy#",
  ".#yyyyy###yyyyy###yyyy#.",
  ".#yyyyyy#w#w#w##yyyyyy#.",
  "#yyyyoyy##p####yyyyyyyy#",
  "#yyyyyyyyyyyyyyyyyyyoy#.",
  ".#yYYYYyyyyyyyYYYYyyy#..",
  "..###################...",
  "..#wwwwwwwwrwwwwwwww#...",
  "..#ssswwwwwrrwwwwsss#...",
  "..#cccc#cccrrccc#ccc#...",
  "..#ccccccccccccccccc#...",
  "...#################....",
};

inline constexpr std::string_view star[]{
  "...........###..........",
  "..........#PPP#.........",
  "..........#PPPP#........",
  ".........#PPPPPP#.......",
  ".........#PPPPPP#.......",
  "........#PPPPPPPP#......",
  "........#PPwwPwwP#......",
  ".......#PPwwkwwkPP#.....",
  ".......#PPwwwPwwPP#.....",
  "......#PPPPRPPPRPPP#....",
  "......#PPPP#####PPP#....",
  ".....#PPPP#ppppp#PPP#...",
  ".....#PPPP#pppp#PPPP#...",
  "....#PPPPPP###PPPPPPP#..",
  "....#PPPPPPPPPPPPPPPP#..",
  "....#RPPPPPPPPPPPPPPR#..",
  "....#RPPPPPPkPPPPPPPR#..",
  "....#RRPPPPPPPPPPPPRR#..",
  "....#GGGGGGGGGGGGGGGG#..",
  "....#GGGvGGGGGGvGGGGG#..",
  "....#GGvvvGGGGvvvGGGG#..",
  ".....#GGvGGG#GGvGGGG#...",
  ".....#######.#######....",
};

constexpr uint16_t ink(char key) {
  switch (key) {
    case '#': return focus_rgb565(40, 27, 33);
    case 'k': return focus_rgb565(19, 28, 43);
    case 'y': return focus_rgb565(255, 220, 65);
    case 'Y': return focus_rgb565(255, 240, 134);
    case 'o': return focus_rgb565(204, 159, 45);
    case 'w': return focus_rgb565(255, 248, 229);
    case 's': return focus_rgb565(176, 202, 221);
    case 'B': return focus_rgb565(76, 192, 252);
    case 'P': return focus_rgb565(255, 148, 177);
    case 'R': return focus_rgb565(223, 94, 124);
    case 'p': return focus_rgb565(218, 104, 142);
    case 'r': return focus_rgb565(246, 75, 75);
    case 'c': return focus_rgb565(171, 107, 62);
    case 'G': return focus_rgb565(171, 228, 91);
    case 'v': return focus_rgb565(157, 80, 190);
    default: return 0;
  }
}

template<class Canvas, size_t Height>
void sprite(const Canvas &s, const std::string_view (&art)[Height], int x, int y, bool blink, int eyes) {
  for (size_t row = 0; row < Height; ++row) {
    for (size_t col = 0; col < art[row].size(); ++col) {
      char code = art[row][col];
      if (blink && int(row) >= eyes && int(row) <= eyes + 3 &&
          (code == 'w' || code == 'B' || code == 'k'))
        code = int(row) == eyes + 2 ? '#' : (eyes == 5 ? 'y' : 'P');
      if (const auto color = ink(code)) s.dot(x + int(col), y + int(row), color);
    }
  }
}

template<class Canvas>
void draw(const Canvas &s, float time) {
  const float chase = std::sin(time * 1.25f);
  const int stride = int(3 * std::sin(time * 8.f));
  const int lift = std::abs(stride);
  const int sx = 83 + int(chase * 9), sy = 84 - lift;
  const int px = 42 + int(std::sin(time * 1.25f - .45f) * 10), py = 93 - (3 - lift);
  const int hand = 5 + int(4 * std::sin(time * 3.f));
  const int rim_x = sx + 43, rim_y = sy + 5 - hand;
  constexpr auto net = focus_rgb565(118, 230, 215), mesh = focus_rgb565(38, 104, 113);
  constexpr auto rod = focus_rgb565(199, 151, 99), halo = focus_rgb565(12, 39, 48);
  const int fingers = sx + 31, fist_y = sy + 14 - hand;

  s.trace(fingers, fist_y, {{-1, 2}, {rim_x - fingers - 2, rim_y - fist_y + 2}}, {rod, halo});
  s.trace(rim_x, rim_y, {{-8, 0}, {-5, 5}, {1, 7}, {6, 4}, {8, 0}}, {net, halo});
  s.trace(rim_x, rim_y, {{-5, -1}, {-1, 5}, {1, 6}, {4, 0}}, {mesh, halo});
  s.trace(rim_x, rim_y, {{-8, 0}, {-5, -3}, {2, -4}, {8, -1}, {5, 2}, {-1, 3}, {-8, 0}}, {net, halo});

  s.trace(sx, sy, {{3, 19}, {-4, 23}, {-6, 20 - stride}}, {ink('y'), ink('#')});
  s.trace(sx, sy, {{19, 19}, {25, 17}, {31, 14 - hand}, {32, 14 - hand}}, {ink('y'), ink('#')});
  for (int leg : {-1, 1}) {
    const int foot = leg * stride, at = 11 + leg * 5;
    s.trace(sx, sy, {{at, 21}, {at, 24}, {at + foot, 28 - std::abs(foot)}}, {ink('y'), ink('#')});
    s.trace(sx, sy, {{at + foot, 28 - std::abs(foot)}, {at + foot + 3, 28 - std::abs(foot)}}, {ink('w'), ink('#')});
  }

  s.trace(px, py, {{6, 14}, {1, 15}, {-4, 11 + stride}, {-6, 10 + stride}}, {ink('P'), ink('R')});
  s.trace(px, py, {{19, 13}, {23, 14}, {28, 9 - stride}, {30, 9 - stride}}, {ink('P'), ink('R')});
  for (int leg : {-1, 1}) {
    const int foot = leg * stride, at = 13 + leg * 4;
    s.trace(px, py, {{at, 21}, {at + foot, 25 - std::abs(foot)}, {at + foot + leg * 2, 25 - std::abs(foot)}},
            {ink('P'), ink('R')});
  }
  sprite(s, sponge, sx, sy, std::fmod(time + 1.f, 3.6f) < .16f, 5);
  sprite(s, star, px, py, std::fmod(time + 2.f, 4.1f) < .16f, 6);
}

} // namespace vp8_daily::aquarium_hunt
