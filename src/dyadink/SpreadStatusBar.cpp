#include "SpreadStatusBar.h"

#if FREEINK_DEVICE_DYADINK

#include <HalClock.h>
#include <HalPowerManager.h>

#include <algorithm>

#include "CrossPointSettings.h"
#include "components/UITheme.h"
#include "components/icons/bookmark.h"
#include "components/themes/BaseTheme.h"
#include "fontIds.h"

namespace spread_status {

namespace {
constexpr int CLUSTER_GAP = 10;
constexpr int TITLE_GAP = 30;
constexpr int BOOKMARK_W = 16;
constexpr int BOOKMARK_H = 14;
constexpr int BOOKMARK_GAP = 4;
constexpr int BOOKMARK_TOP_CROP = 2;
constexpr int HEAD_GAP = 14;  // between the running head and the text

// BaseTheme's status bar bookmark: the icon's top rows cropped.
void drawBookmark(const GfxRenderer& r, const int x, const int y) {
  constexpr int bytesPerRow = BOOKMARK_W / 8;
  for (int row = 0; row < BOOKMARK_H; ++row) {
    for (int col = 0; col < BOOKMARK_W; ++col) {
      const uint8_t byte = BookmarkStatusIcon[(row + BOOKMARK_TOP_CROP) * bytesPerRow + col / 8];
      r.drawPixel(x + col, y + row, (byte & (1U << (7 - col % 8))) != 0);
    }
  }
}
}  // namespace

// BaseTheme::drawStatusBar's text lane and bar, rearranged: the outer corner
// holds the folio, the hinge corner the battery (A) or the clock (B), and the
// title centres between them.
void draw(const GfxRenderer& renderer, const Bar& bar) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  int marginTop, marginRight, marginBottom, marginLeft;
  renderer.getOrientedViewableTRBL(&marginTop, &marginRight, &marginBottom, &marginLeft);
  const auto sb = SETTINGS.statusBarSpec();
  const bool left = bar.side == Side::Left;

  int textY = renderer.getScreenHeight() - UITheme::getInstance().getStatusBarHeight() - marginBottom - 4 +
              BoardConfig::ACTIVE.statusBarOffsetY;
  const int corner = BoardConfig::ACTIVE.bottomCornerRadius != 0 ? BoardConfig::ACTIVE.bottomCornerRadius
                                                                 : BoardConfig::ACTIVE.cornerRadius;
  const int leftX = metrics.statusBarHorizontalMargin + std::max(marginLeft, corner) + 1;
  const int rightX = renderer.getScreenWidth() - metrics.statusBarHorizontalMargin - std::max(marginRight, corner);
  int leftUsed = 0;
  int rightUsed = 0;
  int& outerUsed = left ? leftUsed : rightUsed;
  int& innerUsed = left ? rightUsed : leftUsed;

  // Outer corner: the folio, with the estimate marker before panel B's count.
  char folioText[32];
  folio(folioText, sizeof(folioText), bar.side, bar.page, bar.pageCount, bar.bookPercent, sb.showChapterPageCount,
        sb.showBookProgressPercent);
  if (folioText[0] != '\0') {
    const int w = renderer.getTextWidth(SMALL_FONT_ID, folioText);
    const bool estimate = !left && bar.pageCountEstimated && sb.showChapterPageCount;
    constexpr int estimateGap = 2;
    const int estimateW = estimate ? renderer.getTextWidth(UI_10_FONT_ID, "~") + estimateGap : 0;
    const int x = left ? leftX : rightX - w;
    if (estimate) {
      const int y = textY + (renderer.getLineHeight(SMALL_FONT_ID) - renderer.getLineHeight(UI_10_FONT_ID)) / 2;
      renderer.drawText(UI_10_FONT_ID, x - estimateW, y, "~");
    }
    renderer.drawText(SMALL_FONT_ID, x, textY, folioText);
    outerUsed += w + estimateW;
  }

  // dip-q1f.10: panel B's time left in the chapter, inside its folio.
  if (!left && !bar.timeLeft.empty()) {
    const int gap = outerUsed > 0 ? CLUSTER_GAP : 0;
    const int w = renderer.getTextWidth(SMALL_FONT_ID, bar.timeLeft.c_str());
    renderer.drawText(SMALL_FONT_ID, rightX - outerUsed - gap - w, textY, bar.timeLeft.c_str());
    outerUsed += gap + w;
  }

  // Next to the folio, toward the middle: this page's bookmark.
  if (bar.bookmarked && sb.textLaneVisible(halClock.isAvailable())) {
    const int gap = outerUsed > 0 ? BOOKMARK_GAP : 0;
    drawBookmark(renderer, left ? leftX + outerUsed + gap : rightX - outerUsed - gap - BOOKMARK_W, textY + 5);
    outerUsed += gap + BOOKMARK_W;
  }

  // Hinge corner: the battery on panel A, the clock on panel B.
  if (left && sb.showBattery) {
    int w = metrics.batteryWidth;
    if (sb.showBatteryPercent) {
      const std::string percent = std::to_string(powerManager.getBatteryPercentage()) + "%";
      w += BaseTheme::batteryPercentSpacing + renderer.getTextWidth(SMALL_FONT_ID, percent.c_str());
    }
    GUI.drawBatteryLeft(renderer, Rect{rightX - w, textY, metrics.batteryWidth, metrics.batteryHeight},
                        sb.showBatteryPercent);
    innerUsed += w;
  }
  if (!left && sb.showsClock() && halClock.isAvailable()) {
    char time[9];
    if (halClock.formatTime(time, sizeof(time), sb.clock12h)) {
      renderer.drawText(SMALL_FONT_ID, leftX, textY, time);
      innerUsed += renderer.getTextWidth(SMALL_FONT_ID, time) + CLUSTER_GAP;
    }
  }

  // One progress bar across the spread, flush with the bottom edge as on a single page.
  if (sb.showsProgressBar()) {
    // Side by side the two halves make one bar across the hinge; stacked in
    // tall mode, each panel shows the whole bar.
    const int width = renderer.getScreenWidth();
    const int fill =
        bar.stacked ? width * std::clamp(bar.barPercent, 0, 100) / 100 : barFill(bar.side, bar.barPercent, width);
    const int y = renderer.getScreenHeight() - marginBottom - sb.progressBarHeightPx + 1;
    renderer.fillRect(0, y, fill, sb.progressBarHeightPx + marginBottom - 1, true);
  }

  if (bar.title.empty()) return;

  // dip-7cg.30: a running head, centred over the text, nothing beside it.
  if (bar.headAtTop) {
    const int laneWidth = renderer.getScreenWidth() - 2 * metrics.statusBarHorizontalMargin - marginLeft - marginRight;
    std::string head = bar.title;
    if (renderer.getTextWidth(SMALL_FONT_ID, head.c_str()) > laneWidth) {
      head = renderer.truncatedText(SMALL_FONT_ID, head.c_str(), laneWidth);
    }
    const int w = renderer.getTextWidth(SMALL_FONT_ID, head.c_str());
    renderer.drawText(SMALL_FONT_ID, marginLeft + metrics.statusBarHorizontalMargin + (laneWidth - w) / 2,
                      marginTop + bar.screenMargin, head.c_str());
    return;
  }

  // The title: centred on the panel if it fits there, else between the corners.
  textY -= bar.titleYOffset;
  const int laneWidth = renderer.getScreenWidth() - metrics.statusBarHorizontalMargin * 2 - marginLeft - marginRight;
  const int marginL = leftUsed + TITLE_GAP;
  const int marginR = rightUsed + TITLE_GAP;
  int offset = std::max(marginL, marginR);
  int space = laneWidth - 2 * offset;
  std::string title = bar.title;
  int titleW = renderer.getTextWidth(SMALL_FONT_ID, title.c_str());
  if (titleW > space) {
    offset = marginL;
    space = laneWidth - marginL - marginR;
  }
  if (space <= 0) return;
  if (titleW > space) {
    title = renderer.truncatedText(SMALL_FONT_ID, title.c_str(), space);
    titleW = renderer.getTextWidth(SMALL_FONT_ID, title.c_str());
  }
  renderer.drawText(SMALL_FONT_ID, offset + metrics.statusBarHorizontalMargin + marginLeft + (space - titleW) / 2,
                    textY, title.c_str());
}

int headReserve(const GfxRenderer& renderer) { return renderer.getLineHeight(SMALL_FONT_ID) + HEAD_GAP; }

}  // namespace spread_status

#endif
