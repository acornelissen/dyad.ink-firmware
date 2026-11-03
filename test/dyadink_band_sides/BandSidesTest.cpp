// dyad.ink cover band side items (FW-05, dip-7cg.28): a book and the progress
// at the left edge, the charge and a battery icon at the right, composed by the
// main core for the ULP.
#include <gtest/gtest.h>

#include "dyadink/CoverBandSides.h"

using cover_band_sides::WIDTH;

namespace {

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

int digitsWidth(const char* digits) {
  int w = 0;
  for (const char* c = digits; *c; ++c) w += cover_band_font::GLYPHS[*c - '0'].width;
  return w;
}

// Ink pixels inside [x0, x0 + w) x [y0, y0 + h).
int inkIn(const uint8_t* image, const int x0, const int y0, const int w, const int h) {
  int n = 0;
  for (int y = y0; y < y0 + h; ++y)
    for (int x = x0; x < x0 + w; ++x) n += ink(image, x, y);
  return n;
}
}  // namespace

// The icons say which number is which, so neither side carries a % sign, and
// the widest of each (100) fits the 72 px slot the ULP copies.
TEST(BandSides, WidestItemsFitTheSideSlot) {
  using namespace cover_band_sides;
  EXPECT_EQ(cover_band_font::ROWS, CLOCK_SIDE_ROWS);
  EXPECT_LE(EDGE_PX + BOOK_W + ICON_GAP_PX + digitsWidth("100"), WIDTH);
  EXPECT_LE(digitsWidth("100") + ICON_GAP_PX + BATTERY_W + EDGE_PX, WIDTH);
}

TEST(BandSides, ProgressIsABookThenTheNumberFromTheLeftEdge) {
  using namespace cover_band_sides;
  uint8_t image[IMAGE_BYTES];
  progress(62, image);
  const auto [first, last] = inkColumns(image);
  EXPECT_EQ(first, EDGE_PX);  // the book's outline
  EXPECT_GT(inkIn(image, EDGE_PX, 0, BOOK_W, CLOCK_SIDE_ROWS), 0);
  const int digitsAt = EDGE_PX + BOOK_W + ICON_GAP_PX;
  EXPECT_EQ(inkIn(image, EDGE_PX + BOOK_W, 0, ICON_GAP_PX, CLOCK_SIDE_ROWS), 0);  // air before the number
  EXPECT_GT(inkIn(image, digitsAt, 0, digitsWidth("62"), CLOCK_SIDE_ROWS), 0);
  EXPECT_LT(last, digitsAt + digitsWidth("62"));  // no % after it
}

TEST(BandSides, BatteryIsTheNumberThenAnIconAtTheRightEdge) {
  using namespace cover_band_sides;
  uint8_t image[IMAGE_BYTES];
  battery(82, false, image);
  const auto [first, last] = inkColumns(image);
  EXPECT_EQ(last, WIDTH - 1 - EDGE_PX);  // the icon's nub
  EXPECT_GE(first, WIDTH - EDGE_PX - BATTERY_W - ICON_GAP_PX - digitsWidth("82"));
}

TEST(BandSides, BatteryFillTracksTheCharge) {
  using namespace cover_band_sides;
  uint8_t empty[IMAGE_BYTES], half[IMAGE_BYTES], full[IMAGE_BYTES];
  battery(0, false, empty);
  battery(50, false, half);
  battery(100, false, full);
  const int iconAt = WIDTH - EDGE_PX - BATTERY_W;
  const auto fill = [&](const uint8_t* image) { return inkIn(image, iconAt + 3, ICON_TOP + 3, BATTERY_FILL_W, 6); };
  EXPECT_EQ(fill(empty), 0);
  EXPECT_GT(fill(half), 0);
  EXPECT_LT(fill(half), fill(full));
  EXPECT_EQ(fill(full), BATTERY_FILL_W * 6);
  uint8_t low[IMAGE_BYTES];
  battery(1, false, low);
  EXPECT_GT(fill(low), 0);  // any charge shows some fill
}

TEST(BandSides, ChargingPutsTheBoltInsideTheIconAndFitsAtFull) {
  using namespace cover_band_sides;
  uint8_t plain[IMAGE_BYTES], charging[IMAGE_BYTES];
  for (const int percent : {0, 47, 100}) {
    battery(percent, false, plain);
    battery(percent, true, charging);
    EXPECT_EQ(inkColumns(charging), inkColumns(plain)) << percent;  // nothing added outside the icon
    const int iconAt = WIDTH - EDGE_PX - BATTERY_W;
    for (int y = 0; y < CLOCK_SIDE_ROWS; ++y) {
      for (int x = 0; x < WIDTH; ++x) {
        const bool insideBody =
            x >= iconAt + 2 && x < iconAt + BATTERY_BODY_W - 2 && y >= ICON_TOP + 2 && y < ICON_TOP + BATTERY_H - 2;
        if (!insideBody) ASSERT_EQ(ink(charging, x, y), ink(plain, x, y)) << percent << " x " << x << " y " << y;
      }
    }
    EXPECT_NE(0, memcmp(plain, charging, IMAGE_BYTES)) << percent;  // the bolt replaces the fill, even when empty
  }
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

// dip-q1f.12: the reading goal ring and streak.
TEST(BandSides, GoalRingFillsWithTodaysReading) {
  using namespace cover_band_sides;
  uint8_t empty[IMAGE_BYTES], half[IMAGE_BYTES], full[IMAGE_BYTES];
  cover_band_sides::goal(0, 0, empty);
  cover_band_sides::goal(50, 0, half);
  cover_band_sides::goal(100, 0, full);
  const int ringEmpty = inkIn(empty, EDGE_PX, 0, RING_D, CLOCK_SIDE_ROWS);
  const int ringHalf = inkIn(half, EDGE_PX, 0, RING_D, CLOCK_SIDE_ROWS);
  const int ringFull = inkIn(full, EDGE_PX, 0, RING_D, CLOCK_SIDE_ROWS);
  EXPECT_GT(ringEmpty, 0);  // an outline shows where the ring is
  EXPECT_LT(ringEmpty, ringHalf);
  EXPECT_LT(ringHalf, ringFull);
  // Half fills the right half (clockwise from the top), not the left.
  const int mid = EDGE_PX + RING_D / 2;
  EXPECT_GT(inkIn(half, mid + 1, 0, RING_D / 2, CLOCK_SIDE_ROWS), inkIn(half, EDGE_PX, 0, RING_D / 2, CLOCK_SIDE_ROWS));
}

TEST(BandSides, GoalStreakFollowsTheRingAndFits) {
  using namespace cover_band_sides;
  uint8_t image[IMAGE_BYTES];
  cover_band_sides::goal(40, 0, image);
  EXPECT_EQ(inkColumns(image).second, EDGE_PX + RING_D - 1) << "no streak, no number";
  cover_band_sides::goal(40, 7, image);
  const int start = EDGE_PX + RING_D + ICON_GAP_PX;
  EXPECT_EQ(inkIn(image, EDGE_PX + RING_D, 0, ICON_GAP_PX, CLOCK_SIDE_ROWS), 0);
  EXPECT_GT(inkIn(image, start, 0, digitsWidth("7"), CLOCK_SIDE_ROWS), 0);
  cover_band_sides::goal(100, 5000, image);  // shown as 99
  EXPECT_LE(inkColumns(image).second, start + digitsWidth("99") - 1);
  EXPECT_LT(inkColumns(image).second, WIDTH);
}

TEST(BandSides, GoalRingFillsClockwiseFromTheTop) {
  using namespace cover_band_sides;
  uint8_t image[IMAGE_BYTES];
  cover_band_sides::goal(30, 0, image);  // a little past three o'clock
  const int cx = EDGE_PX + RING_D / 2;
  const int cy = CLOCK_SIDE_ROWS / 2;
  // Mid-ring at twelve, three, six and nine o'clock (radius 6, inside the band).
  EXPECT_TRUE(ink(image, cx, cy - 6));   // twelve: the start
  EXPECT_TRUE(ink(image, cx + 5, cy));   // three: filled
  EXPECT_FALSE(ink(image, cx, cy + 5));  // six: not yet
  EXPECT_FALSE(ink(image, cx - 5, cy));  // nine: not yet
}

TEST(BandSides, GoalRingShowsASliverForAnyReadingAndClosesOnlyAtTheGoal) {
  using namespace cover_band_sides;
  uint8_t empty[IMAGE_BYTES], sliver[IMAGE_BYTES], nearly[IMAGE_BYTES], full[IMAGE_BYTES];
  cover_band_sides::goal(0, 0, empty);
  cover_band_sides::goal(1, 0, sliver);
  cover_band_sides::goal(99, 0, nearly);
  cover_band_sides::goal(100, 0, full);
  const auto ring = [&](const uint8_t* image) { return inkIn(image, EDGE_PX, 0, RING_D, CLOCK_SIDE_ROWS); };
  EXPECT_GT(ring(sliver), ring(empty));
  EXPECT_LT(ring(nearly), ring(full));  // a gap until the goal is met
}

// dip-q1f.13: days of battery left.
TEST(BandSides, BatteryDaysIsTheNumberADThenTheIconAtTheRightEdge) {
  using namespace cover_band_sides;
  uint8_t image[IMAGE_BYTES];
  cover_band_sides::batteryDays(12, 60, image);
  const int iconAt = WIDTH - EDGE_PX - BATTERY_W;
  const int dayAt = iconAt - ICON_GAP_PX - DAY_W;
  EXPECT_EQ(inkColumns(image).second, WIDTH - EDGE_PX - 1);                    // the icon's right edge
  EXPECT_GT(inkIn(image, dayAt, 0, DAY_W, CLOCK_SIDE_ROWS), 0);                // the d
  EXPECT_EQ(inkIn(image, dayAt + DAY_W, 0, ICON_GAP_PX, CLOCK_SIDE_ROWS), 0);  // air before the icon
  // The number's glyph boxes end a pixel before the d (glyphs carry side bearings).
  EXPECT_GE(inkColumns(image).first, dayAt - 1 - digitsWidth("12"));
  EXPECT_GT(inkIn(image, dayAt - 1 - digitsWidth("12"), 0, digitsWidth("12"), CLOCK_SIDE_ROWS), 0);
}

TEST(BandSides, BatteryDaysFitsAtItsWidest) {
  using namespace cover_band_sides;
  uint8_t image[IMAGE_BYTES];
  cover_band_sides::batteryDays(5000, 100, image);  // shown as 99
  EXPECT_GE(inkColumns(image).first, 0);
  EXPECT_LE(digitsWidth("99") + 1 + DAY_W + ICON_GAP_PX + BATTERY_W + EDGE_PX, WIDTH);
}

TEST(BandSides, BatteryDaysUnknownIsBlank) {
  using namespace cover_band_sides;
  uint8_t image[IMAGE_BYTES];
  cover_band_sides::batteryDays(-1, 60, image);
  EXPECT_EQ(inkColumns(image).first, -1);
}

TEST(BandSides, BatteryDaysIconFillTracksTheCharge) {
  using namespace cover_band_sides;
  uint8_t low[IMAGE_BYTES], high[IMAGE_BYTES];
  cover_band_sides::batteryDays(5, 20, low);
  cover_band_sides::batteryDays(5, 80, high);
  const int iconAt = WIDTH - EDGE_PX - BATTERY_W;
  EXPECT_LT(inkIn(low, iconAt, 0, BATTERY_W, CLOCK_SIDE_ROWS), inkIn(high, iconAt, 0, BATTERY_W, CLOCK_SIDE_ROWS));
}
