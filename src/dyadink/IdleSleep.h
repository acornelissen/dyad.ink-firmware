#pragma once

#include <cstdint>

// dip-7cg.58: light sleep while awake and idle. Both panels and the cover keep
// what they show; only the CPU stops, until a key, the lid, the RTC's minute
// pulse (when armed) or a timer (five seconds at most) wakes it. The loop's own checks
// (battery 30 s, charge window 10 s, frontlight warmth 20 s, auto sleep in
// minutes) all have longer periods, so the timer only has to bound their delay.
// A screen's own timed change (a message that clears after 2.5 s) ends the
// sleep in time; work that waits for a rest (the cover art's 3 s) may start up
// to one sleep late.
namespace idle_sleep {

// dip-7cg.75.3: power saving (and with it light sleep) starts this long after
// the last key, not after the HAL's 3 s: a page turn is followed by a read.
constexpr uint32_t POWER_SAVING_AFTER_MS = 400;

// dip-7cg.75.7: the longest one light sleep lasts.
constexpr uint64_t MAX_SLEEP_US = 5ULL * 1000 * 1000;

// The timer for one light sleep when the screen changes on its own in
// `dueInMs` (UINT32_MAX: it does not). 0: the change is due, so no sleep.
inline uint64_t timerUs(const uint32_t dueInMs) {
  const uint64_t dueUs = static_cast<uint64_t>(dueInMs) * 1000;
  return dueUs < MAX_SLEEP_US ? dueUs : MAX_SLEEP_US;
}

// Counted since the last reset of the counters, kept through reboots (RTC
// memory) so a run on battery can be read back over USB afterwards.
struct Stats {
  uint32_t sleeps;
  uint32_t sleptMs;
  uint32_t keyWakes;
  uint32_t lidWakes;
  uint32_t timerWakes;    // the timer ran out
  uint32_t otherWakes;    // the RTC's minute pulse, or a wake no pin explains
  uint32_t keyRefusals;   // tries a key down turned away
  uint32_t busyRefusals;  // tries a refreshing panel turned away
  uint32_t usbRefusals;   // tries the charger turned away: VIN present, or not read
  uint32_t rtcRefusals;   // tries turned away while the RTC's minute pulse was low
};

// dip-7cg.75.11: why one light sleep is not entered, in the order checked.
enum class Refusal : uint8_t { None, Usb, Key, Busy, RtcPulse };

struct Gate {
  bool usbPresent;  // VIN seen
  bool usbKnown;    // the charger answered
  bool usbAllowed;  // bench: light sleep on USB power allowed
  bool keyDown;
  bool panelBusy;
  bool rtcPulseLow;  // RTC_INT is low: the 15.6 ms minute pulse is on
  // A key still down in the debounced state, its release not yet committed.
  // Sleeping then leaves the release to the poll after the wake, where it
  // cancels against the press that woke the board, and that press is lost.
  bool keyDebouncedDown;
  // A key change sampled once, not yet committed (a bench tap, whose pin
  // never closes, can be seen by one poll only).
  bool keyDebouncing;
};

// USB-Serial-JTAG stops in light sleep, so only a charger that answers and
// reports no VIN counts as battery. The RTC's pulse is a low-level wake source:
// sleeping while it is low wakes again at once, so the sleep waits it out.
inline Refusal refusal(const Gate& g) {
  if ((g.usbPresent || !g.usbKnown) && !g.usbAllowed) return Refusal::Usb;
  if (g.keyDown || g.keyDebouncedDown || g.keyDebouncing) return Refusal::Key;
  if (g.panelBusy) return Refusal::Busy;
  if (g.rtcPulseLow) return Refusal::RtcPulse;
  return Refusal::None;
}

#if FREEINK_DEVICE_DYADINK
// dip-7cg.75.15: once at boot. Allocates the CPU retention memory (about 13 KB
// of internal RAM) that lets light sleep power the CPU domain down; without
// it, or if it does not fit, light sleep keeps the CPU powered, as before.
void begin();
// The retention memory is in place.
bool cpuRetention();
// The last light sleep was set up to power the CPU domain down (the RTC
// controller's CPU_TOP_PD_EN, which rtc_sleep_init sets for each sleep).
bool lastSleepCpuOff();
// One light sleep, if nothing on the board needs the CPU: false on USB power,
// with a key down or a panel still refreshing, so the caller idles as before.
// The caller checks what it owns (radios, the frontlight, the render lock),
// and passes how soon the screen changes on its own (timerUs()).
bool sleep(uint32_t dueInMs);
const Stats& stats();
void resetStats();
// Bench only: allow light sleep on USB power for `seconds`. It stops
// USB-Serial-JTAG, so the port is silent until the time runs out.
void allowOnUsb(uint32_t seconds);
bool allowedOnUsb();
#endif

}  // namespace idle_sleep
