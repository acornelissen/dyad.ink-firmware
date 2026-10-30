#pragma once

#include <cstdint>
#include <cstring>

#include "CoverBandFont.h"
#include "clock_band.h"

// FW-05: the cover band's side items as the ULP copies them, CLOCK_SIDE_ROWS x
// CLOCK_SIDE_BYTES, 1 = ink (white on the band), leftmost pixel in the MSB.
namespace cover_band_sides {

constexpr int IMAGE_BYTES = CLOCK_SIDE_ROWS * CLOCK_SIDE_BYTES;
constexpr int WIDTH = CLOCK_SIDE_BYTES * 8;
constexpr int EDGE_PX = 4;  // air to the display edge, given up when an item would not fit
static_assert(cover_band_font::ROWS == CLOCK_SIDE_ROWS, "regenerate CoverBandFont.h for the band's side rows");

namespace detail {
inline void blit(const cover_band_font::Glyph& glyph, const int x0, uint8_t out[IMAGE_BYTES]) {
  for (int y = 0; y < CLOCK_SIDE_ROWS; ++y) {
    for (int x = 0; x < glyph.width; ++x) {
      if (!((glyph.bits[y * glyph.rowBytes + x / 8] >> (7 - x % 8)) & 1)) continue;
      const int to = x0 + x;
      if (to >= 0 && to < WIDTH) out[y * CLOCK_SIDE_BYTES + to / 8] |= static_cast<uint8_t>(0x80 >> (to % 8));
    }
  }
}

// "<percent>%", with a bolt first when `bolt`, left-aligned or right-aligned.
inline void draw(int percent, const bool bolt, const bool alignRight, uint8_t out[IMAGE_BYTES]) {
  memset(out, 0, IMAGE_BYTES);
  if (percent < 0) return;
  if (percent > 100) percent = 100;
  int glyphs[5];
  int count = 0;
  if (bolt) glyphs[count++] = cover_band_font::BOLT;
  if (percent >= 100) glyphs[count++] = 1;
  if (percent >= 10) glyphs[count++] = percent / 10 % 10;
  glyphs[count++] = percent % 10;
  glyphs[count++] = cover_band_font::PERCENT;
  int width = 0;
  for (int i = 0; i < count; ++i) width += cover_band_font::GLYPHS[glyphs[i]].width;
  int edge = WIDTH - width;
  if (edge > EDGE_PX) edge = EDGE_PX;
  if (edge < 0) edge = 0;
  int x = alignRight ? WIDTH - edge - width : edge;
  for (int i = 0; i < count; ++i) {
    blit(cover_band_font::GLYPHS[glyphs[i]], x, out);
    x += cover_band_font::GLYPHS[glyphs[i]].width;
  }
}
}  // namespace detail

// Book progress at the band's left edge; blank for a negative (unknown) percent.
inline void progress(const int percent, uint8_t out[IMAGE_BYTES]) { detail::draw(percent, false, false, out); }

// Battery at the right edge, with a bolt before it while charging; blank for a
// negative (unknown) percent.
inline void battery(const int percent, const bool charging, uint8_t out[IMAGE_BYTES]) {
  detail::draw(percent, charging, true, out);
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
