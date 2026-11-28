#pragma once

#include <BoardConfig.h>

#if FREEINK_DEVICE_DYADINK

#include <Epub.h>
#include <Epub/Section.h>
#include <HalMemory.h>

#include <atomic>
#include <cstdint>
#include <memory>

#include "ContactSheet.h"
#include "activities/Activity.h"

// dip-q1f.26: the contact sheet, pushed by the reader on a triple click. Both
// panels show a grid of a chapter's pages made small, 24 at a time, filled in
// as they are drawn. PREV and NEXT on either half move the focus a page, held
// a whole sheet; SELECT opens the focused page (ProgressChangeResult), MENU
// goes back to where the clicks started (cancelled). The reader's section is
// released while it is up; the sheet opens its own, one chapter at a time.
class ContactSheetActivity final : public Activity {
 public:
  // Where the reader was and how it lays its pages out.
  struct Opening {
    int spine = 0;
    int page = 0;
    uint16_t viewportWidth = 0;
    uint16_t viewportHeight = 0;
    int marginTop = 0;
    int marginLeft = 0;
  };

  ContactSheetActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::shared_ptr<Epub> epub,
                       const Opening& opening)
      : Activity("ContactSheet", renderer, mappedInput), epub(std::move(epub)), opening(opening) {}

 private:
  // Three sheets kept: a sheet and the ones either side are cheap to go back to.
  static constexpr int CACHE_SLOTS = 3 * contact_sheet::PER_SHEET;
  // Drawing time between refreshes while the sheet fills.
  static constexpr unsigned long BATCH_MS = 700;
  // Pages a build step lays out, and how many new ones on the sheet ask for a redraw.
  static constexpr int BUILD_PAGES_PER_TICK = 2;
  static constexpr int REDRAW_PAGES = 4;
  // The reader's limits for a background build step.
  static constexpr size_t BUILD_MIN_FREE_HEAP = 32 * 1024;
  static constexpr size_t BUILD_MIN_MAX_ALLOC = 16 * 1024;

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;

  // These four need the render lock.
  void openChapter(int spine);
  contact_sheet::Chapter chapter() const;
  void step(int cells, int sheets);
  bool anyMissing() const;

  bool anyKeyHeld() const;
  void buildTick();
  void finishWith(bool open);

  // Render task, under its lock.
  void renderMissing();
  bool drawThumbnail(int page, uint8_t* out);
  void blit(const uint8_t* bits, int x, int y) const;
  void drawPanel(int firstCell);
  void compose();

  std::shared_ptr<Epub> epub;
  const Opening opening;
  ReaderRenderSpec spec;
  int fontId = 0;
  int spineCount = 0;

  std::unique_ptr<Section> section;  // the chapter on show
  int chapterSpine = 0;
  bool laidOut = false;      // its cache loaded, or a build started
  bool buildFailed = false;  // no more pages will come
  contact_sheet::View view;
  contact_sheet::Repeat repeat;
  contact_sheet::Slots<CACHE_SLOTS> slots;
  HalMemory::PsramBuffer cache;    // CACHE_SLOTS thumbnails of THUMB_BYTES
  HalMemory::PsramBuffer scratch;  // a page drawn at full size

  bool shownStale = true;  // the panels do not show `view` yet
  int composedPages = 0;   // the chapter's pages as last drawn
  bool composedMore = false;
  // The loop is waiting for the lock to act on a key: the render stops drawing.
  std::atomic<bool> inputWaiting{false};
  // Thumbnails still to draw after a render: the loop asks for the next.
  std::atomic<bool> wantsMore{false};
  // The click that opened the sheet is still down: its release is not ours.
  bool keysHeldAtEntry = false;
};

#endif
