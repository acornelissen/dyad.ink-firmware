// dip-7cg.76.4: a page key that turns on release starts the turn's card reads
// as it goes down. The press is prepared only when a page key goes down alone,
// and dropped when it becomes a hold, a chord or meets another key; its
// release keeps what was loaded for the turn's render.
#include <gtest/gtest.h>

#include <vector>

#include "dyadink/PressTurn.h"

using press_turn::Keys;
using press_turn::Layout;
using press_turn::Pages;
using press_turn::Step;
using press_turn::Tracker;

namespace {
constexpr unsigned long HOLD = 700;

Keys none() { return Keys{}; }
// One key down `ms` so far; `pressed` on the frame it went down.
Keys down(const int8_t turn, const unsigned long ms, const bool pressed = false) { return Keys{1, turn, pressed, ms}; }
Keys two(const int8_t turn, const unsigned long ms) { return Keys{2, turn, true, ms}; }

std::vector<int> list(const Pages& p) { return std::vector<int>(p.index, p.index + p.count); }
}  // namespace

TEST(PressTurnTracker, NextKeyGoingDownPreparesAForwardTurn) {
  Tracker t;
  EXPECT_EQ(t.update(none(), HOLD, true), Step::None);
  EXPECT_EQ(t.update(down(1, 0, true), HOLD, true), Step::Prepare);
  EXPECT_TRUE(t.forward());
}

TEST(PressTurnTracker, PrevKeyGoingDownPreparesABackwardTurn) {
  Tracker t;
  t.update(none(), HOLD, true);
  EXPECT_EQ(t.update(down(-1, 0, true), HOLD, true), Step::Prepare);
  EXPECT_FALSE(t.forward());
}

TEST(PressTurnTracker, KeepsAskingWhileTheKeyIsDown) {
  Tracker t;
  t.update(none(), HOLD, true);
  t.update(down(1, 0, true), HOLD, true);
  for (unsigned long ms = 10; ms < HOLD; ms += 10) EXPECT_EQ(t.update(down(1, ms), HOLD, true), Step::Prepare);
}

TEST(PressTurnTracker, ReleaseKeepsThePagesForTheTurn) {
  Tracker t;
  t.update(none(), HOLD, true);
  t.update(down(1, 0, true), HOLD, true);
  t.update(down(1, 90), HOLD, true);
  EXPECT_EQ(t.update(none(), HOLD, true), Step::None);  // not Drop: the render takes them
}

TEST(PressTurnTracker, HoldDropsAtTheLongPress) {
  Tracker t;
  t.update(none(), HOLD, true);
  t.update(down(1, 0, true), HOLD, true);
  EXPECT_EQ(t.update(down(1, HOLD - 1), HOLD, true), Step::Prepare);
  // The frame the long press fires: dropped before the chapter skip runs.
  EXPECT_EQ(t.update(down(1, HOLD), HOLD, true), Step::Drop);
  EXPECT_EQ(t.update(down(1, HOLD + 100), HOLD, true), Step::None);
  EXPECT_EQ(t.update(none(), HOLD, true), Step::None);
}

TEST(PressTurnTracker, ASecondKeyDropsIt) {
  // Both NEXT keys (a chord), or a page key with MENU or SELECT.
  Tracker t;
  t.update(none(), HOLD, true);
  t.update(down(1, 0, true), HOLD, true);
  EXPECT_EQ(t.update(two(1, 60), HOLD, true), Step::Drop);
  // Nothing more for this press, even once one key is up again.
  EXPECT_EQ(t.update(down(1, 120), HOLD, true), Step::None);
  EXPECT_EQ(t.update(none(), HOLD, true), Step::None);
  // The next press is a press of its own.
  EXPECT_EQ(t.update(down(1, 0, true), HOLD, true), Step::Prepare);
}

TEST(PressTurnTracker, AnotherKeyInPlaceOfThePageKeyDropsIt) {
  // The page key up and MENU down between two frames.
  Tracker t;
  t.update(none(), HOLD, true);
  t.update(down(1, 0, true), HOLD, true);
  EXPECT_EQ(t.update(down(0, 0, true), HOLD, true), Step::Drop);
}

TEST(PressTurnTracker, OtherKeysPrepareNothing) {
  Tracker t;
  t.update(none(), HOLD, true);
  EXPECT_EQ(t.update(down(0, 0, true), HOLD, true), Step::None);
  // A page key joining MENU is a second key, not a press of its own.
  EXPECT_EQ(t.update(two(1, 50), HOLD, true), Step::None);
  EXPECT_EQ(t.update(down(1, 100), HOLD, true), Step::None);
}

TEST(PressTurnTracker, AKeyAlreadyDownIsNotAPress) {
  // Held from another screen, or the frame of its edge missed.
  Tracker t;
  EXPECT_EQ(t.update(down(1, 300), HOLD, true), Step::None);
  EXPECT_EQ(t.update(down(1, 310), HOLD, true), Step::None);
  EXPECT_EQ(t.update(none(), HOLD, true), Step::None);
  EXPECT_EQ(t.update(down(1, 0, true), HOLD, true), Step::Prepare);
}

TEST(PressTurnTracker, NotWhenTheReaderDoesNotAllowIt) {
  // Long press off (turns on press), a menu over the page, the end of the book.
  Tracker t;
  t.update(none(), HOLD, true);
  EXPECT_EQ(t.update(down(1, 0, true), HOLD, false), Step::None);
  EXPECT_EQ(t.update(down(1, 20), HOLD, true), Step::None);
}

TEST(PressTurnTracker, DropsWhenTheReaderStopsAllowingIt) {
  Tracker t;
  t.update(none(), HOLD, true);
  t.update(down(1, 0, true), HOLD, true);
  EXPECT_EQ(t.update(down(1, 30), HOLD, false), Step::Drop);
}

TEST(PressTurnTracker, ARemoteClickIsNotAPress) {
  // The page turner's click shows no key held: there is no press to prepare.
  Tracker t;
  t.update(none(), HOLD, true);
  EXPECT_EQ(t.update(Keys{0, 0, true, 0}, HOLD, true), Step::None);
}

TEST(PressTurnPages, SinglePage) {
  EXPECT_EQ(list(press_turn::pagesAfterTurn(true, 4, 10, false, Layout::Single)), (std::vector<int>{5}));
  EXPECT_EQ(list(press_turn::pagesAfterTurn(false, 4, 10, false, Layout::Single)), (std::vector<int>{3}));
}

TEST(PressTurnPages, NoneWhenTheTurnLeavesTheChapter) {
  EXPECT_EQ(press_turn::pagesAfterTurn(true, 9, 10, false, Layout::Single).count, 0);
  EXPECT_EQ(press_turn::pagesAfterTurn(false, 0, 10, false, Layout::Single).count, 0);
  EXPECT_EQ(press_turn::pagesAfterTurn(true, 8, 10, false, Layout::Spread).count, 0);
  EXPECT_EQ(press_turn::pagesAfterTurn(false, 1, 10, false, Layout::Spread).count, 0);
  EXPECT_EQ(press_turn::pagesAfterTurn(true, 9, 10, false, Layout::Staggered).count, 0);
  EXPECT_EQ(press_turn::pagesAfterTurn(false, 0, 10, false, Layout::Staggered).count, 0);
}

TEST(PressTurnPages, NoneWhenThePagesAreNotLaidOutYet) {
  // A chapter still building turns on, but its next page is not there to load.
  EXPECT_EQ(press_turn::pagesAfterTurn(true, 9, 10, true, Layout::Single).count, 0);
  EXPECT_EQ(list(press_turn::pagesAfterTurn(true, 8, 11, true, Layout::Spread)), (std::vector<int>{10}));
}

TEST(PressTurnPages, WholeSpreadsTurnTwoPages) {
  EXPECT_EQ(list(press_turn::pagesAfterTurn(true, 2, 10, false, Layout::Spread)), (std::vector<int>{4, 5}));
  // From the right-hand page too: the spread is what turns.
  EXPECT_EQ(list(press_turn::pagesAfterTurn(true, 3, 10, false, Layout::Spread)), (std::vector<int>{4, 5}));
  EXPECT_EQ(list(press_turn::pagesAfterTurn(false, 4, 10, false, Layout::Spread)), (std::vector<int>{2, 3}));
  // An odd last page leaves panel B blank.
  EXPECT_EQ(list(press_turn::pagesAfterTurn(true, 6, 9, false, Layout::Spread)), (std::vector<int>{8}));
}

TEST(PressTurnPages, StaggeredTurnsLoadBothPanelsPages) {
  // The render draws both panels' pages, the one that stays as well.
  EXPECT_EQ(list(press_turn::pagesAfterTurn(true, 2, 10, false, Layout::Staggered)), (std::vector<int>{4, 3}));
  EXPECT_EQ(list(press_turn::pagesAfterTurn(true, 3, 10, false, Layout::Staggered)), (std::vector<int>{4, 5}));
  EXPECT_EQ(list(press_turn::pagesAfterTurn(false, 4, 10, false, Layout::Staggered)), (std::vector<int>{4, 3}));
}

TEST(PressTurnPages, CompanionTurnsOnePage) {
  EXPECT_EQ(list(press_turn::pagesAfterTurn(true, 2, 10, false, Layout::Companion)), (std::vector<int>{3}));
  EXPECT_EQ(list(press_turn::pagesAfterTurn(false, 2, 10, false, Layout::Companion)), (std::vector<int>{1}));
}

namespace {
struct FakePage {
  int id;
};
}  // namespace

TEST(PressTurnPrepared, ARenderTakesOnlyThePageItWouldLoad) {
  press_turn::Prepared<FakePage> p;
  p.put(7, 4, std::make_unique<FakePage>(FakePage{4}));
  p.put(7, 5, std::make_unique<FakePage>(FakePage{5}));
  EXPECT_EQ(p.take(8, 4), nullptr);  // another section: a re-layout
  EXPECT_EQ(p.take(7, 6), nullptr);  // another page
  auto page = p.take(7, 5);
  ASSERT_NE(page, nullptr);
  EXPECT_EQ(page->id, 5);
  EXPECT_EQ(p.take(7, 5), nullptr);  // taken once
  EXPECT_EQ(p.held(), 1);
}

TEST(PressTurnPrepared, KeepOnlyFreesWhatTheTurnDoesNotShow) {
  press_turn::Prepared<FakePage> p;
  p.put(7, 4, std::make_unique<FakePage>(FakePage{4}));
  p.put(7, 5, std::make_unique<FakePage>(FakePage{5}));
  Pages back;
  back.count = 2;
  back.index[0] = 2;
  back.index[1] = 5;
  p.keepOnly(7, back);
  EXPECT_FALSE(p.has(7, 4));
  EXPECT_TRUE(p.has(7, 5));
  p.keepOnly(8, back);  // a new section: nothing of the old one stays
  EXPECT_EQ(p.held(), 0);
}

TEST(PressTurnPrepared, APageTheCardWouldNotGiveIsTriedOnce) {
  press_turn::Prepared<FakePage> p;
  p.put(7, 4, nullptr);
  EXPECT_TRUE(p.has(7, 4));
  EXPECT_EQ(p.take(7, 4), nullptr);
  EXPECT_FALSE(p.has(7, 4));
}

TEST(PressTurnPrepared, HoldsNoMoreThanASpread) {
  press_turn::Prepared<FakePage> p;
  p.put(7, 1, std::make_unique<FakePage>(FakePage{1}));
  p.put(7, 2, std::make_unique<FakePage>(FakePage{2}));
  p.put(7, 3, std::make_unique<FakePage>(FakePage{3}));
  EXPECT_EQ(p.held(), 2);
  p.clear();
  EXPECT_EQ(p.held(), 0);
}
