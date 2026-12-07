// Queued forward turns in a chapter still being built, for turns of several
// pages (a two-page spread): only the turns onto built pages go now, plus one
// onto the first turn's worth past them; the rest wait for that render.
#include <gtest/gtest.h>

#include "QueuedTurnSteps.h"

TEST(QueuedTurnSteps, ASpreadTurnCountsTwoPages) {
  // Left page 0 of 6 built pages: spreads at 2 and 4 are built, one more may step past.
  auto turns = splitQueuedForwardTurnsBy(2, 4, true, 0, 6);
  EXPECT_EQ(turns.now, 3);
  EXPECT_EQ(turns.held, 1);
  // Left page 4 of 6: no built spread ahead, one turn steps past.
  turns = splitQueuedForwardTurnsBy(2, 4, true, 4, 6);
  EXPECT_EQ(turns.now, 1);
  EXPECT_EQ(turns.held, 3);
  // Left page 2 of 5 built pages: the spread at 4 is built, one more may step past.
  turns = splitQueuedForwardTurnsBy(2, 3, true, 2, 5);
  EXPECT_EQ(turns.now, 2);
  EXPECT_EQ(turns.held, 1);
}

TEST(QueuedTurnSteps, OnePageATurnIsTheUpstreamSplit) {
  const auto by = splitQueuedForwardTurnsBy(1, 4, true, 3, 6);
  const auto plain = splitQueuedForwardTurns(4, true, 3, 6);
  EXPECT_EQ(by.now, plain.now);
  EXPECT_EQ(by.held, plain.held);
}

TEST(QueuedTurnSteps, AFinishedChapterAppliesEveryTurn) {
  const auto turns = splitQueuedForwardTurnsBy(2, 4, false, 0, 6);
  EXPECT_EQ(turns.now, 4);
  EXPECT_EQ(turns.held, 0);
}
