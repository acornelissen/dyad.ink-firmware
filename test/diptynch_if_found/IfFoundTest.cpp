// dip-q1f.14: the "if found" card's text, from a file the owner puts on the card.
#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "diptynch/IfFound.h"

using Lines = std::vector<std::string>;

TEST(IfFound, OneLinePerLineOfTheFile) {
  EXPECT_EQ(if_found::lines("Albert\nalbert@example.com\n+44 1234 567890\n"),
            (Lines{"Albert", "albert@example.com", "+44 1234 567890"}));
}

TEST(IfFound, WindowsLineEndsAndSpacesAreTidied) {
  EXPECT_EQ(if_found::lines("  Albert  \r\n\r\n\r\n  Reward offered\r\n"), (Lines{"Albert", "", "Reward offered"}));
}

TEST(IfFound, BlankLinesAtTheEndsAreDropped) {
  EXPECT_EQ(if_found::lines("\n\n  \nAlbert\n\n"), (Lines{"Albert"}));
  EXPECT_TRUE(if_found::lines("").empty());
  EXPECT_TRUE(if_found::lines(" \n\t\n").empty());
}

TEST(IfFound, ControlCharactersAreDropped) {
  EXPECT_EQ(if_found::lines(std::string("Al\x1b[2Jbert\x07\n", 13)), (Lines{"Al[2Jbert"}));
  EXPECT_EQ(if_found::lines(std::string("A\0B", 3)), (Lines{"AB"}));
}

TEST(IfFound, TabsBecomeSpacesAndDeleteIsDropped) {
  EXPECT_EQ(if_found::lines("Albert\tCornelissen\x7F"), (Lines{"Albert Cornelissen"}));
}

TEST(IfFound, ByteOrderMarkIsDropped) {
  EXPECT_EQ(if_found::lines("\xEF\xBB\xBF"
                            "Albert"),
            (Lines{"Albert"}));
}

TEST(IfFound, AtMostTheLinesTheCoverHolds) {
  std::string text;
  for (int i = 0; i < 40; ++i) text += "line " + std::to_string(i) + "\n";
  const auto out = if_found::lines(text);
  ASSERT_EQ(out.size(), if_found::MAX_LINES);
  EXPECT_EQ(out.front(), "line 0");
}

TEST(IfFound, LongLinesAreCutOnACharacter) {
  std::string line = "a";
  for (int i = 0; i < 100; ++i) line += "\xC3\xA9";  // 201 bytes; byte 120 is inside a character
  const auto out = if_found::lines(line);
  ASSERT_EQ(out.size(), 1u);
  EXPECT_EQ(out[0].size(), if_found::MAX_LINE_BYTES - 1);
  EXPECT_EQ(out[0].substr(out[0].size() - 2), "\xC3\xA9");
}

TEST(IfFound, ACutLineKeepsNoTrailingSpace) {
  const std::string line = std::string(119, 'a') + " b";
  EXPECT_EQ(if_found::lines(line), (Lines{std::string(119, 'a')}));
}

TEST(IfFound, TheFileIsCutAtItsCap) {
  const std::string pad(if_found::MAX_FILE_BYTES - 4, ' ');
  EXPECT_EQ(if_found::lines(pad + "\nAlbert"), (Lines{"Alb"}));
  // A character across the cap is dropped whole.
  EXPECT_EQ(if_found::lines(pad + "\nab\xC3\xA9"), (Lines{"ab"}));
}

TEST(IfFound, OnlyTheStartOfAHugeFileIsUsed) {
  const std::string text = "Albert\n" + std::string(100000, 'x');
  const auto out = if_found::lines(text);
  ASSERT_FALSE(out.empty());
  EXPECT_EQ(out[0], "Albert");
}
