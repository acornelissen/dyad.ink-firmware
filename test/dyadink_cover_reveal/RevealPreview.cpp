// dip-q1f.29: writes the cover that wears in as PNGs for the owner to judge,
// drawn by the firmware's own overlay (CoverReveal.h) over a dithered picture
// cover with its title (cover_frame::render, PreviewPages.h), at several
// progress values, with the clock band over it as Cover and clock has it.
// Not a test: the host test project's DyadinkRevealPreview target, which
// needs zlib (for the PNGs).
// `mise run reveal-preview` builds and runs it; by hand:
//   DyadinkRevealPreview <output directory>
// Each progress value gets reveal-NNN.png, and sheet.png shows them in a row.
#include <cstdio>
#include <cstring>
#include <iterator>
#include <string>
#include <vector>

#include "PreviewPages.h"
#include "clock_band.h"
#include "dyadink/CoverReveal.h"

namespace {
constexpr int W = cover_reveal::WIDTH;
constexpr int H = cover_reveal::HEIGHT;
constexpr int ROW_BYTES = cover_reveal::ROW_BYTES;
namespace page = preview::page;
using page::Frame;
static_assert(W == page::WIDTH && H == page::HEIGHT, "the reveal is a frame's size");

// A picture cover with its title and author set in a white panel at the top.
Frame coverPage() {
  Frame f = page::picturePage(0.0f);
  for (int y = 28; y < 150; ++y) memset(&f[y * ROW_BYTES + 3], 0xFF, ROW_BYTES - 6);
  const int y = page::drawParagraph(preview::titleFaces[0], f, 24, 40, W - 48, "The Mill on the Floss", true);
  page::drawParagraph(preview::authorFaces[0], f, 24, y + 8, W - 48, "George Eliot", true);
  return f;
}
}  // namespace

int main(const int argc, char** argv) {
  if (argc != 2) {
    fprintf(stderr, "usage: %s <output directory>\n", argv[0]);
    return 2;
  }
  const std::string dir = argv[1];
  constexpr int PERCENTS[] = {0, 10, 25, 50, 75, 100};
  constexpr int COLUMNS = static_cast<int>(std::size(PERCENTS)), GUTTER = 16;
  const int sheetW = COLUMNS * W + (COLUMNS + 1) * GUTTER;
  const int sheetH = H + 2 * GUTTER;
  std::vector<uint8_t> sheet(static_cast<size_t>(sheetW) * sheetH, 160);
  const Frame cover = coverPage();
  const uint32_t seed = cover_reveal::seedFor("/.crosspoint/epub_123/cover_lcd_fill.bin");
  for (int c = 0; c < COLUMNS; ++c) {
    const cover_reveal::Overlay reveal{PERCENTS[c], seed};
    Frame f = cover;
    for (int y = 0; y < H; ++y) cover_reveal::applyRow(reveal, y, &f[y * ROW_BYTES]);
    page::bandOver(f);
    std::vector<uint8_t> grey(static_cast<size_t>(W) * H);
    int ink = 0, coverInk = 0;
    for (int y = 0; y < H; ++y) {
      for (int x = 0; x < W; ++x) {
        grey[y * W + x] = page::white(f, x, y) ? 255 : 0;
        if (y < CLOCK_BAND_FIRST_ROW) {
          ink += !page::white(f, x, y);
          coverInk += !page::white(cover, x, y);
        }
      }
    }
    char name[256];
    snprintf(name, sizeof(name), "%s/reveal-%03d.png", dir.c_str(), PERCENTS[c]);
    if (!preview::writePng(name, grey, W, H)) {
      fprintf(stderr, "cannot write %s\n", name);
      return 1;
    }
    printf("%s: %.1f%% of the cover's ink (kept share %.1f%%)\n", name, 100.0 * ink / coverInk,
           100.0 * cover_reveal::kept(PERCENTS[c]) / cover_reveal::FULL);
    const int left = GUTTER + c * (W + GUTTER);
    for (int y = 0; y < H; ++y) memcpy(&sheet[(GUTTER + y) * sheetW + left], &grey[y * W], W);
  }
  const std::string sheetPath = dir + "/sheet.png";
  if (!preview::writePng(sheetPath, sheet, sheetW, sheetH)) return 1;
  printf("%s\n", sheetPath.c_str());
  return 0;
}
