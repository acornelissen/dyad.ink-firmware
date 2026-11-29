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
#include <HalMemory.h>
#include <Logging.h>

#include <cstring>
#include <string>
#include <vector>

#include "MappedInputManager.h"
#include "activities/RenderLock.h"
#include "dyadink/Breadcrumbs.h"
#include "dyadink/ComicSpread.h"
#include "dyadink/DualPanel.h"
#include "dyadink/Loupe.h"
#include "dyadink/LoupeView.h"
#include "dyadink/ReaderMenuGroups.h"
#include "dyadink/SpreadStatusBar.h"
#include "dyadink/XtcReaderMenuActivity.h"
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

// dip-q1f.27: the reader menu and the loupe.

bool XtcReaderActivity::handleDyadinkInput() {
  if (loupeOn) return handleLoupeInput();
  // Spec 6.3: a MENU press opens the reader menu, as in an EPUB; held, MENU
  // still goes back as upstream. Without spreads there is no loupe, and MENU
  // stays upstream's.
  if (dual_panel::spreadActive(renderer) && !isAtEndOfBook() &&
      mappedInput.wasReleased(MappedInputManager::Button::Back) &&
      mappedInput.getHeldTime() < ReaderUtils::GO_BACK_OR_HOME_MS) {
    openReaderMenu();
    return true;
  }
  return false;
}

void XtcReaderActivity::openReaderMenu() {
  const bool chapters = xtc->hasChapters() && !xtc->getChapters().empty();
  // The EPUB menu's groups and headings (dip-0mv); the chapter row only with chapters.
  using Menu = XtcReaderMenuActivity;
  std::vector<Menu::MenuItem> rows;
  rows.reserve(3);
  rows.push_back({Menu::MenuAction::LOUPE, StrId::STR_LOUPE});
  if (chapters) rows.push_back({Menu::MenuAction::SELECT_CHAPTER, StrId::STR_SELECT_CHAPTER});
  rows.push_back({Menu::MenuAction::GO_HOME, StrId::STR_GO_HOME_BUTTON});
  reader_menu_groups::arrange(rows);
  int opensOn = 0;  // on the loupe: a stray SELECT should not leave the book
  for (size_t i = 0; i < rows.size(); ++i) {
    if (rows[i].action == Menu::MenuAction::LOUPE) opensOn = static_cast<int>(i);
  }
  {
    RenderLock lock(*this);
    breadcrumbs::noteTitle(xtc->getTitle().c_str());  // the menu's breadcrumb
    // FW-03: the book on panel B while the menu is on panel A.
    const uint32_t pages = xtc->getPageCount();
    const uint32_t page = pages > 0 && currentPage >= pages ? pages - 1 : currentPage;
    dual_panel::showReadingContext(xtc->getTitle(), xtc->getAuthor(), chapterOf(page),
                                   pages > 0 ? xtc->calculateProgress(page) : -1);
  }
  startActivityForResult(std::make_unique<Menu>(renderer, mappedInput, std::move(rows), opensOn),
                         [this](const ActivityResult& result) {
                           if (result.isCancelled) return;
                           switch (static_cast<Menu::MenuAction>(std::get<MenuResult>(result.data).action)) {
                             case Menu::MenuAction::LOUPE:
                               enterLoupe();
                               break;
                             case Menu::MenuAction::SELECT_CHAPTER:
                               openChapterSelection();
                               break;
                             default:
                               onGoHome();
                               break;
                           }
                         });
}

void XtcReaderActivity::enterLoupe() {
  {
    RenderLock lock(*this);
    const uint32_t count = xtc->getPageCount();
    if (count == 0 || currentPage >= count) return;
    // From the spread's first page in reading order.
    loupeOn = true;
    loupeSpot = loupe::Spot{comic_spread::startOf(currentPage), 0};
    loupeCount = 0;
    currentPage = loupeSpot.page;
  }
  requestUpdate();
}

void XtcReaderActivity::leaveLoupe() {
  {
    RenderLock lock(*this);
    loupeOn = false;
    loupeCount = 0;
    currentPage = loupeSpot.page;  // the spread that holds it
    pagesUntilFullRefresh = 1;     // a clean refresh: the spread replaces both panels
  }
  requestUpdate();
}

bool XtcReaderActivity::handleLoupeInput() {
  using Button = MappedInputManager::Button;
  // SELECT or MENU: back to the spread. Everything else stays in the loupe.
  if (mappedInput.wasReleased(Button::Confirm) || mappedInput.wasReleased(Button::Back)) {
    leaveLoupe();
    return true;
  }
  // R-NEXT and R-PREV step through the regions; L-NEXT and L-PREV turn pages.
  const auto front = ReaderUtils::getFrontPageTurnButtons(mappedInput);
  const bool regionNext = mappedInput.wasPressed(front.next);
  const bool regionPrev = mappedInput.wasPressed(front.previous);
  const bool pageNext = mappedInput.wasPressed(Button::PageForward);
  const bool pagePrev = mappedInput.wasPressed(Button::PageBack);
  if (!regionNext && !regionPrev && !pageNext && !pagePrev) return true;
  {
    RenderLock lock(*this);
    if (loupeCount == 0) return true;  // this page's regions are not drawn yet
    const uint32_t pages = xtc->getPageCount();
    const loupe::Spot to = regionNext   ? loupe::next(loupeSpot, loupeCount, pages)
                           : regionPrev ? loupe::prev(loupeSpot, loupeCount)
                           : pageNext   ? loupe::nextPage(loupeSpot, pages)
                                        : loupe::prevPage(loupeSpot);
    if (to == loupeSpot) return true;
    if (to.page != loupeSpot.page) loupeCount = 0;
    loupeSpot = to;
    currentPage = to.page;
  }
  requestUpdate();
  return true;
}

bool XtcReaderActivity::loadLoupePage(const uint32_t page) {
  const uint16_t pageWidth = xtc->getPageWidth();
  const uint16_t pageHeight = xtc->getPageHeight();
  const uint8_t bitDepth = xtc->getBitDepth();
  const size_t colBytes = (pageHeight + 7) / 8;
  const size_t rowBytes = (pageWidth + 7) / 8;
  const size_t planeSize = static_cast<size_t>(pageWidth) * colBytes;
  const size_t size = bitDepth == 2 ? planeSize * 2 : rowBytes * pageHeight;
  // In PSRAM, freed once the page is grey.
  auto buffer = HalMemory::allocatePsram(size);
  if (!buffer || xtc->loadPage(page, buffer.get(), size) == 0) {
    LOG_ERR("XTR", "Loupe: page %lu did not load", static_cast<unsigned long>(page) + 1);
    return false;
  }
  const uint8_t* const data = buffer.get();
  uint8_t* const out = loupeView->source();
  if (bitDepth == 2) {
    // XTH, as renderPage() reads it: columns right to left, two planes;
    // 0 white, 1 dark grey, 2 light grey, 3 black.
    static constexpr uint8_t GREY[4] = {255, 85, 170, 0};
    for (uint16_t x = 0; x < pageWidth; x++) {
      const size_t column = static_cast<size_t>(pageWidth - 1 - x) * colBytes;
      for (uint16_t y = 0; y < pageHeight; y++) {
        const size_t byte = column + y / 8;
        const int bit = 7 - (y % 8);
        const uint8_t value =
            static_cast<uint8_t>((((data[byte] >> bit) & 1) << 1) | ((data[planeSize + byte] >> bit) & 1));
        out[static_cast<size_t>(y) * pageWidth + x] = GREY[value];
      }
    }
  } else {
    // XTG: rows, a set bit white.
    for (uint16_t y = 0; y < pageHeight; y++) {
      for (uint16_t x = 0; x < pageWidth; x++) {
        const bool white = (data[y * rowBytes + x / 8] >> (7 - x % 8)) & 1;
        out[static_cast<size_t>(y) * pageWidth + x] = white ? 255 : 0;
      }
    }
  }
  return true;
}

bool XtcReaderActivity::renderLoupe() {
  // Under the render lock: loupeSpot and loupeCount are this task's to write here.
  const uint32_t pages = xtc->getPageCount();
  const loupe::Spot spot = loupeSpot;
  const auto fail = [this] {
    loupeOn = false;
    loupeCount = 0;
    loupeView.reset();
    return false;
  };
  if (!dual_panel::spreadActive(renderer) || spot.page >= pages) return fail();
  if (!loupeView) {
    loupeView = makeUniqueNoThrow<loupe_view::View>();
    if (!loupeView || !loupeView->reserve(renderer, xtc->getPageWidth(), xtc->getPageHeight())) return fail();
  }
  loupe_view::View& view = *loupeView;
  const bool newPage = view.page() != spot.page;
  if (newPage) {
    if (!loadLoupePage(spot.page)) return fail();
    view.setPage(spot.page, SETTINGS.comicPageOrder == CrossPointSettings::COMIC_PAGES_RIGHT_TO_LEFT);
  }
  const int count = view.regions().count;
  const int index = loupe::resolve(spot.region, count);
  loupeSpot.region = index;
  loupeCount = count;

  const bool cleanup = pagesUntilFullRefresh <= 1;
  pagesUntilFullRefresh = cleanup ? SETTINGS.getRefreshFrequency() : pagesUntilFullRefresh - 1;
  view.show(renderer, index, newPage, cleanup ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH);
  LOG_DBG("XTR", "Loupe: page %lu, region %d of %d", static_cast<unsigned long>(spot.page) + 1, index + 1, count);
  markPageRendered();
  return true;
}

#endif  // FREEINK_DEVICE_DYADINK
