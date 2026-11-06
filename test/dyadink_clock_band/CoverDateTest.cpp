// The cover's date under the clock, both layouts, and its midnight wake.
#include <gtest/gtest.h>

#include "dyadink/CoverDate.h"

namespace {
bool white(const uint8_t* line, int x) { return (line[x / 8] >> (7 - x % 8)) & 1; }

tm date(int day, int month, int year) {
  tm t{};
  t.tm_mday = day;
  t.tm_mon = month - 1;
  t.tm_year = year - 1900;
  return t;
}

// The ink's leftmost and rightmost columns over the text's rows.
void inkSpan(const char* text, bool onBand, int& left, int& right) {
  left = cover_date::WIDTH;
  right = -1;
  uint8_t line[CLOCK_LCD_ROW_BYTES];
  for (int y = 0; y < CLOCK_DATE_TEXT_ROWS; ++y) {
    cover_date::line(text, y, onBand, line);
    for (int x = 0; x < cover_date::WIDTH; ++x) {
      if (white(line, x) == onBand) {
        left = std::min(left, x);
        right = std::max(right, x);
      }
    }
  }
}
}  // namespace

TEST(CoverDate, ReadsDayMonthYear) {
  char text[cover_date::TEXT_BYTES];
  cover_date::text(date(6, 11, 2026), text);
  EXPECT_STREQ(text, "6 November 2026");
  cover_date::text(date(30, 9, 2026), text);
  EXPECT_STREQ(text, "30 September 2026");
}

TEST(CoverDate, NothingForADateOutOfRange) {
  char text[cover_date::TEXT_BYTES] = "x";
  cover_date::text(tm{}, text);  // day 0
  EXPECT_STREQ(text, "");
}

TEST(CoverDate, CentredInWhiteOnTheBandAndBlackOnThePage) {
  for (const bool onBand : {true, false}) {
    int left = 0, right = 0;
    inkSpan("6 November 2026", onBand, left, right);
    ASSERT_GE(right, left);
    EXPECT_LE(std::abs((left + right) - (cover_date::WIDTH - 1)), 4) << left << ".." << right;
  }
}

TEST(CoverDate, TheLongestDateFitsTheLargeClocksDigits) {
  constexpr int digitsWidth = 2 * CLOCK_LARGE_DIGIT_BYTES * 8;
  EXPECT_LE(cover_date::width("30 September 2026"), digitsWidth);
}

TEST(CoverDate, AnEmptyDateLeavesTheRowsPlain) {
  uint8_t line[CLOCK_LCD_ROW_BYTES];
  cover_date::line("", 5, true, line);
  for (const uint8_t b : line) EXPECT_EQ(b, 0x00);  // the band's black
  cover_date::line("", 5, false, line);
  for (const uint8_t b : line) EXPECT_EQ(b, 0xFF);  // the page's white
}

TEST(CoverDate, WakesJustAfterMidnight) {
  // At 23:59 the minute may have 1 to 60 s left: the wake must come after both.
  EXPECT_GE(cover_date::secondsToMidnight(1439), 60u);
  EXPECT_LE(cover_date::secondsToMidnight(1439), 70u);
  EXPECT_GE(cover_date::secondsToMidnight(23 * 60), 3600u);
  EXPECT_LE(cover_date::secondsToMidnight(23 * 60), 3600u + 40u);
}

TEST(CoverDate, KnowsWhenMidnightHasPassed) {
  EXPECT_FALSE(cover_date::crossedMidnight(23 * 60 + 59, 1));  // 23:58 to 23:59
  EXPECT_TRUE(cover_date::crossedMidnight(2, 5));              // 23:57 to 00:02
  EXPECT_TRUE(cover_date::crossedMidnight(0, 1));              // 23:59 to 00:00
  EXPECT_FALSE(cover_date::crossedMidnight(0, 0));
  EXPECT_TRUE(cover_date::crossedMidnight(600, 1440));  // a whole day
}

TEST(CoverDate, BandHoldsTheClockOverTheDate) {
  EXPECT_EQ(CLOCK_BAND_FIRST_ROW + CLOCK_BAND_ROWS, CLOCK_BAND_DATE_ROW);
  EXPECT_EQ(CLOCK_BAND_DATE_ROW + CLOCK_BAND_DATE_ROWS, CLOCK_LCD_HEIGHT);
}

TEST(CoverDate, LargeDateSitsBetweenTheMinutesAndTheStrip) {
  EXPECT_GE(CLOCK_LARGE_DATE_ROW, CLOCK_LARGE_MINUTES_ROW + CLOCK_LARGE_DIGIT_ROWS);
  EXPECT_LE(CLOCK_LARGE_DATE_ROW + CLOCK_DATE_TEXT_ROWS, CLOCK_LARGE_STRIP_ROW);
}
