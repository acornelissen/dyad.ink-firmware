#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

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

// A clipping of the chapter: its index in the book's clippings and its time.
struct Made {
  size_t index;
  uint32_t timestamp;
};

// The chapter's highlights to list, newest first (Albert, 2026-11-03); ties
// keep the book's order.
inline std::vector<size_t> newestFirst(std::vector<Made> made) {
  std::stable_sort(made.begin(), made.end(), [](const Made& a, const Made& b) { return a.timestamp > b.timestamp; });
  std::vector<size_t> order;
  order.reserve(made.size());
  for (const auto& m : made) order.push_back(m.index);
  return order;
}

}  // namespace companion
