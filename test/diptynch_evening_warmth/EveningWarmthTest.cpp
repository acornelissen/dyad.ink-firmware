// dip-q1f.20: the frontlight warms gradually through the evening.
#include <gtest/gtest.h>

#include <cstdlib>

#include "diptynch/EveningWarmth.h"

namespace {
constexpr int at(const int hour, const int minute) { return hour * 60 + minute; }
}  // namespace

TEST(EveningWarmth, TheDayIsLeftAlone) {
  for (const int m : {at(7, 0), at(12, 0), at(19, 59)}) EXPECT_EQ(evening_warmth::effective(30, m), 30) << m;
}

TEST(EveningWarmth, TheEveningWarmsGradually) {
  EXPECT_EQ(evening_warmth::effective(30, at(20, 0)), 30);
  EXPECT_EQ(evening_warmth::effective(30, at(21, 0)), 65);  // halfway to warm
  EXPECT_EQ(evening_warmth::effective(30, at(22, 0)), 100);
  int last = evening_warmth::effective(30, at(20, 0));
  for (int m = at(20, 0); m <= at(22, 0); ++m) {
    const int w = evening_warmth::effective(30, m);
    EXPECT_GE(w, last);
    EXPECT_LE(w - last, 1) << m;  // never a visible jump
    last = w;
  }
}

TEST(EveningWarmth, TheNightStaysWarm) {
  for (const int m : {at(22, 0), at(23, 59), at(0, 0), at(3, 0), at(5, 0)}) {
    EXPECT_EQ(evening_warmth::effective(30, m), 100) << m;
  }
}

TEST(EveningWarmth, TheMorningCoolsBack) {
  EXPECT_EQ(evening_warmth::effective(30, at(6, 0)), 65);
  EXPECT_EQ(evening_warmth::effective(30, at(7, 0)), 30);
}

TEST(EveningWarmth, TheWholeCurveForEveryBase) {
  for (int base = 0; base <= 100; ++base) {
    const auto b = static_cast<uint8_t>(base);
    EXPECT_EQ(evening_warmth::effective(b, evening_warmth::NO_TIME), base);
    EXPECT_EQ(evening_warmth::effective(b, 24 * 60), base);
    for (int m = at(7, 0); m <= at(20, 0); ++m) ASSERT_EQ(evening_warmth::effective(b, m), base) << m;
    for (int m = at(22, 0); m < 24 * 60; ++m) ASSERT_EQ(evening_warmth::effective(b, m), 100) << m;
    for (int m = 0; m <= at(5, 0); ++m) ASSERT_EQ(evening_warmth::effective(b, m), 100) << m;
    for (int m = at(20, 0) + 1; m <= at(22, 0); ++m) {
      ASSERT_GE(evening_warmth::effective(b, m), evening_warmth::effective(b, m - 1)) << base << " " << m;
    }
    for (int m = at(5, 0) + 1; m <= at(7, 0); ++m) {
      ASSERT_LE(evening_warmth::effective(b, m), evening_warmth::effective(b, m - 1)) << base << " " << m;
    }
  }
}

TEST(EveningWarmth, NoMinuteMovesMoreThanAPoint) {
  for (int base = 0; base <= 100; ++base) {
    int last = evening_warmth::effective(static_cast<uint8_t>(base), 0);
    for (int m = 1; m <= 24 * 60; ++m) {
      const int w = evening_warmth::effective(static_cast<uint8_t>(base), m % (24 * 60));
      EXPECT_LE(std::abs(w - last), 1) << "base " << base << " minute " << m;
      last = w;
    }
  }
}

TEST(EveningWarmth, AlreadyWarmStaysPut) {
  EXPECT_EQ(evening_warmth::effective(100, at(12, 0)), 100);
  EXPECT_EQ(evening_warmth::effective(100, at(21, 0)), 100);
}

TEST(EveningWarmth, NoClockNoChange) {
  EXPECT_EQ(evening_warmth::effective(30, evening_warmth::NO_TIME), 30);
  EXPECT_EQ(evening_warmth::effective(30, 24 * 60), 30);  // out of range
}
