#pragma once
#include <string>

#include "activities/UiListActivity.h"

// Read-only device information: detected hardware (device profile, display
// controller, touch, frontlight, RTC, IMU), firmware version, MAC address, and the SD card's size, used and free space.
// Rows are informational; activating one does nothing. On dyad.ink a row and
// panel B credit CrossPoint Reader, which the firmware is a fork of.
class AboutActivity final : public UiListActivity {
 public:
  explicit AboutActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

#if FREEINK_DEVICE_DYADINK
  static constexpr int ITEM_COUNT = 15;
#else
  static constexpr int ITEM_COUNT = 14;
#endif

  void onEnter() override;
#if FREEINK_DEVICE_DYADINK
  void render(RenderLock&& lock) override;
#endif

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

  std::string rowValues_[ITEM_COUNT];
  freeink::ui::ListItem rowItems_[ITEM_COUNT]{};
};
