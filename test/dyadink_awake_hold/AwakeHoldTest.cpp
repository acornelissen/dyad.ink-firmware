// dyad.ink: how long a screen may hold the board awake (dip-7cg.75.2).
#include <gtest/gtest.h>

#include <cstdint>

#include "dyadink/AwakeHold.h"

using awake_hold::decide;

namespace {
constexpr uint32_t AWAITS_KEYS = UINT32_MAX;  // Activity::AWAITS_KEYS: no client, keys alone
constexpr uint32_t MINUTE = 60 * 1000;
constexpr uint32_t NOW = 100 * MINUTE;

// Whether the idle sleep fires on this pass, as the main loop works it out.
bool idleSleeps(const awake_hold::Decision& d, const uint32_t now) {
  if (d.resetIdle) return false;
  return d.sleepTimeoutMs > 0 && now - d.idleStart >= d.sleepTimeoutMs;
}
}  // namespace

TEST(AwakeHold, AScreenThatHoldsNothingSleepsAsUsual) {
  const auto d = decide(false, 0, NOW, NOW - 10 * MINUTE, 10 * MINUTE);
  EXPECT_TRUE(idleSleeps(d, NOW));
  EXPECT_FALSE(d.lidHeld);
}

TEST(AwakeHold, WorkInProgressHoldsForEver) {
  // An update: no key for an hour, lid closed.
  const auto d = decide(true, 0, NOW, NOW - 60 * MINUTE, 10 * MINUTE);
  EXPECT_FALSE(idleSleeps(d, NOW));
  EXPECT_TRUE(d.lidHeld);
}

TEST(AwakeHold, FileTransferWithTheLidClosedSleepsThreeMinutesAfterTheLastRequest) {
  // Last key 10 minutes ago, the client's last request 2 and then 4 minutes ago.
  EXPECT_TRUE(decide(true, 2 * MINUTE, NOW, NOW - 10 * MINUTE, 10 * MINUTE).lidHeld);
  EXPECT_FALSE(decide(true, 4 * MINUTE, NOW, NOW - 10 * MINUTE, 10 * MINUTE).lidHeld);
}

TEST(AwakeHold, ATransferStillRunningKeepsAClosedLidAwake) {
  // Chunks keep arriving: heard from a second ago, however long since a key.
  const auto d = decide(true, 1000, NOW, NOW - 90 * MINUTE, 10 * MINUTE);
  EXPECT_TRUE(d.lidHeld);
  EXPECT_FALSE(idleSleeps(d, NOW));
}

TEST(AwakeHold, FileTransferWithTheLidOpenSleepsAfterTheTimeoutWithNoClient) {
  EXPECT_FALSE(idleSleeps(decide(true, 9 * MINUTE, NOW, NOW - 30 * MINUTE, 10 * MINUTE), NOW));
  EXPECT_TRUE(idleSleeps(decide(true, 10 * MINUTE, NOW, NOW - 30 * MINUTE, 10 * MINUTE), NOW));
}

TEST(AwakeHold, AKeyCountsLikeAClient) {
  // The client went quiet 20 minutes ago, a key was pressed a minute ago.
  const auto d = decide(true, 20 * MINUTE, NOW, NOW - 1 * MINUTE, 10 * MINUTE);
  EXPECT_FALSE(idleSleeps(d, NOW));
  EXPECT_TRUE(d.lidHeld);
}

TEST(AwakeHold, AShortTimeoutStillGivesAWaitingScreenTenMinutes) {
  // The Wi-Fi list with a one-minute sleep timeout.
  EXPECT_FALSE(idleSleeps(decide(true, AWAITS_KEYS, NOW, NOW - 9 * MINUTE, 1 * MINUTE), NOW));
  EXPECT_TRUE(idleSleeps(decide(true, AWAITS_KEYS, NOW, NOW - 10 * MINUTE, 1 * MINUTE), NOW));
}

TEST(AwakeHold, ALongerTimeoutIsKept) {
  EXPECT_FALSE(idleSleeps(decide(true, AWAITS_KEYS, NOW, NOW - 20 * MINUTE, 30 * MINUTE), NOW));
  EXPECT_TRUE(idleSleeps(decide(true, AWAITS_KEYS, NOW, NOW - 30 * MINUTE, 30 * MINUTE), NOW));
}

TEST(AwakeHold, ATimeoutOfNeverStaysNeverButTheLidStillSleeps) {
  const auto d = decide(true, AWAITS_KEYS, NOW, NOW - 600 * MINUTE, 0);
  EXPECT_FALSE(idleSleeps(d, NOW));
  EXPECT_FALSE(d.lidHeld);
}

TEST(AwakeHold, TheKeyboardWithTheLidClosedSleepsThreeMinutesAfterTheLastKey) {
  EXPECT_TRUE(decide(true, AWAITS_KEYS, NOW, NOW - 2 * MINUTE, 10 * MINUTE).lidHeld);
  EXPECT_FALSE(decide(true, AWAITS_KEYS, NOW, NOW - 3 * MINUTE, 10 * MINUTE).lidHeld);
}

TEST(AwakeHold, ClientActivityCountsAcrossTheMillisWrap) {
  // The last key just before the wrap, the client heard from just after it.
  const uint32_t lastKey = UINT32_MAX - 5 * MINUTE;
  const uint32_t now = 20 * MINUTE;
  const auto d = decide(true, 1000, now, lastKey, 10 * MINUTE);
  EXPECT_TRUE(d.lidHeld);
  EXPECT_FALSE(idleSleeps(d, now));
}

TEST(AwakeHold, OtherBoardsHoldWithNoLimit) {
  const auto held = awake_hold::unlimited(true, NOW - 60 * MINUTE, 10 * MINUTE);
  EXPECT_TRUE(held.resetIdle);
  EXPECT_TRUE(held.lidHeld);
  EXPECT_EQ(held.sleepTimeoutMs, 10 * MINUTE);
  const auto free = awake_hold::unlimited(false, NOW - 60 * MINUTE, 10 * MINUTE);
  EXPECT_FALSE(free.resetIdle);
  EXPECT_FALSE(free.lidHeld);
}

TEST(AwakeHold, IdlePollingDoesNotExtendTheClosedLidGrace) {
  uint32_t last = NOW;
  for (uint32_t elapsed = 0; elapsed < 3 * MINUTE; elapsed += 100) {
    const auto hold = decide(true, elapsed, NOW + elapsed, last, 10 * MINUTE);
    last = hold.afterLoop(90);
  }
  EXPECT_FALSE(decide(true, 3 * MINUTE, NOW + 3 * MINUTE, last, 10 * MINUTE).lidHeld);
  EXPECT_EQ(decide(false, 0, NOW, NOW, MINUTE).afterLoop(90), NOW + 90);
}
