// dip-2hi.12: the shared tidy-and-cap for cover text.
#include <gtest/gtest.h>

#include <string>

#include "dyadink/CoverText.h"

namespace {
using cover_text::Byte;
using cover_text::Ellipsis;
using cover_text::Rules;
using cover_text::Spaces;

// Tab and newline are spaces, the other controls are dropped.
Byte breaksAsSpaces(const unsigned char c) {
  if (c == '\n' || c == '\t') return Byte::Space;
  return c >= 0x20 && c != 0x7F ? Byte::Keep : Byte::Drop;
}

// Whitespace is a space, the other controls stay.
Byte whitespaceOnly(const unsigned char c) { return c >= 9 && c <= 13 ? Byte::Space : Byte::Keep; }

const Rules COLLAPSE{cover_text::controlsAsSpace, Spaces::Collapse, Ellipsis::None};
const Rules TRIM{breaksAsSpaces, Spaces::Trim, Ellipsis::None};
const Rules KEEP{breaksAsSpaces, Spaces::Keep, Ellipsis::None};
}  // namespace

TEST(CoverText, CollapseTurnsControlsAndRunsIntoOneSpace) {
  EXPECT_EQ(cover_text::tidy(" \t a\x01\x02  b\r\n\x7F c  ", 100, COLLAPSE), "a b c");
  EXPECT_EQ(cover_text::tidy(" \n\t ", 100, COLLAPSE), "");
  EXPECT_EQ(cover_text::tidy("", 100, COLLAPSE), "");
}

TEST(CoverText, TrimDropsControlsAndKeepsRunsInside) {
  EXPECT_EQ(cover_text::tidy("\x01  a\x02 \t b  \x7F", 100, TRIM), "a   b");
  EXPECT_EQ(cover_text::tidy("  \x01 \t", 100, TRIM), "");
}

TEST(CoverText, KeepLeavesEverySpace) { EXPECT_EQ(cover_text::tidy("  a\nb\x01\t\x7F  c ", 100, KEEP), "  a b   c "); }

TEST(CoverText, OtherControlsStayWhenTheRulesSayNo) {
  const Rules rules{whitespaceOnly, Spaces::Collapse, Ellipsis::None};
  EXPECT_EQ(cover_text::tidy(" a\x01\r\n b", 100, rules), "a\x01 b");
}

TEST(CoverText, ACapKeepsWholeCharacters) {
  const std::string text =
      "ab\xC3\xA9"
      "cd";  // e acute is bytes 2 and 3
  EXPECT_EQ(cover_text::tidy(text, 3, COLLAPSE), "ab");
  EXPECT_EQ(cover_text::tidy(text, 4, COLLAPSE), "ab\xC3\xA9");
  EXPECT_EQ(cover_text::tidy("a\xE2\x82\xAC", 3, COLLAPSE), "a");
  EXPECT_EQ(cover_text::tidy("a\xF0\x9F\x98\x80", 4, COLLAPSE), "a");
}

TEST(CoverText, AtTheCapNothingIsCut) {
  EXPECT_EQ(cover_text::tidy("abcd", 4, COLLAPSE), "abcd");
  EXPECT_EQ(cover_text::tidy("abcd ", 4, COLLAPSE), "abcd");  // the trailing space is not text
  EXPECT_EQ(cover_text::tidy("abcd", 0, COLLAPSE), "");
}

TEST(CoverText, ACutDropsTheSpaceItLeavesAtTheEnd) {
  EXPECT_EQ(cover_text::tidy("abc def", 4, COLLAPSE), "abc");
  EXPECT_EQ(cover_text::tidy("abc   def", 4, TRIM), "abc");
  EXPECT_EQ(cover_text::tidy("abc   def", 4, KEEP), "abc ");  // keeps spaces: nothing is trimmed
}

TEST(CoverText, TheEllipsisFollowsOnlyACut) {
  const Rules rules{cover_text::controlsAsSpace, Spaces::Collapse, Ellipsis::Add};
  EXPECT_EQ(cover_text::tidy("abc def", 4, rules), "abc\xE2\x80\xA6");
  EXPECT_EQ(cover_text::tidy("abc def", 7, rules), "abc def");
  EXPECT_EQ(cover_text::tidy("abc def  ", 7, rules), "abc def");
  EXPECT_EQ(cover_text::tidy("ab\xC3\xA9"
                             "d",
                             3, rules),
            "ab\xE2\x80\xA6");
}

TEST(CoverText, ALongTextIsReadOnlyPastTheCap) {
  std::string text(100000, 'a');
  text += "\x01";
  EXPECT_EQ(cover_text::tidy(text, 10, COLLAPSE), std::string(10, 'a'));
  EXPECT_EQ(cover_text::tidy(text, 10, KEEP), std::string(10, 'a'));
}

TEST(CoverText, TrailingWhitespacePastTheCapIsNotKept) {
  const std::string line = std::string(120, 'a') + std::string(900, '\t') + "\x01";
  EXPECT_EQ(cover_text::tidy(line, 120, TRIM), std::string(120, 'a'));
  EXPECT_EQ(cover_text::tidy(line, 120, COLLAPSE), std::string(120, 'a'));
  EXPECT_EQ(cover_text::tidy(line + "b", 120, TRIM), std::string(120, 'a'));  // a cut at the spaces
  EXPECT_EQ(cover_text::tidy(std::string(118, 'a') + std::string(500, ' ') + "b", 120, TRIM), std::string(118, 'a'));
  EXPECT_EQ(cover_text::tidy(std::string(3, 'a') + std::string(900, ' ') + "b", 120, TRIM), std::string(3, 'a'));
}

TEST(CoverText, CutOnCharacterBacksOffToTheStartOfOne) {
  std::string text = "a\xE2\x82\xAC";
  cover_text::cutOnCharacter(text, 2);
  EXPECT_EQ(text, "a");
  text = "abc";
  cover_text::cutOnCharacter(text, 5);
  EXPECT_EQ(text, "abc");
}
