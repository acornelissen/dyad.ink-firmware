#pragma once

#include <BoardConfig.h>

#if FREEINK_DEVICE_DYADINK

#include <GfxRenderer.h>
#include <HalDisplay.h>
#include <HalMemory.h>

#include <cstdint>

#include "Loupe.h"

// dip-q1f.27: the loupe's pixels, all in PSRAM: the page as 8-bit grey (its
// source), a screen-sized map of grey levels to draw from, four grey planes
// (panel A's then panel B's: LSB, MSB) and a copy of panel A's B/W page, so
// a new frame needs no redraw of the page. Panels are drawn with panel A's
// renderer, which holds the fonts, and panel B's copied across, as the spread
// does.
namespace loupe_view {

constexpr int FRAME = 3;     // the frame's width on panel A
constexpr int LABEL_H = 40;  // panel B's "n of m" band, at its foot

class View {
 public:
  // Buffers for a `width` x `height` page on `renderer`'s screen. False when
  // PSRAM is short: the loupe then does not open.
  bool reserve(const GfxRenderer& renderer, int width, int height);

  // The page's grey pixels (0 black, 255 white), filled by the caller; after
  // that, setPage() finds its regions.
  uint8_t* source() { return src.get(); }
  void setPage(uint32_t page, bool rightToLeft);
  uint32_t page() const { return shownPage; }
  void forgetPage() { shownPage = UINT32_MAX; }
  const loupe::Regions& regions() const { return found; }
  loupe::Grey grey() const { return loupe::Grey{src.get(), width, height}; }
  // Where the page's top left sits on panel A (0, 0 unless set).
  void setOrigin(const int x, const int y) {
    originX = x;
    originY = y;
  }

  // The level map as panel B shows region `index`, or as panel A shows the page.
  void layoutRegion(const GfxRenderer& renderer, int index);
  void layoutPage(const GfxRenderer& renderer);

  // Into the renderer's framebuffer: the B/W base (greys black, or a 2x2
  // dither where the panels show no grey), or a grey plane's marks.
  void drawBase(const GfxRenderer& renderer, bool dither) const;
  void drawPlane(const GfxRenderer& renderer, bool msb) const;
  uint8_t* plane(const int i) { return planes[i].get(); }

  // Region `index` on panel B and, for a `newPage`, the page on panel A, both
  // refreshed: panel B in `mode`, panel A in `mode` for a new page, else fast
  // (only the frame moves). Greys where the panels show them.
  void show(const GfxRenderer& renderer, int index, bool newPage, HalDisplay::RefreshMode mode);

  // Panel A's B/W page, kept and put back.
  void keepPanelA(const GfxRenderer& renderer);
  void restorePanelA(const GfxRenderer& renderer) const;

  // Panel A's frame round region `index`, black. Drawn into a grey plane it
  // clears the marks under it, so the frame shows no grey.
  void drawFrame(const GfxRenderer& renderer, int index) const;
  // Panel B's "n of m" for region `index`.
  void drawLabel(const GfxRenderer& renderer, int index) const;

 private:
  HalMemory::PsramBuffer src;
  HalMemory::PsramBuffer levels;
  HalMemory::PsramBuffer planes[4];
  HalMemory::PsramBuffer panelA;
  int width = 0;
  int height = 0;
  int originX = 0;
  int originY = 0;
  int screenW = 0;
  int screenH = 0;
  size_t frameBytes = 0;
  uint32_t shownPage = UINT32_MAX;
  loupe::Regions found;
};

}  // namespace loupe_view

#endif
