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

  // Arms deep-sleep wake on the lid's next change. ext1 wakes on a level, so
  // it arms the level the lid is not at now: armed for "open" while already
  // open, the board would wake as soon as it slept. A board that slept open
  // therefore wakes when the lid closes and goes straight back to sleep.
  // On dyad.ink a board that sleeps open also wakes on any key (LidWake.h).
  void armWake() const;

  // True when the lid is not where armWake() found it: a wake from another
  // source that raced the lid moving is a lid wake too.
  bool changedSinceSleep() const;
};
