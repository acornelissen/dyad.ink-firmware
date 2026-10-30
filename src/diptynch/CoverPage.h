#pragma once

#include <cstdint>

#include "CoverFrame.h"

// A cover display page drawn with GfxRenderer (FW-04 Book info). The renderer
// draws into a strip target in Portrait, where logical x is physical row
// (panelHeight - 1 - x) and logical y is physical column y (GfxRenderer's
// rotateCoordinates), so the page's 336 columns are the strip's last 336 rows.
namespace cover_page {

constexpr int STRIP_ROWS = cover_frame::WIDTH;

// First physical row of the strip for a panel `panelHeight` rows tall.
constexpr int stripFirstRow(const int panelHeight) { return panelHeight - STRIP_ROWS; }

// Page row y (0..cover_frame::HEIGHT) out of the strip, `stripRowBytes` a row,
// as the Sharp takes it: leftmost pixel in the MSB, 1 = white.
inline void rowFromStrip(const uint8_t* strip, const int stripRowBytes, const int y,
                         uint8_t out[cover_frame::ROW_BYTES]) {
  const int byte = y / 8;
  const uint8_t mask = static_cast<uint8_t>(0x80 >> (y % 8));
  for (int xb = 0; xb < cover_frame::ROW_BYTES; ++xb) {
    uint8_t v = 0;
    for (int bit = 0; bit < 8; ++bit) {
      const int x = xb * 8 + bit;
      if (strip[(STRIP_ROWS - 1 - x) * stripRowBytes + byte] & mask) v |= static_cast<uint8_t>(0x80 >> bit);
    }
    out[xb] = v;
  }
}

}  // namespace cover_page
