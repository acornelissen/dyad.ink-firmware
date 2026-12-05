#pragma once

#include <BoardConfig.h>

#if FREEINK_DEVICE_DYADINK

// FW-09: the low-battery warning and the clean shutdown (battery_policy).
namespace dyadink_power {

// While awake: checks the battery every 30 s, warning once on panel A and
// shutting down when it is empty.
void loop();

// Every wake, before anything is brought up (dip-7cg.37): shuts down if the
// battery is empty, without lighting the panels.
void checkAtWake();

// Switches off. When the panels are awake: the light off, the screen left as
// a Quick Resume sleep (the reader's state saved), and a message on panel A.
// Then both panels into deep sleep, the cover display's power-off sequence,
// CLKOUT low, and the charger's shutdown mode, which drops SYS until a
// charger is plugged in.
void shutdown(bool panelsAwake);

// dip-7cg.75.1: deep sleep from a boot that found no SD card. Nothing is saved
// and no sleep screen is drawn: the panels keep the "no card" message.
void sleepWithoutCard();

// Spec 6.3: the quick panel's Sleep. Activities cannot sleep the board
// themselves; the main loop takes the request and sleeps as on a timeout.
void requestSleep();
bool takeSleepRequest();

}  // namespace dyadink_power

#endif
