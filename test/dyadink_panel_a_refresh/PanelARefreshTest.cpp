// Home skips panel A's refresh when only panel B changed (dip-7cg.76.13).
#include <gtest/gtest.h>

#include "dyadink/PanelARefresh.h"

using panel_a_refresh::canSkip;
using panel_a_refresh::Inputs;

TEST(PanelARefresh, SkipsWhenTheFrameIsTheSameAndNothingRefreshedSince) {
  EXPECT_TRUE(canSkip(Inputs{false, 0xabcd, 0xabcd, 7, 7}));
}

TEST(PanelARefresh, TheFirstRenderAlwaysRefreshes) {
  EXPECT_FALSE(canSkip(Inputs{true, 0xabcd, 0xabcd, 7, 7}));
}

TEST(PanelARefresh, ADifferentFrameRefreshes) {
  EXPECT_FALSE(canSkip(Inputs{false, 0xabcd, 0xabce, 7, 7}));
}

TEST(PanelARefresh, APopupOrScreenThatRefreshedPanelAInBetweenForcesARefresh) {
  EXPECT_FALSE(canSkip(Inputs{false, 0xabcd, 0xabcd, 7, 8}));
}
