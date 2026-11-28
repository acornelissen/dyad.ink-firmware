#pragma once

#include <BoardConfig.h>

#if FREEINK_DEVICE_DYADINK

#include <cstdint>
#include <functional>
#include <string>

#include "CoverDisplay.h"

// dip-q1f.23: the cover pet. Each page drawn on the cover display gives the
// pet a floor to stand on (keepPage and friends), and the pet is drawn over
// that page's rows above it: by the main core while awake (draw), and by the
// ULP (ulp/main.c) each minute through deep sleep. Both work out its pose with
// ulp/pet.c, so they agree. The kept rows, the floor and the chosen pet's
// poses live in the ULP's RTC memory, so they last through deep sleep.
namespace cover_pet {

struct Floor {
  int row;    // the display row under its feet; the page's rows above it are behind the pet
  int left;   // the first and last display columns it may stand on; with less room
  int right;  // than the pet is wide, it stands at `left`
};

// A floor across the whole display, on row `row`.
Floor across(int row);

// Whether a pet is chosen (SETTINGS.coverPet).
bool chosen();

// After a page is written: keeps its rows above `floor` behind the pet.
// `row` fills one display row of the page (sharp_lcd::ROW_BYTES); a row it
// cannot fill is white. A no-op with no pet chosen.
using PageRow = std::function<bool(int row, uint8_t* out)>;
void keepPage(const Floor& floor, const PageRow& row);
// The same from a frame on the SD card.
void keepFrameFile(const Floor& floor, const cover_display::Frame& frame);
// A white page, as Clock (large) and a cleared display have above their floors.
void keepWhite(const Floor& floor);

// Whether a page is kept for the pet: false after the ULP is loaded afresh,
// until a page is drawn, and false with no ULP running.
bool pageKept();

// Draws the pet as it is at `minuteOfDay` (CLOCK_MINUTE_UNKNOWN when the clock
// is not set): when its pose changed, or always with `force`, as after the
// rows under it were written over. A pet new to the display (chosen here or on
// the web, or after the ULP was loaded afresh) is adopted, so its days together
// start, and its mood is read from the SD card.
void draw(uint16_t minuteOfDay, bool force);

// Re-reads the mood's inputs (the reading log and the pet's stats) from the
// SD card, as on the way to sleep after reading.
void refreshMood();

// From a full boot, before deep sleep (settings loaded): stops the ULP drawing
// a pet when none is chosen or no page is kept for it, and sets its day.
void prepareSleep();

}  // namespace cover_pet

#endif
