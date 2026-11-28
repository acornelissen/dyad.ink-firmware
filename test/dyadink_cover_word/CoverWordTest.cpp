// dip-q1f.30: the Word layout's file reading and choice (CoverWord.h).
#include <gtest/gtest.h>

#include <cstring>
#include <string>
#include <vector>

#include "dyadink/CoverWord.h"

namespace {
using cover_word::Entry;
using cover_word::Span;

// A file in memory, read as the firmware reads the card.
struct File {
  std::string bytes;
  int reads = 0;
  bool failAfter = false;
  int failAt = 0;
  bool operator()(const uint64_t at, char* out, const size_t n) {
    if (failAfter && reads >= failAt) return false;
    ++reads;
    if (at + n > bytes.size()) return false;
    memcpy(out, bytes.data() + at, n);
    return true;
  }
};

auto reader(File& f) {
  return [&f](const uint64_t at, char* out, const size_t n) { return f(at, out, n); };
}

std::string lineAt(const File& f, const Span& s) { return f.bytes.substr(s.start, s.end - s.start); }

// A record as VocabularyStore::append writes it.
std::string record(const std::string& word, const std::string& headword, const std::string& definition,
                   const std::string& title) {
  return "{\"v\":1,\"id\":\"0123abcd\",\"timestamp\":1764000000,\"word\":\"" + word + "\",\"headword\":\"" + headword +
         "\",\"definition\":\"" + definition + "\",\"definition_truncated\":false,\"title\":\"" + title +
         "\",\"author\":\"A\",\"series\":\"\",\"series_index\":null,\"chapter\":\"One\",\"page\":3,\"spine\":2,"
         "\"start_offset\":120}";
}

Entry read(const std::string& line) {
  File f{line};
  Entry e;
  EXPECT_TRUE(cover_word::readRecord(Span{0, line.size()}, reader(f), e)) << line;
  return e;
}

bool reads(const std::string& line) {
  File f{line};
  Entry e;
  return cover_word::readRecord(Span{0, line.size()}, reader(f), e);
}
}  // namespace

TEST(CoverWord, LastLinesAreNewestFirstWithoutNewlines) {
  File f{"one\ntwo\n\nthree\n"};
  const auto lines = cover_word::lastLines(f.bytes.size(), 10, 1 << 20, reader(f));
  ASSERT_EQ(lines.size(), 3u);
  EXPECT_EQ(lineAt(f, lines[0]), "three");
  EXPECT_EQ(lineAt(f, lines[1]), "two");
  EXPECT_EQ(lineAt(f, lines[2]), "one");
}

TEST(CoverWord, LastLinesKeepsALastLineWithNoNewline) {
  File f{"one\ntwo"};
  const auto lines = cover_word::lastLines(f.bytes.size(), 10, 1 << 20, reader(f));
  ASSERT_EQ(lines.size(), 2u);
  EXPECT_EQ(lineAt(f, lines[0]), "two");
}

TEST(CoverWord, LastLinesStopsAtTheLimitAndAcrossChunks) {
  std::string bytes;
  for (int i = 0; i < 200; ++i) bytes += "line " + std::to_string(i) + "\n";
  File f{bytes};
  const auto lines = cover_word::lastLines(f.bytes.size(), 5, 1 << 20, reader(f));
  ASSERT_EQ(lines.size(), 5u);
  EXPECT_EQ(lineAt(f, lines[0]), "line 199");
  EXPECT_EQ(lineAt(f, lines[4]), "line 195");
}

TEST(CoverWord, LastLinesLeavesOutALineTheScanCuts) {
  File f{std::string(1000, 'x') + "\nshort\n"};
  const auto lines = cover_word::lastLines(f.bytes.size(), 10, 100, reader(f));
  ASSERT_EQ(lines.size(), 1u);
  EXPECT_EQ(lineAt(f, lines[0]), "short");
}

TEST(CoverWord, LastLinesSkipsOverlongLines) {
  File f{"first\n" + std::string(cover_word::MAX_LINE + 1, 'x') + "\nlast\n"};
  const auto lines = cover_word::lastLines(f.bytes.size(), 10, 1 << 20, reader(f));
  ASSERT_EQ(lines.size(), 2u);
  EXPECT_EQ(lineAt(f, lines[0]), "last");
  EXPECT_EQ(lineAt(f, lines[1]), "first");
}

TEST(CoverWord, LastLinesOfAnEmptyFileOrAFailedRead) {
  File empty{""};
  EXPECT_TRUE(cover_word::lastLines(0, 10, 1 << 20, reader(empty)).empty());
  File broken{"a\nb\n"};
  broken.failAfter = true;
  EXPECT_TRUE(cover_word::lastLines(broken.bytes.size(), 10, 1 << 20, reader(broken)).empty());
}

TEST(CoverWord, ReadsTheFirmwaresRecord) {
  const Entry e = read(record("ran", "run", "to move fast", "The Book"));
  EXPECT_EQ(e.word, "run");  // the headword, which the definition is for
  EXPECT_EQ(e.definition, "to move fast");
  EXPECT_EQ(e.title, "The Book");
}

TEST(CoverWord, FallsBackToTheWordLookedUp) { EXPECT_EQ(read(record("tarn", "", "a small lake", "T")).word, "tarn"); }

TEST(CoverWord, DecodesEscapes) {
  const Entry e = read(record("caf\\u00e9", "", "line one\\nline \\\"two\\\"", "T"));
  EXPECT_EQ(e.word, "caf\xC3\xA9");
  EXPECT_EQ(e.definition, "line one\nline \"two\"");
}

TEST(CoverWord, IgnoresUnknownAndNestedFields) {
  // A later record version: a new field, an object holding a "word" key.
  const Entry e = read(
      "{\"v\":2,\"extra\":{\"word\":\"inner\",\"list\":[\"word\",1]},\"word\":\"outer\",\"definition\":\"d\","
      "\"sentence\":\"It was a word.\"}");
  EXPECT_EQ(e.word, "outer");
  EXPECT_EQ(e.definition, "d");
}

TEST(CoverWord, RejectsWhatIsNotAWholeRecord) {
  const std::string whole = record("a", "b", "c", "d");
  EXPECT_FALSE(reads(whole.substr(0, whole.size() - 1)));  // cut short
  EXPECT_FALSE(reads("not json"));
  EXPECT_FALSE(reads("{\"definition\":\"no word\"}"));
  EXPECT_FALSE(reads("{\"word\":\"\"}"));
  EXPECT_FALSE(reads(whole + whole));  // two on one line
  EXPECT_FALSE(reads("[\"word\",\"x\"]"));
}

TEST(CoverWord, CapsLongFields) {
  const Entry e = read(record(std::string(500, 'w'), "", std::string(5000, 'd'), std::string(900, 't')));
  EXPECT_EQ(e.word.size(), cover_word::WORD_BYTES);
  EXPECT_LE(e.definition.size(), cover_word::DEFINITION_BYTES);
  EXPECT_FALSE(e.definition.empty());  // a long definition keeps its start
  EXPECT_EQ(e.title.size(), cover_word::TITLE_BYTES);
}

TEST(CoverWord, TidyDropsControlsAndCutsOnACharacter) {
  EXPECT_EQ(cover_word::tidy("  a\x01\tb\n\nc  ", 50), "a b c");
  EXPECT_EQ(cover_word::tidy("caf\xC3\xA9", 4), "caf");
  EXPECT_EQ(cover_word::tidy("", 10), "");
}

TEST(CoverWord, ShortDefinitionSkipsTheHeadwordAndPartOfSpeech) {
  Entry e{"serendipity", "serendipity /ser-en-dip-i-ty/\nnoun\nthe occurrence of events by chance in a happy way", "T"};
  EXPECT_EQ(cover_word::shortDefinition(e), "the occurrence of events by chance in a happy way");
  e.definition = "";
  EXPECT_EQ(cover_word::shortDefinition(e), "");
}

TEST(CoverWord, RecentKeepsTheNewestOfEachWordReadyToDraw) {
  File f{record("Run", "", "to move\\nfast", "Book A") + "\n" + record("tarn", "", "", "Book\\tB") + "\n" +
         "a broken line\n" + record("run", "", "older", "Book C") + "\n" +
         record("fell", "", "fell /fel/\\nnoun\\na hill", "Book D") + "\n"};
  const auto words = cover_word::recent(f.bytes.size(), reader(f));
  ASSERT_EQ(words.size(), 3u);
  EXPECT_EQ(words[0].word, "fell");
  EXPECT_EQ(words[0].definition, "a hill");  // its short form
  EXPECT_EQ(words[1].word, "run");           // the newer of Run and run
  EXPECT_EQ(words[1].definition, "older");
  EXPECT_EQ(words[2].word, "tarn");
  EXPECT_EQ(words[2].definition, "");
  EXPECT_EQ(words[2].title, "Book B");  // tidied
}

TEST(CoverWord, RecentStopsAtTheChoices) {
  std::string bytes;
  for (int i = 0; i < 20; ++i) bytes += record("w" + std::to_string(i), "", "d", "T") + "\n";
  File f{bytes};
  const auto words = cover_word::recent(f.bytes.size(), reader(f));
  ASSERT_EQ(words.size(), cover_word::CHOICES);
  EXPECT_EQ(words[0].word, "w19");
}

TEST(CoverWord, RecentOfNoHistoryIsEmpty) {
  File empty{""};
  EXPECT_TRUE(cover_word::recent(0, reader(empty)).empty());
  File junk{"not json\n{}\n"};
  EXPECT_TRUE(cover_word::recent(junk.bytes.size(), reader(junk)).empty());
}

TEST(CoverWord, PickFavoursTheNewestAndCoversAll) {
  constexpr size_t COUNT = 8;
  int counts[COUNT] = {};
  for (uint32_t r = 0; r < 36 * 100; ++r) ++counts[cover_word::pick(COUNT, -1, r)];
  for (size_t i = 0; i < COUNT; ++i) EXPECT_EQ(counts[i], static_cast<int>(COUNT - i) * 100) << i;
}

TEST(CoverWord, PickNeverRepeatsTheLastWordWhenThereIsAnother) {
  for (uint32_t r = 0; r < 1000; ++r) {
    EXPECT_NE(cover_word::pick(5, 0, r), 0u);
    EXPECT_NE(cover_word::pick(2, 1, r), 1u);
    EXPECT_LT(cover_word::pick(5, 3, r), 5u);
  }
  EXPECT_EQ(cover_word::pick(1, 0, 7), 0u);  // the only word shows again
  EXPECT_EQ(cover_word::pick(0, -1, 7), 0u);
}

TEST(CoverWord, WordKeyFoldsCaseAndIsNeverZero) {
  EXPECT_EQ(cover_word::wordKey("Tarn"), cover_word::wordKey("tarn"));
  EXPECT_NE(cover_word::wordKey("tarn"), cover_word::wordKey("fell"));
  EXPECT_NE(cover_word::wordKey(""), 0u);
}

namespace {
std::string withSentence(const std::string& rec, const std::string& sentence) {
  return rec.substr(0, rec.size() - 1) + ",\"sentence\":\"" + sentence + "\"}";
}
}  // namespace

TEST(CoverWord, ReadsTheSentenceAndOlderRecordsHaveNone) {
  EXPECT_EQ(read(withSentence(record("tarn", "", "a small lake", "T"), "Below lay a dark tarn.")).sentence,
            "Below lay a dark tarn.");
  EXPECT_EQ(read(record("tarn", "", "a small lake", "T")).sentence, "");
}

TEST(CoverWord, RecentLeavesTheSentenceOut) {
  File f{withSentence(record("tarn", "", "a small lake", "T"), "Below lay a dark tarn.") + "\n"};
  const auto words = cover_word::recent(f.bytes.size(), reader(f));
  ASSERT_EQ(words.size(), 1u);
  EXPECT_EQ(words[0].sentence, "");
}

TEST(CoverWord, FindTakesTheNewestRecordOfTheWordShown) {
  const std::string older = withSentence(record("Tarn", "", "an old meaning", "Old book"), "First met here.");
  const std::string other = record("fell", "", "a hill", "B");
  const std::string newer = withSentence(record("tarn", "", "a small mountain lake", "New book"), "  Met\\nagain. ");
  File f{older + "\n" + newer + "\n" + other + "\n"};
  Entry e;
  ASSERT_TRUE(cover_word::find(f.bytes.size(), reader(f), cover_word::wordKey("TARN"), e));
  EXPECT_EQ(e.word, "tarn");
  EXPECT_EQ(e.definition, "a small mountain lake");
  EXPECT_EQ(e.title, "New book");
  EXPECT_EQ(e.sentence, "Met again.");
}

TEST(CoverWord, FindKeepsMoreOfTheDefinitionThanTheCover) {
  std::string definition;
  for (int i = 0; i < 12; ++i) definition += "sense number " + std::to_string(i) + "\\n";
  File f{record("tarn", "", definition, "T") + "\n"};
  Entry e;
  ASSERT_TRUE(cover_word::find(f.bytes.size(), reader(f), cover_word::wordKey("tarn"), e));
  const auto words = cover_word::recent(f.bytes.size(), reader(f));
  ASSERT_EQ(words.size(), 1u);
  EXPECT_GT(e.definition.size(), words[0].definition.size());
  EXPECT_LT(e.definition.size(), cover_word::NOTE_BYTES);
}

TEST(CoverWord, FindOfAWordNoLongerThereIsFalse) {
  File f{record("fell", "", "a hill", "B") + "\n"};
  Entry e;
  EXPECT_FALSE(cover_word::find(f.bytes.size(), reader(f), cover_word::wordKey("tarn"), e));
  File empty{""};
  EXPECT_FALSE(cover_word::find(0, reader(empty), cover_word::wordKey("tarn"), e));
}

TEST(CoverWord, CapsAFieldOnACharacter) {
  // A hand-edited sentence of two-byte letters, one byte over the cap's boundary.
  std::string sentence = "a";
  while (sentence.size() < cover_word::SENTENCE_BYTES + 10) sentence += "\xC3\xA9";  // é
  const Entry e = read(withSentence(record("tarn", "", "a lake", "T"), sentence));
  EXPECT_LE(e.sentence.size(), cover_word::SENTENCE_BYTES);
  EXPECT_EQ(e.sentence.size() % 2, 1u);  // "a" and whole é's only
}
