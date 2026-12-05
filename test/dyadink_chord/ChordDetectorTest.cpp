// dyad.ink button chord (spec 6.3): hold MENU + SELECT for 3 s for the quick
// panel. From the moment both are down until both are up again, the screens
// get no input, so neither key's own hold or release acts on the way.
#include <gtest/gtest.h>

#include "dyadink/ChordDetector.h"

namespace {
constexpr unsigned long HOLD = 3000;
}

TEST(ChordDetector, OneKeyAloneIsNotAChord) {
  ChordDetector chord(HOLD);
  for (unsigned long t = 0; t < 5000; t += 100) {
    const auto r = chord.update(true, false, t);
    EXPECT_FALSE(r.suppress);
    EXPECT_FALSE(r.fire);
  }
}

TEST(ChordDetector, FiresOnceAfterTheHold) {
  ChordDetector chord(HOLD);
  int fired = 0;
  for (unsigned long t = 1000; t <= 8000; t += 50) {
    const auto r = chord.update(true, true, t);
    EXPECT_TRUE(r.suppress);
    fired += r.fire;
    if (t < 1000 + HOLD) EXPECT_FALSE(r.fire);
  }
  EXPECT_EQ(fired, 1);
}

TEST(ChordDetector, SwallowsInputUntilBothKeysAreUp) {
  ChordDetector chord(HOLD);
  chord.update(true, true, 0);
  EXPECT_TRUE(chord.update(false, true, 500).suppress);    // MENU up, SELECT still held
  EXPECT_FALSE(chord.update(false, true, 4000).fire);      // a lone key cannot finish it
  EXPECT_TRUE(chord.update(false, false, 4100).suppress);  // the frame both come up
  EXPECT_FALSE(chord.update(false, false, 4200).suppress);
}

TEST(ChordDetector, ShortChordDoesNotFire) {
  ChordDetector chord(HOLD);
  chord.update(true, true, 0);
  chord.update(true, true, 2000);
  const auto r = chord.update(false, false, 2100);
  EXPECT_TRUE(r.suppress);
  EXPECT_FALSE(r.fire);
}

TEST(ChordDetector, ReArmsAfterRelease) {
  ChordDetector chord(HOLD);
  chord.update(true, true, 0);
  EXPECT_TRUE(chord.update(true, true, 3000).fire);
  chord.update(false, false, 3500);
  chord.update(false, false, 3600);
  chord.update(true, true, 10000);
  EXPECT_FALSE(chord.update(true, true, 12000).fire);
  EXPECT_TRUE(chord.update(true, true, 13000).fire);
}

// dip-q1f.16: a chord let go before its hold is a tap, reported once, the frame
// both keys are up.
TEST(ChordDetector, AChordLetGoBeforeItsHoldIsATap) {
  ChordDetector chord(HOLD);
  EXPECT_FALSE(chord.update(true, true, 0).tapped);
  EXPECT_FALSE(chord.update(false, true, 300).tapped);  // one key up: not yet
  const auto r = chord.update(false, false, 400);
  EXPECT_TRUE(r.tapped);
  EXPECT_TRUE(r.suppress);
  EXPECT_FALSE(chord.update(false, false, 500).tapped);
}

TEST(ChordDetector, AHeldChordIsNotATap) {
  ChordDetector chord(HOLD);
  chord.update(true, true, 0);
  EXPECT_TRUE(chord.update(true, true, HOLD).fire);
  EXPECT_FALSE(chord.update(false, false, HOLD + 100).tapped);
}

TEST(ChordDetector, OneKeyAloneIsNotATap) {
  ChordDetector chord(HOLD);
  chord.update(true, false, 0);
  EXPECT_FALSE(chord.update(false, false, 100).tapped);
}

TEST(ChordDetector, WithoutAHoldEveryChordIsATap) {
  ChordDetector chord(ChordDetector::NO_HOLD);
  chord.update(true, true, 0);
  EXPECT_FALSE(chord.update(true, true, 60000).fire);
  EXPECT_TRUE(chord.update(false, false, 60100).tapped);
}

// dip-7cg.47: only keys pressed together make a chord.
TEST(ChordDetector, KeysPressedWithinTheWindowStillChord) {
  ChordDetector chord(HOLD);
  EXPECT_FALSE(chord.update(true, false, 0).suppress);
  EXPECT_TRUE(chord.update(true, true, ChordDetector::WINDOW_MS).suppress);
  EXPECT_TRUE(chord.update(true, true, ChordDetector::WINDOW_MS + HOLD).fire);
}

TEST(ChordDetector, RollingFromOneNextKeyToTheOtherIsTwoPresses) {
  ChordDetector chord(ChordDetector::NO_HOLD);
  chord.update(true, false, 0);  // L-NEXT
  for (unsigned long t = 400; t < 600; t += 20) {
    EXPECT_FALSE(chord.update(true, true, t).suppress) << t;  // R-NEXT joins later
  }
  EXPECT_FALSE(chord.update(false, true, 600).suppress);  // L-NEXT's release turns
  const auto r = chord.update(false, false, 900);         // and so does R-NEXT's
  EXPECT_FALSE(r.suppress);
  EXPECT_FALSE(r.tapped);
}

TEST(ChordDetector, SelectHeldBeforeMenuIsNotTheQuickPanel) {
  ChordDetector chord(HOLD);
  chord.update(false, true, 0);  // SELECT: its 400 ms hold toggles the light
  for (unsigned long t = 500; t <= 500 + HOLD + 500; t += 50) {
    const auto r = chord.update(true, true, t);
    EXPECT_FALSE(r.fire) << t;
    EXPECT_FALSE(r.suppress) << t;
  }
}

// Menus act on SELECT once it has been held 120 ms (main.cpp's early press):
// MENU joining after that finds the press already taken, so no chord forms.
TEST(ChordDetector, MenuJoiningAfterSelectActedIsNotAChord) {
  ChordDetector chord(HOLD);
  chord.update(false, true, 0);  // SELECT
  const auto r = chord.update(true, true, 150);
  EXPECT_FALSE(r.suppress);
  EXPECT_FALSE(chord.update(false, false, 300).tapped);
}

TEST(ChordDetector, AChordFormsAgainOnceARollIsLetGo) {
  ChordDetector chord(HOLD);
  chord.update(true, false, 0);
  chord.update(true, true, 500);  // a roll
  chord.update(false, true, 600);
  chord.update(false, false, 700);
  EXPECT_TRUE(chord.update(true, true, 1000).suppress);  // both together now
  EXPECT_TRUE(chord.update(true, true, 1000 + HOLD).fire);
}

TEST(ChordDetector, ReleasingOneKeyOfARollAndPressingItAgainIsStillNotAChord) {
  ChordDetector chord(ChordDetector::NO_HOLD);
  chord.update(true, false, 0);
  chord.update(true, true, 500);
  chord.update(true, false, 550);  // second up, first still held
  EXPECT_FALSE(chord.update(true, true, 560).suppress);
}
