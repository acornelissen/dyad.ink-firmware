#pragma once

#include <Arduino.h>

// dip-7cg.51: bench-only serial commands so a host can drive the UI and read
// both panels, for UI audits and checking a change on the glass. Compiled
// only with DYADINK_BENCH; a release build leaves it out (dip-7cg.45).
//
//   CMD:PRESS <key>     hold a key until released
//   CMD:RELEASE <key>   let it go; CMD:RELEASE ALL lets every key go
//   CMD:SCREENSHOT_B    panel B's framebuffer, framed like CMD:SCREENSHOT
//   CMD:RESTART         software restart, so a walk starts from Home
//
// Keys are InputManager's: BACK, CONFIRM, LEFT, RIGHT, UP, DOWN. A held key
// goes through the same debounce, hold and chord logic as a real one.
namespace bench {

#if FREEINK_DEVICE_DYADINK && DYADINK_BENCH
void begin();
// True when `cmd` (the text after "CMD:") was a bench command.
bool handle(const String& cmd);
#else
inline void begin() {}
inline bool handle(const String&) { return false; }
#endif

}  // namespace bench
