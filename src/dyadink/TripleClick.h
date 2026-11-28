#pragma once

#include <cstdint>

// dip-q1f.26: three clicks of a page key open the contact sheet. Each click
// still turns the page at once, as it always has. When a third click of the
// same way (NEXT or PREV, either half) goes down within WINDOW_MS of the first,
// the sheet opens on the page the clicks started from, and what their turns
// changed is put back from the copy a Keeper took before the first of them.
namespace triple_click {

// From the first click going down to the third. Three deliberate clicks take
// about 200 to 350 ms; a reader paging fast, four turns a second, takes 500 ms
// over three, and must not open the sheet.
constexpr unsigned long WINDOW_MS = 450;
constexpr int CLICKS = 3;

// One loop frame's keys, as the reader sees them.
struct Frame {
  int8_t press = 0;       // a page key went down this frame: +1 NEXT, -1 PREV
  uint8_t held = 0;       // keys down now, any key, the one pressed included
  bool otherKey = false;  // a key that is not a page key went down (MENU, SELECT, power)
  bool remote = false;    // a Bluetooth remote's click: never counted
};

enum class Step : uint8_t {
  None,
  First,  // a click that may begin three: keep what a turn would change
  Open,   // the third click: open the sheet instead of turning
};

class Detector {
 public:
  // `allowed`: a portrait spread shows its page with nothing over it.
  // `mayStart`: no turn from an earlier click is still waiting to run, which
  // the undo would take back too.
  Step update(const Frame& f, const unsigned long nowMs, const bool allowed, const bool mayStart) {
    if (count > 0 && nowMs - firstMs > WINDOW_MS) count = 0;
    if (!allowed || f.otherKey || f.remote) {
      count = 0;
      return Step::None;
    }
    if (f.press == 0) return Step::None;
    if (f.held != 1) {  // a chord, or one key rolled onto another
      count = 0;
      return Step::None;
    }
    if (count > 0 && f.press == direction) {
      if (++count < CLICKS) return Step::None;
      count = 0;
      return Step::Open;
    }
    // A click the other way, or after the window, may begin three of its own.
    if (!mayStart) {
      count = 0;
      return Step::None;
    }
    count = 1;
    direction = f.press;
    firstMs = nowMs;
    return Step::First;
  }

  // A chord or anything else that is not a page click ends the clicks.
  void reset() { count = 0; }
  // Clicks are under way: a Keeper armed for them stays armed.
  bool active() const { return count > 0; }

 private:
  int count = 0;
  int8_t direction = 0;
  unsigned long firstMs = 0;
};

// The reader's state from before the first turn of the clicks. Armed at the
// first click; the first turn after that takes the copy, so every turn the
// clicks made is undone and none from before them.
template <typename T>
class Keeper {
 public:
  void arm() {
    armed = true;
    kept = false;
  }
  void disarm() { armed = kept = false; }
  // Asked by each turn before it changes anything.
  bool wantsCopy() const { return armed && !kept; }
  // The copy, taken now: the caller fills it in place.
  T& keep() {
    kept = true;
    return copy_;
  }
  bool hasCopy() const { return armed && kept; }
  const T& copy() const { return copy_; }
  // Where the clicks started: the copy, or `now` when no turn has run yet.
  const T& startOr(const T& now) const { return hasCopy() ? copy_ : now; }

 private:
  T copy_;
  bool armed = false;
  bool kept = false;
};

}  // namespace triple_click
