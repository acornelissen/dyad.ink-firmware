#pragma once

#include <BoardConfig.h>

#if FREEINK_DEVICE_DYADINK

#include <GfxRenderer.h>
#include <HalDisplay.h>
#include <I18n.h>

#include "PetStats.h"
#include "RecentBooksStore.h"
#include "SpreadLayout.h"
#include "TransferStatus.h"

// dyad.ink panel B: the second SSD1677 on panel A's bus (BoardConfig displayB).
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

// Starts both refreshes and returns while they run, for a grey pass on each
// panel next (dip-7cg.11). Panel A's is finished by its own grey pass; panel
// B's by showGrayPlanes() or finishPanelB().
void startBoth(HalDisplay::RefreshMode mode);

// Panel B's grey pass over the B/W base startBoth() began: waits it out,
// sends the planes (drawn by panel A's renderer, which holds the fonts),
// shows them and reseeds the differential baseline.
void showGrayPlanes(const uint8_t* lsb, const uint8_t* msb);

// Both panels' grey waveforms run at once in a spread turn where the drivers
// can. Two at once draw more peak current than one: a board check. False
// makes every spread run panel A's grey, then panel B's.
constexpr bool OVERLAP_GREY = true;
// True when OVERLAP_GREY holds, panel B is there and both panels can start a
// grey waveform without waiting for it (night mode cannot).
bool greyOverlaps();
// As showGrayPlanes(), but returns while panel B's grey runs (where
// greyOverlaps()); finishPanelB() ends it. The planes are free on return.
void startGrayPlanes(const uint8_t* lsb, const uint8_t* msb);

// dip-q1f.1: the same for one panel or both, as a mask of PANEL_A and PANEL_B.
// A panel left out keeps its image and its framebuffer is not sent.
using spread::BOTH;
using spread::PANEL_A;
using spread::PANEL_B;
void displayPanels(HalDisplay::RefreshMode mode, uint8_t panels);
void startPanels(HalDisplay::RefreshMode mode, uint8_t panels);
// dip-q1f.2: the same with a refresh mode for each panel.
void displayPanels(HalDisplay::RefreshMode modeA, HalDisplay::RefreshMode modeB, uint8_t panels);
void startPanels(HalDisplay::RefreshMode modeA, HalDisplay::RefreshMode modeB, uint8_t panels);

// dip-q1f.2: starts a ghost-clearing (HALF) refresh of what panel B shows, for
// a sleep that keeps the pages on screen; deepSleep() settles it.
void cleanForSleep();

// Refreshes started on PANEL_A or PANEL_B so far, by anyone.
uint32_t refreshCount(uint8_t panel);

// spread::frameHash of PANEL_A's or PANEL_B's framebuffer as it is now.
uint32_t imageHash(uint8_t panel);

// Ends panel B's startBoth() refresh with no grey pass, or the grey pass
// startGrayPlanes() began.
void finishPanelB();

// Whether the reader shows spreads (FW-02): panel B is there and the reader is
// in portrait, either way up, or in landscape with tall mode on (dip-q1f.8): a
// landscape page on each panel.
bool spreadActive(const GfxRenderer& renderer);

// dip-2hi.9: whether a spread shows with panel B first in reading order
// (spread::mirrored): its first page on panel B, the next on panel A.
bool spreadMirrored(const GfxRenderer& renderer);

// The renderer's orientation in spread terms.
spread::Orientation orientationOf(const GfxRenderer& renderer);

// Copies panel A's framebuffer to panel B's: the reader draws panel B's page
// with panel A's renderer, which holds the fonts, then copies it across.
void copyFromPanelA();
// dip-7cg.52: this render leaves panel B as it is (it already shows what this
// screen wants), so the render loop does not clear it.
void keepPanelB();
// Leave the current image and its hints intact for this render only.
void deferRender();
// dip-q1f.24: panel B shows `frame`, a copy of a panel's framebuffer the
// caller keeps, under `key`. Redrawn only when the key changes or something
// else has drawn on panel B since; refreshed (HALF, over another picture) in
// the background.
void showFrame(const uint8_t* frame, uint32_t key);

// FW-03: panel B shows the selected book while a menu is on panel A: its
// cover, title, author and progress, or a blank panel for no book. Redrawn
// only when the book changes or `coversReady` turns true, and refreshed in
// the background so panel A's menu does not wait for it. `thumbHeight` is the
// home theme's cover thumbnail height, tried after the 400 px one.
void showBookContext(const RecentBook* book, int thumbHeight, bool coversReady);
// True once when a book's missing cover should now be made: the main loop then
// asks for the repaint in which showBookContext() makes and draws it.
bool previewDue();

// FW-03: panel B explains the focused setting while a settings list is on
// panel A: its name, current value and help line (`help` may be null).
// Redrawn only when one of them changes, refreshed in the background.
void showSettingContext(const char* name, const std::string& value, const char* help);

// dip-7cg.30: as above, with the right page's running head and footer drawn
// as the reader draws them, to preview the status bar settings on a spread.
// `signature` changes whenever anything the preview shows does.
void showStatusBarContext(const char* name, const std::string& value, const char* help, const std::string& signature);

// dip-7cg.54: File transfer's address to type, large, with the network name,
// a second way in (`alternative` may be empty) and a line on what to do.
void showTransferAddress(const std::string& address, const std::string& network, const std::string& alternative,
                         const char* instruction, transfer_status::Status status);

void showQuickLight(StrId focus, bool on, uint8_t brightness, uint8_t warmth);

// A level (0-100): its name, the percentage,
// a bar and a line of help.
void showLevelContext(const char* name, uint8_t percent, const char* help);

// dip-7cg.55.4: Dyadell's Open book home on panel B: "Reading n of m", the
// book (cover, title, author, chapter, progress) and the home's rows, the
// focused one marked with the focus bar.
constexpr int OPEN_BOOK_COVER_H = 225;  // the cover thumb height panel B draws
void showOpenBook(const RecentBook& book, int index, int count, const std::string& chapter, const char* const* rows,
                  int rowCount, int focus, bool coversReady, int progress);
// The home's rows alone, for a card with no recent books.
void showHomeRows(const char* title, const char* const* rows, int rowCount, int focus);

// dip-q1f.23: the cover pet's card, a trading card for `character` (PET_* in
// ulp/pet.h): its portrait, kind and hours, its two moves and a line about it.
// With `stats` (it has been chosen before), the reading done together beside
// the moves, its level and days together, and with `mood` (PET_MOOD_*, or -1
// for a pet not chosen now) how it feels.
void showPetCard(int character, const pet_stats::Stats* stats, int32_t today, int mood);

// About on panel A: panel B credits CrossPoint Reader, which this firmware is
// a fork of, and carries the MIT notices it and the FreeInk SDK require, then
// the fonts and their licence on the pages after. Shows `page` (clamped) and
// returns how many pages there are.
int showCredits(int page);
// How many pages showCredits() lays out, for the page keys' hints.
int creditPages();

// FW-03: panel B shows the book while the reader menu is on panel A: title,
// author, chapter (may be empty) and progress (negative for unknown).
void showReadingContext(const std::string& title, const std::string& author, const std::string& chapter, int percent);

// dip-2hi.9: panel B beside a reader that shows no spreads (landscape without
// tall mode): the book's cover, title, author and chapter (may be empty), drawn
// in the reader's `orientation`. Redrawn only when one of them changes, and
// refreshed in the background.
void showBookCard(GfxRenderer::Orientation orientation, const std::string& coverBmpPath, const std::string& title,
                  const std::string& author, const std::string& chapter);

// dip-q1f.3: panel B shows a note while panel A keeps the page that cites it:
// `heading` (the note's number), `position` (which note of how many, may be
// empty) and `text` (paragraphs split by blank lines; empty for a note that
// could not be found), with panel B's button hints. Refreshed in the
// background, so the buttons answer at once.
void showNote(const std::string& heading, const std::string& position, const std::string& text);

// FW-13: panel B's sleep screen beside panel A's: the book at `bookPath` (its
// title, author and progress) and the battery, or a blank panel for no book.
// Refreshed in the background so panel A's sleep screen does not wait for it;
// deepSleep() settles it.
void showSleepScreen(const std::string& bookPath);

// dip-q1f.31: a search hit on panel B while the hits list is on panel A: the
// chapter, which hit it is, and the text around the phrase, the phrase's words
// in bold (`matchStart` and `matchLength` in bytes of `text`). Redrawn only
// when it changes, refreshed in the background.
void showPassage(const char* chapter, const char* position, const char* text, size_t matchStart, size_t matchLength);

// dip-q1f.28: the highlight being made while panel A shows its page: the
// selected text in large type (its start and end when it runs past the panel),
// its word count, or that it is too long when `fits` is false, and how the
// keys move it. Refreshed in the background, so the next step is not held up.
void showSelection(const std::string& text, bool fits);

// dip-q1f.25: panel B drawn by `draw` between renders, in the reader's
// `orientation`, for a panel B the reader fills once its page shows. Panel B's
// hints are left off (the reader's keys are on panel A's side). Refreshed in
// the background; call with the render lock held.
void showDrawn(GfxRenderer::Orientation orientation, void (*draw)(GfxRenderer& r, const void* context),
               const void* context);

// dip-gya: as showDrawn(), for a screen on panel A that sets panel B's hints
// (Look up's entry beside its word picker). Panel B keeps this drawing with no
// hint tabs until the screen's visit ends: syncHints() leaves it alone, so the
// screen's next renders neither paint tabs over it nor wait on its refresh.
// The next screen clears it unless it draws on panel B itself.
void showDrawnHoldingHints(GfxRenderer::Orientation orientation, void (*draw)(GfxRenderer& r, const void* context),
                           const void* context);
// dip-gya: this render leaves panel B as it is, with no hint tabs, for the
// rest of the screen's visit (Look up keeps the reader's panel B until its
// first entry is ready). Call while the screen renders.
void holdPanelB();
// dip-gya: Look up on a spread, with the word picked on panel B. The frame the
// screen drew in panel A's buffer is shown on panel B, with panel B's hint
// tabs and without MENU's (panel A's key). Refreshed in the background; panel
// A's buffer keeps the frame for the screen's next partial redraw. False when
// panel B could not show it (then the screen shows it on panel A as usual).
bool presentOnPanelB();
// dip-gya: the entry beside it, drawn by `draw` in panel A's buffer and
// refreshed in the background. The entry stays in that buffer until the next
// render starts, which settles panel A and copies the frame back from panel
// B's; nothing else may borrow panel A's buffer meanwhile. Does nothing and
// returns false unless panel B holds this visit's frame. Call with the render
// lock held.
bool showDrawnOnPanelA(void (*draw)(GfxRenderer& r, const void* context), const void* context);
// dip-gya: a refresh started in the background on PANEL_A or PANEL_B is still
// running (HalDisplay::refreshBusy()), so a caller can put off its next draw
// instead of blocking in its settle.
bool refreshing(uint8_t panel);
// dip-gya: a background refresh started now on PANEL_A or PANEL_B would run
// blocking instead: the driver inverts the output (night mode) only that way.
bool refreshBlocks(uint8_t panel);

// SSD1677 deep sleep for panel B; panel A's is display.deepSleep(). The panels
// are never unpowered (DSP-03).
void deepSleep();

// dip-7cg.49: the power-on splash, the dyad.ink mark on panel A and the
// wordmark on panel B, in the first full refresh of both panels, started and
// not waited for. A swapped panel select shows as the wordmark on the left.
void showSplash();
// dip-7cg.76.14: showSplash() returns while the waveforms run. This waits for
// them and reseeds both panels' baselines; call it before anything draws on
// panel A (the first activity's render).
void settleSplash();

// dip-7cg.29: the hints for panel B's buttons (SELECT, R-PREV, R-NEXT). The
// render loop calls beginHints() before each screen renders and syncHints()
// after it; the theme's setHints() in between sets them, so a screen that
// draws no hints leaves none. The context screens draw them before refreshing;
// syncHints() refreshes panel B only when they changed since.
// dip-7cg.52: the render loop brackets each render with these. On a screen's
// first render, if nothing drew on panel B since the last render ended, it is
// cleared to its hints alone.
void beginRender(uint32_t visit);
// Panel B to its hints alone now, for a screen drawn outside the render loop
// (a full-screen message).
void showBlank();
void endRender();
void beginHints();
void setHints(const char* select, const char* prev, const char* next);
void syncHints();

}  // namespace dual_panel

#endif
