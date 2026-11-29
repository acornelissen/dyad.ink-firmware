#pragma once

#include <cstdint>

// The RTC record a silent restart (SilentRestart.h) leaves for the next boot.
constexpr uint32_t SILENT_REBOOT_MAGIC = 0xC1EAB007;
constexpr uint32_t SILENT_REBOOT_TARGET_HOME = 0;
constexpr uint32_t SILENT_REBOOT_TARGET_READER = 1;
constexpr uint32_t SILENT_REBOOT_TARGET_SETTINGS = 2;
constexpr uint32_t SILENT_REBOOT_TARGET_JOIN_NETWORK = 3;
constexpr uint32_t SILENT_REBOOT_TARGET_MAX = SILENT_REBOOT_TARGET_JOIN_NETWORK;
constexpr uint32_t SILENT_REBOOT_LIGHT_ON = 1U << 0;
constexpr uint32_t SILENT_REBOOT_SUPPRESS_POWER = 1U << 1;

struct SilentRebootRecord {
  bool silent = false;
  uint32_t target = SILENT_REBOOT_TARGET_HOME;
  bool lightOn = false;
  bool suppressPower = false;

  // RTC_NOINIT memory is uninitialized on cold boot, so the magic must match
  // and an unknown target falls back to home. Only a software restart may use
  // the record: a panic or watchdog reset before ESP.restart(), or before the
  // next boot clears it, leaves it armed.
  static constexpr SilentRebootRecord read(const uint32_t magic, const uint32_t target, const uint32_t payload,
                                           const bool softwareRestart) {
    SilentRebootRecord record;
    record.silent = softwareRestart && magic == SILENT_REBOOT_MAGIC;
    if (!record.silent) return record;
    record.target = target <= SILENT_REBOOT_TARGET_MAX ? target : SILENT_REBOOT_TARGET_HOME;
    record.lightOn = (payload & SILENT_REBOOT_LIGHT_ON) != 0;
    record.suppressPower = (payload & SILENT_REBOOT_SUPPRESS_POWER) != 0;
    return record;
  }
};
