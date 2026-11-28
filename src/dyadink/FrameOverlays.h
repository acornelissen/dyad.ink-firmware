#pragma once

#include <cstdint>

#include "CoverDust.h"
#include "SharpLcd.h"

// What the main core draws over a stored cover frame's rows as they stream
// to the display, and over the same rows kept for the cover pet; the frame
// file itself is never changed. Only frame files get overlays: pages drawn
// row by row in place of one (the Large clock page, the charging screen, a
// white page) get none, and the cover's overlaysShown says so. Each overlay
// is a function of its inputs and the row alone; the work an overlay keeps
// between rows derives only from those inputs, so the same overlays draw the
// same rows on every rewrite, in any row order, and in the pet's copy. Add an
// overlay to Overlays, applyRow and key; every streaming path then draws it.
namespace frame_overlays {

struct Overlays {
  cover_dust::Overlay dust;  // dip-q1f.35
};

// Draws the overlays over display row `row` (sharp_lcd::ROW_BYTES). The
// overlays keep work between the rows of one frame, hence not const.
inline void applyRow(Overlays& o, const int row, uint8_t out[sharp_lcd::ROW_BYTES]) {
  cover_dust::applyRow(o.dust, row, out);
}

// A key no overlays have (key() is 0 or odd): recorded when a frame did not
// go up, so the next sleep streams it again whatever is due.
constexpr uint32_t UNKNOWN_KEY = 2;

// What the overlays draw, as one word: 0 for nothing, else odd. Equal keys
// draw the same over the same frame with the same rows kept clear.
inline uint32_t key(const Overlays& o) {
  uint32_t k = 0;
  const auto add = [&k](const uint32_t part) { k = k * 0x9E3779B1u + part; };
  add(cover_dust::key(o.dust));
  return k == 0 ? 0 : (k | 1);
}

}  // namespace frame_overlays
