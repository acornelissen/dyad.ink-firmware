// The silent-restart record read at boot: what it carries across an
// ESP.restart(), and which resets may not use it.
#include <gtest/gtest.h>

#include "util/SilentRebootRecord.h"

namespace {
constexpr uint32_t LIGHT_AND_SUPPRESS = SILENT_REBOOT_LIGHT_ON | SILENT_REBOOT_SUPPRESS_POWER;
}  // namespace

TEST(SilentRebootRecord, SoftwareRestartCarriesTheRecord) {
  const auto record =
      SilentRebootRecord::read(SILENT_REBOOT_MAGIC, SILENT_REBOOT_TARGET_READER, LIGHT_AND_SUPPRESS, true);
  EXPECT_TRUE(record.silent);
  EXPECT_EQ(record.target, SILENT_REBOOT_TARGET_READER);
  EXPECT_TRUE(record.lightOn);
  EXPECT_TRUE(record.suppressPower);
}

TEST(SilentRebootRecord, SoftwareRestartWithTheLightOff) {
  const auto record = SilentRebootRecord::read(SILENT_REBOOT_MAGIC, SILENT_REBOOT_TARGET_HOME, 0, true);
  EXPECT_TRUE(record.silent);
  EXPECT_FALSE(record.lightOn);
  EXPECT_FALSE(record.suppressPower);
}

// A panic, abort or watchdog reset after the record was armed, or in the
// next boot before it is cleared, leaves it in RTC memory. That reset is not
// the restart that armed it. It gets a normal boot, with the light from the settings.
TEST(SilentRebootRecord, OtherResetIgnoresAnArmedRecord) {
  const auto record =
      SilentRebootRecord::read(SILENT_REBOOT_MAGIC, SILENT_REBOOT_TARGET_SETTINGS, LIGHT_AND_SUPPRESS, false);
  EXPECT_FALSE(record.silent);
  EXPECT_EQ(record.target, SILENT_REBOOT_TARGET_HOME);
  EXPECT_FALSE(record.lightOn);
  EXPECT_FALSE(record.suppressPower);
}

TEST(SilentRebootRecord, NoMagicIsANormalBoot) {
  const auto record = SilentRebootRecord::read(0xDEADBEEF, SILENT_REBOOT_TARGET_READER, LIGHT_AND_SUPPRESS, true);
  EXPECT_FALSE(record.silent);
  EXPECT_EQ(record.target, SILENT_REBOOT_TARGET_HOME);
  EXPECT_FALSE(record.lightOn);
  EXPECT_FALSE(record.suppressPower);
}

TEST(SilentRebootRecord, UnknownTargetGoesHome) {
  const auto record = SilentRebootRecord::read(SILENT_REBOOT_MAGIC, SILENT_REBOOT_TARGET_MAX + 1, 0, true);
  EXPECT_TRUE(record.silent);
  EXPECT_EQ(record.target, SILENT_REBOOT_TARGET_HOME);
}
