#pragma once
// An SD card in memory, whose writes can be cut short as by a power loss.
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <map>
#include <string>

struct FakeCard {
  std::map<std::string, std::string> files;
  long writeBudget = -1;    // bytes until the power goes; -1 for none
  bool closeFails = false;  // the card faults as a file is closed
  bool hasFolder = true;    // false for a fresh card, where a write fails until mkdir
};
inline FakeCard card;

class HalFile {
 public:
  bool openRead(const std::string& path) {
    const auto it = card.files.find(path);
    if (it == card.files.end()) return false;
    path_ = path;
    pos_ = 0;
    writing_ = false;
    return true;
  }
  void openWrite(const std::string& path) {
    path_ = path;
    card.files[path].clear();  // truncated on open, as on the card
    writing_ = true;
  }
  int read(void* buffer, const size_t count) {
    const std::string& data = card.files[path_];
    const size_t n = std::min(count, data.size() - pos_);
    std::memcpy(buffer, data.data() + pos_, n);
    pos_ += n;
    return static_cast<int>(n);
  }
  size_t write(const uint8_t* buffer, size_t count) {
    if (card.writeBudget >= 0) count = std::min(count, static_cast<size_t>(card.writeBudget));
    if (card.writeBudget >= 0) card.writeBudget -= static_cast<long>(count);
    card.files[path_].append(reinterpret_cast<const char*>(buffer), count);
    return count;
  }
  size_t size() { return card.files[path_].size(); }
  bool close() { return !card.closeFails; }

 private:
  std::string path_;
  size_t pos_ = 0;
  bool writing_ = false;
};

class HalStorage {
 public:
  static HalStorage& getInstance() {
    static HalStorage instance;
    return instance;
  }
  bool openFileForRead(const char*, const std::string& path, HalFile& file) { return file.openRead(path); }
  bool openFileForWrite(const char*, const std::string& path, HalFile& file) {
    if (!card.hasFolder) return false;
    file.openWrite(path);
    return true;
  }
  bool exists(const char* path) { return card.files.count(path) == 1; }
  bool mkdir(const char*, bool = true) {  // one folder stands for all of them
    card.hasFolder = true;
    return true;
  }
  bool remove(const char* path) { return card.files.erase(path) == 1; }
  bool rename(const char* from, const char* to) {
    const auto it = card.files.find(from);
    if (it == card.files.end() || card.files.count(to)) return false;  // SdFat will not replace
    card.files[to] = it->second;
    card.files.erase(it);
    return true;
  }
};

#define Storage HalStorage::getInstance()
