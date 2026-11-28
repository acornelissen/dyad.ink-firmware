#pragma once

#include <BoardConfig.h>

#if FREEINK_DEVICE_DYADINK

#include "activities/Activity.h"
#include "components/OptionPopup.h"

// dip-q1f.24: asks which page of the spread to pin, Left page or Right page,
// as the glass shows them. The result is a MenuResult whose action is 0 for
// the left page and 1 for the right; Back cancels. Panel B is left as it is.
class PinSideActivity final : public Activity {
 public:
  PinSideActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("PinSide", renderer, mappedInput) {}

 private:
  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

  OptionPopup popup;
};

#endif
