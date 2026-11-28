#pragma once

#include <strings.h>

#include <cstddef>
#include <cstring>

// Finds the temp files (name.tmp, name.part) a reset left in a store folder in
// one pass over the folder. A Storage.exists() per temp costs a read of the
// whole folder on each miss, and the folder holds one subfolder per book.
namespace store_recovery {

// Index in `stores` (bare file names) of the store whose temp `entry` is, or -1.
// Case is ignored, as FAT ignores it when Storage.exists() looks a name up.
inline int leftoverOf(const char* entry, const char* const* stores, const size_t storeCount) {
  for (size_t i = 0; i < storeCount; i++) {
    const size_t length = strlen(stores[i]);
    if (strncasecmp(entry, stores[i], length) != 0) continue;
    const char* suffix = entry + length;
    if (strcasecmp(suffix, ".tmp") == 0 || strcasecmp(suffix, ".part") == 0) return static_cast<int>(i);
  }
  return -1;
}

// Runs safe_write::recoverInterrupted for each store in `dir` that has a temp
// left over, in `stores` order. Same contract: call only while nothing writes
// the stores.
void recoverInterrupted(const char* dir, const char* const* stores, size_t storeCount);

}  // namespace store_recovery
