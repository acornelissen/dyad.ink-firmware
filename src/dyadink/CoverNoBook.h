#pragma once

// dip-7cg.26: when the cover gives up the last book's picture for the logo.
namespace cover_no_book {

// `kept`: a book's cover is remembered. `readerOpen` keeps it whatever the
// list says: a book opened joins the list only once its page is up, and a
// finished one can leave it while still open.
constexpr bool forgetsBook(const bool kept, const bool recentsEmpty, const bool readerOpen) {
  return kept && recentsEmpty && !readerOpen;
}

}  // namespace cover_no_book
