// dip-q1f.33: a finished book leaves its colophon on the cover display.
#include <EpdFont.h>
#include <builtinFonts/notosans_12_regular.h>
#include <builtinFonts/notosans_14_bold.h>
#include <builtinFonts/notosans_14_regular.h>
#include <builtinFonts/notosans_18_bold.h>
#include <builtinFonts/notosans_18_regular.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <string>

#include "clock_band.h"
#include "dyadink/Colophon.h"
#include "dyadink/CoverFrame.h"
#include "pet.h"

namespace {
// english.yaml's wording.
const colophon::Words WORDS{"Finished", "%d h %02d", "%d min", "%s in one day", "%s over %d days"};

const int32_t NOV_19 = reading_log::dayNumber(2026, 11, 19);
const int32_t NOV_27 = reading_log::dayNumber(2026, 11, 27);

constexpr uint32_t MINUTE_MS = 60 * 1000;

// A book opened for the first time on `start`, read for `minutes` in turns of
// a minute, and finished on `finish`.
colophon::Record finishedBook(const int32_t start, const uint32_t minutes, const int32_t finish) {
  colophon::Record r = colophon::begun(true, start);
  for (uint32_t i = 0; i < minutes; ++i) colophon::add(r, MINUTE_MS);
  colophon::finish(r, finish);
  return r;
}

// Left at `p` as the reader closes, then as the cover reads it.
bool dueAfterLeaving(colophon::Record r, const colophon::Place p) {
  colophon::leftAt(r, p);
  return colophon::valid(r) && colophon::cardDue(r);
}
}  // namespace

static_assert(colophon::PET_STRIP == PET_HEIGHT, "the card leaves the pet's rows free");

// The record.

TEST(Colophon, ANewBookStartsOnTheDayItIsFirstOpened) {
  const auto r = colophon::begun(true, NOV_19);
  EXPECT_EQ(r.startDay, NOV_19);
  EXPECT_TRUE(r.flags & colophon::WHOLE_BOOK);
  EXPECT_FALSE(colophon::cardDue(r));
  EXPECT_TRUE(colophon::valid(r));
}

TEST(Colophon, TheStartDayIsSetOnce) {
  auto r = colophon::begun(true, NOV_19);
  colophon::add(r, MINUTE_MS);
  colophon::finish(r, NOV_27);
  colophon::leftAt(r, colophon::Place::ELSEWHERE);
  EXPECT_EQ(r.startDay, NOV_19);
}

TEST(Colophon, ABookBegunBeforeTheRecordHasNoStart) {
  const auto r = colophon::begun(false, NOV_19);
  EXPECT_EQ(r.startDay, colophon::NO_DAY);
  EXPECT_FALSE(r.flags & colophon::WHOLE_BOOK);
  EXPECT_TRUE(colophon::valid(r));
}

TEST(Colophon, AClockFarOutIsNoClock) {
  EXPECT_EQ(colophon::begun(true, colophon::LAST_DAY + 1).startDay, colophon::NO_DAY);
  auto r = colophon::begun(true, NOV_19);
  colophon::finish(r, colophon::LAST_DAY + 100);
  EXPECT_EQ(r.finishedDay, colophon::NO_DAY);
  EXPECT_TRUE(colophon::valid(r));
}

TEST(Colophon, TimeAddsUpAcrossSessionsAndDays) {
  auto r = colophon::begun(true, NOV_19);
  colophon::add(r, 90 * 1000);
  colophon::add(r, 30 * 1000);
  colophon::Record again = r;  // saved as the reader closes, loaded another day
  colophon::add(again, 2 * MINUTE_MS);
  EXPECT_EQ(again.seconds, 240u);
}

TEST(Colophon, TimeIsCountedAsThePetsCardCountsIt) {
  colophon::Record r = colophon::begun(true, NOV_19);
  pet_stats::Stats s;
  for (const uint32_t ms : {1499u, 1500u, 400u, 45u * MINUTE_MS}) {  // rounded; a long gap capped
    colophon::add(r, ms);
    pet_stats::add(s, 0, NOV_19, 10, ms, 1, 0);
  }
  EXPECT_EQ(r.seconds, s.seconds);
}

TEST(Colophon, TimeStopsAtItsLimit) {
  colophon::Record r = colophon::begun(true, NOV_19);
  r.seconds = UINT32_MAX - 10;
  colophon::add(r, MINUTE_MS);
  EXPECT_EQ(r.seconds, UINT32_MAX);
}

TEST(Colophon, ReachingTheEndFinishesTheBookOnThatDay) {
  auto r = colophon::begun(true, NOV_19);
  colophon::finish(r, NOV_27);
  EXPECT_TRUE(r.flags & colophon::FINISHED);
  EXPECT_EQ(r.finishedDay, NOV_27);
  EXPECT_TRUE(colophon::valid(r));
}

TEST(Colophon, AFinishedBookCountsNoMoreTime) {
  auto r = finishedBook(NOV_19, 372, NOV_27);
  colophon::leftAt(r, colophon::Place::ELSEWHERE);  // back to re-read
  for (int i = 0; i < 30; ++i) colophon::add(r, MINUTE_MS);
  EXPECT_EQ(r.seconds, 372u * 60);
}

TEST(Colophon, ReadingAgainKeepsTheDayItWasFinished) {
  auto r = finishedBook(NOV_19, 10, NOV_27);
  colophon::leftAt(r, colophon::Place::ELSEWHERE);
  colophon::finish(r, NOV_27 + 30);  // the end again, a month later
  EXPECT_EQ(r.finishedDay, NOV_27);
  EXPECT_TRUE(dueAfterLeaving(r, colophon::Place::END));
}

TEST(Colophon, AStartAfterTheFinishIsDropped) {
  // The clock was wrong when the book was first opened.
  auto r = colophon::begun(true, NOV_27 + 400);
  colophon::finish(r, NOV_27);
  EXPECT_EQ(r.startDay, colophon::NO_DAY);
  EXPECT_TRUE(colophon::valid(r));
  EXPECT_EQ(colophon::daysTaken(r), 0);
}

// Where the reader leaves the book.

TEST(Colophon, TheCardIsDueWhereTheReaderLeavesAFinishedBookAtItsEnd) {
  const auto r = finishedBook(NOV_19, 10, NOV_27);
  EXPECT_TRUE(dueAfterLeaving(r, colophon::Place::END));        // on the end-of-book screen
  EXPECT_TRUE(dueAfterLeaving(r, colophon::Place::LAST_PAGE));  // Back from it, or reopened after it
  EXPECT_FALSE(dueAfterLeaving(r, colophon::Place::ELSEWHERE));
}

TEST(Colophon, NoCardForABookNotFinished) {
  const auto r = colophon::begun(true, NOV_19);
  EXPECT_FALSE(dueAfterLeaving(r, colophon::Place::LAST_PAGE));  // the last page, the end screen never seen
}

TEST(Colophon, ReopenedAndClosedWithoutMovingKeepsTheCard) {
  auto r = finishedBook(NOV_19, 10, NOV_27);
  colophon::leftAt(r, colophon::Place::END);
  colophon::Record reopened = r;  // a reopen lands on the last page
  colophon::leftAt(reopened, colophon::Place::LAST_PAGE);
  EXPECT_TRUE(colophon::cardDue(reopened));
  colophon::leftAt(reopened, colophon::Place::ELSEWHERE);  // went back to re-read
  EXPECT_FALSE(colophon::cardDue(reopened));
}

TEST(Colophon, WithNoPageLaidOutTheLastDecisionStands) {
  auto r = finishedBook(NOV_19, 10, NOV_27);
  colophon::leftAt(r, colophon::Place::END);
  EXPECT_TRUE(dueAfterLeaving(r, colophon::Place::NOT_KNOWN));
  colophon::leftAt(r, colophon::Place::ELSEWHERE);
  EXPECT_FALSE(dueAfterLeaving(r, colophon::Place::NOT_KNOWN));
}

TEST(Colophon, ThePlaceIsTheEndScreenOrWhereTheNextTurnOpensIt) {
  using colophon::Place;
  EXPECT_EQ(colophon::place(true, false, false, false), Place::END);
  EXPECT_EQ(colophon::place(false, true, true, true), Place::LAST_PAGE);
  EXPECT_EQ(colophon::place(false, true, true, false), Place::ELSEWHERE);  // earlier in the last chapter
  EXPECT_EQ(colophon::place(false, false, true, true), Place::ELSEWHERE);  // another chapter's last page
  EXPECT_EQ(colophon::place(false, false, false, false), Place::ELSEWHERE);
  EXPECT_EQ(colophon::place(false, true, false, false), Place::NOT_KNOWN);  // the last chapter, released
}

// The whole book, or part of it.

TEST(Colophon, ReadWithTheSettingOffTheTimeIsPartial) {
  auto r = colophon::begun(true, NOV_19);
  colophon::add(r, 10 * MINUTE_MS);
  EXPECT_TRUE(colophon::partial(r));
  EXPECT_FALSE(r.flags & colophon::WHOLE_BOOK);
  EXPECT_EQ(r.startDay, colophon::NO_DAY);
  EXPECT_TRUE(colophon::valid(r));
  EXPECT_FALSE(colophon::partial(r));  // once
}

TEST(Colophon, AFinishedBookKeepsItsFigures) {
  auto r = finishedBook(NOV_19, 372, NOV_27);
  EXPECT_FALSE(colophon::partial(r));  // a session with the setting off
  EXPECT_EQ(colophon::figuresLine(r, WORDS), "6 h 12 over 9 days");
}

TEST(Colophon, OpenedWithTheSettingOffNoCardIsDue) {
  // The reader may leave the book mid-chapter while the setting is off.
  auto r = finishedBook(NOV_19, 372, NOV_27);
  colophon::leftAt(r, colophon::Place::END);
  EXPECT_TRUE(colophon::unwatched(r));
  EXPECT_FALSE(colophon::cardDue(r));
  EXPECT_EQ(colophon::figuresLine(r, WORDS), "6 h 12 over 9 days");  // a finished book keeps them
  EXPECT_TRUE(colophon::valid(r));
  EXPECT_FALSE(colophon::unwatched(r));  // nothing more to change: no save
}

TEST(Colophon, OpenedWithTheSettingOffAnUnfinishedBookIsPartial) {
  auto r = colophon::begun(true, NOV_19);
  colophon::add(r, 10 * MINUTE_MS);
  EXPECT_TRUE(colophon::unwatched(r));
  EXPECT_FALSE(r.flags & colophon::WHOLE_BOOK);
  EXPECT_TRUE(colophon::valid(r));
  EXPECT_FALSE(colophon::unwatched(r));
  colophon::Record begunBefore = colophon::begun(false, NOV_19);
  EXPECT_FALSE(colophon::unwatched(begunBefore));  // nothing to change
}

TEST(Colophon, ABookBegunBeforeTheRecordShowsOnlyTheDate) {
  colophon::Record r = colophon::begun(false, NOV_19);
  colophon::add(r, 30 * MINUTE_MS);  // only the part read since
  colophon::finish(r, NOV_27);
  EXPECT_EQ(colophon::figuresLine(r, WORDS), "");
  const auto c = colophon::card(r, "T", "", WORDS);
  EXPECT_EQ(c.date, "27 November 2026");
  EXPECT_EQ(c.time, "");
}

// Loading.

TEST(Colophon, NoneOnTheCardStartsOne) {
  const auto o = colophon::opened(colophon::Stored::NONE, colophon::Record{}, true, NOV_19);
  EXPECT_TRUE(o.kept);
  EXPECT_EQ(o.record, colophon::begun(true, NOV_19));
}

TEST(Colophon, ATornRecordStartsAgainWithoutTheWholeBook) {
  // A record was begun, so this is no first opening, whatever the saved place.
  const auto o = colophon::opened(colophon::Stored::TORN, colophon::Record{}, true, NOV_19);
  EXPECT_TRUE(o.kept);
  EXPECT_EQ(o.record, colophon::begun(false, NOV_19));
}

TEST(Colophon, ARecordThereGoesOn) {
  const auto saved = finishedBook(NOV_19, 372, NOV_27);
  const auto o = colophon::opened(colophon::Stored::FOUND, saved, false, NOV_27 + 3);
  EXPECT_TRUE(o.kept);
  EXPECT_EQ(o.record, saved);
}

TEST(Colophon, ARecordThatFailsItsCheckIsLeftAlone) {
  colophon::Record bad = finishedBook(NOV_19, 372, NOV_27);
  bad.flags |= 0x80;
  const auto o = colophon::opened(colophon::Stored::FOUND, bad, true, NOV_27);
  EXPECT_FALSE(o.kept);
  EXPECT_FALSE(colophon::cardDue(o.record));
  EXPECT_FALSE(colophon::opened(colophon::Stored::UNREADABLE, colophon::Record{}, true, NOV_27).kept);
}

TEST(Colophon, ARecordThatDoesNotCheckOutIsNotTrusted) {
  const auto broken = [](auto change) {
    colophon::Record r = finishedBook(NOV_19, 10, NOV_27);
    colophon::leftAt(r, colophon::Place::END);
    change(r);
    return !colophon::valid(r);
  };
  EXPECT_TRUE(broken([](colophon::Record& r) { r.flags |= 0x100; }));
  EXPECT_TRUE(broken([](colophon::Record& r) { r.startDay = -5; }));
  EXPECT_TRUE(broken([](colophon::Record& r) { r.startDay = NOV_27 + 1; }));  // begun after it was finished
  EXPECT_TRUE(broken([](colophon::Record& r) { r.finishedDay = colophon::LAST_DAY + 1; }));
  EXPECT_TRUE(broken([](colophon::Record& r) { r.flags &= ~colophon::FINISHED; }));    // a date and card, no finish
  EXPECT_TRUE(broken([](colophon::Record& r) { r.flags &= ~colophon::WHOLE_BOOK; }));  // a start, not whole
  EXPECT_FALSE(broken([](colophon::Record&) {}));
  colophon::Record unfinished = colophon::begun(true, NOV_19);
  unfinished.startDay = colophon::LAST_DAY + 1;  // a clock far out, with no finish to compare
  EXPECT_FALSE(colophon::valid(unfinished));
}

// The figures.

TEST(Colophon, DaysAreCountedFromTheFirstOpeningToTheFinish) {
  EXPECT_EQ(colophon::daysTaken(finishedBook(NOV_19, 10, NOV_27)), 9);
  EXPECT_EQ(colophon::daysTaken(finishedBook(NOV_27, 10, NOV_27)), 1);
  EXPECT_EQ(colophon::daysTaken(colophon::begun(true, NOV_19)), 0);  // not finished
}

TEST(Colophon, NoDaysWithoutAClockAtEitherEnd) {
  EXPECT_EQ(colophon::daysTaken(finishedBook(colophon::NO_DAY, 10, NOV_27)), 0);
  EXPECT_EQ(colophon::daysTaken(finishedBook(NOV_19, 10, colophon::NO_DAY)), 0);
}

TEST(Colophon, TheDateAsTheCoversClockWordsIt) {
  EXPECT_EQ(colophon::dateText(NOV_27), "27 November 2026");
  EXPECT_EQ(colophon::dateText(reading_log::dayNumber(2028, 2, 29)), "29 February 2028");
  EXPECT_EQ(colophon::dateText(colophon::NO_DAY), "");
}

TEST(Colophon, WithoutAClockTheBookIsStillFinished) {
  const auto c = colophon::card(finishedBook(NOV_19, 372, colophon::NO_DAY), "T", "", WORDS);
  EXPECT_EQ(c.label, "Finished");
  EXPECT_EQ(c.date, "");
}

TEST(Colophon, TheFiguresGiveTheTimeAndTheDays) {
  EXPECT_EQ(colophon::figuresLine(finishedBook(NOV_19, 372, NOV_27), WORDS), "6 h 12 over 9 days");
}

TEST(Colophon, OneDayIsSingular) {
  EXPECT_EQ(colophon::figuresLine(finishedBook(NOV_27, 372, NOV_27), WORDS), "6 h 12 in one day");
  EXPECT_EQ(colophon::figuresLine(finishedBook(NOV_27 - 1, 372, NOV_27), WORDS), "6 h 12 over 2 days");
}

TEST(Colophon, UnderAnHourIsInMinutes) {
  EXPECT_EQ(colophon::figuresLine(finishedBook(NOV_27, 45, NOV_27), WORDS), "45 min in one day");
  EXPECT_EQ(colophon::duration(59 * 60 + 29, WORDS), "59 min");
  EXPECT_EQ(colophon::duration(59 * 60 + 30, WORDS), "1 h 00");  // rounded to the minute
  EXPECT_EQ(colophon::duration(60 * 60 + 5 * 60, WORDS), "1 h 05");
}

TEST(Colophon, OverAHundredHours) {
  EXPECT_EQ(colophon::figuresLine(finishedBook(NOV_19, 123 * 60 + 4, NOV_27), WORDS), "123 h 04 over 9 days");
  EXPECT_EQ(colophon::duration(UINT32_MAX, WORDS), "1193046 h 28");
}

TEST(Colophon, UnderAMinuteShowsNoFigures) {
  EXPECT_EQ(colophon::duration(29, WORDS), "");
  EXPECT_EQ(colophon::figuresLine(finishedBook(NOV_19, 0, NOV_27), WORDS), "");
}

TEST(Colophon, WithoutTheDaysTheTimeStandsAlone) {
  EXPECT_EQ(colophon::figuresLine(finishedBook(colophon::NO_DAY, 372, NOV_27), WORDS), "6 h 12");
  EXPECT_EQ(colophon::figuresLine(finishedBook(NOV_19, 372, colophon::NO_DAY), WORDS), "6 h 12");
}

TEST(Colophon, TheCardInOrder) {
  const auto c = colophon::card(finishedBook(NOV_19, 372, NOV_27), "The Waves", "Virginia Woolf", WORDS);
  EXPECT_EQ(c, (colophon::Card{"The Waves", "Virginia Woolf", "Finished", "27 November 2026", "6 h 12 over 9 days",
                               "6 h 12"}));
}

TEST(Colophon, MetadataIsOneTidiedLineCutOnACharacter) {
  std::string title;
  for (int i = 0; i < 120; ++i) title += "\xC3\xA9";  // 240 bytes of two-byte characters
  const auto c = colophon::card(finishedBook(NOV_19, 1, NOV_27), title + "\n", "An\r\nAuthor", WORDS);
  ASSERT_LE(c.title.size(), colophon::MAX_TITLE_BYTES + 3);
  EXPECT_EQ(c.title.substr(c.title.size() - 3), "\xE2\x80\xA6");
  EXPECT_EQ((c.title.size() - 3) % 2, 0u);  // no half character
  EXPECT_EQ(c.author, "An Author");
}

// The layout. Measured with the cover's own fonts, as GfxRenderer measures
// them (the regular face's line height for each size).
namespace {
class FontMeasure {
 public:
  // `wraps`: the lines every text wraps to before the cap; 99 is the worst case.
  FontMeasure() = default;
  explicit FontMeasure(const int wraps) : wraps(wraps) {}
  int lineHeight(const colophon::Face f) const {
    switch (f) {
      case colophon::Face::TITLE:
        return notosans_18_regular.advanceY;
      case colophon::Face::TITLE_SMALL:
      case colophon::Face::TEXT:
        return notosans_14_regular.advanceY;
      case colophon::Face::TEXT_SMALL:
        break;
    }
    return notosans_12_regular.advanceY;
  }
  int width(const colophon::Face f, const std::string& s) const {
    int w = 0;
    int h = 0;
    font(f).getTextDimensions(s.c_str(), &w, &h);
    return w;
  }
  int lines(const colophon::Face, const std::string& s, const int maxLines) const {
    return s.empty() ? 0 : std::min(wraps, maxLines);
  }

 private:
  const EpdFont& font(const colophon::Face f) const {
    switch (f) {
      case colophon::Face::TITLE:
        return title;
      case colophon::Face::TITLE_SMALL:
        return titleSmall;
      case colophon::Face::TEXT:
        return text;
      case colophon::Face::TEXT_SMALL:
        break;
    }
    return textSmall;
  }
  int wraps = 1;
  EpdFont title{&notosans_18_bold};
  EpdFont titleSmall{&notosans_14_bold};
  EpdFont text{&notosans_14_regular};
  EpdFont textSmall{&notosans_12_regular};
};

constexpr int TEXT_WIDTH = cover_frame::WIDTH - 2 * 24;  // CoverInfo.cpp's margins
constexpr int BAND_FLOOR = CLOCK_BAND_FIRST_ROW;
constexpr int NO_BAND_FLOOR = cover_frame::HEIGHT;

// The longest of everything: a title and author that wrap without end, the
// longest month, and figures for years of reading.
const colophon::Card WORST{std::string(colophon::MAX_TITLE_BYTES, 'W'),
                           std::string(colophon::MAX_AUTHOR_BYTES, 'W'),
                           "Finished",
                           "28 September 2026",
                           "9999 h 59 over 3650 days",
                           "9999 h 59"};

// The last row the card draws, centred in its room as drawColophon sets it.
int lastRow(const colophon::Layout& l, const int floor) {
  return colophon::TOP + std::max(0, (colophon::room(floor) - l.height) / 2) + l.height;
}
}  // namespace

TEST(ColophonLayout, AShortCardTakesTheLargestFaces) {
  const colophon::Card c{"The Waves", "Virginia Woolf", "Finished", "27 November 2026", "6 h 12 over 9 days", "6 h 12"};
  const auto l = colophon::fit(c, colophon::room(BAND_FLOOR), TEXT_WIDTH, FontMeasure{});
  EXPECT_TRUE(l.fits);
  EXPECT_EQ(l.title, colophon::Face::TITLE);
  EXPECT_EQ(l.titleLines, 1);  // the whole title
  EXPECT_EQ(l.authorLines, 1);
  EXPECT_EQ(l.date, colophon::Face::TEXT);
  EXPECT_EQ(l.figures, colophon::Face::TEXT);
}

TEST(ColophonLayout, TheLongestDateAndFiguresFitOnALine) {
  const FontMeasure m;
  for (const char* date : {"28 September 2026", "28 February 2026", "28 November 2026", "28 December 2026"}) {
    EXPECT_LE(m.width(colophon::Face::TEXT, date), TEXT_WIDTH) << date;
  }
  EXPECT_LE(m.width(colophon::Face::TEXT, "12 h 59 over 30 days"), TEXT_WIDTH);
  EXPECT_LE(m.width(colophon::Face::TEXT_SMALL, "999 h 59 over 365 days"), TEXT_WIDTH);
  EXPECT_LE(m.width(colophon::Face::TEXT_SMALL, WORST.time), TEXT_WIDTH);
}

TEST(ColophonLayout, LongFiguresStepDownThenGiveTheTimeAlone) {
  const FontMeasure m;
  colophon::Card c = WORST;
  c.figures = "999 h 59 over 365 days";
  auto l = colophon::fit(c, colophon::room(BAND_FLOOR), TEXT_WIDTH, m);
  EXPECT_EQ(l.figures, colophon::Face::TEXT_SMALL);
  EXPECT_FALSE(l.timeOnly);
  // Years of reading: the days give way, never cut short.
  l = colophon::fit(WORST, colophon::room(BAND_FLOOR), TEXT_WIDTH, m);
  EXPECT_EQ(l.figures, colophon::Face::TEXT_SMALL);
  EXPECT_TRUE(l.timeOnly);
  EXPECT_LE(m.width(colophon::Face::TEXT_SMALL, WORST.label), TEXT_WIDTH);
}

TEST(ColophonLayout, TheWorstCaseStaysAboveThePetWithTheBand) {
  const auto l = colophon::fit(WORST, colophon::room(BAND_FLOOR), TEXT_WIDTH, FontMeasure{99});
  EXPECT_TRUE(l.fits);
  EXPECT_LE(lastRow(l, BAND_FLOOR), BAND_FLOOR - PET_HEIGHT);
  // Shown whole in neither face: cut in the smaller, after the author's second line.
  EXPECT_EQ(l.title, colophon::Face::TITLE_SMALL);
  EXPECT_EQ(l.titleLines, 3);
  EXPECT_EQ(l.authorLines, 1);
}

TEST(ColophonLayout, AThreeLineTitleShowsWholeInTheSmallerFace) {
  // Three lines of the larger face do not fit with the band on; three of the
  // smaller do, the author on one line, rather than the title cut to two.
  const auto l = colophon::fit(WORST, colophon::room(BAND_FLOOR), TEXT_WIDTH, FontMeasure{3});
  EXPECT_TRUE(l.fits);
  EXPECT_EQ(l.title, colophon::Face::TITLE_SMALL);
  EXPECT_EQ(l.titleLines, 3);
  EXPECT_EQ(l.authorLines, 1);
  EXPECT_LE(lastRow(l, BAND_FLOOR), BAND_FLOOR - PET_HEIGHT);
}

TEST(ColophonLayout, WithNoBandAThreeLineTitleKeepsTheLargerFace) {
  const auto l = colophon::fit(WORST, colophon::room(NO_BAND_FLOOR), TEXT_WIDTH, FontMeasure{3});
  EXPECT_EQ(l.title, colophon::Face::TITLE);
  EXPECT_EQ(l.titleLines, 3);
  EXPECT_EQ(l.authorLines, 2);
  EXPECT_LE(lastRow(l, NO_BAND_FLOOR), NO_BAND_FLOOR - PET_HEIGHT);
}

TEST(ColophonLayout, TheWorstCaseStaysAboveThePetWithNoBand) {
  const auto l = colophon::fit(WORST, colophon::room(NO_BAND_FLOOR), TEXT_WIDTH, FontMeasure{99});
  EXPECT_TRUE(l.fits);
  EXPECT_LE(lastRow(l, NO_BAND_FLOOR), NO_BAND_FLOOR - PET_HEIGHT);
  EXPECT_EQ(l.title, colophon::Face::TITLE_SMALL);  // cut to four lines at most
  EXPECT_EQ(l.titleLines, 4);
  EXPECT_EQ(l.authorLines, 1);
}

TEST(ColophonLayout, ADateTooWideStepsDown) {
  // A face where nothing fits a line: the date and figures take the smaller one.
  struct Wide : FontMeasure {
    int width(const colophon::Face f, const std::string& s) const {
      return f == colophon::Face::TEXT ? 1000 : FontMeasure::width(f, s);
    }
  };
  const auto l = colophon::fit(WORST, colophon::room(BAND_FLOOR), TEXT_WIDTH, Wide{});
  EXPECT_EQ(l.date, colophon::Face::TEXT_SMALL);
  EXPECT_EQ(l.figures, colophon::Face::TEXT_SMALL);
}

TEST(ColophonLayout, EveryStepIsTriedBeforeGivingUp) {
  // A room too small even for the smallest setting says so.
  const auto l = colophon::fit(WORST, 100, TEXT_WIDTH, FontMeasure{99});
  EXPECT_FALSE(l.fits);
  EXPECT_EQ(l.title, colophon::Face::TITLE_SMALL);
  EXPECT_EQ(l.titleLines, 1);
  EXPECT_EQ(l.authorLines, 0);
}
