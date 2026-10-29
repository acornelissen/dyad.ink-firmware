#include "DualPanel.h"

#if FREEINK_DEVICE_DIPTYNCH

#include <Logging.h>

extern GfxRenderer renderer;

HalDisplay displayB;
GfxRenderer rendererB(displayB);

namespace dual_panel {

void begin(const bool seamless) {
  displayB.setPanelB();
  displayB.begin(seamless);
  rendererB.begin();
}

void displayBoth(const HalDisplay::RefreshMode mode) {
  renderer.displayBufferAsync(mode);
  rendererB.displayBufferAsync(mode);
  renderer.cleanupGrayscaleWithFrameBuffer();  // waits for A, reseeds its baseline
  rendererB.cleanupGrayscaleWithFrameBuffer();
}

void deepSleep() { displayB.deepSleep(); }

namespace {
void drawPattern(const GfxRenderer& r, const int squares) {
  const int w = r.getScreenWidth();
  const int h = r.getScreenHeight();
  r.clearScreen();
  r.drawRect(0, 0, w, h, 8, true);
  const int size = 40;
  for (int row = 0; row < squares; ++row) {
    for (int col = 0; col < squares; ++col) {
      if ((row + col) % 2 == 0) r.fillRect(40 + col * size, 40 + row * size, size, size, true);
    }
  }
}
}  // namespace

void showBringUpPattern() {
  // Panel A gets a 4x4 checkerboard, panel B 6x6, so a swapped select shows.
  drawPattern(renderer, 4);
  drawPattern(rendererB, 6);
  const unsigned long start = millis();
  displayBoth(HalDisplay::FULL_REFRESH);
  LOG_INF("DUAL", "Both panels refreshed in %lu ms", millis() - start);
}

}  // namespace dual_panel

#endif
