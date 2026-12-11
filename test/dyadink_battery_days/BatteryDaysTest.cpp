// dip-q1f.13: days of battery left, from the charge level over time.
#include <gtest/gtest.h>

#include "dyadink/BatteryDays.h"

using battery_days::State;

namespace {
constexpr int64_t HOUR = 3600;
constexpr int64_t DAY = 24 * HOUR;
constexpr int64_t T0 = 1790000000;  // 2026
}  // namespace

TEST(BatteryDays, UnknownUntilAFairDropIsSeen) {
  State s;
  battery_days::observe(s, T0, 80, false);
  EXPECT_EQ(battery_days::daysLeft(s, 80), -1);
  battery_days::observe(s, T0 + 2 * HOUR, 78, false);  // too soon
  EXPECT_EQ(battery_days::daysLeft(s, 78), -1);
  battery_days::observe(s, T0 + DAY, 70, false);  // 10 % in a day
  EXPECT_EQ(battery_days::daysLeft(s, 70), 7);
}

TEST(BatteryDays, FollowsAChangeOfUseGradually) {
  State s;
  battery_days::observe(s, T0, 90, false);
  battery_days::observe(s, T0 + DAY, 80, false);      // 10 %/day
  battery_days::observe(s, T0 + 2 * DAY, 60, false);  // 20 %/day
  const int days = battery_days::daysLeft(s, 60);
  EXPECT_LT(days, 6);  // 60 at 10 %/day
  EXPECT_GT(days, 3);  // 60 at 20 %/day
}

TEST(BatteryDays, ChargingRestartsTheMeasureButKeepsTheRate) {
  State s;
  battery_days::observe(s, T0, 90, false);
  battery_days::observe(s, T0 + DAY, 80, false);  // 10 %/day
  battery_days::observe(s, T0 + DAY + HOUR, 85, true);
  battery_days::observe(s, T0 + DAY + 2 * HOUR, 100, false);  // off the charger
  EXPECT_EQ(battery_days::daysLeft(s, 100), 10);
  // The time on the charger is not counted as drain.
  battery_days::observe(s, T0 + DAY + 8 * HOUR, 100, false);
  EXPECT_EQ(battery_days::daysLeft(s, 100), 10);
}

TEST(BatteryDays, ALowDrainStillGivesAnAnswerAfterAFewDays) {
  State s;
  battery_days::observe(s, T0, 90, false);
  battery_days::observe(s, T0 + 3 * DAY, 89, false);  // 1 % in three days
  EXPECT_EQ(battery_days::daysLeft(s, 89), battery_days::MAX_DAYS);
}

TEST(BatteryDays, ClockGoingBackOrUnsetRestartsTheMeasure) {
  State s;
  battery_days::observe(s, T0, 90, false);
  battery_days::observe(s, T0 - DAY, 70, false);  // set back
  EXPECT_EQ(battery_days::daysLeft(s, 70), -1);
  battery_days::observe(s, 0, 60, false);  // no trusted time: ignored
  battery_days::observe(s, T0 - DAY + DAY, 60, false);
  EXPECT_EQ(battery_days::daysLeft(s, 60), 6);  // 10 % in a day from the new start
}

TEST(BatteryDays, UnknownChargeIsIgnored) {
  State s;
  battery_days::observe(s, T0, -1, false);
  EXPECT_EQ(s.anchorEpoch, 0);
  EXPECT_EQ(battery_days::daysLeft(s, -1), -1);
}

TEST(BatteryDays, SavedStatesAreValidated) {
  State s;
  battery_days::observe(s, T0, 90, false);
  battery_days::observe(s, T0 + DAY, 80, false);
  EXPECT_TRUE(battery_days::valid(s));
  State bad = s;
  bad.percentPerDay = -1;
  EXPECT_FALSE(battery_days::valid(bad));
  bad = s;
  bad.anchorPercent = 101;
  EXPECT_FALSE(battery_days::valid(bad));
  bad = s;
  bad.percentPerDay = 0.0f / 0.0f;
  EXPECT_FALSE(battery_days::valid(bad));
}

TEST(BatteryDays, DaysDockedAtFullAreNotDrain) {
  State s;
  battery_days::observe(s, T0, 90, false);
  battery_days::observe(s, T0 + DAY, 80, false);  // 10 %/day
  // Four days on the cable at full: charging done, still on the cable.
  for (int h = 1; h <= 96; ++h) battery_days::observe(s, T0 + DAY + h * HOUR, 100, true);
  EXPECT_EQ(s.samples, 1);                                    // no zero-drain sample from the dock
  battery_days::observe(s, T0 + 5 * DAY + HOUR, 100, false);  // unplugged
  EXPECT_EQ(battery_days::daysLeft(s, 100), 10);
}

TEST(BatteryDays, ATinyRateStaysInRange) {
  State s;
  s.samples = 1;
  s.percentPerDay = 1e-30f;
  EXPECT_EQ(battery_days::daysLeft(s, 100), battery_days::MAX_DAYS);
}

TEST(BatteryDays, AFullChargeIsNotTimed) {
  // The gauge stops at 100: time at full says nothing about drain.
  State s;
  battery_days::observe(s, T0, 100, false);
  battery_days::observe(s, T0 + 3 * DAY, 100, false);
  EXPECT_EQ(s.samples, 0);
  battery_days::observe(s, T0 + 3 * DAY + HOUR, 99, false);  // the measure starts here
  battery_days::observe(s, T0 + 4 * DAY + HOUR, 89, false);
  EXPECT_EQ(battery_days::daysLeft(s, 89), 8);  // 10 %/day, not 11 % over four days
}

TEST(BatteryDays, ThresholdsAreTheStatedOnes) {
  State s;
  battery_days::observe(s, T0, 90, false);
  battery_days::observe(s, T0 + 5 * HOUR, 80, false);  // a big fall, too soon
  EXPECT_EQ(s.samples, 0);
  State t;
  battery_days::observe(t, T0, 90, false);
  battery_days::observe(t, T0 + 7 * HOUR, 89, false);  // long enough, too small a fall
  EXPECT_EQ(t.samples, 0);
  battery_days::observe(t, T0 + 7 * HOUR, 88, false);  // 2 % in 7 h
  EXPECT_EQ(t.samples, 1);
}

TEST(BatteryDays, EachDaysRateWeighsThreeTenths) {
  State s;
  battery_days::observe(s, T0, 90, false);
  battery_days::observe(s, T0 + DAY, 80, false);      // 10 %/day
  battery_days::observe(s, T0 + 2 * DAY, 60, false);  // 20 %/day
  EXPECT_NEAR(s.percentPerDay, 10 + 0.3f * (20 - 10), 1e-3);
}

TEST(BatteryDays, CableIsPowerGoodOrCharging) {
  EXPECT_TRUE(battery_days::onCable(true, true, true, false));    // charge done, cable in
  EXPECT_TRUE(battery_days::onCable(true, true, false, false));   // charging held off
  EXPECT_TRUE(battery_days::onCable(false, false, true, true));   // charging, power-good unknown
  EXPECT_FALSE(battery_days::onCable(true, false, true, false));  // off the cable
  EXPECT_FALSE(battery_days::onCable(false, true, false, true));  // nothing known
}

TEST(BatteryDays, TurnedOffAndOnAgainStartsAfresh) {
  // While off nothing is watched: a charge and a fast drain can happen
  // unseen, so the stretch from before must not count.
  State s;
  battery_days::observe(s, T0, 90, false);
  battery_days::observe(s, T0 + DAY, 80, false);  // 10 %/day
  battery_days::pause(s);
  battery_days::observe(s, T0 + 4 * DAY, 70, false);  // three days unseen
  EXPECT_EQ(battery_days::daysLeft(s, 70), 7);        // still 10 %/day
  battery_days::observe(s, T0 + 5 * DAY, 50, false);  // 20 %/day from the fresh start
  EXPECT_LT(battery_days::daysLeft(s, 50), 5);
}

TEST(BatteryDays, TheCableWithAnUnknownChargeStillBreaksTheStretch) {
  State s;
  battery_days::observe(s, T0, 90, false);
  battery_days::observe(s, T0 + DAY, 80, false);        // 10 %/day
  battery_days::observe(s, T0 + DAY + HOUR, -1, true);  // the gauge did not answer
  battery_days::observe(s, T0 + 2 * DAY, 70, false);    // after a charge it never read
  EXPECT_EQ(battery_days::daysLeft(s, 70), 7);          // still 10 %/day, not 10 % over a day plus charging
}

TEST(BatteryDays, DrainBeforeATopUpStillCounts) {
  // Each day: an evening's reading takes 6 %, then a short top-up of 6 %
  // on the cable; the night and day asleep take 2 %. Real use: 8 % over the
  // 23 hours off the cable, 8.3 %/day.
  State s;
  int level = 80;
  int64_t t = T0;
  battery_days::observe(s, t, level, false);
  for (int day = 0; day < 10; ++day) {
    for (int h = 0; h < 2; ++h) {  // reading, awake
      t += HOUR;
      level -= 3;
      battery_days::observe(s, t, level, false);
    }
    t += HOUR;  // the top-up
    level += 6;
    battery_days::observe(s, t, level, true);
    for (int h = 0; h < 21; ++h) {  // asleep, seen at each hourly wake
      t += HOUR;
      if (h % 10 == 9) --level;
      battery_days::observe(s, t, level, false);
    }
  }
  EXPECT_EQ(battery_days::daysLeft(s, 80), 9);  // 80 % at 8.3 %/day
}

TEST(BatteryDays, AShortRateWeighsLess) {
  State s;
  battery_days::observe(s, T0, 90, false);
  battery_days::observe(s, T0 + DAY, 80, false);             // 10 %/day over a day
  battery_days::observe(s, T0 + DAY + 6 * HOUR, 70, false);  // 40 %/day over six hours
  EXPECT_NEAR(s.percentPerDay, 10 + 0.3f / 4 * (40 - 10), 1e-3);
}

TEST(BatteryDays, AnUnseenTopUpKeepsTheFallBeforeIt) {
  // Asleep, a top-up between two hourly wakes is never seen on the cable: the
  // rise is not counted, the fall before it is.
  State s;
  battery_days::observe(s, T0, 80, false);
  battery_days::observe(s, T0 + 3 * HOUR, 79, false);
  battery_days::observe(s, T0 + 4 * HOUR, 85, false);  // topped up unseen
  battery_days::observe(s, T0 + 7 * HOUR, 84, false);
  EXPECT_EQ(s.samples, 1);  // 2 % over the 6 hours counted
  EXPECT_NEAR(s.percentPerDay, 8.0f, 1e-3);
}

TEST(BatteryDays, AChargerWakeKeepsTheFallBeforeIt) {
  // Plugged in while asleep: the charger wake breaks the stretch only.
  State s;
  battery_days::observe(s, T0, 80, false);
  battery_days::observe(s, T0 + 3 * HOUR, 79, false);
  battery_days::breakStretch(s);                       // the charger wake
  battery_days::observe(s, T0 + 4 * HOUR, 90, false);  // unplugged
  battery_days::observe(s, T0 + 7 * HOUR, 89, false);
  EXPECT_EQ(s.samples, 1);  // 2 % over the 6 hours counted
  EXPECT_NEAR(s.percentPerDay, 8.0f, 1e-3);
}

TEST(BatteryDays, AFlickerOfOneIsNotDrain) {
  // The gauge rounds: a level near 79.5 reads 80, 79, 80, 79 ...
  State s;
  battery_days::observe(s, T0, 80, false);
  for (int m = 1; m <= 6 * 60; ++m) battery_days::observe(s, T0 + m * 60, m % 2 ? 79 : 80, false);
  EXPECT_EQ(s.fallSum, 1);
  EXPECT_EQ(s.samples, 0);
}

TEST(BatteryDays, AHugeSavedSumIsInvalid) {
  State s;
  s.spanSum = INT64_MAX;
  EXPECT_FALSE(battery_days::valid(s));
}

TEST(BatteryDays, AFlickerToFullIsNotTimed) {
  // From 99 a reading of 100 starts afresh: time at full is never counted.
  State s;
  battery_days::observe(s, T0, 99, false);
  battery_days::observe(s, T0 + HOUR, 100, false);
  battery_days::observe(s, T0 + 3 * DAY, 100, false);
  battery_days::observe(s, T0 + 3 * DAY + HOUR, 99, false);
  EXPECT_EQ(s.spanSum, 0);
  EXPECT_EQ(s.samples, 0);
}
