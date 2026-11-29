#include "XtcReaderMenuActivity.h"

#if FREEINK_DEVICE_DYADINK

#include <GfxRenderer.h>

#include "MappedInputManager.h"
#include "activities/ActivityResult.h"
#include "activities/RenderLock.h"
#include "components/UITheme.h"
#include "components/UIThemeTokens.h"

namespace fui = freeink::ui;

XtcReaderMenuActivity::XtcReaderMenuActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                             std::vector<MenuItem> items, const int openOn)
    : UiListActivity("XtcReaderMenu", renderer, mappedInput), items(std::move(items)), openOn(openOn) {
  rowItems.reserve(this->items.size());
  for (size_t i = 0; i < this->items.size(); ++i) {
    fui::ListItem item;
    item.label = I18N.get(this->items[i].labelId);
    if (this->items[i].heading != StrId::STR_NONE_OPT) item.sectionHeading = I18N.get(this->items[i].heading);
    // A row that opens another screen says so, as in the EPUB menu.
    if (this->items[i].action == MenuAction::SELECT_CHAPTER) item.value = "›";
    item.actionValue = static_cast<int16_t>(i);
    rowItems.push_back(item);
  }
}

void XtcReaderMenuActivity::onEnter() {
  RenderLock lock;
  UiListActivity::onEnter();
  nav.reset(openOn);
}

void XtcReaderMenuActivity::closeCancelled() {
  ActivityResult result;
  result.isCancelled = true;
  result.data = MenuResult{-1, 0, 0};
  setResult(std::move(result));
  finish();
}

bool XtcReaderMenuActivity::handleHomeGesture() {
  closeCancelled();
  return true;
}

void XtcReaderMenuActivity::activateIndex(const int index) {
  if (index < 0 || index >= static_cast<int>(items.size())) return;
  // The row leaves this screen; a lingering flash would gray the next one.
  app.clearTapFlash();
  nav.selected = index;
  setResult(MenuResult{static_cast<int>(items[index].action), 0, 0});
  finish();
}

bool XtcReaderMenuActivity::handleButtons() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    closeCancelled();
    return true;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    activateIndex(nav.selected);
    return true;
  }
  return false;
}

void XtcReaderMenuActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  // Content: the safe area minus the header band drawChrome paints.
  screen.setContentMarginFromScreen(fui::Insets{
      static_cast<int16_t>(safe.y + metrics.topPadding + metrics.headerHeight),
      static_cast<int16_t>(renderer.getScreenWidth() - (safe.x + safe.width)),
      static_cast<int16_t>(renderer.getScreenHeight() - (safe.y + safe.height)), static_cast<int16_t>(safe.x)});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));

  fui::ListProps props;
  props.items = rowItems.data();
  props.count = static_cast<uint16_t>(rowItems.size());
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;  // physical buttons stay in loop()
  props.valueInset = 8;
  props.labelText = listLabelText(screen.theme());
  props.labelText.maxLines = 2;
  syncListViewport(screen, props);
  screen.list(props);
}

void XtcReaderMenuActivity::drawChrome() {
  GUI.drawHeader(renderer, UITheme::getInstance().getHeaderRect(renderer, true, false), tr(STR_READER_MENU));
}

#endif
