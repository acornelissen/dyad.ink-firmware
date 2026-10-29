#pragma once

#include <cstdint>

// Diptynch spread presenter (FW-02): pagination stays single-page; a spread is
// the left page on panel A and the next on panel B. Spreads restart at each
// chapter, so a chapter always opens on panel A and an odd last page leaves
// panel B blank. Pages are 0-based within the chapter's section.
namespace spread {

// The left page of the spread that holds `page`.
constexpr uint16_t leftPageOf(const uint16_t page) { return static_cast<uint16_t>(page & ~1u); }

// Whether the spread starting at `left` has a page for panel B.
constexpr bool hasRightPage(const uint16_t left, const uint16_t pageCount) { return left + 1u < pageCount; }

// Whether a forward turn from the spread at `left` stays in the chapter. While
// the section is still paginating, or holds a partial cache from a suspended
// build, the next spread exists even if it is not laid out yet.
constexpr bool forwardStaysInSection(const uint16_t left, const uint16_t pageCount, const bool morePagesFollow) {
  return left + 2u < pageCount || morePagesFollow;
}

// Whether a backward turn from the spread at `left` stays in the chapter.
constexpr bool backwardStaysInSection(const uint16_t left) { return left >= 2; }

// The left page of the chapter's last spread.
constexpr uint16_t lastSpreadStart(const uint16_t pageCount) {
  return pageCount == 0 ? 0 : leftPageOf(static_cast<uint16_t>(pageCount - 1));
}

// The last page to lay out before showing the spread at `left`.
constexpr uint16_t buildTarget(const uint16_t left) { return static_cast<uint16_t>(left + 1); }

}  // namespace spread
