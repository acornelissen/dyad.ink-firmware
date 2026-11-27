#pragma once

#include <algorithm>
#include <cstdint>

#include "ReadingLog.h"
#include "ReadingPace.h"
#include "ReadingWeek.h"

// dip-q1f.37: when the open book will be finished at the reader's recent rate
// of reading ("Done by Thursday"), for Book info on the cover display.
namespace finish_forecast {

constexpr int NONE = -1;
constexpr int MAX_DAYS = 60;          // further off, nothing is shown
constexpr int WEEKDAY_DAYS = 6;       // the furthest day named by its weekday; a date after
constexpr int MIN_CHAPTER_PAGES = 4;  // in a shorter chapter, its bytes are mostly markup
constexpr int64_t MAX_PAGES = 10000000;

// Pages left in the book from page `page` (0-based; the page being read
// counts) of a chapter of `chapterPages` pages and `chapterBytes` bytes, with
// `bytesAfter` bytes of chapters after it. Those are taken at this chapter's
// pages per byte, as the book's percentage weighs chapters by their bytes.
// -1 when the chapter cannot give a rate.
constexpr int64_t pagesLeft(const int page, const int chapterPages, const uint32_t chapterBytes,
                            const uint32_t bytesAfter) {
  if (page < 0 || chapterPages < MIN_CHAPTER_PAGES || chapterBytes == 0) return -1;
  const int64_t inChapter = std::max(0, chapterPages - page);
  const int64_t after = (int64_t{bytesAfter} * chapterPages + chapterBytes / 2) / chapterBytes;
  return std::min(MAX_PAGES, inChapter + after);
}

// Reading time for `pages` at `pace`; -1 while the pace is unknown.
inline int64_t msLeft(const reading_pace::Pace& pace, const int64_t pages) {
  if (!pace.known() || !reading_pace::valid(pace) || pages < 0) return -1;
  return static_cast<int64_t>(pace.msPerPage + 0.5f) * pages;
}

// Days from today to the finish: 0 today, 1 tomorrow. Today the reader reads
// what is left of the daily rate after `msToday`, then the rate each day.
// NONE with no rate, nothing left to read, or more than MAX_DAYS away.
constexpr int daysToFinish(const int64_t msLeft, const uint32_t msPerDay, const uint32_t msToday) {
  if (msLeft <= 0 || msPerDay == 0) return NONE;
  const int64_t todayShare = msPerDay > msToday ? int64_t{msPerDay} - msToday : 0;
  if (msLeft <= todayShare) return 0;
  const int64_t days = (msLeft - todayShare + msPerDay - 1) / msPerDay;
  return days > MAX_DAYS ? NONE : static_cast<int>(days);
}

// 0 for Sunday to 6 for Saturday (day 0, 1970-01-01, was a Thursday).
constexpr int weekday(const int32_t day) { return static_cast<int>(((day % 7) + 7 + 4) % 7); }

enum class Wording : uint8_t { NONE, TODAY, TOMORROW, WEEKDAY, DATE };

struct Line {
  Wording wording = Wording::NONE;
  int weekday = 0;  // WEEKDAY: 0 Sunday to 6 Saturday
  int month = 0;    // DATE: 1 to 12
  int day = 0;      // DATE: of the month
  // The last day the line holds: today and tomorrow name the day it is drawn
  // on, a weekday or date the finish day itself.
  int32_t holdsUntil = reading_log::NO_DAY;
};

// The line for a finish `days` after `today`.
constexpr Line line(const int32_t today, const int days) {
  Line out;
  if (today == reading_log::NO_DAY || days < 0 || days > MAX_DAYS) return out;
  const int32_t finish = today + days;
  if (days == 0) {
    out.wording = Wording::TODAY;
  } else if (days == 1) {
    out.wording = Wording::TOMORROW;
  } else if (days <= WEEKDAY_DAYS) {
    out.wording = Wording::WEEKDAY;
    out.weekday = weekday(finish);
  } else {
    out.wording = Wording::DATE;
    const reading_log::Date d = reading_log::dateOf(finish);
    out.month = d.month;
    out.day = d.day;
  }
  out.holdsUntil = days <= 1 ? today : finish;
  return out;
}

// Whether a line drawn on `drawnDay` still holds on `today` (NO_DAY when the
// clock is not set). A clock set back since does not count as the same days.
constexpr bool holds(const int32_t drawnDay, const int32_t holdsUntil, const int32_t today) {
  return today != reading_log::NO_DAY && drawnDay != reading_log::NO_DAY && today >= drawnDay && today <= holdsUntil;
}

// Whether rows [firstRow, firstRow + rows), as kept in RTC memory, may be
// hidden: all under the bar's bottom row `barBottom` (so never the bar, nor
// the pet's rows above it) and above `bandTop`.
constexpr bool rowsHidable(const int firstRow, const int rows, const int barBottom, const int bandTop) {
  return rows > 0 && firstRow >= barBottom && firstRow + rows <= bandTop;
}

// The forecast for a book `pages` from its end, at `pace`, from the reader's
// `week`, on `today`.
inline Line forecast(const int64_t pages, const reading_pace::Pace& pace, const reading_week::Week& week,
                     const int32_t today) {
  if (today == reading_log::NO_DAY) return {};
  const int days =
      daysToFinish(msLeft(pace, pages), reading_week::msPerDay(week, today), reading_week::msOn(week, today));
  return line(today, days);
}

}  // namespace finish_forecast
