#pragma once

#include <cstdint>

// dip-q1f.22: when a chapter ends on panel A of a whole spread, panel B, blank
// otherwise, shows a short card: the reading time in the chapter, the
// highlights made in it, and the next chapter's length.
namespace chapter_card {

// Panel B is blank, panel A shows the chapter's last page and the chapter is
// laid out to its end (so that page really is the last).
constexpr bool shows(const bool rightBlank, const int leftPage, const int pageCount, const bool complete) {
  return rightBlank && complete && pageCount > 0 && leftPage == pageCount - 1;
}

// The next chapter's pages at this chapter's pages per byte of the book; -1
// when either size is not known. The sizes come from the book's ZIP, so the
// result is capped at MAX_PAGES.
constexpr int MAX_PAGES = 9999;
inline int estimatePages(const int pages, const uint64_t bytes, const uint64_t nextBytes) {
  if (pages <= 0 || bytes == 0 || nextBytes == 0) return -1;
  const double estimate = static_cast<double>(pages) * static_cast<double>(nextBytes) / static_cast<double>(bytes);
  if (!(estimate < MAX_PAGES)) return MAX_PAGES;
  const int rounded = static_cast<int>(estimate + 0.5);
  return rounded < 1 ? 1 : rounded;
}

// Whole minutes, rounded; 0 under a minute.
constexpr int minutesRead(const uint32_t ms) { return ms < 60000 ? 0 : static_cast<int>((ms + 30000) / 60000); }

// The reading time counted in the chapter being read; a new chapter starts again.
class ChapterTime {
 public:
  void add(const int spine, const uint32_t ms) {
    if (spine != spine_) {
      spine_ = spine;
      ms_ = 0;
    }
    ms_ += ms;
  }
  uint32_t msIn(const int spine) const { return spine == spine_ ? ms_ : 0; }

 private:
  int spine_ = -1;
  uint32_t ms_ = 0;
};

}  // namespace chapter_card
