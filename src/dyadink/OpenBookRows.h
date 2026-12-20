#pragma once

#include <array>

// The Open book home's panel B shows each enabled service on its own row.
namespace open_book_rows {

enum class Row { Library, BrowseFiles, Plugins, Opds, FileTransfer, Pet, Settings };

constexpr int MAX_ROWS = 7;

struct Rows {
  std::array<Row, MAX_ROWS> items;
  int count;
};

constexpr Rows forHome(const bool plugins, const bool opds, const bool pet) {
  Rows rows{};
  int n = 0;
  rows.items[n++] = Row::Library;
  rows.items[n++] = Row::BrowseFiles;
  if (plugins) rows.items[n++] = Row::Plugins;
  if (opds) rows.items[n++] = Row::Opds;
  rows.items[n++] = Row::FileTransfer;
  if (pet) rows.items[n++] = Row::Pet;
  rows.items[n++] = Row::Settings;
  rows.count = n;
  return rows;
}

}  // namespace open_book_rows
