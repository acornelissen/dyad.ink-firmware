#include "PaceStore.h"

#if FREEINK_DEVICE_DIPTYNCH

#include <HalStorage.h>
#include <Logging.h>

#include <cstring>

namespace pace_store {

namespace {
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
  HalFile out;
  if (!Storage.openFileForWrite("PACE", PATH, out)) return;
  if (out.write(reinterpret_cast<const uint8_t*>(&record), sizeof(record)) != sizeof(record)) {
    LOG_ERR("PACE", "Reading pace write failed");
  }
}

}  // namespace pace_store

#endif
