#pragma once

#include <algorithm>
#include <cstdint>

#include "PetStats.h"
#include "ReadingLog.h"

// dip-q1f.33: the small record each book keeps in its cache directory for its
// colophon (pace_store::loadColophon): when it was begun and finished, the
// reading time counted in it, and whether the reader last left it at its end.
namespace colophon {

constexpr int32_t NO_DAY = reading_log::NO_DAY;
constexpr int32_t LAST_DAY = reading_log::dayNumber(2200, 1, 1);  // later is a clock gone wrong

// Record::flags.
constexpr uint32_t WHOLE_BOOK = 1;  // counted from the first opening with no skip ahead: time and start are whole
constexpr uint32_t FINISHED = 2;    // the end-of-book screen has been reached
constexpr uint32_t CARD = 4;        // and the reader last left the book at its end
constexpr uint32_t ALL_FLAGS = WHOLE_BOOK | FINISHED | CARD;

struct Record {
  uint32_t flags = 0;
  int32_t startDay = NO_DAY;     // the day the book was first opened, days since 1970 local
  int32_t finishedDay = NO_DAY;  // the day its end was first reached
  uint32_t seconds = 0;          // reading time counted until then
  bool operator==(const Record&) const = default;
};

// A day from the clock, or NO_DAY for none or one out of range.
constexpr int32_t known(const int32_t day) { return day >= 0 && day <= LAST_DAY ? day : NO_DAY; }

// The record for a book that has none. `firstOpen`: the book has never been
// opened (no saved place), so its time and start day are counted from now.
// Otherwise it was begun before the record existed: neither is known.
// `today` is NO_DAY when the clock is not set.
constexpr Record begun(const bool firstOpen, const int32_t today) {
  Record r;
  if (firstOpen) {
    r.flags = WHOLE_BOOK;
    r.startDay = known(today);
  }
  return r;
}

// `ms` read on one timed page turn, counted as pet_stats::add counts it. A
// finished book counts no more: the figures are its first reading's.
constexpr void add(Record& r, uint32_t ms) {
  if (r.flags & FINISHED) return;
  ms = std::min(ms, pet_stats::MAX_MS_A_TURN);
  const uint32_t seconds = (ms + 500) / 1000;
  r.seconds = r.seconds > UINT32_MAX - seconds ? UINT32_MAX : r.seconds + seconds;
}

// The end-of-book screen reached on `today`: the first time finishes the book
// on that day. A start after it (the clock was wrong then) is dropped.
constexpr void finish(Record& r, const int32_t today) {
  if (r.flags & FINISHED) return;
  r.flags |= FINISHED;
  r.finishedDay = known(today);
  if (r.startDay != NO_DAY && r.finishedDay != NO_DAY && r.startDay > r.finishedDay) r.startDay = NO_DAY;
}

// The time no longer covers the whole first reading (read with the setting
// off): neither it nor the start is shown. A finished book keeps its figures.
// True when that changed the record.
constexpr bool partial(Record& r) {
  if ((r.flags & FINISHED) || !(r.flags & WHOLE_BOOK)) return false;
  r.flags &= ~WHOLE_BOOK;
  r.startDay = NO_DAY;
  return true;
}

// The book opened with the setting off: its time is only partial, and the
// reader may leave it away from its end unseen, so no card is due. True when
// that changed the record.
constexpr bool unwatched(Record& r) {
  const bool wasDue = r.flags & CARD;
  r.flags &= ~CARD;
  return partial(r) || wasDue;
}

// Where the reader leaves the book as it closes.
enum class Place {
  END,        // on upstream's end-of-book screen
  LAST_PAGE,  // where the next forward turn opens that screen: Back from it, and a reopen after it, land here
  ELSEWHERE,
  NOT_KNOWN,  // in the last chapter with no page laid out (released for another screen)
};

// `endScreen`: on the end-of-book screen. `lastChapter`: in the book's last
// spine item. `laidOut`: its section is loaded. `nextTurnEnds`: a forward turn
// from the reading position would leave the section (pageTurn()'s own test).
constexpr Place place(const bool endScreen, const bool lastChapter, const bool laidOut, const bool nextTurnEnds) {
  if (endScreen) return Place::END;
  if (!lastChapter) return Place::ELSEWHERE;
  if (!laidOut) return Place::NOT_KNOWN;
  return nextTurnEnds ? Place::LAST_PAGE : Place::ELSEWHERE;
}

// As the reader closes: the card is due for a finished book left at its end,
// and not for one left anywhere else. Not known keeps the last decision.
constexpr void leftAt(Record& r, const Place p) {
  if (p == Place::NOT_KNOWN) return;
  if ((p == Place::END || p == Place::LAST_PAGE) && (r.flags & FINISHED)) {
    r.flags |= CARD;
  } else {
    r.flags &= ~CARD;
  }
}

constexpr bool cardDue(const Record& r) { return (r.flags & FINISHED) && (r.flags & CARD); }

// A record read back from the SD card is sane.
constexpr bool valid(const Record& r) {
  if (r.flags & ~ALL_FLAGS) return false;
  if (r.startDay < NO_DAY || r.finishedDay < NO_DAY || r.startDay > LAST_DAY || r.finishedDay > LAST_DAY) return false;
  if (!(r.flags & WHOLE_BOOK) && r.startDay != NO_DAY) return false;
  if (!(r.flags & FINISHED) && (r.finishedDay != NO_DAY || (r.flags & CARD))) return false;
  if (r.startDay != NO_DAY && r.finishedDay != NO_DAY && r.startDay > r.finishedDay) return false;
  return true;
}

// The book's record as found on the card. TORN: one cut short (a first write
// a reset interrupted, renamed into place by safe_write); a record was begun,
// so the book is not opening for the first time. UNREADABLE: a whole one that
// does not check out (another build's): not trusted and left alone.
enum class Stored { NONE, TORN, UNREADABLE, FOUND };
struct Opened {
  Record record;
  bool kept;  // false: nothing is counted, saved or shown this session
};
constexpr Opened opened(const Stored stored, const Record& found, const bool firstOpen, const int32_t today) {
  if (stored == Stored::NONE) return Opened{begun(firstOpen, today), true};
  if (stored == Stored::TORN) return Opened{begun(false, today), true};
  if (stored == Stored::FOUND && valid(found)) return Opened{found, true};
  return Opened{Record{}, false};
}

// The days from the first opening to the finish, both counted; 0 when not
// known (not whole, or no clock at either end).
constexpr int daysTaken(const Record& r) {
  if (!(r.flags & WHOLE_BOOK) || !(r.flags & FINISHED) || r.startDay == NO_DAY || r.finishedDay == NO_DAY ||
      r.finishedDay < r.startDay) {
    return 0;
  }
  return static_cast<int>(r.finishedDay - r.startDay) + 1;
}

}  // namespace colophon
