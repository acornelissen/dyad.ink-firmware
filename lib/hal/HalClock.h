#pragma once

#include <Arduino.h>
#include <Rtc.h>

class HalClock;
extern HalClock halClock;  // Singleton

class HalClock {
  bool _available = false;
  mutable Rtc _sdkRtc;
  // The RTC keeps UTC; local time comes from newlib's localtime_r under the
  // POSIX TZ rule set via setTimezone(), so zones with DST are correct
  // year-round. Cached as a UTC epoch to keep the RTC bus quiet.
  mutable time_t _cachedUtc = 0;
  mutable bool _hasCachedTime = false;
  mutable unsigned long _lastPollMs = 0;
  mutable unsigned long _lastReadMs = 0;  // millis() of the last successful chip read

  static constexpr unsigned long CLOCK_POLL_MS = 10000;  // 10 seconds

  // The cached UTC epoch, refreshed from the chip every CLOCK_POLL_MS unless a fresh read is requested.
  bool cachedUtc(time_t& out, bool fresh = false) const;

 public:
  // Call after BoardConfig has selected the active device.
  void begin();

  // True if an RTC is present on this device
  bool isAvailable() const { return _available; }
  // RV-3032 boards: CLKOUT verified at 1 Hz (it drives dyad.ink's cover display EXTCOMIN).
  bool oneHzClockOut() const { return _available && _sdkRtc.oneHzClockOut(); }
  // RV-3032 boards: the minute pulse on INT (dyad.ink's ULP clock tick).
  bool setMinuteUpdate(bool on) const { return _available && _sdkRtc.setMinuteUpdate(on); }
  // RV-3032 boards: CLKOUT on or held low until the next power-up (FW-09 power-off).
  bool setClockOutput(bool on) const { return _available && _sdkRtc.setClockOutput(on); }

  // Set the POSIX TZ rule (e.g. "CET-1CEST,M3.5.0,M10.5.0/3") applied to every
  // read. nullptr/empty falls back to UTC. Drops the read cache so the change
  // shows immediately.
  void setTimezone(const char* posixTz);

  // Current UTC epoch from the RTC, the clock the status bar shows, advanced by the time since
  // the last successful chip read. Returns false if RTC is not available or no read has
  // succeeded for a few polls, so a failing chip is not taken for a stopped clock.
  bool utcNow(time_t& out) const;

  // Current wall-clock time in the configured timezone.
  // A fresh read bypasses the cache and fails if the chip cannot be read.
  bool localTime(struct tm& out, bool fresh = false) const;

  // Format the local time into a caller-provided buffer.
  // 24h mode produces "HH:MM" (needs >=6 bytes); 12h mode produces "H:MM AM"/"HH:MM PM" (needs >=9 bytes).
  // Returns false if RTC is not available.
  bool formatTime(char* buf, size_t bufSize, bool use12Hour = false) const;

  // Sync the RTC from an NTP server. Requires WiFi to be connected.
  // Blocks for up to ~5s while waiting for SNTP response.
  // Returns true if the RTC was successfully updated.
  //
  // Debouncing (skip if already synced once) is enforced by the caller, not here,
  // so the HAL stays free of any app-layer settings dependency.
  bool syncFromNTP();
};
