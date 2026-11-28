// dip-q1f.26: three clicks of a page key, the third within 450 ms of the
// first, open the contact sheet; the turns the clicks made are undone from a
// copy taken before the first of them.
#include <gtest/gtest.h>

#include "dyadink/TripleClick.h"

using triple_click::Detector;
using triple_click::Frame;
using triple_click::Keeper;
using triple_click::Step;
using triple_click::WINDOW_MS;

namespace {
// A page key going down alone: +1 NEXT, -1 PREV.
Frame click(const int8_t way) { return Frame{way, 1, false, false}; }
Frame idle() { return Frame{0, 0, false, false}; }

struct Clicks {
  Detector d;
  bool allowed = true;
  bool mayStart = true;
  Step at(const unsigned long ms, const Frame& f) { return d.update(f, ms, allowed, mayStart); }
};
}  // namespace

TEST(TripleClick, ThreeQuickNextClicksOpenOnTheThird) {
  Clicks c;
  EXPECT_EQ(c.at(0, click(1)), Step::First);
  EXPECT_EQ(c.at(80, idle()), Step::None);
  EXPECT_EQ(c.at(150, click(1)), Step::None);
  EXPECT_EQ(c.at(300, click(1)), Step::Open);
  EXPECT_FALSE(c.d.active());
}

TEST(TripleClick, PrevKeysOpenItToo) {
  Clicks c;
  EXPECT_EQ(c.at(0, click(-1)), Step::First);
  EXPECT_EQ(c.at(140, click(-1)), Step::None);
  EXPECT_EQ(c.at(280, click(-1)), Step::Open);
}

TEST(TripleClick, TheThirdAtTheWindowsEdgeStillOpens) {
  Clicks c;
  c.at(0, click(1));
  c.at(200, click(1));
  EXPECT_EQ(c.at(WINDOW_MS, click(1)), Step::Open);
}

TEST(TripleClick, ATooSlowThirdClickIsAPlainClickThatBeginsAgain) {
  Clicks c;
  c.at(0, click(1));
  c.at(250, click(1));
  // Past the window: this click may begin three of its own.
  EXPECT_EQ(c.at(WINDOW_MS + 1, click(1)), Step::First);
  EXPECT_EQ(c.at(WINDOW_MS + 150, click(1)), Step::None);
  EXPECT_EQ(c.at(WINDOW_MS + 300, click(1)), Step::Open);
}

TEST(TripleClick, ReadingAtFourTurnsASecondNeverOpens) {
  Clicks c;
  for (unsigned long ms = 0; ms < 5000; ms += 250) EXPECT_NE(c.at(ms, click(1)), Step::Open) << ms;
}

TEST(TripleClick, OneAndTwoClicksAreOnlyTurns) {
  Clicks c;
  EXPECT_EQ(c.at(0, click(1)), Step::First);
  EXPECT_EQ(c.at(150, click(1)), Step::None);
  EXPECT_EQ(c.at(1000, idle()), Step::None);
  EXPECT_FALSE(c.d.active());  // the window passed: nothing to undo
}

TEST(TripleClick, EitherHalfsKeyCountsTheSameWay) {
  // L-NEXT and R-NEXT are both NEXT: the frame carries the way, not the key.
  Clicks c;
  c.at(0, click(1));
  c.at(120, idle());
  c.at(150, click(1));
  EXPECT_EQ(c.at(300, click(1)), Step::Open);
}

TEST(TripleClick, AClickTheOtherWayBeginsAgainFromThatClick) {
  Clicks c;
  c.at(0, click(1));
  c.at(150, click(1));
  EXPECT_EQ(c.at(250, click(-1)), Step::First);
  EXPECT_EQ(c.at(350, click(-1)), Step::None);
  EXPECT_EQ(c.at(450, click(-1)), Step::Open);
}

TEST(TripleClick, AChordOrARolledKeyEndsTheClicks) {
  Clicks c;
  c.at(0, click(1));
  c.at(150, click(1));
  // The second NEXT key down while the first is still held.
  EXPECT_EQ(c.at(200, Frame{1, 2, false, false}), Step::None);
  EXPECT_FALSE(c.d.active());
  EXPECT_EQ(c.at(300, click(1)), Step::First);
}

TEST(TripleClick, ResetForAChordTheReaderTookEndsThem) {
  Clicks c;
  c.at(0, click(1));
  c.d.reset();
  EXPECT_EQ(c.at(150, click(1)), Step::First);
}

TEST(TripleClick, MenuSelectOrPowerBetweenEndsThem) {
  Clicks c;
  c.at(0, click(1));
  c.at(100, click(1));
  EXPECT_EQ(c.at(200, Frame{0, 1, true, false}), Step::None);
  EXPECT_EQ(c.at(300, click(1)), Step::First);
}

TEST(TripleClick, ARemotesClicksNeverCountAndBreakTheKeys) {
  Clicks c;
  EXPECT_EQ(c.at(0, Frame{1, 0, false, true}), Step::None);
  EXPECT_EQ(c.at(100, Frame{1, 0, false, true}), Step::None);
  EXPECT_EQ(c.at(200, Frame{1, 0, false, true}), Step::None);
  EXPECT_FALSE(c.d.active());
  c.at(300, click(1));
  c.at(400, click(1));
  EXPECT_EQ(c.at(500, Frame{1, 0, false, true}), Step::None);
  EXPECT_EQ(c.at(600, click(1)), Step::First);
}

TEST(TripleClick, AHeldKeyIsOneClick) {
  // Held past the window (a chapter skip at 700 ms), it began clicks that ran out.
  Clicks c;
  EXPECT_EQ(c.at(0, click(1)), Step::First);
  EXPECT_EQ(c.at(600, Frame{0, 1, false, false}), Step::None);
  EXPECT_FALSE(c.d.active());
  EXPECT_EQ(c.at(800, click(1)), Step::First);
}

TEST(TripleClick, NothingCountsWhereTheSheetCannotOpen) {
  // Landscape, a menu over the page, the end-of-book screen.
  Clicks c;
  c.allowed = false;
  EXPECT_EQ(c.at(0, click(1)), Step::None);
  EXPECT_EQ(c.at(100, click(1)), Step::None);
  EXPECT_EQ(c.at(200, click(1)), Step::None);
}

TEST(TripleClick, TheSheetNotAllowedAtTheThirdClickLetsItTurn) {
  Clicks c;
  c.at(0, click(1));
  c.at(100, click(1));
  c.allowed = false;  // the second turn reached the end of the book
  EXPECT_EQ(c.at(200, click(1)), Step::None);
  EXPECT_FALSE(c.d.active());
}

TEST(TripleClick, NoClicksBeginWhileAnEarlierTurnWaits) {
  Clicks c;
  c.mayStart = false;
  EXPECT_EQ(c.at(0, click(1)), Step::None);
  c.mayStart = true;
  EXPECT_EQ(c.at(100, click(1)), Step::First);
  // Once begun, a turn of the clicks' own that waits does not stop them.
  c.mayStart = false;
  EXPECT_EQ(c.at(200, click(1)), Step::None);
  EXPECT_EQ(c.at(300, click(1)), Step::Open);
}

namespace {
struct Place {
  int spine = 0;
  int page = 0;
};
}  // namespace

TEST(TurnKeeper, TheFirstTurnAfterTheFirstClickTakesTheCopy) {
  Keeper<Place> k;
  EXPECT_FALSE(k.wantsCopy());  // a turn before any click keeps nothing
  k.arm();
  ASSERT_TRUE(k.wantsCopy());
  k.keep() = Place{3, 10};      // the first click's turn, from page 10
  EXPECT_FALSE(k.wantsCopy());  // the second click's turn leaves the copy
  EXPECT_TRUE(k.hasCopy());
  EXPECT_EQ(k.startOr(Place{3, 14}).page, 10);
}

TEST(TurnKeeper, WithNoTurnYetTheStartIsWhereTheReaderIs) {
  // Both turns still queued behind a render: nothing to undo.
  Keeper<Place> k;
  k.arm();
  EXPECT_FALSE(k.hasCopy());
  EXPECT_EQ(k.startOr(Place{2, 7}).page, 7);
}

TEST(TurnKeeper, ANewFirstClickForgetsTheLastCopy) {
  Keeper<Place> k;
  k.arm();
  k.keep() = Place{1, 4};
  k.arm();
  EXPECT_FALSE(k.hasCopy());
  EXPECT_TRUE(k.wantsCopy());
}

TEST(TurnKeeper, DisarmedItKeepsNothing) {
  Keeper<Place> k;
  k.arm();
  k.keep() = Place{1, 4};
  k.disarm();
  EXPECT_FALSE(k.hasCopy());
  EXPECT_FALSE(k.wantsCopy());
  EXPECT_EQ(k.startOr(Place{1, 6}).page, 6);
}

TEST(TurnKeeper, ACrossChapterTurnIsUndoneToTheFirstChapter) {
  // From the last page of spine 4 into spine 5: the copy holds spine 4.
  Keeper<Place> k;
  k.arm();
  k.keep() = Place{4, 21};
  const Place start = k.startOr(Place{5, 1});
  EXPECT_EQ(start.spine, 4);
  EXPECT_EQ(start.page, 21);
}
