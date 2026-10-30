// Diptynch cover band side items (FW-05): book progress at the left edge,
// battery and charging at the right, composed by the main core for the ULP.
#include <gtest/gtest.h>

#include "diptynch/CoverBandSides.h"

namespace {
constexpr int WIDTH = CLOCK_SIDE_BYTES * 8;

bool ink(const uint8_t* image, const int x, const int y) {
  return (image[y * CLOCK_SIDE_BYTES + x / 8] >> (7 - x % 8)) & 1;
}

// First and last ink columns, or {-1, -1} for a blank image.
std::pair<int, int> inkColumns(const uint8_t* image) {
  int first = -1, last = -1;
  for (int x = 0; x < WIDTH; ++x) {
    for (int y = 0; y < CLOCK_SIDE_ROWS; ++y) {
      if (ink(image, x, y)) {
        if (first < 0) first = x;
        last = x;
        break;
      }
    }
  }
  return {first, last};
}

int textWidth(const char* digits, const bool bolt) {
  int w = cover_band_font::GLYPHS[cover_band_font::PERCENT].width;
  for (const char* c = digits; *c; ++c) w += cover_band_font::GLYPHS[*c - '0'].width;
  if (bolt) w += cover_band_font::GLYPHS[cover_band_font::BOLT].width;
  return w;
}
}  // namespace

TEST(BandSides, FontFitsTheSideSlot) {
  EXPECT_EQ(cover_band_font::ROWS, CLOCK_SIDE_ROWS);
  EXPECT_LE(textWidth("100", true), WIDTH);  // the widest battery item
}

TEST(BandSides, ProgressStartsNearTheLeftEdge) {
  uint8_t image[cover_band_sides::IMAGE_BYTES];
  cover_band_sides::progress(62, image);
  const auto [first, last] = inkColumns(image);
  EXPECT_GE(first, cover_band_sides::EDGE_PX);
  EXPECT_LT(last, cover_band_sides::EDGE_PX + textWidth("62", false));
  EXPECT_LT(first, cover_band_sides::EDGE_PX + 4);  // the 6 starts at once
}

TEST(BandSides, BatteryEndsNearTheRightEdge) {
  uint8_t image[cover_band_sides::IMAGE_BYTES];
  cover_band_sides::battery(82, false, image);
  const auto [first, last] = inkColumns(image);
  EXPECT_LE(last, WIDTH - 1 - cover_band_sides::EDGE_PX);
  EXPECT_GE(first, WIDTH - cover_band_sides::EDGE_PX - textWidth("82", false));
  EXPECT_GT(last, WIDTH - cover_band_sides::EDGE_PX - 6);  // the % ends at the edge
}

TEST(BandSides, ChargingAddsTheBoltAndStillFitsAtFull) {
  uint8_t plain[cover_band_sides::IMAGE_BYTES], charging[cover_band_sides::IMAGE_BYTES];
  cover_band_sides::battery(100, false, plain);
  cover_band_sides::battery(100, true, charging);
  const auto [plainFirst, plainLast] = inkColumns(plain);
  const auto [chargingFirst, chargingLast] = inkColumns(charging);
  EXPECT_LT(chargingFirst, plainFirst);  // the bolt goes before the number
  EXPECT_GE(chargingFirst, 0);
  EXPECT_LE(chargingLast, WIDTH - 1);
}

TEST(BandSides, UnknownValuesLeaveTheSideBlank) {
  uint8_t image[cover_band_sides::IMAGE_BYTES];
  cover_band_sides::progress(-1, image);
  EXPECT_EQ(inkColumns(image).first, -1);
  cover_band_sides::battery(-1, true, image);
  EXPECT_EQ(inkColumns(image).first, -1);
}

TEST(BandSides, ValuesPastAHundredReadAsAHundred) {
  uint8_t over[cover_band_sides::IMAGE_BYTES], full[cover_band_sides::IMAGE_BYTES];
  cover_band_sides::progress(140, over);
  cover_band_sides::progress(100, full);
  EXPECT_EQ(0, memcmp(over, full, sizeof(over)));
}

// Clock (large): the same items in black under the digits, at the block's edges.
TEST(BandSides, LargeClockStripIsBlackInkUnderTheDigitEdges) {
  uint8_t left[cover_band_sides::IMAGE_BYTES], right[cover_band_sides::IMAGE_BYTES];
  cover_band_sides::progress(37, left);
  cover_band_sides::battery(82, true, right);
  const int blockLeft = CLOCK_LARGE_LEFT * 8;
  const int blockRight = blockLeft + 2 * CLOCK_LARGE_DIGIT_BYTES * 8;
  uint8_t line[CLOCK_LCD_ROW_BYTES];
  for (int y = 0; y < CLOCK_SIDE_ROWS; ++y) {
    cover_band_sides::largeStripLine(left, right, y, line);
    for (int x = 0; x < 336; ++x) {
      bool expected = false;  // ink
      if (x >= blockLeft && x < blockLeft + WIDTH) expected = ink(left, x - blockLeft, y);
      if (x >= blockRight - WIDTH && x < blockRight) expected = ink(right, x - (blockRight - WIDTH), y);
      const bool white = (line[x / 8] >> (7 - x % 8)) & 1;
      ASSERT_EQ(white, !expected) << "row " << y << " x " << x;
    }
  }
  cover_band_sides::largeStripLine(nullptr, nullptr, 0, line);
  for (int b = 0; b < CLOCK_LCD_ROW_BYTES; ++b) EXPECT_EQ(line[b], 0xFF);
}
