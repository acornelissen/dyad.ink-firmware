#include "ContactSheetActivity.h"

#if FREEINK_DEVICE_DYADINK

#include <BlePageTurner.h>
#include <Epub/Page.h>
#include <FontCacheManager.h>
#include <GfxRenderer.h>
#include <HalGPIO.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>

#include "CrossPointSettings.h"
#include "DualPanel.h"
#include "MappedInputManager.h"
#include "Thumbnail.h"
#include "activities/reader/ChapterBuildGate.h"
#include "activities/reader/ReaderUtils.h"
#include "fontIds.h"

namespace cs = contact_sheet;

namespace {
// A build step hands the loop back as soon as a key contact closes.
bool keyContact() { return gpio.rawInputActive(); }
}  // namespace

void ContactSheetActivity::onEnter() {
  Activity::onEnter();
  keysHeldAtEntry = anyKeyHeld();
  spineCount = epub ? epub->getSpineItemsCount() : 0;
  fontId = SETTINGS.getReaderFontId();
  spec = SETTINGS.readerRenderSpec(opening.viewportWidth, opening.viewportHeight);
  // PSRAM for the visit: one full page to draw into and three sheets of thumbnails.
  const size_t scratchBytes = renderer.getBufferSize();
  const size_t cacheBytes = static_cast<size_t>(CACHE_SLOTS) * cs::THUMB_BYTES;
  if (renderer.getScreenWidth() == cs::PAGE_W && renderer.getScreenHeight() == cs::PAGE_H && spineCount > 0) {
    scratch = HalMemory::allocatePsram(scratchBytes);
    if (scratch) cache = HalMemory::allocatePsram(cacheBytes);
  }
  if (!cache) {
    LOG_ERR("CSHEET", "No contact sheet: PSRAM for %u + %u bytes, or not a portrait page",
            static_cast<unsigned>(scratchBytes), static_cast<unsigned>(cacheBytes));
    finishWith(false);
    return;
  }
  {
    RenderLock lock;
    openChapter(opening.spine);
    view = cs::openAt(chapter(), opening.page);
  }
  requestUpdate();
}

void ContactSheetActivity::onExit() {
  // ActivityManager holds the render lock here. A build under way is kept as a
  // partial file, so the reader's next open of the chapter starts from it.
  section.reset();
  cache.reset();
  scratch.reset();
  Activity::onExit();
}

void ContactSheetActivity::openChapter(const int spine) {
  section.reset();
  chapterSpine = spine;
  laidOut = false;
  buildFailed = false;
  section = makeUniqueNoThrow<Section>(epub, spine, renderer);
  if (!section) {
    LOG_ERR("CSHEET", "OOM: section for spine %d", spine);
    buildFailed = true;
    return;
  }
  laidOut = section->loadSectionFile(spec);
}

cs::Chapter ContactSheetActivity::chapter() const {
  cs::Chapter c{chapterSpine, 0, !buildFailed};
  if (!section || !laidOut) return c;
  c.pages = section->pageCount;
  c.more = !buildFailed && (section->isBuilding() || section->isPartial());
  return c;
}

bool ContactSheetActivity::anyKeyHeld() const {
  using Button = MappedInputManager::Button;
  for (const Button button :
       {Button::Back, Button::Confirm, Button::Left, Button::Right, Button::Up, Button::Down, Button::Power}) {
    if (mappedInput.isPressed(button)) return true;
  }
  return false;
}

void ContactSheetActivity::loop() {
  using Button = MappedInputManager::Button;
  // Thumbnails left to draw: the next render first, no build step this frame.
  const bool drawMore = wantsMore.exchange(false);
  if (drawMore) requestUpdate();
  if (keysHeldAtEntry) {
    // The third click's release, and any key still down from the reader.
    if (!anyKeyHeld()) keysHeldAtEntry = false;
    return;
  }
  if (mappedInput.wasReleased(Button::Back)) {
    finishWith(false);
    return;
  }
  if (mappedInput.wasReleased(Button::Confirm)) {
    finishWith(true);
    return;
  }
  // Both halves' page keys, as the reader reads them (either way up).
  const auto front = ReaderUtils::getFrontPageTurnButtons(mappedInput);
  const bool next = mappedInput.wasPressed(Button::PageForward) || mappedInput.wasPressed(front.next);
  const bool prev = mappedInput.wasPressed(Button::PageBack) || mappedInput.wasPressed(front.previous);
  const int press = next == prev ? 0 : (next ? 1 : -1);
  const auto steps = repeat.update(press, ReaderUtils::heldPageTurn(mappedInput), mappedInput.getHeldTime());
  if (steps.cells != 0 || steps.sheets != 0) {
    // The render stops at its next thumbnail and lets go of the lock.
    inputWaiting = true;
    {
      RenderLock lock;
      step(steps.cells, steps.sheets);
    }
    inputWaiting = false;
    requestUpdate();
    return;
  }
  if (!drawMore) buildTick();
}

void ContactSheetActivity::step(const int cells, const int sheets) {
  const bool forward = cells + sheets > 0;
  const cs::Chapter c = chapter();
  const cs::Move move =
      sheets != 0 ? cs::moveSheet(view, c, forward, spineCount) : cs::moveCell(view, c, forward, spineCount);
  if (move == cs::Move::NextChapter) {
    openChapter(view.spine + 1);
    view = cs::enterNext(chapter());
  } else if (move == cs::Move::PrevChapter) {
    openChapter(view.spine - 1);
    view = cs::enterPrev(chapter());
  }
  if (move != cs::Move::None) shownStale = true;
}

void ContactSheetActivity::buildTick() {
  // With no key down, as the reader's own background build, and never next to
  // the page turner's radio.
  if (!section || buildFailed || keyContact() || anyKeyHeld()) return;
  if (bleturner::holdsHeap() || !chapterBuildMayRun(bleturner::status())) return;
  if (ESP.getFreeHeap() < BUILD_MIN_FREE_HEAP || ESP.getMaxAllocHeap() < BUILD_MIN_MAX_ALLOC) return;
  RenderLock lock(RenderLock::Mode::Try);
  if (!lock.ownsLock()) return;
  const int sheetEnd = view.first + cs::PER_SHEET;
  // Built far enough for the sheet and the page after it.
  if (laidOut && (!chapter().more || section->pageCount > sheetEnd)) return;
  if (!section->isBuilding()) {
    // A build allocates for the whole chapter: shed rebuildable TTF caches first, as the reader does.
    if (!renderer.getTtfFonts().empty()) {
      if (auto* fcm = renderer.getFontCacheManager()) fcm->releaseSdFontCaches();
    }
    bool started;
    {
      GfxRenderer::FrameBufferLoan loan(renderer);
      started = section->startBuild(spec);
    }
    if (!started) {
      LOG_ERR("CSHEET", "Could not start building spine %d", chapterSpine);
      buildFailed = true;
      requestUpdate();
      return;
    }
    laidOut = true;
    return;
  }
  if (!section->buildSomeMore(BUILD_PAGES_PER_TICK, &keyContact)) {
    LOG_ERR("CSHEET", "Building spine %d failed", chapterSpine);
    buildFailed = true;
    requestUpdate();
    return;
  }
  // A build step may lend the framebuffer: every render draws it whole anyway.
  const cs::Chapter c = chapter();
  const int nowOnSheet = std::min(c.pages, sheetEnd);
  const int shownOnSheet = std::min(composedPages, sheetEnd);
  // New pages drawn a few at a time, and the last of the sheet's at once.
  const bool sheetDone = nowOnSheet == sheetEnd || !c.more;
  if ((nowOnSheet > shownOnSheet && (nowOnSheet - shownOnSheet >= REDRAW_PAGES || sheetDone)) ||
      (composedMore && !c.more)) {
    requestUpdate();
  }
}

void ContactSheetActivity::finishWith(const bool open) {
  ActivityResult result;
  if (open) {
    RenderLock lock;
    ProgressChangeResult to;
    to.spineIndex = view.spine;
    to.page = view.focus;
    to.totalPages = chapter().pages;
    result.data = to;
  } else {
    result.isCancelled = true;
  }
  setResult(std::move(result));
  finish();
}

bool ContactSheetActivity::anyMissing() const {
  const cs::Chapter c = chapter();
  for (int cell = 0; cell < cs::PER_SHEET; ++cell) {
    if (cs::cellAt(view, c, cell) == cs::Cell::Page && slots.find(view.spine, view.first + cell) < 0) return true;
  }
  return false;
}

void ContactSheetActivity::render(RenderLock&&) {
  if (!cache || !scratch) return;
  // A sheet just moved to shows at once, its pages drawn after.
  if (!shownStale) renderMissing();
  if (inputWaiting) {
    wantsMore = true;  // the key moves the sheet: draw that instead
    return;
  }
  compose();
  shownStale = false;
  wantsMore = anyMissing();
}

void ContactSheetActivity::renderMissing() {
  if (!section || !laidOut) return;
  const cs::Chapter c = chapter();
  const unsigned long started = millis();
  const int focusCell = view.focus - view.first;
  int drawn = 0;
  // From the focused page outwards.
  for (int d = 0; d < 2 * cs::PER_SHEET; ++d) {
    const int cell = focusCell + (d % 2 == 1 ? (d + 1) / 2 : -(d / 2));
    if (cell < 0 || cell >= cs::PER_SHEET || cs::cellAt(view, c, cell) != cs::Cell::Page) continue;
    const int page = view.first + cell;
    if (slots.find(view.spine, page) >= 0) continue;
    if (inputWaiting || (drawn > 0 && millis() - started >= BATCH_MS)) break;
    const int slot = slots.claim(view.spine, page);
    uint8_t* const out = cache.get() + static_cast<size_t>(slot) * cs::THUMB_BYTES;
    // A page that will not load shows blank rather than being tried again on every render.
    if (!drawThumbnail(page, out)) memset(out, 0, cs::THUMB_BYTES);
    slots.fill(slot);
    ++drawn;
  }
  if (drawn > 0) LOG_DBG("CSHEET", "%d thumbnail(s) in %lums", drawn, millis() - started);
}

bool ContactSheetActivity::drawThumbnail(const int page, uint8_t* const out) {
  const auto p = section->loadPage(page);
  if (!p) {
    LOG_ERR("CSHEET", "Could not load page %d of spine %d", page, chapterSpine);
    return false;
  }
  // The whole page into the scratch frame, as the reader draws it; pictures as
  // their outlines, which keep the page's shape without the decode.
  renderer.beginStripTarget(scratch.get(), 0, renderer.getDisplayHeight());
  renderer.clearScreen(0xFF);
  if (auto* fcm = renderer.getFontCacheManager()) {
    auto scope = fcm->createPrewarmScope();
    p->renderWithImagePlaceholders(renderer, fontId, opening.marginLeft, opening.marginTop);  // scan only
    scope.endScanAndPrewarm();
  }
  p->renderWithImagePlaceholders(renderer, fontId, opening.marginLeft, opening.marginTop);
  renderer.endStripTarget();
  const thumbnail::Frame frame{scratch.get(), renderer.getDisplayWidthBytes(), renderer.getDisplayWidth(),
                               renderer.getDisplayHeight(), renderer.getOrientation() == GfxRenderer::PortraitInverted};
  thumbnail::downsample(frame, cs::PAGE_W, cs::PAGE_H, cs::SCALE, out);
  return true;
}

void ContactSheetActivity::blit(const uint8_t* const bits, const int x, const int y) const {
  for (int ty = 0; ty < cs::THUMB_H; ++ty) {
    const uint8_t* const row = bits + ty * cs::THUMB_ROW_BYTES;
    for (int b = 0; b < cs::THUMB_ROW_BYTES; ++b) {
      if (row[b] == 0) continue;
      for (int bit = 0; bit < 8; ++bit) {
        const int tx = b * 8 + bit;
        if (tx < cs::THUMB_W && (row[b] & (0x80 >> bit))) renderer.drawPixel(x + tx, y + ty, true);
      }
    }
  }
}

void ContactSheetActivity::drawPanel(const int firstCell) {
  renderer.clearScreen();
  const cs::Chapter c = chapter();
  if (firstCell == 0 && epub) {
    // The chapter's title over the panel read first.
    const int toc = epub->getTocIndexForSpineIndex(view.spine);
    if (toc >= 0) {
      const std::string title = epub->getTocItem(toc).title;
      renderer.drawText(
          UI_10_FONT_ID, cs::LEFT, cs::HEADER_Y,
          renderer.truncatedText(UI_10_FONT_ID, title.c_str(), cs::PAGE_W - 2 * cs::LEFT, EpdFontFamily::BOLD).c_str(),
          true, EpdFontFamily::BOLD);
    }
  }
  const int lineHeight = renderer.getLineHeight(UI_10_FONT_ID);
  for (int i = 0; i < cs::PER_PANEL; ++i) {
    const int cell = firstCell + i;
    const cs::Cell state = cs::cellAt(view, c, cell);
    if (state == cs::Cell::Empty) continue;
    const int page = view.first + cell;
    const cs::Rect t = cs::thumbRect(i);
    renderer.drawRect(t.x - 1, t.y - 1, t.w + 2, t.h + 2, true);  // the page's edge
    if (state == cs::Cell::Building) {
      const std::string text =
          renderer.truncatedText(UI_10_FONT_ID, tr(STR_CONTACT_SHEET_BUILDING), t.w - 8, EpdFontFamily::REGULAR);
      const int w = renderer.getTextWidth(UI_10_FONT_ID, text.c_str());
      renderer.drawText(UI_10_FONT_ID, t.x + (t.w - w) / 2, t.y + (t.h - lineHeight) / 2, text.c_str());
    } else {
      const int slot = slots.find(view.spine, page);
      if (slot >= 0) {
        slots.touch(slot);
        blit(cache.get() + static_cast<size_t>(slot) * cs::THUMB_BYTES, t.x, t.y);
      }
    }
    char label[8];
    snprintf(label, sizeof(label), "%d", page + 1);
    const cs::Rect l = cs::labelRect(i);
    renderer.drawText(UI_10_FONT_ID, l.x + (l.w - renderer.getTextWidth(UI_10_FONT_ID, label)) / 2, l.y + 1, label);
    if (page == view.focus) {
      const cs::Rect f = cs::focusRect(i);
      renderer.drawRect(f.x, f.y, f.w, f.h, cs::FOCUS_LINE, true);
    }
  }
}

void ContactSheetActivity::compose() {
  const bool mirrored = dual_panel::spreadMirrored(renderer);
  // Panel B's half first, drawn with panel A's renderer, which holds the fonts.
  drawPanel(cs::firstCellOn(false, mirrored));
  dual_panel::copyFromPanelA();
  drawPanel(cs::firstCellOn(true, mirrored));
  dual_panel::displayPanels(HalDisplay::FAST_REFRESH, dual_panel::BOTH);
  const cs::Chapter c = chapter();
  composedPages = c.pages;
  composedMore = c.more;
}

#endif
