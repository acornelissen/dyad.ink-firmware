// When a new screen's first render should clear panel B.
#include <gtest/gtest.h>

#include "dyadink/PanelBVisit.h"

namespace {

using panel_b_visit::endRender;
using panel_b_visit::settled;
using panel_b_visit::State;

// A screen that drew on panel B, then the render loop's hint refresh after it.
State afterHomeWithHintRefresh(uint32_t& refreshes) {
  State state;
  state.claimed = true;
  refreshes = 1;
  EXPECT_FALSE(endRender(state, 1, refreshes));
  settled(state, refreshes);
  refreshes = 2;  // syncHints
  settled(state, refreshes);
  return state;
}

// The bug: Home's hint refresh made the next screen look as if it had drawn.
TEST(PanelBVisit, TheLoopsHintRefreshIsNotTheNextScreensDrawing) {
  uint32_t refreshes = 0;
  State state = afterHomeWithHintRefresh(refreshes);
  EXPECT_TRUE(endRender(state, 2, refreshes));
}

TEST(PanelBVisit, AScreenThatDrewKeepsPanelB) {
  uint32_t refreshes = 0;
  State state = afterHomeWithHintRefresh(refreshes);
  EXPECT_FALSE(endRender(state, 2, refreshes + 1));
}

TEST(PanelBVisit, AScreenThatClaimedKeepsPanelB) {
  uint32_t refreshes = 0;
  State state = afterHomeWithHintRefresh(refreshes);
  state.claimed = true;
  EXPECT_FALSE(endRender(state, 2, refreshes));
}

TEST(PanelBVisit, AContextDrawnBetweenScreensIsKept) {
  uint32_t refreshes = 0;
  State state = afterHomeWithHintRefresh(refreshes);
  refreshes++;  // the reader's context, drawn from its loop before its menu opens
  EXPECT_FALSE(endRender(state, 2, refreshes));
}

TEST(PanelBVisit, ARepaintOfTheSameScreenLeavesPanelB) {
  uint32_t refreshes = 0;
  State state = afterHomeWithHintRefresh(refreshes);
  EXPECT_FALSE(endRender(state, 1, refreshes));
}

TEST(PanelBVisit, ClaimLastsOneRender) {
  uint32_t refreshes = 0;
  State state = afterHomeWithHintRefresh(refreshes);
  state.claimed = true;
  EXPECT_FALSE(endRender(state, 1, refreshes));
  EXPECT_TRUE(endRender(state, 2, refreshes));
}

}  // namespace
