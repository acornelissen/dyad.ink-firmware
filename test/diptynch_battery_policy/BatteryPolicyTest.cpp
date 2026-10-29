// Diptynch low-battery policy (FW-09).
#include <gtest/gtest.h>

#include "diptynch/BatteryPolicy.h"

using battery_policy::Action;
using battery_policy::Reading;

namespace {
Reading battery(uint16_t percent, uint16_t mv = 3800) { return {true, percent, true, mv, false}; }
Reading usb(uint16_t percent, uint16_t mv = 3800) { return {true, percent, true, mv, true}; }
}  // namespace

TEST(BatteryPolicy, HealthyBatteryDoesNothing) {
  battery_policy::State s;
  EXPECT_EQ(battery_policy::assess(s, battery(80)), Action::None);
  EXPECT_EQ(battery_policy::assess(s, battery(11)), Action::None);
}

TEST(BatteryPolicy, WarnsOnceAtTenPercent) {
  battery_policy::State s;
  EXPECT_EQ(battery_policy::assess(s, battery(10)), Action::Warn);
  EXPECT_EQ(battery_policy::assess(s, battery(9)), Action::None);
  EXPECT_EQ(battery_policy::assess(s, battery(8)), Action::None);
}

TEST(BatteryPolicy, WarnsAgainOnlyAfterChargingBackAboveFifteen) {
  battery_policy::State s;
  EXPECT_EQ(battery_policy::assess(s, battery(10)), Action::Warn);
  EXPECT_EQ(battery_policy::assess(s, battery(14)), Action::None);
  EXPECT_EQ(battery_policy::assess(s, battery(10)), Action::None);  // still the same low spell
  EXPECT_EQ(battery_policy::assess(s, usb(16)), Action::None);
  EXPECT_EQ(battery_policy::assess(s, battery(10)), Action::Warn);
}

TEST(BatteryPolicy, ShutsDownOnTwoLowReadingsInARow) {
  battery_policy::State s;
  s.warned = true;
  EXPECT_EQ(battery_policy::assess(s, battery(3)), Action::None);  // one reading may be a sag
  EXPECT_EQ(battery_policy::assess(s, battery(3)), Action::Shutdown);
}

TEST(BatteryPolicy, ARecoveredReadingResetsTheCount) {
  battery_policy::State s;
  s.warned = true;
  EXPECT_EQ(battery_policy::assess(s, battery(3)), Action::None);
  EXPECT_EQ(battery_policy::assess(s, battery(4)), Action::None);
  EXPECT_EQ(battery_policy::assess(s, battery(3)), Action::None);
}

TEST(BatteryPolicy, LowVoltageShutsDownEvenIfTheGaugeDisagrees) {
  battery_policy::State s;
  s.warned = true;
  EXPECT_EQ(battery_policy::assess(s, battery(40, 3290)), Action::None);
  EXPECT_EQ(battery_policy::assess(s, battery(40, 3290)), Action::Shutdown);
}

TEST(BatteryPolicy, NeverShutsDownOnUsb) {
  battery_policy::State s;
  for (int i = 0; i < 5; ++i) EXPECT_NE(battery_policy::assess(s, usb(1, 3200)), Action::Shutdown);
}

TEST(BatteryPolicy, UnknownReadingsDoNothing) {
  battery_policy::State s;
  const Reading none{false, 0, false, 0, false};
  for (int i = 0; i < 3; ++i) EXPECT_EQ(battery_policy::assess(s, none), Action::None);
}
