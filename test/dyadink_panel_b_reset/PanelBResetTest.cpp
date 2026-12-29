// Rev B's panel B reset, against a model of the panel and of a Rev A board.
#include <gtest/gtest.h>

#include "dyadink/PanelBReset.h"

namespace {
struct Board {
  bool connected = true;      // half B is plugged in
  bool shortedToGnd = false;  // Rev A's card detect switch, with a card in
  bool asleep = false;        // the SSD1677 is in deep sleep
  int busyMs = 10;            // how long it is busy after a reset

  int pulses = 0;
  int now = 0;
  int readyAt = 0;

  bool resetIsHigh() const { return !shortedToGnd; }
  void pulse() {
    ++pulses;
    if (!connected) return;
    asleep = false;
    readyAt = now + busyMs;
  }
  bool busyIsHigh() const { return !connected || asleep || now < readyAt; }
  void waitMs(const int ms) { now += ms; }
};
using panel_b_reset::Result;
using panel_b_reset::wake;
}  // namespace

TEST(PanelBReset, WakesAPanelLeftInDeepSleep) {
  Board board;
  board.asleep = true;  // BUSY is high here, as if half B were unplugged
  EXPECT_EQ(wake(board), Result::Ready);
  EXPECT_EQ(board.pulses, 1);
}

TEST(PanelBReset, FindsAPanelAtPowerOn) {
  Board board;
  EXPECT_EQ(wake(board), Result::Ready);
}

TEST(PanelBReset, ReportsAnUnpluggedHalfInBoundedTime) {
  Board board;
  board.connected = false;
  EXPECT_EQ(wake(board), Result::NoAnswer);
  EXPECT_LE(board.now, panel_b_reset::ANSWER_MS);
}

TEST(PanelBReset, NeverDrivesALineHeldLow) {
  Board board;
  board.shortedToGnd = true;
  EXPECT_EQ(wake(board), Result::HeldLow);
  EXPECT_EQ(board.pulses, 0);
}
