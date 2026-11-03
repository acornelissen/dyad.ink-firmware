// dip-q1f.18: closing the lid keeps a bookmark with the date and time.
#include <gtest/gtest.h>

#include <ctime>
#include <vector>

#include "diptynch/ClosingBookmarks.h"

namespace {
BookmarkEntry at(const int spine, const uint32_t offset, const int64_t closedAt = 0) {
  BookmarkEntry b;
  b.computedSpineIndex = static_cast<uint16_t>(spine);
  b.hasVisibleTextOffset = true;
  b.visibleTextOffset = offset;
  b.closedAt = closedAt;
  return b;
}

int closingCount(const std::vector<BookmarkEntry>& list) {
  int n = 0;
  for (const auto& b : list) n += closing_bookmarks::isClosing(b);
  return n;
}

tm day(const int wday, const int mday, const int mon, const int hour, const int min) {
  tm t{};
  t.tm_wday = wday;
  t.tm_mday = mday;
  t.tm_mon = mon;
  t.tm_hour = hour;
  t.tm_min = min;
  return t;
}
}  // namespace

TEST(ClosingBookmarks, AClosingIsAddedFirst) {
  std::vector<BookmarkEntry> list{at(1, 100)};  // the reader's own bookmark
  EXPECT_TRUE(closing_bookmarks::add(list, at(3, 500, 1000)));
  ASSERT_EQ(list.size(), 2u);
  EXPECT_EQ(list[0].closedAt, 1000);
  EXPECT_FALSE(closing_bookmarks::isClosing(list[1]));
}

TEST(ClosingBookmarks, ClosingAgainAtTheSamePlaceKeepsTheFirstTime) {
  // Opened and closed without reading: "where was I on Tuesday" still says Tuesday.
  std::vector<BookmarkEntry> list;
  closing_bookmarks::add(list, at(3, 500, 1000));
  EXPECT_FALSE(closing_bookmarks::add(list, at(3, 500, 2000)));
  ASSERT_EQ(list.size(), 1u);
  EXPECT_EQ(list[0].closedAt, 1000);
}

TEST(ClosingBookmarks, ReadingOnAddsAnother) {
  std::vector<BookmarkEntry> list;
  closing_bookmarks::add(list, at(3, 500, 1000));
  EXPECT_TRUE(closing_bookmarks::add(list, at(3, 900, 2000)));
  EXPECT_EQ(list.size(), 2u);
}

TEST(ClosingBookmarks, OnlyTheLatestAreKept) {
  std::vector<BookmarkEntry> list{at(1, 100)};
  for (int i = 0; i < 25; ++i) closing_bookmarks::add(list, at(3, 1000 + i, 1000 + i));
  EXPECT_EQ(closingCount(list), static_cast<int>(closing_bookmarks::MAX_KEPT));
  EXPECT_EQ(list.front().closedAt, 1024);                   // the newest first
  EXPECT_FALSE(closing_bookmarks::isClosing(list.back()));  // the reader's own is never dropped
}

TEST(ClosingBookmarks, TheOldestAreTheOnesDropped) {
  std::vector<BookmarkEntry> list;
  for (int i = 0; i < 12; ++i) closing_bookmarks::add(list, at(3, 1000 + i, 1000 + i));
  ASSERT_EQ(list.size(), closing_bookmarks::MAX_KEPT);
  EXPECT_EQ(list.back().closedAt, 1002);  // 1000 and 1001 went
}

TEST(ClosingBookmarks, TheReadersOwnBookmarkAheadDoesNotHideTheNewestClosing) {
  // The reader bookmarked the page after the lid last closed there.
  std::vector<BookmarkEntry> list;
  closing_bookmarks::add(list, at(3, 500, 1000));
  list.insert(list.begin(), at(3, 500));
  EXPECT_FALSE(closing_bookmarks::add(list, at(3, 500, 2000)));
  EXPECT_TRUE(closing_bookmarks::add(list, at(3, 700, 3000)));
}

TEST(ClosingBookmarks, ANamedOneIsKept) {
  // Renaming a closing bookmark is the reader keeping it.
  std::vector<BookmarkEntry> list;
  closing_bookmarks::add(list, at(3, 1, 1));
  list.front().name = "The storm";
  for (int i = 0; i < 20; ++i) closing_bookmarks::add(list, at(3, 100 + i, 100 + i));
  EXPECT_EQ(list.back().name, "The storm");
  EXPECT_EQ(list.size(), closing_bookmarks::MAX_KEPT + 1);
}

TEST(ClosingBookmarks, WithoutATextOffsetThePlaceIsTheProgress) {
  std::vector<BookmarkEntry> list;
  BookmarkEntry a;
  a.computedSpineIndex = 2;
  a.xpath = "/body/p[3]";
  a.closedAt = 1000;
  closing_bookmarks::add(list, a);
  a.closedAt = 2000;
  EXPECT_FALSE(closing_bookmarks::add(list, a));
  a.xpath = "/body/p[9]";
  EXPECT_TRUE(closing_bookmarks::add(list, a));
}

TEST(ClosingBookmarks, TheLabelSaysTheDayAndTime) {
  EXPECT_EQ(closing_bookmarks::label(day(2, 4, 10, 21, 14), false), "Tue 4 Nov, 21:14");
  EXPECT_EQ(closing_bookmarks::label(day(0, 1, 0, 7, 5), false), "Sun 1 Jan, 07:05");
  EXPECT_EQ(closing_bookmarks::label(day(2, 4, 10, 21, 14), true), "Tue 4 Nov, 9:14 pm");
  EXPECT_EQ(closing_bookmarks::label(day(2, 4, 10, 0, 30), true), "Tue 4 Nov, 12:30 am");
  EXPECT_EQ(closing_bookmarks::label(day(2, 4, 10, 12, 0), true), "Tue 4 Nov, 12:00 pm");
}

TEST(ClosingBookmarks, AnOutOfRangeDateStillMakesALabel) {
  EXPECT_FALSE(closing_bookmarks::label(day(9, 40, 15, 25, 70), false).empty());
}
