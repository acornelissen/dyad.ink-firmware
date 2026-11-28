// dip-q1f.24: a page pinned to panel B while the book is read one page at a
// time on panel A. These follow the bead's spec, not the code.
#include <gtest/gtest.h>

#include "dyadink/PagePin.h"

using page_pin::Pick;
using spread::Orientation;

namespace {
constexpr bool WHOLE = false;
constexpr bool STAGGERED = true;
constexpr bool UPRIGHT = false;
constexpr bool UPSIDE_DOWN = true;

void expectChoice(const page_pin::Choice c, const int page, const bool fromPanelB, const int resume) {
  EXPECT_EQ(c.page, page);
  EXPECT_EQ(c.fromPanelB, fromPanelB);
  EXPECT_EQ(c.resume, resume);
}
}  // namespace

TEST(PagePin, AsksWhichOnlyWhenBothPanelsShowAPage) {
  EXPECT_TRUE(page_pin::asksSide({4, 5}));
  EXPECT_TRUE(page_pin::asksSide({5, 4}));                   // mirrored or staggered
  EXPECT_FALSE(page_pin::asksSide({4, spread::NONE}));       // an odd last page or a chapter card
  EXPECT_FALSE(page_pin::asksSide({spread::NONE, 4}));       // mirrored, panel A blank or a card
  EXPECT_FALSE(page_pin::asksSide({4, spread::COMPANION}));  // the companion holds panel B
}

// Upright: panel A (left) shows 4, panel B (right) shows 5; 4 is being read.
TEST(PagePin, PinningTheRightPageKeepsTheLeftOnPanelA) {
  expectChoice(page_pin::choose(Pick::Right, 4, 10, WHOLE, UPRIGHT), 5, true, 4);
}

TEST(PagePin, PinningTheLeftPageReadsOnFromTheOldRightPage) {
  expectChoice(page_pin::choose(Pick::Left, 4, 10, WHOLE, UPRIGHT), 4, false, 5);
}

TEST(PagePin, WholeSpreadsReadFromTheLeftPageWhateverThePosition) {
  // A position on a right-hand page (after a re-layout) shows its spread's left page first.
  expectChoice(page_pin::choose(Pick::Left, 5, 10, WHOLE, UPRIGHT), 4, false, 5);
  expectChoice(page_pin::choose(Pick::Right, 5, 10, WHOLE, UPRIGHT), 5, true, 4);
}

// Upside down the spread is mirrored: panel B is on the left and shows the
// first page, panel A on the right shows the next.
TEST(PagePin, UpsideDownTheLeftPageIsOnPanelB) {
  expectChoice(page_pin::choose(Pick::Left, 4, 10, WHOLE, UPSIDE_DOWN), 4, true, 5);
  expectChoice(page_pin::choose(Pick::Right, 4, 10, WHOLE, UPSIDE_DOWN), 5, false, 4);
}

TEST(PagePin, OnePageShownPinsThatPage) {
  // An odd last page: panel B blank or a chapter card. Nothing follows in the
  // chapter, so panel A keeps the page until the next turn leaves it.
  expectChoice(page_pin::choose(Pick::Only, 8, 9, WHOLE, UPRIGHT), 8, false, 8);
  expectChoice(page_pin::choose(Pick::Only, 8, 9, WHOLE, UPSIDE_DOWN), 8, true, 8);
}

TEST(PagePin, FromAHeldPanelBPinsThePageOnPanelA) {
  // dip-q1f.41: the companion or Word notes held panel B, so panel A showed
  // the reading page alone, odd or even, whole spreads or staggered; reading
  // goes on from the page after it.
  for (const bool staggered : {WHOLE, STAGGERED}) {
    for (const uint16_t page : {3, 4, 5}) {
      expectChoice(page_pin::choose(Pick::Only, page, 10, staggered, UPRIGHT, true), page, false, page + 1);
      expectChoice(page_pin::choose(Pick::Only, page, 10, staggered, UPSIDE_DOWN, true), page, false, page + 1);
    }
  }
  // The chapter's last page stays on panel A until the next turn leaves it.
  expectChoice(page_pin::choose(Pick::Only, 9, 10, WHOLE, UPRIGHT, true), 9, false, 9);
}

TEST(PagePin, ASideWithNoPagePinsTheReadingPage) {
  // The layout changed since the menu asked: the right page is gone.
  expectChoice(page_pin::choose(Pick::Right, 8, 9, WHOLE, UPRIGHT), 8, false, 8);
}

// Staggered: even pages on panel A, odd on panel B; the reading page and the
// next are shown.
TEST(PagePin, StaggeredPinningTheNextPageKeepsTheReadingPage) {
  // Reading 4 (panel A, left), 5 next (panel B, right).
  expectChoice(page_pin::choose(Pick::Right, 4, 10, STAGGERED, UPRIGHT), 5, true, 4);
  // Reading 5 (panel B, right), 6 next (panel A, left).
  expectChoice(page_pin::choose(Pick::Left, 5, 10, STAGGERED, UPRIGHT), 6, false, 5);
}

TEST(PagePin, StaggeredPinningTheReadingPageReadsOn) {
  expectChoice(page_pin::choose(Pick::Left, 4, 10, STAGGERED, UPRIGHT), 4, false, 5);
  expectChoice(page_pin::choose(Pick::Right, 5, 10, STAGGERED, UPRIGHT), 5, true, 6);
  // The chapter's last page, the page before on the other panel.
  expectChoice(page_pin::choose(Pick::Right, 9, 10, STAGGERED, UPRIGHT), 9, true, 9);
  expectChoice(page_pin::choose(Pick::Left, 9, 10, STAGGERED, UPRIGHT), 8, false, 9);
}

TEST(PagePin, KeptOnlyOnAPortraitSpreadTheWayUpItWasPinned) {
  EXPECT_TRUE(page_pin::kept(true, Orientation::Portrait, Orientation::Portrait));
  EXPECT_TRUE(page_pin::kept(true, Orientation::PortraitInverted, Orientation::PortraitInverted));
  // Turned over: the picture was drawn the other way up.
  EXPECT_FALSE(page_pin::kept(true, Orientation::PortraitInverted, Orientation::Portrait));
  // Tall mode's landscape spreads, and landscape without spreads.
  EXPECT_FALSE(page_pin::kept(true, Orientation::LandscapeClockwise, Orientation::Portrait));
  EXPECT_FALSE(page_pin::kept(false, Orientation::LandscapeCounterClockwise, Orientation::Portrait));
  // Panel B gone.
  EXPECT_FALSE(page_pin::kept(false, Orientation::Portrait, Orientation::Portrait));
}

// While pinned, a turn refreshes panel A only; panel B is never the spread's
// to refresh, even when something drew over it (dual_panel::showFrame puts the
// picture back) or a refresh is asked for.
TEST(PagePin, ASpreadRenderNeverRefreshesAPinnedPanelB) {
  const spread::Shown before{4, spread::PINNED};
  const spread::Shown after{5, spread::PINNED};
  EXPECT_EQ(spread::panelsToRefresh(true, true, false, true, before, after, true, true, false, false), spread::PANEL_A);
  // A new chapter, and panel B drawn over by the menu.
  EXPECT_EQ(spread::panelsToRefresh(true, false, false, false, before, after, false, false, false, false),
            spread::PANEL_A);
  EXPECT_EQ(spread::panelsToRefresh(true, false, true, true, before, after, true, true, true, true), spread::PANEL_A);
  // Panel A unchanged: nothing to refresh.
  EXPECT_EQ(spread::panelsToRefresh(true, true, false, true, after, after, true, true, true, true), 0);
  // Unpinned, the companion's panel B still refreshes as before.
  const spread::Shown companion{5, spread::COMPANION};
  EXPECT_EQ(spread::panelsToRefresh(true, false, false, true, companion, companion, true, false, true, true),
            spread::PANEL_B);
}

TEST(PagePin, APinnedPageTurnsOnePageAtATime) {
  EXPECT_TRUE(spread::onePageAtATime(true, false, true));
  EXPECT_FALSE(spread::onePageAtATime(false, false, true));  // tall mode turns whole spreads
}
