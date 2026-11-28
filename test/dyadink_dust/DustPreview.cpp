// dip-q1f.35: writes the cover's dust and cobwebs as PNGs for the owner to
// judge, drawn by the firmware's own overlay (CoverDust.h) over three sample
// frames: a text page (Last line read, with the pet's strip and the band kept
// clear), a typographic jacket (JacketPattern.h, JacketType.h) under the band,
// and a dithered picture (cover_frame::render) with no band, set and written
// with the shared preview helpers (PreviewDraw.h). Not a test: the host test
// project's DyadinkDustPreview target, which needs zlib (for the PNGs).
// `mise run dust-preview` builds and runs it; by hand:
//   DyadinkDustPreview <output directory>
// Each sample gets NAME-dayNN.png for days 0 (clean), 3, 7, 14 and 21, and
// sheet.png shows them all, a sample to a row.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <string>
#include <vector>

#include "../dyadink_jacket/JacketFaces.h"
#include "PreviewDraw.h"
#include "clock_band.h"
#include "dyadink/CoverDust.h"
#include "dyadink/CoverFrame.h"
#include "dyadink/JacketPattern.h"
#include "dyadink/JacketType.h"
#include "pet.h"

namespace {
constexpr int W = cover_dust::WIDTH;
constexpr int H = cover_dust::HEIGHT;
constexpr int ROW_BYTES = cover_dust::ROW_BYTES;
using Frame = std::vector<uint8_t>;  // H rows of ROW_BYTES, 1 = white

// JacketFaces.h's faces, drawn with PreviewDraw.h.
preview::Face titleFaces[] = {preview::Face(jacket_host::TITLE_DATA[0]), preview::Face(jacket_host::TITLE_DATA[1]),
                              preview::Face(jacket_host::TITLE_DATA[2])};
preview::Face authorFaces[] = {preview::Face(jacket_host::AUTHOR_DATA[0]), preview::Face(jacket_host::AUTHOR_DATA[1])};

bool white(const Frame& f, const int x, const int y) { return (f[y * ROW_BYTES + x / 8] >> (7 - x % 8)) & 1; }

void drawText(preview::Face& face, Frame& f, const int x, const int y, const std::string& text) {
  preview::drawText(face, preview::plotPacked(f, W, H, ROW_BYTES), x, y, text);
}

int lineHeight(const preview::Face& face) { return face.data->advanceY; }

// Greedy word wrap to `width`, each line drawn from `x`, or centred.
int drawParagraph(preview::Face& face, Frame& f, const int x, int y, const int width, const std::string& text,
                  const bool centred) {
  std::string line;
  size_t start = 0;
  const auto flush = [&] {
    const int w = jacket_host::width(face.font, line);
    drawText(face, f, centred ? (W - w) / 2 : x, y, line);
    y += lineHeight(face);
    line.clear();
  };
  while (start < text.size()) {
    size_t end = text.find(' ', start);
    if (end == std::string::npos) end = text.size();
    const std::string word = text.substr(start, end - start);
    const std::string tried = line.empty() ? word : line + " " + word;
    if (!line.empty() && jacket_host::width(face.font, tried) > width) {
      flush();
      line = word;
    } else {
      line = tried;
    }
    start = end + 1;
  }
  if (!line.empty()) flush();
  return y;
}

// CoverInfo.cpp's Last line read page: the title, then the line, left-aligned.
Frame textPage() {
  Frame f(static_cast<size_t>(H) * ROW_BYTES, 0xFF);
  int y = drawParagraph(titleFaces[0], f, 24, 48, W - 48, "Middlemarch", true);
  y = drawParagraph(authorFaces[0], f, 24, y + 16, W - 48, "George Eliot", true);
  drawParagraph(authorFaces[0], f, 24, y + 40, W - 48,
                "But the effect of her being on those around her was incalculably diffusive: for the growing good "
                "of the world is partly dependent on unhistoric acts; and that things are not so ill with you and me "
                "as they might have been, is half owing to the number who lived faithfully a hidden life, and rest "
                "in unvisited tombs.",
                false);
  return f;
}

// CoverInfo.cpp's buildJacketFrame, as JacketPreview.cpp draws it.
Frame jacketPage() {
  using namespace jacket;
  const Plan plan = jacket::plan("Wuthering Heights", "Emily Bronte", "/Books/wuthering.epub", jacket_host::Faces{});
  Frame f(static_cast<size_t>(H) * ROW_BYTES, 0xFF);
  for (size_t i = 0; i < plan.titleLines.size(); ++i) {
    drawText(titleFaces[plan.titleSize], f, MARGIN, plan.layout.titleTop + static_cast<int>(i) * plan.titleLeading,
             plan.titleLines[i]);
  }
  if (!plan.author.empty()) drawText(authorFaces[plan.authorSize], f, MARGIN, plan.layout.authorTop, plan.author);
  uint8_t row[ROW_BYTES];
  for (int y = 0; y < H; ++y) {
    if (artRow(plan.pattern, plan.layout.fieldRows, y, row)) memcpy(&f[y * ROW_BYTES], row, ROW_BYTES);
  }
  return f;
}

// A picture cover: soft light and dark shapes, dithered as a real cover is.
Frame picturePage() {
  Frame f(static_cast<size_t>(H) * ROW_BYTES, 0xFF);
  const auto source = [](const int y, uint8_t* grey) {
    for (int x = 0; x < W; ++x) {
      const float dx = (x - 120.0f) / 150, dy = (y - 200.0f) / 220;
      const float sun = std::exp(-(dx * dx + dy * dy) * 2.5f);
      const float hill = y > 380 + 40 * std::sin(x / 50.0f) ? 0.35f : 0.0f;
      const float v = 0.25f + 0.7f * sun - hill;
      grey[x] = static_cast<uint8_t>(std::fmax(0, std::fmin(255, v * 255)));
    }
    return true;
  };
  const auto sink = [&f](const int y, const uint8_t* row) {
    memcpy(&f[y * ROW_BYTES], row, ROW_BYTES);
    return true;
  };
  cover_frame::render(W, H, cover_frame::Fit::Fill, source, sink);
  return f;
}

void bandOver(Frame& f) {
  int8_t cells[5];
  clock_band_glyphs(10 * 60 + 24, 0, cells);
  for (int y = CLOCK_BAND_FIRST_ROW; y < H; ++y) {
    const int bandRow = y - CLOCK_BAND_FIRST_ROW;
    if (bandRow < CLOCK_BAND_ROWS) {
      clock_band_line(cells, nullptr, nullptr, bandRow, &f[y * ROW_BYTES]);
    } else {
      memset(&f[y * ROW_BYTES], 0, ROW_BYTES);  // the date's rows, left black as JacketPreview does
    }
  }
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
      {"jacket", jacketPage(), true, 0},
      {"picture", picturePage(), false, H},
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
      if (samples[s].band) bandOver(f);
      std::vector<uint8_t> grey(static_cast<size_t>(W) * H);
      for (int y = 0; y < H; ++y) {
        for (int x = 0; x < W; ++x) grey[y * W + x] = white(f, x, y) ? 255 : 0;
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
