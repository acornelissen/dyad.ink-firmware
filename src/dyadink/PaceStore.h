#pragma once

#include <BoardConfig.h>

#if FREEINK_DEVICE_DYADINK

#include <string>

#include "ColophonRecord.h"
#include "PetStats.h"
#include "ReadingLog.h"
#include "ReadingPace.h"
#include "ReadingWeek.h"

// dip-q1f.10: the reading pace kept on the SD card between sessions.
namespace pace_store {

// The saved pace, or an unknown one when there is none or it does not check out.
reading_pace::Pace load();
void save(const reading_pace::Pace& pace);

// dip-q1f.12: the reading log (minutes today, the goal streak), or an empty
// one when there is none or it does not check out; `unreadable`, when given,
// is set when a whole record is there but does not check out (another build's,
// perhaps), so it is not overwritten. A short one is torn, and saved over.
reading_log::Log loadLog(bool* unreadable = nullptr);
void saveLog(const reading_log::Log& log);

// dip-q1f.37: the reading time of each of the last days, or an empty week
// when there is none or it does not check out; `unreadable` as for loadLog.
reading_week::Week loadWeek(bool* unreadable = nullptr);
void saveWeek(const reading_week::Week& week);

// dip-q1f.23: the cover pet's card figures, or none when there are none or
// they do not check out; `unreadable`, as for loadLog, is set when a whole
// record is there but does not check out, so it is not saved over.
pet_stats::Stats loadPetStats(bool* unreadable = nullptr);
void savePetStats(const pet_stats::Stats& stats);

// dip-q1f.35: the last day anything was read (pet_stats::lastRead), from the
// reading log, and the pet's stats when a pet is chosen; NO_DAY for none.
int32_t lastReadDay(bool petChosen);

// dip-q1f.33: a book's colophon record, kept by the book's path outside its
// cache (dip-2hi.17), so a new cache name or Clear Reading Cache keeps it.
// `recover`: the reader, its one writer, first finishes a rename a reset
// interrupted (safe_write), and moves a record still in the book's cache
// directory `cachePath` (where it was kept before) out of it; the cover only
// reads, from either place. NONE when there is none; TORN when shorter than a
// record; UNREADABLE, as for loadPetStats, when a whole one will not open,
// reads short or has another magic.
colophon::Stored loadColophon(const std::string& bookPath, const std::string& cachePath, colophon::Record& out,
                              bool recover);
void saveColophon(const std::string& bookPath, const colophon::Record& record);
// Moves a record still in the book's cache directory out of it. True when the
// book's record is now in its own place.
bool moveColophonOutOfCache(const std::string& bookPath, const std::string& cachePath);
// A book's file was renamed or moved, or deleted: its colophon goes with it.
void moveColophon(const std::string& fromBookPath, const std::string& toBookPath);
void removeColophon(const std::string& bookPath);
// Where a book's colophon is kept.
std::string colophonPath(const std::string& bookPath);

// Today's day number (reading_log::dayNumber) from the RTC's local date, or
// reading_log::NO_DAY when the clock is not set.
int32_t today();

// The local hour (0-23) from the RTC, or -1 when the clock is not set.
int localHour();

}  // namespace pace_store

#endif
