#pragma once

#include <cstddef>
#include <cstdint>

// The last N codepoints a font face was asked for and lacks, so asking again
// costs a scan of N words instead of a cmap lookup. Full, it forgets the oldest.
template <size_t N>
class AbsentCodepoints {
  static_assert(N > 0 && N <= 255, "count and next are bytes");

 public:
  bool contains(const uint32_t cp) const {
    for (size_t i = 0; i < count; ++i) {
      if (cps[i] == cp) return true;
    }
    return false;
  }
  void add(const uint32_t cp) {
    cps[next] = cp;
    next = static_cast<uint8_t>((next + 1) % N);
    if (count < N) count++;
  }
  void clear() {
    count = 0;
    next = 0;
  }

 private:
  uint32_t cps[N] = {};
  uint8_t count = 0;
  uint8_t next = 0;
};
