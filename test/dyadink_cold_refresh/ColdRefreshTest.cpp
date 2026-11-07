// dip-7cg.70: the fast page turn skips the panels' temperature load, so below
// a threshold the panels take the stock sequence, which loads it. Two degrees
// of hysteresis keep a reading near the threshold from flipping it each minute.
#include <gtest/gtest.h>

#include "dyadink/ColdRefreshPolicy.h"

using cold_refresh::COLD_BELOW_C;
using cold_refresh::nextCold;
using cold_refresh::WARM_FROM_C;

TEST(ColdRefresh, WarmStaysFastUntilBelowTheThreshold) {
  EXPECT_FALSE(nextCold(false, 22));
  EXPECT_FALSE(nextCold(false, COLD_BELOW_C));
  EXPECT_TRUE(nextCold(false, COLD_BELOW_C - 1));
}

TEST(ColdRefresh, ColdStaysSlowUntilWarmAgain) {
  EXPECT_TRUE(nextCold(true, COLD_BELOW_C));
  EXPECT_TRUE(nextCold(true, WARM_FROM_C - 1));
  EXPECT_FALSE(nextCold(true, WARM_FROM_C));
}

TEST(ColdRefresh, BelowFreezingIsCold) {
  EXPECT_TRUE(nextCold(false, -5));
  EXPECT_TRUE(nextCold(true, -5));
}

TEST(ColdRefresh, TheBandIsTwoDegrees) { EXPECT_EQ(WARM_FROM_C - COLD_BELOW_C, 2); }
