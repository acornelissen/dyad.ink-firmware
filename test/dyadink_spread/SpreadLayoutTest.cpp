// dyad.ink spread presenter (FW-02): page N on panel A, N+1 on panel B. Spreads
// restart at each chapter, so a chapter always opens on panel A.
#include <gtest/gtest.h>

#include "dyadink/SpreadLayout.h"

TEST(SpreadLayout, SpreadsStartOnEvenPages) {
  EXPECT_EQ(spread::leftPageOf(0), 0);
  EXPECT_EQ(spread::leftPageOf(1), 0);
  EXPECT_EQ(spread::leftPageOf(2), 2);
  EXPECT_EQ(spread::leftPageOf(7), 6);
}

TEST(SpreadLayout, RightPageIsAbsentWhenTheChapterEndsOnTheLeft) {
  EXPECT_TRUE(spread::hasRightPage(0, 2));
  EXPECT_FALSE(spread::hasRightPage(0, 1));
  EXPECT_TRUE(spread::hasRightPage(4, 6));
  EXPECT_FALSE(spread::hasRightPage(4, 5));
}

TEST(SpreadLayout, ForwardTurnAdvancesByTwoWithinTheChapter) {
  EXPECT_TRUE(spread::forwardStaysInSection(0, 5, false));   // 0-1 -> 2-3
  EXPECT_TRUE(spread::forwardStaysInSection(2, 5, false));   // 2-3 -> 4
  EXPECT_FALSE(spread::forwardStaysInSection(4, 5, false));  // 4 is the last spread
  EXPECT_FALSE(spread::forwardStaysInSection(4, 6, false));  // 4-5 is the last spread
  // Still paginating: the next spread may not be laid out yet, but it exists.
  EXPECT_TRUE(spread::forwardStaysInSection(4, 6, true));
  // A partial cache ends mid-chapter, so its last spread is not the chapter's.
  EXPECT_TRUE(spread::forwardStaysInSection(4, 5, true));
}

TEST(SpreadLayout, BackwardTurnFromTheChapterStartLandsOnTheLastSpread) {
  EXPECT_TRUE(spread::backwardStaysInSection(2));
  EXPECT_FALSE(spread::backwardStaysInSection(0));
  EXPECT_EQ(spread::lastSpreadStart(1), 0);
  EXPECT_EQ(spread::lastSpreadStart(5), 4);
  EXPECT_EQ(spread::lastSpreadStart(6), 4);
  EXPECT_EQ(spread::lastSpreadStart(0), 0);  // an empty section still opens at 0
}

TEST(SpreadLayout, BuildTargetCoversTheRightPage) { EXPECT_EQ(spread::buildTarget(4), 5); }

// dip-q1f.1, staggered turns: each turn moves the reading position one page and
// changes one panel, so the refresh lands on the panel already read.
namespace {
spread::Shown staggered(const uint16_t page, const uint16_t pageCount) {
  return spread::shownPages(page, pageCount, true);
}
spread::Shown whole(const uint16_t page, const uint16_t pageCount) {
  return spread::shownPages(page, pageCount, false);
}
}  // namespace

TEST(SpreadLayout, WholeSpreadsShowTheLeftPageAndTheNext) {
  EXPECT_EQ(whole(0, 5), (spread::Shown{0, 1}));
  EXPECT_EQ(whole(3, 5), (spread::Shown{2, 3}));
  EXPECT_EQ(whole(4, 5), (spread::Shown{4, spread::NONE}));  // an odd last page leaves panel B blank
  EXPECT_EQ(whole(0, 1), (spread::Shown{0, spread::NONE}));
}

TEST(SpreadLayout, StaggeredKeepsEvenPagesOnAAndOddPagesOnB) {
  EXPECT_EQ(staggered(0, 6), (spread::Shown{0, 1}));
  EXPECT_EQ(staggered(1, 6), (spread::Shown{2, 1}));  // reading B; A already shows the next page
  EXPECT_EQ(staggered(2, 6), (spread::Shown{2, 3}));
  EXPECT_EQ(staggered(3, 6), (spread::Shown{4, 3}));
}

TEST(SpreadLayout, StaggeredTurnsChangeOnePanelAtATime) {
  for (const uint16_t count : {2, 3, 4, 5, 8, 9}) {
    for (uint16_t page = 0; page + 1 < count; ++page) {
      const auto before = staggered(page, count);
      const auto after = staggered(page + 1, count);
      const int changed = (before.a != after.a) + (before.b != after.b);
      EXPECT_LE(changed, 1) << "pages " << count << ", turn from " << page;
      // The panel that changes is never the one being read after the turn.
      if (before.a != after.a) EXPECT_EQ(after.b, page + 1) << count << ":" << page;
      if (before.b != after.b) EXPECT_EQ(after.a, page + 1) << count << ":" << page;
    }
  }
}

TEST(SpreadLayout, StaggeredAlwaysShowsTheReadingPage) {
  for (const uint16_t count : {1, 2, 3, 4, 5, 8, 9}) {
    for (uint16_t page = 0; page < count; ++page) {
      const auto s = staggered(page, count);
      EXPECT_TRUE(s.a == page || s.b == page) << count << ":" << page;
    }
  }
}

TEST(SpreadLayout, StaggeredChapterEndKeepsTheLastPagesRatherThanBlanking) {
  EXPECT_EQ(staggered(3, 4), (spread::Shown{2, 3}));  // last page on B: A keeps the page before
  EXPECT_EQ(staggered(4, 5), (spread::Shown{4, 3}));  // last page on A: B keeps the page before
  EXPECT_EQ(staggered(0, 1), (spread::Shown{0, spread::NONE}));
}

TEST(SpreadLayout, StaggeredTurnsMoveOnePageWithinTheChapter) {
  EXPECT_TRUE(spread::forwardStaysInSection(3, 5, false, true));
  EXPECT_FALSE(spread::forwardStaysInSection(4, 5, false, true));
  EXPECT_TRUE(spread::forwardStaysInSection(4, 5, true, true));  // still paginating
  EXPECT_TRUE(spread::backwardStaysInSection(1, true));
  EXPECT_FALSE(spread::backwardStaysInSection(0, true));
  EXPECT_EQ(spread::buildTarget(3, true), 4);  // whether A's next page exists decides the layout
  EXPECT_EQ(spread::buildTarget(4, false), 5);
}

// dip-q1f.1: which panels a render refreshes.
namespace {
constexpr spread::Shown AB01{0, 1};
constexpr spread::Shown AB21{2, 1};
struct Render {
  bool staggered = true;
  bool turn = true;
  bool forced = false;
  bool sameLayout = true;
  bool aUntouched = true;
  bool bUntouched = true;
  bool aSameImage = true;
  bool bSameImage = true;
};
uint8_t refresh(const spread::Shown last, const spread::Shown now, const Render r = {}) {
  return spread::panelsToRefresh(r.staggered, r.turn, r.forced, r.sameLayout, last, now, r.aUntouched, r.bUntouched,
                                 r.aSameImage, r.bSameImage);
}
}  // namespace

TEST(SpreadLayout, WholeSpreadsAlwaysRefreshBothPanels) {
  Render whole;
  whole.staggered = false;
  EXPECT_EQ(refresh(AB01, AB01, whole), spread::BOTH);
  whole.turn = false;
  EXPECT_EQ(refresh(AB01, AB01, whole), spread::BOTH);
}

TEST(SpreadLayout, StaggeredTurnRefreshesOnlyThePanelThatChanged) {
  EXPECT_EQ(refresh(AB01, AB21), spread::PANEL_A);
  EXPECT_EQ(refresh(AB21, (spread::Shown{2, 3})), spread::PANEL_B);
}

TEST(SpreadLayout, StaggeredTurnLeavesTheReadingPanelAloneEvenWithAStaleStatusBar) {
  Render r;
  r.bSameImage = false;  // panel B's clock or progress bar moved; B is being read
  EXPECT_EQ(refresh(AB01, AB21, r), spread::PANEL_A);
}

TEST(SpreadLayout, StaggeredTurnOntoAPageAlreadyShowingRefreshesNothing) {
  EXPECT_EQ(refresh((spread::Shown{4, 3}), (spread::Shown{4, 3})), 0);
}

TEST(SpreadLayout, StaggeredRedrawRefreshesThePanelsWhoseImageChanged) {
  Render r;
  r.turn = false;
  EXPECT_EQ(refresh(AB21, AB21, r), 0);  // a background re-render that changes nothing
  r.bSameImage = false;                  // a bookmark mark on panel B's page
  EXPECT_EQ(refresh(AB21, AB21, r), spread::PANEL_B);
  r.aUntouched = false;  // with the toolbar drawn over panel A as well
  EXPECT_EQ(refresh(AB21, AB21, r), spread::BOTH);
}

TEST(SpreadLayout, StaggeredForcedRefreshDoesBothPanels) {
  Render r;
  r.turn = false;
  r.forced = true;
  EXPECT_EQ(refresh(AB21, AB21, r), spread::BOTH);
}

TEST(SpreadLayout, StaggeredRefreshesAPanelSomethingElseDrewOn) {
  Render r;
  r.bUntouched = false;  // panel B's context screen
  EXPECT_EQ(refresh(AB01, AB21, r), spread::BOTH);
  r = Render{};
  r.aUntouched = false;  // a menu on panel A
  EXPECT_EQ(refresh(AB21, (spread::Shown{2, 3}), r), spread::BOTH);
}

TEST(SpreadLayout, StaggeredReLayoutRefreshesBoth) {
  Render r;
  r.sameLayout = false;
  EXPECT_EQ(refresh(AB01, AB21, r), spread::BOTH);
}

TEST(SpreadLayout, StaggeredTwoCoalescedTurnsRefreshBoth) {
  EXPECT_EQ(refresh(AB01, (spread::Shown{2, 3})), spread::BOTH);
}

TEST(SpreadLayout, FrameHashTellsImagesApart) {
  uint8_t a[64] = {};
  uint8_t b[64] = {};
  EXPECT_EQ(spread::frameHash(a, sizeof(a)), spread::frameHash(b, sizeof(b)));
  b[63] = 0x80;
  EXPECT_NE(spread::frameHash(a, sizeof(a)), spread::frameHash(b, sizeof(b)));
}

// Cleanup (HALF refresh) cadence.
TEST(SpreadLayout, WholeSpreadCadenceIsUnchanged) {
  auto c = spread::cadence(spread::BOTH, false, 2, 7, 5);
  EXPECT_FALSE(c.cleanup);
  EXPECT_EQ(c.a, 1);
  c = spread::cadence(spread::BOTH, false, c.a, c.b, 5);
  EXPECT_TRUE(c.cleanup);
  EXPECT_EQ(c.a, 5);
  EXPECT_EQ(c.b, 7);  // whole spreads never touch panel B's count
}

TEST(SpreadLayout, StaggeredCleanupsReachBothPanels) {
  for (const int frequency : {1, 2, 4, 5, 15}) {
    int a = frequency, b = frequency, cleanupsA = 0, cleanupsB = 0;
    for (int turn = 0; turn < 8 * frequency + 8; ++turn) {
      const uint8_t panel = turn % 2 == 0 ? spread::PANEL_A : spread::PANEL_B;
      const auto c = spread::cadence(panel, true, a, b, frequency);
      if (c.cleanup) (panel == spread::PANEL_A ? cleanupsA : cleanupsB)++;
      a = c.a;
      b = c.b;
    }
    EXPECT_GT(cleanupsA, 0) << frequency;
    EXPECT_GT(cleanupsB, 0) << frequency;
  }
}

TEST(SpreadLayout, StaggeredBothPanelsCleanUpWhenEitherIsDue) {
  const auto c = spread::cadence(spread::BOTH, true, 4, 1, 5);
  EXPECT_TRUE(c.cleanup);
  EXPECT_EQ(c.a, 5);
  EXPECT_EQ(c.b, 5);
}

TEST(SpreadLayout, StaggeredCadenceLeavesTheOtherPanelsCount) {
  const auto c = spread::cadence(spread::PANEL_B, true, 3, 4, 5);
  EXPECT_FALSE(c.cleanup);
  EXPECT_EQ(c.a, 3);
  EXPECT_EQ(c.b, 3);
}

// dip-q1f.2: whole spreads with idle-panel cleanup. The reader passes
// IDLE_CLEANUP_MAX_SKIPS: panel A cleans on every third cleanup.
static_assert(spread::IDLE_CLEANUP_MAX_SKIPS == 2, "panel A cleans every third cleanup");
TEST(SpreadLayout, IdleCleanupGoesToPanelBWhilePanelAIsRead) {
  const auto c = spread::idleCleanup(true, false, 0, 2);
  EXPECT_FALSE(c.cleanA);
  EXPECT_TRUE(c.cleanB);
  EXPECT_EQ(c.skippedA, 1);
}

TEST(SpreadLayout, IdleCleanupNothingDueCleansNothing) {
  const auto c = spread::idleCleanup(false, false, 1, 2);
  EXPECT_FALSE(c.cleanA);
  EXPECT_FALSE(c.cleanB);
  EXPECT_EQ(c.skippedA, 1);
}

TEST(SpreadLayout, IdleCleanupStillReachesPanelAEveryThirdCleanup) {
  int skipped = 0;
  for (int cleanup = 1; cleanup <= 9; ++cleanup) {
    const auto c = spread::idleCleanup(true, false, skipped, 2);
    EXPECT_TRUE(c.cleanB);
    EXPECT_EQ(c.cleanA, cleanup % 3 == 0) << "cleanup " << cleanup;
    skipped = c.skippedA;
  }
}

TEST(SpreadLayout, IdleCleanupRestartsPanelACountAfterAForcedClean) {
  auto c = spread::idleCleanup(true, false, 0, 2);     // skipped 1
  c = spread::idleCleanup(true, true, c.skippedA, 2);  // forced: A cleans, count restarts
  EXPECT_TRUE(c.cleanA);
  c = spread::idleCleanup(true, false, c.skippedA, 2);
  EXPECT_FALSE(c.cleanA);
  c = spread::idleCleanup(true, false, c.skippedA, 2);
  EXPECT_FALSE(c.cleanA);
  c = spread::idleCleanup(true, false, c.skippedA, 2);
  EXPECT_TRUE(c.cleanA);
}

TEST(SpreadLayout, PanelAMustCleanAfterAnythingElseDrewOnIt) {
  // The reader's first render (from Home or a menu), a popup or menu on panel A,
  // a grey image left on it, or a refresh asked for.
  EXPECT_TRUE(spread::panelAMustClean(false, 7, 7, false, false));
  EXPECT_TRUE(spread::panelAMustClean(true, 8, 7, false, false));
  EXPECT_TRUE(spread::panelAMustClean(true, 7, 7, true, false));
  EXPECT_TRUE(spread::panelAMustClean(true, 7, 7, false, true));
  EXPECT_FALSE(spread::panelAMustClean(true, 7, 7, false, false));
}

TEST(SpreadLayout, IdleCleanupCleansPanelAWhenItMust) {
  // A grey image left ghosting on panel A, or a refresh was asked for.
  const auto c = spread::idleCleanup(true, true, 0, 2);
  EXPECT_TRUE(c.cleanA);
  EXPECT_TRUE(c.cleanB);
  EXPECT_EQ(c.skippedA, 0);
}

// dip-q1f.5: with the companion on panel B, a turn refreshes panel A alone.
TEST(SpreadLayout, CompanionStaysOnPanelBAcrossTurns) {
  const spread::Shown before{4, spread::COMPANION};
  const spread::Shown after{5, spread::COMPANION};
  EXPECT_EQ(refresh(before, after), spread::PANEL_A);
  Render other;
  other.bUntouched = false;  // something else drew on panel B
  EXPECT_EQ(refresh(before, after, other), spread::BOTH);
  Render chapter;
  chapter.sameLayout = false;  // a new chapter: the map changes
  EXPECT_EQ(refresh(before, (spread::Shown{0, spread::COMPANION}), chapter), spread::BOTH);
}

// dip-q1f.25: Word notes hold panel B as the companion does; the reader
// refreshes panel B itself once the new page's notes are ready.
TEST(SpreadLayout, WordNotesStayOnPanelBAcrossTurns) {
  const spread::Shown before{4, spread::GLOSS};
  EXPECT_EQ(refresh(before, (spread::Shown{5, spread::GLOSS})), spread::PANEL_A);
  // Turned on from a page, or from the companion: panel B is refreshed, panel A
  // keeps its page.
  EXPECT_EQ(refresh((spread::Shown{4, 5}), before), spread::PANEL_B);
  EXPECT_EQ(refresh((spread::Shown{4, spread::COMPANION}), before), spread::PANEL_B);
}

// dip-q1f.8: tall mode, two landscape pages stacked.
TEST(SpreadLayout, SpreadsInPortraitAndInLandscapeWithTallMode) {
  using O = spread::Orientation;
  EXPECT_TRUE(spread::spreadsShown(true, O::Portrait, false));
  EXPECT_TRUE(spread::spreadsShown(true, O::Portrait, true));
  EXPECT_FALSE(spread::spreadsShown(true, O::LandscapeClockwise, false));  // landscape: panel A only, as before
  EXPECT_FALSE(spread::spreadsShown(true, O::LandscapeCounterClockwise, false));
  EXPECT_TRUE(spread::spreadsShown(true, O::LandscapeClockwise, true));  // tall mode
  EXPECT_TRUE(spread::spreadsShown(true, O::LandscapeCounterClockwise, true));
  EXPECT_FALSE(spread::spreadsShown(false, O::Portrait, true));  // no panel B
  EXPECT_FALSE(spread::spreadsShown(false, O::LandscapeClockwise, true));
}

// dip-2hi.9 (Albert, 2026-11-08): inverted portrait shows spreads too. This
// replaces the dip-q1f.8 rule that it showed panel A only.
TEST(SpreadLayout, InvertedPortraitShowsSpreads) {
  using O = spread::Orientation;
  EXPECT_TRUE(spread::spreadsShown(true, O::PortraitInverted, false));
  EXPECT_TRUE(spread::spreadsShown(true, O::PortraitInverted, true));
  EXPECT_FALSE(spread::spreadsShown(false, O::PortraitInverted, false));
}

// Upside down panel B is on the left, and in counter-clockwise landscape on
// top, so it takes the spread's first page.
TEST(SpreadLayout, PanelBComesFirstUpsideDownAndInCounterClockwiseLandscape) {
  using O = spread::Orientation;
  EXPECT_FALSE(spread::mirrored(O::Portrait));
  EXPECT_FALSE(spread::mirrored(O::LandscapeClockwise));
  EXPECT_TRUE(spread::mirrored(O::PortraitInverted));
  EXPECT_TRUE(spread::mirrored(O::LandscapeCounterClockwise));
}

TEST(SpreadLayout, MirroredSpreadPutsTheFirstPageOnPanelB) {
  EXPECT_EQ(spread::mirror(spread::shownPages(4, 10, false)), (spread::Shown{5, 4}));
  // A chapter ending on the first page leaves panel A, now second, blank.
  EXPECT_EQ(spread::mirror(spread::shownPages(8, 9, false)), (spread::Shown{spread::NONE, 8}));
  // Staggered: even pages on panel B, odd pages on panel A.
  EXPECT_EQ(spread::mirror(spread::shownPages(4, 10, true)), (spread::Shown{5, 4}));
  EXPECT_EQ(spread::mirror(spread::shownPages(5, 10, true)), (spread::Shown{5, 6}));
}

TEST(SpreadLayout, TallModeTurnsWholeSpreads) {
  // Staggered turns and the companion are portrait spreads only.
  EXPECT_TRUE(spread::onePageAtATime(true, true, false));
  EXPECT_TRUE(spread::onePageAtATime(true, false, true));
  EXPECT_FALSE(spread::onePageAtATime(false, true, true));
  EXPECT_FALSE(spread::onePageAtATime(true, false, false));
}

TEST(SpreadLayout, ABooksFirstSpreadStartsPanelAFast) {
  using spread::openingStartsFast;
  EXPECT_TRUE(openingStartsFast(true, true, false, false, false, true));
  EXPECT_FALSE(openingStartsFast(false, true, false, false, false, true));  // any later spread
  EXPECT_FALSE(openingStartsFast(true, false, false, false, false, true));  // no cleanup due: both fast anyway
  EXPECT_FALSE(openingStartsFast(true, true, true, false, false, true));    // a refresh was asked for
  EXPECT_FALSE(openingStartsFast(true, true, false, true, false, true));    // a grey image on panel A
  EXPECT_FALSE(openingStartsFast(true, true, false, false, true, false));   // mirrored: panel B is read first
  EXPECT_FALSE(openingStartsFast(true, true, false, false, false, false));  // one panel only
}
