#pragma once

#include <cstdint>

// dip-q1f.20: the frontlight warms gradually in the evening. With no location
// for a sunset, it follows the clock: from the reader's own warmth at 20:00 to
// fully warm at 22:00, warm through the night, and back over 05:00 to 07:00.
// Each ramp takes over 100 minutes, so a minute's step is at most one point
// of warmth, too small to see.
namespace evening_warmth {

constexpr int NO_TIME = -1;
constexpr int EVENING_FROM = 20 * 60;
constexpr int EVENING_TO = 22 * 60;
constexpr int MORNING_FROM = 5 * 60;
constexpr int MORNING_TO = 7 * 60;
constexpr int DAY = 24 * 60;

// How far towards warm, in thousandths, at `minuteOfDay` (0..1439).
inline int share(const int minuteOfDay) {
  if (minuteOfDay < 0 || minuteOfDay >= DAY) return 0;
  if (minuteOfDay >= EVENING_TO || minuteOfDay < MORNING_FROM) return 1000;
  if (minuteOfDay >= EVENING_FROM) return (minuteOfDay - EVENING_FROM) * 1000 / (EVENING_TO - EVENING_FROM);
  if (minuteOfDay < MORNING_TO) return (MORNING_TO - minuteOfDay) * 1000 / (MORNING_TO - MORNING_FROM);
  return 0;
}

// The warmth to show for the reader's own `base` (0 cool .. 100 warm).
inline uint8_t effective(const uint8_t base, const int minuteOfDay) {
  const int b = base > 100 ? 100 : base;
  return static_cast<uint8_t>(b + ((100 - b) * share(minuteOfDay) + 500) / 1000);
}

// Minutes from `minuteOfDay` until the morning ramp ends at MORNING_TO: how
// long a warmth chosen by hand while the evening shift is under way holds
// (Albert, 2026-11-28: the reader's change wins for the night). 0 outside
// the shift's hours, when a change is simply the reader's warmth.
inline int minutesHeld(const int minuteOfDay) {
  if (share(minuteOfDay) == 0) return 0;
  return minuteOfDay < MORNING_TO ? MORNING_TO - minuteOfDay : DAY - minuteOfDay + MORNING_TO;
}

}  // namespace evening_warmth
