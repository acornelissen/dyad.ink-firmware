#pragma once

// Sample cover frames shared by the dyad.ink preview programs: the jacket's
// faces (JacketFaces.h) drawn with PreviewDraw.h, text set on a packed frame,
// a typographic jacket, a dithered picture, and the clock band over them.
// Not a test. Include it in ONE file per program, as PreviewDraw.h; the
// program links ulp/clock_band.c, and src/dyadink/CoverFrame.cpp for
// page::picturePage.
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <limits>
#include <string>
#include <vector>

#include "../dyadink_jacket/JacketFaces.h"
#include "PreviewDraw.h"
#include "clock_band.h"
#include "dyadink/CoverFrame.h"
#include "dyadink/JacketPattern.h"
#include "dyadink/JacketType.h"

namespace preview {

// JacketFaces.h's faces, drawn with PreviewDraw.h.
inline Face titleFaces[] = {Face(jacket_host::TITLE_DATA[0]), Face(jacket_host::TITLE_DATA[1]),
                            Face(jacket_host::TITLE_DATA[2])};
inline Face authorFaces[] = {Face(jacket_host::AUTHOR_DATA[0]), Face(jacket_host::AUTHOR_DATA[1])};
static_assert(std::size(titleFaces) == jacket_host::TITLE_SIZES && std::size(authorFaces) == jacket_host::AUTHOR_SIZES,
              "one drawing face per JacketFaces.h face");

namespace page {

constexpr int WIDTH = cover_frame::WIDTH;
constexpr int HEIGHT = cover_frame::HEIGHT;
constexpr int ROW_BYTES = cover_frame::ROW_BYTES;
static_assert(ROW_BYTES == CLOCK_LCD_ROW_BYTES && HEIGHT == CLOCK_LCD_HEIGHT, "the band's rows are a frame's");

using Frame = std::vector<uint8_t>;  // HEIGHT rows of ROW_BYTES, 1 = white

inline Frame whitePage() { return Frame(static_cast<size_t>(HEIGHT) * ROW_BYTES, 0xFF); }

inline bool white(const Frame& f, const int x, const int y) { return (f[y * ROW_BYTES + x / 8] >> (7 - x % 8)) & 1; }

inline void drawText(Face& face, Frame& f, const int x, const int y, const std::string& text) {
  preview::drawText(face, plotPacked(f, WIDTH, HEIGHT, ROW_BYTES), x, y, text);
}

inline int lineHeight(const Face& face) { return face.data->advanceY; }

// Greedy word wrap to `width`, each line drawn from `x`, or centred; lines
// past `maxLines` are left out. Returns the row under the last line.
inline int drawParagraph(Face& face, Frame& f, const int x, int y, const int width, const std::string& text,
                         const bool centred, const int maxLines = std::numeric_limits<int>::max()) {
  std::string line;
  size_t start = 0;
  int lines = 0;
  const auto flush = [&] {
    if (lines++ >= maxLines) return;
    const int w = jacket_host::width(face.font, line);
    drawText(face, f, centred ? (WIDTH - w) / 2 : x, y, line);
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

// CoverInfo.cpp's buildJacketFrame, as JacketPreview.cpp draws it.
inline Frame jacketPage() {
  using namespace jacket;
  const Plan plan = jacket::plan("Wuthering Heights", "Emily Bronte", "/Books/wuthering.epub", jacket_host::Faces{});
  Frame f = whitePage();
  for (size_t i = 0; i < plan.titleLines.size(); ++i) {
    drawText(titleFaces[plan.titleSize], f, MARGIN, plan.layout.titleTop + static_cast<int>(i) * plan.titleLeading,
             plan.titleLines[i]);
  }
  if (!plan.author.empty()) drawText(authorFaces[plan.authorSize], f, MARGIN, plan.layout.authorTop, plan.author);
  uint8_t row[ROW_BYTES];
  for (int y = 0; y < HEIGHT; ++y) {
    if (artRow(plan.pattern, plan.layout.fieldRows, y, row)) memcpy(&f[y * ROW_BYTES], row, ROW_BYTES);
  }
  return f;
}

// A picture cover: soft light and dark shapes, dark low down, dithered as a
// real cover is. `rightLight` lightens it from none at the left edge to that
// much (of white) at the right.
inline Frame picturePage(const float rightLight) {
  Frame f = whitePage();
  const auto source = [rightLight](const int y, uint8_t* grey) {
    for (int x = 0; x < WIDTH; ++x) {
      const float dx = (x - 120.0f) / 150, dy = (y - 200.0f) / 220;
      const float sun = std::exp(-(dx * dx + dy * dy) * 2.5f);
      const float hill = y > 380 + 40 * std::sin(x / 50.0f) ? 0.35f : 0.0f;
      const float v = 0.25f + 0.7f * sun - hill + rightLight * static_cast<float>(x) / WIDTH;
      grey[x] = static_cast<uint8_t>(std::fmax(0, std::fmin(255, v * 255)));
    }
    return true;
  };
  const auto sink = [&f](const int y, const uint8_t* row) {
    memcpy(&f[y * ROW_BYTES], row, ROW_BYTES);
    return true;
  };
  cover_frame::render(WIDTH, HEIGHT, cover_frame::Fit::Fill, source, sink);
  return f;
}

// Frame row `y`, at or under CLOCK_BAND_FIRST_ROW, as the clock band at 10:24
// draws it: the digits, then the date's rows left black.
inline void bandLine(const int y, uint8_t line[ROW_BYTES]) {
  int8_t cells[5];
  clock_band_glyphs(10 * 60 + 24, 0, cells);
  const int bandRow = y - CLOCK_BAND_FIRST_ROW;
  if (bandRow < CLOCK_BAND_ROWS) {
    clock_band_line(cells, nullptr, nullptr, bandRow, line);
  } else {
    memset(line, 0, ROW_BYTES);
  }
}

inline void bandOver(Frame& f) {
  for (int y = CLOCK_BAND_FIRST_ROW; y < HEIGHT; ++y) bandLine(y, &f[y * ROW_BYTES]);
}

// bandOver for a one-byte-per-pixel image (PreviewDraw.h's Image, 1 = ink).
inline void bandOverImage(Image& image) {
  uint8_t line[ROW_BYTES];
  for (int y = CLOCK_BAND_FIRST_ROW; y < HEIGHT; ++y) {
    bandLine(y, line);
    for (int x = 0; x < WIDTH; ++x) image[y * WIDTH + x] = ((line[x / 8] >> (7 - x % 8)) & 1) ? 0 : 1;
  }
}

}  // namespace page
}  // namespace preview
