#pragma once

#include <Arduino.h>

// dip-7cg.51: bench-only serial commands so a host can drive the UI and read
// both panels, for UI audits and checking a change on the glass. Compiled
// only with DYADINK_BENCH; a release build leaves it out (dip-7cg.45).
//
//   CMD:TAP <key> [ms]  press for ms (80) from the first poll that sees it
//   CMD:PRESS <key>     hold a key until released
//   CMD:RELEASE <key>   let it go; CMD:RELEASE ALL lets every key go
//   CMD:SCREENSHOT_B    panel B's framebuffer, framed like CMD:SCREENSHOT
//   CMD:SCREENSHOT_C    cover LCD's last frame from the SD card (336x536 1bpp)
//   CMD:LASTSLEEP       why the board last slept (dip-7cg.53)
//   CMD:LOGS            the last lines logged, from the RTC ring
//   CMD:LIGHTSLEEP      the idle light sleep counters (dip-7cg.58); RESET zeroes
//                       them, USB <s> allows light sleep on USB power for s
//                       seconds (0 ends it); the port is silent meanwhile
//   CMD:FRONTLIGHT ON|OFF  switch the frontlight
//   CMD:FSTIME <path>   mean time of 20 Storage.exists(path) calls, and how
//                       many entries /.crosspoint has (dip-7cg.76.23)
//   CMD:POPUP <text>    the theme's popup over the current screen
//   CMD:MESSAGE <title>|<body>  a message page, as for no card
//   CMD:BOOTMARKS       the previous boot's milestones and this one's
//   CMD:STATE SAVE      copy the card's reader state aside (dip-7cg.71)
//   CMD:STATE RESTORE   put it back and restart: undoes a walk's side effects
//   CMD:AA ON|OFF       text anti-aliasing, in memory only (dip-7t5)
//   CMD:COVER           the cover clock: its settings, the ULP's words, what was drawn
//   CMD:COVER LAYOUT <n> set the cover layout in memory (0..9; loop() redraws)
//   CMD:COVER REDRAW     force the cover display to redraw the current layout
//   CMD:OTASTATE        the running app slot and its update state (dip-7cg.69)
//   CMD:OTASELF [CRASH] install this image into the other slot and restart;
//                       CRASH aborts that boot once, before its first screen
//   CMD:RESTART         software restart (resumes the last book, if one was open)
//   CMD:HOME            go to Home, so a walk starts from a known screen
//   CMD:SETTINGS <n>    open settings section n (SettingsSection order; End = the list)
//
// Keys are InputManager's: BACK, CONFIRM, LEFT, RIGHT, UP, DOWN. A held key
// goes through the same debounce, hold and chord logic as a real one.
namespace bench {

#if FREEINK_DEVICE_DYADINK && DYADINK_BENCH
void begin();
// dip-7cg.53: why the board last went to sleep, kept in RTC memory through
// deep sleep and logged by the next boot (then cleared).
void noteSleep(const char* reason);
void noteSleepIfUnset(const char* reason);
void logLastSleep();
// Wake-to-input timing: marks this boot's milestones (ms since boot), kept in
// RTC memory so CMD:BOOTMARKS can read a wake's after the port's reset.
void markBoot(const char* what);
// True when `cmd` (the text after "CMD:") was a bench command.
bool handle(const String& cmd);
#else
inline void begin() {}
inline void noteSleep(const char*) {}
inline void noteSleepIfUnset(const char*) {}
inline void logLastSleep() {}
inline void markBoot(const char*) {}
inline bool handle(const String&) { return false; }
#endif

}  // namespace bench
