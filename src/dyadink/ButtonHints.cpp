#include "ButtonHints.h"

#if FREEINK_DEVICE_DYADINK

#include "CrossPointSettings.h"
#include "DualPanel.h"
#include "DyadellFonts.h"
#include "fontIds.h"

namespace dyadink_hints {

namespace {
constexpr int RADIUS = 0;  // dip-7cg.55: Dyadell is square
constexpr int PADDING = 4;
// dip-7cg.55: hints in Archivo 400 at the 14 px label size: the breadcrumb's
// capitals, lighter (Albert: quieter still).
constexpr int HINT_FONT = DYADELL_HINT_FONT_ID;

// dip-7cg.55: Display > Button hints hides them all (their areas stay clear).
bool present(const char* label) { return SETTINGS.buttonHints && label && label[0] != '\0'; }

// In a grey pass, zero grey-plane bits over a tab keep the black-and-white tab
// from the base pass, as the themes' own hints do.
bool greyPass(const GfxRenderer& r) { return r.getRenderMode() != GfxRenderer::BW && !r.grayPlanesAreAbsolute(); }

// dip-7cg.55: hints are quiet labels, not boxes: the key's word in Dyadell's
// tracked capitals beside a 2 px notch on the panel edge at the key. The tab
// rectangles stay the areas they own, so nothing else moves.
constexpr int NOTCH_T = 2;   // thickness, flush with the edge
constexpr int NOTCH_L = 20;  // length along the edge

// MENU's or SELECT's hint, hanging from the top edge.
void topTab(const GfxRenderer& r, const int x, const char* label) {
  if (greyPass(r)) {
    r.fillRect(x, 0, TAB_W, TAB_H, true);
    return;
  }
  r.fillRect(x, 0, TAB_W, TAB_H, false);
  r.fillRect(x + (TAB_W - NOTCH_L) / 2, 0, NOTCH_L, NOTCH_T, true);
  const std::string caps = dyadellCaps(label);
  const std::string text = r.truncatedText(HINT_FONT, caps.c_str(), TAB_W - 2 * PADDING, EpdFontFamily::REGULAR);
  const int width = r.getTextAdvanceX(HINT_FONT, text.c_str(), EpdFontFamily::REGULAR, DYADELL_LABEL_TRACKING);
  r.drawText(HINT_FONT, x + (TAB_W - width) / 2, NOTCH_T + 5, text.c_str(), true, EpdFontFamily::REGULAR,
             BidiUtils::BidiBaseDir::AUTO, DYADELL_LABEL_TRACKING);
}

// A page key's hint on the left or right edge, centred on the key, rotated.
void sideTab(const GfxRenderer& r, const bool right, const int centreY, const char* label) {
  const int x = right ? r.getScreenWidth() - SIDE_W : 0;
  const int y = centreY - SIDE_H / 2;
  if (greyPass(r)) {
    r.fillRect(x, y, SIDE_W, SIDE_H, true);
    return;
  }
  r.fillRect(x, y, SIDE_W, SIDE_H, false);
  r.fillRect(right ? r.getScreenWidth() - NOTCH_T : 0, centreY - NOTCH_L / 2, NOTCH_T, NOTCH_L, true);
  const std::string caps = dyadellCaps(label);
  const std::string text = r.truncatedText(HINT_FONT, caps.c_str(), SIDE_H);  // "SEARCH", "FORGET" fit
  const int width = r.getTextWidth(HINT_FONT, text.c_str());
  const int lineH = r.getLineHeight(HINT_FONT);
  // The label's column sits just inside the notch.
  const int textX = right ? r.getScreenWidth() - NOTCH_T - 5 - lineH : NOTCH_T + 5;
  r.drawTextRotated90CW(HINT_FONT, textX, y + (SIDE_H + width) / 2, text.c_str());
}
}  // namespace

void drawFront(GfxRenderer& renderer, const char* btn1, const char* btn2, const char* btn3, const char* btn4) {
  const GfxRenderer::Orientation orientation = renderer.getOrientation();
  renderer.setOrientation(GfxRenderer::Orientation::Portrait);
  if (present(btn1)) topTab(renderer, 0, btn1);
  renderer.setOrientation(orientation);
  dual_panel::setHints(btn2, btn3, btn4);
}

void drawSide(const GfxRenderer& renderer, const char* top, const char* bottom) {
  if (present(top)) sideTab(renderer, false, PREV_Y, top);
  if (present(bottom)) sideTab(renderer, false, NEXT_Y, bottom);
}

void drawPanelB(const GfxRenderer& rendererB, const std::string& select, const std::string& prev,
                const std::string& next) {
  const int width = rendererB.getScreenWidth();
  rendererB.fillRect(width - TAB_W, 0, TAB_W, TAB_H, false);
  rendererB.fillRect(width - SIDE_W, PREV_Y - SIDE_H / 2, SIDE_W, NEXT_Y - PREV_Y + SIDE_H, false);
  if (present(select.c_str())) topTab(rendererB, width - TAB_W, select.c_str());
  if (present(prev.c_str())) sideTab(rendererB, true, PREV_Y, prev.c_str());
  if (present(next.c_str())) sideTab(rendererB, true, NEXT_Y, next.c_str());
}

}  // namespace dyadink_hints

#endif
