#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

// dip-7cg.76.23: panel B's book card shows the focused book's saved progress,
// and reading it opens the book's metadata (30-150 ms). A book's progress
// cannot change while the screen listing it is open, so the last few books'
// are kept for one screen visit; the next visit reads them again.
namespace progress_cache {

constexpr size_t SIZE = 8;

class Cache {
 public:
  // Forgets every book when `visit` is not the visit the cache was filled in.
  void startVisit(const uint32_t visit) {
    if (visit == visit_) return;
    visit_ = visit;
    entries_ = {};
    next_ = 0;
  }

  // The progress kept for `path`, or `load(path)`'s, kept in place of the
  // oldest book once SIZE are kept. `*hit`, when given, says which.
  template <typename Load>
  int get(const std::string& path, Load&& load, bool* hit = nullptr) {
    for (const auto& entry : entries_) {
      if (entry.used && entry.path == path) {
        if (hit) *hit = true;
        return entry.progress;
      }
    }
    if (hit) *hit = false;
    Entry& entry = entries_[next_];
    next_ = (next_ + 1) % SIZE;
    entry.progress = load(path);
    entry.path = path;
    entry.used = true;
    return entry.progress;
  }

 private:
  struct Entry {
    std::string path;
    int progress = -1;
    bool used = false;
  };
  std::array<Entry, SIZE> entries_{};
  size_t next_ = 0;
  uint32_t visit_ = 0;
};

}  // namespace progress_cache
