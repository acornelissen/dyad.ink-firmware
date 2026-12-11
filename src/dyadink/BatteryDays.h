#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

// dip-q1f.13: days of battery left, from how fast the charge level falls over
// time. Time is a clock that only counts real time passing (the ULP's minute
// ticks), never the wall clock, which can step forward by days once the RTC is
// set after losing power. Each fall between two readings off the cable is
// added up; the fuel gauge reports whole percent, so a rate is taken only once
// the sums are fair: a fall of MIN_DROP over at least MIN_SPAN, or any fall
// (even none) over LONG_SPAN. Time on the cable (charging, finished or held
// off), a rise and time at a full charge, where the gauge's reading stops at
// 100, are not counted, but the sums before them are kept: a top-up after
// reading must not hide the reading's drain. A moving average follows a change
// of use.
namespace battery_days {

constexpr int64_t MIN_SPAN = 6 * 3600;            // seconds
constexpr int64_t LONG_SPAN = 3 * 24 * 3600;      // seconds
constexpr int MIN_DROP = 2;                       // percent
constexpr float WEIGHT = 0.3f;                    // of a day's rate in the average
constexpr int MAX_DAYS = 99;                      // shown at most
constexpr int64_t MAX_SPAN_SUM = 30 * 24 * 3600;  // beyond any sum: a rate is taken by LONG_SPAN

struct State {
  int64_t anchorEpoch = 0;  // the last reading counted from, 0 for none
  uint8_t anchorPercent = 0;
  uint8_t samples = 0;      // rates taken
  uint16_t fallSum = 0;     // percent fallen since the last rate
  float percentPerDay = 0;  // the moving average, once samples > 0
  int64_t spanSum = 0;      // seconds counted since the last rate
};

inline bool valid(const State& s) {
  return std::isfinite(s.percentPerDay) && s.percentPerDay >= 0 && s.anchorPercent <= 100 && s.anchorEpoch >= 0 &&
         s.spanSum >= 0 && s.spanSum <= MAX_SPAN_SUM;
}

// On the cable: the charger's power-good, or charging.
constexpr bool onCable(const bool powerKnown, const bool power, const bool chargingKnown, const bool charging) {
  return (powerKnown && power) || (chargingKnown && charging);
}

// On the cable: nothing counts across it, but the sums before it stay.
inline void breakStretch(State& s) { s.anchorEpoch = 0; }

// The setting is off, so nothing is watched: a charge or a drain can happen
// unseen, so the sums start afresh too. The rate learnt so far is kept.
inline void pause(State& s) {
  s.anchorEpoch = 0;
  s.fallSum = 0;
  s.spanSum = 0;
}

// The charge `percent` (negative: unknown) at `now` (seconds on a clock that
// only counts real time passing; 0 when there is none), and whether on the
// cable. A clock that went back (restarted) restarts the measure.
inline void observe(State& s, const int64_t now, const int percent, const bool cable) {
  const bool known = now > 0 && percent >= 0 && percent <= 100;
  if (cable) {
    breakStretch(s);
    return;
  }
  if (!known) return;
  if (s.anchorEpoch != 0 && now < s.anchorEpoch) pause(s);
  // The gauge rounds to whole percent, so a level near a boundary flickers by
  // one: such a rise is noise, not a top-up.
  if (s.anchorEpoch != 0 && percent == s.anchorPercent + 1 && percent < 100) return;
  // Counted only between two readings below full with no rise between them.
  if (s.anchorEpoch != 0 && s.anchorPercent < 100 && percent <= s.anchorPercent) {
    s.fallSum = static_cast<uint16_t>(std::min(s.fallSum + (s.anchorPercent - percent), 0xFFFF));
    s.spanSum += now - s.anchorEpoch;
  }
  s.anchorEpoch = now;
  s.anchorPercent = static_cast<uint8_t>(percent);
  if (s.spanSum < MIN_SPAN || (s.fallSum < MIN_DROP && s.spanSum < LONG_SPAN)) return;
  const float rate = static_cast<float>(s.fallSum) * 86400.0f / static_cast<float>(s.spanSum);
  // Weighed by the time it covers: six hours of reading must not count as
  // much as a day asleep.
  const float weight = std::min(1.0f, WEIGHT * static_cast<float>(s.spanSum) / 86400.0f);
  s.percentPerDay = s.samples == 0 ? rate : s.percentPerDay + weight * (rate - s.percentPerDay);
  if (s.samples < 255) ++s.samples;
  s.fallSum = 0;
  s.spanSum = 0;
}

// Whole days left at `percent`, MAX_DAYS at most; -1 while unknown.
inline int daysLeft(const State& s, const int percent) {
  if (s.samples == 0 || percent < 0) return -1;
  if (s.percentPerDay <= 0) return MAX_DAYS;
  // Clamped as a float: a tiny rate's quotient is beyond int.
  return static_cast<int>(std::min(static_cast<float>(MAX_DAYS), static_cast<float>(percent) / s.percentPerDay));
}

}  // namespace battery_days
