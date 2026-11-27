#pragma once

#include <algorithm>
#include <cstdint>

// dip-7cg.75.9: the Wi-Fi join before a sleep (plugin delivery) waits up to 10 s
// and used to be tried on every sleep. After a failed join, the next sleeps skip
// it: 1, 2, 4, then 8 of them, so a router that is out of reach costs the
// battery a little every while, not every time. A join that works clears it.
namespace join_backoff {

constexpr uint8_t MAX_SKIPS = 8;

struct State {
  uint8_t failures;   // joins that failed in a row, capped
  uint8_t skipsLeft;  // sleeps still to go without a try
};

// Whether this sleep tries the join. A skipped sleep is counted off.
inline bool shouldTry(State& s) {
  if (s.skipsLeft == 0) return true;
  --s.skipsLeft;
  return false;
}

// After a try.
inline void noteResult(State& s, const bool joined) {
  if (joined) {
    s = {};
    return;
  }
  if (s.failures < 8) ++s.failures;
  s.skipsLeft = static_cast<uint8_t>(std::min<unsigned>(1u << (s.failures - 1), MAX_SKIPS));
}

#if FREEINK_DEVICE_DYADINK
// The same, on the state kept in RTC memory through deep sleep.
bool shouldTry();
void noteResult(bool joined);
#else
inline bool shouldTry() { return true; }
inline void noteResult(bool) {}
#endif

}  // namespace join_backoff
