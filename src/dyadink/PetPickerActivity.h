#pragma once

#include <BoardConfig.h>

#if FREEINK_DEVICE_DYADINK

#include <GfxRenderer.h>

#include "PetStats.h"
#include "ReadingLog.h"
#include "activities/UiListActivity.h"

class MappedInputManager;

// dip-q1f.23: choosing the cover pet. Panel A lists no pet, Howard, Bernard
// and Benny; panel B shows the focused one's card, with the reading done together
// once it has been chosen. Choosing one stays on this screen, so its card
// shows it is yours.
class PetPickerActivity final : public UiListActivity {
 public:
  PetPickerActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void render(RenderLock&& lock) override;

 private:
  static constexpr int ROWS = pet_stats::CHARACTERS + 1;  // no pet, then each pet

  int listCount() const override { return ROWS; }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  const char* headerTitle() const override;
  void buildRows();
  void updateMood();

  freeink::ui::ListItem rowItems[ROWS]{};
  pet_stats::Stats stats;
  bool statsShown = false;  // false when the file there did not check out
  reading_log::Log log;
  int32_t today = pet_stats::NO_DAY;
  int mood = -1;  // the chosen pet's, PET_MOOD_*
};

#endif
