// dip-q1f.26: the contact sheet's grid, its sheets of a chapter's pages, and
// the focus moving across sheets and chapters.
#include <gtest/gtest.h>

#include "dyadink/ContactSheet.h"

using namespace contact_sheet;

namespace {
constexpr int SPINES = 10;
constexpr Chapter done(const int spine, const int pages) { return Chapter{spine, pages, false}; }
constexpr Chapter building(const int spine, const int pages) { return Chapter{spine, pages, true}; }
}  // namespace

TEST(ContactSheetGrid, SixteenCellsAPanelFitThePortraitPanel) {
  EXPECT_EQ(PER_SHEET, 32);
  EXPECT_EQ(THUMB_W, 96);
  EXPECT_EQ(THUMB_H, 160);
  EXPECT_EQ(THUMB_BYTES, 1920);
  for (int cell = 0; cell < PER_PANEL; ++cell) {
    const Rect f = focusRect(cell);
    EXPECT_GE(f.x, 0) << cell;
    EXPECT_LE(f.x + f.w, PAGE_W) << cell;
    EXPECT_GE(f.y, 0) << cell;
    EXPECT_LE(f.y + f.h, PAGE_H) << cell;
  }
}

TEST(ContactSheetGrid, AFocusFrameNeverCoversAnotherCell) {
  for (int a = 0; a < PER_PANEL; ++a) {
    const Rect f = focusRect(a);
    for (int b = 0; b < PER_PANEL; ++b) {
      if (a == b) continue;
      const Rect t = thumbRect(b);
      const Rect l = labelRect(b);
      const bool overlapsThumb = f.x < t.x + t.w && t.x < f.x + f.w && f.y < t.y + t.h && t.y < f.y + f.h;
      const bool overlapsLabel = f.x < l.x + l.w && l.x < f.x + f.w && f.y < l.y + l.h && l.y < f.y + f.h;
      EXPECT_FALSE(overlapsThumb || overlapsLabel) << a << " over " << b;
    }
  }
}

TEST(ContactSheetGrid, TheGridSitsInTheMiddleOfThePanel) {
  EXPECT_EQ(thumbRect(0).x, PAGE_W - (thumbRect(COLS - 1).x + THUMB_W));
  EXPECT_EQ(thumbRect(1).y, thumbRect(0).y);
  EXPECT_EQ(thumbRect(COLS).x, thumbRect(0).x);
}

TEST(ContactSheetGrid, ThePanelReadFirstHoldsTheFirstSixteen) {
  EXPECT_EQ(firstCellOn(true, false), 0);
  EXPECT_EQ(firstCellOn(false, false), PER_PANEL);
  // Upside down, panel B is on the left and read first.
  EXPECT_EQ(firstCellOn(false, true), 0);
  EXPECT_EQ(firstCellOn(true, true), PER_PANEL);
}

TEST(ContactSheetOpen, OpensWithTheStartPageMidSheet) {
  const View v = openAt(done(3, 100), 40);
  EXPECT_EQ(v, (View{3, 40 - OPEN_CELL, 40}));
  EXPECT_EQ(v.focus - v.first, OPEN_CELL);
}

TEST(ContactSheetOpen, NearTheChaptersStartTheSheetBeginsAtItsFirstPage) {
  EXPECT_EQ(openAt(done(0, 100), 5), (View{0, 0, 5}));
}

TEST(ContactSheetOpen, NearAFinishedChaptersEndTheSheetEndsOnItsLastPage) {
  const View v = openAt(done(1, 50), 48);
  EXPECT_EQ(v.first, 50 - PER_SHEET);
  EXPECT_EQ(v.focus, 48);
}

TEST(ContactSheetOpen, AShortChapterFitsOneSheet) { EXPECT_EQ(openAt(done(1, 9), 8), (View{1, 0, 8})); }

TEST(ContactSheetOpen, AChapterStillBuildingIsNotClampedToItsPagesSoFar) {
  const View v = openAt(building(2, 30), 28);
  EXPECT_EQ(v.first, 28 - OPEN_CELL);
}

TEST(ContactSheetOpen, AStartPastThePagesLaidOutComesBackToTheLast) {
  EXPECT_EQ(openAt(done(1, 10), 50).focus, 9);
  EXPECT_EQ(openAt(building(1, 10), 50).focus, 10);  // the next, once built
}

TEST(ContactSheetMove, OneCellOnAndBackWithinTheSheet) {
  const Chapter c = done(2, 100);
  View v{2, 32, 40};
  EXPECT_EQ(moveCell(v, c, true, SPINES), Move::Focus);
  EXPECT_EQ(v, (View{2, 32, 41}));
  EXPECT_EQ(moveCell(v, c, false, SPINES), Move::Focus);
  EXPECT_EQ(v, (View{2, 32, 40}));
}

TEST(ContactSheetMove, OffTheSheetsEndShowsTheNextSheet) {
  const Chapter c = done(2, 100);
  View v{2, 32, 63};
  EXPECT_EQ(moveCell(v, c, true, SPINES), Move::Sheet);
  EXPECT_EQ(v, (View{2, 64, 64}));
}

TEST(ContactSheetMove, OffTheSheetsStartShowsThePreviousSheet) {
  const Chapter c = done(2, 100);
  View v{2, 64, 64};
  EXPECT_EQ(moveCell(v, c, false, SPINES), Move::Sheet);
  EXPECT_EQ(v, (View{2, 32, 63}));
}

TEST(ContactSheetMove, BackFromASheetNearTheStartStopsAtPageZero) {
  // Opened mid-chapter on page 17 (first 5): the sheet before starts at 0.
  const Chapter c = done(2, 100);
  View v{2, 5, 5};
  EXPECT_EQ(moveCell(v, c, false, SPINES), Move::Sheet);
  EXPECT_EQ(v, (View{2, 0, 4}));
}

TEST(ContactSheetMove, PastTheChaptersLastPageIntoTheNext) {
  const Chapter c = done(2, 30);
  View v{2, 6, 29};
  EXPECT_EQ(moveCell(v, c, true, SPINES), Move::NextChapter);
  EXPECT_EQ(v.focus, 29);  // left for enterNext()
  EXPECT_EQ(enterNext(building(3, 0)), (View{3, 0, 0}));
}

TEST(ContactSheetMove, BeforeTheChaptersFirstPageIntoTheEndOfThePrevious) {
  const Chapter c = done(2, 30);
  View v{2, 0, 0};
  EXPECT_EQ(moveCell(v, c, false, SPINES), Move::PrevChapter);
  EXPECT_EQ(enterPrev(done(1, 50)), (View{1, 50 - PER_SHEET, 49}));
  EXPECT_EQ(enterPrev(done(1, 5)), (View{1, 0, 4}));
  EXPECT_EQ(enterPrev(building(1, 0)), (View{1, 0, 0}));  // not built: its first cell
}

TEST(ContactSheetMove, TheBooksFirstAndLastPagesGoNowhere) {
  View first{0, 0, 0};
  EXPECT_EQ(moveCell(first, done(0, 10), false, SPINES), Move::None);
  View last{SPINES - 1, 0, 9};
  EXPECT_EQ(moveCell(last, done(SPINES - 1, 10), true, SPINES), Move::None);
  EXPECT_EQ(last.focus, 9);
}

TEST(ContactSheetMove, FocusMayReachTheFirstPageStillBuilding) {
  const Chapter c = building(2, 10);
  View v{2, 0, 9};
  EXPECT_EQ(moveCell(v, c, true, SPINES), Move::Focus);
  EXPECT_EQ(v.focus, 10);
  EXPECT_EQ(moveCell(v, c, true, SPINES), Move::NextChapter);
}

TEST(ContactSheetMove, AWholeSheetKeepsTheCell) {
  const Chapter c = done(2, 100);
  View v{2, 32, 40};
  EXPECT_EQ(moveSheet(v, c, true, SPINES), Move::Sheet);
  EXPECT_EQ(v, (View{2, 64, 72}));
  EXPECT_EQ(moveSheet(v, c, false, SPINES), Move::Sheet);
  EXPECT_EQ(v, (View{2, 32, 40}));
}

TEST(ContactSheetMove, AWholeSheetOnToAShortLastSheetFocusesItsLastPage) {
  const Chapter c = done(2, 80);
  View v{2, 32, 62};
  EXPECT_EQ(moveSheet(v, c, true, SPINES), Move::Sheet);
  EXPECT_EQ(v, (View{2, 64, 79}));
}

TEST(ContactSheetMove, AWholeSheetFromTheLastSheetIsTheNextChapter) {
  View v{2, 64, 70};
  EXPECT_EQ(moveSheet(v, done(2, 80), true, SPINES), Move::NextChapter);
  View w{2, 0, 3};
  EXPECT_EQ(moveSheet(w, done(2, 60), false, SPINES), Move::PrevChapter);
}

TEST(ContactSheetMove, AWholeSheetAtTheBooksEndsGoesToItsFirstOrLastPage) {
  View v{SPINES - 1, 0, 3};
  EXPECT_EQ(moveSheet(v, done(SPINES - 1, 10), true, SPINES), Move::Focus);
  EXPECT_EQ(v.focus, 9);
  EXPECT_EQ(moveSheet(v, done(SPINES - 1, 10), true, SPINES), Move::None);
  View w{0, 0, 6};
  EXPECT_EQ(moveSheet(w, done(0, 10), false, SPINES), Move::Focus);
  EXPECT_EQ(w.focus, 0);
}

TEST(ContactSheetMove, AWholeSheetBackNearTheStartStopsAtZero) {
  View v{2, 5, 20};
  EXPECT_EQ(moveSheet(v, done(2, 100), false, SPINES), Move::Sheet);
  EXPECT_EQ(v, (View{2, 0, 0}));
}

TEST(ContactSheetMove, RiffleThroughAWholeChapterAndBack) {
  const Chapter c = done(4, 70);
  View v = openAt(c, 0);
  int visited = 1;
  while (moveCell(v, c, true, SPINES) != Move::NextChapter) {
    ++visited;
    ASSERT_GE(v.focus, v.first);
    ASSERT_LT(v.focus, v.first + PER_SHEET);
  }
  EXPECT_EQ(visited, 70);
  EXPECT_EQ(v.focus, 69);
  while (moveCell(v, c, false, SPINES) != Move::PrevChapter) {
    ASSERT_GE(v.focus, v.first);
    ASSERT_LT(v.focus, v.first + PER_SHEET);
  }
  EXPECT_EQ(v, (View{4, 0, 0}));
}

TEST(ContactSheetCells, PagesBuildingAndEmpty) {
  const View v{1, 32, 32};
  EXPECT_EQ(cellAt(v, done(1, 40), 7), Cell::Page);
  EXPECT_EQ(cellAt(v, done(1, 40), 8), Cell::Empty);
  EXPECT_EQ(cellAt(v, building(1, 40), 8), Cell::Building);
  EXPECT_EQ(cellAt(View{1, 0, 0}, building(1, 0), 0), Cell::Building);
}

TEST(ContactSheetRepeat, APressMovesOneCell) {
  Repeat r;
  const auto s = r.update(1, 1, 0);
  EXPECT_EQ(s.cells, 1);
  EXPECT_EQ(s.sheets, 0);
  EXPECT_EQ(r.update(0, 1, 100).cells, 0);
  EXPECT_EQ(r.update(-1, -1, 0).cells, -1);
}

TEST(ContactSheetRepeat, HeldItMovesAWholeSheetThenAnotherEvery700Ms) {
  Repeat r;
  r.update(1, 1, 0);
  EXPECT_EQ(r.update(0, 1, 499).sheets, 0);
  EXPECT_EQ(r.update(0, 1, 500).sheets, 1);
  EXPECT_EQ(r.update(0, 1, 900).sheets, 0);
  EXPECT_EQ(r.update(0, 1, 1199).sheets, 0);
  EXPECT_EQ(r.update(0, 1, 1200).sheets, 1);
}

TEST(ContactSheetRepeat, AFrameHeldUpLongDoesNotJumpSeveralSheets) {
  Repeat r;
  r.update(-1, -1, 0);
  EXPECT_EQ(r.update(0, -1, 3000).sheets, -1);
  EXPECT_EQ(r.update(0, -1, 3010).sheets, 0);
}

TEST(ContactSheetRepeat, LetGoOrTheOtherWayStopsIt) {
  Repeat r;
  r.update(1, 1, 0);
  EXPECT_EQ(r.update(0, 0, 600).sheets, 0);
  EXPECT_EQ(r.update(0, 1, 700).sheets, 0);  // held again without a press
  Repeat both;
  both.update(1, 1, 0);
  EXPECT_EQ(both.update(0, 0, 800).sheets, 0);  // both ways held reads as neither
}

TEST(ContactSheetSlots, FindsWhatWasFilled) {
  Slots<PER_SHEET> s;
  EXPECT_EQ(s.find(1, 3), -1);
  const int i = s.claim(1, 3);
  EXPECT_EQ(s.find(1, 3), -1);  // claimed, not drawn yet
  s.fill(i);
  EXPECT_EQ(s.find(1, 3), i);
  EXPECT_EQ(s.find(2, 3), -1);
}

TEST(ContactSheetSlots, TheLeastRecentlyUsedGoesFirst) {
  Slots<PER_SHEET> s;
  for (int p = 0; p < PER_SHEET; ++p) s.fill(s.claim(0, p));
  s.touch(s.find(0, 0));  // page 0 shown again
  s.fill(s.claim(0, 100));
  EXPECT_NE(s.find(0, 0), -1);
  EXPECT_EQ(s.find(0, 1), -1);  // the oldest
  EXPECT_NE(s.find(0, 100), -1);
}

TEST(ContactSheetSlots, ASheetShownNeverPushesOutItsOwnPages) {
  Slots<3 * PER_SHEET> s;
  // Sheet after sheet: each shown sheet touches its pages, then draws the next.
  for (int first = 0; first < 10 * PER_SHEET; first += PER_SHEET) {
    for (int p = first; p < first + PER_SHEET; ++p) {
      int i = s.find(0, p);
      if (i < 0) {
        i = s.claim(0, p);
        s.fill(i);
      }
      s.touch(i);
    }
    for (int p = first; p < first + PER_SHEET; ++p) EXPECT_NE(s.find(0, p), -1) << first << " " << p;
  }
  // The two sheets before the last are still kept.
  EXPECT_NE(s.find(0, 7 * PER_SHEET), -1);
  EXPECT_EQ(s.find(0, 6 * PER_SHEET), -1);
}
