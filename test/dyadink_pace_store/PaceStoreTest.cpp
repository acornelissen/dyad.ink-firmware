// dip-7cg.42: the reading pace and log on the SD card, written beside the file
// and renamed over it, so a power loss mid-write never leaves a torn file; and
// a torn file left by an older build does not stop the log saving for good.
#include <gtest/gtest.h>

#include "PaceStore.h"
#include "stubs/HalClock.h"
#include "stubs/HalStorage.h"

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
