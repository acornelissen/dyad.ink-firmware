#include "PaceStore.h"

#if FREEINK_DEVICE_DYADINK

#include <HalClock.h>
#include <HalStorage.h>
#include <Logging.h>
#include <SafeWrite.h>

#include <cstring>
#include <ctime>
#include <functional>
#include <string>

namespace pace_store {

namespace {
// dip-7cg.42: written beside the file and renamed over it, so a power loss or
// a pulled card mid-write leaves the last file (or, between the remove and
// the rename, none), never a torn one.
bool writeRecord(const char* path, const void* record, const size_t size) {
  const std::string part = std::string(path) + ".part";
  bool ok = false;
  {
    HalFile out;
    if (Storage.openFileForWrite("PACE", part, out)) {
      ok = out.write(static_cast<const uint8_t*>(record), size) == size;
      ok = out.close() && ok;
    }
  }
  if (ok) {
    Storage.remove(path);
    ok = Storage.rename(part.c_str(), path);
  }
  if (!ok) Storage.remove(part.c_str());
  return ok;
}

constexpr char PATH[] = "/.crosspoint/pace.bin";
constexpr uint32_t MAGIC = 0x50414345;  // "PACE"

struct Record {
  uint32_t magic;
  float msPerPage;
  uint16_t samples;
  uint16_t reserved;
};
}  // namespace

reading_pace::Pace load() {
  HalFile in;
  if (!Storage.openFileForRead("PACE", PATH, in)) return {};
  Record record{};
  if (in.read(&record, sizeof(record)) != static_cast<int>(sizeof(record)) || record.magic != MAGIC) return {};
  const reading_pace::Pace pace{record.msPerPage, record.samples};
  return reading_pace::valid(pace) ? pace : reading_pace::Pace{};
}

void save(const reading_pace::Pace& pace) {
  if (!reading_pace::valid(pace)) return;
  const Record record{MAGIC, pace.msPerPage, pace.samples, 0};
  if (!writeRecord(PATH, &record, sizeof(record))) LOG_ERR("PACE", "Reading pace write failed");
}

namespace {
constexpr char LOG_PATH[] = "/.crosspoint/reading_log.bin";
constexpr uint32_t LOG_MAGIC = 0x52444c47;  // "RDLG"

struct LogRecord {
  uint32_t magic;
  int32_t day;
  uint32_t msToday;
  int32_t lastGoalDay;
  uint16_t streak;
  uint16_t reserved;
};
}  // namespace

reading_log::Log loadLog(bool* unreadable) {
  if (unreadable) *unreadable = false;
  HalFile in;
  if (!Storage.openFileForRead("PACE", LOG_PATH, in)) return {};
  LogRecord record{};
  // Short: torn by a write from before dip-7cg.42, and saved over. A whole
  // record that does not check out may be another build's, and is kept.
  if (in.read(&record, sizeof(record)) != static_cast<int>(sizeof(record))) return {};
  if (unreadable) *unreadable = true;  // until it checks out
  if (record.magic != LOG_MAGIC) return {};
  reading_log::Log log;
  log.day = record.day;
  log.msToday = record.msToday;
  log.lastGoalDay = record.lastGoalDay;
  log.streak = record.streak;
  if (!reading_log::valid(log)) return {};
  if (unreadable) *unreadable = false;
  return reading_log::loaded(log, today());
}

void saveLog(const reading_log::Log& log) {
  if (!reading_log::valid(log)) return;
  const LogRecord record{LOG_MAGIC, log.day, log.msToday, log.lastGoalDay, log.streak, 0};
  if (!writeRecord(LOG_PATH, &record, sizeof(record))) LOG_ERR("PACE", "Reading log write failed");
}

namespace {
constexpr char WEEK_PATH[] = "/.crosspoint/reading_week.bin";
constexpr uint32_t WEEK_MAGIC = 0x52574b31;  // "RWK1": a new layout takes a new magic

struct WeekRecord {
  uint32_t magic;
  int32_t firstDay;
  int32_t day;
  uint32_t ms[reading_week::SLOTS];
};
}  // namespace

reading_week::Week loadWeek(bool* unreadable) {
  if (unreadable) *unreadable = false;
  HalFile in;
  if (!Storage.openFileForRead("PACE", WEEK_PATH, in)) return {};
  WeekRecord record{};
  // As the log: a short record is torn and saved over; a whole one that does
  // not check out may be another build's, and is kept.
  if (in.read(&record, sizeof(record)) != static_cast<int>(sizeof(record))) return {};
  if (unreadable) *unreadable = true;  // until it checks out
  if (record.magic != WEEK_MAGIC) return {};
  reading_week::Week week;
  week.firstDay = record.firstDay;
  week.day = record.day;
  memcpy(week.ms, record.ms, sizeof(week.ms));
  if (!reading_week::valid(week)) return {};
  if (unreadable) *unreadable = false;
  return reading_week::loaded(week, today());
}

void saveWeek(const reading_week::Week& week) {
  if (!reading_week::valid(week)) return;
  WeekRecord record{};
  record.magic = WEEK_MAGIC;
  record.firstDay = week.firstDay;
  record.day = week.day;
  memcpy(record.ms, week.ms, sizeof(record.ms));
  if (!writeRecord(WEEK_PATH, &record, sizeof(record))) LOG_ERR("PACE", "Reading week write failed");
}

namespace {
constexpr char PET_PATH[] = "/.crosspoint/pet_stats.bin";
constexpr uint32_t PET_MAGIC = 0x50455431;  // "PET1": a new layout takes a new magic
struct PetRecord {
  uint32_t magic;
  pet_stats::Stats stats;
};
}  // namespace

pet_stats::Stats loadPetStats(bool* unreadable) {
  // Only a missing file means no stats yet. writeRecord renames a whole file
  // into place, so one that will not open, reads short or does not check out
  // is a card error or another build's record: kept, never saved over.
  if (unreadable) *unreadable = false;
  HalFile in;
  PetRecord record{};
  if (!Storage.openFileForRead("PACE", PET_PATH, in)) {
    if (unreadable) *unreadable = Storage.exists(PET_PATH);
    return {};
  }
  if (in.read(&record, sizeof(record)) != static_cast<int>(sizeof(record)) || record.magic != PET_MAGIC ||
      !pet_stats::valid(record.stats)) {
    if (unreadable) *unreadable = true;
    return {};
  }
  return record.stats;
}

void savePetStats(const pet_stats::Stats& stats) {
  PetRecord record{};
  record.magic = PET_MAGIC;
  record.stats = stats;
  if (!writeRecord(PET_PATH, &record, sizeof(record))) LOG_ERR("PACE", "Pet stats write failed");
}

namespace {
constexpr char COLOPHON_DIR[] = "/.crosspoint/colophons";
constexpr char LEGACY_COLOPHON_FILE[] = "/colophon.bin";  // in the book's cache, before dip-2hi.17
constexpr uint32_t COLOPHON_MAGIC = 0x434f4c31;           // "COL1": a new layout takes a new magic
struct ColophonRecord {
  uint32_t magic;
  colophon::Record record;
};
}  // namespace

namespace {
// A record at most this long is copied out of a cache; a colophon record is 20 bytes.
constexpr size_t COLOPHON_COPY_MAX = 64;
}  // namespace

std::string colophonPath(const std::string& bookPath) {
  // The path's hash, as book caches were named: a flattened path could pass
  // FAT's 255-character name limit.
  return std::string(COLOPHON_DIR) + "/" + std::to_string(std::hash<std::string>{}(bookPath)) + ".bin";
}

colophon::Stored loadColophon(const std::string& bookPath, const std::string& cachePath, colophon::Record& out,
                              const bool recover) {
  std::string path = colophonPath(bookPath);
  // A reset between writeRecord's remove and rename leaves only the whole
  // ".part": finish that rename. The reader writes the record only as it
  // closes, so nothing is writing it as it opens.
  if (recover) safe_write::recoverInterrupted(path);
  if (!cachePath.empty() && !Storage.exists(path.c_str())) {
    // The cover reads a record still in the cache where it is; the reader
    // finishes a write a reset cut short there, then moves it out, or reads
    // it there if the move fails.
    if (recover) safe_write::recoverInterrupted(cachePath + LEGACY_COLOPHON_FILE);
    if (!recover || !moveColophonOutOfCache(bookPath, cachePath)) {
      const std::string legacy = cachePath + LEGACY_COLOPHON_FILE;
      if (Storage.exists(legacy.c_str())) path = legacy;
    }
  }
  HalFile in;
  if (!Storage.openFileForRead("PACE", path, in)) {
    return Storage.exists(path.c_str()) ? colophon::Stored::UNREADABLE : colophon::Stored::NONE;
  }
  // Shorter than a record: a first write cut short, then recovered. A whole
  // file that reads short or has another magic is a card error or another
  // build's: left alone.
  if (in.size() < sizeof(ColophonRecord)) return colophon::Stored::TORN;
  ColophonRecord record{};
  if (in.read(&record, sizeof(record)) != static_cast<int>(sizeof(record)) || record.magic != COLOPHON_MAGIC) {
    return colophon::Stored::UNREADABLE;
  }
  out = record.record;
  return colophon::Stored::FOUND;
}

void saveColophon(const std::string& bookPath, const colophon::Record& record) {
  const ColophonRecord stored{COLOPHON_MAGIC, record};
  Storage.mkdir(COLOPHON_DIR);
  if (!writeRecord(colophonPath(bookPath).c_str(), &stored, sizeof(stored))) {
    LOG_ERR("PACE", "Colophon record write failed");
  }
}

bool moveColophonOutOfCache(const std::string& bookPath, const std::string& cachePath) {
  const std::string legacy = cachePath + LEGACY_COLOPHON_FILE;
  if (!Storage.exists(legacy.c_str())) return false;  // one lookup for the many books without one
  // A copy, then the old one removed, not a rename across folders: a reset
  // inside SdFat's rename can leave both entries on one cluster. A reset
  // between the two steps leaves two files, and the new one is read.
  uint8_t bytes[COLOPHON_COPY_MAX];
  int got = 0;
  {
    HalFile in;
    if (!Storage.openFileForRead("PACE", legacy, in)) return false;
    const size_t size = in.size();
    if (size == 0 || size > sizeof(bytes)) return false;  // not a record: read where it is
    got = in.read(bytes, size);
    if (got != static_cast<int>(size)) return false;
  }
  Storage.mkdir(COLOPHON_DIR);
  if (!writeRecord(colophonPath(bookPath).c_str(), bytes, static_cast<size_t>(got))) return false;
  Storage.remove(legacy.c_str());
  return true;
}

void moveColophon(const std::string& fromBookPath, const std::string& toBookPath) {
  if (fromBookPath == toBookPath) return;
  const std::string from = colophonPath(fromBookPath);
  safe_write::recoverInterrupted(from);  // a write a reset cut short
  if (!Storage.exists(from.c_str())) return;
  const std::string to = colophonPath(toBookPath);
  Storage.remove(to.c_str());  // a record left by a book once at that path
  if (!Storage.rename(from.c_str(), to.c_str())) LOG_ERR("PACE", "Colophon record move failed");
}

void removeColophon(const std::string& bookPath) {
  const std::string path = colophonPath(bookPath);
  for (const char* suffix : {"", ".part", ".tmp"}) Storage.remove((path + suffix).c_str());
}

int32_t lastReadDay(const bool petChosen) {
  const reading_log::Log log = loadLog();
  const pet_stats::Stats stats = petChosen ? loadPetStats() : pet_stats::Stats{};
  return pet_stats::lastRead(stats, log.day, log.msToday);
}

int32_t today() {
  struct tm now{};
  if (!halClock.localTime(now) || now.tm_year + 1900 < 2020) return reading_log::NO_DAY;
  return reading_log::dayNumber(now.tm_year + 1900, now.tm_mon + 1, now.tm_mday);
}

int localHour() {
  struct tm now{};
  if (!halClock.localTime(now) || now.tm_year + 1900 < 2020) return -1;
  return now.tm_hour;
}

}  // namespace pace_store

#endif
