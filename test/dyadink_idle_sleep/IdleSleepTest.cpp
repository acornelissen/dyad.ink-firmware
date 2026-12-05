#include <gtest/gtest.h>

#include "dyadink/IdleSleep.h"

using idle_sleep::Gate;
using idle_sleep::Refusal;

namespace {
// Battery power, answered, nothing in the way.
Gate clear() { return {false, true, false, false, false, false}; }
}  // namespace

TEST(IdleSleepTest, SleepsOnBatteryWithNothingInTheWay) { EXPECT_EQ(idle_sleep::refusal(clear()), Refusal::None); }

TEST(IdleSleepTest, UsbPowerRefuses) {
  Gate g = clear();
  g.usbPresent = true;
  EXPECT_EQ(idle_sleep::refusal(g), Refusal::Usb);
}

TEST(IdleSleepTest, UnreadChargerCountsAsUsb) {
  Gate g = clear();
  g.usbKnown = false;
  EXPECT_EQ(idle_sleep::refusal(g), Refusal::Usb);
}

TEST(IdleSleepTest, BenchAllowanceLetsUsbSleep) {
  Gate g = clear();
  g.usbPresent = true;
  g.usbAllowed = true;
  EXPECT_EQ(idle_sleep::refusal(g), Refusal::None);
}

TEST(IdleSleepTest, KeyDownRefuses) {
  Gate g = clear();
  g.keyDown = true;
  EXPECT_EQ(idle_sleep::refusal(g), Refusal::Key);
}

// A key let go since the last poll: sleeping now leaves the release to the
// debounce after the wake, which merges it with the press that woke the board,
// and that press is lost.
TEST(IdleSleepTest, ReleaseNotYetDebouncedRefuses) {
  Gate g = clear();
  g.keyDebouncedDown = true;
  EXPECT_EQ(idle_sleep::refusal(g), Refusal::Key);
}

TEST(IdleSleepTest, KeyChangeNotYetDebouncedRefuses) {
  Gate g = clear();
  g.keyDebouncing = true;
  EXPECT_EQ(idle_sleep::refusal(g), Refusal::Key);
}

TEST(IdleSleepTest, RefreshingPanelRefuses) {
  Gate g = clear();
  g.panelBusy = true;
  EXPECT_EQ(idle_sleep::refusal(g), Refusal::Busy);
}

// dip-7cg.75.11: the pulse is a low-level wake source, so sleeping through it
// would wake again at once.
TEST(IdleSleepTest, MinutePulseRefuses) {
  Gate g = clear();
  g.rtcPulseLow = true;
  EXPECT_EQ(idle_sleep::refusal(g), Refusal::RtcPulse);
}

TEST(IdleSleepTest, FirstReasonWins) {
  Gate g = {true, true, false, true, true, true};
  EXPECT_EQ(idle_sleep::refusal(g), Refusal::Usb);
  g.usbPresent = false;
  EXPECT_EQ(idle_sleep::refusal(g), Refusal::Key);
  g.keyDown = false;
  EXPECT_EQ(idle_sleep::refusal(g), Refusal::Busy);
  g.panelBusy = false;
  EXPECT_EQ(idle_sleep::refusal(g), Refusal::RtcPulse);
}

// A screen's timed change (a message clearing) ends the sleep in time; with
// none, the sleep runs its full length; one already due means no sleep.
TEST(IdleSleepTest, TimerEndsByTheNextTimedChange) {
  EXPECT_EQ(idle_sleep::timerUs(UINT32_MAX), idle_sleep::MAX_SLEEP_US);
  EXPECT_EQ(idle_sleep::timerUs(2500), 2500ULL * 1000);
  EXPECT_EQ(idle_sleep::timerUs(9000), idle_sleep::MAX_SLEEP_US);
  EXPECT_EQ(idle_sleep::timerUs(0), 0u);
}

// dip-7cg.75.3, dip-7cg.75.7: the values the owner asked for.
TEST(IdleSleepTest, TimingConstants) {
  EXPECT_EQ(idle_sleep::POWER_SAVING_AFTER_MS, 400u);
  EXPECT_EQ(idle_sleep::MAX_SLEEP_US, 5ULL * 1000 * 1000);
}
