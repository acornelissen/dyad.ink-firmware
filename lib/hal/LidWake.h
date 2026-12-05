#pragma once

#include <cstdint>

// What deep sleep arms on a board with a lid sensor (HalLid::armWake). ext1
// wakes on the level the lid was not at when sleep was decided
// (HalLid::noteSleep). Active-low keys share it only when
// that level is low, since ext1 takes one level for every pin: on dyad.ink,
// while the lid is open (spec INP-02, dip-7cg.36). A key already held is left
// out, or it would wake the board at once, and a stuck one would never let it
// sleep.
namespace lid_wake {

struct Arming {
  uint64_t mask;
  bool wakeLow;
};

inline Arming arming(const int8_t lidPin, const bool closedHigh, const bool closedNow, const int8_t* keys,
                     const bool* held, const int keyCount) {
  const bool wakeHigh = closedNow ? !closedHigh : closedHigh;
  uint64_t mask = 1ULL << lidPin;
  if (!wakeHigh) {
    for (int i = 0; i < keyCount; ++i) {
      if (keys[i] >= 0 && !held[i]) mask |= 1ULL << keys[i];
    }
  }
  return {mask, !wakeHigh};
}

}  // namespace lid_wake
