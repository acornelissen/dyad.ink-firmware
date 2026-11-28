#pragma once

#include <cstdint>

#include "CoverDust.h"
#include "CoverReveal.h"
#include "CoverScenery.h"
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
  cover_reveal::Overlay reveal;    // dip-q1f.29
  cover_dust::Overlay dust;        // dip-q1f.35
  cover_scenery::Overlay scenery;  // dip-q1f.40
};

// Draws the overlays over display row `row` (sharp_lcd::ROW_BYTES). The
// overlays keep work between the rows of one frame, hence not const. The
// reveal goes first, as part of the cover itself; the scenery goes over the
// dust, its white rings clearing any under its marks.
inline void applyRow(Overlays& o, const int row, uint8_t out[sharp_lcd::ROW_BYTES]) {
  cover_reveal::applyRow(o.reveal, row, out);
  cover_dust::applyRow(o.dust, row, out);
  cover_scenery::applyRow(o.scenery, row, out);
}

// A key no overlays have (key() is 0 or odd): recorded when a frame did not
// go up, so the next sleep streams it again whatever is due.
constexpr uint32_t UNKNOWN_KEY = 2;

// What the overlays draw, as one word: 0 for nothing, else odd. Equal keys
// draw the same over the same frame with the same rows kept clear.
inline uint32_t key(const Overlays& o) {
  uint32_t k = 0;
  bool any = false;
  const auto add = [&k, &any](const uint32_t part) {
    if (part == 0) return;  // one overlay drawing alone keeps its own key
    k = k * 0x9E3779B1u + part;
    any = true;
  };
  add(cover_reveal::key(o.reveal));
  add(cover_dust::key(o.dust));
  add(cover_scenery::key(o.scenery));
  return any ? (k | 1) : 0;
}

}  // namespace frame_overlays
