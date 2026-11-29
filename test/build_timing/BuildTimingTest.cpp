// Build timing: the debug counters a section build reports per page and per build.
#include <gtest/gtest.h>

#include <chrono>
#include <thread>

#include "BuildTiming.h"

using namespace build_timing;

namespace {
void sleepMs(const int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
}  // namespace

TEST(BuildTiming, CountsNothingOutsideABuildCall) {
  beginBuild();
  {
    const PhaseScope measure(MEASURE);
    const FaultScope glyph(GLYPH);
    const CostScope css(CSS_LOAD);
    noteKernClear();
    sleepMs(2);
  }
  const PageTimes page = takePage();
  EXPECT_EQ(page.totalUs(), 0u);
  EXPECT_EQ(page.glyphMisses, 0u);
  EXPECT_EQ(page.kernClears, 0u);
  EXPECT_EQ(takeBuild().costUs[CSS_LOAD], 0u);
  EXPECT_EQ(takeBuild().activeUs, 0u);
}

TEST(BuildTiming, CountsFaultsAgainstThePageAndResetsOnTake) {
  beginBuild();
  const Active active;
  {
    const FaultScope glyph(GLYPH);
    sleepMs(2);
  }
  {
    const FaultScope glyph(GLYPH);
  }
  {
    const FaultScope kern(KERN);
  }
  noteKernClear();

  const PageTimes first = takePage();
  EXPECT_EQ(first.glyphMisses, 2u);
  EXPECT_GE(first.glyphUs, 2000u);
  EXPECT_EQ(first.kernMisses, 1u);
  EXPECT_EQ(first.kernClears, 1u);

  {
    const FaultScope kern(KERN);
  }
  const PageTimes second = takePage();
  EXPECT_EQ(second.glyphMisses, 0u);
  EXPECT_EQ(second.glyphUs, 0u);
  EXPECT_EQ(second.kernMisses, 1u);
  EXPECT_EQ(second.kernClears, 0u);

  const BuildTimes build = takeBuild();
  EXPECT_EQ(build.pageCount, 2u);
  EXPECT_EQ(build.pages.glyphMisses, 2u);
  EXPECT_EQ(build.pages.kernMisses, 2u);
  EXPECT_EQ(build.pages.kernClears, 1u);
}

TEST(BuildTiming, ANestedPhasePausesTheOuterOne) {
  beginBuild();
  const Active active;
  {
    const PhaseScope extract(EXTRACT);
    sleepMs(1);
    {
      const PhaseScope serialize(SERIALIZE);
      sleepMs(30);
    }
  }
  const PageTimes page = takePage();
  EXPECT_GE(page.phaseUs[SERIALIZE], 30000u);
  EXPECT_GE(page.phaseUs[EXTRACT], 1000u);
  EXPECT_LT(page.phaseUs[EXTRACT], 25000u);  // the serialize time is not counted twice
  EXPECT_EQ(page.totalUs(),
            page.phaseUs[OTHER] + page.phaseUs[MEASURE] + page.phaseUs[EXTRACT] + page.phaseUs[SERIALIZE]);
}

TEST(BuildTiming, EndStopsAPhaseBeforeItsScopeCloses) {
  beginBuild();
  const Active active;
  PhaseScope measure(MEASURE);
  sleepMs(1);
  measure.end();
  sleepMs(5);
  const PageTimes page = takePage();
  EXPECT_GE(page.phaseUs[MEASURE], 1000u);
  EXPECT_GE(page.phaseUs[OTHER], 5000u);
}

TEST(BuildTiming, IdleTimeBetweenBuildCallsIsNotCounted) {
  beginBuild();
  {
    const Active step;
    sleepMs(2);
  }
  sleepMs(30);  // the reader draws a page between two build steps
  {
    const Active step;
    const FaultScope glyph(GLYPH);
    sleepMs(2);
  }
  const PageTimes page = takePage();
  EXPECT_GE(page.totalUs(), 4000u);
  EXPECT_LT(page.totalUs(), 25000u);
  const BuildTimes build = takeBuild();
  EXPECT_GE(build.activeUs, 4000u);
  EXPECT_LT(build.activeUs, 25000u);
  EXPECT_GE(build.wallMs, 34u);
}

TEST(BuildTiming, BeginPagesKeepsSetupOutOfTheFirstPage) {
  beginBuild();
  const Active active;
  {
    const CostScope inflate(INFLATE);
    sleepMs(30);
  }
  beginPages();
  sleepMs(1);
  const PageTimes first = takePage();
  EXPECT_LT(first.totalUs(), 25000u);
  const BuildTimes build = takeBuild();
  EXPECT_GE(build.costUs[INFLATE], 30000u);
  EXPECT_GE(build.activeUs, 31000u);  // a live call counts up to now
}

TEST(BuildTiming, BeginBuildStartsFromZero) {
  {
    beginBuild();
    const Active active;
    {
      const FaultScope glyph(GLYPH);
    }
    takePage();
    noteKernClear();
  }
  beginBuild();
  const BuildTimes build = takeBuild();
  EXPECT_EQ(build.pageCount, 0u);
  EXPECT_EQ(build.pages.glyphMisses, 0u);
  EXPECT_EQ(build.activeUs, 0u);
  EXPECT_EQ(takePage().kernClears, 0u);
}
