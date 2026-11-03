// dip-q1f.7: comic pages paired as a printed book, cover alone, left to right
// or right to left.
#include <gtest/gtest.h>

#include <array>
#include <initializer_list>

#include "dyadink/ComicSpread.h"

using comic_spread::NONE;
using comic_spread::Panels;

TEST(ComicSpread, CoverAloneThenPairs) {
  EXPECT_EQ(comic_spread::startOf(0), 0u);
  EXPECT_EQ(comic_spread::startOf(1), 1u);
  EXPECT_EQ(comic_spread::startOf(2), 1u);
  EXPECT_EQ(comic_spread::startOf(3), 3u);
  EXPECT_EQ(comic_spread::startOf(4), 3u);
}

TEST(ComicSpread, LeftToRightPutsTheCoverOnTheRightAndPairsInReadingOrder) {
  EXPECT_EQ(comic_spread::panels(0, 10, false), (Panels{NONE, 0}));  // a recto, as in a printed book
  EXPECT_EQ(comic_spread::panels(1, 10, false), (Panels{1, 2}));
  EXPECT_EQ(comic_spread::panels(9, 10, false), (Panels{9, NONE}));  // an odd last page stands alone
}

TEST(ComicSpread, RightToLeftMirrorsIt) {
  EXPECT_EQ(comic_spread::panels(0, 10, true), (Panels{0, NONE}));
  EXPECT_EQ(comic_spread::panels(1, 10, true), (Panels{2, 1}));  // read on the right first
  EXPECT_EQ(comic_spread::panels(9, 10, true), (Panels{NONE, 9}));
}

TEST(ComicSpread, TurnsMoveASpreadAndEndPastTheLastPage) {
  EXPECT_EQ(comic_spread::next(0, 10), 1u);
  EXPECT_EQ(comic_spread::next(1, 10), 3u);
  EXPECT_EQ(comic_spread::next(7, 10), 9u);
  EXPECT_EQ(comic_spread::next(9, 10), 10u);  // the end of the book
  EXPECT_EQ(comic_spread::next(7, 9), 9u);    // 7-8 is the last spread: past it is the end
  EXPECT_EQ(comic_spread::prev(3), 1u);
  EXPECT_EQ(comic_spread::prev(1), 0u);
  EXPECT_EQ(comic_spread::prev(0), 0u);
}

TEST(ComicSpread, EverySpreadIsReachedOnceAndCoversEveryPage) {
  for (const bool rightToLeft : {false, true}) {
    for (uint32_t count = 1; count <= 12; ++count) {
      uint32_t seen = 0;
      for (uint32_t start = 0; start < count; start = comic_spread::next(start, count)) {
        const auto p = comic_spread::panels(start, count, rightToLeft);
        // Reading order: panel A first left to right, panel B first right to left.
        // A named array: initializer_lists chosen by ?: dangle (their arrays die
        // with the full-expression), which GCC turns into garbage pages.
        const std::array<int, 2> order = rightToLeft ? std::array<int, 2>{p.b, p.a} : std::array<int, 2>{p.a, p.b};
        for (const int page : order) {
          if (page == NONE) continue;
          EXPECT_EQ(page, static_cast<int>(seen)) << count << (rightToLeft ? " rtl" : " ltr");
          ++seen;
        }
      }
      EXPECT_EQ(seen, count);
    }
  }
}

TEST(ComicSpread, SkipsMoveAtLeastASpread) {
  // A skip of one page (a remote's chapter key) still reaches the next spread.
  EXPECT_EQ(comic_spread::skip(3, 1, 20), 5u);
  EXPECT_EQ(comic_spread::skip(3, -1, 20), 1u);
  EXPECT_EQ(comic_spread::skip(0, 1, 20), 1u);
  EXPECT_EQ(comic_spread::skip(0, -1, 20), 0u);
  // Longer skips land on the spread holding the target page.
  EXPECT_EQ(comic_spread::skip(3, 10, 20), 13u);
  EXPECT_EQ(comic_spread::skip(13, -10, 20), 3u);
  // Past the ends: the end of the book, or the cover.
  EXPECT_EQ(comic_spread::skip(17, 10, 20), 20u);
  EXPECT_EQ(comic_spread::skip(19, 1, 20), 20u);
  EXPECT_EQ(comic_spread::skip(5, -10, 20), 0u);
  // From the end, back into the last spread.
  EXPECT_EQ(comic_spread::skip(20, -1, 20), 19u);
  EXPECT_EQ(comic_spread::skip(4, 0, 20), 3u);
}

TEST(ComicSpread, TurnsFromTheEndAndThePageInsideASpread) {
  EXPECT_EQ(comic_spread::back(20, 20), 19u);  // from the end: the last spread
  EXPECT_EQ(comic_spread::back(4, 20), 1u);    // page 4 is in spread 3-4
  EXPECT_EQ(comic_spread::back(0, 20), 0u);
  EXPECT_EQ(comic_spread::forward(4, 20), 5u);
  EXPECT_EQ(comic_spread::forward(20, 20), 20u);
}

TEST(ComicSpread, EmptyBookShowsNothing) { EXPECT_EQ(comic_spread::panels(0, 0, false), (Panels{NONE, NONE})); }
