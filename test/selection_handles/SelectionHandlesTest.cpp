// Two-handle selection: one pair of keys moves the first word, another the
// last; the start never passes the end; a held key moves by line; steps taken
// during a refresh are applied together in the next frame.
#include <gtest/gtest.h>

#include <random>
#include <vector>

#include "clippings/SelectionHandles.h"

using selectionHandles::Handle;
using selectionHandles::KeyRepeat;
using selectionHandles::Kind;
using selectionHandles::moveHandle;
using selectionHandles::Range;
using selectionHandles::StepQueue;

namespace {
// 4 lines of 5 words: 0-4, 5-9, 10-14, 15-19.
constexpr int COUNT = 20;
constexpr int PER_LINE = 5;
int lineTarget(const int index, const int direction) {
  const int target = index + direction * PER_LINE;
  return target < 0 || target >= COUNT ? -1 : target;
}
Range step(const Range r, const Handle h, const Kind k, const int delta) {
  return selectionHandles::step(r, h, k, delta, COUNT, lineTarget);
}
}  // namespace

TEST(SelectionHandles, EndMovesForwardAndBackByWord) {
  Range r{3, 3};
  r = step(r, Handle::End, Kind::Word, 1);
  EXPECT_EQ(r, (Range{3, 4}));
  r = step(r, Handle::End, Kind::Word, 2);
  EXPECT_EQ(r, (Range{3, 6}));
  r = step(r, Handle::End, Kind::Word, -1);
  EXPECT_EQ(r, (Range{3, 5}));
}

TEST(SelectionHandles, StartMovesWithoutTouchingTheEnd) {
  Range r{3, 8};
  r = step(r, Handle::Start, Kind::Word, 2);
  EXPECT_EQ(r, (Range{5, 8}));
  r = step(r, Handle::Start, Kind::Word, -4);
  EXPECT_EQ(r, (Range{1, 8}));
}

TEST(SelectionHandles, StartMeetingTheEndPushesItAlong) {
  Range r{4, 5};
  r = step(r, Handle::Start, Kind::Word, 1);
  EXPECT_EQ(r, (Range{5, 5}));  // they meet at one word
  r = step(r, Handle::Start, Kind::Word, 1);
  EXPECT_EQ(r, (Range{6, 6}));  // and the start never passes the end
}

TEST(SelectionHandles, EndMeetingTheStartPushesItBack) {
  Range r{4, 5};
  r = step(r, Handle::End, Kind::Word, -3);
  EXPECT_EQ(r, (Range{2, 2}));
}

TEST(SelectionHandles, HandlesStopAtTheFirstAndLastWord) {
  EXPECT_EQ(step(Range{0, 2}, Handle::Start, Kind::Word, -1), (Range{0, 2}));
  EXPECT_EQ(step(Range{0, 19}, Handle::End, Kind::Word, 1), (Range{0, 19}));
  EXPECT_EQ(step(Range{0, 0}, Handle::End, Kind::Word, -1), (Range{0, 0}));
  EXPECT_EQ(moveHandle(Range{0, 0}, Handle::End, 99, COUNT), (Range{0, 19}));
}

TEST(SelectionHandles, StartNeverPassesTheEndWhateverTheSteps) {
  std::mt19937 random(7);
  Range r{0, 0};
  for (int i = 0; i < 2000; ++i) {
    const Handle h = random() % 2 ? Handle::Start : Handle::End;
    const Kind k = random() % 3 ? Kind::Word : Kind::Line;
    const int delta = static_cast<int>(random() % 5) - 2;
    r = step(r, h, k, delta);
    ASSERT_LE(r.start, r.end);
    ASSERT_GE(r.start, 0);
    ASSERT_LT(r.end, COUNT);
  }
}

TEST(SelectionHandles, LineStepGoesToTheWordBelowOrAbove) {
  EXPECT_EQ(step(Range{2, 2}, Handle::End, Kind::Line, 1), (Range{2, 7}));
  EXPECT_EQ(step(Range{2, 7}, Handle::End, Kind::Line, 2), (Range{2, 17}));
  EXPECT_EQ(step(Range{12, 17}, Handle::Start, Kind::Line, -1), (Range{7, 17}));
}

TEST(SelectionHandles, LineStepPastTheLastLineGoesToTheLastWord) {
  EXPECT_EQ(step(Range{2, 17}, Handle::End, Kind::Line, 1), (Range{2, 19}));
  EXPECT_EQ(step(Range{3, 9}, Handle::Start, Kind::Line, -1), (Range{0, 9}));
}

TEST(SelectionHandles, LineStepOfTheStartPastTheEndPushesIt) {
  EXPECT_EQ(step(Range{2, 4}, Handle::Start, Kind::Line, 1), (Range{7, 7}));
}

TEST(KeyRepeat, PressMovesOneWord) {
  KeyRepeat key;
  const auto due = key.update(true, true, 1000);
  EXPECT_EQ(due.kind, Kind::Word);
  EXPECT_EQ(due.count, 1);
  EXPECT_EQ(key.update(false, true, 1010).count, 0);
}

TEST(KeyRepeat, ShortTapMovesOneWordOnly) {
  KeyRepeat key;
  EXPECT_EQ(key.update(true, true, 0).count, 1);
  EXPECT_EQ(key.update(false, true, 200).count, 0);
  EXPECT_EQ(key.update(false, false, 300).count, 0);
  EXPECT_EQ(key.update(false, false, 2000).count, 0);
}

TEST(KeyRepeat, HoldMovesByLineAfterTheDelay) {
  KeyRepeat key;
  key.update(true, true, 0);
  EXPECT_EQ(key.update(false, true, KeyRepeat::HOLD_MS - 1).count, 0);
  auto due = key.update(false, true, KeyRepeat::HOLD_MS);
  EXPECT_EQ(due.kind, Kind::Line);
  EXPECT_EQ(due.count, 1);
  EXPECT_EQ(key.update(false, true, KeyRepeat::HOLD_MS + KeyRepeat::LINE_MS - 1).count, 0);
  due = key.update(false, true, KeyRepeat::HOLD_MS + KeyRepeat::LINE_MS);
  EXPECT_EQ(due.kind, Kind::Line);
  EXPECT_EQ(due.count, 1);
}

TEST(KeyRepeat, ReleaseStopsTheRepeat) {
  KeyRepeat key;
  key.update(true, true, 0);
  EXPECT_EQ(key.update(false, true, KeyRepeat::HOLD_MS).count, 1);
  EXPECT_EQ(key.update(false, false, KeyRepeat::HOLD_MS + 10).count, 0);
  EXPECT_EQ(key.update(false, false, KeyRepeat::HOLD_MS + 5 * KeyRepeat::LINE_MS).count, 0);
}

TEST(KeyRepeat, KeyAlreadyDownWhenTheScreenOpenedDoesNothing) {
  KeyRepeat key;
  EXPECT_EQ(key.update(false, true, 0).count, 0);
  EXPECT_EQ(key.update(false, true, 5000).count, 0);
}

TEST(KeyRepeat, PressAgainRestartsTheHoldDelay) {
  KeyRepeat key;
  key.update(true, true, 0);
  key.update(false, false, 100);
  EXPECT_EQ(key.update(true, true, 400).kind, Kind::Word);
  EXPECT_EQ(key.update(false, true, 400 + KeyRepeat::HOLD_MS - 1).count, 0);
  EXPECT_EQ(key.update(false, true, 400 + KeyRepeat::HOLD_MS).count, 1);
}

TEST(KeyRepeat, StalledLoopCatchesUpABoundedNumberOfLines) {
  KeyRepeat key;
  key.update(true, true, 0);
  const auto due = key.update(false, true, 10000);
  EXPECT_EQ(due.count, KeyRepeat::MAX_LINES_AT_ONCE);
  EXPECT_EQ(key.update(false, true, 10000 + KeyRepeat::LINE_MS - 1).count, 0);
  EXPECT_EQ(key.update(false, true, 10000 + KeyRepeat::LINE_MS).count, 1);
}

TEST(StepQueue, StepsInOneDirectionCoalesceIntoOneEntry) {
  StepQueue queue;
  for (int i = 0; i < 40; ++i) ASSERT_TRUE(queue.add(Handle::End, Kind::Word, 1));
  EXPECT_EQ(queue.pending(), 1u);
  Handle moved = Handle::Start;
  const Range r = queue.apply(Range{0, 0}, 100, [](int, int) { return -1; }, moved);
  EXPECT_EQ(r, (Range{0, 40}));
  EXPECT_EQ(moved, Handle::End);
  EXPECT_TRUE(queue.empty());
}

TEST(StepQueue, DirectionHandleOrKindChangeStartsANewEntry) {
  StepQueue queue;
  queue.add(Handle::End, Kind::Word, 1);
  queue.add(Handle::End, Kind::Word, -1);
  queue.add(Handle::Start, Kind::Word, -1);
  queue.add(Handle::Start, Kind::Line, -1);
  EXPECT_EQ(queue.pending(), 4u);
}

TEST(StepQueue, OppositeStepsAreNotCancelledOut) {
  // Start +1 pushes the end; Start -1 then leaves it there. Netting them to
  // nothing would lose that.
  StepQueue queue;
  queue.add(Handle::Start, Kind::Word, 1);
  queue.add(Handle::Start, Kind::Word, -1);
  Handle moved = Handle::End;
  EXPECT_EQ(queue.apply(Range{5, 5}, COUNT, lineTarget, moved), (Range{5, 6}));
  EXPECT_EQ(moved, Handle::Start);
}

TEST(StepQueue, ApplyingTheQueueMatchesApplyingEachStepInTurn) {
  std::mt19937 random(11);
  for (int round = 0; round < 500; ++round) {
    StepQueue queue;
    Range expected{static_cast<int>(random() % COUNT), 0};
    expected.end = expected.start + static_cast<int>(random() % (COUNT - expected.start));
    const Range begin = expected;
    Handle expectedMoved = Handle::Start;
    const int steps = 1 + static_cast<int>(random() % 30);
    for (int i = 0; i < steps; ++i) {
      const Handle h = random() % 2 ? Handle::Start : Handle::End;
      const Kind k = random() % 3 ? Kind::Word : Kind::Line;
      const int delta = random() % 2 ? 1 : -1;
      if (!queue.add(h, k, delta)) break;
      expected = step(expected, h, k, delta);
      expectedMoved = h;
    }
    Handle moved = Handle::Start;
    ASSERT_EQ(queue.apply(begin, COUNT, lineTarget, moved), expected) << "round " << round;
    ASSERT_EQ(moved, expectedMoved);
  }
}

TEST(StepQueue, FullQueueDropsTheNewStep) {
  StepQueue queue;
  for (size_t i = 0; i < StepQueue::CAPACITY; ++i) {
    ASSERT_TRUE(queue.add(i % 2 ? Handle::Start : Handle::End, Kind::Word, 1));
  }
  EXPECT_FALSE(queue.add(Handle::Start, Kind::Line, 1));
  // The same step as the last still merges into it.
  EXPECT_TRUE(queue.add(Handle::Start, Kind::Word, 1));
}

TEST(StepQueue, EmptyQueueLeavesTheRangeAndHandle) {
  StepQueue queue;
  Handle moved = Handle::End;
  EXPECT_EQ(queue.apply(Range{2, 3}, COUNT, lineTarget, moved), (Range{2, 3}));
  EXPECT_EQ(moved, Handle::End);
}
