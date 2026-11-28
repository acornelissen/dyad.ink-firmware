#pragma once

#include <cstddef>
#include <cstdint>

// dyad.ink spread presenter (FW-02): pagination stays single-page; a spread is
// the left page on panel A and the next on panel B. Spreads restart at each
// chapter, so a chapter always opens on panel A and an odd last page leaves
// panel B blank. Pages are 0-based within the chapter's section.
namespace spread {

// The left page of the spread that holds `page`.
constexpr uint16_t leftPageOf(const uint16_t page) { return static_cast<uint16_t>(page & ~1u); }

// Whether the spread starting at `left` has a page for panel B.
constexpr bool hasRightPage(const uint16_t left, const uint16_t pageCount) { return left + 1u < pageCount; }

// Whether a forward turn from the spread at `left` stays in the chapter. While
// the section is still paginating, or holds a partial cache from a suspended
// build, the next spread exists even if it is not laid out yet.
constexpr bool forwardStaysInSection(const uint16_t left, const uint16_t pageCount, const bool morePagesFollow) {
  return left + 2u < pageCount || morePagesFollow;
}

// Whether a backward turn from the spread at `left` stays in the chapter.
constexpr bool backwardStaysInSection(const uint16_t left) { return left >= 2; }

// The left page of the chapter's last spread.
constexpr uint16_t lastSpreadStart(const uint16_t pageCount) {
  return pageCount == 0 ? 0 : leftPageOf(static_cast<uint16_t>(pageCount - 1));
}

// The last page to lay out before showing the spread at `left`.
constexpr uint16_t buildTarget(const uint16_t left) { return static_cast<uint16_t>(left + 1); }

// dip-q1f.1, staggered turns: the reading position moves one page per turn,
// even pages stay on panel A and odd pages on panel B, so each turn changes one
// panel: the one just read, while the other is being read. `page` is the
// reading position. At a chapter's end the panel with no next page keeps the
// page before rather than blanking; a chapter still opens on panel A.
constexpr int NONE = -1;       // a blank panel
constexpr int COMPANION = -2;  // panel B shows the companion panel (dip-q1f.5)
constexpr int PINNED = -3;     // panel B shows a pinned page (dip-q1f.24)
constexpr int GLOSS = -4;      // panel B shows Word notes (dip-q1f.25)
constexpr int WORD = -5;       // panel B shows the word the lid opened on (dip-q1f.30)

struct Shown {
  int a;  // page on panel A, or NONE
  int b;  // page on panel B, NONE, COMPANION, PINNED, GLOSS or WORD
  constexpr bool operator==(const Shown& o) const { return a == o.a && b == o.b; }
};

constexpr Shown shownPages(const uint16_t page, const uint16_t pageCount, const bool staggered) {
  if (!staggered) {
    const uint16_t left = leftPageOf(page);
    return Shown{left, hasRightPage(left, pageCount) ? left + 1 : NONE};
  }
  const bool nextExists = page + 1u < pageCount;
  if (page % 2 == 0) return Shown{page, nextExists ? page + 1 : (page > 0 ? page - 1 : NONE)};
  return Shown{nextExists ? page + 1 : page - 1, page};
}

// Staggered forms of the turns above: one page at a time.
constexpr bool forwardStaysInSection(const uint16_t page, const uint16_t pageCount, const bool morePagesFollow,
                                     const bool staggered) {
  return staggered ? page + 1u < pageCount || morePagesFollow
                   : forwardStaysInSection(leftPageOf(page), pageCount, morePagesFollow);
}
constexpr bool backwardStaysInSection(const uint16_t page, const bool staggered) {
  return staggered ? page > 0 : backwardStaysInSection(leftPageOf(page));
}
// Staggered: the page after the reading position decides which panel shows what.
constexpr uint16_t buildTarget(const uint16_t page, const bool staggered) {
  return staggered ? static_cast<uint16_t>(page + 1) : buildTarget(leftPageOf(page));
}

// The reader's orientation, in GfxRenderer::Orientation's order (DualPanel.cpp
// checks it), so this header stays free of the renderer.
enum class Orientation : uint8_t { Portrait, LandscapeClockwise, PortraitInverted, LandscapeCounterClockwise };

constexpr bool isPortrait(const Orientation o) {
  return o == Orientation::Portrait || o == Orientation::PortraitInverted;
}

// dip-q1f.8: spreads show with panel B there, in portrait, or in a landscape
// orientation with tall mode on: a landscape page on each panel. dip-2hi.9:
// inverted portrait shows them too.
constexpr bool spreadsShown(const bool panelB, const Orientation o, const bool tallMode) {
  return panelB && (isPortrait(o) || tallMode);
}

// dip-2hi.9: whether panel B comes first in reading order. Held upside down,
// panel B is on the left; in counter-clockwise landscape, the panels' native
// rotation, panel A's top edge is at the hinge, so panel B is on top.
constexpr bool mirrored(const Orientation o) {
  return o == Orientation::PortraitInverted || o == Orientation::LandscapeCounterClockwise;
}

// A spread's pages on the other panels: panel B shows what panel A would.
constexpr Shown mirror(const Shown s) { return Shown{s.b, s.a}; }

// One page per turn (staggered turns, or panel B held by the companion, a
// pinned page or Word notes): portrait spreads only; tall mode turns whole spreads.
constexpr bool onePageAtATime(const bool portrait, const bool staggered, const bool panelBHeld) {
  return portrait && (staggered || panelBHeld);
}

// The panels a spread render refreshes, as a mask (dual_panel uses the same bits).
constexpr uint8_t PANEL_A = 1;
constexpr uint8_t PANEL_B = 2;
constexpr uint8_t BOTH = PANEL_A | PANEL_B;

// Whole spreads refresh both panels, as they always have. Staggered, a panel is
// refreshed when the layout changed, its page changed, something else has
// refreshed it since (`aUntouched`, `bUntouched` false) or a refresh was asked
// for (`forced`). Otherwise a turn leaves it alone, even if its status bar has
// moved on, so the panel being read never flashes; a render that is not a turn
// refreshes it only if its image changed (`aSameImage`, `bSameImage`), such as
// a bookmark mark. 0 means neither panel changed. A pinned page is never
// refreshed here: dual_panel::showFrame() shows it (dip-q1f.24).
constexpr uint8_t panelsToRefresh(const bool staggered, const bool turn, const bool forced, const bool sameLayout,
                                  const Shown last, const Shown now, const bool aUntouched, const bool bUntouched,
                                  const bool aSameImage, const bool bSameImage) {
  const uint8_t panelB = now.b == PINNED ? 0 : PANEL_B;
  if (!staggered || forced) return PANEL_A | panelB;
  const bool keepA = sameLayout && last.a == now.a && aUntouched && (turn || aSameImage);
  const bool keepB = sameLayout && last.b == now.b && bUntouched && (turn || bSameImage);
  return (keepA ? 0 : PANEL_A) | (keepB ? 0 : panelB);
}

// FNV-1a over a framebuffer: tells whether a redraw changed a panel's image.
inline uint32_t frameHash(const uint8_t* data, const size_t size) {
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < size; ++i) h = (h ^ data[i]) * 16777619u;
  return h;
}

// Cleanup (HALF refresh) cadence: each count falls by one per refresh of its
// panel and a refresh at 1 or below cleans up. Whole spreads keep the single
// count they always had (`a`). Staggered, each panel keeps its own, so turned
// one at a time the cleanups do not all land on one panel; refreshing both
// cleans up when either is due.
struct Cadence {
  bool cleanup;
  int a;
  int b;
};

constexpr Cadence cadence(const uint8_t panels, const bool staggered, const int a, const int b, const int frequency) {
  if (!staggered) {
    const bool cleanup = a <= 1;
    return Cadence{cleanup, cleanup ? frequency : a - 1, b};
  }
  const bool refreshA = panels & PANEL_A;
  const bool refreshB = panels & PANEL_B;
  const bool cleanup = (refreshA && a <= 1) || (refreshB && b <= 1);
  const auto next = [&](const bool refreshed, const int count) {
    return !refreshed ? count : cleanup ? frequency : count - 1;
  };
  return Cadence{cleanup, next(refreshA, a), next(refreshB, b)};
}

// dip-q1f.2, whole spreads with idle-panel cleanup: a due cleanup (HALF
// refresh) goes to panel B, idle while panel A is read, and panel A takes the
// fast refresh so reading can start at once. Panel A still cleans up on every
// (maxSkips + 1)th cleanup, or at once when it must (a grey image left
// ghosting on it, or a refresh was asked for).
struct IdleCleanup {
  bool cleanA;
  bool cleanB;
  int skippedA;  // panel A's cleanups skipped since it last cleaned up
};

constexpr IdleCleanup idleCleanup(const bool cleanup, const bool aMustClean, const int skippedA, const int maxSkips) {
  if (!cleanup) return IdleCleanup{false, false, skippedA};
  const bool cleanA = aMustClean || skippedA >= maxSkips;
  return IdleCleanup{cleanA, true, cleanA ? 0 : skippedA + 1};
}
constexpr int IDLE_CLEANUP_MAX_SKIPS = 2;

// Panel A must clean up at a due cleanup when the reader has not rendered a
// spread on it yet (`rendered` false: entering from Home or a menu), anything
// else has refreshed it since the last spread render (a popup or menu; its
// refresh count moved), a grey image left ghosting on it, or a refresh was
// asked for.
constexpr bool panelAMustClean(const bool rendered, const uint32_t refreshes, const uint32_t refreshesAtRender,
                               const bool greyGhost, const bool forced) {
  return !rendered || refreshes != refreshesAtRender || greyGhost || forced;
}

// Albert, 2026-11-28: a book's first spread after it opens. Its cleanup would
// hold both panels for a HALF refresh before a word can be read. Instead
// panel A, read first, takes the fast refresh and panel B the cleanup, done
// by the time the reader gets to it; panel A cleans at the next cleanup.
// Not when a refresh was asked for, a grey image must be cleaned off panel A,
// panel B is read first (mirrored), or only one panel refreshes.
// The turns until that cleanup: Home's ghost stays under panel A's page for
// this many spreads at most, rather than a whole cleanup interval (Albert,
// 2026-11-28: a little less ghost).
constexpr int OPENING_CLEANUP_TURNS = 2;

constexpr bool openingStartsFast(const bool opening, const bool cleanup, const bool forced, const bool greyOnA,
                                 const bool mirrored, const bool bothPanels) {
  return opening && cleanup && !forced && !greyOnA && !mirrored && bothPanels;
}

}  // namespace spread
