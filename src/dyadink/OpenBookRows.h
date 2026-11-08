#pragma once

#include <array>

// The rows on the Open book home's panel B, top to bottom, showing what is
// enabled. As on the standard home, one slot holds Plugins while that setting
// is on, else the OPDS browser while a server is saved. The pet's card shows
// while a cover pet is chosen.
namespace open_book_rows {

enum class Row { Library, BrowseFiles, Plugins, Opds, FileTransfer, Pet, Settings };

constexpr int MAX_ROWS = 6;

struct Rows {
  std::array<Row, MAX_ROWS> items;
  int count;
};

constexpr Rows forHome(const bool plugins, const bool opds, const bool pet) {
  Rows rows{};
  int n = 0;
  rows.items[n++] = Row::Library;
  rows.items[n++] = Row::BrowseFiles;
  if (plugins)
    rows.items[n++] = Row::Plugins;
  else if (opds)
    rows.items[n++] = Row::Opds;
  rows.items[n++] = Row::FileTransfer;
  if (pet) rows.items[n++] = Row::Pet;
  rows.items[n++] = Row::Settings;
  rows.count = n;
  return rows;
}

}  // namespace open_book_rows
