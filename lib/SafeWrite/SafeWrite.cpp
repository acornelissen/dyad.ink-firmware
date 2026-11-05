#include "SafeWrite.h"

#include <HalStorage.h>
#include <Logging.h>

namespace safe_write {

bool recoverInterrupted(const std::string& path) {
  bool recovered = false;
  for (const char* suffix : {".tmp", ".part"}) {
    const std::string temp = path + suffix;
    if (!Storage.exists(temp.c_str())) continue;
    if (!recovered && !Storage.exists(path.c_str()) && Storage.rename(temp.c_str(), path.c_str())) {
      LOG_INF("SAFE", "Recovered an interrupted write: %s", path.c_str());
      recovered = true;
      continue;
    }
    // `path` is in place: the temp is a write cut short before its remove.
    Storage.remove(temp.c_str());
  }
  return recovered;
}

}  // namespace safe_write
