// dip-7cg.26: with no recent book, the cover gives up the last one's picture.
#include <gtest/gtest.h>

#include "dyadink/CoverNoBook.h"

using cover_no_book::forgetsBook;

TEST(CoverNoBook, AnEmptyRecentListForgetsTheBook) { EXPECT_TRUE(forgetsBook(true, true, false)); }

TEST(CoverNoBook, ARecentBookKeepsTheCover) { EXPECT_FALSE(forgetsBook(true, false, false)); }

// A book opened joins the list only once its page is up, and a finished one
// can leave it while still open.
TEST(CoverNoBook, AnOpenBookKeepsItsCover) { EXPECT_FALSE(forgetsBook(true, true, true)); }

TEST(CoverNoBook, NoBookToForgetDrawsNothing) { EXPECT_FALSE(forgetsBook(false, true, false)); }
