#pragma once

#include <cstdint>

// dip-7cg.75.1: booted with no SD card. The board waits for one, but it still
// sleeps when the lid closes or nobody touches it, and it still switches off
// on an empty battery; waiting used to skip all three.
namespace no_card {

enum class Action : uint8_t { Wait, Sleep };

struct Inputs {
  bool lidClosed;
  bool settled;           // the "no card" message has had time to reach the glass
  uint32_t idleMs;        // since the wait began, or the last key
  uint32_t sleepAfterMs;  // the sleep timeout; 0 = never
};

inline Action next(const Inputs& in) {
  if (!in.settled) return Action::Wait;
  if (in.lidClosed) return Action::Sleep;
  if (in.sleepAfterMs > 0 && in.idleMs >= in.sleepAfterMs) return Action::Sleep;
  return Action::Wait;
}

#if FREEINK_DEVICE_DYADINK
// One pass of the main loop while there is no card: looks for one every two
// seconds and restarts when it is in. Does not return when it sleeps.
void loop();
#endif

}  // namespace no_card
