#pragma once

#include <BoardConfig.h>

#if FREEINK_DEVICE_DYADINK

#include <cstdint>

// FW-07: the clock band on the cover display, kept by the RISC-V ULP
// (ulp/main.c) through deep sleep, woken by the RV-3032's minute pulse on
// RTC_INT (GPIO8). The main core owns the display's bus while awake and draws
// the band itself; before sleeping it hands the time and the bus to the ULP.
namespace cover_clock {

// First thing in setup(): takes the bus back from the ULP (waits out a band it
// is drawing) and releases the panel selects held through sleep.
void takeBus();

// After the RTC and the cover display are up: starts the minute pulse and, on a
// cold start, loads and starts the ULP (it keeps running across deep sleep).
bool begin();

// While awake: redraws the band when the local minute changes.
void loop();

// dip-q1f.13: a charger wake while asleep (plug, unplug, or its timer on USB
// power): on the cable, the battery-days measure starts afresh.
void noteChargerWake();

// Redraws the band now (after the cover is rewritten under it).
void drawNow();

// Whether the clock band (or the large clock) is drawn over the cover, so a
// page drawn under it need not write those rows.
bool drawsBand();

#if DYADINK_BENCH
// Bench only: the settings, the ULP's words and what was last drawn, on one line.
void describe(char* out, size_t size);
#endif

// Before sleeping from a full boot (settings loaded): syncs the ULP's time to
// local time, draws the band, updates what the ULP draws, then hands back.
void releaseBus();

// Before sleeping from an early wake (charger, timer, lid) that never loaded
// the settings: arms the hourly wake, holds the panel selects high and hands
// the bus back to the ULP, with the side items if this boot drew them (the
// hourly rewrite loads the settings) and its mode as the last full boot set it.
void handBack();

// Re-reads the open book's progress for the band and strip, and the cover
// pet's mood, and draws the pet as it now is (SD card needed).
void refreshProgress();

// The open book's progress as refreshProgress last read it, 0 to 100, or -1.
int progress();

// The minute drawNow draws: local time, else the ULP's, else
// CLOCK_MINUTE_UNKNOWN.
uint16_t minuteNow();

// Halts the ULP and its minute wake; the next begin() loads it afresh. For a
// cover display that has been switched off, which nothing may draw on.
void stop();

// Whether this build's ULP program is running: started earlier in this boot, or
// carried over from an earlier one (no I2C needed).
bool ulpStarted();

// Whether this boot has the ULP running: started earlier, or loaded by begin().
bool ulpRunning();

// Minute ticks the ULP has counted since it was started.
uint32_t ticks();

// Whether local midnight has passed since the ULP's tick count was `tick`, so
// the date under the clock is out of date. False without the ULP.
bool crossedMidnightSince(uint32_t tick);

}  // namespace cover_clock

#endif
