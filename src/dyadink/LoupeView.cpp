#include "LoupeView.h"

#if FREEINK_DEVICE_DYADINK

#include <I18n.h>
#include <Logging.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "DualPanel.h"
#include "fontIds.h"

namespace loupe_view {

bool View::reserve(const GfxRenderer& renderer, const int w, const int h) {
  const int sw = renderer.getScreenWidth();
  const int sh = renderer.getScreenHeight();
  const size_t fb = renderer.getBufferSize();
  if (src && w == width && h == height && sw == screenW && sh == screenH && fb == frameBytes) return true;
  if (w <= 0 || h <= 0 || sw <= 0 || sh <= 0 || fb == 0) return false;
  width = w;
  height = h;
  screenW = sw;
  screenH = sh;
  frameBytes = fb;
  shownPage = UINT32_MAX;
  // PSRAM only: a page and a screen at a byte a pixel, five frames.
  src = HalMemory::allocatePsram(static_cast<size_t>(w) * h);
  levels = HalMemory::allocatePsram(static_cast<size_t>(sw) * sh);
  bool ok = src && levels;
  for (auto& p : planes) {
    p = HalMemory::allocatePsram(fb);
    ok = ok && p;
  }
  panelA = HalMemory::allocatePsram(fb);
  ok = ok && panelA;
  if (!ok) {
    LOG_ERR("LOUPE", "Out of PSRAM for a %dx%d page", w, h);
    src.reset();
    levels.reset();
    for (auto& p : planes) p.reset();
    panelA.reset();
    width = height = 0;
  }
  return ok;
}

void View::setPage(const uint32_t page, const bool rightToLeft) {
  found = loupe::regionsFor(grey(), rightToLeft);
  shownPage = page;
  LOG_DBG("LOUPE", "Page %lu: %d regions (%s)", static_cast<unsigned long>(page) + 1, found.count,
          found.panels ? "panels" : "grid");
}

void View::layoutRegion(const GfxRenderer& renderer, const int index) {
  (void)renderer;
  if (index < 0 || index >= found.count) {
    memset(levels.get(), 3, static_cast<size_t>(screenW) * screenH);
    return;
  }
  const loupe::Rect& region = found.rect[index];
  const loupe::Rect dst = loupe::fit(region.w, region.h, loupe::Rect{0, 0, screenW, screenH - LABEL_H});
  loupe::scale(grey(), region, dst, levels.get(), screenW, screenH);
}

void View::layoutPage(const GfxRenderer& renderer) {
  (void)renderer;
  // 1:1 at the origin, as the spread draws a page; scale() at 1:1 copies.
  const int w = std::min(width, screenW - originX);
  const int h = std::min(height, screenH - originY);
  if (w <= 0 || h <= 0) {
    memset(levels.get(), 3, static_cast<size_t>(screenW) * screenH);
    return;
  }
  loupe::scale(grey(), loupe::Rect{0, 0, w, h}, loupe::Rect{originX, originY, w, h}, levels.get(), screenW, screenH);
}

void View::drawBase(const GfxRenderer& renderer, const bool dither) const {
  // 2x2 Bayer cell, as DirectPixelWriter dithers images in B/W: dark grey
  // inks 3 of 4 pixels, light grey 1 of 4.
  static constexpr uint8_t BAYER[4] = {0, 2, 3, 1};
  renderer.clearScreen(0xFF);
  const uint8_t* lv = levels.get();
  for (int y = 0; y < screenH; ++y) {
    for (int x = 0; x < screenW; ++x) {
      const uint8_t v = *lv++;
      if (v == 3) continue;
      const uint8_t t = BAYER[((y & 1) << 1) | (x & 1)];
      const bool black = !dither || v == 0 || (v == 1 && t < 3) || (v == 2 && t < 1);
      if (black) renderer.drawPixel(x, y, true);
    }
  }
}

void View::drawPlane(const GfxRenderer& renderer, const bool msb) const {
  // As the spread's planes: cleared, the grey pixels set. LSB marks dark grey,
  // MSB both greys.
  renderer.clearScreen(0x00);
  const uint8_t* lv = levels.get();
  for (int y = 0; y < screenH; ++y) {
    for (int x = 0; x < screenW; ++x) {
      const uint8_t v = *lv++;
      if (v == 1 || (msb && v == 2)) renderer.drawPixel(x, y, false);
    }
  }
}

void View::keepPanelA(const GfxRenderer& renderer) { memcpy(panelA.get(), renderer.getFrameBuffer(), frameBytes); }

void View::restorePanelA(const GfxRenderer& renderer) const {
  memcpy(renderer.getFrameBuffer(), panelA.get(), frameBytes);
}

void View::drawFrame(const GfxRenderer& renderer, const int index) const {
  if (index < 0 || index >= found.count) return;
  const loupe::Rect f =
      loupe::frameAround(found.rect[index], originX, originY, FRAME, loupe::Rect{0, 0, screenW, screenH});
  if (f.empty()) return;
  renderer.drawRect(f.x, f.y, f.w, f.h, FRAME, true);
}

void View::drawLabel(const GfxRenderer& renderer, const int index) const {
  char text[32];
  snprintf(text, sizeof(text), tr(STR_LOUPE_REGION), index + 1, found.count);
  const int w = renderer.getTextWidth(UI_10_FONT_ID, text);
  const int lineH = renderer.getLineHeight(UI_10_FONT_ID);
  renderer.drawText(UI_10_FONT_ID, (screenW - w) / 2, screenH - LABEL_H + (LABEL_H - lineH) / 2, text);
}

void View::show(const GfxRenderer& renderer, const int index, const bool newPage, const HalDisplay::RefreshMode mode) {
  const auto caps = renderer.grayscaleCapabilities(HalDisplay::GrayscaleMode::Overlay);
  const bool grey = caps.stripUploads && caps.asyncBase;
  // Panel B first, the framebuffer its scratch: the region enlarged.
  layoutRegion(renderer, index);
  if (grey) {
    drawPlane(renderer, false);
    memcpy(plane(2), renderer.getFrameBuffer(), frameBytes);
    drawPlane(renderer, true);
    memcpy(plane(3), renderer.getFrameBuffer(), frameBytes);
  }
  drawBase(renderer, !grey);
  drawLabel(renderer, index);
  dual_panel::copyFromPanelA();
  // Panel A: the whole page, drawn for a new page and kept; a step on the same
  // page puts the kept page back and moves only the frame.
  if (newPage) {
    layoutPage(renderer);
    if (grey) {
      for (int msb = 0; msb < 2; ++msb) {
        drawPlane(renderer, msb == 1);
        drawFrame(renderer, index);  // no grey under the frame
        memcpy(plane(msb), renderer.getFrameBuffer(), frameBytes);
      }
    }
    drawBase(renderer, !grey);
    keepPanelA(renderer);
  } else {
    restorePanelA(renderer);
  }
  drawFrame(renderer, index);

  // A step on the same page refreshes panel A fast: only the frame's pixels
  // change, and the page's greys stay.
  const auto modeA = newPage ? mode : HalDisplay::FAST_REFRESH;
  if (!grey) {
    dual_panel::displayPanels(modeA, mode, dual_panel::BOTH);
    return;
  }
  // As the spread: both B/W bases, then panel A's grey pass (a new page only)
  // and panel B's.
  dual_panel::startPanels(modeA, mode, dual_panel::BOTH);
  if (newPage) {
    const int rows = renderer.getDisplayHeight();
    renderer.waitRefreshComplete();
    renderer.writeGrayscalePlaneStrip(true, plane(0), 0, rows);
    renderer.writeGrayscalePlaneStrip(false, plane(1), 0, rows);
    renderer.displayGrayBuffer();
  }
  renderer.cleanupGrayscaleWithFrameBuffer();  // waits for panel A, reseeds its baseline
  dual_panel::showGrayPlanes(plane(2), plane(3));
}

}  // namespace loupe_view

#endif
