#pragma once

#include <cstdint>

// dip-q1f.7: comic and manga pages (XTC) across both panels, paired as a
// printed book so two-page art meets at the hinge: the cover alone, then
// pages 1-2, 3-4 and on (0-based). Left to right, a pair's first page is on
// panel A and the cover is a right-hand page; right to left (manga), it is
// mirrored. A spread is named by its first page in reading order.
namespace comic_spread {

constexpr int NONE = -1;  // a blank panel

struct Panels {
  int a;
  int b;
  constexpr bool operator==(const Panels& o) const { return a == o.a && b == o.b; }
};

// The spread that holds `page`.
constexpr uint32_t startOf(const uint32_t page) { return page == 0 ? 0 : page - ((page + 1) % 2); }

// The pages on each panel for the spread starting at `start` in a book of
// `count` pages.
constexpr Panels panels(const uint32_t start, const uint32_t count, const bool rightToLeft) {
  if (start >= count) return Panels{NONE, NONE};
  const int first = static_cast<int>(start);
  const int second = start == 0 || start + 1 >= count ? NONE : first + 1;
  // The cover is a page of its own: a recto, on the reading side's far panel.
  if (start == 0) return rightToLeft ? Panels{first, NONE} : Panels{NONE, first};
  return rightToLeft ? Panels{second, first} : Panels{first, second};
}

// The next spread's start; `count` (past the last page) after the last spread.
constexpr uint32_t next(const uint32_t start, const uint32_t count) {
  const uint32_t after = start == 0 ? 1 : start + 2;
  return after >= count ? count : after;
}

constexpr uint32_t prev(const uint32_t start) { return start <= 1 ? 0 : start - 2; }

// A turn from the reading position `page` (any page of its spread, or `count`
// at the end of the book): the spread start it moves to.
constexpr uint32_t forward(const uint32_t page, const uint32_t count) {
  return page >= count ? count : next(startOf(page), count);
}
constexpr uint32_t back(const uint32_t page, const uint32_t count) {
  if (count == 0) return 0;
  return page >= count ? startOf(count - 1) : prev(startOf(page));
}

// A skip of `amount` pages (a long press, a remote's chapter key) from `page`:
// the spread holding the target, and always at least one spread on in the
// direction asked, so a one-page skip is not lost inside the spread; `count`
// past the last page, the cover before the first.
constexpr uint32_t skip(const uint32_t page, const int amount, const uint32_t count) {
  if (count == 0) return 0;
  const uint32_t from = page >= count ? count : startOf(page);
  if (amount == 0) return from >= count ? startOf(count - 1) : from;
  const long target = static_cast<long>(page >= count ? count : page) + amount;
  if (amount > 0) {
    if (target >= static_cast<long>(count)) return count;
    const uint32_t landed = startOf(static_cast<uint32_t>(target));
    const uint32_t atLeast = forward(page, count);
    return landed > atLeast ? landed : atLeast;
  }
  if (target <= 0) return 0;
  const uint32_t landed = startOf(static_cast<uint32_t>(target));
  const uint32_t atMost = back(page, count);
  return landed < atMost ? landed : atMost;
}

}  // namespace comic_spread
