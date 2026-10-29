#include "DualPanel.h"

#if FREEINK_DEVICE_DIPTYNCH

#include <Logging.h>

#include <algorithm>
#include <cstring>

extern GfxRenderer renderer;

HalDisplay displayB;
GfxRenderer rendererB(displayB);

namespace dual_panel {

namespace {
bool panelBPresent = false;
}  // namespace

void begin(const bool seamless) {
  // With half B unplugged its BUSY floats, and every wait on panel B would run
  // to its 30 s timeout. An idle SSD1677 drives BUSY low; pulled up, a missing
  // one reads high.
  const int8_t busy = BoardConfig::ACTIVE.displayB.busy;
  pinMode(busy, INPUT_PULLUP);
  delay(1);
  panelBPresent = digitalRead(busy) == LOW;
  if (!panelBPresent) {
    LOG_ERR("DUAL", "Panel B not found (BUSY high): is half B connected?");
    return;
  }
  displayB.setPanelB();
  displayB.begin(seamless);
  rendererB.begin();
}

bool present() { return panelBPresent; }

void displayBoth(const HalDisplay::RefreshMode mode) {
  if (!panelBPresent) {
    renderer.displayBuffer(mode);
    return;
  }
  renderer.displayBufferAsync(mode);
  rendererB.displayBufferAsync(mode);
  renderer.cleanupGrayscaleWithFrameBuffer();  // waits for A, reseeds its baseline
  rendererB.cleanupGrayscaleWithFrameBuffer();
}

bool spreadActive(const GfxRenderer& r) { return panelBPresent && r.getOrientation() == GfxRenderer::Portrait; }

void copyFromPanelA() {
  uint8_t* const to = rendererB.getFrameBuffer();
  const uint8_t* const from = renderer.getFrameBuffer();
  if (!to || !from) return;
  memcpy(to, from, std::min(rendererB.getBufferSize(), renderer.getBufferSize()));
}

void deepSleep() {
  if (panelBPresent) displayB.deepSleep();
}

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
  if (panelBPresent) drawPattern(rendererB, 6);
  const unsigned long start = millis();
  displayBoth(HalDisplay::FULL_REFRESH);
  LOG_INF("DUAL", "Both panels refreshed in %lu ms", millis() - start);
}

}  // namespace dual_panel

#endif
