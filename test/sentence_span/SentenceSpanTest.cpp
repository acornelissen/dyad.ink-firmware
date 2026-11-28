#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "util/SentenceSpan.h"

using sentence_span::around;
using sentence_span::endsSentence;

namespace {
struct Words {
  std::vector<std::string> text;
  std::vector<int> paragraphs;  // indices a paragraph starts at

  sentence_span::Span span(const int first, const int last, const int maxWords = 40) const {
    return around(
        static_cast<int>(text.size()), first, last, maxWords, [this](const int i) { return text[i].c_str(); },
        [this](const int i) {
          for (const int p : paragraphs) {
            if (p == i) return true;
          }
          return false;
        });
  }
};
}  // namespace

TEST(SentenceSpan, PunctuationThatEndsASentence) {
  EXPECT_TRUE(endsSentence("end."));
  EXPECT_TRUE(endsSentence("what?"));
  EXPECT_TRUE(endsSentence("stop!"));
  EXPECT_TRUE(endsSentence("so\xE2\x80\xA6"));          // …
  EXPECT_TRUE(endsSentence("said.\xE2\x80\x9D"));       // .”
  EXPECT_TRUE(endsSentence("it.)"));
  EXPECT_TRUE(endsSentence("fin.\xC2\xBB"));            // .»
  EXPECT_TRUE(endsSentence("quoth?'"));
  EXPECT_FALSE(endsSentence("comma,"));
  EXPECT_FALSE(endsSentence("word"));
  EXPECT_FALSE(endsSentence("\xE2\x80\x9D"));  // a closing quote alone
  EXPECT_FALSE(endsSentence(""));
  EXPECT_FALSE(endsSentence(nullptr));
}

TEST(SentenceSpan, TheSentenceAroundAWord) {
  const Words w{{"It", "rained.", "The", "petrichor", "rose", "slowly.", "Then", "sun."}, {}};
  const auto s = w.span(3, 3);
  EXPECT_EQ(s.first, 2);
  EXPECT_EQ(s.last, 5);
}

TEST(SentenceSpan, StopsAtTheEdgesOfThePage) {
  const Words w{{"petrichor", "rose", "and", "rose"}, {}};
  const auto s = w.span(0, 0);
  EXPECT_EQ(s.first, 0);
  EXPECT_EQ(s.last, 3);
}

TEST(SentenceSpan, NeverCrossesAParagraph) {
  // A heading with no full stop, then the paragraph.
  const Words w{{"Chapter", "One", "The", "petrichor", "rose", "Next", "para"}, {2, 5}};
  const auto s = w.span(3, 3);
  EXPECT_EQ(s.first, 2);
  EXPECT_EQ(s.last, 4);
}

TEST(SentenceSpan, AWordThatEndsTheSentenceEndsTheSpan) {
  const Words w{{"Before.", "All", "was", "petrichor.", "After"}, {}};
  const auto s = w.span(3, 3);
  EXPECT_EQ(s.first, 1);
  EXPECT_EQ(s.last, 3);
}

TEST(SentenceSpan, AtMostSoManyWordsEitherSide) {
  Words w;
  for (int i = 0; i < 100; ++i) w.text.push_back("word");
  const auto s = w.span(50, 51, 10);
  EXPECT_EQ(s.first, 40);
  EXPECT_EQ(s.last, 61);
}

TEST(SentenceSpan, ASelectionOfSeveralWordsIsKept) {
  const Words w{{"Go.", "A", "red", "herring", "here.", "No."}, {}};
  const auto s = w.span(2, 3);
  EXPECT_EQ(s.first, 1);
  EXPECT_EQ(s.last, 4);
}

TEST(SentenceSpan, ABadRangeIsReturnedAsGiven) {
  const Words w{{"a", "b"}, {}};
  const auto s = w.span(1, 5);
  EXPECT_EQ(s.first, 1);
  EXPECT_EQ(s.last, 5);
}

namespace {
sentence_span::Span fitTo(const std::vector<std::string>& words, const sentence_span::Span span, const int first,
                          const int last, const size_t maxBytes) {
  return sentence_span::fit(span, first, last, maxBytes, [&words](const int i) { return words[i].size() + 1; });
}
}  // namespace

TEST(SentenceSpan, FitLeavesASentenceThatFits) {
  const std::vector<std::string> w{"aa", "bb", "cc", "dd"};  // 3 bytes each
  const auto s = fitTo(w, {0, 3}, 1, 1, 12);
  EXPECT_EQ(s.first, 0);
  EXPECT_EQ(s.last, 3);
}

TEST(SentenceSpan, FitTrimsTheFartherEndFirst) {
  const std::vector<std::string> w{"aa", "bb", "cc", "dd", "ee", "ff"};
  // Selection at 1: the right side is longer, so it goes first.
  const auto s = fitTo(w, {0, 5}, 1, 1, 9);
  EXPECT_EQ(s.first, 0);
  EXPECT_EQ(s.last, 2);
}

TEST(SentenceSpan, FitKeepsTheSelectionInTheMiddle) {
  const std::vector<std::string> w{"aa", "bb", "cc", "dd", "ee", "ff", "gg"};
  const auto s = fitTo(w, {0, 6}, 3, 3, 9);
  EXPECT_EQ(s.first, 2);
  EXPECT_EQ(s.last, 4);
}

TEST(SentenceSpan, FitNeverCutsTheSelection) {
  const std::vector<std::string> w{"aa", "longselection", "cc"};
  const auto s = fitTo(w, {0, 2}, 1, 1, 4);
  EXPECT_EQ(s.first, 1);
  EXPECT_EQ(s.last, 1);
}
