// A single-page forward turn in the reader: when it stays in the chapter.
#include <gtest/gtest.h>

#include "util/PageTurn.h"

TEST(PageTurn, StaysWhileLaidOutPagesRemain) {
  EXPECT_TRUE(page_turn::forwardStaysInSection(3, 5, false));
  EXPECT_FALSE(page_turn::forwardStaysInSection(4, 5, false));  // the chapter's last page
}

// A partial cache's page count is a watermark: past it, renderBook() builds on.
// Turning to the next chapter there would skip the rest of this one.
TEST(PageTurn, PartialCacheOrRunningBuildMeansMorePagesFollow) {
  EXPECT_TRUE(page_turn::forwardStaysInSection(4, 5, true));
  EXPECT_TRUE(page_turn::forwardStaysInSection(0, 0, true));
}
