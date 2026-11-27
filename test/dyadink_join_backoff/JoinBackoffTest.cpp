// dyad.ink: skip the sleep-time Wi-Fi join after a failure (dip-7cg.75.9).
#include <gtest/gtest.h>

#include <string>

#include "dyadink/JoinBackoff.h"

using join_backoff::State;

namespace {
// One sleep that fails if it tries; returns whether it tried.
bool sleepFailing(State& s) {
  if (!join_backoff::shouldTry(s)) return false;
  join_backoff::noteResult(s, false);
  return true;
}

// Sleeps skipped before the next try.
int skipsBeforeNextTry(State& s) {
  int skipped = 0;
  while (!join_backoff::shouldTry(s)) ++skipped;
  return skipped;
}
}  // namespace

TEST(JoinBackoff, FreshStateTries) {
  State s{};
  EXPECT_TRUE(join_backoff::shouldTry(s));
}

TEST(JoinBackoff, SkipsDoubleToEightThenStay) {
  State s{};
  // T: tried and failed, s: skipped. 1, 2, 4, 8 skips, then 8 again.
  const std::string expected = std::string("T") + "sT" + "ssT" + "ssssT" + std::string(8, 's') + "T" +
                               std::string(8, 's') + "T";
  std::string seen;
  for (size_t i = 0; i < expected.size(); ++i) seen += sleepFailing(s) ? 'T' : 's';
  EXPECT_EQ(seen, expected);
}

TEST(JoinBackoff, SuccessClearsIt) {
  State s{};
  for (int i = 0; i < 3; ++i) {
    sleepFailing(s);
    skipsBeforeNextTry(s);
  }
  join_backoff::noteResult(s, true);
  EXPECT_EQ(s.failures, 0);
  EXPECT_EQ(s.skipsLeft, 0);
  EXPECT_TRUE(join_backoff::shouldTry(s));
  join_backoff::noteResult(s, false);
  EXPECT_EQ(skipsBeforeNextTry(s), 1);
}

TEST(JoinBackoff, ManyFailuresStayAtTheCap) {
  State s{};
  for (int i = 0; i < 300; ++i) join_backoff::noteResult(s, false);
  EXPECT_EQ(s.skipsLeft, join_backoff::MAX_SKIPS);
}
