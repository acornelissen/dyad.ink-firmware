// dyad.ink cover band side items (FW-05, dip-7cg.28, dip-7cg.62): a book over
// the progress at the left edge, a battery over the charge at the right, each
// number with its % sign, composed by the main core for the ULP.
#include <gtest/gtest.h>

#include "dyadink/CoverBandSides.h"

using cover_band_sides::WIDTH;

namespace {

bool ink(const uint8_t* image, const int x, const int y) {
  return (image[y * CLOCK_SIDE_BYTES + x / 8] >> (7 - x % 8)) & 1;
}

// First and last ink columns over rows [y0, y0 + h), or {-1, -1} for none.
std::pair<int, int> inkColumns(const uint8_t* image, const int y0 = 0, const int h = CLOCK_SIDE_ROWS) {
  int first = -1, last = -1;
  for (int x = 0; x < WIDTH; ++x) {
    for (int y = y0; y < y0 + h; ++y) {
      if (ink(image, x, y)) {
        if (first < 0) first = x;
        last = x;
        break;
      }
    }
  }
  return {first, last};
}

std::pair<int, int> iconColumns(const uint8_t* image) { return inkColumns(image, 0, cover_band_sides::ICON_ROWS); }
std::pair<int, int> numberColumns(const uint8_t* image) {
  return inkColumns(image, cover_band_sides::NUMBER_TOP, cover_band_font::ROWS);
}

int textWidth(const char* text) {
  int w = 0;
  for (const char* c = text; *c; ++c) {
    w += cover_band_font::GLYPHS[*c == '%' ? cover_band_font::PERCENT : *c - '0'].width;
  }
  return w;
}

// Ink pixels inside [x0, x0 + w) x [y0, y0 + h).
int inkIn(const uint8_t* image, const int x0, const int y0, const int w, const int h) {
  int n = 0;
  for (int y = y0; y < y0 + h; ++y)
    for (int x = x0; x < x0 + w; ++x) n += ink(image, x, y);
  return n;
}

// Ink centred on the column, to within the glyphs' uneven side bearings.
void expectCentredOn(const std::pair<int, int>& columns, const int centre, const char* what) {
  ASSERT_GE(columns.first, 0) << what;
  EXPECT_LE(std::abs(columns.first + columns.second - 2 * centre), 4)
      << what << " " << columns.first << ".." << columns.second;
}
}  // namespace

TEST(BandSides, TheWidestNumbersFitTheSideSlotWithTheirSign) {
  using namespace cover_band_sides;
  EXPECT_LE(NUMBER_TOP + cover_band_font::ROWS, CLOCK_SIDE_ROWS);
  EXPECT_GE(LEFT_CENTRE - textWidth("100%") / 2, EDGE_PX);
  EXPECT_LE(RIGHT_CENTRE + (textWidth("100%") + 1) / 2, WIDTH - EDGE_PX);
}

TEST(BandSides, ProgressIsABookOverTheNumberWithItsSign) {
  using namespace cover_band_sides;
  uint8_t image[IMAGE_BYTES];
  progress(62, image);
  expectCentredOn(iconColumns(image), LEFT_CENTRE, "book");
  expectCentredOn(numberColumns(image), LEFT_CENTRE, "number");
  const auto [first, last] = numberColumns(image);
  EXPECT_GE(last - first + 1, textWidth("62%") - 4);                        // the % is there
  EXPECT_EQ(inkIn(image, 0, ICON_ROWS, WIDTH, NUMBER_TOP - ICON_ROWS), 0);  // air between them
}

TEST(BandSides, BatteryIsAnIconOverTheChargeWithItsSign) {
  using namespace cover_band_sides;
  uint8_t image[IMAGE_BYTES];
  battery(82, false, image);
  expectCentredOn(iconColumns(image), RIGHT_CENTRE, "battery");
  expectCentredOn(numberColumns(image), RIGHT_CENTRE, "number");
  const auto [first, last] = numberColumns(image);
  EXPECT_GE(last - first + 1, textWidth("82%") - 4);
  EXPECT_LE(inkColumns(image).second, WIDTH - 1 - EDGE_PX);
  battery(100, false, image);
  EXPECT_LE(inkColumns(image).second, WIDTH - 1 - EDGE_PX);
}

TEST(BandSides, BatteryFillTracksTheCharge) {
  using namespace cover_band_sides;
  uint8_t empty[IMAGE_BYTES], half[IMAGE_BYTES], full[IMAGE_BYTES];
  battery(0, false, empty);
  battery(50, false, half);
  battery(100, false, full);
  const auto fill = [&](const uint8_t* image) {
    return inkIn(image, BATTERY_AT + 3, BATTERY_TOP + 3, BATTERY_FILL_W, 6);
  };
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
    for (int y = 0; y < CLOCK_SIDE_ROWS; ++y) {
      for (int x = 0; x < WIDTH; ++x) {
        const bool insideBody = x >= BATTERY_AT + 2 && x < BATTERY_AT + BATTERY_BODY_W - 2 && y >= BATTERY_TOP + 2 &&
                                y < BATTERY_TOP + BATTERY_H - 2;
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
namespace {
constexpr int RING_X = cover_band_sides::LEFT_CENTRE - cover_band_sides::RING_D / 2;
int ring(const uint8_t* image) {
  return inkIn(image, RING_X, 0, cover_band_sides::RING_D, cover_band_sides::ICON_ROWS);
}
}  // namespace

TEST(BandSides, GoalRingFillsWithTodaysReading) {
  using namespace cover_band_sides;
  uint8_t empty[IMAGE_BYTES], half[IMAGE_BYTES], full[IMAGE_BYTES];
  goal(0, 0, empty);
  goal(50, 0, half);
  goal(100, 0, full);
  EXPECT_GT(ring(empty), 0);  // an outline shows where the ring is
  EXPECT_LT(ring(empty), ring(half));
  EXPECT_LT(ring(half), ring(full));
  // Half fills the right half (clockwise from the top), not the left.
  const int mid = RING_X + RING_D / 2;
  EXPECT_GT(inkIn(half, mid + 1, 0, RING_D / 2, ICON_ROWS), inkIn(half, RING_X, 0, RING_D / 2, ICON_ROWS));
  expectCentredOn(iconColumns(full), LEFT_CENTRE, "ring");
}

TEST(BandSides, GoalStreakSitsUnderTheRing) {
  using namespace cover_band_sides;
  uint8_t image[IMAGE_BYTES];
  goal(40, 0, image);
  EXPECT_EQ(numberColumns(image).first, -1) << "no streak, no number";
  goal(40, 7, image);
  expectCentredOn(numberColumns(image), LEFT_CENTRE, "streak");
  const auto [first, last] = numberColumns(image);
  EXPECT_LE(last - first + 1, textWidth("7"));  // days, not a percent: no sign
  goal(100, 5000, image);                       // shown as 99
  EXPECT_LE(numberColumns(image).second - numberColumns(image).first + 1, textWidth("99"));
}

TEST(BandSides, GoalRingFillsClockwiseFromTheTop) {
  using namespace cover_band_sides;
  uint8_t image[IMAGE_BYTES];
  goal(30, 0, image);  // a little past three o'clock
  const int cx = RING_X + RING_D / 2;
  const int cy = ICON_ROWS / 2;
  // Mid-ring at twelve, three, six and nine o'clock (radius 6).
  EXPECT_TRUE(ink(image, cx, cy - 6));   // twelve: the start
  EXPECT_TRUE(ink(image, cx + 5, cy));   // three: filled
  EXPECT_FALSE(ink(image, cx, cy + 5));  // six: not yet
  EXPECT_FALSE(ink(image, cx - 5, cy));  // nine: not yet
}

TEST(BandSides, GoalRingShowsASliverForAnyReadingAndClosesOnlyAtTheGoal) {
  using namespace cover_band_sides;
  uint8_t empty[IMAGE_BYTES], sliver[IMAGE_BYTES], nearly[IMAGE_BYTES], full[IMAGE_BYTES];
  goal(0, 0, empty);
  goal(1, 0, sliver);
  goal(99, 0, nearly);
  goal(100, 0, full);
  EXPECT_GT(ring(sliver), ring(empty));
  EXPECT_LT(ring(nearly), ring(full));  // a gap until the goal is met
}

// dip-q1f.13: days of battery left.
TEST(BandSides, BatteryDaysIsTheIconOverTheNumberAndAD) {
  using namespace cover_band_sides;
  uint8_t image[IMAGE_BYTES];
  batteryDays(12, 60, image);
  expectCentredOn(iconColumns(image), RIGHT_CENTRE, "battery");
  expectCentredOn(numberColumns(image), RIGHT_CENTRE, "days");
  const auto [first, last] = numberColumns(image);
  EXPECT_GE(last - first + 1, textWidth("12") + DAY_W - 4);  // the d is there
}

TEST(BandSides, BatteryDaysFitsAtItsWidest) {
  using namespace cover_band_sides;
  uint8_t image[IMAGE_BYTES];
  batteryDays(5000, 100, image);  // shown as 99
  EXPECT_GE(inkColumns(image).first, 0);
  EXPECT_LE(inkColumns(image).second, WIDTH - 1 - EDGE_PX);
}

TEST(BandSides, BatteryDaysUnknownIsBlank) {
  using namespace cover_band_sides;
  uint8_t image[IMAGE_BYTES];
  batteryDays(-1, 60, image);
  EXPECT_EQ(inkColumns(image).first, -1);
}

TEST(BandSides, BatteryDaysIconFillTracksTheCharge) {
  using namespace cover_band_sides;
  uint8_t low[IMAGE_BYTES], high[IMAGE_BYTES];
  batteryDays(5, 20, low);
  batteryDays(5, 80, high);
  EXPECT_LT(inkIn(low, BATTERY_AT, 0, BATTERY_W, ICON_ROWS), inkIn(high, BATTERY_AT, 0, BATTERY_W, ICON_ROWS));
}
