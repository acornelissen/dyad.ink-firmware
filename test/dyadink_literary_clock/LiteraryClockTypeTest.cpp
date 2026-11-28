// dip-q1f.39: how the literary clock's pack tool sets its pages, and the pack
// it builds, read back with the firmware's own check.
#include <gtest/gtest.h>

#include <fstream>
#include <set>
#include <string>
#include <vector>

#include "LiteraryClockDraw.h"
#include "dyadink/LiteraryClock.h"
#include "pet.h"

namespace {
using literary_type::Record;
using literary_type::Style;
using literary_type::timeInWords;

std::string said(const int h, const int m) {
  const auto w = timeInWords(h * 60 + m);
  return w.part.empty() ? w.time : w.time + " " + w.part;
}

// Every character 10 px, a line 20.
struct FakeMeasure {
  int advance(Style, int, const std::string& text) const { return 10 * static_cast<int>(text.size()); }
  int lineHeight(int) const { return 20; }
};

Record record(const std::string& passage) { return Record{600, passage, "A Book", "An Author", "test"}; }

bool white(const literary_draw::Image& image, const int firstRow, const int lastRow) {
  for (int y = firstRow; y < lastRow; ++y) {
    for (int x = 0; x < literary_draw::WIDTH; ++x) {
      if (image[y * literary_draw::WIDTH + x]) return false;
    }
  }
  return true;
}
}  // namespace

static_assert(colophon::PET_STRIP == PET_HEIGHT, "the pages leave the pet's rows free");
static_assert(literary_type::BOTTOM + PET_HEIGHT <= CLOCK_BAND_FIRST_ROW, "the pet stands on the band under the text");

TEST(LiteraryClockWords, Examples) {
  EXPECT_EQ(said(0, 0), "Midnight");
  EXPECT_EQ(said(12, 0), "Noon");
  EXPECT_EQ(said(10, 0),
            "Ten o\xE2\x80\x99"
            "clock in the morning");
  EXPECT_EQ(said(22, 15), "A quarter past ten at night");
  EXPECT_EQ(said(10, 20), "Twenty past ten in the morning");
  EXPECT_EQ(said(10, 30), "Half past ten in the morning");
  EXPECT_EQ(said(10, 35), "Twenty-five to eleven in the morning");
  EXPECT_EQ(said(10, 45), "A quarter to eleven in the morning");
  EXPECT_EQ(said(11, 50), "Ten to noon");
  EXPECT_EQ(said(12, 5), "Five past noon");
  EXPECT_EQ(said(23, 45), "A quarter to midnight");
  EXPECT_EQ(said(0, 15), "A quarter past midnight");
  EXPECT_EQ(said(0, 40), "Twenty to one in the morning");
  EXPECT_EQ(said(17, 45), "A quarter to six in the evening");
  EXPECT_EQ(said(15, 0),
            "Three o\xE2\x80\x99"
            "clock in the afternoon");
  EXPECT_EQ(said(20, 45), "A quarter to nine at night");
  EXPECT_EQ(said(10, 1), "One minute past ten in the morning");
  EXPECT_EQ(said(10, 7), "Seven minutes past ten in the morning");
  EXPECT_EQ(said(10, 59), "One minute to eleven in the morning");
  EXPECT_EQ(said(10, 33), "Twenty-seven minutes to eleven in the morning");
}

TEST(LiteraryClockWords, EverySlotOfAQuarterAndFiveMinuteStepIsDistinctAndWhole) {
  for (const int step : {15, 5}) {
    std::set<std::string> seen;
    for (int minute = 0; minute < 1440; minute += step) {
      const auto w = timeInWords(minute);
      const std::string all = w.time + "|" + w.part;
      EXPECT_TRUE(seen.insert(all).second) << all;
      ASSERT_FALSE(w.time.empty());
      EXPECT_TRUE(std::isupper(static_cast<unsigned char>(w.time[0]))) << w.time;
      EXPECT_EQ(w.time.find("minute"), std::string::npos) << w.time;  // five-minute times are bare
      EXPECT_EQ(w.time.find("  "), std::string::npos) << w.time;
      EXPECT_NE(w.time.back(), ' ') << w.time;
    }
    EXPECT_EQ(seen.size(), 1440u / step);
  }
}

TEST(LiteraryClockWords, EveryMinuteFitsItsPage) {
  const literary_draw::Measure m;
  for (int minute = 0; minute < 1440; ++minute) {
    const auto l = literary_type::wordsLayout(timeInWords(minute), m);
    EXPECT_TRUE(l.fits) << minute;
    EXPECT_LE(l.time.size(), 3u) << minute;
  }
}

TEST(LiteraryClockSource, ParsesARecord) {
  Record r;
  std::string error;
  ASSERT_TRUE(literary_type::parseLine(
      " 22:15 | It was {a quarter past ten} at night. | Some Book | Some One | https://example.org/1 ", r, error))
      << error;
  EXPECT_EQ(r.minute, 22 * 60 + 15);
  EXPECT_EQ(r.passage, "It was {a quarter past ten} at night.");
  EXPECT_EQ(r.title, "Some Book");
  EXPECT_EQ(r.author, "Some One");
  EXPECT_EQ(r.source, "https://example.org/1");
  EXPECT_TRUE(r.translator.empty());
}

TEST(LiteraryClockSource, ATranslatorIsKeptAndNotDrawn) {
  Record r;
  std::string error;
  ASSERT_TRUE(literary_type::parseLine("10:00 | It was {ten o'clock}. | Book | Author | src | A Translator", r, error))
      << error;
  EXPECT_EQ(r.translator, "A Translator");
  Record plain = r;
  plain.translator.clear();
  EXPECT_EQ(literary_draw::passagePage(r), literary_draw::passagePage(plain));
}

TEST(LiteraryClockSource, BlankAndCommentLinesHoldNone) {
  Record r;
  std::string error;
  EXPECT_FALSE(literary_type::parseLine("", r, error));
  EXPECT_TRUE(error.empty());
  EXPECT_FALSE(literary_type::parseLine("   # 10:00 | a {b} | c | d | e", r, error));
  EXPECT_TRUE(error.empty());
}

TEST(LiteraryClockSource, WrongLinesSayWhy) {
  const char* const BAD[] = {
      "10:00 | It was {ten} | Book | Author",                    // four fields
      "10:00 | It was {ten} | Book | Author | src | tr | more",  // seven
      "10:00 | It was {ten} | Book | Author | src | ",           // an empty translator
      "1:00 | It was {one} | Book | Author | src",               // not HH:MM
      "24:00 | It was {midnight} | Book | Author | src",         // hour
      "10:60 | It was {ten} | Book | Author | src",              // minute
      "10:00 | It was ten | Book | Author | src",                // no phrase
      "10:00 | It was {} | Book | Author | src",                 // empty phrase
      "10:00 | It was {ten} or {eleven} | Book | Author | src",  // two
      "10:00 | It was }ten{ | Book | Author | src",              // backwards
      "10:00 | It was {ten | Book | Author | src",               // unclosed
      "10:00 | It was {ten} | | Author | src",                   // no title
      "10:00 | It was {ten} | Book | Author | ",                 // no source
  };
  for (const char* line : BAD) {
    Record r;
    std::string error;
    EXPECT_FALSE(literary_type::parseLine(line, r, error)) << line;
    EXPECT_FALSE(error.empty()) << line;
  }
}

TEST(LiteraryClockType, BracesSetTheTimeInBold) {
  const auto ws = literary_type::words("At {half past ten}, she left.", Style::REGULAR, true);
  ASSERT_EQ(ws.size(), 6u);  // At, half, past, "ten,", she, left.
  EXPECT_EQ(ws[0].front().style, Style::REGULAR);
  EXPECT_EQ(ws[1].front().text, "half");
  EXPECT_EQ(ws[1].front().style, Style::BOLD);
  EXPECT_EQ(ws[2].front().style, Style::BOLD);
  ASSERT_EQ(ws[3].size(), 2u);  // "ten" bold, "," regular, one word
  EXPECT_EQ(ws[3][0].text, "ten");
  EXPECT_EQ(ws[3][0].style, Style::BOLD);
  EXPECT_EQ(ws[3][1].text, ",");
  EXPECT_EQ(ws[3][1].style, Style::REGULAR);
  EXPECT_EQ(ws[4].front().style, Style::REGULAR);
  EXPECT_EQ(ws[5].front().style, Style::REGULAR);
}

TEST(LiteraryClockType, WrapsGreedily) {
  std::vector<literary_type::Line> lines;
  ASSERT_TRUE(literary_type::wrap(literary_type::words("aa bb cc dd", Style::REGULAR), 12, 50, FakeMeasure{}, lines));
  ASSERT_EQ(lines.size(), 2u);  // "aa bb" is 50
  EXPECT_EQ(lines[0].size(), 2u);
  EXPECT_FALSE(literary_type::wrap(literary_type::words("abcdef", Style::REGULAR), 12, 50, FakeMeasure{}, lines));
}

TEST(LiteraryClockType, LargestSizeThatFits) {
  const literary_draw::Measure m;
  const auto shortOne = literary_type::layout(record("It was {ten o'clock}."), m);
  ASSERT_TRUE(shortOne.fits);
  EXPECT_EQ(shortOne.size, 18);
  std::string longer = "It was {ten o'clock}";
  while (literary_type::layout(record(longer + "."), m).size == 18) longer += " and the rain went on";
  const auto smaller = literary_type::layout(record(longer + "."), m);
  EXPECT_TRUE(smaller.fits);
  EXPECT_LT(smaller.size, 18);
  EXPECT_LE(smaller.height, literary_type::ROOM);
  std::string tooLong = longer;
  for (int i = 0; i < 40; ++i) tooLong += " and the rain went on";
  EXPECT_FALSE(literary_type::layout(record(tooLong + "."), m).fits);
}

TEST(LiteraryClockPages, LeaveThePetsRowsAndTheBandWhite) {
  for (int minute = 0; minute < 1440; minute += 5) {
    const auto page = literary_draw::wordsPage(minute);
    EXPECT_FALSE(white(page, 0, literary_type::BOTTOM)) << minute;
    EXPECT_TRUE(white(page, literary_type::BOTTOM, literary_draw::HEIGHT)) << minute;
  }
  std::string text = "It was {a quarter past ten}";
  while (literary_type::layout(record(text + "."), literary_draw::Measure{}).fits) {
    const auto page = literary_draw::passagePage(record(text + "."));
    ASSERT_FALSE(page.empty());
    EXPECT_TRUE(white(page, literary_type::BOTTOM, literary_draw::HEIGHT)) << text.size();
    EXPECT_TRUE(white(page, 0, literary_type::TOP)) << text.size();
    text += " and nobody came";
  }
}

TEST(LiteraryClockPack, BuiltPackPassesTheFirmwaresCheck) {
  const std::vector<Record> records = {
      Record{10 * 60, "It was {ten o'clock}.", "A", "B", "s"},
      Record{10 * 60 + 5, "It was {five past ten}.", "A", "B", "s"},  // not a quarter's start
      Record{10 * 60, "Again {ten}.", "C", "D", "s"},                 // the slot is taken
  };
  for (const uint16_t step : {15, 30}) {
    std::vector<literary_draw::Slot> slots;
    std::vector<std::string> notes;
    const auto pack = literary_draw::pack(records, step, slots, notes);
    literary_clock::Header h;
    ASSERT_TRUE(literary_clock::read(pack.data(), pack.size(), pack.size(), cover_frame::FRAME_BYTES, h)) << step;
    EXPECT_EQ(h.step, step);
    EXPECT_EQ(h.slots, 1440 / step);
    EXPECT_EQ(slots[600 / step].record, 0);
    EXPECT_EQ(notes.size(), 2u);
    // Every frame's band and pet rows are white (1 bits), so the band and
    // the pet draw over nothing.
    for (uint32_t s = 0; s < h.slots; ++s) {
      const uint8_t* rows = pack.data() + literary_clock::frameOffset(h, s);
      for (int y = literary_type::BOTTOM; y < cover_frame::HEIGHT; ++y) {
        for (int b = 0; b < cover_frame::ROW_BYTES; ++b) ASSERT_EQ(rows[y * cover_frame::ROW_BYTES + b], 0xFF);
      }
    }
  }
}

TEST(LiteraryClockPack, ShippedPassagesAllParseAndFit) {
  std::ifstream in(LITERARY_CLOCK_PASSAGES);
  ASSERT_TRUE(in) << LITERARY_CLOCK_PASSAGES;
  std::string line;
  int number = 0;
  std::vector<Record> records;
  while (std::getline(in, line)) {
    ++number;
    Record r;
    std::string error;
    if (literary_type::parseLine(line, r, error)) {
      records.push_back(r);
    } else {
      EXPECT_TRUE(error.empty()) << "line " << number << ": " << error;
    }
  }
  std::vector<literary_draw::Slot> slots;
  std::vector<std::string> notes;
  const auto pack = literary_draw::pack(records, 15, slots, notes);
  for (const auto& note : notes) ADD_FAILURE() << note;  // every shipped passage is on a quarter hour
  literary_clock::Header h;
  EXPECT_TRUE(literary_clock::read(pack.data(), pack.size(), pack.size(), cover_frame::FRAME_BYTES, h));
}
