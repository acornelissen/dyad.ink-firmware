#pragma once
#include <ctime>

// The RTC, set to a fixed local date.
struct HalClock {
  struct tm now{};
  bool localTime(struct tm& out) const {
    out = now;
    return true;
  }
};
inline HalClock halClock;
