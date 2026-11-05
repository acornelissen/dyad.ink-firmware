#pragma once

#include <array>

#include "LogoWordmark.h"

class GfxRenderer;

// dip-7cg.26, dip-7cg.27: the dyad.ink lockup in 1-bit: the mark (two panels
// either side of a thin hinge line) above the wordmark (LogoWordmark.h). The
// mark's geometry is the chosen design's on the cover display mock-up: a 120
// unit box, panels at x 24 and 65, 31 x 84 from y 18, stroked 5, and a hinge
// 2 wide at x 59. Drawn this way from about 100 px up; the design draws the
// small sizes (64 px and under) with heavier strokes of their own.
namespace dyad_logo {

struct Rect {
  int x, y, w, h;
};

// The mark's filled rectangles for a box `size` px square, with its top left
// at (0, 0): each panel's outline as four bars, then the hinge.
struct Mark {
  std::array<Rect, 9> rects;
  int inkTop, inkBottom;  // the rows the ink spans
};

constexpr int scale(const int units, const int size) { return (units * size + 60) / 120; }

constexpr Mark mark(const int size) {
  Mark m{};
  const int stroke = scale(5, size) < 1 ? 1 : scale(5, size);
  const int half = stroke / 2;
  // Panel A from the design's units; panel B its mirror image about the box's
  // centre line, where the hinge sits, so rounding cannot make them differ.
  const int left = scale(24, size) - half;
  const int top = scale(18, size) - half;
  const int w = scale(31, size) + stroke;
  const int h = scale(84, size) + stroke;
  int i = 0;
  for (const int x : {left, size - left - w}) {
    m.rects[i++] = {x, top, w, stroke};
    m.rects[i++] = {x, top + h - stroke, w, stroke};
    m.rects[i++] = {x, top, stroke, h};
    m.rects[i++] = {x + w - stroke, top, stroke, h};
  }
  const int hingeW = scale(2, size) < 1 ? 1 : scale(2, size);
  m.rects[i] = {(size - hingeW) / 2, top, hingeW, h};
  m.inkTop = top;
  m.inkBottom = top + h;
  return m;
}

constexpr int GAP = 28;  // mark ink to wordmark

// The lockup's height for a mark of `markSize`: mark ink, gap, wordmark.
int lockupHeight(int markSize);

// Draws the lockup in black, centred on `centreX`, its ink starting at `top`.
// Drawn pixel by pixel, so it follows the renderer's orientation. Returns the
// row below it.
int drawLockup(const GfxRenderer& renderer, int centreX, int top, int markSize);

// The mark alone and the wordmark alone, the same way. Each returns the row
// below its ink.
int drawMark(const GfxRenderer& renderer, int centreX, int top, int markSize);
int drawWordmark(const GfxRenderer& renderer, int centreX, int top);

// dip-7cg.49: the boot splash across the spread, the mark on panel A and the
// wordmark on panel B, each centred on the same row of its page.
constexpr int SPLASH_MARK = 160;
constexpr int splashMarkTop(const int pageHeight) {
  const Mark m = mark(SPLASH_MARK);
  return (pageHeight - (m.inkBottom - m.inkTop)) / 2;
}
constexpr int splashWordmarkTop(const int pageHeight) { return (pageHeight - WORDMARK_HEIGHT) / 2; }

// Draws panel A's half (the mark) or panel B's (the wordmark), centred on the
// page. Returns the row below the ink.
int drawSplashMark(const GfxRenderer& renderer);
int drawSplashWordmark(const GfxRenderer& renderer);

}  // namespace dyad_logo
