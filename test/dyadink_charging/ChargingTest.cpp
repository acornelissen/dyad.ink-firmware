// dip-q1f.15: the cover's charging screen, its time to full and its page.
#include <gtest/gtest.h>

#include <cstdint>
#include <cstring>
#include <vector>

#include "dyadink/ChargeEstimate.h"
#include "dyadink/ChargingPage.h"

namespace {
constexpr uint64_t MINUTE = 60ULL * 1000 * 1000;

// Starts the estimate where the level has just stepped up to `percent`.
void startOnStep(charge_estimate::State& s, const uint64_t t, const int percent) {
  charge_estimate::observe(s, t, percent - 1, true);
  charge_estimate::observe(s, t, percent, true);
}

bool ink(const uint8_t* row, const int x) { return (row[x / 8] & (0x80 >> (x % 8))) == 0; }

std::vector<uint8_t> pageRow(const charging_page::View& view, const uint8_t* labels, const int r) {
  std::vector<uint8_t> out(charging_page::ROW_BYTES);
  charging_page::row(view, labels, r, out.data());
  return out;
}

bool anyInk(const charging_page::View& view, const uint8_t* labels, const int first, const int last) {
  for (int r = first; r < last; ++r) {
    const auto out = pageRow(view, labels, r);
    for (int x = 0; x < charging_page::WIDTH; ++x) {
      if (ink(out.data(), x)) return true;
    }
  }
  return false;
}
}  // namespace

TEST(ChargeEstimate, UnknownUntilAPeriodHasPassed) {
  charge_estimate::State s;
  startOnStep(s, 0, 40);
  EXPECT_EQ(charge_estimate::minutesToFull(s, 40), -1);
  charge_estimate::observe(s, 5 * MINUTE, 42, true);
  EXPECT_EQ(charge_estimate::minutesToFull(s, 42), -1);
}

TEST(ChargeEstimate, FromTheRiseOverAPeriod) {
  charge_estimate::State s;
  startOnStep(s, 0, 40);
  charge_estimate::observe(s, 15 * MINUTE, 45, true);  // 20 % an hour
  // 55 % at 20 % an hour is 165 minutes.
  EXPECT_EQ(charge_estimate::minutesToFull(s, 45), 165);
}

TEST(ChargeEstimate, RoundedUpToFiveMinutes) {
  charge_estimate::State s;
  startOnStep(s, 0, 40);
  charge_estimate::observe(s, 15 * MINUTE, 45, true);
  EXPECT_EQ(charge_estimate::minutesToFull(s, 94), 20);  // 18 minutes
}

TEST(ChargeEstimate, FollowsAChangeOfRate) {
  charge_estimate::State s;
  startOnStep(s, 0, 40);
  charge_estimate::observe(s, 15 * MINUTE, 45, true);  // 20 % an hour
  charge_estimate::observe(s, 30 * MINUTE, 47, true);  // 8 % an hour
  const int minutes = charge_estimate::minutesToFull(s, 47);
  // Between the two rates' answers (159 and 398 minutes).
  EXPECT_GT(minutes, 160);
  EXPECT_LT(minutes, 395);
}

TEST(ChargeEstimate, StartsAgainWhenChargingStops) {
  charge_estimate::State s;
  startOnStep(s, 0, 40);
  charge_estimate::observe(s, 15 * MINUTE, 45, true);
  charge_estimate::observe(s, 20 * MINUTE, 45, false);
  EXPECT_EQ(charge_estimate::minutesToFull(s, 45), -1);
  charge_estimate::observe(s, 25 * MINUTE, 45, true);
  EXPECT_EQ(charge_estimate::minutesToFull(s, 45), -1);
}

TEST(ChargeEstimate, StartsAgainWhenTheCounterGoesBack) {
  charge_estimate::State s;
  startOnStep(s, 60 * MINUTE, 40);
  charge_estimate::observe(s, 75 * MINUTE, 45, true);
  ASSERT_GT(charge_estimate::minutesToFull(s, 45), 0);  // a rate is known
  charge_estimate::observe(s, 1 * MINUTE, 45, true);    // a power-on reset the RTC counter
  EXPECT_EQ(charge_estimate::minutesToFull(s, 45), -1);
}

TEST(ChargeEstimate, AFallingLevelIsNotARate) {
  charge_estimate::State s;
  startOnStep(s, 0, 40);
  charge_estimate::observe(s, 15 * MINUTE, 45, true);
  ASSERT_GT(charge_estimate::minutesToFull(s, 45), 0);  // a rate is known
  charge_estimate::observe(s, 30 * MINUTE, 44, true);   // the gauge corrected itself
  EXPECT_EQ(charge_estimate::minutesToFull(s, 44), -1);
}

TEST(ChargeEstimate, NoRiseOrTooSlowIsUnknown) {
  charge_estimate::State s;
  startOnStep(s, 0, 40);
  charge_estimate::observe(s, 15 * MINUTE, 40, true);
  EXPECT_EQ(charge_estimate::minutesToFull(s, 40), -1);
  charge_estimate::State slow;
  startOnStep(slow, 0, 10);
  charge_estimate::observe(slow, 300 * MINUTE, 11, true);  // 0.2 % an hour: days
  EXPECT_EQ(charge_estimate::minutesToFull(slow, 11), -1);
}

TEST(ChargeEstimate, ARiseIsTimedFromTheLastStep) {
  charge_estimate::State s;
  startOnStep(s, 0, 40);
  charge_estimate::observe(s, 15 * MINUTE, 45, true);  // 20 % an hour
  charge_estimate::observe(s, 30 * MINUTE, 45, true);  // no step yet: the time stands
  EXPECT_EQ(charge_estimate::minutesToFull(s, 45), 165);
  charge_estimate::observe(s, 45 * MINUTE, 47, true);  // 2 % in 30 minutes, 4 % an hour; averaged, 12
  EXPECT_EQ(charge_estimate::minutesToFull(s, 47), 265);
}

TEST(ChargeEstimate, AWakeOnUsbStartsAgainButKeepsTheRate) {
  // 2 % an hour: the level steps at 30, 60, 90 and 120 minutes. The reader
  // is open from 35 to 85 minutes, so the sample on the way to sleep falls
  // inside the step that began at 60.
  charge_estimate::State s;
  startOnStep(s, 0, 90);
  charge_estimate::observe(s, 30 * MINUTE, 91, true);
  ASSERT_EQ(charge_estimate::minutesToFull(s, 91), 270);
  charge_estimate::restart(s);                            // woke at 35
  charge_estimate::observe(s, 85 * MINUTE, 92, true);     // closing: only an anchor
  EXPECT_EQ(charge_estimate::minutesToFull(s, 92), 240);  // the rate stands
  charge_estimate::observe(s, 100 * MINUTE, 93, true);    // the next rise marks the step
  EXPECT_EQ(charge_estimate::minutesToFull(s, 93), 210);  // not 4 % an hour timed from 85
  charge_estimate::observe(s, 130 * MINUTE, 94, true);    // timed step to step: 2 % an hour
  EXPECT_EQ(charge_estimate::minutesToFull(s, 94), 180);
}

TEST(ChargeEstimate, SlowRatesAreTimedOverTheirWholeRise) {
  charge_estimate::State s;
  startOnStep(s, 0, 90);
  charge_estimate::observe(s, 15 * MINUTE, 90, true);
  charge_estimate::observe(s, 30 * MINUTE, 91, true);  // 2 % an hour, not 4
  EXPECT_EQ(charge_estimate::minutesToFull(s, 91), 270);
  charge_estimate::observe(s, 45 * MINUTE, 91, true);
  EXPECT_EQ(charge_estimate::minutesToFull(s, 91), 270);  // no flicker between steps
  charge_estimate::observe(s, 60 * MINUTE, 92, true);
  EXPECT_EQ(charge_estimate::minutesToFull(s, 92), 240);
}

TEST(ChargeEstimate, AFirstSampleMidStepIsNotARate) {
  // At 2 % an hour the reader sleeps a minute before the level steps: timed
  // from that sample, the first rise would read 4 % an hour.
  charge_estimate::State s;
  charge_estimate::observe(s, 0, 90, true);
  charge_estimate::observe(s, 15 * MINUTE, 91, true);  // the step came at 1 minute
  EXPECT_EQ(charge_estimate::minutesToFull(s, 91), -1);
  charge_estimate::observe(s, 30 * MINUTE, 91, true);
  charge_estimate::observe(s, 45 * MINUTE, 92, true);     // the next step, 30 minutes on
  EXPECT_EQ(charge_estimate::minutesToFull(s, 92), 240);  // 2 % an hour
}

TEST(ChargeEstimate, AnHourWithoutARiseIsUnknown) {
  charge_estimate::State s;
  startOnStep(s, 0, 40);
  charge_estimate::observe(s, 15 * MINUTE, 45, true);
  charge_estimate::observe(s, 75 * MINUTE, 45, true);
  EXPECT_EQ(charge_estimate::minutesToFull(s, 45), -1);
  charge_estimate::observe(s, 90 * MINUTE, 50, true);  // 5 % in 75 minutes, 4 % an hour; averaged, 12
  EXPECT_EQ(charge_estimate::minutesToFull(s, 50), 250);
}

TEST(ChargeEstimate, ForgottenOnUnplugging) {
  charge_estimate::State s;
  startOnStep(s, 0, 40);
  charge_estimate::observe(s, 15 * MINUTE, 45, true);
  charge_estimate::forget(s);
  charge_estimate::observe(s, 20 * MINUTE, 45, true);  // plugged in again
  EXPECT_EQ(charge_estimate::minutesToFull(s, 45), -1);
  charge_estimate::observe(s, 35 * MINUTE, 50, true);  // a first rise: a step, not yet a rate
  EXPECT_EQ(charge_estimate::minutesToFull(s, 50), -1);
  charge_estimate::observe(s, 50 * MINUTE, 55, true);
  EXPECT_EQ(charge_estimate::minutesToFull(s, 55), 135);
}

TEST(ChargeEstimate, OverADayIsUnknown) {
  charge_estimate::State s;
  startOnStep(s, 0, 2);
  charge_estimate::observe(s, 60 * MINUTE, 5, true);  // 3 % an hour: 31 hours to go
  EXPECT_EQ(charge_estimate::minutesToFull(s, 5), -1);
  EXPECT_EQ(charge_estimate::minutesToFull(s, 40), 1200);  // 20 hours
}

TEST(ChargeEstimate, NothingLeftAtFull) {
  charge_estimate::State s;
  startOnStep(s, 0, 90);
  charge_estimate::observe(s, 15 * MINUTE, 95, true);
  EXPECT_EQ(charge_estimate::minutesToFull(s, 100), 0);
}

TEST(ChargeEstimate, StatusWords) {
  using charging_page::Label;
  EXPECT_EQ(charge_estimate::status(true, 50), Label::CHARGING);
  EXPECT_EQ(charge_estimate::status(true, 100), Label::CHARGING);
  EXPECT_EQ(charge_estimate::status(false, 100), Label::CHARGED);
  EXPECT_EQ(charge_estimate::status(false, charge_estimate::CHARGED_PERCENT), Label::CHARGED);
  EXPECT_EQ(charge_estimate::status(false, 60), Label::NOT_CHARGING);  // held off, by the charge window say
}

TEST(ChargingPage, TheBarFillsToTheLevel) {
  const charging_page::View view{50, charging_page::Label::CHARGING, -1};
  const auto out = pageRow(view, nullptr, charging_page::BAR_ROW + charging_page::BAR_HEIGHT / 2);
  const int inside = charging_page::BAR_LEFT + charging_page::BAR_INSET;
  const int span = charging_page::BAR_WIDTH - 2 * charging_page::BAR_INSET;
  EXPECT_TRUE(ink(out.data(), inside + span / 4));
  EXPECT_FALSE(ink(out.data(), inside + span * 3 / 4));
  EXPECT_TRUE(ink(out.data(), charging_page::BAR_LEFT));  // the outline
}

TEST(ChargingPage, TheLevelIsDrawnLarge) {
  const charging_page::View low{7, charging_page::Label::CHARGING, -1};
  const charging_page::View full{100, charging_page::Label::CHARGING, -1};
  EXPECT_TRUE(anyInk(low, nullptr, charging_page::LEVEL_ROW, charging_page::LEVEL_ROW + charging_page::LEVEL_ROWS));
  // Three digits reach further left than one.
  const int mid = charging_page::LEVEL_ROW + charging_page::LEVEL_ROWS / 2;
  const auto one = pageRow(low, nullptr, mid);
  const auto three = pageRow(full, nullptr, mid);
  int firstOne = charging_page::WIDTH, firstThree = charging_page::WIDTH;
  for (int x = charging_page::WIDTH - 1; x >= 0; --x) {
    if (ink(one.data(), x)) firstOne = x;
    if (ink(three.data(), x)) firstThree = x;
  }
  EXPECT_LT(firstThree, firstOne);
  // "100%" fits: nothing at the page's edges.
  EXPECT_FALSE(ink(three.data(), 0));
  EXPECT_FALSE(ink(three.data(), charging_page::WIDTH - 1));
}

TEST(ChargingPage, TheTimeShowsOnlyWhenKnown) {
  std::vector<uint8_t> labels(charging_page::LABEL_SHEET_BYTES, 0x00);  // all ink: every label shows
  const int first = charging_page::TIME_ROW;
  const int last = charging_page::TO_FULL_ROW + charging_page::LABEL_ROWS;
  const charging_page::View unknown{40, charging_page::Label::CHARGING, -1};
  const charging_page::View known{40, charging_page::Label::CHARGING, 135};
  const charging_page::View charged{100, charging_page::Label::CHARGED, 0};
  EXPECT_FALSE(anyInk(unknown, labels.data(), first, last));
  EXPECT_TRUE(anyInk(known, labels.data(), first, last));
  EXPECT_FALSE(anyInk(charged, labels.data(), first, last));
}

TEST(ChargingPage, TheStatusLabelComesFromItsPlaceOnTheSheet) {
  std::vector<uint8_t> labels(charging_page::LABEL_SHEET_BYTES, 0xFF);
  // A mark on the second row of each label's band, at its own byte.
  for (int band = 0; band < charging_page::LABELS; ++band) {
    labels[(band * charging_page::LABEL_ROWS + 1) * charging_page::ROW_BYTES + band] = 0x00;
  }
  const charging_page::View view{60, charging_page::Label::NOT_CHARGING, -1};
  const auto out = pageRow(view, labels.data(), charging_page::STATUS_ROW + 1);
  const int band = static_cast<int>(charging_page::Label::NOT_CHARGING);
  for (int b = 0; b < charging_page::ROW_BYTES; ++b) EXPECT_EQ(out[b], b == band ? 0x00 : 0xFF) << b;
}

TEST(ChargingPage, NoLabelSheetLeavesWordsOut) {
  const charging_page::View view{60, charging_page::Label::CHARGING, 90};
  EXPECT_FALSE(anyInk(view, nullptr, charging_page::STATUS_ROW, charging_page::STATUS_ROW + charging_page::LABEL_ROWS));
  EXPECT_FALSE(
      anyInk(view, nullptr, charging_page::TO_FULL_ROW, charging_page::TO_FULL_ROW + charging_page::LABEL_ROWS));
}

TEST(ChargingPage, BelowThePageIsWhite) {
  const charging_page::View view{60, charging_page::Label::CHARGING, 90};
  EXPECT_FALSE(anyInk(view, nullptr, charging_page::TO_FULL_ROW + charging_page::LABEL_ROWS, charging_page::HEIGHT));
}
