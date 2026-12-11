#include "PetPickerActivity.h"

#if FREEINK_DEVICE_DYADINK

#include <I18n.h>

#include "CrossPointSettings.h"
#include "DualPanel.h"
#include "I18nKeys.h"
#include "MappedInputManager.h"
#include "PaceStore.h"
#include "components/UITheme.h"
#include "components/UIThemeTokens.h"
#include "pet.h"

namespace fui = freeink::ui;

namespace {
constexpr StrId ROW_NAMES[] = {StrId::STR_PET_NONE, StrId::STR_PET_HOWARD, StrId::STR_PET_BERNARD,
                               StrId::STR_PET_BENNY};
static_assert(sizeof(ROW_NAMES) / sizeof(ROW_NAMES[0]) == PET_CHARACTERS + 1, "a row for each pet");
}  // namespace

PetPickerActivity::PetPickerActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : UiListActivity("PetPicker", renderer, mappedInput) {}

void PetPickerActivity::onEnter() {
  UiListActivity::onEnter();
  bool unreadable = false;
  stats = pace_store::loadPetStats(&unreadable);
  statsShown = !unreadable;
  today = pace_store::today();
  log = pace_store::loadLog();
  updateMood();
  nav.selected = pet_stats::isPet(SETTINGS.coverPet) ? SETTINGS.coverPet : 0;
  buildRows();
}

void PetPickerActivity::buildRows() {
  for (int i = 0; i < ROWS; ++i) {
    fui::ListItem item;
    item.label = I18N.get(ROW_NAMES[i]);
    item.currentMark = i == SETTINGS.coverPet;  // dip-7cg.55: a solid circle, as every choice list
    item.actionValue = static_cast<int16_t>(i);
    rowItems[i] = item;
  }
}

// The chosen pet's mood, as the cover works it out.
void PetPickerActivity::updateMood() {
  const int c = SETTINGS.coverPet;
  mood =
      pet_stats::isPet(c) ? pet_mood(today, pet_stats::lastFed(stats, c, log.day, log.msToday), log.lastGoalDay) : -1;
}

const char* PetPickerActivity::headerTitle() const { return tr(STR_COVER_PET); }

void PetPickerActivity::activateIndex(const int index) {
  if (index < 0 || index >= ROWS) return;
  nav.selected = index;
  SETTINGS.coverPet = static_cast<uint8_t>(index);
  SETTINGS.saveToFile();
  // The cover adopts it and saves that (cover_pet::draw); the card shows it now.
  pet_stats::adopt(stats, index, today);
  updateMood();
  buildRows();
  requestUpdate();
}

void PetPickerActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  screen.setContentMarginFromScreen(fui::Insets{
      static_cast<int16_t>(safe.y + metrics.topPadding + metrics.headerHeight),
      static_cast<int16_t>(renderer.getScreenWidth() - (safe.x + safe.width)),
      static_cast<int16_t>(renderer.getScreenHeight() - (safe.y + safe.height)), static_cast<int16_t>(safe.x)});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));
  fui::ListProps props;
  props.items = rowItems;
  props.count = static_cast<uint16_t>(ROWS);
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;  // physical buttons stay in loop()
  props.labelText = listLabelText(screen.theme());
  props.labelText.maxLines = 2;
  syncListViewport(screen, props);
  screen.list(props);
}

void PetPickerActivity::render(RenderLock&& lock) {
  UiListActivity::render(std::move(lock));
  const int focused = nav.selected;
  if (!pet_stats::isPet(focused)) {
    dual_panel::showSettingContext(tr(STR_PET_NONE), std::string(), tr(STR_HELP_PET_NONE));
    return;
  }
  // Its figures once it has been chosen; the mood only for the pet chosen now.
  const bool known = statsShown && stats.pets[focused - 1].adoptedDay != pet_stats::NO_DAY;
  dual_panel::showPetCard(focused, known ? &stats : nullptr, today, focused == SETTINGS.coverPet ? mood : -1);
}

#endif
