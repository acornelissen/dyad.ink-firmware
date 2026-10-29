// Diptynch spread presenter (FW-02): page N on panel A, N+1 on panel B. Spreads
// restart at each chapter, so a chapter always opens on panel A.
#include <gtest/gtest.h>

#include "diptynch/SpreadLayout.h"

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
