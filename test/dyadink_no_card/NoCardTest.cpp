// dyad.ink with no SD card: it still sleeps (dip-7cg.75.1).
#include <gtest/gtest.h>

#include "dyadink/NoCard.h"

using no_card::Action;
using no_card::Inputs;

namespace {
constexpr uint32_t TEN_MINUTES = 10 * 60 * 1000;
}

TEST(NoCard, WaitsWithTheLidOpenAndAKeyTouchedLately) {
  EXPECT_EQ(no_card::next(Inputs{false, true, 5000, TEN_MINUTES}), Action::Wait);
}

TEST(NoCard, SleepsWhenTheLidCloses) {
  EXPECT_EQ(no_card::next(Inputs{true, true, 0, TEN_MINUTES}), Action::Sleep);
}

TEST(NoCard, SleepsAfterTheSleepTimeoutWithNoKey) {
  EXPECT_EQ(no_card::next(Inputs{false, true, TEN_MINUTES - 1, TEN_MINUTES}), Action::Wait);
  EXPECT_EQ(no_card::next(Inputs{false, true, TEN_MINUTES, TEN_MINUTES}), Action::Sleep);
}

TEST(NoCard, ATimeoutOfNeverLeavesOnlyTheLid) {
  EXPECT_EQ(no_card::next(Inputs{false, true, 24u * 60 * 60 * 1000, 0}), Action::Wait);
  EXPECT_EQ(no_card::next(Inputs{true, true, 0, 0}), Action::Sleep);
}

TEST(NoCard, DoesNotSleepBeforeTheMessageIsUp) {
  EXPECT_EQ(no_card::next(Inputs{true, false, 0, TEN_MINUTES}), Action::Wait);
  EXPECT_EQ(no_card::next(Inputs{false, false, TEN_MINUTES, TEN_MINUTES}), Action::Wait);
}
