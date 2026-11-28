#include "StoreRecovery.h"

#include <HalStorage.h>
#include <Logging.h>
#include <SafeWrite.h>

#include <cstdint>
#include <string>

namespace store_recovery {

void recoverInterrupted(const char* dir, const char* const* stores, const size_t storeCount) {
  constexpr size_t MAX_STORES = 32;  // one bit each in `found`
  if (storeCount > MAX_STORES) {
    LOG_ERR("SAFE", "%u stores is over the %u a scan tracks; checking each", static_cast<unsigned>(storeCount),
            static_cast<unsigned>(MAX_STORES));
    for (size_t i = 0; i < storeCount; i++) safe_write::recoverInterrupted(std::string(dir) + "/" + stores[i]);
    return;
  }

  uint32_t found = 0;
  {
    HalFile folder = Storage.open(dir);
    if (!folder || !folder.isDirectory()) return;  // no folder, so no stores either
    // Longer than any temp name, so a longer entry cannot match.
    char name[64];
    for (HalFile entry = folder.openNextFile(); entry; entry = folder.openNextFile()) {
      const size_t length = entry.getName(name, sizeof(name));
      if (length == 0 || length >= sizeof(name) - 1) continue;
      const int store = leftoverOf(name, stores, storeCount);
      if (store >= 0) found |= uint32_t{1} << store;
    }
  }
  // After the listing is closed: a rename can add entries to the folder.
  for (size_t i = 0; i < storeCount; i++) {
    if (found & (uint32_t{1} << i)) safe_write::recoverInterrupted(std::string(dir) + "/" + stores[i]);
  }
}

}  // namespace store_recovery
