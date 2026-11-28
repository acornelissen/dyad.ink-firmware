#pragma once

#include <algorithm>
#include <cstdint>

#include "PetSeason.h"
#include "SharpLcd.h"

// dip-q1f.40: the season's scenery behind the cover pet, drawn over a frame's
// rows above the pet's floor as they stream, and into the rows kept for the
// pet, never into the frame file: snow in winter, rain in April. The same
// inputs give the same scenery. Rows are sharp_lcd rows: leftmost pixel in
// the MSB, 1 = white. On a page the marks are black, each in a white ring;
// over a picture they are white with a black line, as the pet is, so they
// show on its dark parts too.
namespace cover_scenery {

constexpr int WIDTH = sharp_lcd::WIDTH;
constexpr int HEIGHT = sharp_lcd::HEIGHT;
constexpr int ROW_BYTES = sharp_lcd::ROW_BYTES;

// The rows over the floor it may use: the pet's strip (ulp/pet.h's
// PET_HEIGHT, checked where both are seen) and as many again above it, for
// the weather to fall through. A page set in type gives it fewer: none of its
// marks comes within TEXT_GAP rows under the page's lowest ink.
constexpr int PET_STRIP = 36;
constexpr int BAND_ROWS = 2 * PET_STRIP;
constexpr int TEXT_GAP = 8;

// What the scenery is drawn over, if anything (choose()).
enum class Backdrop : uint8_t { NONE, PAGE, PICTURE };

// What choose() is told about the frame going up and the layout shown.
struct Facts {
  bool petChosen = false;
  bool largeClock = false;     // the Clock (large) layout, which the ULP redraws
  bool literaryClock = false;  // the literary clock layout: its pack or its how-to page
  bool ifFound = false;        // the If found layout, its contact details kept clear
  bool colophon = false;       // a finished book's colophon, in place of the layout
  bool literaryPack = false;   // the literary clock's pack
  bool logo = false;           // the lockup shown with no book
  bool picture = false;        // a book's cover or the custom image (cover_art::isPicture)
};

// None without a chosen pet, or on a frame or layout flagged above; but a
// colophon in the literary clock's place has it.
constexpr Backdrop choose(const Facts& f) {
  if (!f.petChosen || f.largeClock || f.ifFound || f.literaryPack || f.logo) return Backdrop::NONE;
  if (f.literaryClock && !f.colophon) return Backdrop::NONE;
  return f.picture ? Backdrop::PICTURE : Backdrop::PAGE;
}

// Whether the row has any ink.
inline bool inked(const uint8_t row[ROW_BYTES]) {
  for (int b = 0; b < ROW_BYTES; ++b) {
    if (row[b] != 0xFF) return true;
  }
  return false;
}

// The first row the scenery may draw in over `floorRow` on a page set in
// type: TEXT_GAP rows under the page's lowest ink in the band and the gap
// above it. `read(y, row)` fills `row` (ROW_BYTES) with the frame's row y,
// false when it cannot: then the floor, so a card error leaves the page clear.
template <typename ReadRow>
int firstRow(const int floorRow, ReadRow read) {
  const int band = floorRow - BAND_ROWS;
  int lowest = -1;
  uint8_t row[ROW_BYTES];
  for (int y = std::max(0, band - TEXT_GAP); y < floorRow; ++y) {
    if (!read(y, row)) return floorRow;
    if (inked(row)) lowest = y;
  }
  return std::max(band, lowest + 1 + TEXT_GAP);
}

// What to draw over a frame. The season NONE, a floor off the display (0 or
// past HEIGHT), or fewer rows between `first` and `floor` than the smallest
// mark needs draws nothing.
struct Overlay {
  pet_season::Season season = pet_season::NONE;
  int32_t day = 0;  // days since 1970: a new scatter each day
  int floor = 0;    // the pet's floor row: the scenery ends on the row above it
  int first = 0;    // the first row it may draw in
  int left = 0;     // the floor's columns, where snow lies
  int right = 0;
  bool onPicture = false;  // over a picture: marks drawn white, as they show there
};

// Whether the overlay can draw anything: false out of season, off the
// display, or with too few rows for its smallest mark.
bool draws(const Overlay& o);

// Draws the scenery over display row `row` (ROW_BYTES, as streamed): nothing
// outside rows [first, floor) after clamping to the band and the display.
// A mark that would reach outside them is left out whole, so none is cut.
// Out of line, so the display's rows and the rows kept for the cover pet come
// from one compiled copy and cannot differ.
void applyRow(const Overlay& o, int row, uint8_t out[ROW_BYTES]);

// What the overlay draws, as one word: 0 for nothing. Equal keys draw the
// same over the same frame.
uint32_t key(const Overlay& o);

}  // namespace cover_scenery
