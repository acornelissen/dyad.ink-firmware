#pragma once

#include <cstdint>

#include "Mix.h"
#include "SharpLcd.h"

// dip-q1f.29: the cover that wears in. With the setting on, a book's cover
// keeps only part of its ink, in a grain scattered over the whole cover, the
// further the book is read: a book just started shows a faint stipple of its
// cover inside a thin rule, a finished one the whole cover. Drawn over the
// frame's rows as they stream, before the other overlays, never into the
// frame file. Integer only, so every copy draws the same pixels. Rows are
// sharp_lcd rows: leftmost pixel in the MSB, 1 = white.
namespace cover_reveal {

constexpr int WIDTH = sharp_lcd::WIDTH;
constexpr int HEIGHT = sharp_lcd::HEIGHT;
constexpr int ROW_BYTES = sharp_lcd::ROW_BYTES;

// Share of the cover's ink kept, out of FULL, for progress 0 to 100. A 10%
// floor, so a new book is a faint cover and not a blank. Then a quadratic
// ease-out: a dither's lightness (CIE L*) falls slowly as the first dots go
// onto white and fast near black, so a linear share would leave the cover
// near blank for half the book and darken it all at the end. 1 - (1 - t)^2
// roughly undoes that curve: a black area reads about 4, 23, 45, 72 and 100%
// dark at 0, 25, 50, 75 and 100% read.
constexpr int FULL = 256;
constexpr int FLOOR = 26;  // 10% of FULL
constexpr int kept(int percent) {
  percent = percent < 0 ? 0 : percent > 100 ? 100 : percent;
  const int left = 100 - percent;
  return FLOOR + (FULL - FLOOR) * (10000 - left * left) / 10000;
}

// A pixel's place in the order its ink comes back, 0 to 255: a hash of the
// pixel and the book's seed, so two books differ and one book stays the
// same. Not interleaved gradient noise or a Bayer matrix: their regular
// structure beats against the cover's own dither into visible worms and
// stripes, where a hash only thins the dots.
constexpr uint8_t threshold(const int x, const int y, const uint32_t seed) {
  const auto pixel = static_cast<uint32_t>(y * WIDTH + x);
  return static_cast<uint8_t>(hash_mix::mix(pixel * 0x9E3779B1u + seed) >> 24);
}

// The rule that keeps the book's outline while little of it shows, so a new
// book reads as a cover and not as noise: RULE px wide, INSET px in from the
// display's edge, drawn below 100% only. A rule rather than the title band:
// covers put their titles anywhere, and the display's edge is always the
// cover's.
constexpr int INSET = 3;
constexpr int RULE = 1;

struct Overlay {
  int percent = -1;  // the book's progress; below 0 draws nothing
  uint32_t seed = 0;
};

// Draws nothing at 100% too: a finished book shows its whole cover, as with
// the setting off.
constexpr bool draws(const Overlay& o) { return o.percent >= 0 && o.percent < 100; }

// Whether (x, y) is on the rule.
constexpr bool onRule(const int x, const int y) {
  const bool inside = x >= INSET && x < WIDTH - INSET && y >= INSET && y < HEIGHT - INSET;
  const bool inner = x >= INSET + RULE && x < WIDTH - INSET - RULE && y >= INSET + RULE && y < HEIGHT - INSET - RULE;
  return inside && !inner;
}

// Display row `row` (ROW_BYTES, as streamed) with the ink not yet earned
// turned white and the rule drawn. Nothing for a row off the display.
inline void applyRow(const Overlay& o, const int row, uint8_t out[ROW_BYTES]) {
  if (!draws(o) || row < 0 || row >= HEIGHT) return;
  const int limit = kept(o.percent);
  for (int b = 0; b < ROW_BYTES; ++b) {
    uint8_t white = 0;
    uint8_t ink = 0;
    for (int bit = 0; bit < 8; ++bit) {
      const int x = b * 8 + bit;
      const auto mask = static_cast<uint8_t>(0x80 >> bit);
      if (onRule(x, row)) {
        ink |= mask;
      } else if (threshold(x, row, o.seed) >= limit) {
        white |= mask;
      }
    }
    out[b] = static_cast<uint8_t>((out[b] | white) & ~ink);
  }
}

// What the overlay draws, as one word: 0 for nothing. Equal keys draw the
// same over the same frame.
inline uint32_t key(const Overlay& o) {
  if (!draws(o)) return 0;
  return hash_mix::mix(o.seed ^ hash_mix::mix(static_cast<uint32_t>(o.percent) + 1)) | 1;
}

// A seed for the cover at `path` (its frame file): the same path, the same grain.
inline uint32_t seedFor(const char* path) {
  uint32_t h = 2166136261u;  // FNV-1a
  for (; *path; ++path) h = (h ^ static_cast<uint8_t>(*path)) * 16777619u;
  return hash_mix::mix(h);
}

}  // namespace cover_reveal
