// dip-q1f.35: writes the cover's dust and cobwebs as PNGs for the owner to
// judge, drawn by the firmware's own overlay (CoverDust.h) over three sample
// frames: a text page (Last line read, with the pet's strip and the band kept
// clear), a typographic jacket (JacketPattern.h, JacketType.h) under the band,
// and a dithered picture (cover_frame::render) with no band, set and written
// with the shared preview helpers (PreviewDraw.h, PreviewPages.h). Not a
// test: the host test project's DyadinkDustPreview target, which needs zlib
// (for the PNGs).
// `mise run dust-preview` builds and runs it; by hand:
//   DyadinkDustPreview <output directory>
// Each sample gets NAME-dayNN.png for days 0 (clean), 3, 7, 14 and 21, and
// sheet.png shows them all, a sample to a row.
#include <cstdio>
#include <cstring>
#include <iterator>
#include <string>
#include <vector>

#include "PreviewPages.h"
#include "clock_band.h"
#include "dyadink/CoverDust.h"
#include "pet.h"

namespace {
constexpr int W = cover_dust::WIDTH;
constexpr int H = cover_dust::HEIGHT;
constexpr int ROW_BYTES = cover_dust::ROW_BYTES;
namespace page = preview::page;
using page::Frame;
using preview::authorFaces;
using preview::titleFaces;
static_assert(W == page::WIDTH && H == page::HEIGHT, "the dust is a frame's size");

// CoverInfo.cpp's Last line read page: the title, then the line, left-aligned.
Frame textPage() {
  Frame f = page::whitePage();
  int y = page::drawParagraph(titleFaces[0], f, 24, 48, W - 48, "Middlemarch", true);
  y = page::drawParagraph(authorFaces[0], f, 24, y + 16, W - 48, "George Eliot", true);
  page::drawParagraph(
      authorFaces[0], f, 24, y + 40, W - 48,
      "But the effect of her being on those around her was incalculably diffusive: for the growing good "
      "of the world is partly dependent on unhistoric acts; and that things are not so ill with you and me "
      "as they might have been, is half owing to the number who lived faithfully a hidden life, and rest "
      "in unvisited tombs.",
      false);
  return f;
}

struct Sample {
  const char* name;
  Frame frame;
  bool band;
  int petFloor;  // the pet's floor row, 0 for no pet
};
}  // namespace

int main(const int argc, char** argv) {
  if (argc != 2) {
    fprintf(stderr, "usage: %s <output directory>\n", argv[0]);
    return 2;
  }
  const std::string dir = argv[1];
  Sample samples[] = {
      {"text", textPage(), true, CLOCK_BAND_FIRST_ROW},
      {"jacket", page::jacketPage(), true, 0},
      {"picture", page::picturePage(0.0f), false, H},
  };
  constexpr int DAYS[] = {0, 3, 7, 14, 21};
  constexpr int COLUMNS = static_cast<int>(std::size(DAYS)), GUTTER = 16;
  constexpr int ROWS = static_cast<int>(std::size(samples));
  const int sheetW = COLUMNS * W + (COLUMNS + 1) * GUTTER;
  const int sheetH = ROWS * H + (ROWS + 1) * GUTTER;
  std::vector<uint8_t> sheet(static_cast<size_t>(sheetW) * sheetH, 160);
  constexpr uint32_t SEED = 20420;  // a reading day
  for (int s = 0; s < ROWS; ++s) {
    for (int d = 0; d < COLUMNS; ++d) {
      cover_dust::Overlay dust;
      dust.level = cover_dust::level(DAYS[d]);
      dust.seed = SEED;
      if (samples[s].band) cover_dust::keepClear(dust, CLOCK_BAND_FIRST_ROW, H - CLOCK_BAND_FIRST_ROW);
      if (samples[s].petFloor > 0) cover_dust::keepClear(dust, samples[s].petFloor - PET_HEIGHT, PET_HEIGHT);
      Frame f = samples[s].frame;
      for (int y = 0; y < H; ++y) cover_dust::applyRow(dust, y, &f[y * ROW_BYTES]);
      if (samples[s].band) page::bandOver(f);
      std::vector<uint8_t> grey(static_cast<size_t>(W) * H);
      for (int y = 0; y < H; ++y) {
        for (int x = 0; x < W; ++x) grey[y * W + x] = page::white(f, x, y) ? 255 : 0;
      }
      char name[256];
      snprintf(name, sizeof(name), "%s/%s-day%02d.png", dir.c_str(), samples[s].name, DAYS[d]);
      if (!preview::writePng(name, grey, W, H)) {
        fprintf(stderr, "cannot write %s\n", name);
        return 1;
      }
      // The dust alone, on white, for its share of the page's middle and edges.
      int middle = 0, middleInk = 0, edge = 0, edgeInk = 0;
      cover_dust::Overlay alone;
      alone.level = dust.level;
      alone.seed = dust.seed;
      uint8_t row[ROW_BYTES];
      for (int y = 0; y < H; ++y) {
        memset(row, 0xFF, sizeof(row));
        cover_dust::applyRow(alone, y, row);
        for (int x = 0; x < W; ++x) {
          const bool inked = !((row[x / 8] >> (7 - x % 8)) & 1);
          const bool inMiddle = x >= 64 && x < W - 64 && y >= 64 && y < H - 64;
          (inMiddle ? middle : edge) += 1;
          (inMiddle ? middleInk : edgeInk) += inked;
        }
      }
      printf("%s: middle %.2f%%, edges %.2f%%\n", name, 100.0 * middleInk / middle, 100.0 * edgeInk / edge);
      const int left = GUTTER + d * (W + GUTTER);
      const int top = GUTTER + s * (H + GUTTER);
      for (int y = 0; y < H; ++y) memcpy(&sheet[(top + y) * sheetW + left], &grey[y * W], W);
    }
  }
  const std::string sheetPath = dir + "/sheet.png";
  if (!preview::writePng(sheetPath, sheet, sheetW, sheetH)) return 1;
  printf("%s\n", sheetPath.c_str());
  return 0;
}
