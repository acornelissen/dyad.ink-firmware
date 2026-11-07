#include "clock_band.h"

#include "clock_atlas.h"

#define CLOCK_BAND_BYTES (4 * CLOCK_DIGIT_BYTES + CLOCK_COLON_BYTES)
#define CLOCK_BAND_LEFT ((CLOCK_LCD_ROW_BYTES - CLOCK_BAND_BYTES) / 2)
#define CLOCK_GLYPH_TOP ((CLOCK_BAND_ROWS - CLOCK_GLYPH_ROWS) / 2)
#define CLOCK_SIDE_TOP ((CLOCK_BAND_ROWS - CLOCK_SIDE_ROWS) / 2)

// clock_band.h sizes the large digits without the atlas; they must agree.
typedef char clock_large_rows_match[CLOCK_LARGE_DIGIT_ROWS == CLOCK_LARGE_SCALE * CLOCK_GLYPH_ROWS ? 1 : -1];
typedef char clock_large_bytes_match[CLOCK_LARGE_DIGIT_BYTES == CLOCK_LARGE_SCALE * CLOCK_DIGIT_BYTES ? 1 : -1];

void clock_band_glyphs(uint16_t minuteOfDay, int twelveHour, int8_t out[5]) {
  if (minuteOfDay >= 1440) {
    out[0] = out[1] = out[3] = out[4] = CLOCK_GLYPH_DASH;
    out[2] = CLOCK_GLYPH_COLON;
    return;
  }
  int hour = minuteOfDay / 60;
  const int minute = minuteOfDay % 60;
  if (twelveHour) {
    hour %= 12;
    if (hour == 0) hour = 12;
  }
  out[0] = (int8_t)(hour / 10);
  if (twelveHour && out[0] == 0) out[0] = CLOCK_GLYPH_BLANK;
  out[1] = (int8_t)(hour % 10);
  out[2] = CLOCK_GLYPH_COLON;
  out[3] = (int8_t)(minute / 10);
  out[4] = (int8_t)(minute % 10);
}

void clock_band_line(const int8_t glyphs[5], const uint8_t* left, const uint8_t* right, int row,
                     uint8_t out[CLOCK_LCD_ROW_BYTES]) {
  for (int b = 0; b < CLOCK_LCD_ROW_BYTES; ++b) out[b] = 0x00;  // black band
  const int sideRow = row - CLOCK_SIDE_TOP;
  if (sideRow >= 0 && sideRow < CLOCK_SIDE_ROWS) {
    for (int b = 0; b < CLOCK_SIDE_BYTES; ++b) {
      if (left) out[b] = left[sideRow * CLOCK_SIDE_BYTES + b];
      if (right) out[CLOCK_LCD_ROW_BYTES - CLOCK_SIDE_BYTES + b] = right[sideRow * CLOCK_SIDE_BYTES + b];
    }
  }
  const int glyphRow = row - CLOCK_GLYPH_TOP;
  if (glyphRow < 0 || glyphRow >= CLOCK_GLYPH_ROWS) return;
  int at = CLOCK_BAND_LEFT;
  for (int cell = 0; cell < 5; ++cell) {
    const int bytes = cell == 2 ? CLOCK_COLON_BYTES : CLOCK_DIGIT_BYTES;
    const int8_t glyph = glyphs[cell];
    if (glyph != CLOCK_GLYPH_BLANK) {
      const uint8_t* src = glyph == CLOCK_GLYPH_COLON  ? &clock_colon_glyph[glyphRow * CLOCK_COLON_BYTES]
                           : glyph == CLOCK_GLYPH_DASH ? &clock_dash_glyph[glyphRow * CLOCK_DIGIT_BYTES]
                                                       : &clock_digit_glyphs[glyph][glyphRow * CLOCK_DIGIT_BYTES];
      for (int b = 0; b < bytes; ++b) out[at + b] = src[b];  // ink is white on the black band
    }
    at += bytes;
  }
}

void clock_large_line(int8_t first, int8_t second, int row, uint8_t out[CLOCK_LCD_ROW_BYTES]) {
  for (int b = 0; b < CLOCK_LCD_ROW_BYTES; ++b) out[b] = 0xFF;  // white page
  if (row < 0 || row >= CLOCK_LARGE_DIGIT_ROWS) return;
  const int glyphRow = row / CLOCK_LARGE_SCALE;
  const int8_t cells[2] = {first, second};
  for (int cell = 0; cell < 2; ++cell) {
    const uint8_t* src;
    if (cells[cell] == CLOCK_GLYPH_DASH) {
      src = &clock_dash_glyph[glyphRow * CLOCK_DIGIT_BYTES];
    } else if (cells[cell] >= 0 && cells[cell] <= 9) {
      src = &clock_digit_glyphs[cells[cell]][glyphRow * CLOCK_DIGIT_BYTES];
    } else {
      continue;
    }
    uint8_t* to = &out[CLOCK_LARGE_LEFT + cell * CLOCK_LARGE_DIGIT_BYTES];
    for (int b = 0; b < CLOCK_DIGIT_BYTES; ++b) {
      uint32_t wide = 0;  // each source pixel three wide, MSB first
      for (int bit = 7; bit >= 0; --bit) wide = (wide << 3) | (((src[b] >> bit) & 1) ? 7u : 0u);
      to[3 * b] = (uint8_t)~(wide >> 16);  // ink is black on the white page
      to[3 * b + 1] = (uint8_t)~(wide >> 8);
      to[3 * b + 2] = (uint8_t)~wide;
    }
  }
}

void clock_band_header(int row, int firstLine, uint8_t out[2]) {
  const int line = row + 1;
  uint16_t address = 0;  // AG0 in bit 9 of the 10-bit field, AG9 in bit 0
  for (int bit = 0; bit < 10; ++bit) {
    if (line & (1 << bit)) address |= (uint16_t)(1u << (9 - bit));
  }
  const uint16_t header = (uint16_t)((firstLine ? 0x8000u : 0u) | address);
  out[0] = (uint8_t)(header >> 8);
  out[1] = (uint8_t)header;
}
