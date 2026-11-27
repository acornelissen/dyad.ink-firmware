// The place of a book's saved progress, from the spine's cumulative sizes.
#include <gtest/gtest.h>

#include "util/BookProgressPlace.h"

using book_progress::placeOf;

TEST(BookProgressPlace, TheFirstChapterStartsTheBook) {
  const auto place = placeOf(0, 40000, 240000, 10, 20);
  ASSERT_TRUE(place);
  EXPECT_EQ(place->page, 10);
  EXPECT_EQ(place->chapterPages, 20);
  EXPECT_EQ(place->chapterBytes, 40000u);
  EXPECT_EQ(place->bytesAfterChapter, 200000u);
}

TEST(BookProgressPlace, AMiddleChapterIsItsOwnSize) {
  const auto place = placeOf(100000, 130000, 240000, 0, 12);
  ASSERT_TRUE(place);
  EXPECT_EQ(place->chapterBytes, 30000u);
  EXPECT_EQ(place->bytesAfterChapter, 110000u);
}

TEST(BookProgressPlace, TheLastChapterHasNothingAfterIt) {
  const auto place = placeOf(200000, 240000, 240000, 19, 20);
  ASSERT_TRUE(place);
  EXPECT_EQ(place->chapterBytes, 40000u);
  EXPECT_EQ(place->bytesAfterChapter, 0u);
}

TEST(BookProgressPlace, SizesOutOfOrderAreNotKnown) {
  EXPECT_FALSE(placeOf(50000, 40000, 240000, 0, 20));  // a chapter ending before it starts
  EXPECT_FALSE(placeOf(0, 250000, 240000, 0, 20));     // a chapter ending past the book
}

TEST(BookProgressPlace, NoPageCountIsNotKnown) {
  EXPECT_FALSE(placeOf(0, 40000, 240000, 0, 0));  // an older progress file without one
  EXPECT_FALSE(placeOf(0, 40000, 240000, 0, -1));
}

TEST(BookProgressPlace, APageNotSavedIsNotKnown) {
  EXPECT_FALSE(placeOf(0, 40000, 240000, book_progress::PAGE_NOT_SAVED, 20));
  EXPECT_FALSE(placeOf(0, 40000, 240000, -1, 20));
}

TEST(BookProgressPlace, AnEmptyChapterIsKnown) {
  const auto place = placeOf(40000, 40000, 240000, 0, 1);
  ASSERT_TRUE(place);
  EXPECT_EQ(place->chapterBytes, 0u);
}
