// dip-q1f.25: the common words list Word notes leave out.
#include <gtest/gtest.h>

#include <algorithm>
#include <fstream>
#include <iterator>
#include <random>
#include <string>
#include <vector>

#include "dyadink/CommonWords.h"

namespace {

std::string file(const std::vector<std::string>& words, const std::string& header = "# test\n") {
  std::string text = std::string(common_words::MAGIC) + "\n" + header;
  for (const auto& w : words) text += w + "\n";
  return text;
}

common_words::Parsed parseText(const std::string& text, common_words::List& list) {
  return common_words::parse(text.data(), text.size(), list);
}

}  // namespace

TEST(CommonWords, FindsEveryWordAndNothingElse) {
  const std::string text = file({"abbey", "harp", "harpoon", "harpoons", "whale", "zebra"});
  common_words::List list;
  ASSERT_EQ(parseText(text, list), common_words::Parsed::Ok);
  EXPECT_EQ(list.count, 6u);
  for (const char* w : {"abbey", "harp", "harpoon", "harpoons", "whale", "zebra"}) {
    EXPECT_TRUE(common_words::contains(list, w)) << w;
  }
  for (const char* w : {"", "a", "abbe", "abbeys", "harpo", "harpooner", "whal", "zzz", "aardvark", "Whale"}) {
    EXPECT_FALSE(common_words::contains(list, w)) << w;
  }
}

TEST(CommonWords, ManyWordsAllFound) {
  std::mt19937 random(25);
  std::vector<std::string> words;
  for (int i = 0; i < 3000; ++i) {
    std::string w;
    const int length = 4 + static_cast<int>(random() % 9);
    for (int j = 0; j < length; ++j) w.push_back(static_cast<char>('a' + random() % 26));
    words.push_back(w);
  }
  std::sort(words.begin(), words.end());
  words.erase(std::unique(words.begin(), words.end()), words.end());
  std::vector<std::string> kept, left;
  for (size_t i = 0; i < words.size(); ++i) (i % 3 == 0 ? left : kept).push_back(words[i]);
  const std::string text = file(kept);
  common_words::List list;
  ASSERT_EQ(parseText(text, list), common_words::Parsed::Ok);
  for (const auto& w : kept) ASSERT_TRUE(common_words::contains(list, w)) << w;
  for (const auto& w : left) ASSERT_FALSE(common_words::contains(list, w)) << w;
}

TEST(CommonWords, OneWordList) {
  const std::string text = file({"only"});
  common_words::List list;
  ASSERT_EQ(parseText(text, list), common_words::Parsed::Ok);
  EXPECT_TRUE(common_words::contains(list, "only"));
  EXPECT_FALSE(common_words::contains(list, "once"));
  EXPECT_FALSE(common_words::contains(list, "zone"));
}

TEST(CommonWords, ByteOrderPutsUtf8AfterAscii) {
  // "café" sorts after "cafe" and "cafes": its é is two bytes over 0x7F.
  const std::string text = file({"cafe", "cafes", "caf\xC3\xA9", "naive", "na\xC3\xAFve"});
  common_words::List list;
  ASSERT_EQ(parseText(text, list), common_words::Parsed::Ok);
  EXPECT_TRUE(common_words::contains(list, "caf\xC3\xA9"));
  EXPECT_TRUE(common_words::contains(list, "na\xC3\xAFve"));
}

TEST(CommonWords, RefusesAFileThatIsNotAList) {
  common_words::List list;
  EXPECT_EQ(parseText("", list), common_words::Parsed::NotAList);
  EXPECT_EQ(parseText("hello\nworld\n", list), common_words::Parsed::NotAList);
  EXPECT_EQ(parseText("dyadink-common-words 2\nword\n", list), common_words::Parsed::NotAList);
  // The loader adds a last newline; a buffer without one is not searched.
  EXPECT_EQ(parseText(std::string(common_words::MAGIC) + "\nword", list), common_words::Parsed::NotAList);
  EXPECT_EQ(common_words::parse(nullptr, 0, list), common_words::Parsed::NotAList);
}

TEST(CommonWords, RefusesADamagedList) {
  common_words::List list;
  EXPECT_EQ(parseText(file({"beta", "alpha"}), list), common_words::Parsed::Damaged);   // out of order
  EXPECT_EQ(parseText(file({"alpha", "alpha"}), list), common_words::Parsed::Damaged);  // twice
  EXPECT_EQ(parseText(file({"alpha", "", "beta"}), list), common_words::Parsed::Damaged);
  EXPECT_EQ(parseText(file({"al\tpha"}), list), common_words::Parsed::Damaged);
  EXPECT_EQ(parseText(file({std::string(common_words::MAX_WORD_BYTES + 1, 'a')}), list), common_words::Parsed::Damaged);
  EXPECT_EQ(parseText(file({}), list), common_words::Parsed::Damaged);  // no words
  EXPECT_EQ(list.words, nullptr);
  EXPECT_EQ(list.count, 0u);
}

TEST(CommonWords, WindowsLineEndsAreDropped) {
  std::string text = std::string(common_words::MAGIC) + "\r\n# made on Windows\r\nalpha\r\nbeta\r\n";
  text.resize(common_words::dropCarriageReturns(text.data(), text.size()));
  common_words::List list;
  ASSERT_EQ(parseText(text, list), common_words::Parsed::Ok);
  EXPECT_TRUE(common_words::contains(list, "beta"));
}

TEST(CommonWords, TheListInTheRepositoryParses) {
  std::ifstream in(COMMON_WORDS_FILE, std::ios::binary);
  ASSERT_TRUE(in) << COMMON_WORDS_FILE;
  std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  common_words::List list;
  ASSERT_EQ(parseText(text, list), common_words::Parsed::Ok);
  EXPECT_EQ(list.count, 50000u);
  EXPECT_LE(text.size(), common_words::MAX_FILE_BYTES);
  for (const char* w : {"house", "remember", "couldn't", "harpoon"}) EXPECT_TRUE(common_words::contains(list, w)) << w;
  for (const char* w : {"lugubrious", "the", "and", "harpooneers"}) EXPECT_FALSE(common_words::contains(list, w)) << w;
}
