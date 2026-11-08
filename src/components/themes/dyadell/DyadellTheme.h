#pragma once

#include "components/themes/lyra/LyraTheme.h"

// dip-7cg.52: Dyadell, the dyad.ink theme (Albert, 2026-11-05). Lyra's shapes
// for a two-panel, buttons-only reader: the battery on the title's line, so the
// header loses its status strip, and list rows in body text, since there is no
// touch target to size them for.
namespace DyadellMetrics {
constexpr ThemeMetrics values = [] {
  ThemeMetrics v = LyraMetrics::values;
  v.headerBatteryInline = true;
  // dip-7cg.55: breadcrumb, title and rule end at y 124 on the panel; on
  // dyad.ink topPadding is Lyra's 10 plus the 32 px hint tab.
  v.headerHeight = 83;
  v.listLabelBody = true;
  v.listRowHeight = 44;
  // dip-7cg.55: focus is a 4 px bar beside a 500-weight label, no fill;
  // corners are square; rows sit 28 px in, labels at the 48 px margin.
  v.listSelectionStyle = 4;  // fui::SelectionStyle::Bar
  v.listRowRadius = 0;
  v.listInset = 28;
  v.listSidePadding = 20;
  v.listHeaderLabel = true;
  v.popupCornerRadius = 0;
  // A square popup is a black frame round a white fill (BaseTheme::drawPopup),
  // so its text is black; Lyra's white text suits its black rounded popups and
  // left every Dyadell popup a blank box.
  v.popupTextInverted = true;
  v.controlRadius = 0;
  v.sheetRadius = 0;
  v.capsuleRadius = 0;
  return v;
}();
static_assert(values.popupCornerRadius > 0 || values.popupTextInverted,
              "a square popup has a white fill: its text must be black");
}  // namespace DyadellMetrics

class DyadellTheme : public LyraTheme {
#if FREEINK_DEVICE_DYADINK
 public:
  // dip-7cg.55 header: the parent screen as an uppercase breadcrumb with the
  // battery at its right, the title as a 32 px light sentence with a full
  // stop, and a 1 px rule from margin to margin.
  void drawHeader(const GfxRenderer& renderer, Rect rect, const char* title, const char* subtitle = nullptr,
                  bool backButton = true) const override;

  // The next header's title is a name (a book, a chapter), so it takes no
  // full stop. One header only.
  bool drawCatalogHeader(const GfxRenderer& renderer, Rect rect, const char* title) const override;
  static void nextTitleIsName();

  // A sub-header (Wi-Fi's MAC address, a list's context line) on the page's
  // margins, in body text, with no rule of its own (dip-7cg.55.5).
  void drawSubHeader(const GfxRenderer& renderer, Rect rect, const char* label,
                     const char* rightLabel = nullptr) const override;

  // A popup with softly rounded corners, a 3 px border and a light dithered
  // shadow down and to the right, black text on white (Albert, 2026-11-06).
  Rect drawPopup(const GfxRenderer& renderer, const char* message) const override;

  // A calm full page for something that went wrong: the header with `title`
  // as its sentence, then `body` saying what to do. The caller clears the
  // screen first and displays it after.
  static void drawMessagePage(const GfxRenderer& renderer, const char* title, const char* body);

  // Dyadell's page margins: 48 px at the outer edge, where the side tabs sit,
  // 28 px at the hinge. Panel A's outer edge is its left.
  static constexpr int OUTER = 48;
  static constexpr int INNER = 28;
#endif
};
