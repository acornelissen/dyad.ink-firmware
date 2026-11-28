// dip-7cg.33: the ULP clock's minute, carried from the last RTC read to the
// moment it is handed back, and stored without losing a minute pulse.
#include <gtest/gtest.h>

#include <cstdint>
#include <functional>

#include "dyadink/UlpMinute.h"

using ulp_minute::Anchor;

TEST(UlpMinute, CarriesTheMinutesTickedSinceTheRead) {
  const Anchor a{true, 9 * 60 + 58, 100};
  EXPECT_EQ(ulp_minute::carried(a, 100), 9 * 60 + 58);
  EXPECT_EQ(ulp_minute::carried(a, 101), 9 * 60 + 59);
  EXPECT_EQ(ulp_minute::carried(a, 103), 10 * 60 + 1);
}

TEST(UlpMinute, WrapsAtMidnight) {
  const Anchor a{true, 23 * 60 + 59, 0};
  EXPECT_EQ(ulp_minute::carried(a, 1), 0);
  EXPECT_EQ(ulp_minute::carried(a, 1 + 1440 * 3), 0);  // three days asleep
}

TEST(UlpMinute, CountsAcrossTheTickCounterWrapping) {
  const Anchor a{true, 600, UINT32_MAX};
  EXPECT_EQ(ulp_minute::carried(a, 1), 602);
}

// The ULP program's order (ulp/main.c): count the tick, then load, add one to
// and store the minute. A pulse can land anywhere in the main core's store.
struct FakeUlp {
  uint32_t tickCount = 0;
  uint32_t minuteOfDay = 0;
  std::function<void(FakeUlp&)> duringStore;   // runs between our read and write
  std::function<void(FakeUlp&)> duringSettle;  // runs after our write
  void pulse() {
    ++tickCount;
    minuteOfDay = (minuteOfDay + 1) % 1440;
  }
  uint32_t ticks() const { return tickCount; }
  uint32_t minute() const { return minuteOfDay; }
  void setMinute(const uint32_t m) {
    if (duringStore) std::exchange(duringStore, nullptr)(*this);
    minuteOfDay = m;
  }
  void settle() {
    if (duringSettle) std::exchange(duringSettle, nullptr)(*this);
  }
};

TEST(UlpMinute, StoresTheCarriedMinute) {
  FakeUlp ulp;
  ulp.tickCount = 105;
  ulp.minuteOfDay = 7;  // stale: what the ULP counted from an old sync
  EXPECT_TRUE(ulp_minute::store({true, 600, 100}, ulp));
  EXPECT_EQ(ulp.minuteOfDay, 605u);
}

TEST(UlpMinute, APulseThatOverwritesTheStoreIsRetried) {
  FakeUlp ulp;
  ulp.tickCount = 100;
  ulp.minuteOfDay = 7;
  // The ULP counted its tick and loaded the old minute before our write, and
  // stores its minute + 1 after it: our write is lost.
  ulp.duringStore = [](FakeUlp& u) { ++u.tickCount; };
  ulp.duringSettle = [](FakeUlp& u) { u.minuteOfDay = 8; };
  EXPECT_TRUE(ulp_minute::store({true, 600, 100}, ulp));
  EXPECT_EQ(ulp.minuteOfDay, 601u);
}

TEST(UlpMinute, APulseAfterTheStoreCountsOnFromIt) {
  FakeUlp ulp;
  ulp.tickCount = 100;
  ulp.duringSettle = [](FakeUlp& u) { u.pulse(); };
  EXPECT_TRUE(ulp_minute::store({true, 600, 100}, ulp));
  EXPECT_EQ(ulp.minuteOfDay, 601u);
}

TEST(UlpMinute, NothingReadNothingStored) {
  FakeUlp ulp;
  ulp.minuteOfDay = 7;
  EXPECT_FALSE(ulp_minute::store({}, ulp));
  EXPECT_EQ(ulp.minuteOfDay, 7u);
}

// Whether the ULP program is already running, so begin() must not load it
// again (a load clears its counters and the pet's kept rows).
TEST(UlpMinute, RunningIsStartedThisBootOrCarriedOverASleep) {
  // Started earlier in this boot: running, whatever RTC memory said at boot.
  EXPECT_TRUE(ulp_minute::running(true, true, false));
  EXPECT_TRUE(ulp_minute::running(true, false, false));
  // Carried over a deep sleep by this build: running.
  EXPECT_TRUE(ulp_minute::running(false, false, true));
  // After a power-on, RTC memory is noise until this boot starts it.
  EXPECT_FALSE(ulp_minute::running(false, true, true));
  // Another build's program, or none.
  EXPECT_FALSE(ulp_minute::running(false, false, false));
}
