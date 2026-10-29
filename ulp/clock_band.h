// The cover display's clock band (FW-07), shared by the ULP (ulp/main.c), the
// main core (diptynch/CoverClock) and the host tests: plain C that also builds
// as C++. Rows and bytes are the Sharp LS032B7DD02's: 42 bytes a line, 1 = white.
#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CLOCK_LCD_ROW_BYTES 42
#define CLOCK_LCD_HEIGHT 536
// A solid strip across the bottom of the display, white digits on black.
#define CLOCK_BAND_ROWS 72
#define CLOCK_BAND_FIRST_ROW (CLOCK_LCD_HEIGHT - CLOCK_BAND_ROWS)
#define CLOCK_GLYPH_BLANK (-1)
#define CLOCK_GLYPH_COLON 10
// FW-05: two side items, white ink, vertically centred on the band at its
// edges: book progress at the left, battery at the right. The main core
// composes them (diptynch/CoverBandSides.h); the ULP only copies them.
#define CLOCK_SIDE_ROWS 17
#define CLOCK_SIDE_BYTES 9

// The five cells (H H : M M) for a minute of the day (0..1439), 24-hour or
// 12-hour (a leading hour digit 0 is left blank).
void clock_band_glyphs(uint16_t minuteOfDay, int twelveHour, int8_t out[5]);

// Band line `row` (0..CLOCK_BAND_ROWS-1) for those cells, with the side items
// (CLOCK_SIDE_ROWS x CLOCK_SIDE_BYTES each; either may be null for none).
void clock_band_line(const int8_t glyphs[5], const uint8_t* left, const uint8_t* right, int row,
                     uint8_t out[CLOCK_LCD_ROW_BYTES]);

// The Sharp's 2-byte line header for 0-based display row `row`: mode bits on
// the first line of a burst only, then the 1-based gate line, LSB first.
void clock_band_header(int row, int firstLine, uint8_t out[2]);

#ifdef __cplusplus
}
#endif
