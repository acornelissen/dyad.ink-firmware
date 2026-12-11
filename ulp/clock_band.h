// The cover display's clock band (FW-07), shared by the ULP (ulp/main.c), the
// main core (dyadink/CoverClock) and the host tests: plain C that also builds
// as C++. Rows and bytes are the Sharp LS032B7DD02's: 42 bytes a line, 1 = white.
#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CLOCK_LCD_ROW_BYTES 42
#define CLOCK_LCD_HEIGHT 536
// A solid strip across the bottom of the display, white digits on black: the
// clock's rows, which the ULP redraws, over the date's, which only the main
// core draws (it wakes at midnight for them).
#define CLOCK_BAND_ROWS 72
#define CLOCK_DATE_TEXT_ROWS 19  // dyadink/CoverDateFont.h's ROWS
#define CLOCK_BAND_DATE_ROWS 26  // the date's text and the air under it
#define CLOCK_BAND_FIRST_ROW (CLOCK_LCD_HEIGHT - CLOCK_BAND_ROWS - CLOCK_BAND_DATE_ROWS)
#define CLOCK_BAND_DATE_ROW (CLOCK_LCD_HEIGHT - CLOCK_BAND_DATE_ROWS)
#define CLOCK_GLYPH_BLANK (-1)
#define CLOCK_GLYPH_COLON 10
#define CLOCK_GLYPH_DASH 11  // a digit cell's dash: no valid time
// A minute of the day for a clock with no valid time: shown as --:--.
#define CLOCK_MINUTE_UNKNOWN 0xFFFF
// FW-05: two side items, white ink, vertically centred on the band's clock
// rows at its edges: book progress at the left, battery at the right, each an
// icon over its number. The main core composes them (dyadink/CoverBandSides.h);
// the ULP only copies them.
#define CLOCK_SIDE_ROWS 36
#define CLOCK_SIDE_BYTES 9

// What the ULP redraws each minute (FW-04): nothing, the band, or the Clock
// (large) layout's digits.
#define CLOCK_MODE_OFF 0
#define CLOCK_MODE_BAND 1
#define CLOCK_MODE_LARGE 2

// Clock (large): HH stacked over MM, the band's digits at 3x, black on white,
// then the date and the side items as lines the main core draws. The block is
// centred on the display.
#define CLOCK_LARGE_SCALE 3
#define CLOCK_LARGE_DIGIT_ROWS 135  // 3 x the atlas's 45 rows
#define CLOCK_LARGE_DIGIT_BYTES 15  // 3 x its 5 bytes
#define CLOCK_LARGE_LEFT ((CLOCK_LCD_ROW_BYTES - 2 * CLOCK_LARGE_DIGIT_BYTES) / 2)
#define CLOCK_LARGE_GAP 24        // between HH and MM
#define CLOCK_LARGE_DATE_GAP 28   // between MM and the date
#define CLOCK_LARGE_STRIP_GAP 28  // between the date and the strip
#define CLOCK_LARGE_TOP                                                                                              \
  ((CLOCK_LCD_HEIGHT - (2 * CLOCK_LARGE_DIGIT_ROWS + CLOCK_LARGE_GAP + CLOCK_LARGE_DATE_GAP + CLOCK_DATE_TEXT_ROWS + \
                        CLOCK_LARGE_STRIP_GAP + CLOCK_SIDE_ROWS)) /                                                  \
   2)
#define CLOCK_LARGE_HOURS_ROW CLOCK_LARGE_TOP
#define CLOCK_LARGE_MINUTES_ROW (CLOCK_LARGE_HOURS_ROW + CLOCK_LARGE_DIGIT_ROWS + CLOCK_LARGE_GAP)
#define CLOCK_LARGE_DATE_ROW (CLOCK_LARGE_MINUTES_ROW + CLOCK_LARGE_DIGIT_ROWS + CLOCK_LARGE_DATE_GAP)
#define CLOCK_LARGE_STRIP_ROW (CLOCK_LARGE_DATE_ROW + CLOCK_DATE_TEXT_ROWS + CLOCK_LARGE_STRIP_GAP)

// The five cells (H H : M M) for a minute of the day (0..1439), 24-hour or
// 12-hour (a leading hour digit 0 is left blank). Any other minute, such as
// CLOCK_MINUTE_UNKNOWN, gives dashes: --:--.
void clock_band_glyphs(uint16_t minuteOfDay, int twelveHour, int8_t out[5]);

// Band line `row` (0..CLOCK_BAND_ROWS-1) for those cells, with the side items
// (CLOCK_SIDE_ROWS x CLOCK_SIDE_BYTES each; either may be null for none).
void clock_band_line(const int8_t glyphs[5], const uint8_t* left, const uint8_t* right, int row,
                     uint8_t out[CLOCK_LCD_ROW_BYTES]);

// Row `row` (0..CLOCK_GLYPH_ROWS-1) of digit `glyph` (0-9) or CLOCK_GLYPH_DASH,
// CLOCK_DIGIT_BYTES of 1 = ink, or of CLOCK_GLYPH_COLON, its first
// CLOCK_COLON_BYTES; null for any other glyph.
const uint8_t* clock_glyph_row(int glyph, int row);

// Line `row` (0..CLOCK_LARGE_DIGIT_ROWS-1) of a digit pair (cells 0 and 1 of
// clock_band_glyphs for the hours, 3 and 4 for the minutes) at 3x.
void clock_large_line(int8_t first, int8_t second, int row, uint8_t out[CLOCK_LCD_ROW_BYTES]);

// The Sharp's 2-byte line header for 0-based display row `row`: mode bits on
// the first line of a burst only, then the 1-based gate line, LSB first.
void clock_band_header(int row, int firstLine, uint8_t out[2]);

#ifdef __cplusplus
}
#endif
