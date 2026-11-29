#pragma once

#include <cstddef>
#include <cstdint>

// Build ahead: while the reader sits idle on a chapter that is laid out in full, the
// chapter next to it is laid out too, a page or two per idle loop frame, so a turn into
// it opens a finished section file instead of building one. EpubReaderActivity owns
// that second Section and runs its steps; this decides when, and stays free of the
// hardware so the host tests can drive it.
namespace build_ahead {

// The reader stays on one page this long, no key down, before a build ahead starts or
// takes another step: skimming would otherwise start and drop builds over and over.
constexpr uint32_t QUIET_MS = 1500;
// A start inflates the chapter's whole HTML in one blocking call. Bigger chapters are
// left to the reader's own build, so a key pressed then waits a short time at most.
constexpr size_t MAX_SPINE_BYTES = 64 * 1024;
// Starts allowed per neighbour of one chapter. A reader who keeps turning before a build
// ahead is done drops it each time, and each start pays the inflate and CSS load again.
constexpr uint8_t MAX_STARTS = 3;

constexpr bool spineFits(const size_t spineBytes) { return spineBytes > 0 && spineBytes <= MAX_SPINE_BYTES; }

// How long the reader has been idle on the page it shows.
class QuietTimer {
 public:
  // Every idle loop frame. `busy`: a key is down, a touch is held or a turn is queued.
  void note(const uint32_t nowMs, const bool busy, const int spine, const int page) {
    if (busy || !known || spine != spine_ || page != page_) {
      sinceMs_ = nowMs;
      known = true;
    }
    spine_ = spine;
    page_ = page;
  }
  // The reader was on another screen or in a menu: its quiet starts again at the next note.
  void restart() { known = false; }
  // Other idle work can wait longer on the same clock.
  bool quiet(const uint32_t nowMs, const uint32_t forMs = QUIET_MS) const { return known && nowMs - sinceMs_ >= forMs; }

 private:
  bool known = false;
  uint32_t sinceMs_ = 0;
  int spine_ = -1;
  int page_ = -1;
};

// Which neighbours of the reader's chapter still want a build ahead: the next chapter
// first (a forward turn is what matters), then the previous one. Each once per chapter.
class Plan {
 public:
  // The reader is on `spine`. Another chapter wants both of its neighbours again.
  void readerOn(const int spine) {
    if (spine == anchor) return;
    anchor = spine;
    forward = {};
    backward = {};
  }
  // The spine to lay out next, or -1 for none.
  int next(const int spineCount) const {
    if (wants(forward, anchor + 1, spineCount)) return anchor + 1;
    if (wants(backward, anchor - 1, spineCount)) return anchor - 1;
    return -1;
  }
  // A build of `spine` started: the count of starts for it in this chapter.
  uint8_t started(const int spine) {
    Side* side = sideOf(spine);
    return side ? ++side->starts : 0;
  }
  // `spine` is laid out, or not worth a build ahead: not asked for again in this chapter.
  void settled(const int spine) {
    if (Side* side = sideOf(spine)) side->settled = true;
  }
  // A build of `spine` failed and would likely fail again: not tried again in this book.
  void failed(const int spine) {
    settled(spine);
    failedSpine = spine;
  }

 private:
  struct Side {
    bool settled = false;
    uint8_t starts = 0;
  };
  bool wants(const Side& side, const int spine, const int spineCount) const {
    return anchor >= 0 && spine >= 0 && spine < spineCount && !side.settled && side.starts < MAX_STARTS &&
           spine != failedSpine;
  }
  Side* sideOf(const int spine) {
    if (anchor < 0) return nullptr;
    if (spine == anchor + 1) return &forward;
    if (spine == anchor - 1) return &backward;
    return nullptr;
  }
  int anchor = -1;
  Side forward;
  Side backward;
  int failedSpine = -1;
};

enum class Action : uint8_t {
  None,   // nothing to do
  Start,  // open the next chapter's build
  Step,   // lay out a page or two more
  Pause,  // keep the build, take no step this frame
  Drop,   // end the build; the pages so far stay as a partial file
};

// One idle loop frame, as the reader sees it.
struct Frame {
  bool building;      // a build ahead is open
  bool fits;          // its chapter is still next to the reader's, at the reader's layout
  bool chapterReady;  // the reader's chapter is laid out in full, its page shown, nothing over it
  bool radioBusy;     // the Bluetooth radio holds or is taking the heap
  bool heapLow;
  bool busy;    // a key is down, a touch is held or a turn is queued
  bool quiet;   // QuietTimer::quiet()
  bool wanted;  // Plan::next() names a spine
};

constexpr Action decide(const Frame& f) {
  if (f.building) {
    // A radio coming up needs the heap the parser holds; a build that no longer fits is waste.
    if (!f.fits || !f.chapterReady || f.radioBusy) return Action::Drop;
    if (f.busy || f.heapLow || !f.quiet) return Action::Pause;
    return Action::Step;
  }
  if (f.chapterReady && f.wanted && f.quiet && !f.busy && !f.radioBusy && !f.heapLow) return Action::Start;
  return Action::None;
}

}  // namespace build_ahead
