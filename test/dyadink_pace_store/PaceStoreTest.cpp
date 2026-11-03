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
