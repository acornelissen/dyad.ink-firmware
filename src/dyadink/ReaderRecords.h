#pragma once

#include <BoardConfig.h>

#if FREEINK_DEVICE_DYADINK

#include <cstdint>
#include <string>

#include "ColophonRecord.h"
#include "PetStats.h"
#include "ReadingLog.h"
#include "ReadingPace.h"
#include "ReadingWeek.h"

// dip-2hi.11: the reader's dyad.ink reading records as one object: the pace,
// the reading log and week, the cover pet's card figures and the book's
// colophon. The reader holds one of these and calls load() as a book opens,
// turned() on a forward turn that is read, and save() as it closes.
namespace reader_records {

// dip-q1f.37: which of the records (the pace, the reading log and week) load()
// loaded as the book opened, and so feed and save. Decided once: the settings
// that keep them can change over an open book (the cover layout, in the quick
// panel), and a record never loaded must not be saved over the one on the card.
struct Opened {
  bool pace = false;      // loaded, and saved at close
  bool log = false;       // the log and the week loaded, and fed
  bool saveLog = false;   // and the log on the card checked out
  bool saveWeek = false;  // and the week did
};

// From the settings and what the loads found, as the book opens.
constexpr Opened opened(const bool paceKept, const bool logKept, const bool logUnreadable, const bool weekUnreadable) {
  return Opened{paceKept, logKept, logKept && !logUnreadable, logKept && !weekUnreadable};
}

// Whether the week is saved at close: as loaded it checked out, and the
// reading since changed it (a session with no reading writes nothing).
constexpr bool weekToSave(const Opened& opened, const reading_week::Week& atOpen, const reading_week::Week& now) {
  return opened.saveWeek && !reading_week::same(atOpen, now);
}

// What the settings say, as of the call. load() fixes what is kept for the
// session; turned() and save() read the rest as they are then.
struct Settings {
  bool paceKept = false;
  bool logKept = false;
  int coverPet = 0;  // 0: none chosen
  bool colophon = false;
  uint32_t goalMs = 0;
};

// Whether a forward turn that is read is timed and fed to turned(): some
// record wants it (the log's settings include the cover pet and the Dyadell theme).
constexpr bool feedsTurns(const Settings& settings) {
  return settings.paceKept || settings.logKept || settings.colophon;
}

// Everything a triple click's turns change, as it was before the first.
struct Snapshot {
  reading_pace::Tracker pace;
  colophon::Record colophon;
  reading_log::Log log;
  reading_week::Week week;
  pet_stats::Stats pet;
};

class Records {
 public:
  // As a book opens. `bookPath` is the book's file and `cachePath` its cache
  // directory, both empty for no book. Leaves the pace's timing alone: the
  // reader restarts it.
  void load(const Settings& settings, const std::string& bookPath, const std::string& cachePath);

  // A forward turn of `pages` pages, within the chapter, that is read. Feeds
  // the pace and every record that is kept. Returns the reading time it
  // counted (0 when the turn was not timed).
  uint32_t turned(const Settings& settings, uint32_t nowMs, int pages);

  // The end-of-book screen reached: the book is finished. Cheap to call often.
  void noteEnd(bool atEnd);

  // As the book closes. `atEnd`: the end-of-book screen shows; `place`: where
  // the reader leaves the book (ignored when the colophon is not kept).
  void save(const Settings& settings, const std::string& bookPath, bool atEnd, colophon::Place place);

  // The next turn is timed from `nowMs`: after a jump, a chapter change, time
  // away or anything else that is not reading on.
  void restartPace(const uint32_t nowMs) { paceTracker.restart(nowMs); }
  const reading_pace::Pace& pace() const { return paceTracker.pace(); }

  Snapshot snapshot() const { return Snapshot{paceTracker, colophonRecord, log, week, pet}; }
  void restore(const Snapshot& s) {
    paceTracker = s.pace;
    colophonRecord = s.colophon;
    log = s.log;
    week = s.week;
    pet = s.pet;
  }

 private:
  reading_pace::Tracker paceTracker;
  reading_log::Log log;  // today's reading towards the goal
  reading_week::Week week;
  reading_week::Week weekAtOpen;
  Opened opened_;  // what load() loaded, which turned() and save() use
  pet_stats::Stats pet;
  bool petLoaded = false;  // the pet is chosen and its card checked out: counted and saved
  // The book's colophon record, and as it is on the card; not kept (false)
  // with the setting off or a record there that does not check out.
  colophon::Record colophonRecord;
  colophon::Record colophonOnCard;
  bool colophonStored = false;  // colophonOnCard is what the card holds
  bool colophonKept = false;
};

}  // namespace reader_records

#endif
