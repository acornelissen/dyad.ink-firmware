#include "DyadLogo.h"

#include <GfxRenderer.h>

namespace dyad_logo {

int lockupHeight(const int markSize) {
  const Mark m = mark(markSize);
  return (m.inkBottom - m.inkTop) + GAP + WORDMARK_HEIGHT;
}

int drawMark(const GfxRenderer& renderer, const int centreX, const int top, const int markSize) {
  const Mark m = mark(markSize);
  const int x0 = centreX - markSize / 2;
  const int y0 = top - m.inkTop;
  for (const Rect& r : m.rects) renderer.fillRect(x0 + r.x, y0 + r.y, r.w, r.h, true);
  return top + (m.inkBottom - m.inkTop);
}

int drawWordmark(const GfxRenderer& renderer, const int centreX, const int top) {
  const int left = centreX - WORDMARK_WIDTH / 2;
  for (int y = 0; y < WORDMARK_HEIGHT; ++y) {
    for (int x = 0; x < WORDMARK_WIDTH; ++x) {
      if ((WORDMARK[y * WORDMARK_ROW_BYTES + x / 8] >> (7 - x % 8)) & 1) {
        renderer.drawPixel(left + x, top + y, true);
      }
    }
  }
  return top + WORDMARK_HEIGHT;
}

int drawLockup(const GfxRenderer& renderer, const int centreX, const int top, const int markSize) {
  return drawWordmark(renderer, centreX, drawMark(renderer, centreX, top, markSize) + GAP);
}

int drawSplashMark(const GfxRenderer& renderer) {
  return drawMark(renderer, renderer.getScreenWidth() / 2, splashMarkTop(renderer.getScreenHeight()), SPLASH_MARK);
}

int drawSplashWordmark(const GfxRenderer& renderer) {
  return drawWordmark(renderer, renderer.getScreenWidth() / 2, splashWordmarkTop(renderer.getScreenHeight()));
}

}  // namespace dyad_logo
