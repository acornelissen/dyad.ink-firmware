#include "PinSideActivity.h"

#if FREEINK_DEVICE_DYADINK

#include <HalDisplay.h>
#include <I18n.h>

#include "dyadink/DualPanel.h"

void PinSideActivity::onEnter() {
  Activity::onEnter();
  static constexpr StrId SIDES[] = {StrId::STR_PIN_LEFT_PAGE, StrId::STR_PIN_RIGHT_PAGE};
  popup.show(StrId::STR_PIN_WHICH_PAGE, SIDES, 2, -1, [this](const int index) {
    setResult(MenuResult{index});
    finish();
  });
  requestUpdate(true);
}

void PinSideActivity::loop() {
  if (popup.handleInput(mappedInput, [this] {
        if (popup.isActive()) requestUpdate();
      })) {
    return;
  }
  // Closed with Back.
  ActivityResult result;
  result.isCancelled = true;
  setResult(std::move(result));
  finish();
}

void PinSideActivity::render(RenderLock&&) {
  // Panel B keeps what it shows: the reader menu's book, or the spread's page.
  dual_panel::keepPanelB();
  renderer.clearScreen();
  if (popup.processRender(renderer, mappedInput)) return;
  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}

#endif
