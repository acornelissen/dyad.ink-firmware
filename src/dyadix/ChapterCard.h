#pragma once

#include <cstdint>

// dip-q1f.22: when a chapter ends on panel A of a whole spread, panel B, blank
// otherwise, shows a short card: the reading time in the chapter, the
// highlights made in it, and the next chapter's length.
namespace chapter_card {

// Panel B is blank, panel A shows the section's last page, the section is
// laid out to its end (so that page really is the last), a contents chapter
// ends here (Albert, 2026-11-03: not where a chapter only goes on in another
// file), and the section is more than one page (not a title page or a part
// divider).
constexpr bool shows(const bool rightBlank, const int leftPage, const int pageCount, const bool complete,
                     const bool chapterEnds) {
  return rightBlank && complete && chapterEnds && pageCount > 1 && leftPage == pageCount - 1;
}

// Whether a contents chapter ends with this file: the next file is another
// contents entry, or none (the book's end, or a file outside the contents).
// A file outside the contents is no chapter.
constexpr bool endsChapter(const int tocHere, const int tocNext) { return tocHere >= 0 && tocNext != tocHere; }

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
  void add(const int chapter, const uint32_t ms) {
    if (chapter != chapter_) {
      chapter_ = chapter;
      ms_ = 0;
    }
    ms_ += ms;
  }
  uint32_t msIn(const int chapter) const { return chapter == chapter_ ? ms_ : 0; }

 private:
  int chapter_ = -1;
  uint32_t ms_ = 0;
};

}  // namespace chapter_card
