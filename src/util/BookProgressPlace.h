#pragma once

#include <cstdint>
#include <optional>

// Where a reflowable book's saved progress is, for an estimate of the reading
// left in it.
struct BookProgressPlace {
  int page = 0;                    // the page in its chapter, from 0
  int chapterPages = 0;            // the chapter's pages in the saved layout
  uint32_t chapterBytes = 0;       // the chapter's size, by which the percentage weighs it
  uint32_t bytesAfterChapter = 0;  // the size of the chapters after it
};

namespace book_progress {

constexpr int PAGE_NOT_SAVED = UINT16_MAX;  // progress.bin's page when it is not known

// The place of page `page` of a chapter of `chapterPages` pages, from the
// spine's cumulative sizes: `before` up to the chapter, `through` up to and
// including it, and `bookSize` the whole book. None without a page count or a
// page, or with sizes out of order.
constexpr std::optional<BookProgressPlace> placeOf(const uint32_t before, const uint32_t through,
                                                   const uint32_t bookSize, const int page, const int chapterPages) {
  if (chapterPages <= 0 || page < 0 || page == PAGE_NOT_SAVED || through < before || bookSize < through) {
    return std::nullopt;
  }
  return BookProgressPlace{page, chapterPages, through - before, bookSize - through};
}

}  // namespace book_progress
