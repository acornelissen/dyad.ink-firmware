// A missing cover is made only once the focus has rested on its book.
#include <gtest/gtest.h>

#include <cstdint>

#include "dyadink/PreviewDelay.h"

namespace {

using preview_delay::Delay;
using preview_delay::REST_MS;

TEST(PreviewDelay, TheFirstLookDrawsWithoutMaking) {
  Delay delay;
  EXPECT_FALSE(delay.shouldMake("a", 1000));
}

TEST(PreviewDelay, NothingIsMadeBeforeTheFocusRests) {
  Delay delay;
  delay.shouldMake("a", 1000);
  EXPECT_FALSE(delay.shouldMake("a", 1000 + REST_MS - 1));
  EXPECT_FALSE(delay.takeDue(1000 + REST_MS - 1));
}

TEST(PreviewDelay, MadeOnceTheFocusHasRested) {
  Delay delay;
  delay.shouldMake("a", 1000);
  EXPECT_TRUE(delay.takeDue(1000 + REST_MS));
  EXPECT_TRUE(delay.shouldMake("a", 1000 + REST_MS));
}

TEST(PreviewDelay, ScrollingPastABookCostsNothing) {
  Delay delay;
  delay.shouldMake("a", 1000);
  delay.shouldMake("b", 1100);
  EXPECT_FALSE(delay.takeDue(1000 + REST_MS));
  EXPECT_FALSE(delay.shouldMake("b", 1000 + REST_MS));
  EXPECT_TRUE(delay.takeDue(1100 + REST_MS));
  EXPECT_TRUE(delay.shouldMake("b", 1100 + REST_MS));
}

TEST(PreviewDelay, DueAsksForOneRepaint) {
  Delay delay;
  delay.shouldMake("a", 1000);
  EXPECT_TRUE(delay.takeDue(1000 + REST_MS));
  EXPECT_FALSE(delay.takeDue(1000 + REST_MS + 1));
}

// A cover that cannot be made must not retry for as long as the book is focused.
TEST(PreviewDelay, AFailedAttemptIsNotRepeatedThisVisit) {
  Delay delay;
  delay.shouldMake("a", 1000);
  EXPECT_TRUE(delay.shouldMake("a", 1000 + REST_MS));
  EXPECT_FALSE(delay.shouldMake("a", 1000 + 2 * REST_MS));
  EXPECT_FALSE(delay.takeDue(1000 + 2 * REST_MS));
}

TEST(PreviewDelay, ComingBackToABookTriesAgain) {
  Delay delay;
  delay.shouldMake("a", 1000);
  delay.shouldMake("a", 1000 + REST_MS);
  delay.shouldMake("b", 2000);
  delay.shouldMake("a", 3000);
  EXPECT_TRUE(delay.shouldMake("a", 3000 + REST_MS));
}

TEST(PreviewDelay, ClearingForgetsTheBook) {
  Delay delay;
  delay.shouldMake("a", 1000);
  delay.clear();
  EXPECT_FALSE(delay.takeDue(1000 + REST_MS));
  EXPECT_FALSE(delay.shouldMake("a", 1000 + REST_MS));
}

TEST(PreviewDelay, SurvivesTheClockWrapping) {
  Delay delay;
  const uint32_t start = UINT32_MAX - 100;
  delay.shouldMake("a", start);
  EXPECT_FALSE(delay.takeDue(start + 50));
  EXPECT_TRUE(delay.takeDue(start + REST_MS));
}

}  // namespace
