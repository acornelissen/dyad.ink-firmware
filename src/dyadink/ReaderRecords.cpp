#include "ReaderRecords.h"

#if FREEINK_DEVICE_DYADINK

#include <HalStorage.h>
#include <Logging.h>

#include "PaceStore.h"

namespace reader_records {

void Records::load(const Settings& settings, const std::string& bookPath, const std::string& cachePath) {
  // dip-q1f.10: the pace is learnt, loaded and saved only while its time is
  // shown; a pace saved earlier stays on the card until it is shown again.
  // What is loaded here is what save() saves, whatever the settings by then.
  bool logUnreadable = false;
  bool weekUnreadable = false;
  if (settings.paceKept) paceTracker = reading_pace::Tracker(pace_store::load());
  if (settings.logKept) {
    log = pace_store::loadLog(&logUnreadable);
    week = pace_store::loadWeek(&weekUnreadable);  // dip-q1f.37
    weekAtOpen = week;
  }
  opened_ = opened(settings.paceKept, settings.logKept, logUnreadable, weekUnreadable);
  // dip-q1f.23: the pet's card counts the reading done while it is chosen.
  // A file there that does not check out is left alone (the pets' history
  // would be lost), and nothing is counted this session.
  bool petUnreadable = false;
  if (settings.coverPet != 0) pet = pace_store::loadPetStats(&petUnreadable);
  petLoaded = settings.coverPet != 0 && !petUnreadable;

  // dip-q1f.33: the book's colophon.
  colophonKept = false;
  if (bookPath.empty()) return;
  colophon::Record found;
  const auto stored = pace_store::loadColophon(bookPath, cachePath, found, true);
  if (!settings.colophon) {
    // Read with the setting off, the time is no longer the whole book's, and
    // the reader may leave the book away from its end. Nothing else is
    // counted or saved.
    if (stored == colophon::Stored::FOUND && colophon::valid(found) && colophon::unwatched(found)) {
      pace_store::saveColophon(bookPath, found);
    }
    return;
  }
  // No saved place yet: the book is opening for the first time. The first
  // page's render saves one, and the render task starts after onEnter.
  const bool firstOpen = !Storage.exists((cachePath + "/progress.bin").c_str());
  const auto colophonOpened = colophon::opened(stored, found, firstOpen, pace_store::today());
  if (!colophonOpened.kept) LOG_ERR("ERS", "Colophon record did not load; left alone");
  colophonRecord = colophonOpened.record;
  colophonOnCard = found;
  colophonStored = stored == colophon::Stored::FOUND;
  colophonKept = colophonOpened.kept;
}

uint32_t Records::turned(const Settings& settings, const uint32_t nowMs, const int pages) {
  const uint32_t readMs = paceTracker.turned(nowMs, pages);
  // dip-q1f.33: and towards the book's own time, for its colophon.
  if (colophonKept) colophon::add(colophonRecord, readMs);
  // dip-q1f.12: the reading counted towards today's goal, into the records
  // load() loaded (the pet's streak reads the log, even one that will not be
  // saved).
  const int32_t day = opened_.log && readMs > 0 ? pace_store::today() : reading_log::NO_DAY;
  if (day != reading_log::NO_DAY) {
    reading_log::add(log, day, readMs, settings.goalMs);
    if (opened_.saveWeek) reading_week::add(week, day, readMs);  // dip-q1f.37
  }
  // dip-q1f.23: and towards the cover pet's card.
  if (petLoaded && readMs > 0) {
    pet_stats::add(pet, settings.coverPet, day, pace_store::localHour(), readMs, static_cast<uint32_t>(pages),
                   static_cast<uint16_t>(reading_log::view(log, day, settings.goalMs).streak));
  }
  return readMs;
}

void Records::noteEnd(const bool atEnd) {
  // Upstream's end-of-book screen is the finish, however it was reached.
  if (colophonKept && atEnd && !(colophonRecord.flags & colophon::FINISHED)) {
    colophon::finish(colophonRecord, pace_store::today());
  }
}

void Records::save(const Settings& settings, const std::string& bookPath, const bool atEnd,
                   const colophon::Place place) {
  if (opened_.pace) pace_store::save(paceTracker.pace());
  // A log on the card that would not load is left for the next try, not
  // replaced by this session's alone (the streak would be lost).
  if (opened_.saveLog) pace_store::saveLog(log);
  if (weekToSave(opened_, weekAtOpen, week)) pace_store::saveWeek(week);
  if (petLoaded) {
    // The cover may have adopted the pet since this copy was read.
    pet_stats::adopt(pet, settings.coverPet, pace_store::today());
    pace_store::savePetStats(pet);
  }
  // The place where the reader leaves the book sets the card's colophon record.
  if (bookPath.empty() || !colophonKept) return;
  noteEnd(atEnd);  // a turn onto the end just before the lid closed
  colophon::leftAt(colophonRecord, place);
  if (colophonStored && colophonRecord == colophonOnCard) return;
  pace_store::saveColophon(bookPath, colophonRecord);
  colophonOnCard = colophonRecord;
  colophonStored = true;
}

}  // namespace reader_records

#endif
