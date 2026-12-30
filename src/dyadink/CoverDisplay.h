#pragma once

#include <BoardConfig.h>

#if FREEINK_DEVICE_DYADINK

#include <cstddef>
#include <cstdint>
#include <string>

class Epub;
namespace frame_overlays {
struct Overlays;
}

namespace cover_display {
// A cover frame on the SD card: a cover_frame file (cover_art::ensureFrame),
// or the frame at `offset` in one (dip-q1f.39, the literary clock's pack).
struct Frame {
  std::string path;
  uint32_t offset = 0;
  bool empty() const { return path.empty(); }
};
}  // namespace cover_display

// dyad.ink cover display: the Sharp LS032B7DD02 memory LCD on panel A's SPI bus
// (spec HalCoverDisplay). It is powered whenever SYS is up and keeps its image
// through deep sleep, so it is initialised only on a cold start and DISP is held
// high while the board sleeps.
class HalCoverDisplay {
 public:
  // Call after the panels' bus is up. On a cold start: all clear, then DISP
  // high (LD-29205C 6-1). DISP stays low unless the RTC's CLKOUT, the panel's
  // EXTCOMIN, is at 1 Hz (DSP-10). False when the display is left off.
  bool begin(bool extcominAt1Hz);
  bool ready() const { return ready_; }

  void clear();
  // Rows [firstRow, firstRow + lines), sharp_lcd::ROW_BYTES each.
  bool writeRows(int firstRow, int lines, const uint8_t* rows);
  // A frame, read completely before drawing, with rows
  // [whiteFrom, whiteFrom + whiteRows) left white, then `overlays` drawn over
  // each row.
  bool writeFrameFile(const cover_display::Frame& frame, int whiteFrom = 0, int whiteRows = 0,
                      frame_overlays::Overlays* overlays = nullptr);

  // Power-off (LD-29205C figure 6-2): clears the pixel memory, then drives
  // every input it owns low. The caller stops EXTCOMIN and waits >= 30 us
  // before removing 5 V.
  void powerOff();

  // Keeps DISP high through deep sleep (the deep-sleep pad hold latches it).
  void prepareForDeepSleep() const;

 private:
  void burst(const uint8_t* bytes, size_t count) const;
  bool ready_ = false;
};

extern HalCoverDisplay coverDisplay;

namespace cover_display {
// Shows the book's cover, building its frame on first use. Slow the first time
// for a book (cover decode and dither), so callers run it when idle. False
// when `shouldStop` said stop first (dip-7cg.76.17): asked through the build
// and once before the display write, it leaves nothing part-built, so a
// later call starts again.
bool showBook(const Epub& epub, bool (*shouldStop)() = nullptr);

// Whether the book's cover frame is built, so showBook() costs a display
// write at most (dip-7cg.76.23). One file open.
bool bookFrameBuilt(const Epub& epub);

// After a power-on, shows the most recent book's cover from its cached frame,
// so the display is not left blank until a book is opened. A no-op after deep
// sleep or a soft reset, which keep the display's image.
void restoreLastBook();

// While awake: applies a cover display layout changed in settings (FW-04), and
// puts the logo up once no recent book is left (dip-7cg.26).
void loop();

// Forces the next loop() call to redraw the current layout, even when the
// settings have not changed (bench use: the underlying data may have).
void requestRedraw();

// On the way to sleep, with the SD card still up and the reader closed:
// re-reads the book's progress and redraws Book info, which shows it. With
// the lid closed, the rotating deck (dip-q1f.36) moves to its next layout.
void beforeSleep();

// FW-19: a timer wake rewrites the last cover frame if it is due (the panel
// asks for static images to be rewritten within 2 hours; this keeps it under
// one), with the clock band over it, before the board sleeps again. Brings up
// only the RTC, the SD card and the display's SPI bus.
void timerWakeMaintenance();

// dip-q1f.15: a charger interrupt or timer wake. On USB power, with the
// setting on, shows the charging screen (charge level and time to full) in
// place of the layout; puts the layout back once the power is gone. Otherwise,
// on a timer wake, timerWakeMaintenance().
void chargerWakeMaintenance(bool timer);

// A successful full-page clock write also satisfies FW-19.
void clockPageWritten();

// Time left to the next full rewrite or literary slot, whichever comes first.
uint64_t refreshWakeUs();

// The display is switched off (a flat cell): no frame is kept right, so no
// wake comes for one.
void forgetRefresh();

// dip-q1f.30: whether the display shows a looked-up word: the Word layout's
// own frame, not the book's cover it falls back to, a colophon or the
// charging screen. RTC memory only, so a wake may ask before anything is drawn.
bool wordOnShow();

// The frame last written to the cover display, from RTC memory. Empty after a
// power-on or when nothing has been drawn.
Frame lastFrame();
}  // namespace cover_display

#endif
