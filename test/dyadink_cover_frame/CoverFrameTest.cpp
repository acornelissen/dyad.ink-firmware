// dyad.ink cover display frame (FW-06): a cover scaled to the Sharp's 336x536,
// fit (letterboxed in white) or fill (centre-cropped), dithered to 1-bit by
// error diffusion, packed as the Sharp takes its lines: 42 bytes, leftmost pixel
// in the MSB, 1 = white.
#include <gtest/gtest.h>

#include <functional>
#include <vector>

#include "dyadink/CoverFrame.h"
#include "dyadink/CoverRefresh.h"

namespace {
using Frame = std::vector<std::vector<uint8_t>>;

// Renders a srcW x srcH source whose luminance is shade(x, y).
Frame render(int srcW, int srcH, cover_frame::Fit fit, const std::function<uint8_t(int, int)>& shade,
             bool* ok = nullptr) {
  Frame frame;
  const bool done = cover_frame::render(
      srcW, srcH, fit,
      [&](int y, uint8_t* gray) {
        for (int x = 0; x < srcW; ++x) gray[x] = shade(x, y);
        return true;
      },
      [&](int y, const uint8_t* row) {
        EXPECT_EQ(y, static_cast<int>(frame.size()));
        frame.emplace_back(row, row + cover_frame::ROW_BYTES);
        return true;
      });
  if (ok) *ok = done;
  return frame;
}

bool white(const Frame& f, int x, int y) { return (f[y][x / 8] >> (7 - x % 8)) & 1; }

int blackCount(const Frame& f) {
  int n = 0;
  for (int y = 0; y < cover_frame::HEIGHT; ++y)
    for (int x = 0; x < cover_frame::WIDTH; ++x) n += !white(f, x, y);
  return n;
}
}  // namespace

TEST(CoverFrame, EmitsExactlyTheSharpFrame) {
  const auto f = render(480, 800, cover_frame::Fit::Fill, [](int, int) { return 255; });
  ASSERT_EQ(f.size(), 536u);
  EXPECT_EQ(cover_frame::ROW_BYTES, 42);
  EXPECT_EQ(blackCount(f), 0);
}

TEST(CoverFrame, BlackStaysBlack) {
  const auto f = render(480, 800, cover_frame::Fit::Fill, [](int, int) { return 0; });
  EXPECT_EQ(blackCount(f), 336 * 536);
}

TEST(CoverFrame, FitLetterboxesAWideCoverInWhite) {
  // 600x400 scales by 336/600 to 336x224, centred: rows 156 to 379.
  const auto f = render(600, 400, cover_frame::Fit::Fit, [](int, int) { return 0; });
  EXPECT_TRUE(white(f, 168, 0));
  EXPECT_TRUE(white(f, 168, 150));
  EXPECT_FALSE(white(f, 168, 160));
  EXPECT_FALSE(white(f, 168, 375));
  EXPECT_TRUE(white(f, 168, 385));
  EXPECT_TRUE(white(f, 168, 535));
}

TEST(CoverFrame, FillCropsAWideCoverToTheCentre) {
  // Left half black, right half white. Fill scales by 536/400 = 1.34 to 804
  // wide and crops 234 px each side, so the edge at source x 300 lands at 168.
  const auto f = render(600, 400, cover_frame::Fit::Fill, [](int x, int) { return x < 300 ? 0 : 255; });
  EXPECT_FALSE(white(f, 0, 268));
  EXPECT_FALSE(white(f, 160, 268));
  EXPECT_TRUE(white(f, 176, 268));
  EXPECT_TRUE(white(f, 335, 268));
  EXPECT_FALSE(white(f, 160, 0));  // no letterbox in fill
}

TEST(CoverFrame, ErrorDiffusionKeepsMidGrayAtHalfCoverage) {
  const auto f = render(480, 800, cover_frame::Fit::Fill, [](int, int) { return 128; });
  const double share = static_cast<double>(blackCount(f)) / (336 * 536);
  EXPECT_NEAR(share, 0.5, 0.03);
}

TEST(CoverFrame, LeftmostPixelIsTheMostSignificantBit) {
  const auto f = render(336, 536, cover_frame::Fit::Fill, [](int x, int) { return x == 0 ? 0 : 255; });
  EXPECT_EQ(f[100][0], 0x7F);
  EXPECT_EQ(f[100][41], 0xFF);
}

TEST(CoverFrame, AFailedSourceReadStopsTheRender) {
  int rows = 0;
  const bool ok = cover_frame::render(
      480, 800, cover_frame::Fit::Fill, [](int y, uint8_t*) { return y < 100; },
      [&](int, const uint8_t*) {
        ++rows;
        return true;
      });
  EXPECT_FALSE(ok);
  EXPECT_LT(rows, 536);
}

TEST(CoverRefresh, RepeatedSleepsKeepTheOriginalDeadline) {
  using namespace cover_refresh;
  Schedule schedule{};
  schedule.written(MINUTE);
  EXPECT_LE(schedule.wait(46 * MINUTE), 15 * MINUTE);
  EXPECT_LE(schedule.wait(60 * MINUTE), MINUTE);
  EXPECT_GT(schedule.wait(61 * MINUTE), 0u);
}

TEST(CoverRefresh, RetryOnceThenBackOffUntilAWriteSucceeds) {
  using namespace cover_refresh;
  Schedule schedule{};
  schedule.failed(MINUTE);
  EXPECT_EQ(schedule.wait(MINUTE), 5 * MINUTE);
  schedule.failed(6 * MINUTE);
  EXPECT_EQ(schedule.wait(6 * MINUTE), INTERVAL);
  schedule.written(10 * MINUTE);
  EXPECT_FALSE(schedule.due(69 * MINUTE));
  EXPECT_TRUE(schedule.due(70 * MINUTE));
  schedule.failed(70 * MINUTE);
  EXPECT_EQ(schedule.wait(70 * MINUTE), 5 * MINUTE);
}

TEST(CoverRefresh, PoweredOffDisplayLeavesTheHourlyBatteryWakeAlone) {
  const cover_refresh::Schedule off{};
  EXPECT_EQ(off.wait(12345), 0u);
}

TEST(CoverRefresh, ChargerWakesDoNotPostponeARetry) {
  using namespace cover_refresh;
  Schedule schedule{};
  schedule.failed(MINUTE);
  schedule.failed(2 * MINUTE);
  EXPECT_EQ(schedule.wait(2 * MINUTE), 4 * MINUTE);
  schedule.failed(6 * MINUTE);
  schedule.failed(21 * MINUTE);
  EXPECT_EQ(schedule.wait(21 * MINUTE), 45 * MINUTE);
}
