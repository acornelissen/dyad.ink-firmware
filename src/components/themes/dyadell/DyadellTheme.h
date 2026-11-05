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
  v.headerHeight = LyraMetrics::values.headerHeight - LyraMetrics::values.batteryBarHeight;
  v.listLabelBody = true;
  v.listRowHeight = 44;
  return v;
}();
}  // namespace DyadellMetrics

class DyadellTheme : public LyraTheme {};
