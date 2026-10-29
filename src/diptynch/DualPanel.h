#pragma once

#include <BoardConfig.h>

#if FREEINK_DEVICE_DIPTYNCH

#include <GfxRenderer.h>
#include <HalDisplay.h>

// Diptynch panel B: the second SSD1677 on panel A's bus (BoardConfig displayB).
extern HalDisplay displayB;
extern GfxRenderer rendererB;

namespace dual_panel {

// Brings up panel B. Call after display.begin(): panel A owns the shared RST,
// and its reset at begin() serves both panels. A panel B that is not there
// (half B unplugged on the bench) is skipped, and everything below falls back
// to panel A alone.
void begin(bool seamless);
bool present();

// Refreshes both panels at once: starts A, starts B, then waits on each and
// reseeds its differential baseline (the async path skips that resync). Both
// framebuffers must be drawn first and left alone until this returns.
void displayBoth(HalDisplay::RefreshMode mode);

// SSD1677 deep sleep for panel B; panel A's is display.deepSleep(). The panels
// are never unpowered (DSP-03).
void deepSleep();

// Bring-up aid until the spread presenter (FW-02): a border and checkerboard on
// both panels, refreshed together, with the timing logged so the overlap shows.
void showBringUpPattern();

}  // namespace dual_panel

#endif
