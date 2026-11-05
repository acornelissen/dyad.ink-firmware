#include "BootActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>

#include "fontIds.h"
#include "images/Logo120.h"
#if FREEINK_DEVICE_DYADINK
#include "dyadink/DyadLogo.h"
#endif

void BootActivity::onEnter() {
  Activity::onEnter();

  const auto pageWidth = renderer.getScreenWidth();
  const auto pageHeight = renderer.getScreenHeight();

  renderer.clearScreen();
#if FREEINK_DEVICE_DYADINK
  // dip-7cg.49: panel A's half of the splash, where the splash drew it, so only
  // the text below it is new; panel B keeps the wordmark.
  const int bottom = dyad_logo::drawSplashMark(renderer);
  renderer.drawCenteredText(SMALL_FONT_ID, bottom + 36, tr(STR_BOOTING));
#else
  renderer.drawImage(Logo120, (pageWidth - 120) / 2, (pageHeight - 120) / 2, 120, 120);
  renderer.drawCenteredText(UI_10_FONT_ID, pageHeight / 2 + 70, tr(STR_CROSSPOINT), true, EpdFontFamily::BOLD);
  renderer.drawCenteredText(SMALL_FONT_ID, pageHeight / 2 + 95, tr(STR_BOOTING));
#endif
  renderer.drawCenteredText(SMALL_FONT_ID, pageHeight - 30, CROSSPOINT_VERSION);
  renderer.displayBuffer();
}
