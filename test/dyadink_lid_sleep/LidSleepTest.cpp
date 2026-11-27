// dyad.ink: a sleep with the lid closed keeps the pages (dip-7cg.75.8).
#include <gtest/gtest.h>

#include "dyadink/LidSleep.h"

using lid_sleep::isQuickResume;

TEST(LidSleep, LidClosedKeepsThePagesWhateverTheSetting) {
  EXPECT_TRUE(isQuickResume({false, false, false, true}));
  EXPECT_TRUE(isQuickResume({false, true, false, true}));
}

TEST(LidSleep, LidOpenSleepNowDrawsTheSleepScreen) {
  EXPECT_FALSE(isQuickResume({false, false, false, false}));
  EXPECT_FALSE(isQuickResume({false, false, true, false}));  // the timeout setting only counts for a timeout
}

TEST(LidSleep, LidOpenTimeoutDrawsTheSleepScreenUnlessAsked) {
  EXPECT_FALSE(isQuickResume({false, true, false, false}));
  EXPECT_TRUE(isQuickResume({false, true, true, false}));
}

TEST(LidSleep, QuickResumeSettingStillWorksWithTheLidOpen) {
  EXPECT_TRUE(isQuickResume({true, false, false, false}));
  EXPECT_TRUE(isQuickResume({true, true, false, false}));
}
