// dip-2hi.5: EpubReaderActivity's dyad.ink-only members, kept out of upstream's
// file so a CrossPoint sync does not have to merge them: two-page spreads,
// panel B's chapter card, companion and Word notes, the notes panel, the closing bookmark,
// the cover's highlight and last line, jump-back and button chords.
#include <BoardConfig.h>

#if FREEINK_DEVICE_DYADINK

#include <BlePageTurner.h>
#include <Epub/Page.h>
#include <Epub/blocks/ImageBlock.h>
#include <Epub/blocks/TextBlock.h>
#include <Epub/converters/ImageDecoderFactory.h>
#include <FontCacheManager.h>
#include <FsHelpers.h>
#include <GfxRenderer.h>
#include <HalDisplay.h>
#include <HalFrontlight.h>
#include <HalGPIO.h>
#include <HalLid.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <SafeWrite.h>
#include <TrustedTime.h>
#include <WiFi.h>
#include <esp_system.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <iterator>
#include <limits>

#include "BookFontSystem.h"
#include "BookmarkEntry.h"
#include "ClippingStore.h"
#include "CrossPointSettings.h"
#include "KOReaderCredentialStore.h"
#include "MappedInputManager.h"
#include "ProgressMapper.h"
#include "ReaderFontSizes.h"
#include "ReaderLineSpacing.h"
#include "RecentBooksStore.h"
#include "SdCardFont.h"
#include "SdCardFontSystem.h"
#include "SilentRestart.h"
#include "activities/network/WifiSelectionActivity.h"
#include "activities/reader/ChapterBuildGate.h"
#include "activities/reader/ClipSelectionActivity.h"
#include "activities/reader/DictionaryWordSelectActivity.h"
#include "activities/reader/EpubReaderActivity.h"
#include "activities/reader/EpubReaderBookmarksActivity.h"
#include "activities/reader/EpubReaderChapterSelectionActivity.h"
#include "activities/reader/EpubReaderClippingListActivity.h"
#include "activities/reader/EpubReaderFootnoteSelectActivity.h"
#include "activities/reader/EpubReaderPercentSelectionActivity.h"
#include "activities/reader/EpubReaderUtils.h"
#include "activities/reader/KOReaderSyncActivity.h"
#include "activities/reader/QrDisplayActivity.h"
#include "activities/reader/ReaderActivity.h"
#include "activities/reader/ReaderToolbarUi.h"
#include "activities/reader/ReaderUtils.h"
#include "activities/settings/TextSettingsActivity.h"
#include "clippings/ClippingPreview.h"
#include "clippings/ClippingText.h"
#include "clippings/ClippingsManager.h"
#include "components/UITheme.h"
#include "components/themes/dyadell/DyadellTheme.h"
#include "dyadink/BookFontBudget.h"
#include "dyadink/Breadcrumbs.h"
#include "dyadink/ClosingBookmarks.h"
#include "dyadink/Companion.h"
#include "dyadink/ContactSheetActivity.h"
#include "dyadink/CoverDeckPlace.h"
#include "dyadink/CoverDisplay.h"
#include "dyadink/CoverHighlight.h"
#include "dyadink/CoverInfo.h"
#include "dyadink/DualPanel.h"
#include "dyadink/GlossPanel.h"
#include "dyadink/HomePlace.h"
#include "dyadink/KeyContact.h"
#include "dyadink/LastLine.h"
#include "dyadink/LookupPeek.h"
#include "dyadink/LoupeActivity.h"
#include "dyadink/NoteText.h"
#include "dyadink/NotesPanelActivity.h"
#include "dyadink/PaceStore.h"
#include "dyadink/PagePin.h"
#include "dyadink/PinSideActivity.h"
#include "dyadink/ReadingLogKept.h"
#include "dyadink/SpreadLayout.h"
#include "dyadink/SpreadStatusBar.h"
#include "dyadink/TypographySample.h"
#include "dyadink/WakeWord.h"
#include "fontIds.h"
#include "util/BookmarkFile.h"
#include "util/BookmarkUtil.h"
#include "util/ButtonNavigator.h"
#include "util/PageTurn.h"
#include "util/ScreenshotUtil.h"

void toggleFrontlight();  // main.cpp

void EpubReaderActivity::saveClosingBookmark() {
  // dip-q1f.18: the lid closed on this page. Only with a clock to trust: an
  // undated closing bookmark answers nothing. ActivityManager holds the render
  // lock around onExit.
  // Not on the end-of-book screen: that is past the last page, not a page.
  const int64_t now = trustedtime::trustedNow();
  if (!section || !epub || now <= 0 || isAtEndOfBook() || currentSpineIndex < 0 ||
      currentSpineIndex >= epub->getSpineItemsCount()) {
    return;
  }
  // From the file, not the cache: the Bookmarks list may have changed it
  // since (a rename or delete just before the lid closed). A file that is
  // there but will not load is left alone rather than overwritten.
  std::vector<BookmarkEntry> bookmarks;
  if (!BookmarkFile::load(epub->getPath(), bookmarks) &&
      Storage.exists(BookmarkUtil::getBookmarkPath(epub->getPath()).c_str())) {
    LOG_ERR("ERS", "Bookmarks did not load; no closing bookmark");
    return;
  }
  const int pageCount = section->estimatedTotalPages();
  BookmarkEntry entry = bookmarkEntryHere(section->currentPage, pageCount);
  entry.closedAt = now;
  if (closing_bookmarks::add(bookmarks, entry) && !BookmarkFile::save(epub->getPath(), bookmarks)) {
    LOG_ERR("ERS", "Failed to save the closing bookmark");
  }
  cachedBookmarks = std::move(bookmarks);
}

void EpubReaderActivity::saveCoverHighlight() const {
  // dip-q1f.11: the cover's Highlight layout shows one of this book's
  // highlights, picked at random as the reader closes (the clippings are
  // unloaded before the cover redraws for sleep). With the layout off (not
  // chosen, nor in a deck that turns, dip-q1f.36), or no highlights, nothing
  // is kept: the text stays only in the book's clippings.
  // ActivityManager holds the render lock around onExit.
  std::string text;
  if (cover_deck::layoutInUse(CrossPointSettings::COVER_LAYOUT_HIGHLIGHT) && CLIPPINGS.hasClippings()) {
    const auto count = static_cast<uint32_t>(CLIPPINGS.clippingCount());
    char preview[clippingPreview::BUFFER_BYTES];
    size_t length = 0;
    if (CLIPPINGS.readClippingPreview(cover_highlight::pick(count, esp_random()), preview, sizeof(preview), length)) {
      text.assign(preview, std::min(length, sizeof(preview) - 1));
    }
  }
  cover_info::saveHighlight(bookPath, text);
}

namespace {
std::vector<last_line::Word> pageWords(const Page& page, size_t maxWords, size_t bytesLeft) {
  // The words are joined by their places in the source, so a word split at an
  // italic stays whole.
  std::vector<last_line::Word> words;
  for (const auto& element : page.elements) {
    if (element->getTag() != TAG_PageLine) continue;
    const TextBlock* block = static_cast<const PageLine&>(*element).getBlock();
    if (!block) continue;
    const uint16_t count = block->wordCount();
    for (uint16_t i = 0; i < count; ++i) {
      const size_t length = block->wordTextLen(i);
      if (words.size() >= maxWords || length > bytesLeft) return words;
      bytesLeft -= length;
      const auto source = block->wordSourceRange(i);
      words.push_back({std::string(block->wordText(i), length), block->wordHasDiscretionaryHyphen(i), i + 1 == count,
                       block->wordStartsParagraph(i), source.start, source.end});
    }
  }
  return words;
}
}  // namespace

std::string EpubReaderActivity::typographySample() const {
  RenderLock lock;
  if (!section || !dual_panel::present()) return {};
  const auto page = section->loadPage(section->currentPage);
  if (!page) return {};
  return typography_sample::paragraph(pageWords(*page, typography_sample::MAX_WORDS, typography_sample::MAX_BYTES));
}

std::string EpubReaderActivity::pageText(const Page& page, bool* const startsParagraph) {
  const auto words = pageWords(page, SIZE_MAX, SIZE_MAX);
  if (startsParagraph) *startsParagraph = !words.empty() && words.front().startsParagraph;
  return last_line::joinWords(words);
}

std::unique_ptr<Page> EpubReaderActivity::previousChapterLastPage() const {
  // Only a chapter already laid out in full, at this layout: no build on the way out.
  if (!epub || currentSpineIndex <= 0 || buildViewportWidth == 0) return nullptr;
  Section previous(epub, currentSpineIndex - 1, renderer);
  if (!previous.loadSectionFile(SETTINGS.readerRenderSpec(buildViewportWidth, buildViewportHeight)) ||
      previous.isPartial() || previous.pageCount == 0) {
    return nullptr;
  }
  return previous.loadPage(previous.pageCount - 1);
}

std::string EpubReaderActivity::lastLineHere() const {
  // dip-q1f.9: the last sentence on the page before the reading position,
  // one the reader has read; on a chapter's first page, the previous
  // chapter's last (Albert, 2026-11-28).
  if (!section) return std::string();
  const auto page = section->currentPage > 0 ? section->loadPage(section->currentPage - 1) : previousChapterLastPage();
  if (!page) return std::string();
  bool startsParagraph = false;
  const std::string text = pageText(*page, &startsParagraph);
  return last_line::lastSentence(text, last_line::MAX_CHARS, startsParagraph);
}

void EpubReaderActivity::saveHomePlace() const {
  // dip-7cg.55.4: Dyadell's Open book home shows this place.
  if (SETTINGS.uiTheme != CrossPointSettings::DYADELL || !epub) return;
  // A reader closed before its chapter loaded knows no place: keep the last one.
  if (!section && !lastLineReleased) return;
  home_place::Place place;
  place.path = bookPath;
  const int tocIndex = epub->getTocIndexForSpineIndex(currentSpineIndex);
  if (tocIndex >= 0) place.chapter = epub->getTocItem(tocIndex).title;
  if (section) {
    const auto page = static_cast<int>(section->currentPage);
    place.page = page + 1;
    place.pages = static_cast<int>(section->estimatedTotalPages() + 0.5f);
    place.minutesLeft =
        reading_pace::minutesLeft(records.pace(), reading_pace::pagesLeft(section->estimatedTotalPages(), page));
    place.line = lastLineHere();
  } else if (lastLineReleased) {
    place.line = *lastLineReleased;
  }
  home_place::save(place);
}

void EpubReaderActivity::keepLastLineForRelease() {
  // dip-q1f.9: while Last line read is chosen, or in a deck that turns (dip-q1f.36).
  if (cover_deck::layoutInUse(CrossPointSettings::COVER_LAYOUT_LAST_LINE)) lastLineReleased = lastLineHere();
}

void EpubReaderActivity::saveLastLineForCover() const {
  // dip-q1f.9: kept on the card only while the Last line read layout is
  // chosen or in a deck that turns (dip-q1f.36), saved each time the reader
  // closes, the way to sleep included.
  // ActivityManager holds the render lock around onExit. With the section
  // released for a child screen (the chapter list, Text settings), the line
  // taken as it was released stands for the place.
  if (!cover_deck::layoutInUse(CrossPointSettings::COVER_LAYOUT_LAST_LINE)) {
    cover_info::saveLastLine(bookPath, std::string());
    return;
  }
  if (section) {
    cover_info::saveLastLine(bookPath, lastLineHere());
  } else if (lastLineReleased) {
    cover_info::saveLastLine(bookPath, *lastLineReleased);
  } else {
    // No line for this place (a section that failed to build): none rather
    // than an older one, so the cover shows Book info.
    cover_info::saveLastLine(bookPath, std::string());
  }
}

reader_records::Settings EpubReaderActivity::recordSettings() const {
  reader_records::Settings settings;
  settings.paceKept = home_place::readingPaceKept();
  settings.logKept = home_place::readingLogKept();
  settings.coverPet = SETTINGS.coverPet;
  settings.colophon = SETTINGS.coverColophon;
  settings.goalMs = static_cast<uint32_t>(SETTINGS.readingGoalMinutes) * 60000u;
  return settings;
}

namespace {
const std::string NO_BOOK;  // no book open: no path, no cache
}

void EpubReaderActivity::loadRecords() {
  if (!epub) {
    records.load(recordSettings(), NO_BOOK, NO_BOOK);
    return;
  }
  records.load(recordSettings(), epub->getPath(), epub->getCachePath());
}

colophon::Place EpubReaderActivity::colophonPlace() const {
  // pageTurn()'s own test of whether a forward turn leaves the section.
  bool nextTurnEnds = false;
  if (section) {
    const bool morePagesFollow = section->isBuilding() || section->isPartial();
    const int page = std::max(0, static_cast<int>(section->currentPage));
    nextTurnEnds = dual_panel::spreadActive(renderer)
                       ? !spread::forwardStaysInSection(static_cast<uint16_t>(page), section->pageCount,
                                                        morePagesFollow, spreadOnePage())
                       : !page_turn::forwardStaysInSection(page, section->pageCount, morePagesFollow);
  }
  return colophon::place(isAtEndOfBook(), currentSpineIndex + 1 >= epub->getSpineItemsCount(), section != nullptr,
                         nextTurnEnds);
}

void EpubReaderActivity::saveRecords() {
  // ActivityManager holds the render lock around onExit.
  if (!epub) {
    records.save(recordSettings(), NO_BOOK, isAtEndOfBook(), colophon::Place::NOT_KNOWN);
    return;
  }
  records.save(recordSettings(), epub->getPath(), isAtEndOfBook(), colophonPlace());
}

void EpubReaderActivity::noteLoupeImage() {
  // dip-q1f.27: with the section released for a child screen, the spread has
  // not changed since the last look.
  RenderLock lock;
  if (section && dual_panel::spreadActive(renderer)) {
    loupeImagePath.clear();
    // Panel A's page, then the one beside it; the loupe draws the image itself.
    const int first = section->currentPage;
    for (int page = first; page <= first + 1 && page < section->pageCount && loupeImagePath.empty(); ++page) {
      const auto p = section->loadPage(page);
      if (!p) continue;
      for (const auto& element : p->elements) {
        if (element->getTag() != TAG_PageImage) continue;
        const std::string& path = static_cast<const PageImage&>(*element).getImageBlock().getImagePath();
        if (ImageDecoderFactory::isFormatSupported(path)) {
          loupeImagePath = path;
          break;
        }
      }
    }
  } else if (!dual_panel::spreadActive(renderer)) {
    loupeImagePath.clear();
  }
  loupe_entry::offer(!loupeImagePath.empty());
}

void EpubReaderActivity::openLoupe() {
  if (loupeImagePath.empty()) {
    requestUpdate();
    return;
  }
  auto loupe = makeUniqueNoThrow<LoupeActivity>(renderer, mappedInput, loupeImagePath);
  if (!loupe) {
    LOG_ERR("ERS", "OOM: LoupeActivity");
    requestUpdate();
    return;
  }
  startActivityForResult(std::move(loupe), [this](const ActivityResult&) {
    pagesUntilFullRefresh = 1;  // the spread replaces both panels cleanly
    requestUpdate();
  });
}

void EpubReaderActivity::openNotesPanel() {
  // The notes cited on both visible pages, taken under the render lock: a
  // render in flight rewrites both lists. They open from loop() once panel A
  // shows the spread again.
  constexpr size_t MAX_NOTES = 16;
  RenderLock lock;
  pendingNotes = note_text::spreadNotes(currentPageFootnotes, spreadRightFootnotes, MAX_NOTES);
  pendingNotesSince = millis();
  pendingNotesRedrawAsked = false;
}

void EpubReaderActivity::startNotesPanel() {
  auto panel =
      makeUniqueNoThrow<NotesPanelActivity>(renderer, mappedInput, epub, currentSpineIndex, std::move(pendingNotes));
  pendingNotes.clear();
  if (!panel) {
    LOG_ERR("ERA", "OOM: NotesPanelActivity");
    return;
  }
  // Back always returns to the spread, wherever the notes were opened from.
  startActivityForResult(std::move(panel), [this](const ActivityResult& result) {
    if (!result.isCancelled) navigateToHref(std::get<FootnoteResult>(result.data).href, true);
    requestUpdate();
  });
}

void EpubReaderActivity::renderSpreadRightPage(const int orientedMarginTop, const int orientedMarginLeft) {
  const int left = section->currentPage;
  const int right = spreadPages.b;
  renderer.clearScreen();
  spreadRightHasImages = false;
  spreadRightVisibleOffset.reset();
  spreadRightPage.reset();
  spreadRightFootnotes.clear();  // dip-q1f.3: none unless panel B shows a page
  if (wakeWordActive()) {        // dip-q1f.30: until the reading position moves
    drawWakeWord();
    wakeWordAt = gloss::PageKey{sectionSerial, currentSpineIndex, left};
    dual_panel::copyFromPanelA();
    return;
  }
  // dip-q1f.24: a pinned page is panel B's own picture; render() shows it.
  if (pagePinned()) return;
  if (companionActive()) {
    // A turn leaves the companion as it is on panel B when nothing else has
    // drawn there and the chapter is the same: keep its framebuffer and skip
    // the redraw and its card reads.
    const bool unchanged = spreadRenderIsTurn && spreadShown.valid && spreadShown.sectionSerial == sectionSerial &&
                           spreadShown.spine == currentSpineIndex && spreadShown.b == spread::COMPANION &&
                           dual_panel::refreshCount(dual_panel::PANEL_B) == spreadShown.refreshesB;
    if (unchanged) return;
    drawCompanion();
  } else if (glossActive()) {
    // dip-q1f.25: a turn leaves Word notes on panel B as they are, when nothing
    // else has drawn there; glossTick() fills in the new page's once it shows.
    glossPage = gloss::PageKey{sectionSerial, currentSpineIndex, left};
    const bool unchanged = spreadRenderIsTurn && spreadShown.valid && spreadShown.b == spread::GLOSS &&
                           dual_panel::refreshCount(dual_panel::PANEL_B) == spreadShown.refreshesB;
    if (unchanged) return;
    drawGlossInRender();
  } else if (!dual_panel::spreadMirrored(renderer) && chapterCardShows(right == spread::NONE, left)) {
    drawChapterCard();
  } else if (right >= 0) {
    auto page = takeTurnPage(right);  // dip-7cg.76.4: loaded as the key went down
    if (!page) page = section->loadPage(right);
    if (page) {
      const int fontId = SETTINGS.getReaderFontId();
      // The status bar reads the section's current page and its bookmark flag:
      // show panel B's own. renderBook() sets panel A's flag after this.
      section->currentPage = right;
      updateBookmarkFlag();
      spreadRightHasImages = page->hasImages();
      spreadRightVisibleOffset = page->visibleTextOffset;
      spreadRightFootnotes = page->footnotes;  // dip-q1f.3: panel B's notes too
      renderer.setDitherImagesInBw(!spreadImagesInGrey());
      {
        auto scope = renderer.getFontCacheManager()->createPrewarmScope();
        page->render(renderer, fontId, orientedMarginLeft, orientedMarginTop);
        renderStatusBar(true);
        scope.endScanAndPrewarm();
      }
      page->render(renderer, fontId, orientedMarginLeft, orientedMarginTop);
      renderStatusBar(true);
      renderer.setDitherImagesInBw(false);
      section->currentPage = left;
      // dip-7cg.76.7: kept for the grey pass, which would load it again.
      spreadRightPage = std::move(page);
      spreadRightPageIndex = right;
    } else {
      LOG_ERR("ERS", "Spread: could not load page %d for panel B", right);
      spreadPages.b = spread::NONE;  // panel B shows blank, not that page
    }
  }
  dual_panel::copyFromPanelA();
}

bool EpubReaderActivity::chapterCardShows(const bool secondPanelFree, const int firstPage) const {
  return SETTINGS.chapterEndCard &&
         chapter_card::shows(secondPanelFree, firstPage, section->pageCount,
                             !section->isBuilding() && !section->isPartial(), contentsChapterEndsHere());
}

bool EpubReaderActivity::renderSpreadPanelAWithoutPage(const int orientedMarginTop, const int orientedMarginLeft) {
  // dip-2hi.9: a mirrored spread whose first page, on panel B, ends the
  // chapter. Panel A, second in reading order, shows the chapter card or
  // nothing. Panel B's page is the reading position. The refresh follows
  // renderContents()'s spread branch.
  if (spreadPages.a != spread::NONE || !dual_panel::spreadMirrored(renderer)) return false;
  struct PxcSlotGuard {
    ~PxcSlotGuard() { ImageBlock::releaseRenderCache(); }
  } pxcSlotGuard;
  renderer.clearScreen();
  if (chapterCardShows(true, section->currentPage)) drawChapterCard();
  currentPageVisibleOffset = spreadRightVisibleOffset;
  currentPageFootnotes = std::move(spreadRightFootnotes);  // the reading page's notes
  spreadRightFootnotes.clear();
  currentPageLinks.clear();
  discardOverlayPage();
  const bool forced = forcedRefreshPending;
  forcedRefreshPending = false;
  const uint8_t panels = spreadPanelsToRefresh(forced, true);
  if (panels == 0) return true;
  const bool staggered = spreadOnePage();
  const auto c =
      spread::cadence(panels, staggered, pagesUntilFullRefresh, pagesUntilFullRefreshB, SETTINGS.getRefreshFrequency());
  pagesUntilFullRefresh = c.a;
  pagesUntilFullRefreshB = c.b;
  const auto mode = c.cleanup || forced ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH;
  // Panel B's page keeps its grey, as in any spread.
  const bool textGrey = SETTINGS.textAntiAliasing;
  const bool imagesGrey = SETTINGS.imageRendering != CrossPointSettings::IMAGES_DISPLAY_BW && spreadImagesInGrey() &&
                          spreadRightHasImages && (panels & dual_panel::PANEL_B);
  // As on any page, a grey image leaves ghosting the next turn cleans up.
  if (imagesGrey) {
    if (staggered) {
      pagesUntilFullRefreshB = 1;
    } else {
      pagesUntilFullRefresh = 1;
    }
  }
  const auto grayscale = renderer.grayscaleCapabilities(HalDisplay::GrayscaleMode::Overlay);
  if ((textGrey || imagesGrey) && (panels & dual_panel::PANEL_B) && grayscale.stripUploads && grayscale.asyncBase) {
    dual_panel::startPanels(mode, mode, panels);
    if (panels & dual_panel::PANEL_A) renderer.cleanupGrayscaleWithFrameBuffer();  // no grey: waits, reseeds
    renderSpreadGrayscale(nullptr, dual_panel::PANEL_B, textGrey, imagesGrey, SETTINGS.getReaderFontId(),
                          orientedMarginTop, orientedMarginLeft);
  } else {
    dual_panel::displayPanels(mode, mode, panels);
  }
  spreadARendered = true;
  spreadARefreshesAtRender = dual_panel::refreshCount(dual_panel::PANEL_A);
  if (staggered) recordSpreadShown(panels);
  lastRenderCompleteMs = millis();
  markPageRendered();
  return true;
}

void EpubReaderActivity::recordSpreadShown(const uint8_t panels) {
  spreadShown.valid = true;
  spreadShown.sectionSerial = sectionSerial;
  spreadShown.spine = currentSpineIndex;
  if (panels & dual_panel::PANEL_A) {
    spreadShown.a = spreadPages.a;
    spreadShown.imageA = dual_panel::imageHash(dual_panel::PANEL_A);
  }
  if (panels & dual_panel::PANEL_B) {
    spreadShown.b = spreadPages.b;
    spreadShown.imageB = dual_panel::imageHash(dual_panel::PANEL_B);
  }
  spreadShown.refreshesA = dual_panel::refreshCount(dual_panel::PANEL_A);
  spreadShown.refreshesB = dual_panel::refreshCount(dual_panel::PANEL_B);
}

uint8_t EpubReaderActivity::spreadPanelsToRefresh(const bool forced, const bool imagesDrawn) const {
  if (!spreadOnePage()) return dual_panel::BOTH;
  const bool sameLayout =
      spreadShown.valid && spreadShown.sectionSerial == sectionSerial && spreadShown.spine == currentSpineIndex;
  const auto sameImage = [&](const uint8_t panel, const uint32_t shown) {
    return imagesDrawn && dual_panel::imageHash(panel) == shown;
  };
  return spread::panelsToRefresh(
      spreadOnePage(), spreadRenderIsTurn, forced, sameLayout, spread::Shown{spreadShown.a, spreadShown.b}, spreadPages,
      dual_panel::refreshCount(dual_panel::PANEL_A) == spreadShown.refreshesA,
      dual_panel::refreshCount(dual_panel::PANEL_B) == spreadShown.refreshesB,
      sameImage(dual_panel::PANEL_A, spreadShown.imageA), sameImage(dual_panel::PANEL_B, spreadShown.imageB));
}

int EpubReaderActivity::nextSpreadPages(int (&pages)[2]) const {
  // The forward turn spreadPageTurn() would take: panel B held keeps its
  // picture, staggered turns move one page, whole spreads two.
  const auto page = static_cast<uint16_t>(std::max(0, section->currentPage));
  if (panelBHeld()) {
    pages[0] = page + 1;
    return 1;
  }
  const bool staggered = spreadOnePage();
  const auto count = static_cast<uint16_t>(section->pageCount);
  const spread::Shown now = spread::shownPages(page, count, staggered);
  const spread::Shown next =
      spread::shownPages(static_cast<uint16_t>(staggered ? page + 1 : spread::leftPageOf(page) + 2), count, staggered);
  int n = 0;
  for (const int shown : {next.a, next.b}) {
    if (shown >= 0 && shown != now.a && shown != now.b) pages[n++] = shown;
  }
  return n;
}

int EpubReaderActivity::spreadPagesPerTurn() const { return spreadOnePage() ? 1 : 2; }

void EpubReaderActivity::queuedTurnsDropped(const bool redrawNow) {
  if (!spreadGreySkipped) return;
  spreadRedrawOwed = true;
  if (redrawNow) requestUpdate();
}

std::optional<int> EpubReaderActivity::lookupWindowStart(const uint16_t page, const uint16_t count) const {
  if (!dual_panel::spreadActive(renderer) || panelBHeld()) return std::nullopt;
  return lookup_peek::firstPage(page, count, spreadOnePage());
}

bool EpubReaderActivity::panelAShowsSpread() const {
  return spreadARendered && dual_panel::refreshCount(dual_panel::PANEL_A) == spreadARefreshesAtRender;
}

bool EpubReaderActivity::spreadOnePage() const {
  return spread::onePageAtATime(spread::isPortrait(dual_panel::orientationOf(renderer)),
                                SETTINGS.spreadTurns == CrossPointSettings::SPREAD_TURNS_STAGGERED, panelBHeld());
}

bool EpubReaderActivity::notesBesidePage() const {
  // dip-q1f.3: portrait spreads only. Tall mode's landscape pages keep the
  // footnote action as it was, like the companion.
  return dual_panel::spreadActive(renderer) && renderer.getOrientation() == GfxRenderer::Portrait;
}

bool EpubReaderActivity::companionActive() const {
  // dip-q1f.8: tall mode (landscape spreads) shows no companion. dip-2hi.9:
  // upside down it shows on panel B, then on the left, beside the page.
  return companionShown && spread::isPortrait(dual_panel::orientationOf(renderer));
}

bool EpubReaderActivity::panelBHeld() const {
  return wakeWordActive() || companionActive() || pagePinned() || glossActive();
}

bool EpubReaderActivity::wakeWordActive() const {
  // Where the companion shows: portrait spreads.
  return wakeWordHeld && spread::isPortrait(dual_panel::orientationOf(renderer));
}

void EpubReaderActivity::takeWakeWord() {
  wakeWord = wake_word::take();
  wakeWordAt = gloss::PageKey{};
  wakeWordHeld = wakeWord != nullptr;
}

void EpubReaderActivity::drawWakeWord() const {
  // The companion's margins and heading; the word as the cover shows it, a
  // short rule, its meaning, then the sentence it was met in and the book.
  constexpr int SIDE = 36;
  constexpr int RULE_WIDTH = 48;
  constexpr int RULE_HEIGHT = 2;
  constexpr int GAP = 18;
  constexpr int SENTENCE_LINES = 6;
  const cover_word::Entry& word = *wakeWord;
  const int textWidth = renderer.getScreenWidth() - 2 * SIDE;
  const int hintHeight = renderer.getLineHeight(UI_10_FONT_ID);
  const int bottom = renderer.getScreenHeight() - 40 - hintHeight - GAP;
  int y = 48;
  renderer.drawText(UI_12_FONT_ID, SIDE, y, tr(STR_COVER_LAYOUT_WORD), true, EpdFontFamily::BOLD);
  y += 48;
  const int wordHeight = renderer.getLineHeight(NOTOSANS_18_FONT_ID);
  for (const auto& line :
       renderer.wrappedText(NOTOSANS_18_FONT_ID, word.word.c_str(), textWidth, 2, EpdFontFamily::BOLD)) {
    renderer.drawText(NOTOSANS_18_FONT_ID, SIDE, y, line.c_str(), true, EpdFontFamily::BOLD);
    y += wordHeight;
  }
  y += GAP;
  renderer.fillRect(SIDE, y, RULE_WIDTH, RULE_HEIGHT, true);
  y += RULE_HEIGHT + GAP;

  // The sentence and the book are measured first: the meaning has the room left.
  const int lineHeight = renderer.getLineHeight(NOTOSANS_14_FONT_ID);
  const int smallHeight = renderer.getLineHeight(NOTOSANS_12_FONT_ID);
  const std::string quoted = word.sentence.empty() ? std::string() : "\xE2\x80\x9C" + word.sentence + "\xE2\x80\x9D";
  const auto sentence = quoted.empty() ? std::vector<std::string>{}
                                       : renderer.wrappedText(NOTOSANS_14_FONT_ID, quoted.c_str(), textWidth,
                                                              SENTENCE_LINES, EpdFontFamily::ITALIC);
  const auto title = word.title.empty() ? std::vector<std::string>{}
                                        : renderer.wrappedText(NOTOSANS_12_FONT_ID, word.title.c_str(), textWidth, 2);
  const int metIn = sentence.empty() ? 0 : GAP + smallHeight + static_cast<int>(sentence.size()) * lineHeight;
  const int book = title.empty() ? 0 : GAP / 2 + static_cast<int>(title.size()) * smallHeight;
  const int room = bottom - y - metIn - book;
  if (!word.definition.empty() && room >= lineHeight) {
    for (const auto& line :
         renderer.wrappedText(NOTOSANS_14_FONT_ID, word.definition.c_str(), textWidth, room / lineHeight)) {
      renderer.drawText(NOTOSANS_14_FONT_ID, SIDE, y, line.c_str());
      y += lineHeight;
    }
  }
  if (!sentence.empty()) {
    y += GAP;
    renderer.drawText(NOTOSANS_12_FONT_ID, SIDE, y, tr(STR_WAKE_WORD_MET_IN), true, EpdFontFamily::BOLD);
    y += smallHeight;
    for (const auto& line : sentence) {
      renderer.drawText(NOTOSANS_14_FONT_ID, SIDE, y, line.c_str(), true, EpdFontFamily::ITALIC);
      y += lineHeight;
    }
  }
  if (!title.empty()) {
    y += GAP / 2;
    for (const auto& line : title) {
      renderer.drawText(NOTOSANS_12_FONT_ID, SIDE, y, line.c_str());
      y += smallHeight;
    }
  }
  renderer.drawText(UI_10_FONT_ID, SIDE, renderer.getScreenHeight() - 40 - hintHeight, tr(STR_WAKE_WORD_READ_ON));
}

void EpubReaderActivity::drawChapterEdge(const bool panelB, const int page, const int count) const {
  if (!section || page < 1 || page > section->pageCount || count < 1 ||
      buildViewportHeight < spread_status::EDGE_HEIGHT)
    return;
  const bool pair = dual_panel::spreadActive(renderer) && spread::isPortrait(dual_panel::orientationOf(renderer));
  const auto side = spread_status::edgeSide(pair, panelB || pinCapturing, dual_panel::spreadMirrored(renderer));
  int top, right, bottom, left;
  renderer.getOrientedViewableTRBL(&top, &right, &bottom, &left);
  const int x =
      side == spread_status::Side::Left ? left : renderer.getScreenWidth() - right - spread_status::EDGE_WIDTH;
  const int y = textTop(top) + spread_status::edgeOffset(page, count, buildViewportHeight);
  renderer.fillRect(x, y, spread_status::EDGE_WIDTH, spread_status::EDGE_HEIGHT, true);
}

bool EpubReaderActivity::spreadBarsShown() const {
  return dual_panel::spreadActive(renderer) && (!panelBHeld() || pinCapturing);
}

void EpubReaderActivity::toggleCompanion() {
  // dip-q1f.5: panel B switches between the next page and the companion. It,
  // a pinned page and Word notes exclude each other.
  if (dual_panel::spreadActive(renderer) && spread::isPortrait(dual_panel::orientationOf(renderer))) {
    RenderLock lock;
    dropPin();
    wakeWordHeld = false;  // dip-q1f.30
    companionShown = !companionShown;
    if (companionShown) dropWordNotes();
  }
  requestUpdate();
}

bool EpubReaderActivity::pagePinned() const {
  return pinFrame &&
         page_pin::kept(dual_panel::spreadActive(renderer), dual_panel::orientationOf(renderer), pinOrientation);
}

// dip-q1f.24: the menu's pin row, as choosing it would act now.
StrId EpubReaderActivity::pinRowLabel() const { return pinFrame ? StrId::STR_UNPIN_PAGE : StrId::STR_PIN_PAGE; }

bool EpubReaderActivity::pinRowAsks() const { return !pinFrame && page_pin::asksSide(spreadPages); }

void EpubReaderActivity::pinOrUnpinPage() {
  // dip-q1f.24: a pin there is dropped; otherwise the page shown is pinned, or
  // with a page on each panel the reader is asked which.
  bool unpinned = false;
  bool asks = false;
  {
    RenderLock lock;
    unpinned = pinFrame != nullptr;
    dropPin();
    asks = page_pin::asksSide(spreadPages);
  }
  if (unpinned || !dual_panel::spreadActive(renderer) || !spread::isPortrait(dual_panel::orientationOf(renderer))) {
    requestUpdate();
    return;
  }
  if (!asks) {
    requestPin(page_pin::Pick::Only);
    return;
  }
  auto chooser = makeUniqueNoThrow<PinSideActivity>(renderer, mappedInput);
  if (!chooser) {
    LOG_ERR("ERS", "OOM: PinSideActivity");
    requestUpdate();
    return;
  }
  startActivityForResult(std::move(chooser), [this](const ActivityResult& result) {
    if (result.isCancelled) {
      openReaderMenu();
      return;
    }
    requestPin(std::get<MenuResult>(result.data).action == 0 ? page_pin::Pick::Left : page_pin::Pick::Right);
  });
}

void EpubReaderActivity::requestPin(const page_pin::Pick pick) {
  // The buffer is taken now, so a failure is told before anything changes;
  // the next render draws the page into it.
  {
    RenderLock lock;
    const size_t bytes = renderer.getBufferSize();
    auto frame = HalMemory::allocatePsram(bytes);
    if (frame) {
      pinFrame = std::move(frame);
      wakeWordHeld = false;  // dip-q1f.30
      pinRequest = pick;
      pinFromHeld = companionActive() || glossActive();  // before they go, below
      pinOrientation = dual_panel::orientationOf(renderer);
      ++pinSerial;
      // The companion, a pinned page and Word notes exclude each other.
      companionShown = false;
      dropWordNotes();
    } else {
      LOG_ERR("ERS", "OOM: pinned page (%u bytes of PSRAM); nothing pinned", static_cast<unsigned>(bytes));
      // The reader's timed message popup.
      clippingMessage = StrId::STR_PIN_FAILED;
      showClippingMessage = true;
      clippingMessageTime = millis();
    }
  }
  requestUpdate();
}

void EpubReaderActivity::takePinnedPage(const int orientedMarginLeft) {
  // The page as its panel showed it, before the pin: its spread's running head
  // and bar, in black and white with images dithered (a picture has no grey).
  const auto pick = pinRequest;
  pinRequest = page_pin::Pick::None;
  const bool staggered = SETTINGS.spreadTurns == CrossPointSettings::SPREAD_TURNS_STAGGERED;
  const bool mirrored = dual_panel::spreadMirrored(renderer);
  const auto reading = static_cast<uint16_t>(section->currentPage);
  const auto choice = page_pin::choose(pick, reading, section->pageCount, staggered, mirrored, pinFromHeld);
  auto page = choice.page >= 0 ? section->loadPage(choice.page) : nullptr;
  if (!page) {
    LOG_ERR("ERS", "Pin: could not load page %d; nothing pinned", choice.page);
    dropPin();
    return;
  }
  int marginTop, marginRight, marginBottom, marginLeft;
  renderer.getOrientedViewableTRBL(&marginTop, &marginRight, &marginBottom, &marginLeft);
  const spread::Shown shownNow = spreadPages;
  spreadPages = page_pin::spreadBefore(reading, section->pageCount, staggered, mirrored);  // the bar's progress
  pinCapturing = true;
  marginTop = textTop(marginTop);
  section->currentPage = choice.page;
  updateBookmarkFlag();
  const int fontId = SETTINGS.getReaderFontId();
  renderer.clearScreen();
  renderer.setDitherImagesInBw(true);
  {
    auto scope = renderer.getFontCacheManager()->createPrewarmScope();
    page->render(renderer, fontId, orientedMarginLeft, marginTop);
    renderStatusBar(choice.fromPanelB);
    scope.endScanAndPrewarm();
  }
  // Panel B's pages show no highlights (renderSpreadRightPage); panel A's do.
  if (!choice.fromPanelB) drawClippingHighlights(*page, fontId, marginTop, orientedMarginLeft);
  page->render(renderer, fontId, orientedMarginLeft, marginTop);
  renderStatusBar(choice.fromPanelB);
  renderer.setDitherImagesInBw(false);
  memcpy(pinFrame.get(), renderer.getFrameBuffer(), renderer.getBufferSize());
  pinCapturing = false;
  spreadPages = shownNow;
  section->currentPage = choice.resume;
  LOG_DBG("ERS", "Pinned page %d from panel %c; reading on at %d", choice.page, choice.fromPanelB ? 'B' : 'A',
          choice.resume);
}

void EpubReaderActivity::showPinnedPage() {
  if (!pinFrame) return;
  if (!pagePinned()) {
    // Turned, tall mode or no spreads: this render already drew without it.
    LOG_DBG("ERS", "Pin dropped: no portrait spread the way it was pinned");
    dropPin();
    return;
  }
  if (pinRequest != page_pin::Pick::None) return;  // not drawn yet
  dual_panel::showFrame(pinFrame.get(), pinSerial);
}

void EpubReaderActivity::dropPin() {
  if (!pinFrame) return;
  pinFrame.reset();
  pinRequest = page_pin::Pick::None;
  spreadShown.valid = false;  // the next spread refreshes both panels
}

bool EpubReaderActivity::glossActive() const {
  // dip-q1f.25: where the companion shows, and in its place.
  return glossShown && spread::isPortrait(dual_panel::orientationOf(renderer));
}

void EpubReaderActivity::toggleWordNotes() {
  // dip-q1f.25: panel B switches between the next page and Word notes. Their
  // session is made by the first render that draws them and freed here; turned
  // to landscape they stay on, hidden, as the companion does.
  if (dual_panel::spreadActive(renderer) && spread::isPortrait(dual_panel::orientationOf(renderer))) {
    RenderLock lock;
    glossShown = !glossShown;
    wakeWordHeld = false;  // dip-q1f.30
    glossSession.reset();
    glossPage = gloss::PageKey{};
    if (glossShown) {
      companionShown = false;
      dropPin();
    }
  }
  requestUpdate();
}

void EpubReaderActivity::dropWordNotes() {
  glossShown = false;
  glossSession.reset();
  glossPage = gloss::PageKey{};
}

void EpubReaderActivity::drawGlossInRender() {
  if (!glossSession) {
    glossSession.reset(new (std::nothrow) gloss_panel::Session());
    if (!glossSession) {
      LOG_ERR("GLOS", "OOM: Word notes (%u bytes)", static_cast<unsigned>(sizeof(gloss_panel::Session)));
    }
  }
  const auto status = glossSession ? glossSession->wanted(glossPage) : gloss_panel::Status::LowMemory;
  gloss_panel::draw(renderer, status, glossSession ? glossSession->notesFor(glossPage) : nullptr);
  if (glossSession) glossSession->showing(glossPage, status);
}

bool EpubReaderActivity::coverDisplayTick() {
  if (coverDefer.done() || !epub) return false;
  // The build ahead's clock: noted here too, as its tick does not run while
  // the chapter builds or pages are warmed.
  const unsigned long now = millis();
  const bool inputBusy = idleInputBusy();
  buildAheadQuiet.note(now, inputBusy, currentSpineIndex, section ? section->currentPage : -1);
  // A key down or a turn queued (behind its guard) goes first.
  if (inputBusy) return false;
  cover_defer::Frame frame{};
  frame.pageShown = lastRenderCompleteMs != 0;
  frame.working = backgroundBuildWanted() || idlePrewarmMoreMs != 0 || buildAheadOpen || overlay != Overlay::None;
  frame.quiet = buildAheadQuiet.quiet(now, coverDefer.quietMs());
  if (!coverDefer.due(frame, [this] { return cover_display::bookFrameBuilt(*epub); })) return false;
  // Not under the render lock: a text layout takes it to draw. A key contact
  // stops it (dip-7cg.76.17), as no turn is queued while this loop waits on
  // it; the cover is tried again once the reader rests, timed from the next
  // frame even when the key was let go before the loop saw it.
  if (!cover_display::showBook(*epub, key_contact::closed)) {
    coverDefer.gaveWay();
    buildAheadQuiet.restart();
  }
  return true;
}

bool EpubReaderActivity::glossTick() {
  // dip-q1f.25: after the page shows, never before. A key down or a turn
  // queued goes first, so a turn waits for one step at most: a list chunk, a
  // page's words or one lookup.
  if (!glossActive() || inputOverPage() || isAtEndOfBook()) return false;
  if (key_contact::closed() || anyButtonPressed() || pendingManualTurn != 0) return false;
  // The render task reads the session and draws on the panels.
  RenderLock lock(RenderLock::Mode::Try);
  if (!lock.ownsLock() || !glossSession || !section || !glossPage.valid()) return false;
  // Panel A shows glossPage once its render is done, until the next turn.
  if (glossPage.layout != sectionSerial || glossPage.spine != currentSpineIndex ||
      glossPage.page != section->currentPage) {
    return false;
  }
  auto& session = *glossSession;
  if (session.loadListStep() || session.openDictionaryStep()) return true;

  const auto showOnB = [this](const gloss_panel::Status status) {
    struct Shown {
      gloss_panel::Status status;
      const gloss::PageNotes* notes;
    } shown{status, glossSession->notesFor(glossPage)};
    dual_panel::showDrawn(
        renderer.getOrientation(),
        [](GfxRenderer& r, const void* context) {
          const auto* c = static_cast<const Shown*>(context);
          gloss_panel::draw(r, c->status, c->notes);
        },
        &shown);
    glossSession->showing(glossPage, status);
    // The reader drew panel B itself: the next turn may leave it alone.
    if (spreadShown.valid) {
      spreadShown.b = spread::GLOSS;
      spreadShown.refreshesB = dual_panel::refreshCount(dual_panel::PANEL_B);
      spreadShown.imageB = dual_panel::imageHash(dual_panel::PANEL_B);
    }
  };

  const auto status = session.wanted(glossPage);
  if (status == gloss_panel::Status::NoList && session.shown.key != glossPage) {
    // Once a page: the list may have been copied to the card since.
    session.retryMissingList();
    session.showing(glossPage, status);
    return true;
  }
  if (status != gloss_panel::Status::Working) {
    if (!session.showsAlready(glossPage, status)) {
      showOnB(status);
      return true;
    }
    if (status != gloss_panel::Status::Indexing) return false;  // panel B is up to date
    // Shown first, so panel B says why the keys wait. Once per dictionary;
    // the session is the loop task's alone meanwhile.
    lock.unlock();
    auto result = Dictionary::IndexResult::Ok;
    const bool built = session.buildIndex(result);
    RenderLock relock;
    session.indexBuilt(built, result);
    return true;
  }
  // Panel B keeps what it shows while this page's words are looked up.
  if (!session.working(glossPage)) {
    const auto page = section->loadPage(glossPage.page);
    if (!page) LOG_ERR("GLOS", "Page %d did not load; no words to note", glossPage.page);
    bool startsParagraph = false;
    const std::string text = page ? pageText(*page, &startsParagraph) : std::string();
    session.startPage(glossPage, text, startsParagraph);
    return true;
  }
  if (session.lookupStep()) showOnB(gloss_panel::Status::Notes);
  return true;
}

int EpubReaderActivity::contentsChapterKey() const {
  // The contents entry this file belongs to, so a chapter split over files is
  // one chapter; a file outside the contents is its own.
  const int toc = epub ? epub->getTocIndexForSpineIndex(currentSpineIndex) : -1;
  return toc >= 0 ? toc : -2 - currentSpineIndex;
}

bool EpubReaderActivity::contentsChapterEndsHere() const {
  const int next = currentSpineIndex + 1;
  const int tocNext = next < epub->getSpineItemsCount() ? epub->getTocIndexForSpineIndex(next) : -1;
  return chapter_card::endsChapter(epub->getTocIndexForSpineIndex(currentSpineIndex), tocNext);
}

void EpubReaderActivity::drawChapterCard() const {
  // dip-q1f.22: what the chapter just read came to, and what the next holds,
  // in the companion's UI fonts, into panel A's framebuffer for copying across.
  constexpr int SIDE = 36;
  const int width = renderer.getScreenWidth();
  const int textWidth = width - 2 * SIDE;
  const int lineHeight = renderer.getLineHeight(UI_10_FONT_ID);
  const auto minutesText = [](const int minutes) {
    char text[24];
    if (minutes >= 60) {
      snprintf(text, sizeof(text), tr(STR_TIME_LEFT_HOURS), minutes / 60, minutes % 60);
    } else {
      snprintf(text, sizeof(text), tr(STR_TIME_LEFT_MINUTES), minutes);
    }
    return std::string(text);
  };
  const auto tocTitle = [this](const int spine) {
    const int toc = epub->getTocIndexForSpineIndex(spine);
    return toc >= 0 ? epub->getTocItem(toc).title : std::string();
  };
  const auto line = [&](int& y, const std::string& text, const EpdFontFamily::Style style) {
    renderer.drawText(UI_10_FONT_ID, SIDE, y,
                      renderer.truncatedText(UI_10_FONT_ID, text.c_str(), textWidth, style).c_str(), true, style);
    y += lineHeight + 6;
  };

  int y = 48;
  renderer.drawText(UI_12_FONT_ID, SIDE, y, tr(STR_CHAPTER_END), true, EpdFontFamily::BOLD);
  y += 48;
  const std::string title = tocTitle(currentSpineIndex);
  if (!title.empty()) line(y, title, EpdFontFamily::REGULAR);
  y += 12;
  renderer.drawLine(SIDE, y, width - SIDE, y, true);
  y += 24;

  char text[96];
  const int minutes = chapter_card::minutesRead(chapterTime.msIn(contentsChapterKey()));
  if (minutes > 0) {
    snprintf(text, sizeof(text), tr(STR_CHAPTER_END_READ), minutesText(minutes).c_str());
    line(y, text, EpdFontFamily::REGULAR);
  }
  int highlights = 0;
  const int tocHere = epub->getTocIndexForSpineIndex(currentSpineIndex);
  for (size_t i = 0; i < CLIPPINGS.clippingCount(); ++i) {
    const Clipping* clipping = CLIPPINGS.clippingAt(i);
    // In any file of this contents chapter.
    if (clipping && (clipping->spineIndex == currentSpineIndex ||
                     (tocHere >= 0 && epub->getTocIndexForSpineIndex(clipping->spineIndex) == tocHere))) {
      ++highlights;
    }
  }
  snprintf(text, sizeof(text), tr(STR_CHAPTER_END_HIGHLIGHTS), highlights);
  line(y, text, EpdFontFamily::REGULAR);
  y += 12;
  renderer.drawLine(SIDE, y, width - SIDE, y, true);
  y += 24;

  const int next = currentSpineIndex + 1;
  if (next >= epub->getSpineItemsCount()) {
    line(y, tr(STR_CHAPTER_END_LAST), EpdFontFamily::REGULAR);
    return;
  }
  renderer.drawText(UI_12_FONT_ID, SIDE, y, tr(STR_CHAPTER_END_NEXT), true, EpdFontFamily::BOLD);
  y += 48;
  const int tocNext = epub->getTocIndexForSpineIndex(next);
  const std::string nextTitle = tocTitle(next);
  if (!nextTitle.empty()) line(y, nextTitle, EpdFontFamily::BOLD);
  const auto spineBytes = [this](const int spine) -> uint64_t {
    const size_t end = epub->getCumulativeSpineItemSize(spine);
    const size_t start = spine > 0 ? epub->getCumulativeSpineItemSize(spine - 1) : 0;
    return end > start ? end - start : 0;
  };
  // The next chapter's files: all those of its contents entry.
  uint64_t nextBytes = 0;
  for (int spine = next; spine < epub->getSpineItemsCount(); ++spine) {
    if (spine > next && (tocNext < 0 || epub->getTocIndexForSpineIndex(spine) != tocNext)) break;
    nextBytes += spineBytes(spine);
  }
  const int pages = chapter_card::estimatePages(section->pageCount, spineBytes(currentSpineIndex), nextBytes);
  if (pages > 0) {
    snprintf(text, sizeof(text), tr(STR_CHAPTER_END_PAGES), pages);
    line(y, text, EpdFontFamily::REGULAR);
    const int nextMinutes = reading_pace::minutesLeft(records.pace(), pages);
    if (nextMinutes > 0) {
      snprintf(text, sizeof(text), tr(STR_CHAPTER_END_PACE), minutesText(nextMinutes).c_str());
      line(y, text, EpdFontFamily::REGULAR);
    }
  }
}

void EpubReaderActivity::drawCompanion() const {
  // dip-q1f.5: the chapter map over the top, this chapter's highlights under
  // it, in the UI fonts, into panel A's framebuffer for copying across.
  constexpr int SIDE = 36;
  constexpr int MAX_HIGHLIGHTS = 6;
  const int width = renderer.getScreenWidth();
  const int height = renderer.getScreenHeight();
  const int textWidth = width - 2 * SIDE;
  int y = 48;
  renderer.drawText(UI_12_FONT_ID, SIDE, y, tr(STR_COMPANION_CHAPTERS), true, EpdFontFamily::BOLD);
  const int tocCount = epub->getTocItemsCount();
  const int current = epub->getTocIndexForSpineIndex(currentSpineIndex);
  if (current >= 0) {
    char position[32];
    snprintf(position, sizeof(position), tr(STR_COMPANION_CHAPTER_OF), current + 1, tocCount);
    const int w = renderer.getTextWidth(UI_10_FONT_ID, position);
    renderer.drawText(UI_10_FONT_ID, width - SIDE - w, y + 4, position);
  }
  y += 48;
  const int rowHeight = renderer.getLineHeight(UI_10_FONT_ID) + 6;
  const int mapBottom = height * 11 / 20;
  if (tocCount == 0) {
    // dip-q1f.5: a book with no contents list says so, not an empty map.
    for (const auto& line : renderer.wrappedText(UI_10_FONT_ID, tr(STR_COMPANION_NO_TOC), textWidth, 2)) {
      renderer.drawText(UI_10_FONT_ID, SIDE, y, line.c_str());
      y += rowHeight;
    }
  }
  const auto window = companion::tocWindow(current, tocCount, std::max(0, (mapBottom - y) / rowHeight));
  for (int i = window.first; i < window.first + window.count; ++i) {
    const auto entry = epub->getTocItem(i);
    const int indent = std::min(entry.level > 0 ? entry.level - 1 : 0, 3) * 14;
    const bool here = i == current;
    const auto style = here ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
    if (here) renderer.fillRect(SIDE - 16, y + 6, 6, rowHeight - 14, true);
    renderer.drawText(UI_10_FONT_ID, SIDE + indent, y,
                      renderer.truncatedText(UI_10_FONT_ID, entry.title.c_str(), textWidth - indent, style).c_str(),
                      true, style);
    y += rowHeight;
  }
  y = std::max(y, mapBottom) + 8;
  renderer.drawLine(SIDE, y, width - SIDE, y, true);
  y += 24;
  renderer.drawText(UI_12_FONT_ID, SIDE, y, tr(STR_COMPANION_HIGHLIGHTS), true, EpdFontFamily::BOLD);
  y += 48;
  const int lineHeight = renderer.getLineHeight(UI_10_FONT_ID);
  const int bottom = height - 40;
  // This chapter's highlights, newest first; a line says how many more.
  std::vector<companion::Made> made;
  for (size_t i = 0; i < CLIPPINGS.clippingCount(); ++i) {
    const Clipping* clipping = CLIPPINGS.clippingAt(i);
    if (clipping && clipping->spineIndex == currentSpineIndex) made.push_back({i, clipping->timestamp});
  }
  const auto order = companion::newestFirst(std::move(made));
  const int moreRoom = lineHeight + 6;  // kept for the 'and N more' line
  int shown = 0;
  for (const size_t i : order) {
    if (shown >= MAX_HIGHLIGHTS) break;
    const int room = (bottom - moreRoom - y) / lineHeight;
    if (room <= 0) break;
    char preview[clippingPreview::BUFFER_BYTES];  // the size the store asks for
    size_t length = 0;
    if (!CLIPPINGS.readClippingPreview(i, preview, sizeof(preview), length)) continue;
    const std::string text(preview, std::min(length, sizeof(preview) - 1));
    const auto lines = renderer.wrappedText(UI_10_FONT_ID, text.c_str(), textWidth - 14, std::min(3, room));
    if (lines.empty()) continue;
    renderer.fillRect(SIDE, y + 4, 3, static_cast<int>(lines.size()) * lineHeight - 8, true);
    for (const auto& line : lines) {
      renderer.drawText(UI_10_FONT_ID, SIDE + 14, y, line.c_str());
      y += lineHeight;
    }
    y += 14;
    ++shown;
  }
  const int more = static_cast<int>(order.size()) - shown;
  if (shown > 0 && more > 0) {
    char text[48];
    snprintf(text, sizeof(text), tr(STR_COMPANION_MORE), more);
    renderer.drawText(UI_10_FONT_ID, SIDE, y, text);
  }
  if (shown == 0) {
    for (const auto& line : renderer.wrappedText(UI_10_FONT_ID, tr(STR_COMPANION_NO_HIGHLIGHTS), textWidth, 2)) {
      renderer.drawText(UI_10_FONT_ID, SIDE, y, line.c_str());
      y += lineHeight;
    }
  }
}

bool EpubReaderActivity::spreadImagesInGrey() const {
  if (SETTINGS.imageRendering == CrossPointSettings::IMAGES_DISPLAY_BW) return false;
  const auto caps = renderer.grayscaleCapabilities(HalDisplay::GrayscaleMode::Overlay);
  return caps.stripUploads && caps.asyncBase;
}

void EpubReaderActivity::renderSpreadGrayscale(Page* const left, const uint8_t panels, const bool textAntiAliasing,
                                               const bool imagesInGrey, const int fontId, const int orientedMarginTop,
                                               const int orientedMarginLeft) {
  // `panels`: the ones startPanels() began; the others are left alone.
  const bool panelA = panels & dual_panel::PANEL_A;
  const bool panelB = panels & dual_panel::PANEL_B;
  // A panel whose page has no grey to show skips its grey waveform.
  const auto needsGrey = [&](const Page& page) { return textAntiAliasing || (imagesInGrey && page.hasImages()); };
  const int gh = renderer.getDisplayHeight();
  const int gwBytes = renderer.getDisplayWidthBytes();
  const size_t planeBytes = static_cast<size_t>(gwBytes) * gh;
  // Panel A's planes, and panel B's after them unless both greys run at once.
  auto lsb = makeUniqueNoThrow<uint8_t[]>(planeBytes);
  auto msb = lsb ? makeUniqueNoThrow<uint8_t[]>(planeBytes) : nullptr;
  if (!msb) {
    LOG_ERR("ERS", "OOM: spread grey planes (2 x %u bytes); B/W this spread", static_cast<unsigned>(planeBytes));
    if (panelA) renderer.cleanupGrayscaleWithFrameBuffer();
    if (panelB) dual_panel::finishPanelB();
    return;
  }
  std::unique_ptr<Page> right;
  if (panelB) {
    if (spreadPages.b >= 0) {
      right = spreadRightPage && spreadRightPageIndex == spreadPages.b ? std::move(spreadRightPage)
                                                                       : section->loadPage(spreadPages.b);
    }
    spreadRightPage.reset();
  }
  // Albert, 2026-11-28: a page already turned past shows without its grey,
  // so skimming does not wait for a waveform nobody reads. Both panels are
  // finished as with no grey to show.
  const auto finishWithoutGrey = [&] {
    if (panelA) renderer.cleanupGrayscaleWithFrameBuffer();
    if (panelB) dual_panel::finishPanelB();
    LOG_DBG("ERS", "Spread grey: skipped, a turn is waiting");
  };
  // The skip is marked before the queue is read, and the loop does the reverse:
  // a press cancelled meanwhile is either seen here or owes a redraw.
  spreadGreySkipped = true;
  if (turnQueuedInRender) {
    finishWithoutGrey();
    return;
  }
  spreadGreySkipped = false;
  const bool greyA = panelA && left && needsGrey(*left);
  const bool greyB = right && needsGrey(*right);
  // Both greys at once need panel B's planes drawn before panel A's grey starts,
  // into a pair of their own; without it the greys run in turn.
  std::unique_ptr<uint8_t[]> lsbB, msbB;
  if (greyA && greyB && dual_panel::greyOverlaps()) {
    lsbB = makeUniqueNoThrow<uint8_t[]>(planeBytes);
    msbB = lsbB ? makeUniqueNoThrow<uint8_t[]>(planeBytes) : nullptr;
    if (!msbB) {
      lsbB.reset();
      LOG_ERR("ERS", "OOM: panel B's grey planes (2 x %u bytes); greys in turn", static_cast<unsigned>(planeBytes));
    }
  }
  const bool overlap = msbB != nullptr;
  auto renderPlanes = [&](Page& page, uint8_t* const lsbBuf, uint8_t* const msbBuf) {
    for (const bool lsbPlane : {true, false}) {
      uint8_t* const buf = lsbPlane ? lsbBuf : msbBuf;
      renderer.setRenderMode(lsbPlane ? GfxRenderer::GRAYSCALE_LSB : GfxRenderer::GRAYSCALE_MSB);
      // dip-7cg.76.6: the whole plane in one pass. The buffer holds all of it,
      // so strips only walked the page once for each.
      renderer.beginStripTarget(buf, 0, gh);
      renderer.clearScreen(0x00);
      // Without text anti-aliasing only the images carry grey, as on a single page.
      if (textAntiAliasing) {
        page.render(renderer, fontId, orientedMarginLeft, orientedMarginTop);
      } else {
        page.renderImages(renderer, fontId, orientedMarginLeft, orientedMarginTop);
      }
      renderer.endStripTarget();
    }
    renderer.setRenderMode(GfxRenderer::BW);
  };
  // Panel B's page again, in its own glyph prewarm: panel A's has served.
  const auto renderRightPlanes = [&](uint8_t* const lsbBuf, uint8_t* const msbBuf) {
    auto scope = renderer.getFontCacheManager()->createPrewarmScope();
    right->render(renderer, fontId, orientedMarginLeft, orientedMarginTop);  // scan only: nothing is drawn
    scope.endScanAndPrewarm();
    renderPlanes(*right, lsbBuf, msbBuf);
  };

  // The planes while both B/W bases refresh.
  const auto t0 = millis();
  if (greyA) renderPlanes(*left, lsb.get(), msb.get());
  if (overlap) renderRightPlanes(lsbB.get(), msbB.get());
  spreadGreySkipped = true;  // before the read, as above
  if (turnQueuedInRender) {  // pressed while the planes were drawn: no grey has started
    finishWithoutGrey();
    return;
  }
  spreadGreySkipped = false;
  if (greyA) {
    renderer.waitRefreshComplete();
    renderer.writeGrayscalePlaneStrip(true, lsb.get(), 0, gh);
    renderer.writeGrayscalePlaneStrip(false, msb.get(), 0, gh);
    if (overlap) {
      renderer.displayGrayBufferAsync();
    } else {
      renderer.displayGrayBuffer();
    }
  }
  if (panelA && !overlap) renderer.cleanupGrayscaleWithFrameBuffer();
  auto tA = millis();
  if (!panelB) return;
  if (!greyB) {
    dual_panel::finishPanelB();
    return;
  }
  if (overlap) {
    dual_panel::startGrayPlanes(lsbB.get(), msbB.get());
    renderer.cleanupGrayscaleWithFrameBuffer();  // waits for panel A's grey, reseeds its baseline
    tA = millis();
    dual_panel::finishPanelB();
  } else {
    renderRightPlanes(lsb.get(), msb.get());
    dual_panel::showGrayPlanes(lsb.get(), msb.get());
  }
  // Each panel's time from the planes' start until its grey is shown and its baseline restored.
  LOG_DBG("ERS", "Spread grey: panel A %lums, panel B %lums (%s)", tA - t0, millis() - t0,
          overlap ? "at once" : "in turn");
}

// Under the render lock, for each page shown.
void EpubReaderActivity::noteShownForJumpBack(const int pageCount) {
  const auto spec = SETTINGS.readerRenderSpec(buildViewportWidth, buildViewportHeight);
  // Every field the section cache checks: the clipping signature leaves out the indent.
  const uint32_t layout = readerRenderSpecSignature(spec) * 31u + spec.paragraphIndentSpaces;
  jump_back::Position shown{currentSpineIndex, section->currentPage, pageCount, layout,
                            !section->isBuilding() && !section->isPartial()};
  // The page's text offset, set by this render for the page being read.
  if (pageCount > 0 && currentPageVisibleOffset) shown.textOffset = *currentPageVisibleOffset;
  // Only that page: a render that never showed it, or a jump in between,
  // must not pass a real jump off as the reader's own move.
  const bool ownMove = shown.spine == jumpBackRepositionedSpine &&
                       jump_back::isOwnMove(shown.page, jumpBackRepositionedPage,
                                            dual_panel::spreadActive(renderer) && !spreadOnePage());
  jumpBackRepositionedSpine = jumpBackRepositionedPage = -1;
  if (ownMove) {
    jumpBack.moved(shown);
  } else {
    jumpBack.shown(shown);
  }
}

bool EpubReaderActivity::onButtonChord(const ButtonChord chord) {
  // On the page only: menus, panels and the end-of-book screen keep their own keys.
  if (inputOverPage() || isAtEndOfBook() || !section) return false;
  pendingManualTurn = 0;  // a turn queued by the chord's first key
  turnQueuedInRender = false;
  queuedTurnsDropped();
  tripleClick.reset();  // dip-q1f.26: and the clicks its first key began
  turnUndo.disarm();
  {
    // dip-7cg.76.4: and the pages its press loaded. A render under way frees them as it ends.
    RenderLock lock(RenderLock::Mode::Try);
    if (lock.ownsLock()) turnPages.clear();
  }
  switch (chord) {
    case ButtonChord::MenuSelect:
      addBookmark();
      showBookmarkMessage = true;
      bookmarkMessageTime = millis();
      requestUpdate();
      return true;
    case ButtonChord::BothNext: {
      const bool succeeded = skipPages(1);
      notePageTurn(false, succeeded);
      requestUpdate();
      return true;
    }
    case ButtonChord::BothPrev: {
      {
        // The render task records the pages shown, under the render lock.
        RenderLock lock;
        if (!jumpBack.canGoBack()) return false;
        const auto to = jumpBack.back();
        LOG_DBG("ERS", "Back before the jump: spine %d, page %d", to.spine, to.page);
        // Back from a followed link: off the link stack too, so MENU then opens the menu.
        if (footnoteDepth > 0 && savedPositions[footnoteDepth - 1].spineIndex == to.spine &&
            savedPositions[footnoteDepth - 1].pageNumber == to.page) {
          footnoteDepth--;
        }
        records.restartPace(millis());
        clearDeferredReposition();
        currentSpineIndex = to.spine;
        nextPageNumber = to.page;
        // The same text in whatever layout is current, as a progress sync does.
        if (to.textOffset != UINT32_MAX) pendingOffsetJump = to.textOffset;
        section.reset();
      }
      requestUpdate();
      return true;
    }
  }
  return false;
}

void EpubReaderActivity::preparePressTurn() {
  // dip-7cg.76.4: the keys as they are in this frame, read before anything acts on them.
  using Button = MappedInputManager::Button;
  press_turn::Keys keys;
  for (const Button button :
       {Button::Back, Button::Confirm, Button::Left, Button::Right, Button::Up, Button::Down, Button::Power}) {
    keys.held += mappedInput.isPressed(button);
  }
  keys.turn = static_cast<int8_t>(ReaderUtils::heldPageTurn(mappedInput));
  keys.pressed = gpio.wasAnyPressed();  // the keys themselves: a remote's click has no press
  keys.heldMs = mappedInput.getHeldTime();
  // With Long-press Off the keys turn as they go down: nothing to start early.
  const bool allowed = SETTINGS.longPressButtonBehavior != CrossPointSettings::OFF && section && !inputOverPage() &&
                       !isAtEndOfBook() && pendingNotes.empty() && !loadFailurePopup.isActive();
  const auto step = pressTurn.update(keys, ReaderUtils::SKIP_HOLD_MS, allowed);
  if (step == press_turn::Step::None) return;
  // The render task reads these pages under the render lock. Busy, it is
  // drawing: the next frame tries again, and its end frees what it left.
  RenderLock lock(RenderLock::Mode::Try);
  if (!lock.ownsLock()) return;
  if (step == press_turn::Step::Drop) {
    turnPages.clear();
    return;
  }
  if (!section || section->currentPage < 0 || !renderer.hasFrameBuffer()) return;

  // The pages the turn's render would read, by the turn pageTurn() would take.
  auto layout = press_turn::Layout::Single;
  if (dual_panel::spreadActive(renderer)) {
    layout = panelBHeld()      ? press_turn::Layout::Companion
             : spreadOnePage() ? press_turn::Layout::Staggered
                               : press_turn::Layout::Spread;
  }
  const auto wanted =
      press_turn::pagesAfterTurn(pressTurn.forward(), static_cast<uint16_t>(section->currentPage), section->pageCount,
                                 section->isBuilding() || section->isPartial(), layout);
  turnPages.keepOnly(sectionSerial, wanted);
  bool missing = false;
  for (int i = 0; i < wanted.count; ++i) missing = missing || !turnPages.has(sectionSerial, wanted.index[i]);
  // The idle prewarm's limits: the render would allocate these same pages.
  if (!missing || ESP.getFreeHeap() <= RENDER_MIN_FREE_HEAP ||
      ESP.getMaxAllocHeap() <= BACKGROUND_BUILD_MIN_MAX_ALLOC) {
    return;
  }

  const auto t0 = millis();
  auto* fcm = renderer.getFontCacheManager();
  // One scope scans every page loaded, so a single prewarm loads their glyphs.
  std::optional<FontCacheManager::PrewarmScope> scope;
  int loaded = 0;
  for (int i = 0; i < wanted.count; ++i) {
    const int index = wanted.index[i];
    if (turnPages.has(sectionSerial, index)) continue;
    auto page = section->loadPage(index);
    if (page && fcm) {
      if (!scope) scope.emplace(*fcm);
      page->render(renderer, SETTINGS.getReaderFontId(), 0, 0);  // scan only: nothing is drawn
    }
    loaded += page != nullptr;
    turnPages.put(sectionSerial, index, std::move(page));
  }
  if (scope) scope->endScanAndPrewarm();
  LOG_DBG("ERS", "Press turn: %d page(s) from %d ready in %lums", loaded, wanted.index[0], millis() - t0);
}

std::unique_ptr<Page> EpubReaderActivity::takeTurnPage(const int page) {
  auto taken = turnPages.take(sectionSerial, page);
  if (taken) ++turnPagesTaken;
  return taken;
}

bool EpubReaderActivity::contactSheetClick() {
  // dip-q1f.26: the page keys of both halves, as detectPageTurn() reads them.
  using Button = MappedInputManager::Button;
  const auto front = ReaderUtils::getFrontPageTurnButtons(mappedInput);
  const bool next = mappedInput.wasPressed(Button::PageForward) || mappedInput.wasPressed(front.next);
  const bool prev = mappedInput.wasPressed(Button::PageBack) || mappedInput.wasPressed(front.previous);
  triple_click::Frame frame;
  frame.press = static_cast<int8_t>(next == prev ? 0 : (next ? 1 : -1));
  for (const Button button :
       {Button::Back, Button::Confirm, Button::Left, Button::Right, Button::Up, Button::Down, Button::Power}) {
    frame.held += mappedInput.isPressed(button);
  }
  frame.otherKey = (next && prev) || mappedInput.wasPressed(Button::Back) || mappedInput.wasPressed(Button::Confirm) ||
                   mappedInput.wasPressed(Button::Power);
  frame.remote = mappedInput.hasRemoteClick();
  // Portrait spreads only, either way up, with the page shown and nothing over it.
  const bool allowed = epub && buildViewportWidth > 0 && dual_panel::spreadActive(renderer) &&
                       spread::isPortrait(dual_panel::orientationOf(renderer)) && !inputOverPage() &&
                       !isAtEndOfBook() && pendingNotes.empty();
  const auto step = tripleClick.update(frame, millis(), allowed, section && pendingManualTurn == 0);
  if (step == triple_click::Step::First) turnUndo.arm();
  if (step != triple_click::Step::Open) {
    if (!tripleClick.active()) turnUndo.disarm();
    return false;
  }
  openContactSheet();
  turnUndo.disarm();
  return true;
}

void EpubReaderActivity::keepTurnUndo() {
  // dip-q1f.26: what this turn and the clicks' next will change. The caller
  // (pageTurnLocked) holds the render lock: each page's render writes the
  // jump-back, progress and session state, and a staggered render moves
  // section->currentPage while it draws.
  if (!turnUndo.wantsCopy() || !section) return;
  TurnUndo& u = turnUndo.keep();
  u.spine = currentSpineIndex;
  u.page = section->currentPage;
  u.pageCount = section->pageCount;
  u.estimatedPages = section->estimatedTotalPages();
  u.textOffset = currentPageVisibleOffset;
  u.lastSavedSpine = lastSavedSpineIndex;
  u.lastSavedPage = lastSavedPage;
  u.lastSavedPageCount = lastSavedPageCount;
  u.jumpBack = jumpBack;
  u.records = records.snapshot();
  u.chapterTime = chapterTime;
  u.session = readerSession;
}

void EpubReaderActivity::openContactSheet() {
  // dip-q1f.26: the clicks' turns undone, the section released as for the
  // chapter list, and the sheet opened on the page the clicks started from.
  ContactSheetActivity::Opening opening;
  {
    // A turn's render under way finishes first; no other starts until this is done.
    RenderLock lock;
    clearQueuedTurns();  // a turn the clicks queued
    pendingManualTurnTouch = false;
    turnPages.clear();
    spreadTurnPending = false;
    const int sectionSpine = currentSpineIndex;
    std::optional<uint32_t> startOffset;
    int startPageCount = 0;
    if (turnUndo.hasCopy()) {
      const TurnUndo& u = turnUndo.copy();
      jumpBack = u.jumpBack;
      jumpBackRepositionedSpine = jumpBackRepositionedPage = -1;
      records.restore(u.records);
      chapterTime = u.chapterTime;
      readerSession = u.session;
      // The turns' renders saved their pages: the start page goes back on the card.
      if (lastSavedSpineIndex != u.lastSavedSpine || lastSavedPage != u.lastSavedPage ||
          lastSavedPageCount != u.lastSavedPageCount) {
        if (EpubReaderUtils::saveProgress(*epub, u.spine, u.page, u.estimatedPages, u.textOffset)) {
          lastSavedSpineIndex = u.spine;
          lastSavedPage = u.page;
          lastSavedPageCount = u.estimatedPages;
        } else {
          LOG_ERR("ERS", "Contact sheet: progress not put back to spine %d page %d", u.spine, u.page);
        }
      }
      opening.spine = u.spine;
      opening.page = u.page;
      startOffset = u.textOffset;
      startPageCount = u.pageCount;
    } else if (section) {
      // No turn has run yet (both still queued): nothing to undo.
      opening.spine = currentSpineIndex;
      opening.page = section->currentPage;
      startOffset = currentPageVisibleOffset;
      startPageCount = section->pageCount;
    } else {
      LOG_ERR("ERS", "Contact sheet: no page to open on");
      return;
    }
    int top, right, bottom, left;
    renderer.getOrientedViewableTRBL(&top, &right, &bottom, &left);
    opening.marginTop = textTop(top);
    opening.marginLeft = left + SETTINGS.screenMargin;
    opening.viewportWidth = buildViewportWidth;
    opening.viewportHeight = buildViewportHeight;
    // The reader comes back to the start page, as from the chapter list.
    if (section && sectionSpine == opening.spine) {
      section->currentPage = opening.page;
      rememberCurrentContentOffset();
    } else {
      lastLineReleased.reset();
      cachedVisibleTextOffset = startOffset;
    }
    cachedSpineIndex = opening.spine;
    cachedChapterTotalPageCount = startPageCount;
    currentSpineIndex = opening.spine;
    nextPageNumber = opening.page;
    pendingPageJump.reset();
    discardOverlayPage();
    section.reset();
  }
  auto sheet = makeUniqueNoThrow<ContactSheetActivity>(renderer, mappedInput, epub, opening);
  if (!sheet) {
    LOG_ERR("ERS", "OOM: ContactSheetActivity");
    requestUpdate();
    return;
  }
  LOG_DBG("ERS", "Contact sheet from spine %d, page %d", opening.spine, opening.page);
  startActivityForResult(std::move(sheet), [this](const ActivityResult& result) {
    records.restartPace(millis());  // time on the sheet is not reading
    if (!result.isCancelled) {
      if (const auto* to = std::get_if<ProgressChangeResult>(&result.data)) {
        // A jump: jump-back returns to where the clicks started.
        RenderLock lock;
        clearDeferredReposition();
        currentSpineIndex = to->spineIndex;
        nextPageNumber = to->page;
        pendingPageJump = static_cast<uint16_t>(std::max(0, to->page));
        section.reset();
      }
    }
    requestUpdate();
  });
}

bool EpubReaderActivity::spreadPageTurn(const bool isForwardTurn) {
  // Spreads (FW-02): turn by two within the chapter, or by one when the panels
  // turn one at a time (dip-q1f.1). Leaving it, the single-page branches below
  // do the chapter change from its edge page.
  keepTurnUndo();  // dip-q1f.26
  if (dual_panel::spreadActive(renderer)) {
    const bool staggered = spreadOnePage();
    const uint16_t page = static_cast<uint16_t>(std::max(0, section->currentPage));
    const uint16_t left = spread::leftPageOf(page);
    if (isForwardTurn ? spread::forwardStaysInSection(page, section->pageCount,
                                                      section->isBuilding() || section->isPartial(), staggered)
                      : spread::backwardStaysInSection(page, staggered)) {
      if (staggered) {
        section->currentPage = isForwardTurn ? page + 1 : page - 1;
      } else {
        section->currentPage = isForwardTurn ? left + 2 : left - 2;
      }
      // dip-q1f.10: a forward turn read one page (staggered) or the spread's
      // two; anything else restarts the timing. Auto turns keep their own rate.
      const reader_records::Settings kept = recordSettings();
      if (isForwardTurn && !automaticPageTurnActive && reader_records::feedsTurns(kept)) {
        const uint32_t pages = staggered ? 1 : 2;
        const uint32_t readMs = records.turned(kept, millis(), pages);
        chapterTime.add(contentsChapterKey(), readMs);  // dip-q1f.22
      } else {
        records.restartPace(millis());
      }
      spreadTurnPending = true;
      lastPageTurnTime = millis();
      return true;
    }
    section->currentPage = isForwardTurn ? section->pageCount - 1 : 0;
    records.restartPace(millis());  // leaving the chapter
  }
  return false;
}

// A spread draws two pages from one font cache; a single page needs half the
// capacity. Set at the book's open too, so its first layout already has it.
void EpubReaderActivity::applyFontBudget() {
#if CROSSPOINT_VECTOR_FONTS
  bookFontSystem.setCapacity(
      book_font_budget::capacity(BookFontSystem::MAX_LOADED, dual_panel::spreadActive(renderer)));
#endif
}

// Before panel A renders: settles the spread's pages, builds as far as the
// other panel needs, and draws panel B's page.
void EpubReaderActivity::prepareSpread(const ReaderRenderSpec& renderSpec, const int orientedMarginTop,
                                       const int orientedMarginLeft) {
  turnPagesTaken = 0;
  spreadReadingPage = -1;
  spreadGreySkipped = false;
  if (spreadRedrawOwed.exchange(false)) spreadShown.valid = false;  // both panels, with their grey
  spreadRenderIsTurn = spreadTurnPending;
  spreadTurnPending = false;
  // dip-q1f.30: the word goes once the reading position moves from where it
  // was drawn (a turn was counted as panel B held, one page, so none is
  // skipped), or with no portrait spread for it. Other renders keep it.
  const bool moved = wakeWordAt.valid() && section->currentPage >= 0 &&
                     !(wakeWordAt == gloss::PageKey{sectionSerial, currentSpineIndex, section->currentPage});
  if (wakeWordHeld && (moved || !wakeWordActive() || !dual_panel::spreadActive(renderer))) wakeWordHeld = false;
  if (!wakeWordHeld) wakeWord.reset();  // also when the loop gave panel B to another
  applyFontBudget();
  if (dual_panel::spreadActive(renderer) && section->currentPage >= 0) {
    const bool staggered = spreadOnePage();
    // A resume, reposition or font change can land on a right-hand page.
    if (!staggered) section->currentPage = spread::leftPageOf(static_cast<uint16_t>(section->currentPage));
    auto page = static_cast<uint16_t>(section->currentPage);
    // The other panel's page counts as reached: past a suspended build's partial
    // cache, resume the build as the single-page path above does for panel A's.
    if (section->isPartial() && !section->isBuilding() &&
        static_cast<int>(section->pageCount) <= spread::buildTarget(page, staggered) && makeRoomForChapterBuild() &&
        !section->startBuild(renderSpec)) {
      LOG_ERR("ERS", "Spread: could not resume the build for the other panel");
    }
    while (section->isBuilding() && !section->isBuildComplete() &&
           static_cast<int>(section->pageCount) <= spread::buildTarget(page, staggered)) {
      if (!section->buildSomeMore(BUILD_PAGES_PER_CHUNK)) break;  // the other panel keeps or blanks
    }
    // dip-q1f.24: a page asked to be pinned is drawn now its spread is laid out;
    // reading goes on from where the pin leaves it.
    if (pinRequest != page_pin::Pick::None && pagePinned()) {
      takePinnedPage(orientedMarginLeft);
      page = static_cast<uint16_t>(section->currentPage);
    }
    spreadPages = wakeWordActive()    ? spread::Shown{page, spread::WORD}
                  : companionActive() ? spread::Shown{page, spread::COMPANION}
                  : pagePinned()      ? spread::Shown{page, spread::PINNED}
                  : glossActive()     ? spread::Shown{page, spread::GLOSS}
                                      : spread::shownPages(page, section->pageCount, staggered);
    // dip-2hi.9: panel B first in reading order takes the first page.
    if (!panelBHeld() && dual_panel::spreadMirrored(renderer)) spreadPages = spread::mirror(spreadPages);
    // dip-q1f.10: the pages from the reading position to the chapter's end.
    spreadTimeLeft.clear();
    if (SETTINGS.statusBarTimeLeft) {
      const int minutes =
          reading_pace::minutesLeft(records.pace(), reading_pace::pagesLeft(section->estimatedTotalPages(), page));
      if (minutes >= 0) {
        char text[24];
        if (minutes >= 60) {
          snprintf(text, sizeof(text), tr(STR_TIME_LEFT_HOURS), minutes / 60, minutes % 60);
        } else {
          snprintf(text, sizeof(text), tr(STR_TIME_LEFT_MINUTES), std::max(1, minutes));
        }
        spreadTimeLeft = text;
      }
    }
    renderSpreadRightPage(orientedMarginTop, orientedMarginLeft);
    // Panel A's page goes through the single-page path below. Staggered or
    // mirrored, that can be another page than the reading position, which
    // comes back before the progress save. A mirrored spread with no page
    // for panel A keeps the reading position; renderSpreadPanelAWithoutPage()
    // draws panel A instead.
    if (spreadPages.a != page && spreadPages.a != spread::NONE) {
      spreadReadingPage = page;
      section->currentPage = spreadPages.a;
    }
  } else if (!dual_panel::spreadActive(renderer)) {
    // dip-2hi.9: no spreads in this orientation; panel B shows the book.
    const int tocIndex = epub->getTocIndexForSpineIndex(currentSpineIndex);
    dual_panel::showBookCard(renderer.getOrientation(), epub->getThumbBmpPath(), epub->getTitle(), epub->getAuthor(),
                             tocIndex >= 0 ? epub->getTocItem(tocIndex).title : std::string());
  }
}

#endif  // FREEINK_DEVICE_DYADINK
