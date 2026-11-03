// dip-q1f.22: a chapter that ends on panel A gets a card on the blank panel B.
#include <gtest/gtest.h>

#include "dyadink/ChapterCard.h"

TEST(ChapterCard, ShowsOnlyOnAChaptersBlankLastPanel) {
  EXPECT_TRUE(chapter_card::shows(true, 20, 21, true, true));
  EXPECT_FALSE(chapter_card::shows(false, 20, 21, true, true));  // panel B has a page
  EXPECT_FALSE(chapter_card::shows(true, 20, 21, false, true));  // still being laid out
  EXPECT_FALSE(chapter_card::shows(true, 18, 21, true, true));   // not the last page
  EXPECT_FALSE(chapter_card::shows(true, 0, 0, true, true));     // an empty chapter
}

TEST(ChapterCard, OnlyWhereAContentsChapterEnds) {
  // A chapter split over files: the next file is the same contents entry.
  EXPECT_FALSE(chapter_card::shows(true, 20, 21, true, false));
}

TEST(ChapterCard, NotAfterAOnePageSection) {
  // A title page, a dedication, a part divider.
  EXPECT_FALSE(chapter_card::shows(true, 0, 1, true, true));
}

TEST(ChapterCard, AChapterEndsWhereTheContentsMoveOn) {
  EXPECT_TRUE(chapter_card::endsChapter(3, 4));    // the next file is the next entry
  EXPECT_FALSE(chapter_card::endsChapter(3, 3));   // the same entry goes on
  EXPECT_TRUE(chapter_card::endsChapter(3, -1));   // the book's last file, or one outside the contents
  EXPECT_FALSE(chapter_card::endsChapter(-1, 4));  // a file outside the contents is no chapter
}

TEST(ChapterCard, TheNextChapterAtThisChaptersPagesPerByte) {
  EXPECT_EQ(chapter_card::estimatePages(20, 40000, 30000), 15);
  EXPECT_EQ(chapter_card::estimatePages(20, 40000, 100), 1);  // never under a page
  EXPECT_EQ(chapter_card::estimatePages(3, 9000, 4500), 2);   // rounded
}

TEST(ChapterCard, NoEstimateWithoutSizes) {
  EXPECT_EQ(chapter_card::estimatePages(0, 40000, 30000), -1);
  EXPECT_EQ(chapter_card::estimatePages(20, 0, 30000), -1);
  EXPECT_EQ(chapter_card::estimatePages(20, 40000, 0), -1);
}

TEST(ChapterCard, AHugeChapterDoesNotOverflow) {
  EXPECT_EQ(chapter_card::estimatePages(5000, 4000000000ULL, 4000000000ULL), 5000);
}

TEST(ChapterCard, ANonsenseSizeIsCapped) {
  // A one-byte chapter before a 4 GB one: the book's ZIP says so, not the book.
  EXPECT_EQ(chapter_card::estimatePages(5000, 1, 4000000000ULL), chapter_card::MAX_PAGES);
}

TEST(ChapterCard, ReadingTimeInWholeMinutes) {
  EXPECT_EQ(chapter_card::minutesRead(0), 0);
  EXPECT_EQ(chapter_card::minutesRead(59999), 0);  // under a minute says nothing
  EXPECT_EQ(chapter_card::minutesRead(60000), 1);
  EXPECT_EQ(chapter_card::minutesRead(23 * 60000 + 40000), 24);  // rounded
}

TEST(ChapterCard, TheTimeIsKeptPerChapter) {
  chapter_card::ChapterTime t;
  t.add(3, 60000);
  t.add(3, 120000);
  EXPECT_EQ(t.msIn(3), 180000u);
  EXPECT_EQ(t.msIn(4), 0u);
  t.add(4, 30000);  // a new chapter starts again
  EXPECT_EQ(t.msIn(4), 30000u);
  EXPECT_EQ(t.msIn(3), 0u);
}
