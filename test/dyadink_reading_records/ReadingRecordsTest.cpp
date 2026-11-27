// dip-q1f.37: the reader saves at close only the records it loaded as it
// opened. The cover layout, which keeps the log, week and pace, can change in
// the quick panel over an open book.
#include <gtest/gtest.h>

#include "dyadink/ReadingRecords.h"

using reading_records::Opened;
using reading_week::Week;

namespace {
Week readOn(const int32_t day, const uint32_t ms) {
  Week week;
  reading_week::add(week, day, ms);
  return week;
}
}  // namespace

// Opened with the records not kept, then a setting that keeps them turned on:
// what is on the card is not saved over with this session's empty records.
TEST(ReadingRecords, NotLoadedAtOpenNothingIsFedOrSaved) {
  const Opened o = reading_records::opened(false, false, false, false);
  EXPECT_FALSE(o.pace);
  EXPECT_FALSE(o.log);
  EXPECT_FALSE(o.saveLog);
  EXPECT_FALSE(reading_records::weekToSave(o, Week{}, readOn(100, 60000)));
}

// Opened with them kept, then the setting turned off: the session's reading
// is still saved into the records loaded with it, as the pet's stats are.
TEST(ReadingRecords, LoadedAtOpenTheyAreSavedWhateverTheSettingsBecome) {
  const Opened o = reading_records::opened(true, true, false, false);
  EXPECT_TRUE(o.pace);
  EXPECT_TRUE(o.log);
  EXPECT_TRUE(o.saveLog);
  EXPECT_TRUE(reading_records::weekToSave(o, readOn(100, 60000), readOn(101, 60000)));
}

TEST(ReadingRecords, TheLogOnlyNeedNotKeepThePace) {
  const Opened o = reading_records::opened(false, true, false, false);
  EXPECT_FALSE(o.pace);
  EXPECT_TRUE(o.saveLog);
}

// A file that did not check out may be another build's: kept, not saved over.
TEST(ReadingRecords, ARecordThatDidNotCheckOutIsNotSaved) {
  Opened o = reading_records::opened(true, true, true, false);
  EXPECT_TRUE(o.log);  // fed: the pet's streak reads it
  EXPECT_FALSE(o.saveLog);
  EXPECT_TRUE(o.saveWeek);
  o = reading_records::opened(true, true, false, true);
  EXPECT_TRUE(o.saveLog);
  EXPECT_FALSE(reading_records::weekToSave(o, Week{}, readOn(100, 60000)));
}

TEST(ReadingRecords, AWeekUnchangedSinceItWasLoadedIsNotWritten) {
  const Opened o = reading_records::opened(true, true, false, false);
  const Week loaded = readOn(100, 60000);
  EXPECT_FALSE(reading_records::weekToSave(o, loaded, loaded));
  EXPECT_FALSE(reading_records::weekToSave(o, Week{}, Week{}));
  Week more = loaded;
  reading_week::add(more, 100, 1);
  EXPECT_TRUE(reading_records::weekToSave(o, loaded, more));
}

TEST(ReadingRecords, WeeksAreTheSameOnlyWhenEveryFieldIs) {
  const Week a = readOn(100, 60000);
  EXPECT_TRUE(reading_week::same(a, a));
  Week b = a;
  b.firstDay = 99;
  EXPECT_FALSE(reading_week::same(a, b));
  b = a;
  b.day = 101;
  EXPECT_FALSE(reading_week::same(a, b));
  b = a;
  b.ms[reading_week::SLOTS - 1] = 1;
  EXPECT_FALSE(reading_week::same(a, b));
}
