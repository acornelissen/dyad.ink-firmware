// dip-2hi.14: embedded fonts stay loaded for both pages of a spread.
#include <gtest/gtest.h>

#include "dyadink/BookFontBudget.h"

TEST(BookFontBudget, ASinglePageKeepsTheReadersCapacity) { EXPECT_EQ(book_font_budget::capacity(5, false), 5u); }

TEST(BookFontBudget, ASpreadKeepsOnePagesWorthForEachPage) { EXPECT_EQ(book_font_budget::capacity(5, true), 10u); }
