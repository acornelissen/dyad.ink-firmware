// dip-7cg.36, spec INP-02: the keys wake the board while the lid is open; with
// it closed only opening it does. ext1 takes one level for every pin.
#include <gtest/gtest.h>

#include "LidWake.h"

namespace {
constexpr int8_t LID = 7;  // DRV5032 push-pull, LOW = closed
constexpr int8_t KEYS[] = {0, 1, 5, 6, 2, 4};
constexpr uint64_t KEY_MASK = (1ULL << 0) | (1ULL << 1) | (1ULL << 5) | (1ULL << 6) | (1ULL << 2) | (1ULL << 4);
const bool NONE_HELD[6] = {};
}  // namespace

TEST(LidWake, OpenLidWakesOnClosingOrAnyKey) {
  const auto a = lid_wake::arming(LID, false, false, KEYS, NONE_HELD, 6);
  EXPECT_TRUE(a.wakeLow);
  EXPECT_EQ(a.mask, (1ULL << LID) | KEY_MASK);
}

TEST(LidWake, ClosedLidWakesOnOpeningOnly) {
  const auto a = lid_wake::arming(LID, false, true, KEYS, NONE_HELD, 6);
  EXPECT_FALSE(a.wakeLow);
  EXPECT_EQ(a.mask, 1ULL << LID);
}

TEST(LidWake, AHeldKeyIsLeftOutSoItCannotWakeAtOnce) {
  const bool held[6] = {false, true, false, false, false, false};  // SELECT still down
  const auto a = lid_wake::arming(LID, false, false, KEYS, held, 6);
  EXPECT_EQ(a.mask, (1ULL << LID) | (KEY_MASK & ~(1ULL << 1)));
}

TEST(LidWake, UnassignedKeysAreSkipped) {
  const int8_t keys[] = {0, -1};
  const bool held[2] = {};
  EXPECT_EQ(lid_wake::arming(LID, false, false, keys, held, 2).mask, (1ULL << LID) | 1ULL);
}

TEST(LidWake, AClosedHighSensorIsMirrored) {
  // Closed reads HIGH: open, it wakes on HIGH, which keys pulled low can't share.
  const auto open = lid_wake::arming(LID, true, false, KEYS, NONE_HELD, 6);
  EXPECT_FALSE(open.wakeLow);
  EXPECT_EQ(open.mask, 1ULL << LID);
}
