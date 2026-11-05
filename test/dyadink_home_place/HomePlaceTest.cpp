// dip-7cg.57: the Open book home's place survives a failed or cut-short save.
#include <gtest/gtest.h>

#include "HalStorage.h"
#include "HomePlace.h"

namespace {

home_place::Place place(const std::string& path, const std::string& line) {
  home_place::Place p;
  p.path = path;
  p.chapter = "Chapter 1: Sunrise";
  p.page = 15;
  p.pages = 55;
  p.minutesLeft = 40;
  p.line = line;
  return p;
}

class HomePlace : public ::testing::Test {
 protected:
  void SetUp() override {
    card.files.clear();
    card.writeBudget = -1;
  }
};

TEST_F(HomePlace, ASavedPlaceLoadsBack) {
  home_place::save(place("/books/a.epub", "Shortly before dawn."));
  home_place::Place got;
  ASSERT_TRUE(home_place::load("/books/a.epub", got));
  EXPECT_EQ(got.chapter, "Chapter 1: Sunrise");
  EXPECT_EQ(got.page, 15);
  EXPECT_EQ(got.pages, 55);
  EXPECT_EQ(got.minutesLeft, 40);
  EXPECT_EQ(got.line, "Shortly before dawn.");
}

TEST_F(HomePlace, AnotherBooksRecordIsNotThisBooks) {
  home_place::save(place("/books/a.epub", "x"));
  home_place::Place got;
  EXPECT_FALSE(home_place::load("/books/b.epub", got));
}

TEST_F(HomePlace, ASaveCutShortKeepsThePreviousPlace) {
  home_place::save(place("/books/a.epub", "The good line."));
  card.writeBudget = 10;  // the power goes ten bytes into the next save
  home_place::save(place("/books/a.epub", "A newer line that never lands."));
  card.writeBudget = -1;
  home_place::Place got;
  ASSERT_TRUE(home_place::load("/books/a.epub", got));
  EXPECT_EQ(got.line, "The good line.");
}

}  // namespace
