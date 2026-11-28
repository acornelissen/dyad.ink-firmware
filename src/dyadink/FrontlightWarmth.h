#pragma once

#include <BoardConfig.h>

#if FREEINK_DEVICE_DYADINK

#include <cstdint>

// dip-q1f.20: the frontlight's warmth as shown, the reader's own warmth
// (SETTINGS.frontlightWarmth) shifted towards warm in the evening when
// Display > Warmer in the evening is on and the clock is trusted.
namespace frontlight_warmth {

uint8_t now(uint8_t base);

// While awake: follows the evening as it goes on. Acts only when the target
// moves (the clock, the setting or the saved warmth), so it never fights the
// quick panel while its slider is being dragged.
void loop();

// The quick panel is open: its slider owns the light until it closes, and the
// evening picks up from the saved warmth after.
void panelOpen(bool open);

// The reader changed the warmth by hand. During the evening shift's hours the
// light then shows the reader's warmth, unshifted, until the morning ramp
// ends; kept through deep sleep.
void chosenByHand();

}  // namespace frontlight_warmth

#endif
