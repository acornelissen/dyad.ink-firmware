#include <BoardConfig.h>

#if FREEINK_DEVICE_DYADINK

#include <GfxRenderer.h>
#include <HalClock.h>
#include <I18n.h>

#include <ctime>

#include "HomePet.h"
#include "PaceStore.h"
#include "PetFacing.h"

namespace home_pet {

int frameNow(const int character) {
  if (!pet_stats::isPet(character)) return PET_FRAME_STAND;
  const int32_t today = pace_store::today();
  const reading_log::Log log = pace_store::loadLog();
  const pet_stats::Stats stats = pace_store::loadPetStats();
  const int mood = pet_mood(today, pet_stats::lastFed(stats, character, log.day, log.msToday), log.lastGoalDay);
  struct tm local{};
  const int minute = halClock.isAvailable() && halClock.localTime(local) ? local.tm_hour * 60 + local.tm_min : 12 * 60;
  pet_pose pose{};
  pet_pose_at(character, minute, today, mood, 0, PET_LCD_WIDTH, &pose);
  return pose.frame == PET_FRAME_WALK_A || pose.frame == PET_FRAME_WALK_B ? PET_FRAME_STAND : pose.frame;
}

const char* name(const int character) {
  switch (character) {
    case PET_HOWARD:
      return tr(STR_PET_HOWARD);
    case PET_BERNARD:
      return tr(STR_PET_BERNARD);
    default:
      return tr(STR_PET_BENNY);
  }
}

void draw(const GfxRenderer& renderer, const Spot& spot, const int character, const int frame) {
  if (!spot.found || !pet_stats::isPet(character) || frame < 0 || frame >= PET_FRAMES) return;
  const uint8_t* shape = pet_facing::sprite(character, frame, spot.flip);
  const uint8_t* ink = shape + PET_PLANE_BYTES;
  const int top = spot.y - HEIGHT;
  for (int row = 0; row < PET_ROWS; ++row) {
    for (int col = 0; col < PET_COLS; ++col) {
      const int cell = spot.flip ? PET_COLS - 1 - col : col;
      const int byte = row * PET_ROW_BYTES + cell / 8;
      const uint8_t bit = static_cast<uint8_t>(0x80 >> (cell % 8));
      if (!(shape[byte] & bit)) continue;
      renderer.fillRect(spot.x + col * SCALE, top + row * SCALE, SCALE, SCALE, (ink[byte] & bit) != 0);
    }
  }
}

}  // namespace home_pet

#endif
