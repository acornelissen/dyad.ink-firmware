#include "CoverInfo.h"

#if FREEINK_DEVICE_DIPTYNCH

#include <GfxRenderer.h>
#include <HalStorage.h>
#include <Logging.h>

#include <algorithm>
#include <memory>
#include <new>

#include "CoverPage.h"
#include "CrossPointState.h"
#include "RecentBooksStore.h"
#include "activities/RenderLock.h"
#include "clock_band.h"
#include "fontIds.h"
#include "util/BookProgress.h"

extern GfxRenderer renderer;

namespace cover_info {
namespace {
constexpr char FRAME_PATH[] = "/.crosspoint/cover_info.bin";
constexpr int MARGIN = 24;
constexpr int TEXT_WIDTH = cover_frame::WIDTH - 2 * MARGIN;
constexpr int TEXT_BOTTOM = CLOCK_BAND_FIRST_ROW;  // the band covers the rest
constexpr int BAR_HEIGHT = 14;

// Each line centred across the page, which is narrower than the renderer's screen.
int drawLines(const int fontId, const std::string& text, const int maxLines, const EpdFontFamily::Style style,
              int y) {
  const int lineHeight = renderer.getLineHeight(fontId);
  for (const auto& line : renderer.wrappedText(fontId, text.c_str(), TEXT_WIDTH, maxLines, style)) {
    const int width = renderer.getTextWidth(fontId, line.c_str(), style);
    renderer.drawText(fontId, (cover_frame::WIDTH - width) / 2, y, line.c_str(), true, style);
    y += lineHeight;
  }
  return y;
}

void drawPage(const std::string& title, const std::string& author, const int percent) {
  renderer.clearScreen();  // the strip only
  int y = drawLines(NOTOSANS_18_FONT_ID, title, 5, EpdFontFamily::BOLD, 48);
  if (!author.empty()) drawLines(NOTOSANS_14_FONT_ID, author, 2, EpdFontFamily::REGULAR, y + 16);
  if (percent < 0) return;
  const int percentHeight = renderer.getLineHeight(NOTOSANS_14_FONT_ID);
  const int barY = TEXT_BOTTOM - 32 - percentHeight - 10 - BAR_HEIGHT;
  renderer.drawRect(MARGIN, barY, TEXT_WIDTH, BAR_HEIGHT, 2, true);
  const int fill = (TEXT_WIDTH - 8) * std::min(percent, 100) / 100;
  if (fill > 0) renderer.fillRect(MARGIN + 4, barY + 4, fill, BAR_HEIGHT - 8, true);
  const std::string label = std::to_string(std::min(percent, 100)) + "%";
  const int width = renderer.getTextWidth(NOTOSANS_14_FONT_ID, label.c_str());
  renderer.drawText(NOTOSANS_14_FONT_ID, (cover_frame::WIDTH - width) / 2, barY + BAR_HEIGHT + 10, label.c_str());
}
}  // namespace

bool buildFrame(std::string& outPath) {
  const std::string& bookPath = APP_STATE.openEpubPath;
  if (bookPath.empty()) return false;
  const RecentBook* book = nullptr;
  for (const auto& entry : RECENT_BOOKS.getBooks()) {
    if (entry.path == bookPath) {
      book = &entry;
      break;
    }
  }
  if (!book || book->title.empty()) return false;
  const int percent = loadBookProgress(bookPath);

  const int rowBytes = renderer.getDisplayWidthBytes();
  if (renderer.getDisplayHeight() < cover_page::STRIP_ROWS || renderer.getDisplayWidth() < cover_frame::HEIGHT) {
    return false;
  }
  std::unique_ptr<uint8_t[]> strip(new (std::nothrow) uint8_t[static_cast<size_t>(cover_page::STRIP_ROWS) * rowBytes]);
  if (!strip) return false;
  {
    RenderLock lock;
    // Leaving a grey pass would cancel it (setRenderMode); there is none
    // between renders, so this only guards against drawing a grey plane.
    if (renderer.getRenderMode() != GfxRenderer::BW) return false;
    // Drawn into the strip alone: panel A's framebuffer, orientation and clip
    // are as they were afterwards.
    const auto orientation = renderer.getOrientation();
    const auto clip = renderer.getClipRect();
    renderer.setOrientation(GfxRenderer::Portrait);
    renderer.setClipRect(0, 0, cover_frame::WIDTH, cover_frame::HEIGHT);
    renderer.beginStripTarget(strip.get(), cover_page::stripFirstRow(renderer.getDisplayHeight()),
                              cover_page::STRIP_ROWS);
    drawPage(book->title, book->author, percent);
    renderer.endStripTarget();
    renderer.setClipRect(clip[0], clip[1], clip[2], clip[3]);
    renderer.setOrientation(orientation);
  }

  // Written beside the frame and renamed over it, as cover_art does.
  const std::string partPath = std::string(FRAME_PATH) + ".part";
  bool ok = false;
  {
    HalFile out;
    if (!Storage.openFileForWrite("COV", partPath, out)) return false;
    uint8_t row[cover_frame::ROW_BYTES];
    ok = true;
    for (int y = 0; y < cover_frame::HEIGHT && ok; ++y) {
      cover_page::rowFromStrip(strip.get(), rowBytes, y, row);
      ok = out.write(row, sizeof(row)) == sizeof(row);
    }
    out.close();
  }
  if (ok) {
    Storage.remove(FRAME_PATH);
    ok = Storage.rename(partPath.c_str(), FRAME_PATH);
  }
  if (!ok) {
    Storage.remove(partPath.c_str());
    LOG_ERR("COV", "Book info frame write failed");
    return false;
  }
  outPath = FRAME_PATH;
  return true;
}

}  // namespace cover_info

#endif
