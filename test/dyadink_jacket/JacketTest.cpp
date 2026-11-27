// dip-q1f.34: the typographic jacket's pattern and type, measured with the
// firmware's own bold faces.
#include <gtest/gtest.h>

#include <map>
#include <set>
#include <string>
#include <tuple>
#include <vector>

#include "JacketFaces.h"
#include "dyadink/JacketPattern.h"
#include "dyadink/JacketType.h"

namespace {
using jacket_host::AUTHOR_FACES;
using jacket_host::TITLE_FACES;
using jacket_host::width;
using FirmwareFaces = jacket_host::Faces;
constexpr int SIZES = jacket_host::TITLE_SIZES;
const EpdFont& AUTHOR_FACE = AUTHOR_FACES[0];

const auto TITLE_WIDTH = [](const int size, const std::string& text) { return width(TITLE_FACES[size], text); };
// A face where every character is 10 px wide, for exact breaks.
const auto MONO = [](int, const std::string& text) {
  int n = 0;
  for (const unsigned char c : text) n += (c & 0xC0) != 0x80;
  return 10 * n;
};

bool white(const uint8_t* row, const int x) { return (row[x / 8] >> (7 - x % 8)) & 1; }

std::vector<uint8_t> field(const jacket::Pattern& p, const int rows) {
  std::vector<uint8_t> image(static_cast<size_t>(rows) * jacket::WIDTH);
  uint8_t row[jacket::ROW_BYTES];
  for (int y = 0; y < rows; ++y) {
    jacket::patternRow(p, y, row);
    for (int x = 0; x < jacket::WIDTH; ++x) image[y * jacket::WIDTH + x] = white(row, x) ? 0 : 1;
  }
  return image;
}

// Whether every pixel lies in a 4x4 square, or a diamond 5 px across (the
// L1 ball of radius 2), all of its own colour: a feature 4 px thick at any
// angle passes, a 3 px one fails. Pixels outside the image match either
// colour: a shape the edge cuts is cut, not thin.
bool atLeastFourPixels(const std::vector<uint8_t>& image, const int rows, std::string* where = nullptr) {
  const int w = jacket::WIDTH;
  const auto at = [&](const int x, const int y) {
    return (x < 0 || y < 0 || x >= w || y >= rows) ? -1 : image[y * w + x];
  };
  std::vector<uint8_t> covered(image.size(), 0);
  const auto cover = [&](const int x, const int y) {
    if (x >= 0 && y >= 0 && x < w && y < rows) covered[y * w + x] = 1;
  };
  for (int y = -3; y < rows + 2; ++y) {
    for (int x = -3; x < w + 2; ++x) {
      for (const int colour : {0, 1}) {
        bool square = true;
        for (int dy = 0; dy < 4 && square; ++dy)
          for (int dx = 0; dx < 4 && square; ++dx) square = at(x + dx, y + dy) != (1 - colour);
        if (square)
          for (int dy = 0; dy < 4; ++dy)
            for (int dx = 0; dx < 4; ++dx) cover(x + dx, y + dy);
        bool diamond = true;
        for (int dy = -2; dy <= 2 && diamond; ++dy)
          for (int dx = -2; dx <= 2 && diamond; ++dx)
            if (std::abs(dx) + std::abs(dy) <= 2) diamond = at(x + dx, y + dy) != (1 - colour);
        if (diamond)
          for (int dy = -2; dy <= 2; ++dy)
            for (int dx = -2; dx <= 2; ++dx)
              if (std::abs(dx) + std::abs(dy) <= 2) cover(x + dx, y + dy);
      }
    }
  }
  for (size_t i = 0; i < covered.size(); ++i) {
    if (!covered[i]) {
      if (where) *where = "x " + std::to_string(i % w) + " y " + std::to_string(i / w);
      return false;
    }
  }
  return true;
}

std::vector<std::string> titles(const int count) {
  static const char* const words[] = {"The",   "Night", "Garden", "of",    "Glass", "River",  "Winter", "House",
                                      "Lost",  "Song",  "Iron",   "Salt",  "Paper", "Moon",   "North",  "Little",
                                      "Women", "Storm", "Bridge", "Seven", "Last",  "Orchard"};
  std::vector<std::string> out;
  for (int i = 0; static_cast<int>(out.size()) < count; ++i) {
    std::string t = words[i % 22];
    for (int n = i / 22 + 1; n > 0; n /= 22) t += std::string(" ") + words[(n * 7 + i) % 22];
    out.push_back(t + " " + std::to_string(i));
  }
  return out;
}
}  // namespace

TEST(JacketPattern, SameTitleAlwaysGivesTheSameJacket) {
  EXPECT_EQ(jacket::seedOf("The Hobbit"), jacket::seedOf("the  hobbit "));
  EXPECT_EQ(jacket::seedOf("The Hobbit"), jacket::seedOf("\tTHE HOBBIT"));
  EXPECT_NE(jacket::seedOf("The Hobbit"), jacket::seedOf("The Hobbits"));
  const auto a = field(jacket::choose(jacket::seedOf("Middlemarch")), 200);
  const auto b = field(jacket::choose(jacket::seedOf("Middlemarch")), 200);
  EXPECT_EQ(a, b);
}

TEST(JacketPattern, TitlesSpreadAcrossTheFamilies) {
  constexpr int COUNT = 1200;
  std::map<jacket::Family, int> families;
  std::set<std::tuple<int, int, int, int, bool, bool, int, int>> looks;
  for (const auto& title : titles(COUNT)) {
    const auto p = jacket::choose(jacket::seedOf(title));
    ++families[p.family];
    looks.insert({static_cast<int>(p.family), p.period, p.ink, p.variant, p.flip, p.inverse,
                  p.phaseX % p.period + p.centreX, p.phaseY % p.period + p.centreY});
  }
  ASSERT_EQ(families.size(), static_cast<size_t>(jacket::FAMILY_COUNT));
  for (const auto& [family, n] : families) {
    EXPECT_GT(n, COUNT / jacket::FAMILY_COUNT * 7 / 10) << static_cast<int>(family);
    EXPECT_LT(n, COUNT / jacket::FAMILY_COUNT * 13 / 10) << static_cast<int>(family);
  }
  EXPECT_GT(looks.size(), static_cast<size_t>(COUNT * 9 / 10));  // two books rarely look alike
}

TEST(JacketPattern, ArtRowsAreWholeRowsAndTheFieldEndsAtTheRule) {
  for (const char* title : {"Emma", "Dune", "Beloved", "Ulysses", "Persuasion", "Kindred", "Possession"}) {
    const auto p = jacket::choose(jacket::seedOf(title));
    for (const int fieldRows : {150, 263, jacket::HEIGHT}) {
      bool ink = false, paper = false;
      for (int y = 0; y < jacket::HEIGHT; ++y) {
        uint8_t buffer[jacket::ROW_BYTES + 2];
        std::fill(std::begin(buffer), std::end(buffer), 0xA5);
        const bool art = jacket::artRow(p, fieldRows, y, buffer + 1);
        ASSERT_EQ(buffer[0], 0xA5) << title << " y " << y;
        ASSERT_EQ(buffer[jacket::ROW_BYTES + 1], 0xA5) << title << " y " << y;
        const int ruleTop = fieldRows + jacket::RULE_GAP;
        ASSERT_EQ(art, y < ruleTop + jacket::RULE_ROWS) << title << " y " << y;
        if (!art) {
          for (int b = 1; b <= jacket::ROW_BYTES; ++b) ASSERT_EQ(buffer[b], 0xA5);  // the type's, untouched
          continue;
        }
        for (int x = 0; x < jacket::WIDTH; ++x) {
          const bool w = white(buffer + 1, x);
          if (y >= fieldRows && y < ruleTop) ASSERT_TRUE(w) << title << " gap y " << y;
          if (y >= ruleTop) ASSERT_FALSE(w) << title << " rule y " << y;
          if (y < fieldRows) (w ? paper : ink) = true;
        }
      }
      EXPECT_TRUE(ink && paper) << title;
    }
  }
}

TEST(JacketPattern, EveryFeatureIsAtLeastFourPixels) {
  // Every look choose() makes, by family, size and form.
  std::map<std::tuple<int, int, int, int, bool, bool>, jacket::Pattern> looks;
  for (uint32_t seed = 0; seed < 20000; ++seed) {
    const auto p = jacket::choose(jacket::mix(seed));
    looks.emplace(std::make_tuple(static_cast<int>(p.family), p.period, p.ink, p.variant, p.flip, p.inverse), p);
  }
  std::set<int> families;
  for (const auto& [key, p] : looks) {
    families.insert(static_cast<int>(p.family));
    std::string where;
    EXPECT_TRUE(atLeastFourPixels(field(jacket::anchoredAt(p, 160), 160), 160, &where))
        << "family " << static_cast<int>(p.family) << " period " << p.period << " ink " << p.ink << " variant "
        << p.variant << " at " << where;
  }
  EXPECT_EQ(families.size(), static_cast<size_t>(jacket::FAMILY_COUNT));
  EXPECT_GT(looks.size(), static_cast<size_t>(60));
}

TEST(JacketPattern, TheFieldEndsOnATileEdge) {
  // Tiles end on the field's bottom edge and rings rise from it, so the cut
  // above the rule goes between dots, along squares and across arcs' ends.
  for (uint32_t seed = 0; seed < 2000; ++seed) {
    const auto look = jacket::choose(jacket::mix(seed));
    for (const int fieldRows : {141, 200, 263, jacket::HEIGHT}) {
      const auto p = jacket::anchoredAt(look, fieldRows);
      switch (p.family) {
        case jacket::Family::Dots:
        case jacket::Family::Arcs:
        case jacket::Family::Checks:
          ASSERT_EQ((fieldRows + p.phaseY) % p.period, 0) << seed;
          break;
        case jacket::Family::Rings:
          ASSERT_EQ(p.centreY, fieldRows) << seed;
          break;
        case jacket::Family::Stripes:
        case jacket::Family::Chevrons:
          ASSERT_EQ(p.phaseY, look.phaseY) << seed;
          break;
      }
      ASSERT_EQ(p.phaseX, look.phaseX) << seed;
    }
  }
}

TEST(JacketPattern, ThicknessCheckCatchesThinStripes) {
  jacket::Pattern thin;
  thin.family = jacket::Family::Stripes;
  thin.period = 16;
  thin.ink = 3;
  for (const int variant : {0, 2}) {
    thin.variant = variant;
    EXPECT_FALSE(atLeastFourPixels(field(thin, 64), 64)) << variant;
  }
  thin.ink = 4;
  thin.variant = 2;
  EXPECT_TRUE(atLeastFourPixels(field(thin, 64), 64));
}

TEST(JacketType, ShortTitleTakesTheLargestFaceOnOneLine) {
  const auto fit = jacket::fitTitle("Emma", SIZES, TITLE_WIDTH);
  EXPECT_EQ(fit.size, 0);
  EXPECT_EQ(fit.lines, std::vector<std::string>{"Emma"});
}

TEST(JacketType, LongTitleStepsDownAFaceRatherThanBreakAWord) {
  const std::string title = "The Unbearable Lightness of Being in the Time of the Long Night";
  // It needs more than four lines in the largest face.
  const auto largest =
      jacket::detail::wrap(title, jacket::TEXT_WIDTH, false, [](const std::string& t) { return TITLE_WIDTH(0, t); });
  ASSERT_GT(largest.size(), static_cast<size_t>(jacket::MAX_TITLE_LINES));
  const auto fit = jacket::fitTitle(title, SIZES, TITLE_WIDTH);
  EXPECT_GT(fit.size, 0);
  ASSERT_FALSE(fit.lines.empty());
  EXPECT_LE(fit.lines.size(), static_cast<size_t>(jacket::MAX_TITLE_LINES));
  std::string rejoined;
  for (const auto& line : fit.lines) {
    EXPECT_LE(TITLE_WIDTH(fit.size, line), jacket::TEXT_WIDTH) << line;
    rejoined += (rejoined.empty() ? "" : " ") + line;
  }
  EXPECT_EQ(rejoined, title);  // whole words, nothing cut
}

TEST(JacketType, OneVeryLongWordBreaksWithHyphensInTheLargestFace) {
  const std::string word = "Supercalifragilisticexpialidocious";
  const auto fit = jacket::fitTitle(word, SIZES, TITLE_WIDTH);
  EXPECT_EQ(fit.size, 0);
  ASSERT_GE(fit.lines.size(), static_cast<size_t>(2));
  std::string rejoined;
  for (size_t i = 0; i < fit.lines.size(); ++i) {
    const auto& line = fit.lines[i];
    EXPECT_LE(TITLE_WIDTH(0, line), jacket::TEXT_WIDTH) << line;
    if (i + 1 < fit.lines.size()) {
      ASSERT_EQ(line.back(), '-');
      rejoined += line.substr(0, line.size() - 1);
    } else {
      rejoined += line;
    }
  }
  EXPECT_EQ(rejoined, word);
}

TEST(JacketType, WordThatFitsASmallerFaceIsNotBroken) {
  // 30 characters: too wide at 10 px for 288, so a face 9 px wide is taken.
  const auto stepped = [](const int size, const std::string& text) { return MONO(0, text) * (10 - size) / 10; };
  const std::string word(30, 'm');
  const auto fit = jacket::fitTitle(word, SIZES, stepped);
  EXPECT_EQ(fit.size, 1);
  EXPECT_EQ(fit.lines, std::vector<std::string>{word});
}

TEST(JacketType, LongWordBreaksAtItsOwnHyphenFirst) {
  // 40 characters with hyphens, 28 to a line.
  const std::string word = "aaaaaaaaaa-bbbbbbbbbb-cccccccccc-dddddd";
  const auto fit = jacket::fitTitle(word, 1, MONO);
  ASSERT_EQ(fit.lines.size(), static_cast<size_t>(2));
  EXPECT_EQ(fit.lines[0], "aaaaaaaaaa-bbbbbbbbbb-");
  EXPECT_EQ(fit.lines[1], "cccccccccc-dddddd");
}

TEST(JacketType, TitleTooLongForFourLinesEndsInAnEllipsis) {
  std::string title;
  for (int i = 0; i < 40; ++i) title += "word ";
  title = jacket::tidy(title);
  const auto fit = jacket::fitTitle(title, SIZES, TITLE_WIDTH);
  EXPECT_EQ(fit.size, SIZES - 1);
  ASSERT_EQ(fit.lines.size(), static_cast<size_t>(jacket::MAX_TITLE_LINES));
  for (const auto& line : fit.lines) EXPECT_LE(TITLE_WIDTH(fit.size, line), jacket::TEXT_WIDTH) << line;
  const std::string& last = fit.lines.back();
  EXPECT_EQ(last.substr(last.size() - 3), jacket::ELLIPSIS);
  EXPECT_NE(last[last.size() - 4], ' ');
}

TEST(JacketType, CombiningMarksStayWithTheirLetter) {
  // "e" + U+0301 repeated: a cut never lands between them.
  std::string word;
  for (int i = 0; i < 40; ++i) word += "e\xCC\x81";
  const auto fit = jacket::fitTitle(word, 1, MONO);
  for (const auto& line : fit.lines) {
    ASSERT_GE(line.size(), static_cast<size_t>(2));
    const std::string body = line.back() == '-' ? line.substr(0, line.size() - 1) : line;
    EXPECT_EQ(body.size() % 3, 0u) << line;
  }
}

TEST(JacketType, AuthorIsOneLineCutBehindAnEllipsis) {
  const auto measure = [](const std::string& t) { return width(AUTHOR_FACE, t); };
  EXPECT_EQ(jacket::fitLine("Jane Austen", jacket::TEXT_WIDTH, measure), "Jane Austen");
  const std::string many =
      "Gabriel Garc\xC3\xAD"
      "a M\xC3\xA1rquez, Edith Grossman and Gregory Rabassa";
  const std::string line = jacket::fitLine(many, jacket::TEXT_WIDTH, measure);
  EXPECT_LE(measure(line), jacket::TEXT_WIDTH);
  EXPECT_EQ(line.substr(line.size() - 3), jacket::ELLIPSIS);
  EXPECT_EQ(many.compare(0, line.size() - 3, line, 0, line.size() - 3), 0);
}

TEST(JacketType, MissingTitleFallsBackToTheFileName) {
  EXPECT_EQ(jacket::shownTitle("  War and\nPeace ", "/Books/x.epub"), "War and Peace");
  EXPECT_EQ(jacket::shownTitle("", "/Books/the_old_man.epub"), "the old man");
  EXPECT_EQ(jacket::shownTitle(" \t", "notes.txt"), "notes");
  EXPECT_EQ(jacket::shownTitle("", "/Books/.epub"), ".epub");
  EXPECT_EQ(jacket::shownTitle("", ""), "");
}

TEST(JacketType, TidyCapsOnACharacterBoundary) {
  std::string longText(jacket::MAX_TEXT_BYTES - 1, 'a');
  longText += "\xC3\xA9tude";  // the cap falls inside the e acute
  const std::string tidied = jacket::tidy(longText);
  EXPECT_EQ(tidied, std::string(jacket::MAX_TEXT_BYTES - 1, 'a'));
  EXPECT_EQ(jacket::tidy("a\x01\x02  b\r\n"), "a b");
}

TEST(JacketType, AStrayNulIsSteppedOver) {
  const std::string text("a\0b", 3);
  size_t pos = 0;
  int steps = 0;
  while (pos < text.size() && steps < 10) {
    jacket::nextCodepoint(text, pos);
    ++steps;
  }
  EXPECT_EQ(pos, text.size());
  EXPECT_EQ(steps, 3);
}

TEST(JacketType, DecodesAsTheRendererDoes) {
  // Overlong forms, a surrogate and a code point past U+10FFFF read as U+FFFD,
  // as utf8NextCodepoint has the renderer draw them.
  for (const char* bad : {"\xC1\x81", "\xC0\x80", "\xE0\x80\xAF", "\xED\xA0\x80", "\xF4\x90\x80\x80"}) {
    const std::string text = bad;
    size_t pos = 0;
    EXPECT_EQ(jacket::nextCodepoint(text, pos), static_cast<uint32_t>(REPLACEMENT_GLYPH)) << text;
    EXPECT_GT(pos, 0u);
  }
  const std::string ok = "\xC3\xA9\xE2\x84\xA2";
  size_t pos = 0;
  EXPECT_EQ(jacket::nextCodepoint(ok, pos), 0xE9u);
  EXPECT_EQ(jacket::nextCodepoint(ok, pos), 0x2122u);
  EXPECT_EQ(pos, ok.size());
}

TEST(JacketType, MalformedBytesAreDroppedNotDrawnAsBoxes) {
  const auto all = [](uint32_t) { return true; };  // a face that has every character
  EXPECT_EQ(jacket::drawablePart("Ab\xC1\x81"
                                 "cd",
                                 all),
            "Abcd");  // overlong A
  EXPECT_EQ(jacket::drawablePart("Ab\xC0\x80"
                                 "cd",
                                 all),
            "Abcd");  // overlong NUL
  EXPECT_EQ(jacket::drawablePart("Ab\xED\xA0\x80"
                                 "cd",
                                 all),
            "Abcd");  // surrogate
  EXPECT_EQ(jacket::drawablePart("Ab\xF4\x90\x80\x80"
                                 "cd",
                                 all),
            "Abcd");  // past U+10FFFF
  EXPECT_EQ(jacket::drawablePart("Bad \xFF byte", all), "Bad byte");
}

TEST(JacketType, CombiningMarksBeyondTheBasicBlockStayWithTheirLetter) {
  // "e" + U+20D7 (combining right arrow above, 3 bytes): no cut between them.
  std::string word;
  for (int i = 0; i < 40; ++i) word += "e\xE2\x83\x97";
  const auto fit = jacket::fitTitle(word, 1, MONO);
  ASSERT_GE(fit.lines.size(), 2u);
  for (const auto& line : fit.lines) {
    const std::string body = line.back() == '-' ? line.substr(0, line.size() - 1) : line;
    EXPECT_EQ(body.size() % 4, 0u) << line;
  }
}

TEST(JacketType, CharactersTheFaceLacksAreDroppedWhenMostRemain) {
  const auto canDraw = [](const uint32_t cp) { return FirmwareFaces{}.canDrawTitle(cp); };
  ASSERT_FALSE(canDraw(0x2122));  // the trade mark sign
  // One symbol in a Latin title.
  EXPECT_EQ(jacket::drawablePart("Pok\xC3\xA9mon\xE2\x84\xA2 Adventures", canDraw), "Pok\xC3\xA9mon Adventures");
  EXPECT_EQ(jacket::drawablePart("Stars \xE2\x98\x85 and Stripes", canDraw), "Stars and Stripes");
  EXPECT_EQ(jacket::drawablePart("\xC3\x89l\xC3\xA9onore \xC3\x87"
                                 "a va",
                                 canDraw),
            "\xC3\x89l\xC3\xA9onore \xC3\x87"
            "a va");  // accented Latin, whole
  EXPECT_EQ(jacket::drawablePart("\xD0\x92\xD0\xBE\xD0\xB9\xD0\xBD\xD0\xB0", canDraw),
            "\xD0\x92\xD0\xBE\xD0\xB9\xD0\xBD\xD0\xB0");  // Cyrillic, whole
  // A wholly Greek or Japanese title, or one of symbols only: left off.
  EXPECT_EQ(jacket::drawablePart("\xCE\x99\xCE\xBB\xCE\xB9\xCE\xAC\xCF\x82", canDraw), "");
  EXPECT_EQ(jacket::drawablePart("\xE6\x9D\xB1\xE4\xBA\xAC", canDraw), "");
  EXPECT_EQ(jacket::drawablePart("\xE2\x84\xA2 \xE2\x98\x85", canDraw), "");
  // Half and half: exactly half set is enough, less is not.
  const std::string greek3 = "\xCE\x99\xCE\x9B\xCE\x91";
  EXPECT_EQ(jacket::drawablePart("Abc " + greek3, canDraw), "Abc");
  EXPECT_EQ(jacket::drawablePart("Ab " + greek3, canDraw), "");
  // A mark over a dropped character goes with it.
  EXPECT_EQ(jacket::drawablePart("A\xE2\x84\xA2\xCC\x81 bc", canDraw), "A bc");
}

TEST(JacketPlan, OneUndrawableCharacterKeepsTheTitleAndAuthor) {
  const auto plan = jacket::plan("Pok\xC3\xA9mon\xE2\x84\xA2 Adventures", "Jane Austen\xE2\x84\xA2", "/Books/p.epub",
                                 FirmwareFaces{});
  std::string rejoined;
  for (const auto& line : plan.titleLines) rejoined += (rejoined.empty() ? "" : " ") + line;
  EXPECT_EQ(rejoined, "Pok\xC3\xA9mon Adventures");
  EXPECT_EQ(plan.author, "Jane Austen");
  // The pattern still comes from the title as the book gives it.
  const auto expected = jacket::anchoredAt(jacket::choose(jacket::seedOf("Pok\xC3\xA9mon\xE2\x84\xA2 Adventures")),
                                           plan.layout.fieldRows);
  EXPECT_EQ(field(plan.pattern, 64), field(expected, 64));
}

TEST(JacketType, BlockSitsClearOfTheBandAndThePet) {
  const int petTop = CLOCK_BAND_FIRST_ROW - PET_ROWS * PET_SCALE;
  for (int size = 0; size < SIZES; ++size) {
    const int lineHeight = TITLE_FACES[size].data->advanceY;
    for (int lines = 1; lines <= jacket::MAX_TITLE_LINES; ++lines) {
      for (const bool author : {false, true}) {
        const auto at =
            jacket::place(lines, jacket::leading(lineHeight), lineHeight, author, AUTHOR_FACE.data->advanceY);
        const int bottom = author ? at.authorTop + AUTHOR_FACE.data->advanceY
                                  : at.titleTop + (lines - 1) * jacket::leading(lineHeight) + lineHeight;
        EXPECT_LE(bottom, petTop);
        EXPECT_EQ(bottom, jacket::TEXT_BOTTOM);
        if (author) {
          EXPECT_GE(at.authorTop, at.titleTop + (lines - 1) * jacket::leading(lineHeight) + lineHeight);
        }
        EXPECT_GE(at.titleTop, at.fieldRows + jacket::RULE_GAP + jacket::RULE_ROWS);
        EXPECT_GE(at.fieldRows, 120) << "size " << size << " lines " << lines;
      }
    }
  }
}

TEST(JacketType, NoTitleAndNoAuthorIsThePatternAlone) {
  EXPECT_EQ(jacket::place(0, 0, 0, false, 0).fieldRows, jacket::HEIGHT);
  const auto authorOnly = jacket::place(0, 0, 0, true, 40);
  EXPECT_EQ(authorOnly.authorTop, jacket::TEXT_BOTTOM - 40);
  EXPECT_EQ(authorOnly.fieldRows, authorOnly.authorTop - jacket::RULE_TO_TITLE - jacket::RULE_ROWS - jacket::RULE_GAP);
  EXPECT_TRUE(jacket::fitTitle("", SIZES, TITLE_WIDTH).lines.empty());
}

TEST(JacketPlan, BookWithTitleAndAuthor) {
  const auto plan = jacket::plan("The Remains of the Day", "Kazuo Ishiguro", "/Books/r.epub", FirmwareFaces{});
  EXPECT_EQ(plan.titleSize, 0);
  EXPECT_EQ(plan.titleLines, (std::vector<std::string>{"The Remains of", "the Day"}));
  EXPECT_EQ(plan.author, "Kazuo Ishiguro");
  EXPECT_EQ(plan.authorSize, 0);
  EXPECT_EQ(plan.titleLeading, jacket::leading(jacket_host::TITLE_DATA[0]->advanceY));
  EXPECT_EQ(plan.layout.authorTop + jacket_host::AUTHOR_DATA[0]->advanceY, jacket::TEXT_BOTTOM);
  const auto expected =
      jacket::anchoredAt(jacket::choose(jacket::seedOf("The Remains of the Day")), plan.layout.fieldRows);
  EXPECT_EQ(field(plan.pattern, 100), field(expected, 100));
  // The same book, the same jacket.
  const auto again = jacket::plan("The Remains of the Day", "Kazuo Ishiguro", "/Books/r.epub", FirmwareFaces{});
  EXPECT_EQ(again.titleLines, plan.titleLines);
  EXPECT_EQ(again.layout.fieldRows, plan.layout.fieldRows);
  EXPECT_EQ(field(again.pattern, 100), field(plan.pattern, 100));
}

TEST(JacketPlan, MissingAuthorAndTitleFromTheFileName) {
  const auto plan = jacket::plan("", "  ", "/Books/notes_from_the_field.epub", FirmwareFaces{});
  EXPECT_TRUE(plan.author.empty());
  ASSERT_FALSE(plan.titleLines.empty());
  EXPECT_EQ(plan.titleLines.front().rfind("notes", 0), 0u);
  const int lineHeight = jacket_host::TITLE_DATA[0]->advanceY;
  EXPECT_EQ(plan.layout.titleTop + (static_cast<int>(plan.titleLines.size()) - 1) * plan.titleLeading + lineHeight,
            jacket::TEXT_BOTTOM);
}

TEST(JacketPlan, AuthorStepsDownAFaceToFitWhole) {
  const std::string author =
      "Gabriel Garc\xC3\xAD"
      "a M\xC3\xA1rquez";
  ASSERT_GT(width(AUTHOR_FACES[0], author), jacket::TEXT_WIDTH);
  const auto plan = jacket::plan("Cien a\xC3\xB1os de soledad", author, "/Books/c.epub", FirmwareFaces{});
  EXPECT_EQ(plan.authorSize, 1);
  EXPECT_EQ(plan.author, author);
}

TEST(JacketPlan, ScriptTheFacesLackIsLeftOffAndThePatternStays) {
  const std::string title = "\xE1\xBC\xB8\xCE\xBB\xE1\xBD\xB7\xCE\xB1\xCF\x82";  // Greek
  const auto plan =
      jacket::plan(title, "\xE1\xBD\x9D\xCE\xBC\xCE\xB7\xCF\x81\xCE\xBF\xCF\x82", "/Books/i.epub", FirmwareFaces{});
  EXPECT_TRUE(plan.titleLines.empty());
  EXPECT_TRUE(plan.author.empty());
  EXPECT_EQ(plan.layout.fieldRows, jacket::HEIGHT);
  const auto expected = jacket::anchoredAt(jacket::choose(jacket::seedOf(title)), jacket::HEIGHT);
  EXPECT_EQ(field(plan.pattern, jacket::HEIGHT), field(expected, jacket::HEIGHT));
  // A Greek title with a Latin author keeps the author under the rule.
  const auto mixed = jacket::plan(title, "Homer", "/Books/i.epub", FirmwareFaces{});
  EXPECT_TRUE(mixed.titleLines.empty());
  EXPECT_EQ(mixed.author, "Homer");
  EXPECT_LT(mixed.layout.fieldRows, jacket::HEIGHT);
}

namespace {
// The firmware faces, counting the measures plan() asks for and the bytes
// they cover: each measure walks its text's glyphs under the render lock.
struct CountingFaces : jacket_host::Faces {
  mutable long measures = 0;
  mutable long bytes = 0;
  int titleWidth(const int size, const std::string& text) const {
    ++measures;
    bytes += static_cast<long>(text.size());
    return Faces::titleWidth(size, text);
  }
  int authorWidth(const int size, const std::string& text) const {
    ++measures;
    bytes += static_cast<long>(text.size());
    return Faces::authorWidth(size, text);
  }
};
}  // namespace

// The bound on measuring: a wrap measures each word once, each character at
// most once inside its own line (the widest prefix that fits), each hyphen once
// (the walk to the last own hyphen that fits), plus a few per line. fitTitle
// runs at most 2 x 3 + 1 wraps and gives up early on most; in practice a title
// whose every word must break costs about 4.5 measures a byte. The test holds
// title and author together to MAX_MEASURES_PER_BYTE.
constexpr long MAX_MEASURES_PER_BYTE = 6;
constexpr long MAX_MEASURED_BYTES_PER_BYTE = 128;

TEST(JacketPlan, MeasuringStaysLinearInTheTitle) {
  // Titles of jacket::MAX_TEXT_BYTES built to make the line breaking work
  // hardest: hyphens everywhere, one endless word, single letters, narrow
  // and wide glyphs.
  const size_t n = jacket::MAX_TEXT_BYTES;
  std::vector<std::string> titles;
  for (const char* unit : {"a-", "i-", "m", "i", "a ", "i ", "Wm-Wm-Wm ", "ii-iiiiii-"}) {
    std::string title;
    while (title.size() < n) title += unit;
    titles.push_back(jacket::tidy(title));
  }
  for (const std::string& title : titles) {
    CountingFaces faces;
    const auto plan = jacket::plan(title, title, "/Books/x.epub", faces);
    EXPECT_FALSE(plan.titleLines.empty());
    const long bytes = static_cast<long>(title.size());
    EXPECT_LE(faces.measures, MAX_MEASURES_PER_BYTE * bytes) << title;
    EXPECT_LE(faces.bytes, MAX_MEASURED_BYTES_PER_BYTE * bytes) << title;
  }
}

namespace {
uint32_t fnv(uint32_t h, const void* data, const size_t size) {
  const auto* bytes = static_cast<const uint8_t*>(data);
  for (size_t i = 0; i < size; ++i) h = (h ^ bytes[i]) * 16777619u;
  return h;
}
uint32_t fnv(const uint32_t h, const int value) { return fnv(h, &value, sizeof(value)); }
uint32_t fnv(const uint32_t h, const std::string& text) { return fnv(fnv(h, text.data(), text.size()), 0); }

// Every art row of the planned jacket.
uint32_t artChecksum(const jacket::Plan& plan) {
  uint32_t h = 2166136261u;
  uint8_t row[jacket::ROW_BYTES];
  for (int y = 0; y < jacket::HEIGHT; ++y) {
    if (jacket::artRow(plan.pattern, plan.layout.fieldRows, y, row)) h = fnv(h, row, sizeof(row));
  }
  return h;
}

// The type as planned: faces, line breaks and line tops.
uint32_t typeChecksum(const jacket::Plan& plan) {
  uint32_t h = fnv(2166136261u, plan.titleSize);
  h = fnv(h, plan.titleLeading);
  for (const auto& line : plan.titleLines) h = fnv(h, line);
  h = fnv(fnv(fnv(h, plan.authorSize), plan.author), plan.layout.fieldRows);
  return fnv(fnv(h, plan.layout.titleTop), plan.layout.authorTop);
}
}  // namespace

TEST(JacketPlan, CachedJacketsMatchTheDesignNumber) {
  // Jackets are cached under jacket::DESIGN. A change that alters any of these
  // changes what a cached jacket should look like.
  struct Pinned {
    const char* title;
    const char* author;
    uint32_t art;
    uint32_t type;
  };
  const Pinned pinned[] = {
      {"Emma", "Jane Austen", 0x34303B12u, 0xD5BDF2FEu},
      {"Heart of Darkness", "Joseph Conrad", 0xB788E67Bu, 0x41B6DB7Cu},
      {"The Curious Incident of the Dog in the Night-Time", "Mark Haddon", 0xACC940F8u, 0x129AE88Eu},
  };
  // And every look choose() makes, by family, size and form, in a short field.
  constexpr uint32_t PINNED_LOOKS = 0x3E6D86BCu;
  constexpr char BUMP[] = "the jacket design changed: bump jacket::DESIGN and update this checksum";
  EXPECT_EQ(jacket::DESIGN, 1) << "update the checksums below for the new design";
  for (const auto& p : pinned) {
    const auto plan = jacket::plan(p.title, p.author, "/Books/x.epub", FirmwareFaces{});
    EXPECT_EQ(artChecksum(plan), p.art) << p.title << " art rows: " << BUMP;
    EXPECT_EQ(typeChecksum(plan), p.type) << p.title << " type layout: " << BUMP;
  }
  std::map<std::tuple<int, int, int, int, bool, bool>, jacket::Pattern> looks;
  for (uint32_t seed = 0; seed < 20000; ++seed) {
    const auto look = jacket::choose(jacket::mix(seed));
    looks.emplace(
        std::make_tuple(static_cast<int>(look.family), look.period, look.ink, look.variant, look.flip, look.inverse),
        look);
  }
  uint32_t h = fnv(2166136261u, static_cast<int>(looks.size()));
  jacket::Plan plan;
  plan.layout.fieldRows = 96;
  for (const auto& [key, look] : looks) {
    plan.pattern = jacket::anchoredAt(look, plan.layout.fieldRows);
    h = fnv(h, artChecksum(plan));
  }
  EXPECT_EQ(h, PINNED_LOOKS) << "pattern looks: " << BUMP;
}
