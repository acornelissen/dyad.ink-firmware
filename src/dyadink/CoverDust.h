#pragma once

#include <cstdint>

#include "SharpLcd.h"

// dip-q1f.35: dust and cobwebs over the cover display after days without
// reading, drawn over a frame's rows as they stream, never into the frame
// file. The same level and seed give the same dust. Rows are sharp_lcd rows:
// leftmost pixel in the MSB, 1 = white; the dust is black.
namespace cover_dust {

constexpr int WIDTH = sharp_lcd::WIDTH;
constexpr int HEIGHT = sharp_lcd::HEIGHT;
constexpr int ROW_BYTES = sharp_lcd::ROW_BYTES;
constexpr int32_t NO_DAY = -1;  // reading_log::NO_DAY

// Days without reading. Specks from FIRST_DAY, the cover pet's first mopey
// day too (pet_mood in ulp/pet.c), more each day and most along the edges;
// cobwebs in the top corners from COBWEB_DAY; no worse after LAST_DAY.
constexpr int FIRST_DAY = 3;
constexpr int COBWEB_DAY = 7;
constexpr int LAST_DAY = 21;

// Whole days from the last reading day to `today`, at most LAST_DAY: none
// when either is unknown, or the clock reads that day or earlier (set back).
inline int daysUnread(const int32_t lastReadDay, const int32_t today) {
  if (lastReadDay < 0 || today < 0 || today <= lastReadDay) return 0;
  const int32_t days = today - lastReadDay;
  return days > LAST_DAY ? LAST_DAY : static_cast<int>(days);
}

// How thick the dust is after `days` without reading: 0 for none, then 1 on
// FIRST_DAY, one more each day, up to MAX_LEVEL on LAST_DAY and after. Each
// level's dust is part of the next level's.
constexpr int MAX_LEVEL = LAST_DAY - FIRST_DAY + 1;
constexpr int level(const int days) {
  return days < FIRST_DAY ? 0 : days >= LAST_DAY ? MAX_LEVEL : days - FIRST_DAY + 1;
}
constexpr int COBWEB_LEVEL = level(COBWEB_DAY);

struct Rows {
  int first;
  int count;
};
constexpr int MAX_CLEAR = 4;

namespace detail {
constexpr int CELL = 8;  // specks: at most one in each 8x8 cell
constexpr int CELLS_ACROSS = WIDTH / CELL;
constexpr int SPOKES = 3;  // in each corner's web
constexpr uint8_t NO_SPECK = 0xFF;

struct Spoke {
  float u, v;    // its direction from the corner
  float length;  // and how far it reaches
};

// What applyRow works out once a frame rather than once a row: each top
// corner's web, and the specks of the 8-row cell row it last drew.
struct Work {
  bool ready = false;
  int level = 0;
  uint32_t seed = 0;
  float reach = 0;  // the web's, from its corner; 0 for none
  Spoke spokes[2][SPOKES];
  int cellRow = -1;
  uint8_t speck[CELLS_ACROSS];  // a SHAPES index, or NO_SPECK
  uint8_t at[CELLS_ACROSS];     // its column in the cell, and its row << 4
};

// murmur3's finaliser.
constexpr uint32_t mix(uint32_t h) {
  h ^= h >> 16;
  h *= 0x85EBCA6Bu;
  h ^= h >> 13;
  h *= 0xC2B2AE35u;
  h ^= h >> 16;
  return h;
}

// A speck's shape: up to 7x7 px, each row's pixels from the MSB (left). Every
// pixel is in a 2x2 block of the shape's own.
struct Shape {
  uint8_t width, height;
  uint8_t rows[7];
};
constexpr Shape SHAPES[] = {
    {2, 2, {0xC0, 0xC0}},                                // a mote
    {3, 3, {0x60, 0xE0, 0xE0}},                          // grains, a corner off each
    {3, 3, {0xC0, 0xE0, 0xE0}},                          //
    {3, 3, {0xE0, 0xE0, 0x60}},                          //
    {3, 3, {0xE0, 0xE0, 0xC0}},                          //
    {4, 4, {0x60, 0xF0, 0xF0, 0x60}},                    // a round one
    {6, 5, {0x60, 0xF0, 0xF8, 0x3C, 0x3C}},              // fluff
    {5, 6, {0x60, 0xF0, 0xF0, 0x78, 0x38, 0x18}},        //
    {6, 6, {0x30, 0x78, 0xF8, 0xF8, 0x7C, 0x6C}},        //
    {7, 7, {0xC0, 0xE0, 0x70, 0x38, 0x1C, 0x0E, 0x06}},  // fibres
    {7, 7, {0x06, 0x0E, 0x1C, 0x38, 0x70, 0xE0, 0xC0}},  //
};

constexpr float WEB_MAX = 100;  // px from its corner a web reaches at the limit
}  // namespace detail

// What to draw over a frame: the level, a seed (the same seed, the same dust)
// and the rows to leave as the frame has them. `work` is applyRow's own.
struct Overlay {
  int level = 0;  // 0 draws nothing
  uint32_t seed = 0;
  Rows clear[MAX_CLEAR] = {};
  int clearCount = 0;
  detail::Work work;
};

// Leaves rows [first, first + count) free of dust; the only way to add to
// `clear`, as it also drops the work kept for other rows. With no room left for
// them, the overlay draws nothing rather than draw in rows another owns.
inline void keepClear(Overlay& o, const int first, const int count) {
  if (count <= 0) return;
  o.work.ready = false;
  if (o.clearCount >= MAX_CLEAR) {
    o.level = 0;
    return;
  }
  o.clear[o.clearCount++] = Rows{first, count};
}

inline bool keptClear(const Overlay& o, const int row) {
  for (int i = 0; i < o.clearCount && i < MAX_CLEAR; ++i) {
    if (row >= o.clear[i].first && row - o.clear[i].first < o.clear[i].count) return true;
  }
  return false;
}

// Draws the dust over display row `row` (ROW_BYTES, as streamed): nothing at
// level 0, in a row kept clear, or for a row off the display. A speck or web
// stroke that would touch a row kept clear is left out there whole, so none
// is cut thinner than 2 px. Out of line, so the display's rows and the rows
// kept for the cover pet come from one compiled copy and cannot differ.
void applyRow(Overlay& o, int row, uint8_t out[ROW_BYTES]);

// What the overlay draws, as one word: 0 for nothing. Equal keys draw the
// same over the same frame with the same rows kept clear.
inline uint32_t key(const Overlay& o) {
  if (o.level <= 0) return 0;
  return detail::mix(o.seed ^ detail::mix(static_cast<uint32_t>(o.level))) | 1;
}

namespace detail {
// applyRow's two parts, for the tests: the specks, and the webs.
void specksRow(Overlay& o, int row, uint8_t out[ROW_BYTES]);
void cobwebRow(Overlay& o, int row, uint8_t out[ROW_BYTES]);
}  // namespace detail

}  // namespace cover_dust
