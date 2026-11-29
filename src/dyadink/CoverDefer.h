#pragma once

#include <algorithm>
#include <cstdint>

// dip-7cg.76.23: when an open book's cover goes to the cover display. A book
// whose cover frame is built shows it at the first idle frame after its first
// page, as before: a display write at most, nothing for the same book
// reopened. A book seen for the first time has its cover decoded and dithered
// first, a second or two a key would wait through: that waits until the
// reader has rested on a page for quietMs() with no chapter build, page
// prewarm or build ahead under way. Once per book open, except that a cover
// that gave way to a key is due again.
namespace cover_defer {

constexpr uint32_t QUIET_MS = 3000;
constexpr uint32_t MAX_QUIET_MS = 60000;

// One idle loop frame, as the reader sees it.
struct Frame {
  bool pageShown;  // the book's first page is up
  bool working;    // a chapter build, prewarm or build ahead has work left, or a menu is open
  bool quiet;      // the reader has stayed on its page, no key down, for quietMs()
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
  // The rest a build waits for: QUIET_MS for a book just opened, doubled by
  // each give-way up to MAX_QUIET_MS, so a reader who turns every few seconds
  // does not start it again on every page.
  uint32_t quietMs() const { return quietWait; }
  // dip-7cg.76.17: the cover due did not show, as a key came first. It is
  // due again once the reader rests, as a first build is, however often.
  void gaveWay() {
    shown = false;
    waits = true;
    quietWait = std::min(quietWait * 2, MAX_QUIET_MS);
  }

 private:
  bool asked = false;
  bool waits = false;
  bool shown = false;
  uint32_t quietWait = QUIET_MS;
};

}  // namespace cover_defer
