// A closed lid sleeps the board only once it has stayed shut a moment.
#include <gtest/gtest.h>

#include "LidClose.h"

using lid_close::Change;
using lid_close::Delay;
using lid_close::SLEEP_AFTER_MS;

TEST(LidClose, OpenLidNeverSleeps) {
  Delay lid;
  EXPECT_EQ(lid.update(false, 0), Change::None);
  EXPECT_EQ(lid.msUntilSleep(60000), UINT32_MAX);
}

TEST(LidClose, ClosedLidSleepsAfterTheDelay) {
  Delay lid;
  EXPECT_EQ(lid.update(true, 5000), Change::Closed);
  EXPECT_EQ(lid.update(true, 5400), Change::None);
  EXPECT_EQ(lid.msUntilSleep(5400), SLEEP_AFTER_MS - 400);
  EXPECT_EQ(lid.msUntilSleep(5000 + SLEEP_AFTER_MS), 0u);
}

// Shut and opened again at once (a peek, a bump): the board stays awake, and
// the next close starts the delay again.
TEST(LidClose, QuickReopenDoesNotSleep) {
  Delay lid;
  lid.update(true, 1000);
  EXPECT_EQ(lid.update(false, 1600), Change::Opened);
  EXPECT_EQ(lid.msUntilSleep(1000 + SLEEP_AFTER_MS), UINT32_MAX);
  lid.update(true, 3000);
  EXPECT_EQ(lid.msUntilSleep(3000 + SLEEP_AFTER_MS - 1), 1u);
}

TEST(LidClose, SurvivesMillisWrap) {
  Delay lid;
  lid.update(true, UINT32_MAX - 100);
  EXPECT_EQ(lid.msUntilSleep(200), SLEEP_AFTER_MS - 301);
  EXPECT_EQ(lid.msUntilSleep(SLEEP_AFTER_MS), 0u);
}

// The owner's value (2026-12-06).
TEST(LidClose, Delay) { EXPECT_EQ(SLEEP_AFTER_MS, 1000u); }
