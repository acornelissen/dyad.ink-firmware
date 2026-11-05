#include "ButtonHints.h"

#if FREEINK_DEVICE_DYADINK

#include "DualPanel.h"
#include "fontIds.h"

namespace dyadink_hints {

namespace {
constexpr int RADIUS = 0;  // dip-7cg.55: Dyadell is square
constexpr int PADDING = 4;
// dip-7cg.52: hints in UI 10 rather than the small face; they are the most
// read text on panel B.
constexpr int HINT_FONT = UI_10_FONT_ID;

bool present(const char* label) { return label && label[0] != '\0'; }

// In a grey pass, zero grey-plane bits over a tab keep the black-and-white tab
// from the base pass, as the themes' own hints do.
bool greyPass(const GfxRenderer& r) { return r.getRenderMode() != GfxRenderer::BW && !r.grayPlanesAreAbsolute(); }

// A tab hanging from the top edge, its outer corners square against the edge.
void topTab(const GfxRenderer& r, const int x, const char* label) {
  if (greyPass(r)) {
    r.fillRect(x, 0, TAB_W, TAB_H, true);
    return;
  }
  r.fillRect(x, 0, TAB_W, TAB_H, false);
  r.drawRoundedRect(x, 0, TAB_W, TAB_H, 1, RADIUS, false, false, true, true, true);
  const std::string text = r.truncatedText(HINT_FONT, label, TAB_W - 2 * PADDING);
  const int width = r.getTextWidth(HINT_FONT, text.c_str());
  r.drawText(HINT_FONT, x + (TAB_W - width) / 2, (TAB_H - r.getTextHeight(HINT_FONT)) / 2, text.c_str());
}

// A tab on the left or right edge centred on centreY, its label rotated.
void sideTab(const GfxRenderer& r, const bool right, const int centreY, const char* label) {
  const int x = right ? r.getScreenWidth() - SIDE_W : 0;
  const int y = centreY - SIDE_H / 2;
  if (greyPass(r)) {
    r.fillRect(x, y, SIDE_W, SIDE_H, true);
    return;
  }
  r.fillRect(x, y, SIDE_W, SIDE_H, false);
  r.drawRoundedRect(x, y, SIDE_W, SIDE_H, 1, RADIUS, right, !right, right, !right, true);
  const std::string text = r.truncatedText(HINT_FONT, label, SIDE_H - PADDING);  // "Newer" just fits
  const int width = r.getTextWidth(HINT_FONT, text.c_str());
  r.drawTextRotated90CW(HINT_FONT, x, y + (SIDE_H + width) / 2, text.c_str());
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
  if (!select.empty()) topTab(rendererB, width - TAB_W, select.c_str());
  if (!prev.empty()) sideTab(rendererB, true, PREV_Y, prev.c_str());
  if (!next.empty()) sideTab(rendererB, true, NEXT_Y, next.c_str());
}

}  // namespace dyadink_hints

#endif
