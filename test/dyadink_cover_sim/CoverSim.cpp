// The cover display's ULP overlays, the clock band and the pet, drawn by the
// firmware's own code over a captured frame: CMD:SCREENSHOT_C reads the frame
// file, which never holds them. Not a test: the host test project's
// DyadinkCoverSim target, driven by scripts/cover_sim.py (`mise run cover-sim`).
//   DyadinkCoverSim band|bar|large IN.raw|- OUT.raw FRAME FLIP X
// band: the band, the pet on it; bar: the band, the pet on Book info's bar;
// large: the whole Clock (large) page, the pet on the hours. Frames are raw
// Sharp rows (42 bytes, 1 = white). X is the pet's left edge, -1 for the
// floor's left end; FRAME is a PET_FRAME_*, FLIP 1 faces it left.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <vector>

#include "CoverBandSides.h"
#include "CoverDate.h"
#include "clock_band.h"
#include "dyadink/PetSprites.h"
#include "pet.h"

namespace {
constexpr int W = 336, H = 536, RB = CLOCK_LCD_ROW_BYTES;
constexpr int MINUTE = 17 * 60 + 20;

bool black(const std::vector<uint8_t>& f, int x, int y) { return !((f[y * RB + x / 8] >> (7 - x % 8)) & 1); }

void dateText(char out[cover_date::TEXT_BYTES]) {
  tm t{};
  t.tm_mday = 23;
  t.tm_mon = 11;
  t.tm_year = 2026 - 1900;
  cover_date::text(t, out);
}
}  // namespace

int main(int argc, char** argv) {
  if (argc != 7) {
    fprintf(stderr, "usage: DyadinkCoverSim band|bar|large IN.raw|- OUT.raw FRAME FLIP X\n");
    return 2;
  }
  const char* mode = argv[1];
  std::vector<uint8_t> f(RB * H, 0xFF);
  if (strcmp(argv[2], "-") != 0) {
    FILE* in = fopen(argv[2], "rb");
    if (!in || fread(f.data(), 1, f.size(), in) != f.size()) return 1;
    fclose(in);
  }
  uint8_t left[cover_band_sides::IMAGE_BYTES], right[cover_band_sides::IMAGE_BYTES];
  cover_band_sides::goal(60, 4, left);
  cover_band_sides::battery(87, false, right);
  int8_t glyphs[5];
  clock_band_glyphs(MINUTE, 0, glyphs);
  char date[cover_date::TEXT_BYTES];
  dateText(date);

  int floorRow = CLOCK_BAND_FIRST_ROW, floorLeft = 0, floorRight = W;
  if (strcmp(mode, "large") == 0) {
    for (int y = 0; y < H; ++y) {
      uint8_t* out = &f[y * RB];
      if (y >= CLOCK_LARGE_HOURS_ROW && y < CLOCK_LARGE_HOURS_ROW + CLOCK_LARGE_DIGIT_ROWS) {
        clock_large_line(glyphs[0], glyphs[1], y - CLOCK_LARGE_HOURS_ROW, out);
      } else if (y >= CLOCK_LARGE_MINUTES_ROW && y < CLOCK_LARGE_MINUTES_ROW + CLOCK_LARGE_DIGIT_ROWS) {
        clock_large_line(glyphs[3], glyphs[4], y - CLOCK_LARGE_MINUTES_ROW, out);
      } else if (y >= CLOCK_LARGE_DATE_ROW && y < CLOCK_LARGE_DATE_ROW + CLOCK_DATE_TEXT_ROWS) {
        cover_date::line(date, y - CLOCK_LARGE_DATE_ROW, false, out);
      } else if (y >= CLOCK_LARGE_STRIP_ROW && y < CLOCK_LARGE_STRIP_ROW + CLOCK_SIDE_ROWS) {
        cover_band_sides::largeStripLine(left, right, y - CLOCK_LARGE_STRIP_ROW, out);
      } else {
        memset(out, 0xFF, RB);
      }
    }
    floorRow = CLOCK_LARGE_HOURS_ROW;
    floorLeft = CLOCK_LARGE_LEFT * 8;
    floorRight = (CLOCK_LARGE_LEFT + 2 * CLOCK_LARGE_DIGIT_BYTES) * 8;
  } else {
    if (strcmp(mode, "bar") == 0) {
      // Book info's bar: its outline's top row, 24 px margins, the fill inside.
      for (int y = 200; y < CLOCK_BAND_FIRST_ROW && floorRow == CLOCK_BAND_FIRST_ROW; ++y) {
        bool all = true;
        for (int x = 24; x < W - 24 && all; ++x) all = black(f, x, y);
        if (all) floorRow = y;
      }
      if (floorRow == CLOCK_BAND_FIRST_ROW) {
        fprintf(stderr, "no progress bar found\n");
        return 1;
      }
      floorLeft = 24;
      int x = 28;
      while (x < W - 28 && black(f, x, floorRow + 7)) ++x;
      floorRight = x;
    }
    for (int r = 0; r < CLOCK_BAND_ROWS; ++r)
      clock_band_line(glyphs, left, right, r, &f[(CLOCK_BAND_FIRST_ROW + r) * RB]);
    for (int r = 0; r < CLOCK_BAND_DATE_ROWS; ++r) cover_date::line(date, r, true, &f[(CLOCK_BAND_DATE_ROW + r) * RB]);
  }

  int x = atoi(argv[6]);
  if (x < 0) x = floorLeft;
  if (x > floorRight - PET_WIDTH) x = floorRight - PET_WIDTH;
  const pet_pose pose{static_cast<uint8_t>(atoi(argv[4])), static_cast<uint8_t>(atoi(argv[5])),
                      static_cast<int16_t>(x)};
  const int top = floorRow - PET_HEIGHT;
  for (int r = 0; r < PET_HEIGHT; ++r) {
    uint8_t bg[RB];
    memcpy(bg, &f[(top + r) * RB], RB);
    pet_strip_line(&pet_sprites::SPRITES[PET_BENNY - 1][0][0], &pose, r, bg, &f[(top + r) * RB]);
  }
  FILE* out = fopen(argv[3], "wb");
  if (!out || fwrite(f.data(), 1, f.size(), out) != f.size()) return 1;
  fclose(out);
  printf("%s: floor row %d, %d..%d, pet x %d\n", argv[3], floorRow, floorLeft, floorRight, x);
  return 0;
}
