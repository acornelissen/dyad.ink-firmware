// Build ahead: when the reader lays out the chapter next to the one being read.
#include <gtest/gtest.h>

#include "activities/reader/BuildAhead.h"

using build_ahead::Action;
using build_ahead::Frame;
using build_ahead::Plan;
using build_ahead::QuietTimer;

namespace {
// An idle frame on a laid-out chapter with a neighbour to build and nothing in the way.
Frame idleFrame() {
  Frame f{};
  f.chapterReady = true;
  f.quiet = true;
  f.wanted = true;
  f.fits = true;
  return f;
}
}  // namespace

TEST(BuildAheadQuiet, StartsOnlyAfterTheReaderStaysOnAPage) {
  QuietTimer t;
  EXPECT_FALSE(t.quiet(5000));  // nothing seen yet
  t.note(1000, false, 3, 0);
  EXPECT_FALSE(t.quiet(1000 + build_ahead::QUIET_MS - 1));
  t.note(2000, false, 3, 0);  // the same page: the quiet carries on
  EXPECT_TRUE(t.quiet(1000 + build_ahead::QUIET_MS));
}

TEST(BuildAheadQuiet, AKeyOrATurnStartsTheWaitAgain) {
  QuietTimer t;
  t.note(0, false, 3, 0);
  t.note(1400, true, 3, 0);  // a key goes down
  EXPECT_FALSE(t.quiet(1600));
  EXPECT_TRUE(t.quiet(1400 + build_ahead::QUIET_MS));

  t.note(5000, false, 3, 1);  // turned a page
  EXPECT_FALSE(t.quiet(5000 + build_ahead::QUIET_MS - 1));
  t.note(9000, false, 4, 1);  // another chapter
  EXPECT_FALSE(t.quiet(9000 + build_ahead::QUIET_MS - 1));
  EXPECT_TRUE(t.quiet(9000 + build_ahead::QUIET_MS));
}

TEST(BuildAheadQuiet, ALongerWaitUsesTheSameClock) {
  QuietTimer t;
  t.note(1000, false, 3, 0);
  EXPECT_TRUE(t.quiet(1000 + build_ahead::QUIET_MS));
  EXPECT_FALSE(t.quiet(1000 + build_ahead::QUIET_MS, 4000));
  EXPECT_TRUE(t.quiet(5000, 4000));
  t.note(5000, true, 3, 0);  // a key goes down
  EXPECT_FALSE(t.quiet(8999, 4000));
  EXPECT_TRUE(t.quiet(9000, 4000));
}

TEST(BuildAheadQuiet, AnotherScreenStartsTheWaitAgain) {
  QuietTimer t;
  t.note(0, false, 3, 0);
  t.restart();  // a menu opened over the page
  EXPECT_FALSE(t.quiet(10000));
  t.note(10000, false, 3, 0);  // back on the same page
  EXPECT_FALSE(t.quiet(10000 + build_ahead::QUIET_MS - 1));
  EXPECT_TRUE(t.quiet(10000 + build_ahead::QUIET_MS));
}

TEST(BuildAheadQuiet, SurvivesTheMillisecondCounterWrapping) {
  QuietTimer t;
  t.note(UINT32_MAX - 100, false, 0, 0);
  EXPECT_FALSE(t.quiet(UINT32_MAX));
  EXPECT_TRUE(t.quiet(build_ahead::QUIET_MS));
}

TEST(BuildAheadPlan, NextChapterFirstThenThePreviousOne) {
  Plan p;
  EXPECT_EQ(p.next(10), -1);  // no chapter yet
  p.readerOn(4);
  EXPECT_EQ(p.next(10), 5);
  p.settled(5);
  EXPECT_EQ(p.next(10), 3);
  p.settled(3);
  EXPECT_EQ(p.next(10), -1);  // once per chapter
}

TEST(BuildAheadPlan, StopsAtTheEdgesOfTheBook) {
  Plan p;
  p.readerOn(0);
  EXPECT_EQ(p.next(3), 1);
  p.settled(1);
  EXPECT_EQ(p.next(3), -1);  // no chapter before the first

  p.readerOn(2);
  EXPECT_EQ(p.next(3), 1);  // no chapter after the last
}

TEST(BuildAheadPlan, AnotherChapterWantsItsNeighboursAgain) {
  Plan p;
  p.readerOn(4);
  p.settled(5);
  p.settled(3);
  p.readerOn(4);  // the same chapter: still settled
  EXPECT_EQ(p.next(10), -1);
  p.readerOn(5);
  EXPECT_EQ(p.next(10), 6);
}

TEST(BuildAheadPlan, AFailedChapterIsNotTriedAgainInTheBook) {
  Plan p;
  p.readerOn(4);
  p.failed(5);
  EXPECT_EQ(p.next(10), 3);
  p.readerOn(6);  // 5 is now the previous chapter
  EXPECT_EQ(p.next(10), 7);
  p.settled(7);
  EXPECT_EQ(p.next(10), -1);
}

TEST(BuildAheadPlan, GivesUpAfterSoManyStarts) {
  Plan p;
  p.readerOn(4);
  for (uint8_t i = 1; i <= build_ahead::MAX_STARTS; ++i) {
    EXPECT_EQ(p.next(10), 5);
    EXPECT_EQ(p.started(5), i);
  }
  EXPECT_EQ(p.next(10), 3);  // dropped every time: the previous chapter's turn
}

TEST(BuildAheadPlan, IgnoresSpinesThatAreNotNeighbours) {
  Plan p;
  p.readerOn(4);
  EXPECT_EQ(p.started(8), 0);
  p.settled(8);
  EXPECT_EQ(p.next(10), 5);
}

TEST(BuildAheadSize, OnlyChaptersSmallEnoughToInflateInOneStep) {
  EXPECT_FALSE(build_ahead::spineFits(0));  // size unknown
  EXPECT_TRUE(build_ahead::spineFits(18 * 1024));
  EXPECT_TRUE(build_ahead::spineFits(build_ahead::MAX_SPINE_BYTES));
  EXPECT_FALSE(build_ahead::spineFits(build_ahead::MAX_SPINE_BYTES + 1));
}

TEST(BuildAheadDecide, StartsOnlyWhenEverythingIsQuiet) {
  EXPECT_EQ(build_ahead::decide(idleFrame()), Action::Start);

  auto f = idleFrame();
  f.quiet = false;
  EXPECT_EQ(build_ahead::decide(f), Action::None);
  f = idleFrame();
  f.busy = true;
  EXPECT_EQ(build_ahead::decide(f), Action::None);
  f = idleFrame();
  f.wanted = false;
  EXPECT_EQ(build_ahead::decide(f), Action::None);
  f = idleFrame();
  f.chapterReady = false;  // still building, a menu over it, or not shown yet
  EXPECT_EQ(build_ahead::decide(f), Action::None);
  f = idleFrame();
  f.heapLow = true;
  EXPECT_EQ(build_ahead::decide(f), Action::None);
  f = idleFrame();
  f.radioBusy = true;
  EXPECT_EQ(build_ahead::decide(f), Action::None);
}

TEST(BuildAheadDecide, StepsWhileQuietAndPausesForAKeyOrLowHeap) {
  auto f = idleFrame();
  f.building = true;
  EXPECT_EQ(build_ahead::decide(f), Action::Step);
  f.wanted = false;  // the plan has nothing else: the open build still runs to its end
  EXPECT_EQ(build_ahead::decide(f), Action::Step);

  f = idleFrame();
  f.building = true;
  f.busy = true;
  EXPECT_EQ(build_ahead::decide(f), Action::Pause);
  f = idleFrame();
  f.building = true;
  f.quiet = false;  // a page turned within the chapter
  EXPECT_EQ(build_ahead::decide(f), Action::Pause);
  f = idleFrame();
  f.building = true;
  f.heapLow = true;
  EXPECT_EQ(build_ahead::decide(f), Action::Pause);
}

TEST(BuildAheadDecide, DropsWhatNoLongerFitsAndGivesTheRadioItsHeap) {
  auto f = idleFrame();
  f.building = true;
  f.fits = false;  // another chapter, or another layout
  EXPECT_EQ(build_ahead::decide(f), Action::Drop);
  f = idleFrame();
  f.building = true;
  f.chapterReady = false;
  EXPECT_EQ(build_ahead::decide(f), Action::Drop);
  f = idleFrame();
  f.building = true;
  f.radioBusy = true;
  f.busy = true;  // ahead of a pause
  EXPECT_EQ(build_ahead::decide(f), Action::Drop);
}
