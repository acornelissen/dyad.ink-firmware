#pragma once

#include <cstddef>
#include <cstdint>

// Command encoding for the Sharp LS032B7DD02 memory LCD (dyad.ink cover
// display), from Sharp LD-29205C figures 6-7 and 6-8 and table 6-5, cross-checked
// against LovyanGFX's LS032B7DD02 path (Panel_SharpLCD.inl, BSD licence). Bytes
// go out MSB first on SPI mode 0, at most 2 MHz.
//
// A multi-line update is, per line, a 16-bit header then 336 data bits:
//   header = [M0 M1 M2 dummy dummy dummy AG0 AG1 | AG2 .. AG9]
// M0 = 1 (update) on the first line only; later lines carry 6 dummy bits there.
// AG0..AG9 is the 1-based gate line, least significant bit first. Data bit D0
// is the leftmost pixel, 1 = white. After the last line, 16 dummy clocks.
namespace sharp_lcd {

constexpr int WIDTH = 336;
constexpr int HEIGHT = 536;
constexpr int ROW_BYTES = WIDTH / 8;
constexpr int LINE_BYTES = 2 + ROW_BYTES;

// All clear (figure 6-8): M0 = 0, M2 = 1, then at least 13 dummy clocks.
constexpr uint8_t ALL_CLEAR[2] = {0x20, 0x00};

// The two header bytes for gate line `line` (1..HEIGHT).
inline void lineHeader(const int line, const bool first, uint8_t* out) {
  uint16_t address = 0;  // AG0 lands in bit 9 of the 10-bit field, AG9 in bit 0
  for (int bit = 0; bit < 10; ++bit) {
    if (line & (1 << bit)) address |= static_cast<uint16_t>(1u << (9 - bit));
  }
  const uint16_t header = static_cast<uint16_t>((first ? 0x8000u : 0u) | address);
  out[0] = static_cast<uint8_t>(header >> 8);
  out[1] = static_cast<uint8_t>(header);
}

constexpr size_t burstBytes(const int lines) { return static_cast<size_t>(lines) * LINE_BYTES + 2; }

// Encodes `lines` rows starting at 0-based row `firstRow` (gate line firstRow+1)
// as one update burst, sent with SCS held high. `rows` holds ROW_BYTES per row.
inline void encodeBurst(const int firstRow, const int lines, const uint8_t* rows, uint8_t* out) {
  for (int i = 0; i < lines; ++i) {
    uint8_t* line = out + static_cast<size_t>(i) * LINE_BYTES;
    lineHeader(firstRow + i + 1, i == 0, line);
    for (int b = 0; b < ROW_BYTES; ++b) line[2 + b] = rows[static_cast<size_t>(i) * ROW_BYTES + b];
  }
  out[static_cast<size_t>(lines) * LINE_BYTES] = 0x00;
  out[static_cast<size_t>(lines) * LINE_BYTES + 1] = 0x00;
}

}  // namespace sharp_lcd
