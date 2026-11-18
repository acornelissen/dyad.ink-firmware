#pragma once
#include <BoardConfig.h>

#include <atomic>
#include <string>

#include "activities/UiListActivity.h"

// Read-only device information: detected hardware (device profile, display
// controller and panel, touch, frontlight, RTC, IMU), firmware version, MAC address, EEGO UID, and the SD card's
// size, used and free space. Rows are informational; activating one does nothing. On dyad.ink a row and
// panel B credit CrossPoint Reader, which the firmware is a fork of.
class AboutActivity final : public UiListActivity {
 public:
  explicit AboutActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  // dyad.ink adds a Based on row, the Picco a panel row and the EEGO A4 a UID row.
  static constexpr int ITEM_COUNT = 14 + FREEINK_DEVICE_DYADINK + FREEINK_DEVICE_PICCO + FREEINK_DEVICE_EEGO_A4;

  void onEnter() override;
  void loop() override;
  void render(RenderLock&& lock) override;

 private:
  int listCount() const override { return ITEM_COUNT; }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int) override {}
  const char* headerTitle() const override;
#if FREEINK_DEVICE_DYADINK
  // Panel B's keys turn the credit pages there; panel A's still move the list.
  bool handleCustomInput() override;
  void drawFooter() override;
  int creditsPage_ = 0;
  int creditsPages_ = 1;
#endif

  // Fills the SD rows; the used-space count takes seconds.
  void fillSdRows();
  bool sdPending_ = false;
  std::atomic<bool> listShown_{false};  // set by the render task

  std::string rowValues_[ITEM_COUNT];
  freeink::ui::ListItem rowItems_[ITEM_COUNT]{};
};
