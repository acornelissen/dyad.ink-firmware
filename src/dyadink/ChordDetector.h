#pragma once

// A two-key chord held for a set time (dyad.ink: MENU + SELECT for 3 s opens the
// quick panel, spec 6.3). From the moment both keys are down until both are up
// again, update() asks for the frame's input to be swallowed, so neither key's
// own hold or release acts on the way to the chord or after it. A chord let go
// before its hold is a tap (dip-q1f.16: MENU + SELECT bookmarks; both NEXT or
// both PREV keys, which have no hold, skip a chapter or go back).
class ChordDetector {
 public:
  struct Result {
    bool suppress = false;  // hide this frame's input from the screens
    bool fire = false;      // the chord completed this frame
    bool tapped = false;    // let go this frame, before the hold
  };

  static constexpr unsigned long NO_HOLD = ~0UL;  // every chord is a tap

  explicit ChordDetector(const unsigned long holdMs) : holdMs(holdMs) {}

  Result update(const bool first, const bool second, const unsigned long nowMs) {
    if (first && second) {
      if (!armed) {
        armed = true;
        fired = false;
        since = nowMs;
      }
      const bool fire = !fired && nowMs - since >= holdMs;
      if (fire) fired = true;
      return {true, fire};
    }
    if (!armed) return {};
    if (first || second) return {true, false};
    armed = false;
    return {true, false, !fired};
  }

 private:
  unsigned long holdMs;
  unsigned long since = 0;
  bool armed = false;
  bool fired = false;
};
