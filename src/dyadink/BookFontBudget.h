#pragma once

#include <cstddef>

// dip-2hi.14: how many embedded (@font-face) fonts stay loaded. A spread draws two
// pages, panel B's first and then panel A's, and again in the grey passes. Assuming
// each page uses at most the per-page default, room for both keeps a pass from
// evicting a font the next one needs.
namespace book_font_budget {

constexpr size_t PAGES_IN_A_SPREAD = 2;

constexpr size_t capacity(const size_t perPage, const bool spreadShown) {
  return spreadShown ? perPage * PAGES_IN_A_SPREAD : perPage;
}

}  // namespace book_font_budget
