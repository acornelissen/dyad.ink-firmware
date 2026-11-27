#pragma once

// dip-q1f.38: the moon's phase as a small glyph beside the cover's date, in
// both clock layouts. It needs only the date, so the main core draws it with
// the date, in rows the ULP never touches. Eight phases, as seen from the
// northern hemisphere: a waxing moon is lit on the right.
#include <cstdint>

#include "CoverDate.h"
#include "clock_band.h"

namespace moon_phase {

constexpr int PHASES = 8;
constexpr int NONE = -1;
enum Phase {
  NEW = 0,
  WAXING_CRESCENT,
  FIRST_QUARTER,
  WAXING_GIBBOUS,
  FULL,
  WANING_GIBBOUS,
  LAST_QUARTER,
  WANING_CRESCENT,
};

// Mean lunar phases (Meeus, Astronomical Algorithms, ch. 49): the synodic
// month, 29.530589 days, and a mean new moon, 2000-01-06 14:20:36 UTC (k = 0).
// A true phase falls up to 0.81 days either side of its mean one.
constexpr int64_t DAY_SECONDS = 86400;
constexpr int64_t MONTH_SECONDS = 2551443;
constexpr int64_t EPOCH_SECONDS = 947168436;

// The moon's age in seconds since the last mean new moon, at noon on `day`
// (days since 1970-01-01, reading_log::dayNumber).
constexpr int64_t age(const int32_t day) {
  const int64_t a = (int64_t{day} * DAY_SECONDS + DAY_SECONDS / 2 - EPOCH_SECONDS) % MONTH_SECONDS;
  return a < 0 ? a + MONTH_SECONDS : a;
}

// The phase an age falls in: eighths of the month, each centred on its
// phase, so new moon runs from 1/16 of a month before to 1/16 after.
constexpr int phaseAtAge(const int64_t ageSeconds) {
  return static_cast<int>((ageSeconds * PHASES + MONTH_SECONDS / 2) / MONTH_SECONDS % PHASES);
}

constexpr int phase(const int32_t day) { return phaseAtAge(age(day)); }

// The glyph: a disc SIZE pixels across, its rim always drawn so a new moon
// still shows. Pixel (col, row), 0..SIZE-1, is worked out in doubled
// coordinates from the disc's centre, so every pixel centre is a whole number.
constexpr int SIZE = 15;
constexpr int GAP = 2 * cover_date_font::SPACE;  // between the date and the glyph
constexpr int TOP = 0;                           // the date line's row for the glyph's top
static_assert(TOP + SIZE <= CLOCK_DATE_TEXT_ROWS, "the glyph sits in the date's rows");

constexpr int RADIUS_SQ = SIZE * SIZE;             // doubled radius, squared
constexpr int INNER_SQ = (SIZE - 2) * (SIZE - 2);  // inside a 1-pixel rim
constexpr int doubled(const int i) { return 2 * i - (SIZE - 1); }

constexpr bool inDisc(const int col, const int row) {
  if (col < 0 || col >= SIZE || row < 0 || row >= SIZE) return false;
  const int x = doubled(col), y = doubled(row);
  return x * x + y * y <= RADIUS_SQ;
}

constexpr bool onRim(const int col, const int row) {
  const int x = doubled(col), y = doubled(row);
  return inDisc(col, row) && x * x + y * y > INNER_SQ;
}

// Whether pixel (col, row) of the disc is sunlit. The terminator is half an
// ellipse; the crescent's and the gibbous moon's cross the disc at half its
// radius, a little more than the phases' middles, so they read at this size.
constexpr bool lit(int phase, const int col, const int row) {
  if (!inDisc(col, row)) return false;
  int x = doubled(col);
  const int y = doubled(row);
  if (phase > FULL) {  // waning: the waxing phase's mirror image
    x = -x;
    phase = PHASES - phase;
  }
  switch (phase) {
    case WAXING_CRESCENT:
      return x > 0 && 4 * x * x + y * y > RADIUS_SQ;
    case FIRST_QUARTER:
      return x > 0;
    case WAXING_GIBBOUS:
      return x >= 0 || 4 * x * x + y * y < RADIUS_SQ;
    case FULL:
      return true;
    default:
      return false;
  }
}

// Whether pixel (col, row) takes the ink. `onBand`: white ink on black, so the
// sunlit part is ink; on the large clock's white page the dark part is, as in
// a printed calendar. The rim is ink on both.
constexpr bool ink(const int phase, const int col, const int row, const bool onBand) {
  return inDisc(col, row) && (onRim(col, row) || lit(phase, col, row) == onBand);
}

// Over display line `y` of the date's rows as cover_date::line drew it for
// `date`: the glyph for `phase` after the date. Nothing for NONE or no date.
inline void besideDate(const int phase, const char* date, const int y, const bool onBand,
                       uint8_t out[CLOCK_LCD_ROW_BYTES]) {
  const int row = y - TOP;
  if (phase < 0 || phase >= PHASES || !date[0] || row < 0 || row >= SIZE) return;
  const int x = cover_date::left(date) + cover_date::width(date) + GAP;
  for (int col = 0; col < SIZE && x + col < cover_date::WIDTH; ++col) {
    if (!ink(phase, col, row, onBand)) continue;
    const int px = x + col;
    const auto bit = static_cast<uint8_t>(0x80 >> (px % 8));
    if (onBand) {
      out[px / 8] |= bit;  // 1 = white
    } else {
      out[px / 8] &= static_cast<uint8_t>(~bit);
    }
  }
}

}  // namespace moon_phase
