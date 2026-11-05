#pragma once

#include <BoardConfig.h>

#if FREEINK_DEVICE_DYADINK

#include <string>
#include <vector>

#include "activities/UiListActivity.h"
#include "activities/settings/SettingsActivity.h"

// dip-7cg.52: the quick panel (MENU + SELECT held 3 s, or Settings > Display >
// Frontlight) as an ordinary list on panel A, with the focused value large on
// panel B. It replaces upstream's touch control centre on dyad.ink. The side
// keys move, the front keys change the focused value, SELECT toggles, cycles
// or opens, MENU closes. Settings rows reuse each setting's own SettingInfo,
// so the panel grows by naming a setting key.
class QuickPanelActivity final : public UiListActivity {
 public:
  QuickPanelActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);
  void onEnter() override;
  void onExit() override;

 private:
  enum class Kind : uint8_t { Light, Brightness, Warmth, Setting, FileTransfer, Sleep };
  struct Row {
    Kind kind;
    SettingInfo setting;  // Kind::Setting only
    StrId heading;        // group heading above the row, or STR_NONE_OPT
  };

  int listCount() const override { return static_cast<int>(rows.size()); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  bool handleCustomInput() override;
  const char* headerTitle() const override;
  void drawChrome() override;
  void drawFooter() override;

  void buildRows();
  const Row* focused() const;
  bool adjustable(const Row& row) const;
  void step(int delta);
  void adjustBrightness(int delta);
  void adjustWarmth(int delta);
  void toggleLight();
  void stepSetting(const SettingInfo& setting, int delta);
  std::string valueText(const Row& row) const;
  void showContext() const;

  std::vector<Row> rows;
  std::vector<std::string> values;
  std::vector<freeink::ui::ListItem> items;
  uint8_t brightness = 0;
  uint8_t warmth = 0;
  bool lightOn = false;
  bool lightOnChanged = false;
};

#endif
