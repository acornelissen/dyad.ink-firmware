#pragma once

#include <cstdint>

// dip-7cg.76.23: when an open book's cover goes to the cover display. A book
// whose cover frame is built shows it at the first idle frame after its first
// page, as before: a display write at most, nothing for the same book
// reopened. A book seen for the first time has its cover decoded and dithered
// first, a second or two a key would wait through: that waits until the
// reader has rested on a page for QUIET_MS with no chapter build, page
// prewarm or build ahead under way. Once per book open either way.
namespace cover_defer {

constexpr uint32_t QUIET_MS = 3000;

// One idle loop frame, as the reader sees it.
struct Frame {
  bool pageShown;  // the book's first page is up
  bool working;    // a chapter build, prewarm or build ahead has work left, or a menu is open
  bool quiet;      // the reader has stayed on its page, no key down, for QUIET_MS
};

class Gate {
 public:
  // Every idle loop frame: true once, on the frame the cover is due.
  // `frameBuilt()` is asked once, on the first frame with the page up.
  template <typename FrameBuilt>
  bool due(const Frame& f, FrameBuilt&& frameBuilt) {
    if (shown || !f.pageShown) return false;
    if (!asked) {
      asked = true;
      waits = !frameBuilt();
    }
    if (waits && (f.working || !f.quiet)) return false;
    shown = true;
    return true;
  }
  bool done() const { return shown; }

 private:
  bool asked = false;
  bool waits = false;
  bool shown = false;
};

}  // namespace cover_defer
