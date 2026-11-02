#pragma once

#include <algorithm>

// dip-q1f.5: the companion panel. While it is on, panel B shows a map of the
// book's chapters and this chapter's highlights, and the book is read one page
// at a time on panel A.
namespace companion {

// The chapters the map shows.
struct Window {
  int first;
  int count;
};

constexpr int CHAPTERS_BEFORE = 3;  // shown above the current chapter

// `rows` chapters of `total` around `current` (-1 when the current spine item
// is not in the table of contents): a few before it, the rest after, kept
// inside the book.
constexpr Window tocWindow(const int current, const int total, const int rows) {
  if (total <= 0 || rows <= 0) return Window{0, 0};
  const int count = std::min(rows, total);
  const int wanted = current < 0 ? 0 : current - std::min(CHAPTERS_BEFORE, count - 1);
  const int first = std::clamp(wanted, 0, total - count);
  return Window{first, count};
}

}  // namespace companion
