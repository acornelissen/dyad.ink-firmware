#include "EpubReaderMenuActivity.h"

#if FREEINK_DEVICE_DYADINK
#include "components/UIThemeTokens.h"
#if FREEINK_DEVICE_DYADINK
#include "components/themes/dyadell/DyadellTheme.h"
#endif
#include "dyadink/DualPanel.h"
#include "dyadink/LoupeActivity.h"
#endif

#include <BlePageTurner.h>
#include <GfxRenderer.h>
#include <HalFrontlight.h>
#include <I18n.h>

#include "CrossPointSettings.h"
#include "KOReaderCredentialStore.h"
#include "MappedInputManager.h"
#include "ReaderUtils.h"
#include "components/UITheme.h"
#include "util/PluginEvents.h"
#include "util/SlideSwitch.h"

namespace fui = freeink::ui;

EpubReaderMenuActivity::EpubReaderMenuActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                               const std::string& title, const int currentPage, const int totalPages,
                                               const int bookProgressPercent, const uint8_t currentOrientation,
                                               const bool hasFootnotes, const bool hasBookmarks,
                                               const bool hasClippings, MenuAction& selectedAction)
    : UiListActivity("EpubReaderMenu", renderer, mappedInput),
      selectedAction(selectedAction),
      title(title),
      pendingOrientation(currentOrientation),
      currentPage(currentPage),
      totalPages(totalPages),
      bookProgressPercent(bookProgressPercent) {
  buildMenuItems(menuItems, hasFootnotes, hasBookmarks, hasClippings);
#if FREEINK_DEVICE_DYADINK
  arrangeForDyadink();
#endif
  buildMenuRowItems();
}

#if FREEINK_DEVICE_DYADINK
void EpubReaderMenuActivity::arrangeForDyadink() {
  // Go home third, not first: the menu opens on the first row, and a stray
  // SELECT should not leave the book.
  static constexpr MenuAction ORDER[] = {
      MenuAction::SELECT_CHAPTER, MenuAction::TOGGLE_BOOKMARK, MenuAction::GO_HOME,       MenuAction::SEARCH,
      MenuAction::BOOKMARKS,      MenuAction::FOOTNOTES,       MenuAction::SAVE_CLIPPING, MenuAction::VIEW_CLIPPINGS,
      MenuAction::COMPANION,      MenuAction::PIN_PAGE,        MenuAction::WORD_NOTES,    MenuAction::TEXT_SETTINGS,
      MenuAction::NIGHT_MODE,     MenuAction::FRONTLIGHT,      MenuAction::ROTATE_SCREEN, MenuAction::AUTO_PAGE_TURN,
      MenuAction::GO_TO_PERCENT,  MenuAction::DICTIONARY,      MenuAction::BLUETOOTH,     MenuAction::SYNC,
  };
  static constexpr MenuAction RARE[] = {MenuAction::SCREENSHOT, MenuAction::DISPLAY_QR, MenuAction::DELETE_CACHE};
  std::vector<MenuItem> arranged;
  arranged.reserve(MAX_MENU_ITEMS);
  moreItems.clear();
  for (const MenuAction action : ORDER) {
    for (const auto& item : menuItems) {
      if (item.action == action) arranged.push_back(item);
    }
  }
  for (const MenuAction action : RARE) {
    for (const auto& item : menuItems) {
      if (item.action == action) moreItems.push_back(item);
    }
  }
  // Anything neither list names stays, after the rest.
  for (const auto& item : menuItems) {
    const bool placed =
        std::any_of(arranged.begin(), arranged.end(), [&](const MenuItem& m) { return m.action == item.action; }) ||
        std::any_of(moreItems.begin(), moreItems.end(), [&](const MenuItem& m) { return m.action == item.action; });
    if (!placed) arranged.push_back(item);
  }
  if (!moreItems.empty()) arranged.push_back({MenuAction::MORE, StrId::STR_MORE_ACTIONS});
  menuItems = std::move(arranged);
}

void EpubReaderMenuActivity::setPinRow(const StrId label, const bool opensScreen) {
  pinRowOpensScreen = opensScreen;
  for (size_t i = 0; i < menuItems.size() && i < MAX_MENU_ITEMS; ++i) {
    if (menuItems[i].action != MenuAction::PIN_PAGE) continue;
    menuItems[i].labelId = label;
    menuRowItems[i].label = I18N.get(label);
  }
}
#endif

void EpubReaderMenuActivity::onEnter() {
  RenderLock lock;
  UiListActivity::onEnter();
  for (size_t i = 0; i < menuItems.size(); ++i) {
    if (menuItems[i].action == selectedAction) {
      nav.reset(static_cast<int>(i));
      break;
    }
  }
}

void EpubReaderMenuActivity::onExit() {
  if (nav.selected >= 0 && nav.selected < static_cast<int>(menuItems.size())) {
    selectedAction = menuItems[nav.selected].action;
  }
  UiListActivity::onExit();
}

// Populates menuRowItems's labels/actionValue from menuItems. Called once
// here since menuItems (and thus which rows exist) never changes after
// construction; buildScreen() only touches the two rows with a live value.
void EpubReaderMenuActivity::buildMenuRowItems() {
  for (size_t i = 0; i < menuItems.size() && i < MAX_MENU_ITEMS; i++) {
    fui::ListItem item;
    item.label = I18N.get(menuItems[i].labelId);
    if (menuItems[i].heading != StrId::STR_NONE_OPT) item.sectionHeading = I18N.get(menuItems[i].heading);
    item.actionValue = static_cast<int16_t>(i);
    menuRowItems[i] = item;
  }
}

void EpubReaderMenuActivity::buildMenuItems(std::vector<MenuItem>& items, const bool hasFootnotes,
                                            const bool hasBookmarks, const bool hasClippings) {
  items.clear();
  items.reserve(MAX_MENU_ITEMS);
  items.push_back({MenuAction::SELECT_CHAPTER, StrId::STR_SELECT_CHAPTER});
  if (hasFootnotes) {
    items.push_back({MenuAction::FOOTNOTES, StrId::STR_FOOTNOTES});
  }
  if (hasBookmarks) {
    items.push_back({MenuAction::BOOKMARKS, StrId::STR_BOOKMARKS});
  }
  items.push_back({MenuAction::TOGGLE_BOOKMARK, StrId::STR_TOGGLE_BOOKMARK});
  items.push_back({MenuAction::SAVE_CLIPPING, StrId::STR_SAVE_CLIPPING});
  if (hasClippings) {
    items.push_back({MenuAction::VIEW_CLIPPINGS, StrId::STR_VIEW_CLIPPINGS});
  }
#if FREEINK_DEVICE_DYADINK
  // Portrait spreads only, either way up (dip-2hi.9): panel B there and the
  // reader in portrait (tall mode's landscape spreads show no companion).
  if (dual_panel::present() && spread::isPortrait(static_cast<spread::Orientation>(SETTINGS.orientation))) {
    items.push_back({MenuAction::COMPANION, StrId::STR_COMPANION_PANEL});
    items.push_back({MenuAction::PIN_PAGE, StrId::STR_PIN_PAGE});      // dip-q1f.24, relabelled by the reader
    items.push_back({MenuAction::WORD_NOTES, StrId::STR_WORD_NOTES});  // dip-q1f.25
  }
  items.push_back({MenuAction::SEARCH, StrId::STR_SEARCH});                         // dip-q1f.31
  if (loupe_entry::take()) items.push_back({MenuAction::LOUPE, StrId::STR_LOUPE});  // dip-q1f.27
#endif
  if (!slideSwitchOwns(CrossPointSettings::SLIDE_SWITCH_NIGHT_MODE)) {
    items.push_back({MenuAction::NIGHT_MODE, StrId::STR_NIGHT_MODE});
  }
  if (Frontlight.present() && !slideSwitchOwnsLight()) {
    items.push_back({MenuAction::FRONTLIGHT, StrId::STR_FRONTLIGHT});
  }
  if (bleturner::status().compiledIn && SETTINGS.ble.peerAddr[0] != '\0') {
    items.push_back({MenuAction::BLUETOOTH, StrId::STR_BT_PAGE_TURNER});
  }
  if (SETTINGS.dictionaryName[0] != '\0') {
    items.push_back({MenuAction::DICTIONARY, StrId::STR_LOOKUP});
  }
  items.push_back({MenuAction::ROTATE_SCREEN, StrId::STR_ORIENTATION});
  items.push_back({MenuAction::AUTO_PAGE_TURN, StrId::STR_AUTO_TURN_PAGES_PER_MIN});
  items.push_back({MenuAction::GO_TO_PERCENT, StrId::STR_GO_TO_PERCENT});
  items.push_back({MenuAction::SCREENSHOT, StrId::STR_SCREENSHOT_BUTTON});
  items.push_back({MenuAction::DISPLAY_QR, StrId::STR_DISPLAY_QR});
  items.push_back({MenuAction::GO_HOME, StrId::STR_GO_HOME_BUTTON});
  bool canSync = KOREADER_STORE.hasCredentials();
  for (size_t event = 0; !canSync && event < static_cast<size_t>(pluginevents::Event::COUNT); ++event) {
    canSync = pluginevents::anySubscriber(static_cast<pluginevents::Event>(event));
  }
  if (canSync) {
    items.push_back({MenuAction::SYNC, StrId::STR_SYNC_PROGRESS});
  }
  items.push_back({MenuAction::DELETE_CACHE, StrId::STR_DELETE_CACHE});
  items.push_back({MenuAction::TEXT_SETTINGS, StrId::STR_TEXT_SETTINGS});
}

void EpubReaderMenuActivity::toggleBluetooth() {
  SETTINGS.ble.enabled = SETTINGS.ble.enabled ? 0 : 1;
  if (!SETTINGS.ble.enabled) bleturner::switchOff();
  SETTINGS.saveToFile();
  // Enabling waits for the main-loop lifecycle's reader heap gates, then says in the status bar
  // whether a remote linked.
  if (SETTINGS.ble.enabled) bleturner::requestConnect();
}

void EpubReaderMenuActivity::closeCancelled() {
  ActivityResult result;
  result.isCancelled = true;
  result.data = MenuResult{-1, pendingOrientation, selectedPageTurnOption};
  setResult(std::move(result));
  finish();
}

bool EpubReaderMenuActivity::handleHomeGesture() {
  closeCancelled();
  return true;
}

void EpubReaderMenuActivity::activateIndex(const int index) {
  if (optionPopup.isActive()) return;
  // The activated row leaves this screen (popup or finish); a lingering flash
  // would gray an unrelated element on the next render.
  app.clearTapFlash();
  nav.selected = index;

  const auto selectedAction = menuItems[index].action;
  if (selectedAction == MenuAction::ROTATE_SCREEN) {
    optionPopup.show(StrId::STR_ORIENTATION, orientationLabels.data(), static_cast<int>(orientationLabels.size()),
                     pendingOrientation, [this](int idx) {
                       pendingOrientation = idx;
                       // Rotate the menu immediately. Only the renderer turns;
                       // SETTINGS.orientation stays unchanged so the reader's
                       // result handler still detects the change and reflows.
                       ReaderUtils::applyOrientation(renderer, pendingOrientation);
                       app.setDevice(uiTarget.deviceContext());  // hit rects follow the new frame
                       requestUpdate(true);
                     });
    requestUpdate();
    return;
  }

  if (selectedAction == MenuAction::AUTO_PAGE_TURN) {
    optionPopup.show(I18N.get(StrId::STR_AUTO_TURN_PAGES_PER_MIN), pageTurnLabels.data(),
                     static_cast<int>(pageTurnLabels.size()), selectedPageTurnOption, [this](int idx) {
                       selectedPageTurnOption = idx;
                       requestUpdate();
                     });
    requestUpdate();
    return;
  }

#if FREEINK_DEVICE_DYADINK
  if (selectedAction == MenuAction::MORE) {
    moreLabels.clear();
    for (const auto& item : moreItems) moreLabels.push_back(I18N.get(item.labelId));
    optionPopup.show(tr(STR_MORE_ACTIONS), moreLabels.data(), static_cast<int>(moreLabels.size()), -1, [this](int idx) {
      if (idx < 0 || idx >= static_cast<int>(moreItems.size())) return;
      setResult(MenuResult{static_cast<int>(moreItems[idx].action), pendingOrientation, selectedPageTurnOption});
      finish();
    });
    requestUpdate();
    return;
  }
#endif

  if (selectedAction == MenuAction::NIGHT_MODE) {
    SETTINGS.screenInverted = SETTINGS.screenInverted == 0 ? 1 : 0;
    SETTINGS.saveToFile();
    requestUpdate();
    return;
  }

  if (selectedAction == MenuAction::BLUETOOTH) {
    toggleBluetooth();
    requestUpdate();
    return;
  }

  if (selectedAction == MenuAction::FRONTLIGHT) {
    const bool lightOn = !Frontlight.isOn();
    Frontlight.setOn(lightOn);
    SETTINGS.frontlightOn = lightOn ? 1 : 0;
    SETTINGS.saveToFile();
    requestUpdate();
    return;
  }

  setResult(MenuResult{static_cast<int>(selectedAction), pendingOrientation, selectedPageTurnOption});
  finish();
}

bool EpubReaderMenuActivity::handleCustomInput() {
  return optionPopup.handleInput(mappedInput, [this] { requestUpdate(); });
}

bool EpubReaderMenuActivity::handleButtons() {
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

void EpubReaderMenuActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  // Content: the safe area minus the header band GUI.drawHeader paints.
  screen.setContentMarginFromScreen(fui::Insets{
      static_cast<int16_t>(safe.y + metrics.topPadding + metrics.headerHeight),
      static_cast<int16_t>(renderer.getScreenWidth() - (safe.x + safe.width)),
      static_cast<int16_t>(renderer.getScreenHeight() - (safe.y + safe.height)), static_cast<int16_t>(safe.x)});

  // Progress summary where the old sub-header band sat.
  std::string progressLine;
  if (totalPages > 0) {
    progressLine = std::string(tr(STR_CHAPTER_PREFIX)) + std::to_string(currentPage) + "/" +
                   std::to_string(totalPages) + std::string(tr(STR_PAGES_SEPARATOR));
  }
  progressLine += std::string(tr(STR_BOOK_PREFIX)) + std::to_string(bookProgressPercent) + "%";
  const fui::Rect band = screen.takeTop(static_cast<int16_t>(metrics.tabBarHeight));
#if FREEINK_DEVICE_DYADINK
  // dip-7cg.55.5: on the page's margins, like the header above it.
  screen.target().text(band.inset(fui::Insets{0, static_cast<int16_t>(DyadellTheme::INNER), 0,
                                              static_cast<int16_t>(DyadellTheme::OUTER)}),
                       progressLine.c_str(), screen.theme().smallText);
#else
  const int16_t pad = screen.theme().headerSidePadding;
  screen.target().text(band.inset(fui::Insets{0, pad, 0, pad}), progressLine.c_str(), screen.theme().smallText);
#endif
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));

  // menuRowItems's labels/actionValue were set once in the constructor (see
  // buildMenuRowItems()); only rows with live values need refreshing here.
  for (size_t i = 0; i < menuItems.size(); i++) {
    const auto action = menuItems[i].action;
    if (action == MenuAction::ROTATE_SCREEN) {
      menuRowItems[i].value = I18N.get(orientationLabels[pendingOrientation]);
    } else if (action == MenuAction::AUTO_PAGE_TURN) {
      menuRowItems[i].value = pageTurnLabels[selectedPageTurnOption];
    } else if (action == MenuAction::NIGHT_MODE) {
      GUI.setCheckboxRow(menuRowItems[i], SETTINGS.screenInverted);
    } else if (action == MenuAction::BLUETOOTH) {
      GUI.setCheckboxRow(menuRowItems[i], SETTINGS.ble.enabled);
    } else if (action == MenuAction::FRONTLIGHT) {
      GUI.setCheckboxRow(menuRowItems[i], Frontlight.isOn());
    }
#if FREEINK_DEVICE_DYADINK
    // dip-7cg.52: a row that opens another screen says so.
    else if (action == MenuAction::SELECT_CHAPTER || action == MenuAction::BOOKMARKS ||
             action == MenuAction::FOOTNOTES || action == MenuAction::VIEW_CLIPPINGS ||
             action == MenuAction::TEXT_SETTINGS || action == MenuAction::GO_TO_PERCENT ||
             action == MenuAction::DICTIONARY || action == MenuAction::COMPANION || action == MenuAction::WORD_NOTES ||
             action == MenuAction::MORE || (action == MenuAction::PIN_PAGE && pinRowOpensScreen)) {
      menuRowItems[i].value = "\u203A";
    }
#endif
  }

  fui::ListProps props;
  props.items = menuRowItems;
  props.count = static_cast<uint16_t>(menuItems.size());
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;  // physical buttons stay in loop()
  props.valueInset = 8;               // air between the value and the row edge
  // Label at the value's font size: both sides of the row read as one unit.
  // maxLines=2 also marks the style caller-owned (see textStyleUnset).
  props.labelText = listLabelText(screen.theme());
  props.labelText.maxLines = 2;
  syncListViewport(screen, props);
  screen.list(props);
}

void EpubReaderMenuActivity::drawChrome() {
  // Header via GUI.drawHeader (already FreeInkUI-themed) for the battery
  // indicator; the rest of the screen renders through the app.
#if FREEINK_DEVICE_DYADINK
  // dip-7cg.55.5: the book is the breadcrumb (where Back lands), so the title
  // says what this screen is rather than repeating it.
  GUI.drawHeader(renderer, UITheme::getInstance().getHeaderRect(renderer, true, false), tr(STR_READER_MENU));
#else
  GUI.drawHeader(renderer, UITheme::getInstance().getHeaderRect(renderer, true, false), title.c_str());
#endif
}

void EpubReaderMenuActivity::render(RenderLock&& lock) {
  if (optionPopup.processRender(renderer, mappedInput)) return;

  UiListActivity::render(std::move(lock));
}
