// dip-q1f.37: the reading of the last days, and when the book will be finished
// at that rate ("Done by Thursday") on the cover's Book info.
#include <gtest/gtest.h>

#include "dyadink/FinishForecast.h"
#include "dyadink/ReadingWeek.h"

using finish_forecast::Line;
using finish_forecast::Wording;
using reading_week::Week;

namespace {
constexpr uint32_t MIN = 60000;
constexpr int32_t THURSDAY = reading_log::dayNumber(2026, 11, 26);

// A record begun on `first`, with `minutes` read on each of `days` days from it.
Week readDaily(const int32_t first, const int days, const uint32_t minutes) {
  Week week;
  for (int i = 0; i < days; ++i) reading_week::add(week, first + i, minutes * MIN);
  return week;
}
}  // namespace

// The record of the last days.

TEST(ReadingWeek, AddsUpADaysReading) {
  Week week;
  reading_week::add(week, 100, 5 * MIN);
  reading_week::add(week, 100, 7 * MIN);
  EXPECT_EQ(reading_week::msOn(week, 100), 12 * MIN);
  EXPECT_EQ(week.firstDay, 100);
}

TEST(ReadingWeek, ANewDayMovesTheOthersBack) {
  Week week;
  reading_week::add(week, 100, 5 * MIN);
  reading_week::add(week, 101, 9 * MIN);
  EXPECT_EQ(reading_week::msOn(week, 100), 5 * MIN);
  EXPECT_EQ(reading_week::msOn(week, 101), 9 * MIN);
}

TEST(ReadingWeek, DaysMissedInAGapAreNone) {
  Week week;
  reading_week::add(week, 100, 30 * MIN);
  reading_week::add(week, 103, 20 * MIN);
  EXPECT_EQ(reading_week::msOn(week, 100), 30 * MIN);
  EXPECT_EQ(reading_week::msOn(week, 101), 0u);
  EXPECT_EQ(reading_week::msOn(week, 102), 0u);
  EXPECT_EQ(reading_week::msOn(week, 103), 20 * MIN);
}

TEST(ReadingWeek, AGapLongerThanTheRecordClearsIt) {
  Week week = readDaily(100, 7, 30);
  reading_week::add(week, 120, 10 * MIN);
  for (int32_t day = 100; day < 120; ++day) EXPECT_EQ(reading_week::msOn(week, day), 0u) << day;
  EXPECT_EQ(reading_week::msOn(week, 120), 10 * MIN);
  EXPECT_EQ(week.firstDay, 100);  // the days between were days not read
}

TEST(ReadingWeek, TheClockSetBackDoesNotCount) {
  Week week;
  reading_week::add(week, 100, 30 * MIN);
  reading_week::add(week, 95, 10 * MIN);
  EXPECT_EQ(week.day, 100);
  EXPECT_EQ(reading_week::msOn(week, 100), 30 * MIN);
  EXPECT_EQ(reading_week::msOn(week, 95), 0u);
}

TEST(ReadingWeek, ADayHoldsAtMost24Hours) {
  Week week;
  reading_week::add(week, 100, 20 * 60 * MIN);
  reading_week::add(week, 100, 20 * 60 * MIN);
  EXPECT_EQ(reading_week::msOn(week, 100), reading_log::DAY_MS);
}

TEST(ReadingWeek, TheRateIsTheMeanOfTheSevenWholeDaysBeforeToday) {
  Week week = readDaily(100, 9, 30);  // 100 to 108
  EXPECT_EQ(reading_week::msPerDay(week, 109), 30 * MIN);
  // Today's reading is not a whole day yet.
  reading_week::add(week, 109, 120 * MIN);
  EXPECT_EQ(reading_week::msPerDay(week, 109), 30 * MIN);
  // Tomorrow it is one of the seven.
  EXPECT_EQ(reading_week::msPerDay(week, 110), (6 * 30 + 120) * MIN / 7);
}

TEST(ReadingWeek, DaysNotReadCountAsNone) {
  const Week week = readDaily(100, 4, 70);  // 100 to 103, then nothing
  EXPECT_EQ(reading_week::msPerDay(week, 107), 4 * 70 * MIN / 7);
}

TEST(ReadingWeek, DaysBeforeTheRecordBeganAreLeftOut) {
  const Week week = readDaily(100, 3, 60);
  EXPECT_EQ(reading_week::msPerDay(week, 103), 60 * MIN);  // three days, not seven
  EXPECT_EQ(reading_week::msPerDay(week, 105), 3 * 60 * MIN / 5);
}

TEST(ReadingWeek, FewerThanThreeWholeDaysGiveNoRate) {
  const Week week = readDaily(100, 3, 60);
  EXPECT_EQ(reading_week::msPerDay(week, 100), 0u);
  EXPECT_EQ(reading_week::msPerDay(week, 101), 0u);
  EXPECT_EQ(reading_week::msPerDay(week, 102), 0u);
  EXPECT_GT(reading_week::msPerDay(week, 103), 0u);
  EXPECT_EQ(reading_week::msPerDay(Week{}, 103), 0u);
}

TEST(ReadingWeek, AWeekWithoutReadingGivesNoRate) {
  const Week week = readDaily(100, 7, 60);
  EXPECT_EQ(reading_week::msPerDay(week, 114), 0u);
}

TEST(ReadingWeek, NoClockOrAClockBehindTheRecordGivesNoRate) {
  const Week week = readDaily(100, 7, 60);
  EXPECT_EQ(reading_week::msPerDay(week, reading_log::NO_DAY), 0u);
  EXPECT_EQ(reading_week::msPerDay(week, 104), 0u);  // before its last day
}

TEST(ReadingWeek, ASavedWeekFromAheadOfTheClockStartsAgain) {
  const Week week = readDaily(100, 7, 60);
  EXPECT_EQ(reading_week::loaded(week, 103).day, reading_log::NO_DAY);
  EXPECT_EQ(reading_week::loaded(week, 106).day, 106);
  EXPECT_EQ(reading_week::loaded(week, reading_log::NO_DAY).day, 106);
}

TEST(ReadingWeek, SavedWeeksAreChecked) {
  const Week week = readDaily(100, 5, 60);
  EXPECT_TRUE(reading_week::valid(week));
  EXPECT_TRUE(reading_week::valid(Week{}));
  Week bad = week;
  bad.ms[2] = reading_log::DAY_MS + 1;
  EXPECT_FALSE(reading_week::valid(bad));
  bad = week;
  bad.ms[6] = MIN;  // a day before the record began
  EXPECT_FALSE(reading_week::valid(bad));
  bad = week;
  bad.firstDay = week.day + 1;
  EXPECT_FALSE(reading_week::valid(bad));
  bad = Week{};
  bad.firstDay = 100;  // begun, with no day
  EXPECT_FALSE(reading_week::valid(bad));
  bad = week;
  bad.day = -5;
  EXPECT_FALSE(reading_week::valid(bad));
}

// The reading left in the book.

TEST(FinishForecast, PagesLeftAreTheChaptersRestAndTheChaptersAfterAtItsPagesPerByte) {
  EXPECT_EQ(finish_forecast::pagesLeft(10, 20, 40000, 200000), 10 + 100);
  EXPECT_EQ(finish_forecast::pagesLeft(0, 20, 40000, 0), 20);
  EXPECT_EQ(finish_forecast::pagesLeft(19, 20, 40000, 0), 1);  // the last page is still to read
  EXPECT_EQ(finish_forecast::pagesLeft(25, 20, 40000, 0), 0);  // past the chapter's estimate
  EXPECT_EQ(finish_forecast::pagesLeft(0, 4, 3, 0xFFFFFFFF), finish_forecast::MAX_PAGES);
}

TEST(FinishForecast, AShortOrUnknownChapterGivesNoPagesLeft) {
  EXPECT_EQ(finish_forecast::pagesLeft(0, 3, 6000, 200000), -1);
  EXPECT_EQ(finish_forecast::pagesLeft(0, 0, 0, 200000), -1);
  EXPECT_EQ(finish_forecast::pagesLeft(0, 20, 0, 200000), -1);
  EXPECT_EQ(finish_forecast::pagesLeft(-1, 20, 40000, 200000), -1);
}

TEST(FinishForecast, TimeLeftNeedsAKnownPace) {
  EXPECT_EQ(finish_forecast::msLeft({60000.0f, 2}, 10), -1);
  EXPECT_EQ(finish_forecast::msLeft({60000.0f, 3}, 10), 10 * int64_t{MIN});
  EXPECT_EQ(finish_forecast::msLeft({60000.0f, 3}, -1), -1);
  EXPECT_EQ(finish_forecast::msLeft({1.0f, 30}, 10), -1);  // not a pace that is kept
}

// Today is the day only when what is left of today's rate covers the rest.
TEST(FinishForecast, TodayOnlyWhenTodaysShareCoversIt) {
  EXPECT_EQ(finish_forecast::daysToFinish(30 * MIN, 40 * MIN, 0), 0);
  EXPECT_EQ(finish_forecast::daysToFinish(30 * MIN, 40 * MIN, 10 * MIN), 0);  // 30 of today's 40 left
  EXPECT_EQ(finish_forecast::daysToFinish(30 * MIN, 40 * MIN, 11 * MIN), 1);
  EXPECT_EQ(finish_forecast::daysToFinish(30 * MIN, 40 * MIN, 50 * MIN), 1);  // today's rate already read
}

TEST(FinishForecast, LaterDaysRoundUp) {
  EXPECT_EQ(finish_forecast::daysToFinish(80 * MIN, 40 * MIN, 0), 1);
  EXPECT_EQ(finish_forecast::daysToFinish(81 * MIN, 40 * MIN, 0), 2);
  EXPECT_EQ(finish_forecast::daysToFinish(120 * MIN, 40 * MIN, 40 * MIN), 3);
}

TEST(FinishForecast, NoRateOrNothingLeftGivesNone) {
  EXPECT_EQ(finish_forecast::daysToFinish(30 * MIN, 0, 0), finish_forecast::NONE);
  EXPECT_EQ(finish_forecast::daysToFinish(0, 40 * MIN, 0), finish_forecast::NONE);
  EXPECT_EQ(finish_forecast::daysToFinish(-1, 40 * MIN, 0), finish_forecast::NONE);
}

TEST(FinishForecast, MoreThanSixtyDaysAwayGivesNone) {
  EXPECT_EQ(finish_forecast::daysToFinish(60 * 10 * MIN, 10 * MIN, 10 * MIN), 60);
  EXPECT_EQ(finish_forecast::daysToFinish(60 * 10 * MIN + 1, 10 * MIN, 10 * MIN), finish_forecast::NONE);
  EXPECT_EQ(finish_forecast::daysToFinish(int64_t{1} << 50, 1, 0), finish_forecast::NONE);
}

// The words.

TEST(FinishForecast, WeekdaysCountFromAThursday) {
  EXPECT_EQ(finish_forecast::weekday(0), 4);  // 1970-01-01
  EXPECT_EQ(finish_forecast::weekday(THURSDAY), 4);
  EXPECT_EQ(finish_forecast::weekday(reading_log::dayNumber(2000, 1, 1)), 6);
  EXPECT_EQ(finish_forecast::weekday(reading_log::dayNumber(2026, 11, 29)), 0);
}

TEST(FinishForecast, TodayAndTomorrowByName) {
  EXPECT_EQ(finish_forecast::line(THURSDAY, 0).wording, Wording::TODAY);
  EXPECT_EQ(finish_forecast::line(THURSDAY, 1).wording, Wording::TOMORROW);
}

TEST(FinishForecast, TheWeekByItsDaysThenDates) {
  Line l = finish_forecast::line(THURSDAY, 2);
  EXPECT_EQ(l.wording, Wording::WEEKDAY);
  EXPECT_EQ(l.weekday, 6);  // Saturday
  l = finish_forecast::line(THURSDAY, 6);
  EXPECT_EQ(l.wording, Wording::WEEKDAY);
  EXPECT_EQ(l.weekday, 3);  // Wednesday, not "Thursday" for a week on
  l = finish_forecast::line(THURSDAY, 7);
  EXPECT_EQ(l.wording, Wording::DATE);
  EXPECT_EQ(l.day, 3);
  EXPECT_EQ(l.month, 12);
}

TEST(FinishForecast, DatesRollOverMonthsAndYears) {
  Line l = finish_forecast::line(THURSDAY, 10);
  EXPECT_EQ(l.day, 6);
  EXPECT_EQ(l.month, 12);
  l = finish_forecast::line(reading_log::dayNumber(2026, 12, 28), 9);
  EXPECT_EQ(l.day, 6);
  EXPECT_EQ(l.month, 1);
  l = finish_forecast::line(reading_log::dayNumber(2028, 2, 25), 7);  // a leap year
  EXPECT_EQ(l.day, 3);
  EXPECT_EQ(l.month, 3);
  l = finish_forecast::line(THURSDAY, 60);
  EXPECT_EQ(l.wording, Wording::DATE);
  EXPECT_EQ(l.day, 25);
  EXPECT_EQ(l.month, 1);
}

TEST(FinishForecast, NoDayOrNoClockGivesNoLine) {
  EXPECT_EQ(finish_forecast::line(THURSDAY, finish_forecast::NONE).wording, Wording::NONE);
  EXPECT_EQ(finish_forecast::line(THURSDAY, 61).wording, Wording::NONE);
  EXPECT_EQ(finish_forecast::line(reading_log::NO_DAY, 2).wording, Wording::NONE);
}

// The cover keeps the page through deep sleep: "Done tomorrow" must not be
// shown the next day, nor "Done by Saturday" on the Sunday.
TEST(FinishForecast, TodayAndTomorrowHoldOnlyOnTheDayDrawn) {
  for (const int days : {0, 1}) {
    const Line l = finish_forecast::line(THURSDAY, days);
    EXPECT_TRUE(finish_forecast::holds(THURSDAY, l.holdsUntil, THURSDAY));
    EXPECT_FALSE(finish_forecast::holds(THURSDAY, l.holdsUntil, THURSDAY + 1));
  }
}

TEST(FinishForecast, ADayOrDateHoldsUntilItPasses) {
  for (const int days : {2, 6, 7, 60}) {
    const Line l = finish_forecast::line(THURSDAY, days);
    EXPECT_TRUE(finish_forecast::holds(THURSDAY, l.holdsUntil, THURSDAY + days)) << days;
    EXPECT_FALSE(finish_forecast::holds(THURSDAY, l.holdsUntil, THURSDAY + days + 1)) << days;
  }
}

TEST(FinishForecast, NothingHoldsWithoutAClockOrWithItSetBack) {
  const Line l = finish_forecast::line(THURSDAY, 4);
  EXPECT_FALSE(finish_forecast::holds(THURSDAY, l.holdsUntil, reading_log::NO_DAY));
  EXPECT_FALSE(finish_forecast::holds(THURSDAY, l.holdsUntil, THURSDAY - 1));
  EXPECT_FALSE(finish_forecast::holds(reading_log::NO_DAY, l.holdsUntil, THURSDAY));
}

// From the pace, the pages left and the week to the words.

TEST(FinishForecast, ForecastFromThePaceAndTheWeek) {
  const reading_pace::Pace minuteAPage{60000.0f, 20};
  const Week week = readDaily(THURSDAY - 7, 7, 40);
  EXPECT_EQ(finish_forecast::forecast(30, minuteAPage, week, THURSDAY).wording, Wording::TODAY);
  EXPECT_EQ(finish_forecast::forecast(41, minuteAPage, week, THURSDAY).wording, Wording::TOMORROW);
  const Line l = finish_forecast::forecast(40 * 4 + 1, minuteAPage, week, THURSDAY);
  EXPECT_EQ(l.wording, Wording::WEEKDAY);
  EXPECT_EQ(l.weekday, 1);  // Monday
}

TEST(FinishForecast, TodaysReadingTakesTodaysShare) {
  const reading_pace::Pace minuteAPage{60000.0f, 20};
  Week week = readDaily(THURSDAY - 7, 7, 40);
  reading_week::add(week, THURSDAY, 25 * MIN);
  EXPECT_EQ(finish_forecast::forecast(15, minuteAPage, week, THURSDAY).wording, Wording::TODAY);
  EXPECT_EQ(finish_forecast::forecast(16, minuteAPage, week, THURSDAY).wording, Wording::TOMORROW);
}

TEST(FinishForecast, NoForecastWithoutPaceHistoryRateOrClock) {
  const reading_pace::Pace minuteAPage{60000.0f, 20};
  const Week week = readDaily(THURSDAY - 7, 7, 40);
  EXPECT_EQ(finish_forecast::forecast(30, reading_pace::Pace{}, week, THURSDAY).wording, Wording::NONE);
  EXPECT_EQ(finish_forecast::forecast(30, minuteAPage, readDaily(THURSDAY - 2, 2, 40), THURSDAY).wording,
            Wording::NONE);
  EXPECT_EQ(finish_forecast::forecast(30, minuteAPage, readDaily(THURSDAY - 7, 7, 0), THURSDAY).wording, Wording::NONE);
  EXPECT_EQ(finish_forecast::forecast(30, minuteAPage, week, reading_log::NO_DAY).wording, Wording::NONE);
  EXPECT_EQ(finish_forecast::forecast(0, minuteAPage, week, THURSDAY).wording, Wording::NONE);  // read
  EXPECT_EQ(finish_forecast::forecast(-1, minuteAPage, week, THURSDAY).wording, Wording::NONE);
  EXPECT_EQ(finish_forecast::forecast(40 * 61 + 1, minuteAPage, week, THURSDAY).wording, Wording::NONE);
}

// Rows kept in RTC memory are hidden only between the bar and the band, so a
// corrupted record can never blank the bar or the pet standing on it.
TEST(FinishForecast, OnlyRowsBetweenTheBarAndTheBandAreHidden) {
  constexpr int BAR_BOTTOM = 318;
  constexpr int BAND = 438;
  EXPECT_TRUE(finish_forecast::rowsHidable(370, 38, BAR_BOTTOM, BAND));
  EXPECT_TRUE(finish_forecast::rowsHidable(BAR_BOTTOM, BAND - BAR_BOTTOM, BAR_BOTTOM, BAND));
  EXPECT_FALSE(finish_forecast::rowsHidable(BAR_BOTTOM - 1, 38, BAR_BOTTOM, BAND));  // the bar's last row
  EXPECT_FALSE(finish_forecast::rowsHidable(250, 38, BAR_BOTTOM, BAND));             // the pet's rows
  EXPECT_FALSE(finish_forecast::rowsHidable(420, 19, BAR_BOTTOM, BAND));             // into the band
  EXPECT_FALSE(finish_forecast::rowsHidable(370, 0, BAR_BOTTOM, BAND));
  EXPECT_FALSE(finish_forecast::rowsHidable(-5, 38, BAR_BOTTOM, BAND));
}
