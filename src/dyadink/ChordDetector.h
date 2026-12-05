#pragma once

// A two-key chord held for a set time (dyad.ink: MENU + SELECT for 3 s opens the
// quick panel, spec 6.3). From the moment both keys are down until both are up
// again, update() asks for the frame's input to be swallowed, so neither key's
// own hold or release acts on the way to the chord or after it. A chord let go
// before its hold is a tap (dip-q1f.16: MENU + SELECT bookmarks; both NEXT or
// both PREV keys, which have no hold, skip a chapter or go back).
//
// dip-7cg.47: the keys must go down within WINDOW_MS of each other. A second
// key pressed later is a roll (switching hands on the NEXT keys) or a key held
// on its own (SELECT's 400 ms frontlight hold): both keys then act as single
// presses and no chord forms until both are up again.
class ChordDetector {
 public:
  struct Result {
    bool suppress = false;  // hide this frame's input from the screens
    bool fire = false;      // the chord completed this frame
    bool tapped = false;    // let go this frame, before the hold
  };

  static constexpr unsigned long NO_HOLD = ~0UL;  // every chord is a tap
  // No longer than SELECT's early press (120 ms, main.cpp): once a menu has
  // acted on SELECT, MENU joining it must not make a chord as well.
  static constexpr unsigned long WINDOW_MS = 120;

  explicit ChordDetector(const unsigned long holdMs) : holdMs(holdMs) {}

  Result update(const bool first, const bool second, const unsigned long nowMs) {
    if (first && !wasFirst) firstDown = nowMs;
    if (second && !wasSecond) secondDown = nowMs;
    wasFirst = first;
    wasSecond = second;
    if (rolled) {
      if (!first && !second) rolled = false;
      return {};
    }
    if (first && second) {
      if (!armed) {
        const unsigned long apart = firstDown > secondDown ? firstDown - secondDown : secondDown - firstDown;
        if (apart > WINDOW_MS) {
          rolled = true;
          return {};
        }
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
  unsigned long firstDown = 0;
  unsigned long secondDown = 0;
  bool wasFirst = false;
  bool wasSecond = false;
  bool armed = false;
  bool fired = false;
  bool rolled = false;  // both down, but too far apart to be a chord
};
