// dip-q1f.5: the companion panel's chapter map.
#include <gtest/gtest.h>

#include "dyadink/Companion.h"

TEST(Companion, WindowShowsTheCurrentChapterWithSomeBeforeIt) {
  const auto w = companion::tocWindow(10, 40, 9);
  EXPECT_EQ(w.first, 7);  // three before
  EXPECT_EQ(w.count, 9);
}

TEST(Companion, WindowStaysInsideTheBook) {
  EXPECT_EQ(companion::tocWindow(0, 40, 9).first, 0);
  EXPECT_EQ(companion::tocWindow(1, 40, 9).first, 0);
  const auto end = companion::tocWindow(39, 40, 9);
  EXPECT_EQ(end.first, 31);  // the last nine
  EXPECT_EQ(end.count, 9);
}

TEST(Companion, ShortBooksShowEveryChapter) {
  const auto w = companion::tocWindow(2, 5, 9);
  EXPECT_EQ(w.first, 0);
  EXPECT_EQ(w.count, 5);
}

TEST(Companion, CurrentChapterIsAlwaysInTheWindow) {
  for (int total = 1; total <= 30; ++total) {
    for (int current = 0; current < total; ++current) {
      for (int rows = 1; rows <= 12; ++rows) {
        const auto w = companion::tocWindow(current, total, rows);
        EXPECT_GE(current, w.first) << total << "/" << current << "/" << rows;
        EXPECT_LT(current, w.first + w.count) << total << "/" << current << "/" << rows;
        EXPECT_LE(w.count, rows);
        EXPECT_GE(w.first, 0);
        EXPECT_LE(w.first + w.count, total);
      }
    }
  }
}

TEST(Companion, NoChaptersOrUnknownCurrent) {
  EXPECT_EQ(companion::tocWindow(0, 0, 9).count, 0);
  const auto w = companion::tocWindow(-1, 20, 9);  // a spine item outside the table of contents
  EXPECT_EQ(w.first, 0);
  EXPECT_EQ(w.count, 9);
  EXPECT_EQ(companion::tocWindow(3, 20, 0).count, 0);
}

TEST(Companion, HighlightsNewestFirst) {
  // Indices into the book's clippings and when each was made.
  const std::vector<companion::Made> made = {{0, 100}, {3, 300}, {5, 200}, {7, 300}};
  EXPECT_EQ(companion::newestFirst(made), (std::vector<size_t>{3, 7, 5, 0}));  // ties keep book order
  EXPECT_TRUE(companion::newestFirst({}).empty());
}
