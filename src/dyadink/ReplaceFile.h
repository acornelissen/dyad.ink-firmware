#pragma once

#include <HalStorage.h>

#include <string>

namespace replace_file {

// Applies until the new file closes successfully. SdFat cannot replace a
// file, so a failed rename after removing the old one can still leave none.
enum class OnFailure { KeepOld, DropOld };

template <typename Writer>
bool writeWith(const char* tag, const char* path, OnFailure failure, Writer writeContents,
               void (*beforeReplace)(const char*) = nullptr) {
  const std::string partPath = std::string(path) + ".part";
  // A fresh card has no /.crosspoint until something makes it.
  const size_t folderEnd = partPath.rfind('/');
  if (folderEnd != std::string::npos && folderEnd > 0) Storage.mkdir(partPath.substr(0, folderEnd).c_str());
  bool ok = false;
  {
    HalFile out;
    if (Storage.openFileForWrite(tag, partPath, out)) {
      ok = writeContents(out);
      ok = out.close() && ok;
    }
  }
  if (!ok) {
    // The torn .part goes first: boot recovery would rename a lone .part in.
    Storage.remove(partPath.c_str());
    if (failure == OnFailure::DropOld) Storage.remove(path);
    return false;
  }
  if (beforeReplace) beforeReplace(path);
  Storage.remove(path);
  if (!Storage.rename(partPath.c_str(), path)) {
    Storage.remove(partPath.c_str());
    return false;
  }
  return true;
}

inline bool write(const char* tag, const char* path, OnFailure failure, const std::string& data) {
  return writeWith(tag, path, failure, [&](HalFile& out) {
    return out.write(reinterpret_cast<const uint8_t*>(data.data()), data.size()) == data.size();
  });
}

}  // namespace replace_file
