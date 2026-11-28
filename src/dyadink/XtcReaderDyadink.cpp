// dip-2hi.7: XtcReaderActivity's dyad.ink-only members (comic spreads and their status bar), kept out of upstream's
// file.
#include <BoardConfig.h>

#if FREEINK_DEVICE_DYADINK

#include <FsHelpers.h>
#include <GfxRenderer.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Memory.h>
#include <SafeWrite.h>

#include <algorithm>

#include "CrossPointSettings.h"
#include "activities/reader/ProgressFile.h"
#include "activities/reader/ReaderActivity.h"
#include "activities/reader/ReaderUtils.h"
#include "activities/reader/XtcReaderActivity.h"
#include "activities/reader/XtcReaderChapterSelectionActivity.h"
#include "components/UITheme.h"
#include "fontIds.h"

#if FREEINK_DEVICE_DYADINK
#include <Logging.h>

#include <cstring>

#include "dyadink/ComicSpread.h"
#include "dyadink/DualPanel.h"
#include "dyadink/SpreadStatusBar.h"
#endif

std::string XtcReaderActivity::chapterOf(const uint32_t page) const {
  if (!xtc->hasChapters()) return std::string();
  const auto& chapters = xtc->getChapters();
  const auto it = std::find_if(chapters.begin(), chapters.end(), [page](const xtc::ChapterInfo& chapter) {
    return page >= chapter.startPage && page <= chapter.endPage;
  });
  if (it == chapters.end()) return std::string();
  return it->name.empty() ? std::string(tr(STR_UNNAMED)) : it->name;
}

void XtcReaderActivity::showBookCard(const uint32_t page) const {
  dual_panel::showBookCard(renderer.getOrientation(), xtc->getThumbBmpPath(), xtc->getTitle(), xtc->getAuthor(),
                           chapterOf(page));
}

void XtcReaderActivity::renderSpreadStatusBar(GfxRenderer& renderer, const uint32_t page, const bool panelB,
                                              const uint32_t spreadEnd) const {
  const auto sb = SETTINGS.statusBarSpec();
  // A bar at the top keeps each panel's own, as before.
  if (sb.xtcMode == CrossPointSettings::XTC_STATUS_BAR_MODE::XTC_STATUS_BAR_TOP) {
    renderStatusBarOverlay(renderer, StatusBarOverlayPosition::Top, page);
    return;
  }
  if (sb.xtcMode != CrossPointSettings::XTC_STATUS_BAR_MODE::XTC_STATUS_BAR_BOTTOM ||
      UITheme::getInstance().getStatusBarHeight() <= 0) {
    return;
  }
  clearStatusBarArea(renderer, StatusBarOverlayPosition::Bottom);
  const int pageCount = static_cast<int>(xtc->getPageCount());
  const auto info = getStatusBarInfo(page);
  // The left (or top) page carries the title, the right the chapter.
  // dip-2hi.9: mirrored, panel B's page is the left one.
  const bool rightPage = panelB != dual_panel::spreadMirrored(renderer);
  std::string head;
  if (sb.showsTitle()) head = rightPage ? chapterOf(page) : xtc->getTitle();
  const int bookPercent = pageCount > 0 ? static_cast<int>((page + 1) * 100 / pageCount) : 0;
  const int barPercent =
      pageCount > 0 ? static_cast<int>(std::min<uint32_t>(spreadEnd, pageCount) * 100 / pageCount) : 0;
  spread_status::draw(renderer, {rightPage ? spread_status::Side::Right : spread_status::Side::Left, info.currentPage,
                                 info.pageCount, false, bookPercent, barPercent, std::move(head), 0, false,
                                 std::string(), !spread::isPortrait(dual_panel::orientationOf(renderer))});
}

void XtcReaderActivity::renderSpread(const uint32_t readingPage) {
  // dip-q1f.7: two pages across the panels, paired as a printed book. Panel
  // B's page is drawn first with this renderer and copied across, then panel
  // A's; both refresh together. 2-bit pages keep their greys on both panels.
  // `readingPage` is the position renderBook() read; the render never writes it.
  const uint32_t count = xtc->getPageCount();
  const uint32_t start = comic_spread::startOf(readingPage);
  const bool rightToLeft = SETTINGS.comicPageOrder == CrossPointSettings::COMIC_PAGES_RIGHT_TO_LEFT;
  // dip-2hi.9: mirrored, the panels swap sides, as right to left swaps pages.
  const auto shown = comic_spread::panels(start, count, rightToLeft != dual_panel::spreadMirrored(renderer));
  // The bar runs to the spread's last page, so its halves meet at the hinge.
  const uint32_t spreadEnd = static_cast<uint32_t>(std::max(shown.a, shown.b) + 1);

  const uint16_t pageWidth = xtc->getPageWidth();
  const uint16_t pageHeight = xtc->getPageHeight();
  const uint8_t bitDepth = xtc->getBitDepth();
  const size_t pageBufferSize = bitDepth == 2
                                    ? static_cast<size_t>(pageWidth) * ((static_cast<size_t>(pageHeight) + 7) / 8) * 2
                                    : static_cast<size_t>((pageWidth + 7) / 8) * pageHeight;
  auto pageBuffer = makeUniqueNoThrow<uint8_t[]>(pageBufferSize);
  const size_t frameBytes = renderer.getBufferSize();
  const auto caps = renderer.grayscaleCapabilities(HalDisplay::GrayscaleMode::Overlay);
  const bool grey = bitDepth == 2 && caps.stripUploads && caps.asyncBase;
  // Grey planes, panel A's then panel B's: LSB, MSB.
  std::unique_ptr<uint8_t[]> planes[4];
  bool planesReady = grey;
  for (auto& plane : planes) {
    if (!planesReady) break;
    plane = makeUniqueNoThrow<uint8_t[]>(frameBytes);
    planesReady = plane != nullptr;
  }
  if (!pageBuffer) {
    LOG_ERR("XTR", "Spread: out of memory for a page buffer (%u bytes)", static_cast<unsigned>(pageBufferSize));
    renderer.clearScreen();
    renderer.drawCenteredText(UI_12_FONT_ID, 300, tr(STR_MEMORY_ERROR), true, EpdFontFamily::BOLD);
    dual_panel::copyFromPanelA();
    dual_panel::displayBoth(HalDisplay::HALF_REFRESH);
    return;
  }
  if (grey && !planesReady) LOG_ERR("XTR", "Spread: out of memory for grey planes; black and white this spread");

  const size_t colBytes = (pageHeight + 7) / 8;
  const size_t planeSize = static_cast<size_t>(pageWidth) * colBytes;
  const size_t rowBytes = (pageWidth + 7) / 8;
  // The 2-bit layout matches renderPage(): columns right to left, two planes.
  const auto pixel = [&](const uint16_t x, const uint16_t y) -> uint8_t {
    if (bitDepth == 2) {
      const size_t byteOffset = (pageWidth - 1 - x) * colBytes + y / 8;
      const size_t bit = 7 - (y % 8);
      return static_cast<uint8_t>((((pageBuffer[byteOffset] >> bit) & 1) << 1) |
                                  ((pageBuffer[planeSize + byteOffset] >> bit) & 1));
    }
    const bool black = !((pageBuffer[y * rowBytes + x / 8] >> (7 - x % 8)) & 1);
    return black ? 3 : 0;
  };
  // A plane, or the B/W base (black for any grey), into the framebuffer.
  const auto draw = [&](const uint8_t lowest, const uint8_t highest, const bool base) {
    renderer.clearScreen(base ? 0xFF : 0x00);
    for (uint16_t y = 0; y < pageHeight; y++) {
      for (uint16_t x = 0; x < pageWidth; x++) {
        const uint8_t value = pixel(x, y);
        if (value >= lowest && value <= highest) renderer.drawPixel(x, y, base);
      }
    }
  };
  // Draws one panel's page: its grey planes into planes[first..first+1] when
  // they are kept, then its B/W base left in the framebuffer, with the status
  // bar for 1-bit pages as on one panel. A blank panel for NONE or a failed load.
  // Returns whether the panel shows a page.
  const auto drawPanel = [&](const int page, const int firstPlane) {
    if (page == comic_spread::NONE || xtc->loadPage(page, pageBuffer.get(), pageBufferSize) == 0) {
      if (page != comic_spread::NONE) LOG_ERR("XTR", "Spread: failed to load page %d", page);
      renderer.clearScreen();
      return false;
    }
    if (planesReady) {
      draw(1, 1, false);
      memcpy(planes[firstPlane].get(), renderer.getFrameBuffer(), frameBytes);
      draw(1, 2, false);
      memcpy(planes[firstPlane + 1].get(), renderer.getFrameBuffer(), frameBytes);
    }
    draw(1, 3, true);
    if (bitDepth != 2) renderSpreadStatusBar(renderer, static_cast<uint32_t>(page), firstPlane == 2, spreadEnd);
    return true;
  };

  const bool pageOnB = drawPanel(shown.b, 2);
  dual_panel::copyFromPanelA();
  const bool pageOnA = drawPanel(shown.a, 0);

  const bool cleanup = pagesUntilFullRefresh <= 1;
  pagesUntilFullRefresh = cleanup ? SETTINGS.getRefreshFrequency() : pagesUntilFullRefresh - 1;
  const auto mode = cleanup ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH;
  if (!planesReady) {
    dual_panel::displayBoth(mode);
  } else {
    // Both B/W bases refresh together, then each panel's grey pass: both at
    // once where the panels can, else panel A's and then panel B's. A blank
    // panel has no grey to show and skips its pass.
    const int rows = renderer.getDisplayHeight();
    const bool overlap = pageOnA && pageOnB && dual_panel::greyOverlaps();
    dual_panel::startBoth(mode);
    if (pageOnA) {
      renderer.waitRefreshComplete();
      renderer.writeGrayscalePlaneStrip(true, planes[0].get(), 0, rows);
      renderer.writeGrayscalePlaneStrip(false, planes[1].get(), 0, rows);
      if (overlap) {
        renderer.displayGrayBufferAsync();
      } else {
        renderer.displayGrayBuffer();
      }
    }
    if (overlap) {
      dual_panel::startGrayPlanes(planes[2].get(), planes[3].get());
      renderer.cleanupGrayscaleWithFrameBuffer();  // waits for panel A's grey, reseeds its baseline
      dual_panel::finishPanelB();
    } else {
      renderer.cleanupGrayscaleWithFrameBuffer();
      if (pageOnB) {
        dual_panel::showGrayPlanes(planes[2].get(), planes[3].get());
      } else {
        dual_panel::finishPanelB();
      }
    }
  }
  LOG_DBG("XTR", "Rendered spread from page %lu (%u-bit)", static_cast<unsigned long>(start) + 1, bitDepth);
  markPageRendered();
}

#endif  // FREEINK_DEVICE_DYADINK
