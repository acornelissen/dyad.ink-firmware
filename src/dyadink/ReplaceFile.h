#pragma once

#include <HalStorage.h>

#include <string>

// A file written beside the old one (path.part) and renamed over it, so a
// failed write leaves no file rather than a torn or an older one.
namespace replace_file {

// True when `data` is whole in `path`. On false `path` is gone and no .part
// is left.
inline bool write(const char* tag, const char* path, const std::string& data) {
  const std::string partPath = std::string(path) + ".part";
  bool ok = false;
  {
    HalFile out;
    if (Storage.openFileForWrite(tag, partPath, out)) {
      ok = out.write(reinterpret_cast<const uint8_t*>(data.data()), data.size()) == data.size();
      ok = out.close() && ok;  // dip-7cg.61: a failed close must not replace the file
    }
  }
  if (!ok) {
    // The torn .part goes first: boot recovery would rename a lone .part in.
    Storage.remove(partPath.c_str());
    Storage.remove(path);
    return false;
  }
  Storage.remove(path);
  if (!Storage.rename(partPath.c_str(), path)) {
    Storage.remove(partPath.c_str());
    return false;
  }
  return true;
}

}  // namespace replace_file
