#pragma once

// The reader's single-page turns, apart from the activity.
namespace page_turn {

// Whether a forward turn from `page` (0-based) stays in the chapter. While the
// section is still paginating, or holds a partial cache from a suspended build
// (its page count a watermark), the next page exists even if it is not laid out
// yet: renderBook() builds on to it.
constexpr bool forwardStaysInSection(const int page, const int pageCount, const bool morePagesFollow) {
  return page < pageCount - 1 || morePagesFollow;
}

}  // namespace page_turn
