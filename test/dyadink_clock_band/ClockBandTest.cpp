// dyad.ink cover display clock band (FW-07), the code the ULP runs.
#include <gtest/gtest.h>

#include <cstdlib>

#include "../../ulp/clock_atlas.h"
#include "../../ulp/clock_band.h"
#include "ClockAtlasReference.h"
#include "dyadink/SharpLcd.h"

namespace {
bool white(const uint8_t* line, int x) { return (line[x / 8] >> (7 - x % 8)) & 1; }
}  // namespace

// The packed atlas reads back as the glyphs it was made from: every row of
// the digits, the dash and the colon.
TEST(ClockBand, AtlasReadsBackEveryGlyph) {
  const int glyphs[CLOCK_ATLAS_ENTRIES] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, CLOCK_GLYPH_DASH, CLOCK_GLYPH_COLON};
  for (int e = 0; e < CLOCK_ATLAS_ENTRIES; ++e) {
    const int bytes = glyphs[e] == CLOCK_GLYPH_COLON ? CLOCK_COLON_BYTES : CLOCK_DIGIT_BYTES;
    for (int r = 0; r < CLOCK_GLYPH_ROWS; ++r) {
      const uint8_t* row = clock_glyph_row(glyphs[e], r);
      ASSERT_NE(row, nullptr) << e << " " << r;
      for (int b = 0; b < bytes; ++b) {
        EXPECT_EQ(row[b], clock_atlas_reference[e][r * CLOCK_DIGIT_BYTES + b]) << e << " row " << r << " byte " << b;
      }
    }
  }
  EXPECT_EQ(clock_glyph_row(CLOCK_GLYPH_BLANK, 0), nullptr);
  EXPECT_EQ(clock_glyph_row(0, CLOCK_GLYPH_ROWS), nullptr);
}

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

// No valid time (the RTC never set, or it lost power): dashes, never a time
// counted from 00:00 that could pass for the real one.
TEST(ClockBand, UnknownTimeShowsDashes) {
  for (const int twelveHour : {0, 1}) {
    for (const uint16_t minute : {static_cast<uint16_t>(CLOCK_MINUTE_UNKNOWN), static_cast<uint16_t>(1440)}) {
      int8_t g[5];
      clock_band_glyphs(minute, twelveHour, g);
      EXPECT_EQ(g[0], CLOCK_GLYPH_DASH);
      EXPECT_EQ(g[1], CLOCK_GLYPH_DASH);
      EXPECT_EQ(g[2], CLOCK_GLYPH_COLON);
      EXPECT_EQ(g[3], CLOCK_GLYPH_DASH);
      EXPECT_EQ(g[4], CLOCK_GLYPH_DASH);
    }
  }
}

TEST(ClockBand, DashIsInkInTheBandAndAtThreeTimes) {
  int8_t g[5];
  clock_band_glyphs(CLOCK_MINUTE_UNKNOWN, 0, g);
  const int top = (CLOCK_BAND_ROWS - CLOCK_GLYPH_ROWS) / 2;
  const int left = (CLOCK_LCD_ROW_BYTES - (4 * CLOCK_DIGIT_BYTES + CLOCK_COLON_BYTES)) / 2;
  uint8_t line[CLOCK_LCD_ROW_BYTES];
  int bandInk = 0;
  for (int r = top; r < top + CLOCK_GLYPH_ROWS; ++r) {
    clock_band_line(g, nullptr, nullptr, r, line);
    // The first cell is the dash's glyph, verbatim.
    for (int b = 0; b < CLOCK_DIGIT_BYTES; ++b) {
      EXPECT_EQ(line[left + b], clock_glyph_row(CLOCK_GLYPH_DASH, r - top)[b]);
      bandInk += __builtin_popcount(line[left + b]);
    }
  }
  EXPECT_GT(bandInk, 0);
  int largeInk = 0;
  for (int r = 0; r < CLOCK_LARGE_DIGIT_ROWS; ++r) {
    clock_large_line(g[0], g[1], r, line);
    for (int b = 0; b < CLOCK_LCD_ROW_BYTES; ++b) largeInk += __builtin_popcount(static_cast<uint8_t>(~line[b]));
  }
  EXPECT_EQ(largeInk, 2 * 9 * bandInk);  // two cells, each pixel 3 x 3, black on white
}

TEST(ClockBand, BandIsSolidBlackOutsideTheDigits) {
  int8_t g[5];
  clock_band_glyphs(12 * 60 + 34, 0, g);
  uint8_t line[CLOCK_LCD_ROW_BYTES];
  clock_band_line(g, nullptr, nullptr, 0, line);  // above the glyphs
  for (int b = 0; b < CLOCK_LCD_ROW_BYTES; ++b) EXPECT_EQ(line[b], 0x00) << b;
  clock_band_line(g, nullptr, nullptr, CLOCK_BAND_ROWS - 1, line);  // below them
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
    clock_band_line(g, nullptr, nullptr, r, line);
    for (int b = 0; b < left; ++b) EXPECT_EQ(line[b], 0x00);
    for (int b = left + total; b < CLOCK_LCD_ROW_BYTES; ++b) EXPECT_EQ(line[b], 0x00);
    // The second cell is the 8's glyph, verbatim.
    for (int b = 0; b < CLOCK_DIGIT_BYTES; ++b) {
      EXPECT_EQ(line[left + CLOCK_DIGIT_BYTES + b], clock_glyph_row(8, r - top)[b]);
    }
    for (int x = 0; x < 336; ++x) whites += white(line, x);
  }
  EXPECT_GT(whites, 0);
}

TEST(ClockLarge, BlockIsCentredAndClearOfTheEdges) {
  EXPECT_EQ(CLOCK_LARGE_DIGIT_ROWS, CLOCK_LARGE_SCALE * CLOCK_GLYPH_ROWS);
  EXPECT_EQ(CLOCK_LARGE_DIGIT_BYTES, CLOCK_LARGE_SCALE * CLOCK_DIGIT_BYTES);
  const int bottom = CLOCK_LARGE_STRIP_ROW + CLOCK_SIDE_ROWS;
  EXPECT_GT(CLOCK_LARGE_HOURS_ROW, 0);
  EXPECT_LE(bottom, CLOCK_LCD_HEIGHT);
  EXPECT_LE(std::abs(CLOCK_LARGE_HOURS_ROW - (CLOCK_LCD_HEIGHT - bottom)), 1);
  EXPECT_GE(CLOCK_LARGE_MINUTES_ROW, CLOCK_LARGE_HOURS_ROW + CLOCK_LARGE_DIGIT_ROWS);
  EXPECT_EQ(CLOCK_LARGE_LEFT * 2 + 2 * CLOCK_LARGE_DIGIT_BYTES, CLOCK_LCD_ROW_BYTES);
}

TEST(ClockLarge, DigitsAreTheAtlasAtThreeTimesInBlackInk) {
  uint8_t line[CLOCK_LCD_ROW_BYTES];
  for (int row = 0; row < CLOCK_LARGE_DIGIT_ROWS; ++row) {
    clock_large_line(4, 7, row, line);
    const uint8_t* src4 = clock_glyph_row(4, row / 3);
    const uint8_t* src7 = clock_glyph_row(7, row / 3);
    for (int x = 0; x < 336; ++x) {
      const int dx = x - CLOCK_LARGE_LEFT * 8;
      bool ink = false;
      if (dx >= 0 && dx < 2 * CLOCK_LARGE_DIGIT_BYTES * 8) {
        const uint8_t* src = dx < CLOCK_LARGE_DIGIT_BYTES * 8 ? src4 : src7;
        const int sx = (dx % (CLOCK_LARGE_DIGIT_BYTES * 8)) / 3;
        ink = (src[sx / 8] >> (7 - sx % 8)) & 1;
      }
      ASSERT_EQ(white(line, x), !ink) << "row " << row << " x " << x;
    }
  }
}

TEST(ClockLarge, BlankCellIsWhite) {
  uint8_t line[CLOCK_LCD_ROW_BYTES];
  clock_large_line(CLOCK_GLYPH_BLANK, 8, CLOCK_LARGE_DIGIT_ROWS / 2, line);  // 12-hour " 8"
  for (int b = 0; b < CLOCK_LARGE_LEFT + CLOCK_LARGE_DIGIT_BYTES; ++b) EXPECT_EQ(line[b], 0xFF) << b;
  bool someInk = false;
  for (int b = CLOCK_LARGE_LEFT + CLOCK_LARGE_DIGIT_BYTES; b < CLOCK_LCD_ROW_BYTES; ++b) someInk |= line[b] != 0xFF;
  EXPECT_TRUE(someInk);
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

TEST(ClockBand, SideItemsSitAtTheEdgesCentredOnTheBand) {
  int8_t g[5];
  clock_band_glyphs(10 * 60 + 10, 0, g);
  uint8_t left[CLOCK_SIDE_ROWS * CLOCK_SIDE_BYTES], right[CLOCK_SIDE_ROWS * CLOCK_SIDE_BYTES];
  for (int i = 0; i < CLOCK_SIDE_ROWS * CLOCK_SIDE_BYTES; ++i) {
    left[i] = static_cast<uint8_t>(i);
    right[i] = static_cast<uint8_t>(0xFF - i);
  }
  const int top = (CLOCK_BAND_ROWS - CLOCK_SIDE_ROWS) / 2;
  const int clockLeft = (CLOCK_LCD_ROW_BYTES - (4 * CLOCK_DIGIT_BYTES + CLOCK_COLON_BYTES)) / 2;
  uint8_t line[CLOCK_LCD_ROW_BYTES], plain[CLOCK_LCD_ROW_BYTES];
  for (int r = 0; r < CLOCK_BAND_ROWS; ++r) {
    clock_band_line(g, left, right, r, line);
    clock_band_line(g, nullptr, nullptr, r, plain);
    const bool inSide = r >= top && r < top + CLOCK_SIDE_ROWS;
    for (int b = 0; b < CLOCK_SIDE_BYTES; ++b) {
      EXPECT_EQ(line[b], inSide ? left[(r - top) * CLOCK_SIDE_BYTES + b] : 0x00) << r << " " << b;
      EXPECT_EQ(line[CLOCK_LCD_ROW_BYTES - CLOCK_SIDE_BYTES + b],
                inSide ? right[(r - top) * CLOCK_SIDE_BYTES + b] : 0x00)
          << r << " " << b;
    }
    // The time is untouched by the sides, and the sides stay clear of it.
    for (int b = CLOCK_SIDE_BYTES; b < CLOCK_LCD_ROW_BYTES - CLOCK_SIDE_BYTES; ++b) EXPECT_EQ(line[b], plain[b]) << r;
  }
  EXPECT_LE(CLOCK_SIDE_BYTES, clockLeft);
}
