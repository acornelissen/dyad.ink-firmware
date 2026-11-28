// dip-q1f.28: panel B shows the highlight being made in large type, wrapped,
// with "n words" under it; a selection longer than the panel keeps both ends.
#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "dyadink/HighlightPreview.h"

using highlight_preview::countWords;
using highlight_preview::fitLines;
using highlight_preview::wrap;

namespace {
// Every byte 10 px wide, a space 10 px.
int measure(const std::string_view run) { return static_cast<int>(run.size()) * 10; }
std::vector<std::string> lines(const std::string_view text, const int width) {
  std::vector<std::string> out;
  for (const auto line : wrap(text, width, 10, measure)) out.emplace_back(line);
  return out;
}
}  // namespace

TEST(HighlightPreviewWords, CountsRunsBetweenSpacesAndBreaks) {
  EXPECT_EQ(countWords(""), 0);
  EXPECT_EQ(countWords("one"), 1);
  EXPECT_EQ(countWords("It was the best of times,"), 6);
  EXPECT_EQ(countWords("end of one.\nStart of two"), 6);
  EXPECT_EQ(countWords("  spaced   out  "), 2);
}

TEST(HighlightPreviewWords, AHyphenatedWordJoinedInTheTextIsOneWord) {
  // The clipping text joins the halves of a word broken at a line end.
  EXPECT_EQ(countWords("an extraordinary day"), 3);
}

TEST(HighlightPreviewWrap, FitsWordsToTheWidth) {
  EXPECT_EQ(lines("aa bb cc dd", 50), (std::vector<std::string>{"aa bb", "cc dd"}));
  EXPECT_EQ(lines("aa bb cc dd", 80), (std::vector<std::string>{"aa bb cc", "dd"}));
}

TEST(HighlightPreviewWrap, OneWordFitsOnALineOfItsOwn) {
  EXPECT_EQ(lines("word", 40), (std::vector<std::string>{"word"}));
  EXPECT_TRUE(lines("", 40).empty());
}

TEST(HighlightPreviewWrap, AParagraphStartsANewLine) {
  EXPECT_EQ(lines("aa bb\ncc", 200), (std::vector<std::string>{"aa bb", "cc"}));
  EXPECT_EQ(lines("aa\n\ncc", 200), (std::vector<std::string>{"aa", "cc"}));
}

TEST(HighlightPreviewWrap, AWordWiderThanTheLineIsCut) {
  EXPECT_EQ(lines("abcdefghij", 40), (std::vector<std::string>{"abcd", "efgh", "ij"}));
}

TEST(HighlightPreviewWrap, CutsFallBetweenCodepoints) {
  // Three 3-byte characters, 30 px each in this measure: one fits a 40 px line.
  const std::string text = "\xE4\xB8\x80\xE4\xBA\x8C\xE4\xB8\x89";
  const auto out = lines(text, 40);
  ASSERT_EQ(out.size(), 3u);
  EXPECT_EQ(out[0], "\xE4\xB8\x80");
  EXPECT_EQ(out[2], "\xE4\xB8\x89");
}

TEST(HighlightPreviewFit, EverythingShowsWhenItFits) {
  const auto w = fitLines(5, 12);
  EXPECT_EQ(w.head, 5u);
  EXPECT_EQ(w.tail, 0u);
  EXPECT_FALSE(w.gap);
}

TEST(HighlightPreviewFit, ALongSelectionKeepsItsStartAndItsEnd) {
  const auto w = fitLines(40, 12);
  EXPECT_EQ(w.head, highlight_preview::HEAD_LINES);
  EXPECT_TRUE(w.gap);
  EXPECT_EQ(w.head + 1 + w.tail, 12u);
}

TEST(HighlightPreviewFit, TinyRoomShowsTheStartOnly) {
  const auto w = fitLines(10, 2);
  EXPECT_EQ(w.head, 2u);
  EXPECT_FALSE(w.gap);
  const auto three = fitLines(10, 3);
  EXPECT_EQ(three.head, 1u);
  EXPECT_EQ(three.tail, 1u);
  EXPECT_TRUE(three.gap);
}
