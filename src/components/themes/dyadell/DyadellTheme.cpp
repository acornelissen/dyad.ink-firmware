#include "DyadellTheme.h"

#if FREEINK_DEVICE_DYADINK

#include <GfxRenderer.h>
#include <HalPowerManager.h>
#include <I18n.h>

#include <cctype>
#include <cstring>
#include <string>

#include "components/HeaderBackTapTarget.h"
#include "components/UITheme.h"
#include "dyadink/Breadcrumbs.h"
#include "dyadink/DyadellFonts.h"
#include "fontIds.h"

namespace {
bool titleIsName = false;

constexpr int CRUMB_DY = 2;                       // breadcrumb line top, below the band's top (y 44)
constexpr int CRUMB_H = 20;                       // breadcrumb line height
constexpr int TITLE_GAP = 6;                      // breadcrumb line to title line
constexpr int TRACKING = DYADELL_LABEL_TRACKING;  // +0.12 em at 14 px
constexpr int BATTERY_W = 16;
constexpr int BATTERY_H = 10;

bool endsInPunctuation(const std::string& text) {
  if (text.empty()) return true;
  const char last = text.back();
  return last == '.' || last == '?' || last == '!' || last == ':' ||
         (text.size() >= 3 && text.compare(text.size() - 3, 3, "\xE2\x80\xA6") == 0);  // …
}
}  // namespace

void DyadellTheme::nextTitleIsName() { titleIsName = true; }

bool DyadellTheme::drawCatalogHeader(const GfxRenderer& renderer, const Rect rect, const char* title) const {
  // A catalogue's or a book's title is a name; only Plugins is this screen's own.
  if (strcmp(title, tr(STR_PLUGINS)) != 0) nextTitleIsName();
  drawHeader(renderer, rect, title);
  return true;
}

void DyadellTheme::drawSubHeader(const GfxRenderer& renderer, const Rect rect, const char* label,
                                 const char* rightLabel) const {
  const int left = OUTER;
  const int right = renderer.getScreenWidth() - INNER;
  const int textY = rect.y + (rect.height - renderer.getLineHeight(UI_10_FONT_ID)) / 2;
  int labelRight = right;
  if (rightLabel && rightLabel[0]) {
    const std::string text = renderer.truncatedText(UI_10_FONT_ID, rightLabel, (right - left) / 2);
    const int width = renderer.getTextWidth(UI_10_FONT_ID, text.c_str());
    renderer.drawText(UI_10_FONT_ID, right - width, textY, text.c_str());
    labelRight = right - width - 16;
  }
  if (label && labelRight > left) {
    renderer.drawText(UI_10_FONT_ID, left, textY,
                      renderer.truncatedText(UI_10_FONT_ID, label, labelRight - left).c_str());
  }
}

void DyadellTheme::drawHeader(const GfxRenderer& renderer, const Rect rect, const char* title, const char* subtitle,
                              bool /*backButton*/) const {
  HeaderBackTapTarget::clear();  // no touch on dyad.ink
  const bool name = titleIsName;
  titleIsName = false;
  if (title) breadcrumbs::noteTitle(title);  // Home draws an untitled band; keep its own title

  const int left = OUTER;
  const int right = renderer.getScreenWidth() - INNER;
  const int crumbY = rect.y + CRUMB_DY;

  // Battery at the breadcrumb line's right: percentage, then the glyph.
  const uint16_t pct = powerManager.getBatteryPercentage();
  const std::string pctText = std::to_string(pct > 100 ? 100 : pct) + "%";
  const int glyphX = right - BATTERY_W - 2;
  const int glyphY = crumbY + (CRUMB_H - BATTERY_H) / 2;
  drawBatteryOutline(renderer, glyphX, glyphY, BATTERY_W, BATTERY_H);
  fillBatteryIcon(renderer, Rect{glyphX, glyphY, BATTERY_W, BATTERY_H}, pct);
  const int pctW = renderer.getTextWidth(DYADELL_LABEL_FONT_ID, pctText.c_str());
  const int pctX = glyphX - 6 - pctW;
  renderer.drawText(DYADELL_LABEL_FONT_ID, pctX, crumbY, pctText.c_str());

  if (!title) return;  // Home: the battery alone

  const std::string& parent = breadcrumbs::parent();
  if (!parent.empty()) {
    // Strip the "« " some back labels carry.
    std::string crumb = parent;
    if (crumb.rfind("\xC2\xAB ", 0) == 0) crumb.erase(0, 3);
    crumb = dyadellCaps(crumb);
    const std::string fitted =
        renderer.truncatedText(DYADELL_LABEL_FONT_ID, crumb.c_str(), pctX - 16 - left, EpdFontFamily::REGULAR);
    renderer.drawText(DYADELL_LABEL_FONT_ID, left, crumbY, fitted.c_str(), true, EpdFontFamily::REGULAR,
                      BidiUtils::BidiBaseDir::AUTO, TRACKING);
  }

  std::string text = title;
  if (!name && !endsInPunctuation(text)) text += '.';
  const int titleY = crumbY + CRUMB_H + TITLE_GAP;
  int titleRight = right;
  if (subtitle && subtitle[0]) {
    const int subW = renderer.getTextWidth(SMALL_FONT_ID, subtitle);
    const int subY = titleY + renderer.getLineHeight(DYADELL_TITLE_FONT_ID) - renderer.getLineHeight(SMALL_FONT_ID);
    renderer.drawText(SMALL_FONT_ID, right - subW, subY, subtitle);
    titleRight = right - subW - 16;
  }
  renderer.drawText(DYADELL_TITLE_FONT_ID, left, titleY,
                    renderer.truncatedText(DYADELL_TITLE_FONT_ID, text.c_str(), titleRight - left).c_str());

  // The rule closes the header at its band's bottom edge.
  renderer.fillRect(left, rect.y + rect.height - 1, right - left, 1, true);
}

void DyadellTheme::drawMessagePage(const GfxRenderer& renderer, const char* title, const char* body) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, renderer.getScreenWidth(), metrics.headerHeight}, title);
  if (!body) return;
  const int width = renderer.getScreenWidth() - OUTER - INNER;
  int y = metrics.topPadding + metrics.headerHeight + 28;
  const int line = renderer.getLineHeight(UI_12_FONT_ID) + 4;
  for (const auto& text : renderer.wrappedText(UI_12_FONT_ID, body, width, 10)) {
    renderer.drawText(UI_12_FONT_ID, OUTER, y, text.c_str());
    y += line;
  }
}

Rect DyadellTheme::drawPopup(const GfxRenderer& renderer, const char* message) const {
  constexpr int RADIUS = 6;  // inside the border
  constexpr int BORDER = 3;
  constexpr int SHADOW = 5;  // offset down and right
  const auto& metrics = UITheme::getInstance().getMetrics();
  const auto style = metrics.popupTextBold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
  const int textWidth = renderer.getTextWidth(UI_12_FONT_ID, message, style);
  const int w = textWidth + metrics.popupMarginX * 2;
  const int h = renderer.getLineHeight(UI_12_FONT_ID) + metrics.popupMarginY * 2;
  const int x = (renderer.getScreenWidth() - w) / 2;
  const int y = static_cast<int>(renderer.getScreenHeight() * metrics.popupTopOffsetRatio);

  const int outerW = w + BORDER * 2;
  const int outerH = h + BORDER * 2;
  renderer.fillRoundedRect(x - BORDER + SHADOW, y - BORDER + SHADOW, outerW, outerH, RADIUS + BORDER, Color::LightGray);
  renderer.fillRoundedRect(x - BORDER, y - BORDER, outerW, outerH, RADIUS + BORDER, Color::Black);
  renderer.fillRoundedRect(x, y, w, h, RADIUS, Color::White);
  renderer.drawText(UI_12_FONT_ID, x + (w - textWidth) / 2, y + metrics.popupMarginY + metrics.popupTextBaselineOffsetY,
                    message, true, style);
  renderer.displayBuffer();
  return Rect{x, y, w, h};
}

#endif
