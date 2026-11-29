// Build timing as release builds compile it: no state, and every figure zero.
#include <gtest/gtest.h>

#include <type_traits>

#include "BuildTiming.h"

static_assert(BUILD_TIMING_ENABLED == 0, "host builds have no debug serial log");
static_assert(std::is_empty_v<build_timing::Active>);
static_assert(std::is_empty_v<build_timing::PhaseScope>);
static_assert(std::is_empty_v<build_timing::CostScope>);
static_assert(std::is_empty_v<build_timing::FaultScope>);

using namespace build_timing;

TEST(BuildTimingDisabled, ReportsZeros) {
  beginBuild();
  const Active active;
  {
    PhaseScope measure(MEASURE);
    const FaultScope glyph(GLYPH);
    const CostScope css(CSS_LOAD);
    noteKernClear();
    measure.end();
  }
  beginPages();
  const PageTimes page = takePage();
  EXPECT_EQ(page.totalUs(), 0u);
  EXPECT_EQ(page.glyphMisses, 0u);
  EXPECT_EQ(page.kernClears, 0u);
  const BuildTimes build = takeBuild();
  EXPECT_EQ(build.pageCount, 0u);
  EXPECT_EQ(build.activeUs, 0u);
}
