#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

// Arduino's String, as far as the plugin code uses it.
class String : public std::string {
 public:
  String(const char* text = "") : std::string(text) {}
  bool reserve(const size_t size) {
    std::string::reserve(size);
    return true;
  }
  bool concat(const char* data, const size_t size) {
    append(data, size);
    return true;
  }
  void remove(const size_t index) { erase(index); }
  // What serializeJson() writes through.
  size_t write(const uint8_t c) {
    push_back(static_cast<char>(c));
    return 1;
  }
  size_t write(const uint8_t* data, const size_t size) {
    append(reinterpret_cast<const char*>(data), size);
    return size;
  }
};
