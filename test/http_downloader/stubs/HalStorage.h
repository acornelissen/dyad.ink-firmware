#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

class HalFile {
 public:
  size_t write(const uint8_t*, size_t len) { return len; }
  bool isOpen() const { return open_; }
  void close() { open_ = false; }
  void open() { open_ = true; }

 private:
  bool open_ = false;
};

struct FakeStorage {
  bool remove(const char*) { return true; }
  bool replaceFile(const char*, const char*) { return true; }
  bool openFileForWrite(const char*, const char*, HalFile& file) {
    file.open();
    return true;
  }
};
inline FakeStorage Storage;
