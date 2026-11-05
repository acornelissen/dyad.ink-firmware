// dip-7cg.57: a reset between a store's remove and rename left only its
// complete temp file, read as no file at all.
#include <gtest/gtest.h>

#include "HalStorage.h"
#include "SafeWrite.h"

namespace {

class SafeWrite : public ::testing::Test {
 protected:
  void SetUp() override {
    card.files.clear();
    card.writeBudget = -1;
  }
};

TEST_F(SafeWrite, AnOrphanedTmpIsMovedIntoPlace) {
  card.files["/s/settings.json.tmp"] = "{\"a\":1}";
  EXPECT_TRUE(safe_write::recoverInterrupted("/s/settings.json"));
  EXPECT_EQ(card.files["/s/settings.json"], "{\"a\":1}");
  EXPECT_EQ(card.files.count("/s/settings.json.tmp"), 0u);
}

TEST_F(SafeWrite, AnOrphanedPartIsMovedIntoPlace) {
  card.files["/s/pace.bin.part"] = "pace";
  EXPECT_TRUE(safe_write::recoverInterrupted("/s/pace.bin"));
  EXPECT_EQ(card.files["/s/pace.bin"], "pace");
}

TEST_F(SafeWrite, AFileInPlaceIsLeftAndItsTempDropped) {
  // The write was cut short before its remove: the file in place is the good
  // one; the temp is a partial write.
  card.files["/s/settings.json"] = "good";
  card.files["/s/settings.json.tmp"] = "parti";
  EXPECT_FALSE(safe_write::recoverInterrupted("/s/settings.json"));
  EXPECT_EQ(card.files["/s/settings.json"], "good");
  EXPECT_EQ(card.files.count("/s/settings.json.tmp"), 0u);
}

TEST_F(SafeWrite, NothingToRecover) { EXPECT_FALSE(safe_write::recoverInterrupted("/s/none.json")); }

}  // namespace
