#include "FullScreenMessageActivity.h"

#include <GfxRenderer.h>

#include "fontIds.h"
#if FREEINK_DEVICE_DYADINK
#include "components/themes/dyadell/DyadellTheme.h"
#include "dyadink/DualPanel.h"
#endif

void FullScreenMessageActivity::onEnter() {
  Activity::onEnter();

#if FREEINK_DEVICE_DYADINK
  // "Title\nWhat to do" draws as a Dyadell message page.
  const auto newline = text.find('\n');
  if (newline != std::string::npos) {
    renderer.clearScreen();
    DyadellTheme::drawMessagePage(renderer, text.substr(0, newline).c_str(), text.c_str() + newline + 1);
    renderer.displayBuffer(refreshMode);
    // Drawn outside the render loop, so nothing else clears panel B or the
    // previous screen's hints there.
    dual_panel::beginHints();
    dual_panel::showBlank();
    return;
  }
#endif

  const auto height = renderer.getLineHeight(UI_10_FONT_ID);
  const auto top = (renderer.getScreenHeight() - height) / 2;

  renderer.clearScreen();
  renderer.drawCenteredText(UI_10_FONT_ID, top, text.c_str(), true, style);
  renderer.displayBuffer(refreshMode);
}
