#include "ImageCache.h"

#include <HalStorage.h>
#include <Logging.h>

#include <cstdint>

namespace image_cache {

bool bmpReady(const std::string& path) {
  if (!Storage.exists(path.c_str())) return false;
  size_t size = 0;
  uint8_t head[6] = {};
  int got = 0;
  {
    HalFile file;
    if (!Storage.openFileForRead("IMG", path, file)) return false;
    size = file.size();
    got = file.read(head, sizeof(head));
    file.close();
  }
  const uint32_t declared = static_cast<uint32_t>(head[2]) | (static_cast<uint32_t>(head[3]) << 8) |
                            (static_cast<uint32_t>(head[4]) << 16) | (static_cast<uint32_t>(head[5]) << 24);
  const bool whole = size >= BMP_HEADER_BYTES && got == static_cast<int>(sizeof(head)) && head[0] == 'B' &&
                     head[1] == 'M' && (declared == 0 || size >= declared);
  if (whole) return true;
  LOG_ERR("IMG", "Cached image cut short (%u bytes), removing: %s", static_cast<unsigned>(size), path.c_str());
  Storage.remove(path.c_str());
  return false;
}

std::string partPath(const std::string& path) { return path + ".part"; }

bool commit(const std::string& path) {
  const std::string part = partPath(path);
  Storage.remove(path.c_str());  // SdFat's rename does not replace
  if (Storage.rename(part.c_str(), path.c_str())) return true;
  Storage.remove(part.c_str());
  return false;
}

void markUnavailable(const std::string& path) {
  HalFile marker;
  if (Storage.openFileForWrite("IMG", path + ".none", marker)) marker.close();
}

bool unavailable(const std::string& path) { return Storage.exists((path + ".none").c_str()); }

}  // namespace image_cache
