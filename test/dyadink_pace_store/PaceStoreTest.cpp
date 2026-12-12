// dip-7cg.42: the reading pace and log on the SD card, written beside the file
// and renamed over it, so a power loss mid-write never leaves a torn file; and
// a torn file left by an older build does not stop the log saving for good.
#include <SafeWrite.h>
#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "DyadinkStores.h"
#include "PaceStore.h"
#include "stubs/HalClock.h"
#include "stubs/HalStorage.h"
#include "util/StoreRecovery.h"

namespace {
constexpr char LOG_PATH[] = "/.crosspoint/reading_log.bin";
constexpr char PACE_PATH[] = "/.crosspoint/pace.bin";

class PaceStore : public ::testing::Test {
 protected:
  void SetUp() override {
    card = FakeCard{};
    halClock.now = {};
    halClock.now.tm_year = 2026 - 1900;
    halClock.now.tm_mon = 10;
    halClock.now.tm_mday = 3;
  }
  static reading_log::Log aLog() {
    reading_log::Log log;
    log.day = pace_store::today();
    log.msToday = 25 * 60000;
    log.lastGoalDay = log.day - 1;
    log.streak = 4;
    return log;
  }
};
}  // namespace

TEST_F(PaceStore, TheLogRoundTrips) {
  pace_store::saveLog(aLog());
  bool unreadable = true;
  const auto log = pace_store::loadLog(&unreadable);
  EXPECT_FALSE(unreadable);
  EXPECT_EQ(log.msToday, 25u * 60000);
  EXPECT_EQ(log.streak, 4);
}

TEST_F(PaceStore, APowerLossMidWriteKeepsTheLastLog) {
  pace_store::saveLog(aLog());
  const std::string before = card.files[LOG_PATH];
  card.writeBudget = 5;  // the power goes five bytes in
  auto next = aLog();
  next.streak = 5;
  pace_store::saveLog(next);
  card.writeBudget = -1;
  EXPECT_EQ(card.files[LOG_PATH], before);
  EXPECT_EQ(card.files.count(std::string(LOG_PATH) + ".part"), 0u);
  bool unreadable = true;
  EXPECT_EQ(pace_store::loadLog(&unreadable).streak, 4);
  EXPECT_FALSE(unreadable);
}

TEST_F(PaceStore, ATornLogFromAnOlderBuildIsReplaced) {
  card.files[LOG_PATH] = std::string("RDL", 3);  // the short write before dip-7cg.42
  bool unreadable = true;
  pace_store::loadLog(&unreadable);
  EXPECT_FALSE(unreadable);  // so the reader saves over it
  pace_store::saveLog(aLog());
  EXPECT_EQ(pace_store::loadLog(&unreadable).streak, 4);
}

TEST_F(PaceStore, AWholeFileItCannotReadIsKept) {
  card.files[LOG_PATH] = std::string(20, 'x');  // full size, not a log it knows
  bool unreadable = false;
  pace_store::loadLog(&unreadable);
  EXPECT_TRUE(unreadable);
}

TEST_F(PaceStore, APowerLossMidWriteKeepsTheLastPace) {
  pace_store::save({20000.0f, 12});
  card.writeBudget = 3;
  pace_store::save({30000.0f, 13});
  card.writeBudget = -1;
  const auto pace = pace_store::load();
  EXPECT_FLOAT_EQ(pace.msPerPage, 20000.0f);
  EXPECT_EQ(pace.samples, 12);
}

namespace {
constexpr char PET_PATH[] = "/.crosspoint/pet_stats.bin";
}

// dip-q1f.23: the cover pet's card figures.
TEST_F(PaceStore, PetStatsRoundTrip) {
  pet_stats::Stats s;
  pet_stats::adopt(s, 2, pace_store::today());
  pet_stats::add(s, 2, pace_store::today(), 21, 90000, 2, 3);
  pace_store::savePetStats(s);
  bool unreadable = true;
  const auto back = pace_store::loadPetStats(&unreadable);
  EXPECT_FALSE(unreadable);
  EXPECT_EQ(back.pets[1].adoptedDay, pace_store::today());
  EXPECT_EQ(back.pets[1].pages, 2u);
  EXPECT_EQ(back.bestStreak, 3);
}

TEST_F(PaceStore, NoPetStatsYetIsNotAnError) {
  bool unreadable = true;
  pace_store::loadPetStats(&unreadable);
  EXPECT_FALSE(unreadable);
}

// A card error must not lose every pet's history: a file there that reads
// short or does not check out is reported, so the reader does not save over it.
TEST_F(PaceStore, PetStatsThatDoNotReadAreKept) {
  pet_stats::Stats s;
  s.pages = 1234;
  pace_store::savePetStats(s);
  const std::string whole = card.files[PET_PATH];

  card.files[PET_PATH] = whole.substr(0, whole.size() / 2);
  bool unreadable = false;
  EXPECT_EQ(pace_store::loadPetStats(&unreadable).pages, 0u);
  EXPECT_TRUE(unreadable);

  card.files[PET_PATH] = whole;
  card.files[PET_PATH][0] ^= 0xFF;  // another build's record
  unreadable = false;
  pace_store::loadPetStats(&unreadable);
  EXPECT_TRUE(unreadable);
}

namespace {
constexpr char WEEK_PATH[] = "/.crosspoint/reading_week.bin";

reading_week::Week aWeek() {
  reading_week::Week week;
  const int32_t today = pace_store::today();
  for (int32_t day = today - 5; day <= today; ++day) reading_week::add(week, day, 30 * 60000);
  return week;
}

constexpr char BOOK[] = "/books/A Book.epub";
constexpr char BOOK_CACHE[] = "/.crosspoint/epub_123";
// Where the colophon was kept before dip-2hi.17: in the book's cache.
constexpr char LEGACY_COLOPHON_PATH[] = "/.crosspoint/epub_123/colophon.bin";
const std::string COLOPHON_PATH = pace_store::colophonPath(BOOK);

colophon::Record aFinishedBook() {
  colophon::Record r = colophon::begun(true, pace_store::today() - 8);
  colophon::add(r, 6 * 60 * 60 * 1000);
  colophon::finish(r, pace_store::today());
  colophon::leftAt(r, colophon::Place::END);
  return r;
}
}  // namespace

// dip-q1f.37: the reading of the last days, for the cover's finish forecast.
TEST_F(PaceStore, TheWeekRoundTrips) {
  pace_store::saveWeek(aWeek());
  bool unreadable = true;
  const auto week = pace_store::loadWeek(&unreadable);
  EXPECT_FALSE(unreadable);
  EXPECT_EQ(week.firstDay, pace_store::today() - 5);
  EXPECT_EQ(reading_week::msOn(week, pace_store::today() - 3), 30u * 60000);
  EXPECT_EQ(reading_week::msPerDay(week, pace_store::today()), 30u * 60000);
}

// An older build never wrote one: no history, and saved over.
TEST_F(PaceStore, NoWeekYetIsNoHistory) {
  bool unreadable = true;
  const auto week = pace_store::loadWeek(&unreadable);
  EXPECT_FALSE(unreadable);
  EXPECT_EQ(week.day, reading_log::NO_DAY);
  EXPECT_EQ(reading_week::msPerDay(week, pace_store::today()), 0u);
}

TEST_F(PaceStore, ATornWeekIsReplaced) {
  pace_store::saveWeek(aWeek());
  card.files[WEEK_PATH].resize(10);
  bool unreadable = true;
  EXPECT_EQ(pace_store::loadWeek(&unreadable).day, reading_log::NO_DAY);
  EXPECT_FALSE(unreadable);
}

TEST_F(PaceStore, AWeekThatDoesNotCheckOutIsKept) {
  pace_store::saveWeek(aWeek());
  const std::string whole = card.files[WEEK_PATH];

  card.files[WEEK_PATH][0] ^= 0xFF;  // another build's record
  bool unreadable = false;
  EXPECT_EQ(pace_store::loadWeek(&unreadable).day, reading_log::NO_DAY);
  EXPECT_TRUE(unreadable);

  // Reading counted before the record began.
  card.files[WEEK_PATH] = whole;
  card.files[WEEK_PATH][card.files[WEEK_PATH].size() - 1] = 0x01;
  unreadable = false;
  EXPECT_EQ(pace_store::loadWeek(&unreadable).day, reading_log::NO_DAY);
  EXPECT_TRUE(unreadable);
}

TEST_F(PaceStore, AWeekIsNotSavedInvalid) {
  reading_week::Week bad = aWeek();
  bad.ms[7] = 60000;  // before the record began
  pace_store::saveWeek(bad);
  EXPECT_EQ(card.files.count(WEEK_PATH), 0u);
}

TEST_F(PaceStore, AWeekFromAheadOfTheClockStartsAgain) {
  pace_store::saveWeek(aWeek());
  halClock.now.tm_mday = 1;  // the clock moved back two days
  bool unreadable = true;
  EXPECT_EQ(pace_store::loadWeek(&unreadable).day, reading_log::NO_DAY);
  EXPECT_FALSE(unreadable);
}

// dip-q1f.33: a book's colophon record, kept by the book's path (dip-2hi.17).
TEST_F(PaceStore, AColophonRecordRoundTrips) {
  pace_store::saveColophon(BOOK, aFinishedBook());
  colophon::Record back;
  ASSERT_EQ(pace_store::loadColophon(BOOK, BOOK_CACHE, back, true), colophon::Stored::FOUND);
  EXPECT_EQ(back, aFinishedBook());
}

TEST_F(PaceStore, NoColophonRecordYetIsNone) {
  colophon::Record back;
  EXPECT_EQ(pace_store::loadColophon(BOOK, BOOK_CACHE, back, true), colophon::Stored::NONE);
}

TEST_F(PaceStore, AColophonRecordOfAnotherBuildIsReportedSoItIsKept) {
  pace_store::saveColophon(BOOK, aFinishedBook());
  const std::string whole = card.files[COLOPHON_PATH];
  colophon::Record back;

  card.files[COLOPHON_PATH] = whole;
  card.files[COLOPHON_PATH][0] ^= 0xFF;  // another build's record
  EXPECT_EQ(pace_store::loadColophon(BOOK, BOOK_CACHE, back, true), colophon::Stored::UNREADABLE);
  // The reader then leaves it alone (colophon::opened), so it is still there.
  const auto o = colophon::opened(colophon::Stored::UNREADABLE, back, true, pace_store::today());
  EXPECT_FALSE(o.kept);
}

TEST_F(PaceStore, APowerLossMidWriteKeepsTheLastColophonRecord) {
  pace_store::saveColophon(BOOK, colophon::begun(true, pace_store::today()));
  card.writeBudget = 6;
  pace_store::saveColophon(BOOK, aFinishedBook());
  card.writeBudget = -1;
  colophon::Record back;
  ASSERT_EQ(pace_store::loadColophon(BOOK, BOOK_CACHE, back, true), colophon::Stored::FOUND);
  EXPECT_EQ(back, colophon::begun(true, pace_store::today()));
}

TEST_F(PaceStore, AColophonRecordCutShortIsTorn) {
  pace_store::saveColophon(BOOK, aFinishedBook());
  card.files[COLOPHON_PATH].resize(card.files[COLOPHON_PATH].size() - 1);
  colophon::Record back;
  EXPECT_EQ(pace_store::loadColophon(BOOK, BOOK_CACHE, back, true), colophon::Stored::TORN);
}

TEST_F(PaceStore, AResetBetweenTheRemoveAndTheRenameIsRecovered) {
  // writeRecord had written the whole ".part" and removed the record.
  pace_store::saveColophon(BOOK, aFinishedBook());
  card.files[COLOPHON_PATH + ".part"] = card.files[COLOPHON_PATH];
  card.files.erase(COLOPHON_PATH);
  colophon::Record back;
  ASSERT_EQ(pace_store::loadColophon(BOOK, BOOK_CACHE, back, true), colophon::Stored::FOUND);
  EXPECT_EQ(back, aFinishedBook());
  EXPECT_EQ(card.files.count(COLOPHON_PATH + ".part"), 0u);
}

TEST_F(PaceStore, TheCoverOnlyReadsTheColophonRecord) {
  // Recovery is the reader's: a frame build renames nothing.
  pace_store::saveColophon(BOOK, aFinishedBook());
  card.files[COLOPHON_PATH + ".part"] = card.files[COLOPHON_PATH];
  card.files.erase(COLOPHON_PATH);
  colophon::Record back;
  EXPECT_EQ(pace_store::loadColophon(BOOK, BOOK_CACHE, back, false), colophon::Stored::NONE);
  EXPECT_EQ(card.files.count(COLOPHON_PATH + ".part"), 1u);
}

// dip-2hi.17: kept outside the cache, by the book's path.
TEST_F(PaceStore, TheColophonRecordIsKeptOutsideTheCache) {
  pace_store::saveColophon(BOOK, aFinishedBook());
  EXPECT_EQ(COLOPHON_PATH.rfind("/.crosspoint/colophons/", 0), 0u);
  EXPECT_EQ(card.files.count(LEGACY_COLOPHON_PATH), 0u);
  EXPECT_NE(pace_store::colophonPath("/books/Another Book.epub"), COLOPHON_PATH);
}

TEST_F(PaceStore, TheReaderMovesARecordStillInTheCacheOut) {
  pace_store::saveColophon(BOOK, aFinishedBook());
  card.files[LEGACY_COLOPHON_PATH] = card.files[COLOPHON_PATH];
  card.files.erase(COLOPHON_PATH);
  colophon::Record back;
  ASSERT_EQ(pace_store::loadColophon(BOOK, BOOK_CACHE, back, true), colophon::Stored::FOUND);
  EXPECT_EQ(back, aFinishedBook());
  EXPECT_EQ(card.files.count(LEGACY_COLOPHON_PATH), 0u);
  EXPECT_EQ(card.files.count(COLOPHON_PATH), 1u);
}

TEST_F(PaceStore, TheCoverReadsARecordStillInTheCacheWhereItIs) {
  pace_store::saveColophon(BOOK, aFinishedBook());
  card.files[LEGACY_COLOPHON_PATH] = card.files[COLOPHON_PATH];
  card.files.erase(COLOPHON_PATH);
  colophon::Record back;
  ASSERT_EQ(pace_store::loadColophon(BOOK, BOOK_CACHE, back, false), colophon::Stored::FOUND);
  EXPECT_EQ(back, aFinishedBook());
  EXPECT_EQ(card.files.count(LEGACY_COLOPHON_PATH), 1u);
}

TEST_F(PaceStore, ARecordOutsideTheCacheWinsOverAnOldOneInIt) {
  pace_store::saveColophon(BOOK, aFinishedBook());
  card.files[LEGACY_COLOPHON_PATH] = "stale";
  colophon::Record back;
  ASSERT_EQ(pace_store::loadColophon(BOOK, BOOK_CACHE, back, true), colophon::Stored::FOUND);
  EXPECT_EQ(back, aFinishedBook());
}

TEST_F(PaceStore, AMovedBookTakesItsColophonRecordAlong) {
  const std::string moved = "/books/Read/A Book.epub";
  pace_store::saveColophon(BOOK, aFinishedBook());
  pace_store::saveColophon(moved, colophon::begun(true, pace_store::today()));  // a book once at that path
  pace_store::moveColophon(BOOK, moved);
  colophon::Record back;
  EXPECT_EQ(pace_store::loadColophon(BOOK, "", back, true), colophon::Stored::NONE);
  ASSERT_EQ(pace_store::loadColophon(moved, "", back, true), colophon::Stored::FOUND);
  EXPECT_EQ(back, aFinishedBook());
}

TEST_F(PaceStore, ADeletedBookTakesItsColophonRecordWithIt) {
  pace_store::saveColophon(BOOK, aFinishedBook());
  card.files[COLOPHON_PATH + ".part"] = "COL";  // a write a reset cut short
  pace_store::removeColophon(BOOK);
  EXPECT_EQ(card.files.count(COLOPHON_PATH), 0u);
  EXPECT_EQ(card.files.count(COLOPHON_PATH + ".part"), 0u);
}

TEST_F(PaceStore, AMoveFinishesAWriteAResetCutShortFirst) {
  const std::string moved = "/books/Read/A Book.epub";
  pace_store::saveColophon(BOOK, aFinishedBook());
  card.files[COLOPHON_PATH + ".part"] = card.files[COLOPHON_PATH];
  card.files.erase(COLOPHON_PATH);
  pace_store::moveColophon(BOOK, moved);
  colophon::Record back;
  ASSERT_EQ(pace_store::loadColophon(moved, "", back, true), colophon::Stored::FOUND);
  EXPECT_EQ(back, aFinishedBook());
}

// The cache migration moves the record out as it renames the cache, so a
// Clear Reading Cache before the book's next open cannot take it.
TEST_F(PaceStore, ARecordIsMovedOutOfARenamedCache) {
  const std::string renamed = "/.crosspoint/epub_123_2048_1700000000";
  pace_store::saveColophon(BOOK, aFinishedBook());
  card.files[renamed + "/colophon.bin"] = card.files[COLOPHON_PATH];
  card.files.erase(COLOPHON_PATH);
  ASSERT_TRUE(pace_store::moveColophonOutOfCache(BOOK, renamed));
  EXPECT_EQ(card.files.count(renamed + "/colophon.bin"), 0u);
  colophon::Record back;
  ASSERT_EQ(pace_store::loadColophon(BOOK, "", back, true), colophon::Stored::FOUND);
  EXPECT_EQ(back, aFinishedBook());
  // No record in the cache: nothing to move.
  EXPECT_FALSE(pace_store::moveColophonOutOfCache(BOOK, renamed));
}

TEST_F(PaceStore, APartLeftBesideAWholeRecordIsDropped) {
  // The power went while the next record was written: the last one stands.
  pace_store::saveColophon(BOOK, aFinishedBook());
  card.files[COLOPHON_PATH + ".part"] = "COL";
  colophon::Record back;
  ASSERT_EQ(pace_store::loadColophon(BOOK, BOOK_CACHE, back, true), colophon::Stored::FOUND);
  EXPECT_EQ(back, aFinishedBook());
}

// dip-12m: boot recovers the stores main.cpp lists (DYADINK_STORES). A reset
// between writeRecord's remove and rename leaves only the whole ".part", so
// every /.crosspoint record PaceStore writes must be on that list.
TEST_F(PaceStore, ARecordCutBetweenTheRemoveAndTheRenameIsRecoveredAtBoot) {
  static const char* const STORES[] = {DYADINK_STORES};
  constexpr size_t COUNT = sizeof(STORES) / sizeof(STORES[0]);
  const std::string dir = "/.crosspoint/";
  const char* const records[] = {"pace.bin", "reading_log.bin", "reading_week.bin", "pet_stats.bin"};

  pace_store::save({20000.0f, 12});
  pace_store::saveLog(aLog());
  pace_store::saveWeek(reading_week::Week{});
  pet_stats::Stats stats;
  pet_stats::adopt(stats, 2, pace_store::today());
  pace_store::savePetStats(stats);

  for (const char* record : records) {
    ASSERT_EQ(card.files.count(dir + record), 1u) << record;
    card.files[dir + record + ".part"] = card.files[dir + record];
    card.files.erase(dir + record);
  }
  // The boot scan: every entry in the folder that is a listed store's temp file.
  std::vector<std::string> recover;
  for (const auto& file : card.files) {
    const int store = store_recovery::leftoverOf(file.first.substr(dir.size()).c_str(), STORES, COUNT);
    if (store >= 0) recover.push_back(dir + STORES[store]);
  }
  for (const auto& path : recover) safe_write::recoverInterrupted(path);

  for (const char* record : records) EXPECT_EQ(card.files.count(dir + record), 1u) << record << " was not recovered";
  bool unreadable = true;
  EXPECT_EQ(pace_store::loadPetStats(&unreadable).pets[1].adoptedDay, pace_store::today());
  EXPECT_FALSE(unreadable);
}
