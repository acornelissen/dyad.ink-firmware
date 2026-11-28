#include "QuickPanelActivity.h"

#if FREEINK_DEVICE_DYADINK

#include <GfxRenderer.h>
#include <HalFrontlight.h>
#include <I18n.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "CrossPointSettings.h"
#include "DualPanel.h"
#include "FrontlightWarmth.h"
#include "MappedInputManager.h"
#include "PowerOff.h"
#include "SettingHelp.h"
#include "SettingsList.h"
#include "activities/ActivityManager.h"
#include "components/UITheme.h"
#include "components/UIThemeTokens.h"
#include "util/SlideSwitch.h"

namespace fui = freeink::ui;

namespace {
// The settings the panel carries beside the light, by key, with the heading
// that opens each group. Add a key here to grow the panel.
struct QuickSetting {
  const char* key;
  StrId heading;
};
constexpr QuickSetting READING[] = {
    {"screenInverted", StrId::STR_GROUP_READING},
    {"orientation", StrId::STR_NONE_OPT},
    {"refreshFrequency", StrId::STR_NONE_OPT},
    {"spreadTurns", StrId::STR_NONE_OPT},
};
constexpr uint8_t MIN_BRIGHTNESS = 1;  // off is the Light row's job, not 0%

bool isToggle(const SettingInfo& s) {
  if (s.type == SettingType::TOGGLE) return true;
  if (s.type != SettingType::ENUM || !s.enumStringValues.empty()) return false;
  const auto labels = s.enumLabels();
  return labels.size() == 2 && labels[0] == StrId::STR_STATE_OFF && labels[1] == StrId::STR_STATE_ON;
}
}  // namespace

QuickPanelActivity::QuickPanelActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : UiListActivity("FrontlightPanel", renderer, mappedInput) {}

void QuickPanelActivity::onEnter() {
  UiListActivity::onEnter();
  frontlight_warmth::panelOpen(true);  // dip-q1f.20: the panel owns the light
  brightness = std::max(MIN_BRIGHTNESS, Frontlight.brightness());
  warmth = SETTINGS.eveningWarmth ? SETTINGS.frontlightWarmth : Frontlight.warmth();
  lightOn = Frontlight.isOn();
  lightOnChanged = false;
  buildRows();
  // Open on Brightness: the row most opened for.
  nav.reset(Frontlight.present() ? 1 : 0);
  requestUpdate();
}

void QuickPanelActivity::onExit() {
  if (Frontlight.present()) {
    const bool changed = SETTINGS.frontlightBrightness != brightness || SETTINGS.frontlightWarmth != warmth ||
                         (lightOnChanged && SETTINGS.frontlightOn != (lightOn ? 1 : 0));
    if (changed) {
      SETTINGS.frontlightBrightness = brightness;
      SETTINGS.frontlightWarmth = warmth;
      if (lightOnChanged) SETTINGS.frontlightOn = lightOn ? 1 : 0;
      SETTINGS.saveToFile();
    }
  }
  frontlight_warmth::panelOpen(false);
  UiListActivity::onExit();
}

void QuickPanelActivity::buildRows() {
  rows.clear();
  if (Frontlight.present()) {
    if (!slideSwitchOwnsLight()) rows.push_back({Kind::Light, {}, StrId::STR_GROUP_FRONTLIGHT});
    rows.push_back({Kind::Brightness, {}, rows.empty() ? StrId::STR_GROUP_FRONTLIGHT : StrId::STR_NONE_OPT});
    if (Frontlight.hasColorTemperature()) rows.push_back({Kind::Warmth, {}, StrId::STR_NONE_OPT});
  }
  auto all = getSettingsList();
  for (const auto& quick : READING) {
    for (auto& setting : all) {
      if (setting.key && strcmp(setting.key, quick.key) == 0) {
        rows.push_back({Kind::Setting, std::move(setting), quick.heading});
        break;
      }
    }
  }
  for (auto& setting : all) {
    if (setting.key && strcmp(setting.key, "coverLayout") == 0) {
      rows.push_back({Kind::Setting, std::move(setting), StrId::STR_GROUP_DEVICE});
      break;
    }
  }
  rows.push_back({Kind::FileTransfer, {}, StrId::STR_NONE_OPT});
  rows.push_back({Kind::Sleep, {}, StrId::STR_NONE_OPT});

  values.assign(rows.size(), std::string());
  items.assign(rows.size(), fui::ListItem{});
  for (size_t i = 0; i < rows.size(); ++i) {
    const Row& row = rows[i];
    switch (row.kind) {
      case Kind::Light:
        items[i].label = tr(STR_FRONTLIGHT);
        break;
      case Kind::Brightness:
        items[i].label = tr(STR_BRIGHTNESS);
        break;
      case Kind::Warmth:
        items[i].label = tr(STR_WARMTH);
        break;
      case Kind::Setting:
        items[i].label = I18N.get(row.setting.nameId);
        break;
      case Kind::FileTransfer:
        items[i].label = tr(STR_FILE_TRANSFER);
        break;
      case Kind::Sleep:
        items[i].label = tr(STR_SLEEP_NOW);
        break;
    }
    items[i].actionValue = static_cast<int16_t>(i);
    if (row.heading != StrId::STR_NONE_OPT) items[i].sectionHeading = I18N.get(row.heading);
  }
}

const QuickPanelActivity::Row* QuickPanelActivity::focused() const {
  return nav.selected >= 0 && nav.selected < listCount() ? &rows[nav.selected] : nullptr;
}

bool QuickPanelActivity::adjustable(const Row& row) const {
  return row.kind == Kind::Light || row.kind == Kind::Brightness || row.kind == Kind::Warmth ||
         row.kind == Kind::Setting;
}

std::string QuickPanelActivity::valueText(const Row& row) const {
  char pct[8];
  switch (row.kind) {
    case Kind::Brightness:
      snprintf(pct, sizeof(pct), "%u%%", static_cast<unsigned>(brightness));
      return pct;
    case Kind::Warmth:
      snprintf(pct, sizeof(pct), "%u%%", static_cast<unsigned>(warmth));
      return pct;
    case Kind::Setting: {
      if (!row.setting.valuePtr) return {};
      const auto labels = row.setting.enumLabels();
      const uint8_t v = SETTINGS.*(row.setting.valuePtr);
      return v < labels.size() ? I18N.get(labels[v]) : std::string();
    }
    case Kind::FileTransfer:
    case Kind::Sleep:
      return "›";
    case Kind::Light:
      return {};
  }
  return {};
}

void QuickPanelActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  screen.setContentMarginFromScreen(fui::Insets{static_cast<int16_t>(metrics.topPadding + metrics.headerHeight), 0,
                                                static_cast<int16_t>(metrics.buttonHintsHeight), 0});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));
  for (size_t i = 0; i < rows.size(); ++i) {
    const Row& row = rows[i];
    if (row.kind == Kind::Light) {
      GUI.setCheckboxRow(items[i], lightOn);
    } else if (row.kind == Kind::Setting && isToggle(row.setting) && row.setting.valuePtr) {
      GUI.setCheckboxRow(items[i], SETTINGS.*(row.setting.valuePtr) != 0);
    } else {
      values[i] = valueText(row);
      items[i].value = values[i].empty() ? nullptr : values[i].c_str();
    }
  }
  fui::ListProps props;
  props.items = items.data();
  props.count = static_cast<uint16_t>(items.size());
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;
  props.valueInset = 8;
  props.labelText = listLabelText(screen.theme());
  props.labelText.maxLines = 1;
  syncListViewport(screen, props);
  screen.list(props);
}

const char* QuickPanelActivity::headerTitle() const { return tr(STR_QUICK_SETTINGS); }

void QuickPanelActivity::drawChrome() {
  UiListActivity::drawChrome();
  showContext();
}

void QuickPanelActivity::showContext() const {
  const Row* row = focused();
  if (!row) return;
  switch (row->kind) {
    case Kind::Brightness:
      dual_panel::showLevelContext(tr(STR_BRIGHTNESS), brightness, tr(STR_HELP_QUICK_LEVEL));
      return;
    case Kind::Warmth:
      dual_panel::showLevelContext(tr(STR_WARMTH), warmth, tr(STR_HELP_QUICK_LEVEL));
      return;
    case Kind::Light:
      dual_panel::showSettingContext(tr(STR_FRONTLIGHT), lightOn ? tr(STR_STATE_ON) : tr(STR_STATE_OFF),
                                     tr(STR_HELP_FRONTLIGHT));
      return;
    case Kind::Setting: {
      std::string value = valueText(*row);
      if (isToggle(row->setting) && row->setting.valuePtr) {
        value = SETTINGS.*(row->setting.valuePtr) ? tr(STR_STATE_ON) : tr(STR_STATE_OFF);
      }
      dual_panel::showSettingContext(I18N.get(row->setting.nameId), value, setting_help::textFor(row->setting));
      return;
    }
    case Kind::FileTransfer:
      dual_panel::showSettingContext(tr(STR_FILE_TRANSFER), std::string(), tr(STR_HELP_FILE_TRANSFER));
      return;
    case Kind::Sleep:
      dual_panel::showSettingContext(tr(STR_SLEEP_NOW), std::string(), tr(STR_HELP_SLEEP_NOW));
      return;
  }
}

void QuickPanelActivity::drawFooter() {
  const Row* row = focused();
  const bool adjust = row && adjustable(*row);
  const char* confirm = tr(STR_SELECT);
  if (row && (row->kind == Kind::FileTransfer || row->kind == Kind::Sleep)) confirm = tr(STR_OPEN);
  if (row && (row->kind == Kind::Light || row->kind == Kind::Brightness || row->kind == Kind::Warmth ||
              (row->kind == Kind::Setting && isToggle(row->setting)))) {
    confirm = tr(STR_TOGGLE);
  }
  const auto labels = mappedInput.mapLabels(tr(STR_BACK), confirm, adjust ? tr(STR_LESS) : tr(STR_DIR_UP),
                                            adjust ? tr(STR_MORE) : tr(STR_DIR_DOWN));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
}

bool QuickPanelActivity::handleCustomInput() {
  const Row* row = focused();
  if (!row || !adjustable(*row)) return false;
  using Button = MappedInputManager::Button;
  if (row->kind == Kind::Brightness || row->kind == Kind::Warmth) {
    // One percent a press; held, the keys keep going.
    buttonNavigator.onPressAndContinuous({Button::Left}, [this] { step(-1); });
    buttonNavigator.onPressAndContinuous({Button::Right}, [this] { step(1); });
  } else {
    // One step a press: a held key would spin through the choices.
    ButtonNavigator::onPress({Button::Left}, [this] { step(-1); });
    ButtonNavigator::onPress({Button::Right}, [this] { step(1); });
  }
  // The front keys belong to the value here, not to moving the focus.
  return mappedInput.isPressed(Button::Left) || mappedInput.isPressed(Button::Right) ||
         mappedInput.wasReleased(Button::Left) || mappedInput.wasReleased(Button::Right);
}

void QuickPanelActivity::step(const int delta) {
  const Row* row = focused();
  if (!row) return;
  switch (row->kind) {
    case Kind::Light:
      if ((delta > 0) != lightOn) toggleLight();
      break;
    case Kind::Brightness:
      adjustBrightness(delta);
      break;
    case Kind::Warmth:
      adjustWarmth(delta);
      break;
    case Kind::Setting:
      stepSetting(row->setting, delta);
      break;
    default:
      break;
  }
}

void QuickPanelActivity::activateIndex(const int index) {
  if (index < 0 || index >= listCount()) return;
  nav.selected = index;
  const Row& row = rows[index];
  switch (row.kind) {
    case Kind::Light:
    case Kind::Brightness:
    case Kind::Warmth:
      if (!slideSwitchOwnsLight()) toggleLight();
      break;
    case Kind::Setting:
      stepSetting(row.setting, 1);
      break;
    case Kind::FileTransfer:
      activityManager.goToFileTransfer();
      break;
    case Kind::Sleep:
      dyadink_power::requestSleep();
      break;
  }
}

void QuickPanelActivity::adjustBrightness(const int delta) {
  const int next = std::clamp(static_cast<int>(brightness) + delta, static_cast<int>(MIN_BRIGHTNESS), 100);
  if (next == brightness) return;
  brightness = static_cast<uint8_t>(next);
  Frontlight.setBrightness(brightness);
  if (!lightOn && !slideSwitchOwnsLight()) {
    lightOn = true;
    lightOnChanged = true;
    Frontlight.setOn(true);
  }
  requestUpdate();
}

void QuickPanelActivity::adjustWarmth(const int delta) {
  const int next = std::clamp(static_cast<int>(warmth) + delta, 0, 100);
  if (next == warmth) return;
  warmth = static_cast<uint8_t>(next);
  frontlight_warmth::chosenByHand();  // dip-q1f.20: it shows tonight, not the evening's
  Frontlight.setWarmth(frontlight_warmth::now(warmth));
  requestUpdate();
}

void QuickPanelActivity::toggleLight() {
  lightOn = !lightOn;
  lightOnChanged = true;
  Frontlight.setOn(lightOn);
  requestUpdate();
}

void QuickPanelActivity::stepSetting(const SettingInfo& setting, const int delta) {
  if (!setting.valuePtr) return;
  const int count = isToggle(setting) ? 2 : static_cast<int>(setting.enumLabels().size());
  if (count <= 0) return;
  const int current = SETTINGS.*(setting.valuePtr);
  SETTINGS.*(setting.valuePtr) = static_cast<uint8_t>((current + delta % count + count) % count);
  // The cover display and the reader pick their settings up as they next draw.
  SETTINGS.saveToFile();
  requestUpdate();
}

#endif
