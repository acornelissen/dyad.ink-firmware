// dip-q1f.11: a random highlight of the book's for the cover display.
#include <gtest/gtest.h>

#include <set>
#include <string>

#include "diptynch/CoverHighlight.h"

TEST(CoverHighlight, PickIsAlwaysInRange) {
  for (const uint32_t count : {1u, 2u, 7u, 100u}) {
    for (const uint32_t random : {0u, 1u, 12345u, 0xFFFFFFFFu}) {
      EXPECT_LT(cover_highlight::pick(count, random), count);
    }
  }
}

TEST(CoverHighlight, PickReachesEveryHighlight) {
  std::set<uint32_t> seen;
  for (uint32_t random = 0; random < 50; ++random) seen.insert(cover_highlight::pick(5, random));
  EXPECT_EQ(seen.size(), 5u);
}

TEST(CoverHighlight, TidyCollapsesWhitespace) {
  EXPECT_EQ(cover_highlight::tidy("  A line\n  broken\tby the\r\nbook.  ", 300), "A line broken by the book.");
}

TEST(CoverHighlight, TidyCapsOnACharacterBoundary) {
  std::string text;
  for (int i = 0; i < 20; ++i) text += "\xC3\xA9";  // 40 bytes of two-byte characters
  const std::string out = cover_highlight::tidy(text, 9);
  ASSERT_GE(out.size(), 3u);
  EXPECT_EQ(out.substr(out.size() - 3), "\xE2\x80\xA6");
  EXPECT_EQ((out.size() - 3) % 2, 0u);  // whole characters before the ellipsis
  EXPECT_LE(out.size(), 9u + 3u);
}

TEST(CoverHighlight, TidyDropsAnEllipsisTheStoreAddedBeforeCapping) {
  // Previews end in an ellipsis when cut; the cap must not leave two.
  const std::string out = cover_highlight::tidy("Short text\xE2\x80\xA6", 300);
  EXPECT_EQ(out, "Short text\xE2\x80\xA6");
}

TEST(CoverHighlight, EmptyStaysEmpty) {
  EXPECT_EQ(cover_highlight::tidy(" \n\t ", 300), "");
  EXPECT_EQ(cover_highlight::tidy("", 300), "");
}
