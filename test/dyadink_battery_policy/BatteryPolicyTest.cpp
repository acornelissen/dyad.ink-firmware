// dyad.ink low-battery policy (FW-09).
#include <gtest/gtest.h>

#include "dyadink/BatteryPolicy.h"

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

// dip-7cg.37 (Albert, 2026-11-03): an unreadable gauge never shuts the board
// down, since one I2C glitch would switch off a working reader, but says so
// once; BUVLO still protects the cell.
TEST(BatteryPolicy, AnUnreadableGaugeSaysSoOnceAndNeverShutsDown) {
  battery_policy::State s;
  const Reading none{false, 0, false, 0, false};
  EXPECT_EQ(battery_policy::assess(s, none), Action::Unknown);
  for (int i = 0; i < 3; ++i) EXPECT_EQ(battery_policy::assess(s, none), Action::None);
}

TEST(BatteryPolicy, AGaugeLostAgainAfterReadingSaysSoAgain) {
  battery_policy::State s;
  const Reading none{false, 0, false, 0, false};
  EXPECT_EQ(battery_policy::assess(s, none), Action::Unknown);
  EXPECT_EQ(battery_policy::assess(s, battery(80)), Action::None);
  EXPECT_EQ(battery_policy::assess(s, none), Action::Unknown);
}

TEST(BatteryPolicy, OneKnownValueIsEnough) {
  battery_policy::State s;
  EXPECT_EQ(battery_policy::assess(s, {false, 0, true, 3800, false}), Action::None);
  EXPECT_EQ(battery_policy::assess(s, {true, 80, false, 0, false}), Action::None);
}

TEST(BatteryPolicy, NothingToSayOnUsb) {
  battery_policy::State s;
  EXPECT_EQ(battery_policy::assess(s, {false, 0, false, 0, true}), Action::None);
}

TEST(BatteryPolicy, OnlyAValidReadingOnUsbRearmsTheUnknownWarning) {
  battery_policy::State s;
  const Reading none{false, 0, false, 0, false};
  EXPECT_EQ(battery_policy::assess(s, none), Action::Unknown);
  EXPECT_EQ(battery_policy::assess(s, {false, 0, false, 0, true}), Action::None);
  EXPECT_EQ(battery_policy::assess(s, none), Action::None);
  EXPECT_EQ(battery_policy::assess(s, usb(75)), Action::None);
  EXPECT_EQ(battery_policy::assess(s, none), Action::Unknown);
}
