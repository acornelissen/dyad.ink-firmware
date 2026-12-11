#pragma once

#include <algorithm>
#include <cstdint>
#include <cstring>

#include "CoverBandFont.h"
#include "clock_atlas.h"
#include "clock_band.h"

// dip-q1f.15: the cover display's charging screen, a row at a time in the
// display's own form (1 = white, leftmost pixel in the MSB). The board draws
// it on charger wakes, before the renderer is up, so the level and the time
// are drawn from the clock's digit atlas; the words come from a sheet of
// labels the renderer drew before sleep (null for none).
namespace charging_page {

constexpr int WIDTH = CLOCK_LCD_ROW_BYTES * 8;
constexpr int ROW_BYTES = CLOCK_LCD_ROW_BYTES;
constexpr int HEIGHT = CLOCK_LCD_HEIGHT;

// The label sheet: each label centred in its own band of LABEL_ROWS rows.
enum class Label : uint8_t { CHARGING = 0, CHARGED = 1, NOT_CHARGING = 2, TO_FULL = 3 };
constexpr int LABELS = 4;
constexpr int LABEL_ROWS = 60;  // a NotoSans 18 line (51) and room
constexpr int LABEL_SHEET_BYTES = LABELS * LABEL_ROWS * ROW_BYTES;

// The page, top to bottom, all above the clock band.
constexpr int STATUS_ROW = 32;
constexpr int LEVEL_SCALE = 2;
constexpr int LEVEL_ROW = 96;
constexpr int LEVEL_ROWS = CLOCK_GLYPH_ROWS * LEVEL_SCALE;
constexpr int PERCENT_SCALE = 3;
constexpr int BAR_ROW = 210;
constexpr int BAR_HEIGHT = 28;
constexpr int BAR_LEFT = 24;
constexpr int BAR_WIDTH = WIDTH - 2 * BAR_LEFT;
constexpr int BAR_LINE = 3;
constexpr int BAR_INSET = 6;  // the outline and a gap
constexpr int TIME_ROW = 272;
constexpr int TO_FULL_ROW = TIME_ROW + CLOCK_GLYPH_ROWS + 6;
static_assert(TO_FULL_ROW + LABEL_ROWS <= CLOCK_BAND_FIRST_ROW, "the page sits above the band");

struct View {
  int percent;        // 0-100
  Label status;       // CHARGING, CHARGED or NOT_CHARGING
  int minutesToFull;  // -1 when not known
};

namespace detail {
constexpr int DIGIT_WIDTH = CLOCK_DIGIT_BYTES * 8;
constexpr int COLON_WIDTH = CLOCK_COLON_BYTES * 8;
constexpr int PERCENT_GAP = 4;

inline void setInk(uint8_t* out, const int x) {
  if (x >= 0 && x < WIDTH) out[x / 8] &= static_cast<uint8_t>(~(0x80 >> (x % 8)));
}

inline void inkSpan(uint8_t* out, const int from, const int to) {
  for (int x = from; x < to; ++x) setInk(out, x);
}

// Row `srcRow` of a 1 = ink glyph `width` pixels wide, `scale` times wider, at x0.
inline void blit(const uint8_t* bits, const int rowBytes, const int width, const int srcRow, const int scale,
                 const int x0, uint8_t* out) {
  const uint8_t* src = bits + srcRow * rowBytes;
  for (int px = 0; px < width * scale; ++px) {
    const int sx = px / scale;
    if (src[sx / 8] & (0x80 >> (sx % 8))) setInk(out, x0 + px);
  }
}

// Row `srcRow` of clock digit `d`, `scale` times wider, at x0.
inline void blitDigit(const int d, const int srcRow, const int scale, const int x0, uint8_t* out) {
  const uint8_t* row = clock_glyph_row(d, srcRow);
  if (row) blit(row, CLOCK_DIGIT_BYTES, DIGIT_WIDTH, 0, scale, x0, out);
}

// The last row of the clock's 0 with ink.
inline int digitLastInkRow() {
  for (int r = CLOCK_GLYPH_ROWS - 1; r >= 0; --r) {
    const uint8_t* row = clock_glyph_row(0, r);
    for (int b = 0; b < CLOCK_DIGIT_BYTES; ++b) {
      if (row[b]) return r;
    }
  }
  return CLOCK_GLYPH_ROWS - 1;
}

// The last row with ink, so glyphs of two sizes can share a baseline.
inline int lastInkRow(const uint8_t* bits, const int rowBytes, const int rows) {
  for (int r = rows - 1; r >= 0; --r) {
    for (int b = 0; b < rowBytes; ++b) {
      if (bits[r * rowBytes + b]) return r;
    }
  }
  return rows - 1;
}

inline int digitsOf(int value, int out[3]) {
  int n = 0;
  int tmp[3];
  do {
    tmp[n++] = value % 10;
    value /= 10;
  } while (value > 0 && n < 3);
  for (int i = 0; i < n; ++i) out[i] = tmp[n - 1 - i];
  return n;
}

// The level in large digits with a '%' on their baseline.
inline void levelRow(const int percent, const int r, uint8_t* out) {
  int digits[3];
  const int n = digitsOf(percent, digits);
  const auto& sign = cover_band_font::GLYPHS[cover_band_font::PERCENT];
  const int signWidth = sign.width * PERCENT_SCALE;
  const int total = n * DIGIT_WIDTH * LEVEL_SCALE + PERCENT_GAP + signWidth;
  int x = (WIDTH - total) / 2;
  for (int i = 0; i < n; ++i) {
    blitDigit(digits[i], r / LEVEL_SCALE, LEVEL_SCALE, x, out);
    x += DIGIT_WIDTH * LEVEL_SCALE;
  }
  const int baseline = (digitLastInkRow() + 1) * LEVEL_SCALE;
  const int signRows = (lastInkRow(sign.bits, sign.rowBytes, cover_band_font::ROWS) + 1) * PERCENT_SCALE;
  const int signRow = r - (baseline - signRows);
  if (signRow >= 0 && signRow < signRows) {
    blit(sign.bits, sign.rowBytes, sign.width, signRow / PERCENT_SCALE, PERCENT_SCALE, x + PERCENT_GAP, out);
  }
}

inline void barRow(const int percent, const int r, uint8_t* out) {
  if (r < BAR_LINE || r >= BAR_HEIGHT - BAR_LINE) {
    inkSpan(out, BAR_LEFT, BAR_LEFT + BAR_WIDTH);
    return;
  }
  inkSpan(out, BAR_LEFT, BAR_LEFT + BAR_LINE);
  inkSpan(out, BAR_LEFT + BAR_WIDTH - BAR_LINE, BAR_LEFT + BAR_WIDTH);
  if (r >= BAR_INSET && r < BAR_HEIGHT - BAR_INSET) {
    const int span = BAR_WIDTH - 2 * BAR_INSET;
    inkSpan(out, BAR_LEFT + BAR_INSET, BAR_LEFT + BAR_INSET + span * percent / 100);
  }
}

// The time to full as H:MM.
inline void timeRow(const int minutes, const int r, uint8_t* out) {
  int hours[3];
  const int n = digitsOf(minutes / 60, hours);
  const int mins[2] = {minutes % 60 / 10, minutes % 10};
  int x = (WIDTH - (n + 2) * DIGIT_WIDTH - COLON_WIDTH) / 2;
  for (int i = 0; i < n; ++i, x += DIGIT_WIDTH) {
    blitDigit(hours[i], r, 1, x, out);
  }
  if (const uint8_t* colon = clock_glyph_row(CLOCK_GLYPH_COLON, r))
    blit(colon, CLOCK_COLON_BYTES, COLON_WIDTH, 0, 1, x, out);
  x += COLON_WIDTH;
  for (const int d : mins) {
    blitDigit(d, r, 1, x, out);
    x += DIGIT_WIDTH;
  }
}

inline void labelRow(const uint8_t* labels, const Label label, const int r, uint8_t* out) {
  if (!labels) return;
  memcpy(out, labels + (static_cast<int>(label) * LABEL_ROWS + r) * ROW_BYTES, ROW_BYTES);
}
}  // namespace detail

// Display row `r` (0..HEIGHT-1) of the page. Rows from the band down are
// white: the clock band is drawn over them as on the other layouts.
inline void row(const View& view, const uint8_t* labels, const int r, uint8_t out[ROW_BYTES]) {
  memset(out, 0xFF, ROW_BYTES);
  const int percent = std::max(0, std::min(100, view.percent));
  const bool showTime = view.status == Label::CHARGING && view.minutesToFull > 0;
  if (r >= STATUS_ROW && r < STATUS_ROW + LABEL_ROWS) {
    detail::labelRow(labels, view.status, r - STATUS_ROW, out);
  } else if (r >= LEVEL_ROW && r < LEVEL_ROW + LEVEL_ROWS) {
    detail::levelRow(percent, r - LEVEL_ROW, out);
  } else if (r >= BAR_ROW && r < BAR_ROW + BAR_HEIGHT) {
    detail::barRow(percent, r - BAR_ROW, out);
  } else if (showTime && r >= TIME_ROW && r < TIME_ROW + CLOCK_GLYPH_ROWS) {
    detail::timeRow(view.minutesToFull, r - TIME_ROW, out);
  } else if (showTime && r >= TO_FULL_ROW && r < TO_FULL_ROW + LABEL_ROWS) {
    detail::labelRow(labels, Label::TO_FULL, r - TO_FULL_ROW, out);
  }
}

}  // namespace charging_page
