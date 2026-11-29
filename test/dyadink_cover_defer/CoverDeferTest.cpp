// dip-7cg.76.23: a book's first cover build waits for an idle reader.
#include <gtest/gtest.h>

#include "dyadink/CoverDefer.h"

using cover_defer::Frame;
using cover_defer::Gate;

namespace {
constexpr Frame BEFORE_PAGE{false, false, false};
constexpr Frame JUST_SHOWN{true, false, false};
constexpr Frame WORKING{true, true, true};
constexpr Frame IDLE{true, false, true};
}  // namespace

TEST(CoverDefer, BuiltFrameShowsWithTheFirstPage) {
  Gate gate;
  EXPECT_FALSE(gate.due(BEFORE_PAGE, [] { return true; }));
  EXPECT_TRUE(gate.due(JUST_SHOWN, [] { return true; }));
  EXPECT_TRUE(gate.done());
}

TEST(CoverDefer, BuiltFrameDoesNotWaitForTheReader) {
  Gate gate;
  EXPECT_TRUE(gate.due(WORKING, [] { return true; }));
}

TEST(CoverDefer, FirstBuildWaitsUntilTheReaderIsIdle) {
  Gate gate;
  EXPECT_FALSE(gate.due(JUST_SHOWN, [] { return false; }));
  EXPECT_FALSE(gate.due(WORKING, [] { return false; }));
  EXPECT_FALSE(gate.due({true, false, false}, [] { return false; }));  // quiet not long enough yet
  EXPECT_FALSE(gate.due({true, true, true}, [] { return false; }));    // quiet, but a build ahead runs
  EXPECT_FALSE(gate.done());
  EXPECT_TRUE(gate.due(IDLE, [] { return false; }));
}

TEST(CoverDefer, ShowsOncePerOpen) {
  Gate gate;
  EXPECT_TRUE(gate.due(IDLE, [] { return false; }));
  EXPECT_FALSE(gate.due(IDLE, [] { return false; }));
  EXPECT_FALSE(gate.due(JUST_SHOWN, [] { return true; }));
}

TEST(CoverDefer, AsksWhetherTheFrameIsBuiltOnceTheFirstPageIsUp) {
  Gate gate;
  int asked = 0;
  const auto notBuilt = [&asked] {
    asked++;
    return false;
  };
  gate.due(BEFORE_PAGE, notBuilt);
  EXPECT_EQ(asked, 0);
  gate.due(JUST_SHOWN, notBuilt);
  gate.due(WORKING, notBuilt);
  gate.due(IDLE, notBuilt);
  EXPECT_EQ(asked, 1);
}

TEST(CoverDefer, AFrameBuiltWhileWaitingStillWaits) {
  // The answer is kept: a book that needed a build is treated as one for the whole open.
  Gate gate;
  bool built = false;
  EXPECT_FALSE(gate.due(JUST_SHOWN, [&built] { return built; }));
  built = true;
  EXPECT_FALSE(gate.due(WORKING, [&built] { return built; }));
  EXPECT_TRUE(gate.due(IDLE, [&built] { return built; }));
}

TEST(CoverDefer, ACoverThatGaveWayIsDueAgainOnceTheReaderRests) {
  // dip-7cg.76.17: the build stopped for a key; it starts again at the next quiet spell.
  Gate gate;
  EXPECT_TRUE(gate.due(IDLE, [] { return false; }));
  gate.gaveWay();
  EXPECT_FALSE(gate.done());
  EXPECT_FALSE(gate.due(JUST_SHOWN, [] { return false; }));  // the key reset the quiet
  EXPECT_FALSE(gate.due(WORKING, [] { return false; }));
  EXPECT_TRUE(gate.due(IDLE, [] { return false; }));
  EXPECT_TRUE(gate.done());
}

TEST(CoverDefer, ABuiltFrameThatGaveWayWaitsForTheReaderToRest) {
  // Its display write gave way: tried again once the reader rests, not on the next frame.
  Gate gate;
  EXPECT_TRUE(gate.due(JUST_SHOWN, [] { return true; }));
  gate.gaveWay();
  EXPECT_FALSE(gate.due(JUST_SHOWN, [] { return true; }));
  EXPECT_TRUE(gate.due(IDLE, [] { return true; }));
}

TEST(CoverDefer, GivesWayEveryTimeAKeyComes) {
  Gate gate;
  for (int tries = 0; tries < 3; tries++) {
    EXPECT_FALSE(gate.due(JUST_SHOWN, [] { return false; }));
    EXPECT_TRUE(gate.due(IDLE, [] { return false; }));
    gate.gaveWay();
  }
  EXPECT_FALSE(gate.done());
  EXPECT_TRUE(gate.due(IDLE, [] { return false; }));
}

TEST(CoverDefer, ANewBookOpenWaitsTheShortestRest) { EXPECT_EQ(Gate{}.quietMs(), cover_defer::QUIET_MS); }

TEST(CoverDefer, EachGiveWayDoublesTheRestUpToAMinute) {
  // A reader who turns every few seconds would stop each try; it waits for a longer rest instead.
  Gate gate;
  for (const uint32_t wait : {3000u, 6000u, 12000u, 24000u, 48000u, 60000u, 60000u}) {
    EXPECT_EQ(gate.quietMs(), wait);
    EXPECT_TRUE(gate.due(IDLE, [] { return false; }));
    gate.gaveWay();
  }
}

TEST(CoverDefer, OnlyAGiveWayLengthensTheRest) {
  Gate gate;
  EXPECT_FALSE(gate.due(JUST_SHOWN, [] { return false; }));
  EXPECT_FALSE(gate.due(WORKING, [] { return false; }));
  EXPECT_EQ(gate.quietMs(), cover_defer::QUIET_MS);
  EXPECT_TRUE(gate.due(IDLE, [] { return false; }));
  EXPECT_EQ(gate.quietMs(), cover_defer::QUIET_MS);  // shown: nothing waits any longer
  EXPECT_TRUE(gate.done());
}
