// dip-q1f.25: Word notes' words, definitions, fitting and page cache.
#include <gtest/gtest.h>

#include <memory>
#include <set>
#include <string>
#include <vector>

#include "dyadink/Gloss.h"

namespace {

// The common words of these tests.
const std::set<std::string, std::less<>> COMMON = {"about", "after", "came",  "deck",   "from",     "good",   "have",
                                                   "into",  "said",  "ship",  "that",   "then",     "there",  "they",
                                                   "this",  "very",  "were",  "what",   "whale",    "when",   "with",
                                                   "known", "well",  "spoke", "things", "couldn't", "harpoon"};

bool isCommon(const void*, const std::string_view word) { return COMMON.count(word) > 0; }

std::vector<std::string> words(const std::string& text, const bool startsSentence = true,
                               const size_t max = gloss::MAX_CANDIDATES) {
  return gloss::uncommonWords(text, startsSentence, isCommon, nullptr, max);
}

using Words = std::vector<std::string>;

}  // namespace

TEST(GlossWords, ListsTheUncommonWordsInPageOrder) {
  EXPECT_EQ(words("The harpooneer spoke of lugubrious things with a very morose air."),
            (Words{"harpooneer", "lugubrious", "morose"}));
}

TEST(GlossWords, EachWordOnce) {
  EXPECT_EQ(words("Lugubrious, they said; lugubrious it was, and LUGUBRIOUS when said."), (Words{"lugubrious"}));
}

TEST(GlossWords, CapsAtTheMost) {
  EXPECT_EQ(words("alpha bravo charlie delta foxtrot", true, 3), (Words{"alpha", "bravo", "charlie"}));
}

TEST(GlossWords, SkipsShortWordsAndNumbers) {
  EXPECT_EQ(words("an odd elf saw 1851 narwhals, 3rd mate's x42y log"), (Words{"narwhals", "mate"}));
}

TEST(GlossWords, CapitalisedWordsAreNamesUnlessASentenceStarts) {
  // Ishmael mid-sentence is a name; Queequeg opens a sentence and is asked for.
  EXPECT_EQ(words("They spoke with Ishmael. Queequeg came after! Starbuck? Flask said nothing."),
            (Words{"queequeg", "starbuck", "flask", "nothing"}));
}

TEST(GlossWords, APageThatOpensMidSentenceSkipsAFirstCapital) {
  EXPECT_EQ(words("Queequeg came", false), (Words{}));
  EXPECT_EQ(words("Queequeg came", true), (Words{"queequeg"}));
}

TEST(GlossWords, AParagraphOrAQuotationStartsASentence) {
  EXPECT_EQ(words("then came\nMarlinspike was there"), (Words{"marlinspike"}));
  EXPECT_EQ(words("he said \"Avast there\" and \xE2\x80\x9C"
                  "Belay that\xE2\x80\x9D"),
            (Words{"avast", "belay"}));
}

TEST(GlossWords, AClosingQuoteAfterTheFullStopStillEndsTheSentence) {
  EXPECT_EQ(words("\"Good.\" Bulwarks then. \xE2\x80\x9CGood.\xE2\x80\x9D Gunwale then."),
            (Words{"bulwarks", "gunwale"}));
}

TEST(GlossWords, PossessivesAndApostrophes) {
  // "harpooneer's" is the harpooneer; "couldn't" is a word; a closing
  // apostrophe (a plural possessive) is a mark.
  EXPECT_EQ(words("the harpooneer\xE2\x80\x99s couldn\xE2\x80\x99t the whalemen' deck"),
            (Words{"harpooneer", "whalemen"}));
}

TEST(GlossWords, APluralOfACommonWordIsCommon) {
  EXPECT_EQ(words("harpoons whales decks glasses"), (Words{"glasses"}));
}

TEST(GlossWords, HyphensAndDashesSplitWords) {
  EXPECT_EQ(words("well-known sea-cunny\xE2\x80\x94scrimshaw\xE2\x80\x93work"), (Words{"cunny", "scrimshaw", "work"}));
}

TEST(GlossWords, MarksAroundAWordAreDropped) {
  EXPECT_EQ(words("(lugubrious) [morose], \xC2\xABsullen\xC2\xBB \xE2\x80\x98glum\xE2\x80\x99 dour\xE2\x80\xA6"),
            (Words{"lugubrious", "morose", "sullen", "glum", "dour"}));
}

TEST(GlossWords, UnicodeLettersAreKept) {
  EXPECT_EQ(words("a na\xC3\xAFve caf\xC3\xA9"), (Words{"na\xC3\xAFve", "caf\xC3\xA9"}));
}

TEST(GlossWords, EmptyAndMarksOnlyText) {
  EXPECT_EQ(words(""), (Words{}));
  EXPECT_EQ(words("\n\n -- ... \xE2\x80\x94 \"\""), (Words{}));
}

TEST(GlossNormalise, OnlyWordsTheDictionaryCanBeAskedFor) {
  EXPECT_EQ(gloss::normalise("Harpoon"), "harpoon");
  EXPECT_EQ(gloss::normalise("Ahab's"), "ahab");
  EXPECT_EQ(gloss::normalise("don\xE2\x80\x99t"), "don't");
  EXPECT_EQ(gloss::normalise("o'er"), "");  // three letters
  EXPECT_EQ(gloss::normalise("e.g."), "");
  EXPECT_EQ(gloss::normalise("rock'n'roll"), "");
  EXPECT_EQ(gloss::normalise("'tis"), "");
  EXPECT_EQ(gloss::normalise(std::string(gloss::WORD_BYTES, 'a')), "");
}

TEST(GlossDefinition, TakesTheFirstDefinitionLine) {
  const std::string plain =
      "\x01lugubrious\nlugubrious /lu\xCB\x90\xCB\x88\xC9\xA1u\xCB\x90.b\xC9\xB9i.\xC9\x99s/\nadjective\n"
      "1. Gloomy, mournful or dismal, especially to an exaggerated or ludicrous degree.\n2. Dark.";
  EXPECT_EQ(gloss::shortDefinition(plain, "lugubrious", '\x01'),
            "Gloomy, mournful or dismal, especially to an exaggerated or ludicrous degree.");
}

TEST(GlossDefinition, DropsTheHeadwordThatOpensALine) {
  EXPECT_EQ(gloss::shortDefinition("Morose, a. Sullen, gloomy, and given to bad temper in company with others.",
                                   "morose", '\x01'),
            "a. Sullen, gloomy, and given to bad temper in company with others.");
}

TEST(GlossDefinition, JoinsShortLinesUntilThereIsEnough) {
  EXPECT_EQ(gloss::shortDefinition(
                "[bjuːk]\nnoun\nA hump.\nA bulge.\n(nautical) The upper side of a ship's hull.\nMore", "bulge", '\x01'),
            "A hump. A bulge. (nautical) The upper side of a ship's hull.");
}

TEST(GlossDefinition, CutsAtAWordWithAnEllipsis) {
  std::string plain;
  for (int i = 0; i < 40; ++i) plain += "word" + std::to_string(i) + " ";
  const std::string cut = gloss::shortDefinition(plain, "", '\x01', 60);
  EXPECT_LE(cut.size() + 1, 60u);
  EXPECT_EQ(cut.substr(cut.size() - 4), " \xE2\x80\xA6");
  EXPECT_EQ(cut.find("word1 word2"), 6u);
  EXPECT_NE(cut[cut.size() - 5], ' ');
}

TEST(GlossDefinition, CutsOnACharacter) {
  std::string plain;
  for (int i = 0; i < 100; ++i) plain += "\xC3\xA9";  // no spaces: cut mid-run, on a character
  const std::string cut = gloss::shortDefinition(plain, "", '\x01', 20);
  EXPECT_LE(cut.size() + 1, 20u);
  const std::string body = cut.substr(0, cut.size() - 4);
  EXPECT_EQ(body.size() % 2, 0u);
  EXPECT_FALSE(body.empty());
}

TEST(GlossDefinition, NothingLeftIsEmpty) {
  EXPECT_EQ(gloss::shortDefinition("", "word", '\x01'), "");
  EXPECT_EQ(gloss::shortDefinition("\x01word\n/w\xC9\x9C\xCB\x90"
                                   "d/\nnoun\n",
                                   "word", '\x01'),
            "");
  EXPECT_EQ(gloss::shortDefinition("[unclosed pronunciation", "word", '\x01'), "");
}

TEST(GlossFit, AsManyWholeNotesAsTheRoomHolds) {
  const uint8_t lines[] = {2, 1, 2, 2};
  // Line height 10, gap 5: 30, then 20, then 30 and 30, each with a gap after.
  EXPECT_EQ(gloss::notesThatFit(lines, 4, 10, 5, 29), 0u);
  EXPECT_EQ(gloss::notesThatFit(lines, 4, 10, 5, 30), 1u);
  EXPECT_EQ(gloss::notesThatFit(lines, 4, 10, 5, 55), 2u);
  EXPECT_EQ(gloss::notesThatFit(lines, 4, 10, 5, 89), 2u);
  EXPECT_EQ(gloss::notesThatFit(lines, 4, 10, 5, 90), 3u);
  EXPECT_EQ(gloss::notesThatFit(lines, 4, 10, 5, 1000), 4u);
  EXPECT_EQ(gloss::notesThatFit(lines, 0, 10, 5, 1000), 0u);
}

TEST(GlossCopy, CutsOnACharacter) {
  char to[5];
  gloss::copyInto(to, sizeof(to), "ab\xC3\xA9z");
  EXPECT_STREQ(to, "ab\xC3\xA9");
  gloss::copyInto(to, sizeof(to), "abc\xC3\xA9");
  EXPECT_STREQ(to, "abc");
}

TEST(GlossCache, KeepsTheLastPagesUsed) {
  auto cache = std::make_unique<gloss::PageCache>();
  const auto notes = [](const int page) {
    gloss::PageNotes n;
    n.key = gloss::PageKey{7, 3, page};
    n.count = 1;
    gloss::copyInto(n.notes[0].word, gloss::WORD_BYTES, "page" + std::to_string(page));
    return n;
  };
  for (int page = 0; page < static_cast<int>(gloss::PageCache::PAGES); ++page) cache->put(notes(page));
  cache->touch(gloss::PageKey{7, 3, 0});  // turned back to
  cache->put(notes(100));                 // pushes out page 1, now the oldest
  ASSERT_NE(cache->find(gloss::PageKey{7, 3, 0}), nullptr);
  EXPECT_STREQ(cache->find(gloss::PageKey{7, 3, 0})->notes[0].word, "page0");
  EXPECT_EQ(cache->find(gloss::PageKey{7, 3, 1}), nullptr);
  EXPECT_NE(cache->find(gloss::PageKey{7, 3, 100}), nullptr);
  // Another layout of the same page is another page.
  EXPECT_EQ(cache->find(gloss::PageKey{8, 3, 0}), nullptr);
  cache->put(notes(100));  // again: replaced in place
  int found = 0;
  for (int page = 0; page <= 100; ++page) found += cache->find(gloss::PageKey{7, 3, page}) != nullptr;
  EXPECT_EQ(found, static_cast<int>(gloss::PageCache::PAGES));
  cache->clear();
  EXPECT_EQ(cache->find(gloss::PageKey{7, 3, 0}), nullptr);
}
