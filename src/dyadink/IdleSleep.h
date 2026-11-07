#pragma once

#include <cstdint>

// dip-7cg.58: light sleep while awake and idle. Both panels and the cover keep
// what they show; only the CPU stops, until a key, the lid, the RTC's minute
// pulse (when the cover clock's ULP is running) or a one-second timer wakes it.
// The timer keeps the loop's own checks (auto sleep, battery, the cover clock
// without its ULP) at most a second late.
namespace idle_sleep {

// Counted since the last reset of the counters, kept through reboots (RTC
// memory) so a run on battery can be read back over USB afterwards.
struct Stats {
  uint32_t sleeps;
  uint32_t sleptMs;
  uint32_t keyWakes;
  uint32_t lidWakes;
  uint32_t timerWakes;
  uint32_t otherWakes;    // the RTC's minute pulse, or a wake no pin explains
  uint32_t keyRefusals;   // tries a key down turned away
  uint32_t busyRefusals;  // tries a refreshing panel turned away
  uint32_t usbRefusals;   // tries the charger turned away: VIN present, or not read
};

#if FREEINK_DEVICE_DYADINK
// One light sleep, if nothing on the board needs the CPU: false on USB power,
// with a key down or a panel still refreshing, so the caller idles as before.
// The caller checks what it owns (radios, the frontlight, the render lock).
bool sleep();
const Stats& stats();
void resetStats();
// Bench only: allow light sleep on USB power for `seconds`. It stops
// USB-Serial-JTAG, so the port is silent until the time runs out.
void allowOnUsb(uint32_t seconds);
bool allowedOnUsb();
#endif

}  // namespace idle_sleep
