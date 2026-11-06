#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

#include "CoverBandFont.h"
#include "clock_band.h"

// FW-05: the cover band's side items as the ULP copies them, CLOCK_SIDE_ROWS x
// CLOCK_SIDE_BYTES, 1 = ink (white on the band), leftmost pixel in the MSB.
namespace cover_band_sides {

constexpr int IMAGE_BYTES = CLOCK_SIDE_ROWS * CLOCK_SIDE_BYTES;
constexpr int WIDTH = CLOCK_SIDE_BYTES * 8;
constexpr int EDGE_PX = 4;  // air to the display edge
// dip-7cg.62: each item is its icon over its number, both centred on one
// column, so the number has room for its % sign ("100%" is 59 px of the 72).
// Icons are centred in the top ICON_ROWS; the number's 17 rows sit below.
constexpr int ICON_ROWS = 15;  // the tallest icon, the goal ring
constexpr int NUMBER_TOP = ICON_ROWS + 4;
static_assert(NUMBER_TOP + cover_band_font::ROWS <= CLOCK_SIDE_ROWS, "the number fits under the icon");
// The column centres, the widest number ("100%") EDGE_PX from the display edge.
constexpr int WIDEST_PX =
    3 * cover_band_font::GLYPHS[1].width + cover_band_font::GLYPHS[cover_band_font::PERCENT].width;
constexpr int LEFT_CENTRE = EDGE_PX + WIDEST_PX / 2;
constexpr int RIGHT_CENTRE = WIDTH - EDGE_PX - (WIDEST_PX + 1) / 2;  // odd widths round left
// An open book, pages dipping to the spine, two lines of text on each.
constexpr int BOOK_W = 19;
constexpr int BOOK_H = 13;
constexpr const char* BOOK[BOOK_H] = {
    "#####.........#####",  //
    "#######.....#######",  //
    "##...####.####...##",  //
    "##.....#####.....##",  //
    "##.......#.......##",  //
    "##.####..#..####.##",  //
    "##.......#.......##",  //
    "##.####..#..####.##",  //
    "##.......#.......##",  //
    "##.......#.......##",  //
    "#####....#....#####",  //
    "#######.###.#######",  //
    "###################",  //
};
// A battery: a 2 px outline, a nub, and a fill inside 1 px of air.
constexpr int BATTERY_BODY_W = 21;
constexpr int BATTERY_H = 12;
constexpr int BATTERY_W = BATTERY_BODY_W + 2;
constexpr int BATTERY_FILL_W = BATTERY_BODY_W - 6;

namespace detail {
inline void set(const int x, const int y, uint8_t out[IMAGE_BYTES]) {
  if (x >= 0 && x < WIDTH && y >= 0 && y < CLOCK_SIDE_ROWS)
    out[y * CLOCK_SIDE_BYTES + x / 8] |= static_cast<uint8_t>(0x80 >> (x % 8));
}

inline void fill(const int x0, const int y0, const int w, const int h, uint8_t out[IMAGE_BYTES]) {
  for (int y = y0; y < y0 + h; ++y)
    for (int x = x0; x < x0 + w; ++x) set(x, y, out);
}

// A 2 px outline.
inline void frame(const int x0, const int y0, const int w, const int h, uint8_t out[IMAGE_BYTES]) {
  fill(x0, y0, w, 2, out);
  fill(x0, y0 + h - 2, w, 2, out);
  fill(x0, y0, 2, h, out);
  fill(x0 + w - 2, y0, 2, h, out);
}

inline void blit(const cover_band_font::Glyph& glyph, const int x0, uint8_t out[IMAGE_BYTES]) {
  for (int y = 0; y < cover_band_font::ROWS; ++y) {
    for (int x = 0; x < glyph.width; ++x) {
      if ((glyph.bits[y * glyph.rowBytes + x / 8] >> (7 - x % 8)) & 1) set(x0 + x, NUMBER_TOP + y, out);
    }
  }
}

// The digits of value (0 to 100), then a % sign if asked, on the number's
// rows; their width when out is null.
inline int digits(const int value, const bool percentSign, int x, uint8_t* out) {
  int glyphs[4];
  int count = 0;
  if (value >= 100) glyphs[count++] = 1;
  if (value >= 10) glyphs[count++] = value / 10 % 10;
  glyphs[count++] = value % 10;
  if (percentSign) glyphs[count++] = cover_band_font::PERCENT;
  const int start = x;
  for (int i = 0; i < count; ++i) {
    if (out) blit(cover_band_font::GLYPHS[glyphs[i]], x, out);
    x += cover_band_font::GLYPHS[glyphs[i]].width;
  }
  return x - start;
}

// The number centred on a column.
inline void numberAt(const int value, const bool percentSign, const int centre, uint8_t out[IMAGE_BYTES]) {
  digits(value, percentSign, centre - digits(value, percentSign, 0, nullptr) / 2, out);
}

// An icon's top row, centred in the icon rows.
constexpr int iconTop(const int h) { return (ICON_ROWS - h) / 2; }

inline void pixels(const char* const* rows, const int h, const int x0, const int y0, uint8_t out[IMAGE_BYTES]) {
  for (int y = 0; y < h; ++y)
    for (int x = 0; rows[y][x]; ++x)
      if (rows[y][x] == '#') set(x0 + x, y0 + y, out);
}

// While charging the battery shows this bolt in place of its fill; the number
// beside it still gives the level.
constexpr int BOLT_W = 6;
constexpr int BOLT_H = 8;
constexpr const char* BOLT[BOLT_H] = {"...###", "..###.", ".###..", "######", "..###.", ".###..", "###...", "##...."};

inline void batteryIcon(const int x0, const int y0, const int percent, const bool charging, uint8_t out[IMAGE_BYTES]) {
  frame(x0, y0, BATTERY_BODY_W, BATTERY_H, out);
  fill(x0 + BATTERY_BODY_W, y0 + 3, 2, BATTERY_H - 6, out);  // the nub
  if (charging) {
    pixels(BOLT, BOLT_H, x0 + (BATTERY_BODY_W - BOLT_W) / 2, y0 + (BATTERY_H - BOLT_H) / 2, out);
    return;
  }
  int fillW = (BATTERY_FILL_W * percent + 50) / 100;
  if (percent > 0 && fillW == 0) fillW = 1;
  fill(x0 + 3, y0 + 3, fillW, BATTERY_H - 6, out);
}

inline int clampPercent(const int percent) { return percent > 100 ? 100 : percent; }
}  // namespace detail

// Book progress at the band's left edge: a book over the percent; blank for a
// negative (unknown) percent.
inline void progress(const int percent, uint8_t out[IMAGE_BYTES]) {
  memset(out, 0, IMAGE_BYTES);
  if (percent < 0) return;
  detail::pixels(BOOK, BOOK_H, LEFT_CENTRE - BOOK_W / 2, detail::iconTop(BOOK_H), out);
  detail::numberAt(detail::clampPercent(percent), true, LEFT_CENTRE, out);
}

// dip-q1f.12: today's reading against the daily goal at the band's left edge,
// a ring filling clockwise from the top (an outline when nothing is read
// yet), over the streak of days that met the goal (none for 0; 99 at most).
constexpr int RING_D = 15;
constexpr int MAX_STREAK_SHOWN = 99;

inline void goal(const int percent, const int streak, uint8_t out[IMAGE_BYTES]) {
  memset(out, 0, IMAGE_BYTES);
  // Short of the goal never draws a closed ring: 98 and 99 draw as 97.
  const int clamped = percent < 0 ? 0 : detail::clampPercent(percent);
  const int value = clamped < 100 ? std::min(clamped, 97) : 100;
  const int ringX = LEFT_CENTRE - RING_D / 2;
  const float cx = ringX + (RING_D - 1) / 2.0f;
  const float cy = detail::iconTop(RING_D) + (RING_D - 1) / 2.0f;
  constexpr float OUTER = RING_D / 2.0f;
  constexpr float INNER = OUTER - 3.0f;
  constexpr float EDGE = OUTER - 1.0f;
  constexpr float FULL_TURN = 6.28318531f;  // not TWO_PI: an Arduino macro
  for (int y = 0; y < ICON_ROWS; ++y) {
    for (int x = ringX; x < ringX + RING_D; ++x) {
      const float dx = x - cx;
      const float dy = y - cy;
      const float r = std::sqrt(dx * dx + dy * dy);
      if (r > OUTER || r < INNER) continue;
      float angle = std::atan2(dx, -dy);  // 0 at the top, clockwise
      if (angle < 0) angle += FULL_TURN;
      const bool filled = value >= 100 || angle < FULL_TURN * value / 100.0f;
      if (filled || r >= EDGE) detail::set(x, y, out);
    }
  }
  if (streak > 0) detail::numberAt(std::min(streak, MAX_STREAK_SHOWN), false, LEFT_CENTRE, out);
}

// The charge at the right edge: a battery whose fill tracks it, with a bolt
// inside while charging, over the percent; blank for a negative (unknown) one.
constexpr int BATTERY_AT = RIGHT_CENTRE - BATTERY_W / 2;
constexpr int BATTERY_TOP = detail::iconTop(BATTERY_H);

inline void battery(const int percent, const bool charging, uint8_t out[IMAGE_BYTES]) {
  memset(out, 0, IMAGE_BYTES);
  if (percent < 0) return;
  const int value = detail::clampPercent(percent);
  detail::batteryIcon(BATTERY_AT, BATTERY_TOP, value, charging, out);
  detail::numberAt(value, true, RIGHT_CENTRE, out);
}

// dip-q1f.13: days of battery left at the right edge: the battery icon whose
// fill tracks the charge, over the days and a small "d"; blank for negative days.
constexpr int DAY_W = 6;
constexpr int DAY_H = 9;
constexpr int DAY_TOP = NUMBER_TOP + 7;  // on the digits' baseline
constexpr const char* DAY[DAY_H] = {"....##", "....##", ".#####", "##..##", "##..##",
                                    "##..##", "##..##", "##..##", ".#####"};

inline void batteryDays(const int days, const int percent, uint8_t out[IMAGE_BYTES]) {
  memset(out, 0, IMAGE_BYTES);
  if (days < 0) return;
  const int value = std::min(days, 99);
  const int numberW = detail::digits(value, false, 0, nullptr);
  const int numberAt = RIGHT_CENTRE - (numberW + 1 + DAY_W) / 2;
  detail::digits(value, false, numberAt, out);
  detail::pixels(DAY, DAY_H, numberAt + numberW + 1, DAY_TOP, out);
  detail::batteryIcon(BATTERY_AT, BATTERY_TOP, percent < 0 ? 0 : detail::clampPercent(percent), false, out);
}

// Clock (large): row `y` of the strip under the digits, a white line with the
// items in black ink at the digit block's edges. Either image may be null.
inline void largeStripLine(const uint8_t* left, const uint8_t* right, const int y, uint8_t out[CLOCK_LCD_ROW_BYTES]) {
  memset(out, 0xFF, CLOCK_LCD_ROW_BYTES);
  constexpr int rightAt = CLOCK_LARGE_LEFT + 2 * CLOCK_LARGE_DIGIT_BYTES - CLOCK_SIDE_BYTES;
  for (int b = 0; b < CLOCK_SIDE_BYTES; ++b) {
    if (left) out[CLOCK_LARGE_LEFT + b] = static_cast<uint8_t>(~left[y * CLOCK_SIDE_BYTES + b]);
    if (right) out[rightAt + b] = static_cast<uint8_t>(~right[y * CLOCK_SIDE_BYTES + b]);
  }
}

}  // namespace cover_band_sides
