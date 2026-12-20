#pragma once

#include <cstdint>

namespace cover_refresh {
constexpr uint64_t MINUTE = 60000000ULL;
constexpr uint64_t INTERVAL = 60 * MINUTE;

// RTC time runs across sleep even on layouts without a ULP clock.
struct Schedule {
  uint64_t next;
  bool retrying;

  void written(uint64_t now) {
    next = now + INTERVAL;
    retrying = false;
  }

  bool due(uint64_t now) const { return next <= now || next - now > INTERVAL; }

  uint64_t wait(uint64_t now) const {
    if (next == 0) return 0;  // display off: leave the battery wake alone
    // Never spin on an expired deadline after an unrelated wake.
    return due(now) ? MINUTE : next - now;
  }

  void failed(uint64_t now) {
    if (retrying && !due(now)) return;
    next = now + (retrying ? INTERVAL : 5 * MINUTE);
    retrying = true;
  }
};
}  // namespace cover_refresh
