#pragma once

// The cover's date under the clock ("6 November 2026"), in both clock layouts:
// white on the band's black, black on the large clock's white page. The main
// core draws it; the ULP never touches its rows.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>

#include "CoverDateFont.h"
#include "clock_band.h"

namespace cover_date {

static_assert(cover_date_font::ROWS == CLOCK_DATE_TEXT_ROWS, "regenerate CoverDateFont.h for the date's rows");
static_assert(CLOCK_DATE_TEXT_ROWS <= CLOCK_BAND_DATE_ROWS, "the band's date rows hold the text");

constexpr int WIDTH = CLOCK_LCD_ROW_BYTES * 8;
constexpr int TEXT_BYTES = 24;  // "30 September 2026" and its terminator, with room

constexpr const char* MONTHS[12] = {"January", "February", "March",     "April",   "May",      "June",
                                    "July",    "August",   "September", "October", "November", "December"};

// "6 November 2026"; empty for a date out of range.
inline void text(const tm& t, char out[TEXT_BYTES]) {
  out[0] = '\0';
  if (t.tm_mon < 0 || t.tm_mon > 11 || t.tm_mday < 1 || t.tm_mday > 31) return;
  snprintf(out, TEXT_BYTES, "%d %s %d", t.tm_mday, MONTHS[t.tm_mon], t.tm_year + 1900);
}

// The line's width in pixels: characters the font lacks are left out.
inline int width(const char* s) {
  int w = 0;
  for (; *s; ++s) {
    if (*s == ' ') {
      w += cover_date_font::SPACE;
    } else if (const auto* g = cover_date_font::find(*s)) {
      w += g->width;
    }
  }
  return w;
}

// The line's first column: centred across the display.
inline int left(const char* s) { return std::max(0, (WIDTH - width(s)) / 2); }

// Display line `y` (0..CLOCK_DATE_TEXT_ROWS-1) of `s`, centred across the
// display. `onBand`: white ink on black; otherwise black ink on white.
inline void line(const char* s, const int y, const bool onBand, uint8_t out[CLOCK_LCD_ROW_BYTES]) {
  memset(out, onBand ? 0x00 : 0xFF, CLOCK_LCD_ROW_BYTES);
  if (y < 0 || y >= CLOCK_DATE_TEXT_ROWS) return;
  int x = left(s);
  for (; *s; ++s) {
    if (*s == ' ') {
      x += cover_date_font::SPACE;
      continue;
    }
    const auto* g = cover_date_font::find(*s);
    if (!g) continue;
    for (int gx = 0; gx < g->width; ++gx) {
      const int px = x + gx;
      if (px >= WIDTH) break;
      if (!((g->bits[y * g->rowBytes + gx / 8] >> (7 - gx % 8)) & 1)) continue;
      const auto bit = static_cast<uint8_t>(0x80 >> (px % 8));
      if (onBand) {
        out[px / 8] |= bit;  // 1 = white
      } else {
        out[px / 8] &= static_cast<uint8_t>(~bit);
      }
    }
    x += g->width;
  }
}

// Midnight from the ULP's local minute, which it counts through deep sleep: a
// sleep this long lands 0 to 59 s after midnight (the minute's seconds are
// not known), plus a margin for the sleep timer's drift. An early wake finds
// the day unchanged and sleeps again for the minute or two left.
inline uint32_t secondsToMidnight(const uint32_t minuteOfDay) {
  const uint32_t m = minuteOfDay % 1440;
  const uint32_t s = (1440 - m) * 60;
  return s + 3 + s / 128;
}

// Whether `elapsed` minutes, ending at local minute `minuteOfDay`, span a midnight.
inline bool crossedMidnight(const uint32_t minuteOfDay, const uint32_t elapsed) { return elapsed > minuteOfDay % 1440; }

}  // namespace cover_date
