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

// dip-gya: a drawing that holds panel B's hints off keeps them off for the rest
// of its screen's visit, and only that.
TEST(PanelBHintsHold, HoldsForTheVisitThatDrewIt) {
  panel_b_visit::HintsHold hold;
  EXPECT_FALSE(hold.held);
  panel_b_visit::startVisit(hold, 4);
  panel_b_visit::hold(hold, 4);
  EXPECT_TRUE(hold.held);
  panel_b_visit::startVisit(hold, 4);  // the same screen renders again
  EXPECT_TRUE(hold.held);
  panel_b_visit::startVisit(hold, 5);  // another screen, or this one back from a screen above it
  EXPECT_FALSE(hold.held);
  panel_b_visit::startVisit(hold, 4);
  EXPECT_FALSE(hold.held);
}

// dip-gya: Look up's entry is drawn between its screen's renders. It belongs to
// that screen: the next screen clears panel B unless it draws there itself.
TEST(PanelBHintsHold, AHeldDrawingIsNotTheNextScreensDrawing) {
  State state;
  uint32_t refreshes = 3;
  settled(state, refreshes);  // the screen before
  EXPECT_TRUE(endRender(state, 4, refreshes));
  settled(state, refreshes);
  refreshes = 4;                                 // the entry, drawn after the last render
  settled(state, refreshes);                     // as showDrawnHoldingHints() records it
  EXPECT_FALSE(endRender(state, 4, refreshes));  // the same screen renders again
  settled(state, refreshes);
  EXPECT_TRUE(endRender(state, 5, refreshes));  // the reader, back: its own drawing or a clear panel
}

// dip-gya: Look up's frame shown on panel B belongs to its screen's visit, and
// only until something else draws on panel B.
TEST(PanelBFrame, HoldsTheScreensFrameUntilPanelBIsDrawnAgain) {
  panel_b_visit::FrameOnPanelB frame;
  EXPECT_FALSE(panel_b_visit::holdsFrame(frame, 4));
  panel_b_visit::frameShown(frame, 4);
  EXPECT_TRUE(panel_b_visit::holdsFrame(frame, 4));
  EXPECT_FALSE(panel_b_visit::holdsFrame(frame, 5));  // another screen's visit
  panel_b_visit::panelBDrawn(frame);
  EXPECT_FALSE(panel_b_visit::holdsFrame(frame, 4));
}

// dip-gya: the entry drawn in panel A's buffer is taken back once, before the
// next render draws in that buffer.
TEST(PanelAEntry, ItsBufferIsTakenBackOnceBeforeTheNextRender) {
  panel_b_visit::PanelAEntry entry;
  EXPECT_FALSE(panel_b_visit::takeFrameBack(entry));
  panel_b_visit::entryDrawn(entry);
  EXPECT_TRUE(panel_b_visit::takeFrameBack(entry));
  EXPECT_FALSE(panel_b_visit::takeFrameBack(entry));
}
