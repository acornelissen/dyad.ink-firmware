#pragma once

#include <BoardConfig.h>

#if FREEINK_DEVICE_DIPTYNCH

// FW-09: the low-battery warning and the clean shutdown (battery_policy).
namespace diptynch_power {

// While awake: checks the battery every 30 s, warning once on panel A and
// shutting down when it is empty.
void loop();

// On a timer wake, before sleeping again: shuts down if the battery is empty.
void checkOnTimerWake();

// Switches off: a message on panel A (when the panels are awake), both panels
// into deep sleep, the cover display's power-off sequence, CLKOUT low, then
// the charger's shutdown mode, which drops SYS until a charger is plugged in.
void shutdown(bool panelsAwake);

}  // namespace diptynch_power

#endif
