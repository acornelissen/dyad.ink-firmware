// dip-2hi.11: the reader's records as one object: what load() keeps, what a
// turn feeds, and what save() writes. dip-q1f.37: the reader saves at close
// only the records it loaded as it opened; the cover layout, which keeps the
// log, week and pace, can change in the quick panel over an open book.
#include <HalClock.h>
#include <HalStorage.h>
#include <gtest/gtest.h>

#include "PaceStore.h"
#include "ReaderRecords.h"

using reader_records::Opened;
using reader_records::Records;
using reader_records::Settings;
using reading_week::Week;

namespace {
const std::string BOOK = "/books/A Book.epub";
const std::string BOOK_CACHE = "/.crosspoint/epub_1";
constexpr char LOG_PATH[] = "/.crosspoint/reading_log.bin";

Week readOn(const int32_t day, const uint32_t ms) {
  Week week;
  reading_week::add(week, day, ms);
  return week;
}

class ReaderRecordsTest : public ::testing::Test {
 protected:
  void SetUp() override {
    card = FakeCard{};
    halClock.now = {};
    halClock.now.tm_year = 2026 - 1900;
    halClock.now.tm_mon = 10;
    halClock.now.tm_mday = 3;
  }
  static Settings everything() {
    Settings s;
    s.paceKept = true;
    s.logKept = true;
    s.coverPet = 1;
    s.colophon = true;
    s.goalMs = 30 * 60000;
    return s;
  }
  // Three 20 s two-page turns, from 0 ms: the pace is known.
  static void read(Records& r, const Settings& s) {
    r.restartPace(0);
    for (uint32_t i = 1; i <= 3; ++i) r.turned(s, i * 20000, 2);
  }
};
}  // namespace

TEST_F(ReaderRecordsTest, ATurnFeedsEveryRecordAndSaveWritesThem) {
  Records r;
  r.load(everything(), BOOK, BOOK_CACHE);
  r.restartPace(0);
  EXPECT_EQ(r.turned(everything(), 20000, 2), 20000u);
  r.save(everything(), BOOK, false, colophon::Place::ELSEWHERE);

  EXPECT_EQ(pace_store::loadLog().msToday, 20000u);
  EXPECT_EQ(pace_store::loadWeek().ms[0], 20000u);
  EXPECT_EQ(pace_store::loadPetStats().pages, 2u);
  colophon::Record record;
  ASSERT_EQ(pace_store::loadColophon(BOOK, BOOK_CACHE, record, false), colophon::Stored::FOUND);
  EXPECT_EQ(record.seconds, 20u);
  EXPECT_EQ(pace_store::load().samples, 2);  // the pace was kept
}

TEST_F(ReaderRecordsTest, TheSettingsAtLoadDecideWhatIsKept) {
  Settings off;  // everything off
  Records r;
  r.load(off, BOOK, BOOK_CACHE);
  read(r, everything());  // settings turned on over the open book
  r.save(everything(), BOOK, false, colophon::Place::ELSEWHERE);
  EXPECT_TRUE(card.files.empty());  // nothing was loaded, so nothing is written over the card
}

TEST_F(ReaderRecordsTest, ALogThatWouldNotLoadIsNotSavedOver) {
  card.files[LOG_PATH] = std::string(20, 'x');
  const std::string before = card.files[LOG_PATH];
  Records r;
  r.load(everything(), BOOK, BOOK_CACHE);
  read(r, everything());
  r.save(everything(), BOOK, false, colophon::Place::ELSEWHERE);
  EXPECT_EQ(card.files[LOG_PATH], before);
}

TEST_F(ReaderRecordsTest, ASessionWithNoReadingWritesNoWeek) {
  Records r;
  r.load(everything(), BOOK, BOOK_CACHE);
  r.save(everything(), BOOK, false, colophon::Place::ELSEWHERE);
  EXPECT_EQ(pace_store::loadWeek().day, reading_log::NO_DAY);
}

TEST_F(ReaderRecordsTest, TheEndOfTheBookFinishesIt) {
  Records r;
  r.load(everything(), BOOK, BOOK_CACHE);
  r.noteEnd(false);
  r.save(everything(), BOOK, false, colophon::Place::ELSEWHERE);
  colophon::Record record;
  ASSERT_EQ(pace_store::loadColophon(BOOK, BOOK_CACHE, record, false), colophon::Stored::FOUND);
  EXPECT_FALSE(record.flags & colophon::FINISHED);

  r.noteEnd(true);
  r.save(everything(), BOOK, true, colophon::Place::END);
  ASSERT_EQ(pace_store::loadColophon(BOOK, BOOK_CACHE, record, false), colophon::Stored::FOUND);
  EXPECT_TRUE(record.flags & colophon::FINISHED);
  EXPECT_TRUE(record.flags & colophon::CARD);
}

TEST_F(ReaderRecordsTest, NoBookKeepsNoColophon) {
  Records r;
  r.load(everything(), std::string(), std::string());
  r.save(everything(), std::string(), true, colophon::Place::END);
  colophon::Record record;
  EXPECT_EQ(pace_store::loadColophon(BOOK, BOOK_CACHE, record, false), colophon::Stored::NONE);
}

TEST_F(ReaderRecordsTest, RestoreUndoesTheTurnsAfterASnapshot) {
  Records r;
  r.load(everything(), BOOK, BOOK_CACHE);
  r.restartPace(0);
  const auto before = r.snapshot();
  r.turned(everything(), 20000, 2);
  r.restore(before);
  r.save(everything(), BOOK, false, colophon::Place::ELSEWHERE);
  EXPECT_EQ(pace_store::loadLog().msToday, 0u);
  colophon::Record record;
  ASSERT_EQ(pace_store::loadColophon(BOOK, BOOK_CACHE, record, false), colophon::Stored::FOUND);
  EXPECT_EQ(record.seconds, 0u);
}

// Opened with the records not kept, then a setting that keeps them turned on:
// what is on the card is not saved over with this session's empty records.
TEST(OpenedRecords, NotLoadedAtOpenNothingIsFedOrSaved) {
  const Opened o = reader_records::opened(false, false, false, false);
  EXPECT_FALSE(o.pace);
  EXPECT_FALSE(o.log);
  EXPECT_FALSE(o.saveLog);
  EXPECT_FALSE(reader_records::weekToSave(o, Week{}, readOn(100, 60000)));
}

// Opened with them kept, then the setting turned off: the session's reading
// is still saved into the records loaded with it, as the pet's stats are.
TEST(OpenedRecords, LoadedAtOpenTheyAreSavedWhateverTheSettingsBecome) {
  const Opened o = reader_records::opened(true, true, false, false);
  EXPECT_TRUE(o.pace);
  EXPECT_TRUE(o.log);
  EXPECT_TRUE(o.saveLog);
  EXPECT_TRUE(reader_records::weekToSave(o, readOn(100, 60000), readOn(101, 60000)));
}

TEST(OpenedRecords, TheLogOnlyNeedNotKeepThePace) {
  const Opened o = reader_records::opened(false, true, false, false);
  EXPECT_FALSE(o.pace);
  EXPECT_TRUE(o.saveLog);
}

// A file that did not check out may be another build's: kept, not saved over.
TEST(OpenedRecords, ARecordThatDidNotCheckOutIsNotSaved) {
  Opened o = reader_records::opened(true, true, true, false);
  EXPECT_TRUE(o.log);  // fed: the pet's streak reads it
  EXPECT_FALSE(o.saveLog);
  EXPECT_TRUE(o.saveWeek);
  o = reader_records::opened(true, true, false, true);
  EXPECT_TRUE(o.saveLog);
  EXPECT_FALSE(reader_records::weekToSave(o, Week{}, readOn(100, 60000)));
}

TEST(OpenedRecords, AWeekUnchangedSinceItWasLoadedIsNotWritten) {
  const Opened o = reader_records::opened(true, true, false, false);
  const Week loaded = readOn(100, 60000);
  EXPECT_FALSE(reader_records::weekToSave(o, loaded, loaded));
  EXPECT_FALSE(reader_records::weekToSave(o, Week{}, Week{}));
  Week more = loaded;
  reading_week::add(more, 100, 1);
  EXPECT_TRUE(reader_records::weekToSave(o, loaded, more));
}

TEST(OpenedRecords, WeeksAreTheSameOnlyWhenEveryFieldIs) {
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

// dip-b29: the reader feeds a forward turn to Records only when a record is
// kept. The Dyadell theme keeps the log alone (home_place::readingLogKept),
// and Home's "today" must then count.
TEST(TurnsFeedRecords, EachKeptRecordIsFed) {
  EXPECT_FALSE(reader_records::feedsTurns(Settings{}));
  Settings s;
  s.paceKept = true;
  EXPECT_TRUE(reader_records::feedsTurns(s));
  s = Settings{};
  s.logKept = true;
  EXPECT_TRUE(reader_records::feedsTurns(s));
  s = Settings{};
  s.colophon = true;
  EXPECT_TRUE(reader_records::feedsTurns(s));
}

TEST_F(ReaderRecordsTest, TodayCountsWithOnlyTheLogKept) {
  Settings logOnly;
  logOnly.logKept = true;
  logOnly.goalMs = 30 * 60000;
  Records r;
  r.load(logOnly, BOOK, BOOK_CACHE);
  r.restartPace(0);
  // What the reader does for a forward turn.
  if (reader_records::feedsTurns(logOnly)) {
    r.turned(logOnly, 20000, 2);
  } else {
    r.restartPace(20000);
  }
  r.save(logOnly, BOOK, false, colophon::Place::ELSEWHERE);
  EXPECT_EQ(pace_store::loadLog().msToday, 20000u);
}
