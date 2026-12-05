#pragma once

#include <Arduino.h>

class HalLid;
extern HalLid halLid;  // Singleton

// Lid or cover hall sensor (BoardConfig input.lidSensor), read as a level.
// Inert on boards without one.
class HalLid {
 public:
  // Call after BoardConfig has selected the active device.
  void begin() const;

  bool present() const;
  bool isClosed() const;

  // Records where the lid is as the board decides to sleep. Getting ready
  // can take seconds (a sync, the sleep screen); armWake() arms against this
  // record, so a lid moved meanwhile wakes the board at once rather than
  // becoming the position it waits to leave.
  void noteSleep() const;

  // Arms deep-sleep wake on the lid's next change. ext1 wakes on a level, so
  // it arms the level the lid was not at in noteSleep() (or now, without a
  // record): armed for "open" while already open, the board would wake as
  // soon as it slept. A board that slept open therefore wakes when the lid
  // closes and goes straight back to sleep.
  // On dyad.ink a board that sleeps open also wakes on any key (LidWake.h).
  void armWake() const;

  // True when the lid is not where it was recorded for the last sleep: a wake
  // from another source that raced the lid moving is a lid wake too.
  bool changedSinceSleep() const;
};
