// dyad.ink: rebuild the charging label sheet only when it is stale (dip-7cg.75.12).
#include <gtest/gtest.h>

#include "dyadink/LabelSheet.h"

using label_sheet::needsBuild;
using label_sheet::signature;

TEST(LabelSheet, SignatureFollowsLanguageAndVersion) {
  EXPECT_EQ(signature(0, "1.2.3"), signature(0, "1.2.3"));
  EXPECT_NE(signature(0, "1.2.3"), signature(1, "1.2.3"));
  EXPECT_NE(signature(0, "1.2.3"), signature(0, "1.2.4"));
}

TEST(LabelSheet, KeptSheetForTheSameBuildIsNotRebuilt) {
  const uint32_t sig = signature(2, "1.0");
  EXPECT_FALSE(needsBuild(true, true, sig, sig));
}

TEST(LabelSheet, MissingFileIsRebuilt) {
  const uint32_t sig = signature(2, "1.0");
  EXPECT_TRUE(needsBuild(false, true, sig, sig));
}

TEST(LabelSheet, ChangedLanguageIsRebuilt) {
  EXPECT_TRUE(needsBuild(true, true, signature(2, "1.0"), signature(3, "1.0")));
}

TEST(LabelSheet, NewFirmwareIsRebuilt) {
  EXPECT_TRUE(needsBuild(true, true, signature(2, "1.0"), signature(2, "1.1")));
}

TEST(LabelSheet, UnknownBuildIsRebuilt) {
  const uint32_t sig = signature(2, "1.0");
  EXPECT_TRUE(needsBuild(true, false, sig, sig));
}
