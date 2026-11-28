#pragma once

#include <cstdint>

#include "dyadink/SpreadLayout.h"

// dip-q1f.24: a pinned page. While reading a portrait spread, one page (a map,
// a figure, a poem) is kept on panel B as a picture of its panel's framebuffer,
// and the book is read one page at a time on panel A, as with the companion,
// until it is unpinned. It is a picture, not a position: it does not follow
// layout changes.
namespace page_pin {

// What the reader asked to pin. Only: the one page shown (panel B holds the
// companion, a chapter card or nothing), so nothing was asked.
enum class Pick : uint8_t { None, Only, Left, Right };

// Whether "Pin a page" asks which: the spread shows a page on each panel.
constexpr bool asksSide(const spread::Shown shown) { return shown.a >= 0 && shown.b >= 0; }

// The spread at reading position `page` before anything is pinned, as
// SpreadLayout shows it: panel A's page and panel B's.
constexpr spread::Shown spreadBefore(const uint16_t page, const uint16_t pageCount, const bool staggered,
                                     const bool mirrored) {
  const spread::Shown shown = spread::shownPages(page, pageCount, staggered);
  return mirrored ? spread::mirror(shown) : shown;
}

struct Choice {
  int page;         // the page pinned
  bool fromPanelB;  // the panel it was on, for its own status bar
  int resume;       // the reading position afterwards, on panel A
};

// The pin `pick` takes from the spread at reading position `page` of a chapter
// laid out to `pageCount` pages, shown as SpreadLayout shows it. Left and Right
// are the glass's: upside down (`mirrored`) panel B is on the left. A side
// with no page there pins the reading page. Reading goes on from the reading
// page, or from the page after it when that is the one pinned, so nothing is
// skipped or repeated; with no page after it in the chapter, it stays.
// `held`: panel B held the companion or Word notes, so panel A showed the
// reading page alone, whatever the spread would show (dip-q1f.41).
constexpr Choice choose(const Pick pick, const uint16_t page, const uint16_t pageCount, const bool staggered,
                        const bool mirrored, const bool held = false) {
  if (held) return Choice{page, false, page + 1 < pageCount ? page + 1 : page};
  const int reading = staggered ? page : spread::leftPageOf(page);
  const spread::Shown shown = spreadBefore(page, pageCount, staggered, mirrored);
  bool fromB = shown.b == reading;
  if (pick == Pick::Left || pick == Pick::Right) {
    const bool sideB = (pick == Pick::Left) == mirrored;
    if ((sideB ? shown.b : shown.a) >= 0) fromB = sideB;
  }
  const int pinned = fromB ? shown.b : shown.a;
  const int resume = pinned == reading && reading + 1 < pageCount ? reading + 1 : reading;
  return Choice{pinned, fromB, resume};
}

// The pin lasts while the reader shows a portrait spread in the orientation it
// was pinned in: the picture is drawn for that way up.
constexpr bool kept(const bool spreadActive, const spread::Orientation now, const spread::Orientation pinnedIn) {
  return spreadActive && spread::isPortrait(now) && now == pinnedIn;
}

}  // namespace page_pin
