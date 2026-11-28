#pragma once

#include <cstdint>

// dip-7cg.33: the ULP clock's minute (ulp/main.c counts one per RTC minute
// pulse). Every wake that reads the RTC's local time keeps it as an anchor,
// with the ULP's tick count at the read; going to sleep, the anchor is carried
// on by the ticks since and stored, so no wake leaves the ULP on a stale count.
namespace ulp_minute {

constexpr uint32_t MINUTES_PER_DAY = 1440;

// Whether the ULP program is running, so it must not be loaded again (a load
// clears its counters and the pet's kept rows): started earlier in this boot,
// or carried over a deep sleep by this build. After a power-on, RTC memory is
// noise until this boot starts it.
constexpr bool running(const bool startedThisBoot, const bool powerOn, const bool identityKept) {
  return startedThisBoot || (!powerOn && identityKept);
}

struct Anchor {
  bool set = false;
  uint16_t minute = 0;  // local minute of the day at the read
  uint32_t ticks = 0;   // the ULP's tick count at the read
};

inline uint16_t carried(const Anchor& a, const uint32_t ticksNow) {
  const uint32_t since = (ticksNow - a.ticks) % MINUTES_PER_DAY;  // unsigned: survives the counter wrapping
  return static_cast<uint16_t>((a.minute + since) % MINUTES_PER_DAY);
}

// Stores the carried minute in the ULP's counter. The ULP counts its tick and
// then loads, adds one to and stores its minute, microseconds apart: a write
// that lands in between is lost. So the store is checked after `settle` (long
// enough for the ULP to finish) and tried again. Ulp gives ticks(), minute(),
// setMinute() and settle().
template <typename Ulp>
bool store(const Anchor& a, Ulp& ulp, const int attempts = 3) {
  if (!a.set) return false;
  for (int i = 0; i < attempts; ++i) {
    const uint32_t ticks = ulp.ticks();
    const uint16_t minute = carried(a, ticks);
    ulp.setMinute(minute);
    ulp.settle();
    if (ulp.ticks() == ticks && ulp.minute() == minute) return true;
  }
  return false;
}

}  // namespace ulp_minute
