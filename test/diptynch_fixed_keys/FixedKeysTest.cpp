// dip-q1f.17: on the Diptynch either half turns pages, with no setting: stored
// key layouts are put back to the one where every key keeps its place's role.
#include <gtest/gtest.h>

#include <cstdint>

#include "diptynch/FixedKeys.h"

namespace {
// The fields and values of CrossPointSettings that the keys use.
struct Settings {
  enum { PREV_NEXT = 0, NEXT_PREV = 1 };
  enum { FRONT_HW_BACK = 0, FRONT_HW_CONFIRM = 1, FRONT_HW_LEFT = 2, FRONT_HW_RIGHT = 3 };
  uint8_t sideButtonLayout = PREV_NEXT;
  uint8_t frontButtonBack = FRONT_HW_BACK;
  uint8_t frontButtonConfirm = FRONT_HW_CONFIRM;
  uint8_t frontButtonLeft = FRONT_HW_LEFT;
  uint8_t frontButtonRight = FRONT_HW_RIGHT;
  uint8_t frontButtonFollowOrientation = 1;
};
}  // namespace

TEST(FixedKeys, TheDefaultsAreLeftAlone) {
  Settings s;
  EXPECT_FALSE(fixed_keys::apply(s));
}

TEST(FixedKeys, ASwappedSideLayoutIsPutBack) {
  Settings s;
  s.sideButtonLayout = Settings::NEXT_PREV;
  EXPECT_TRUE(fixed_keys::apply(s));
  EXPECT_EQ(s.sideButtonLayout, Settings::PREV_NEXT);
}

TEST(FixedKeys, AFrontRemapIsPutBack) {
  Settings s;
  s.frontButtonBack = Settings::FRONT_HW_LEFT;
  s.frontButtonLeft = Settings::FRONT_HW_BACK;
  s.frontButtonConfirm = Settings::FRONT_HW_RIGHT;
  s.frontButtonRight = Settings::FRONT_HW_CONFIRM;
  EXPECT_TRUE(fixed_keys::apply(s));
  EXPECT_EQ(s.frontButtonBack, Settings::FRONT_HW_BACK);
  EXPECT_EQ(s.frontButtonConfirm, Settings::FRONT_HW_CONFIRM);
  EXPECT_EQ(s.frontButtonLeft, Settings::FRONT_HW_LEFT);
  EXPECT_EQ(s.frontButtonRight, Settings::FRONT_HW_RIGHT);
}

TEST(FixedKeys, TurningUpsideDownIsKept) {
  // Following the panels' orientation is not a choice of hand.
  Settings s;
  s.sideButtonLayout = Settings::NEXT_PREV;
  fixed_keys::apply(s);
  EXPECT_EQ(s.frontButtonFollowOrientation, 1);
}
