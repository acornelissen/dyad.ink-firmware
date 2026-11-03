#pragma once

#include <cmath>
#include <cstdint>

#include "ChargingPage.h"

// dip-q1f.15: the time to full charge, from how fast the gauge's level rises.
// The board samples it on the charger's wakes while it sleeps on USB power,
// against the RTC's counter, which runs on through deep sleep and is not moved
// by setting the clock. A moving average follows the charger's slowing near full.
namespace charge_estimate {

constexpr uint64_t PERIOD_US = 12ULL * 60 * 1000 * 1000;  // a rate needs this long a rise
constexpr uint64_t STALL_US = 60ULL * 60 * 1000 * 1000;   // this long without a rise: unknown
constexpr float WEIGHT = 0.5f;                            // of each new period's rate
constexpr float MIN_PERCENT_PER_HOUR = 1.0f;              // slower would take days: not shown
constexpr int MAX_MINUTES = 24 * 60;
constexpr int CHARGED_PERCENT = 95;  // with the charger stopped, at or above this reads as charged

struct State {
  bool anchored = false;
  uint64_t anchorUs = 0;
  int16_t anchorPercent = 0;
  bool rateKnown = false;
  bool stalled = false;    // no rise for STALL_US
  bool onStep = false;     // the anchor is where the level last stepped up
  bool restarted = false;  // the next sample only re-anchors (a wake)
  float percentPerHour = 0;
};

// A sample: the RTC counter, the gauge's level and whether the charger is charging.
inline void observe(State& s, const uint64_t nowUs, const int percent, const bool charging) {
  if (!charging) {
    s = State{};
    return;
  }
  // A first sample, a counter reset by a power-on, or a level that fell (the
  // gauge correcting itself) starts again.
  if (!s.anchored || nowUs < s.anchorUs || percent < s.anchorPercent) {
    s = State{};
    s.anchored = true;
    s.anchorUs = nowUs;
    s.anchorPercent = static_cast<int16_t>(percent);
    return;
  }
  // After a wake the next sample is only an anchor, inside a step somewhere:
  // the rise after it marks a step, and the one after that is timed.
  if (s.restarted) {
    s.restarted = false;
    s.anchorUs = nowUs;
    s.anchorPercent = static_cast<int16_t>(percent);
    s.onStep = false;
    s.stalled = false;
    return;
  }
  const uint64_t span = nowUs - s.anchorUs;
  // A first sample can fall anywhere inside a whole-percent step, so the first
  // rise after it only marks a step: rates are timed from step to step.
  if (percent > s.anchorPercent && !s.onStep) {
    s.anchorUs = nowUs;
    s.anchorPercent = static_cast<int16_t>(percent);
    s.onStep = true;
    return;
  }
  if (span < PERIOD_US) return;
  // The gauge moves a whole percent at a time: without a step, wait, timing the
  // next from the last, so a slow charge is measured over its whole rise. An
  // hour without one gives no time until the level moves again.
  if (percent == s.anchorPercent) {
    if (span >= STALL_US) s.stalled = true;
    return;
  }
  const float rate =
      static_cast<float>(percent - s.anchorPercent) * 3600.0f * 1e6f / static_cast<float>(span);  // % an hour
  s.percentPerHour = s.rateKnown ? s.percentPerHour + WEIGHT * (rate - s.percentPerHour) : rate;
  s.rateKnown = true;
  s.stalled = false;
  s.anchorUs = nowUs;
  s.anchorPercent = static_cast<int16_t>(percent);
}

// Forgets the rate and the anchor: the charger was unplugged.
inline void forget(State& s) { s = State{}; }

// The reader woke on USB power: the time awake goes unsampled and the next
// sample (on the way to sleep) falls anywhere inside a step, so it only
// re-anchors, and the rise after it marks a step. The learnt rate is kept.
inline void restart(State& s) {
  if (s.anchored) s.restarted = true;
}

// Minutes to full, rounded up to five; 0 at full, -1 when not known.
inline int minutesToFull(const State& s, const int percent) {
  if (percent >= 100) return 0;
  if (!s.rateKnown || s.stalled || !std::isfinite(s.percentPerHour) || s.percentPerHour < MIN_PERCENT_PER_HOUR)
    return -1;
  const float minutes = static_cast<float>(100 - percent) * 60.0f / s.percentPerHour;
  if (minutes > static_cast<float>(MAX_MINUTES)) return -1;
  const int whole = static_cast<int>(std::ceil(minutes - 1e-3f));
  return (whole + 4) / 5 * 5;
}

// The word over the level. The charger stops when the cell is full, and also
// when it is held off (its charge window, a hot or cold cell).
inline charging_page::Label status(const bool charging, const int percent) {
  if (charging) return charging_page::Label::CHARGING;
  return percent >= CHARGED_PERCENT ? charging_page::Label::CHARGED : charging_page::Label::NOT_CHARGING;
}

}  // namespace charge_estimate
