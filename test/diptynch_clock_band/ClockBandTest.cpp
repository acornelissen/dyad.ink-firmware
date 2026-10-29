// Diptynch cover display clock band (FW-07), the code the ULP runs.
#include <gtest/gtest.h>

#include "../../ulp/clock_atlas.h"
#include "../../ulp/clock_band.h"
#include "diptynch/SharpLcd.h"

namespace {
bool white(const uint8_t* line, int x) { return (line[x / 8] >> (7 - x % 8)) & 1; }
}  // namespace

TEST(ClockBand, TwentyFourHourDigits) {
  int8_t g[5];
  clock_band_glyphs(9 * 60 + 5, 0, g);
  EXPECT_EQ(g[0], 0);
  EXPECT_EQ(g[1], 9);
  EXPECT_EQ(g[2], CLOCK_GLYPH_COLON);
  EXPECT_EQ(g[3], 0);
  EXPECT_EQ(g[4], 5);
  clock_band_glyphs(23 * 60 + 59, 0, g);
  EXPECT_EQ(g[0], 2);
  EXPECT_EQ(g[1], 3);
  EXPECT_EQ(g[4], 9);
}

TEST(ClockBand, TwelveHourDigits) {
  int8_t g[5];
  clock_band_glyphs(0, 1, g);  // 00:00 -> 12:00
  EXPECT_EQ(g[0], 1);
  EXPECT_EQ(g[1], 2);
  clock_band_glyphs(13 * 60 + 7, 1, g);  // 13:07 -> " 1:07"
  EXPECT_EQ(g[0], CLOCK_GLYPH_BLANK);
  EXPECT_EQ(g[1], 1);
  EXPECT_EQ(g[3], 0);
  EXPECT_EQ(g[4], 7);
}

TEST(ClockBand, MinutesWrapAtMidnight) {
  int8_t g[5];
  clock_band_glyphs(1440, 0, g);  // out of range reads as 00:00
  EXPECT_EQ(g[0], 0);
  EXPECT_EQ(g[1], 0);
  EXPECT_EQ(g[3], 0);
  EXPECT_EQ(g[4], 0);
}

TEST(ClockBand, BandIsSolidBlackOutsideTheDigits) {
  int8_t g[5];
  clock_band_glyphs(12 * 60 + 34, 0, g);
  uint8_t line[CLOCK_LCD_ROW_BYTES];
  clock_band_line(g, 0, line);  // above the glyphs
  for (int b = 0; b < CLOCK_LCD_ROW_BYTES; ++b) EXPECT_EQ(line[b], 0x00) << b;
  clock_band_line(g, CLOCK_BAND_ROWS - 1, line);  // below them
  for (int b = 0; b < CLOCK_LCD_ROW_BYTES; ++b) EXPECT_EQ(line[b], 0x00) << b;
}

TEST(ClockBand, DigitsAreWhiteInkCentredInTheBand) {
  int8_t g[5];
  clock_band_glyphs(8 * 60 + 8, 0, g);  // 08:08
  const int top = (CLOCK_BAND_ROWS - CLOCK_GLYPH_ROWS) / 2;
  const int total = 4 * CLOCK_DIGIT_BYTES + CLOCK_COLON_BYTES;
  const int left = (CLOCK_LCD_ROW_BYTES - total) / 2;
  uint8_t line[CLOCK_LCD_ROW_BYTES];
  int whites = 0;
  for (int r = top; r < top + CLOCK_GLYPH_ROWS; ++r) {
    clock_band_line(g, r, line);
    for (int b = 0; b < left; ++b) EXPECT_EQ(line[b], 0x00);
    for (int b = left + total; b < CLOCK_LCD_ROW_BYTES; ++b) EXPECT_EQ(line[b], 0x00);
    // The second cell is the 8's glyph, verbatim.
    for (int b = 0; b < CLOCK_DIGIT_BYTES; ++b) {
      EXPECT_EQ(line[left + CLOCK_DIGIT_BYTES + b], clock_digit_glyphs[8][(r - top) * CLOCK_DIGIT_BYTES + b]);
    }
    for (int x = 0; x < 336; ++x) whites += white(line, x);
  }
  EXPECT_GT(whites, 0);
}

TEST(ClockBand, HeaderMatchesTheSharpEncoder) {
  for (int row = 0; row < CLOCK_LCD_HEIGHT; ++row) {
    for (const int first : {0, 1}) {
      uint8_t ours[2], reference[2];
      clock_band_header(row, first, ours);
      sharp_lcd::lineHeader(row + 1, first != 0, reference);
      ASSERT_EQ(ours[0], reference[0]) << row;
      ASSERT_EQ(ours[1], reference[1]) << row;
    }
  }
}
